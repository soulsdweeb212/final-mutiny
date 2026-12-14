/* The match log (src/dev/match_log.h). It starts each match with two lines, "match 1 NAME" and the columns' names, and
 * then has one line for each frame:
 *
 *     frame     the frames of this match so far, from 1
 *     seed      the seed of the game's random numbers
 *     phase     how far the match is (D_801591FC): 0 and 1 the start, 2 the match, 3 and 4 the decision
 *     result    the decision's bits (D_800A10EC), 0 until then
 *     men, ring, main
 *               checksums of the game's variables: the four men's records, the match's other variables and the main
 *               program's
 *     draw      a checksum of what the frame draws: the display lists' commands, vertices and matrices
 *     1:id to 4:turn
 *               for each of the four men his wrestler's id, state, animation and its frame, health, place and direction
 *
 * The checksums see what the named columns leave out: a difference in any of the game's variables shows there in the
 * frame it comes up in. They must be the same in every build and on every run, so they leave out what is not:
 * - addresses, which differ from run to run. The map of the game's variables says where they are (src/game_vars.h);
 * - handles (src/slots.h), which stand for addresses. Their numbers follow the order in which the addresses are first
 *   used, and a heap that gives an address out twice in one build may not do so in another;
 * - the message queues, whose layout is the port's own (src/game_sdk.c).
 * The heap's blocks, the frame buffers, which the PC does not draw into, and the textures' bytes are not in them
 * either. What lies in the heap shows when it reaches a variable or the drawing.
 *
 * Adapted in part from Turnbuckle Dive's src/dev/dev_records.c (MIT, Copyright (c) 2026 soulsdweeb212). */
#include "dev/match_log.h"

#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "game_vars.h"
#include "log_file.h"
#include "slots.h"

extern uint8_t D_80159990[]; /* the four men */
extern int32_t D_801591FC;   /* the match's phase */
extern uint8_t D_800A10E4[]; /* +8: the decision's bits */
extern uint32_t D_80053780;  /* the seed of the random numbers */

#define MAN_SIZE 0x358

static FILE *g_file;
static int g_failed;
static uint32_t g_draw; /* the checksum of the frame's drawing so far */

/* One more word in a checksum. */
static uint32_t mix(uint32_t sum, uint32_t word) {
    sum = (sum ^ word) * 0x9E3779B1u;
    return sum ^ (sum >> 15);
}

/* ---- The checksums of the variables ---- */

typedef enum { GROUP_MEN, GROUP_RING, GROUP_MAIN, GROUPS } Group;

/* A piece of the game's variables without an address in it. */
typedef struct {
    const uint8_t *at;
    uint32_t size;
} Span;

static Span *g_spans[GROUPS];
static uint32_t g_span_count[GROUPS];

/* The message queues and the rooms for their messages. */
static const uint32_t kQueues[] = { 0x80060AA8, 0x80060AC0, 0x80060B00, 0x80060B18,
                                    0x80060B20, 0x80060B38, 0x80063368, 0x80063380 };

/* Adds a piece to the group's list, or to the last piece there if it goes on in the same variable. Two variables stay
 * two pieces, also when they lie side by side: another build has them elsewhere. */
static void span_add(Group group, const GameVar *var, const uint8_t *at, uint32_t size) {
    uint32_t count = g_span_count[group];

    if (count > 0 && at != var->pc && g_spans[group][count - 1].at + g_spans[group][count - 1].size == at) {
        g_spans[group][count - 1].size += size;
        return;
    }
    if (count % 1024 == 0) {
        g_spans[group] = realloc(g_spans[group], (count + 1024) * sizeof(Span));
        if (g_spans[group] == NULL) {
            port_fatal("match_log: no memory");
        }
    }
    g_spans[group][count].at = at;
    g_spans[group][count].size = size;
    g_span_count[group]++;
}

static void spans_make(void) {
    uint32_t i, p, r, f;
    size_t q;

    for (i = 0; i < game_var_map.var_count; i++) {
        const GameVar *var = &game_var_map.vars[i];
        const uint8_t *row = var->pc;
        Group group = var->pc == D_80159990 ? GROUP_MEN : GROUP_RING;

        if (var->section == GAME_VARS_MAIN_DATA || var->section == GAME_VARS_MAIN_BSS) {
            group = GROUP_MAIN;
        } else if (var->section == GAME_VARS_OTHER) {
            continue; /* the frame buffers, which the PC does not draw into */
        }
        for (q = 0; q < sizeof(kQueues) / sizeof(kQueues[0]) && kQueues[q] != var->n64; q++) {
        }
        if (q < sizeof(kQueues) / sizeof(kQueues[0])) {
            continue;
        }
        if (var->part_count == 0) {
            span_add(group, var, var->pc, var->pc_bytes);
            continue;
        }
        for (p = var->first_part; p < var->first_part + var->part_count; p++) {
            const GameVarPart *part = &game_var_map.parts[p];

            for (r = 0; r < part->count; r++, row += part->pc_row) {
                for (f = part->first_field; f < part->first_field + part->field_count; f++) {
                    const GameVarField *field = &game_var_map.fields[f];

                    if (field->code >= '1' && field->code <= '8') {
                        span_add(group, var, row + field->pc, (uint32_t)(field->code - '0'));
                    }
                }
            }
        }
    }
}

/* These are some 700 KiB in each frame, so the loop does mix's work itself. */
static uint32_t group_sum(Group group) {
    const uint32_t handles = port_slot_count();
    const Span *span = g_spans[group];
    const Span *last = span + g_span_count[group];
    uint32_t sum = 0;
    uint32_t word;

    for (; span < last; span++) {
        const uint8_t *at = span->at;
        const uint8_t *end = at + span->size / 4 * 4;

        for (; at < end; at += 4) {
            memcpy(&word, at, 4);
            if (word - (PORT_SLOT_BASE + 1) < handles) {
                word = 1; /* a handle, whatever its number is */
            }
            sum = (sum ^ word) * 0x9E3779B1u;
            sum ^= sum >> 15;
        }
        word = 0;
        memcpy(&word, at, span->size % 4);
        sum = mix(sum, word);
    }
    return sum;
}

/* ---- The checksum of the drawing ---- */

typedef struct {
    uintptr_t w0;
    uintptr_t w1;
} Command;

/* The display-list commands (F3DEX2) that bring data along: where it is in w1, and its size here in bytes. */
static uint32_t data_size(uint32_t w0) {
    switch (w0 >> 24) {
    case 0x01: /* G_VTX: vertices */
        return ((w0 >> 12) & 0xFF) * 16;
    case 0xDA: /* G_MTX: a matrix */
        return 64;
    case 0xDC: /* G_MOVEMEM: a viewport, a light or a matrix */
        return (((w0 >> 19) & 0x1F) + 1) * 8;
    default:
        return 0;
    }
}

static void add_data(const uint8_t *data, uint32_t size) {
    uint32_t i;

    for (i = 0; i < size; i += 4) {
        uint32_t word;

        memcpy(&word, data + i, 4);
        g_draw = mix(g_draw, word);
    }
}

static void add_list(const Command *list, uint32_t count, int depth) {
    uint32_t i;

    if (depth > 16) {
        port_fatal("match_log: the display lists call each other without end");
    }
    for (i = 0; i < count; i++) {
        const uint32_t w0 = (uint32_t)list[i].w0;
        const uintptr_t w1 = list[i].w1;
        const uint32_t operation = w0 >> 24;

        g_draw = mix(g_draw, w0);
        if (w1 <= UINT32_MAX) {
            g_draw = mix(g_draw, (uint32_t)w1); /* a number, or an N64 segment address */
        } else {
            add_data((const uint8_t *)w1, data_size(w0));
            if (operation == 0xDE) { /* G_DL: another list, instead of the rest of this one when w0 says so */
                add_list((const Command *)w1, UINT32_MAX, depth + 1);
                if (((w0 >> 16) & 0xFF) == 1) {
                    return;
                }
            }
        }
        if (operation == 0xDF) { /* G_ENDDL */
            return;
        }
    }
}

void match_log_draw(const void *commands, uint32_t count) {
    add_list(commands, count, 0);
}

/* ---- The file ---- */

int match_log_open(const char *path) {
    g_failed = 0;
    g_file = log_file_open(path, "match 1 %*s frame seed phase result men ring main draw%n");
    if (g_file != NULL && g_span_count[GROUP_MEN] == 0) {
        spans_make();
    }
    return g_file != NULL;
}

int match_log_close(void) {
    int i;

    if (g_file != NULL) {
        g_failed |= ferror(g_file) != 0;
        g_failed |= fclose(g_file) != 0;
        g_file = NULL;
    }
    for (i = 0; i < GROUPS; i++) {
        free(g_spans[i]);
        g_spans[i] = NULL;
        g_span_count[i] = 0;
    }
    return !g_failed;
}

void match_log_start(uint32_t number, const char *name) {
    int i;

    g_draw = 0;
    if (g_file == NULL) {
        return;
    }
    fprintf(g_file, "match %u %s\nframe seed phase result men ring main draw", number, name);
    for (i = 1; i <= 4; i++) {
        fprintf(g_file, " %d:id %d:state %d:anim %d:anim-frame %d:health", i, i, i, i, i);
        fprintf(g_file, " %d:x %d:y %d:z %d:turn", i, i, i, i);
    }
    fputc('\n', g_file);
}

static int16_t get16(const uint8_t *at) {
    int16_t value;

    memcpy(&value, at, sizeof(value));
    return value;
}

static int32_t get32(const uint8_t *at) {
    int32_t value;

    memcpy(&value, at, sizeof(value));
    return value;
}

static double get_float(const uint8_t *at) {
    float value;

    memcpy(&value, at, sizeof(value));
    return value;
}

void match_log_frame(uint32_t frame) {
    int i;

    if (g_file != NULL) {
        fprintf(g_file, "%u %08x %d %x %08x %08x %08x %08x", frame, D_80053780, D_801591FC,
                (unsigned)get32(D_800A10E4 + 8), group_sum(GROUP_MEN), group_sum(GROUP_RING), group_sum(GROUP_MAIN),
                g_draw);
        for (i = 0; i < 4; i++) {
            const uint8_t *man = D_80159990 + i * MAN_SIZE;

            if (get16(man + 0xA0) == -1) {
                fputs(" - - - - - - - - -", g_file);
            } else {
                fprintf(g_file, " %x %x %x %d %d %.2f %.2f %.2f %d", (unsigned)(uint16_t)get16(man + 0xA0),
                        (unsigned)get32(man + 0x14), (unsigned)(uint16_t)get16(man + 0xA6), get16(man + 0xA4),
                        get16(man + 0xAA), get_float(man + 0xFC), get_float(man + 0x100), get_float(man + 0x104),
                        (int)get32(man + 0x10C));
            }
        }
        fputc('\n', g_file);
        fflush(g_file); /* so that the log of a run that crashes has every frame before it */
    }
    g_draw = 0;
}
