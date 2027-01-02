/* The capture of single frames (src/dev/frame_capture.h). dl_NNNNN.txt has one line for each display-list command, in
 * the order that they are drawn in:
 *
 *     # frame 30                    the frame's number, from 1
 *     # task 0 last 0               before each of the frame's graphics tasks; last is 1 for the last one
 *     0 D7000002 FFFFFFFF           a command: how deep it is called, and its two words
 *     0 DE000000 @                  @ for the second word when it is an address, which differs from run to run
 *     1 ...                         the list that the command before calls, one deeper
 *     v 0010 FFF0 0000 0000 0100 0200 FF00FF80
 *                                   after G_VTX, one line for each vertex: its place (x, y, z), its flag, its place on
 *                                   the texture (s, t), and the 4 bytes of its colour
 *     m 00010000 ...                after a command that loads a matrix: its 16 words of 32 bits
 *     p 03C0 01E0 ...               after one that loads a viewport: its 8 numbers of 16 bits
 *
 * Nothing in it depends on the machine, so a script can write the same text from an N64's memory. The textures' bytes
 * are not in it; they show in the picture. */
#include "dev/frame_capture.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "log_file.h"

static struct {
    const char *dir;
    const char *frames;
    uint32_t last;
    FILE *file; /* the file of the frame whose tasks come in */
    uint32_t task;
    char path[1024];
    char error[1200];
} g;

/* ---- The list of frames ---- */

/* Reads the next number or range of the list at *at and moves on. Returns 0 at the list's end or at a mistake. */
static int next_range(const char **at, uint32_t *first, uint32_t *last) {
    unsigned long long number[2];
    char *end;
    int i;

    for (i = 0; i < 2; i++) {
        if (**at < '0' || **at > '9') {
            return 0;
        }
        number[i] = strtoull(*at, &end, 10);
        *at = end;
        if (number[i] == 0 || number[i] > UINT32_MAX) {
            return 0;
        }
        if (i == 0 && **at != '-') {
            number[1] = number[0];
            break;
        }
        *at += i == 0;
    }
    *first = (uint32_t)number[0];
    *last = (uint32_t)number[1];
    if (**at == ',' && (*at)[1] != '\0') {
        ++*at;
    } else if (**at != '\0') {
        return 0;
    }
    return *first <= *last;
}

static int wanted(uint32_t frame) {
    const char *at = g.frames;
    uint32_t first, last;

    if (frame > g.last) {
        return 0;
    }
    while (next_range(&at, &first, &last)) {
        if (frame >= first && frame <= last) {
            return 1;
        }
    }
    return 0;
}

int frame_capture_open(const char *dir, const char *frames) {
    const char *at = frames;
    uint32_t first, last;

    memset(&g, 0, sizeof(g));
    while (*at != '\0') {
        if (!next_range(&at, &first, &last)) {
            g.last = 0;
            return 0;
        }
        g.last = last > g.last ? last : g.last;
    }
    g.dir = dir;
    g.frames = frames;
    return g.last != 0;
}

uint32_t frame_capture_last(void) {
    return g.last;
}

const char *frame_capture_error(void) {
    return g.error;
}

static const char *path_of(const char *start, uint32_t frame, const char *end) {
    snprintf(g.path, sizeof(g.path), "%s/%s_%05u.%s", g.dir, start, frame, end);
    return g.path;
}

const char *frame_capture_picture(uint32_t frame) {
    return wanted(frame) ? path_of("port", frame, "png") : NULL;
}

/* ---- The display lists ---- */

typedef struct {
    uintptr_t w0;
    uintptr_t w1;
} Command;

#define DEPTH_LIMIT 16
/* The most commands that one task may run, its called lists included: more than 20 times as many as the largest task
 * of the game has (4357). Only a list that leads back into itself, through a branch, comes to it. */
#define COMMAND_LIMIT 100000u

/* How many commands of the task have been written. */
static uint32_t g_commands;

/* Where the task's segments start. An address in a segment has the segment's number in bits 24 to 27 and bit 0 set
 * (the decompilation's include/port.h). */
static const uint8_t *g_segments[16];

/* Where an address leads, or NULL for a segment that the task has not set. */
static const uint8_t *address(uintptr_t w1) {
    if ((w1 & 1) != 0 && w1 <= UINT32_MAX) {
        const uint8_t *segment = g_segments[(w1 >> 24) & 0xF];

        return segment != NULL ? segment + (w1 & 0xFFFFFE) : NULL;
    }
    return (const uint8_t *)w1;
}

/* Whether the second word of a command is an address. */
static int has_address(uint32_t w0) {
    switch (w0 >> 24) {
    case 0x01: /* G_VTX */
    case 0xDA: /* G_MTX */
    case 0xDC: /* G_MOVEMEM */
    case 0xDE: /* G_DL */
    case 0xFD: /* G_SETTIMG */
    case 0xFE: /* G_SETZIMG */
    case 0xFF: /* G_SETCIMG */
        return 1;
    case 0xDB: /* G_MOVEWORD, of a segment */
        return ((w0 >> 16) & 0xFF) == 0x06;
    default:
        return 0;
    }
}

static void write_numbers(const uint8_t *data, uint32_t count, uint32_t size, char name) {
    uint32_t i;

    fputc(name, g.file);
    for (i = 0; i < count; i++) {
        uint32_t word;
        uint16_t half;

        if (size == 4) {
            memcpy(&word, data + i * 4, 4);
            fprintf(g.file, " %08X", word);
        } else {
            memcpy(&half, data + i * 2, 2);
            fprintf(g.file, " %04X", half);
        }
    }
}

/* What a command loads. */
static void write_data(uint32_t w0, const uint8_t *data) {
    const uint32_t operation = w0 >> 24;
    const uint32_t bytes = (((w0 >> 19) & 0x1F) + 1) * 8; /* of G_MOVEMEM */
    uint32_t i;

    if (operation == 0x01) {
        for (i = 0; i < ((w0 >> 12) & 0xFF); i++, data += 16) {
            write_numbers(data, 6, 2, 'v');
            fprintf(g.file, " %02X%02X%02X%02X\n", data[12], data[13], data[14], data[15]);
        }
    } else if (operation == 0xDA || (operation == 0xDC && bytes == 64)) {
        write_numbers(data, 16, 4, 'm');
        fputc('\n', g.file);
    } else if (operation == 0xDC && bytes == 16) {
        write_numbers(data, 8, 2, 'p');
        fputc('\n', g.file);
    }
}

/* Writes a list and those it calls. Returns 0, with the reason in g.error, if they call each other without end, do not
 * end within COMMAND_LIMIT commands, or lead into a segment that the task has not set. */
static int write_list(const Command *at, uint32_t depth) {
    if (depth > DEPTH_LIMIT) {
        snprintf(g.error, sizeof(g.error), "its display lists call each other without end");
        return 0;
    }
    for (;;) {
        const uint32_t w0 = (uint32_t)at->w0;
        const uintptr_t w1 = at->w1;

        at++;
        if (++g_commands > COMMAND_LIMIT) {
            snprintf(g.error, sizeof(g.error), "its display lists do not end within %u commands; a branch may lead "
                     "back", COMMAND_LIMIT);
            return 0;
        }

        if (!has_address(w0)) {
            fprintf(g.file, "%u %08X %08X\n", depth, w0, (uint32_t)w1);
            if (w0 >> 24 == 0xDF) { /* G_ENDDL */
                return 1;
            }
            continue;
        }
        fprintf(g.file, "%u %08X @\n", depth, w0);
        if (address(w1) == NULL && (w0 >> 24 == 0x01 || w0 >> 24 == 0xDA || w0 >> 24 == 0xDC || w0 >> 24 == 0xDE)) {
            if ((w1 & 1) != 0) {
                snprintf(g.error, sizeof(g.error), "a command leads into segment %u, which the task has not set",
                         (unsigned)((w1 >> 24) & 0xF));
            } else {
                snprintf(g.error, sizeof(g.error), "a command leads to the address 0");
            }
            return 0;
        }
        write_data(w0, address(w1));
        if (w0 >> 24 == 0xDB) {
            g_segments[(w0 >> 2) & 0xF] = (const uint8_t *)w1;
        } else if (w0 >> 24 == 0xDE) {
            if (((w0 >> 16) & 0xFF) == 1) { /* the list goes on there, and does not come back */
                at = (const Command *)address(w1);
            } else if (!write_list((const Command *)address(w1), depth + 1)) {
                return 0;
            }
        }
    }
}

int frame_capture_task(uint32_t frame, const GameSdkTask *task) {
    int ok;

    if (g.file == NULL) {
        if (!wanted(frame)) {
            return 1;
        }
        g.file = log_file_open(path_of("dl", frame, "txt"), "# frame %*u%n");
        if (g.file == NULL) {
            snprintf(g.error, sizeof(g.error), "%s: %s", g.path, log_file_error());
            return 0;
        }
        fprintf(g.file, "# frame %u\n", frame);
        g.task = 0;
    }
    fprintf(g.file, "# task %u last %d\n", g.task++, task->last);
    memset(g_segments, 0, sizeof(g_segments));
    g_commands = 0;
    port_heap_set_drawing(1); /* the file shows what the lists load, past a block's end too */
    ok = write_list(task->commands, 0);
    port_heap_set_drawing(0);
    if (!ok) {
        char reason[sizeof(g.error)];

        memcpy(reason, g.error, sizeof(reason));
        snprintf(g.error, sizeof(g.error), "frame %u: %.100s", frame, reason);
    }
    if (task->last || !ok) {
        const int written = !ferror(g.file);

        if (fclose(g.file) != 0 || !written) {
            const int error = errno;

            /* The file's name again: g.path may name the frame's picture by now (frame_capture_picture). */
            snprintf(g.error, sizeof(g.error), "%s: %s", path_of("dl", frame, "txt"), strerror(error));
            ok = 0;
        }
        g.file = NULL;
    }
    return ok;
}

void frame_capture_close(void) {
    if (g.file != NULL) {
        fclose(g.file);
    }
    memset(&g, 0, sizeof(g));
}
