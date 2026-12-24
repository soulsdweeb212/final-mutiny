/* The controllers of the developer match (src/dev/dev_pads.h): pad files to record and replay, the pad script, the pad
 * bot and the window's controllers. dev_match.c's read_pads decides which of them fill the pads, and in which order.
 *
 * Replaying the reads in order gives the game the same pads at the same moments, whatever the timing of the run. The
 * frame in each record lets the replay find out when it is out of step with the game, and lets a tool give the original
 * game the same pads in the same reads.
 *
 * Adapted from Turnbuckle Dive's src/dev/dev_pads.c (MIT, Copyright (c) 2026 soulsdweeb212). */
#include "dev/dev_pads.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "log_file.h"

#define MAGIC "FMPADS01"
#define MAGIC_SIZE 8
#define RECORD_SIZE 24
#define ANY_FRAME 0xFFFFFFFFu

static GamePad g_window[4];

/* The replayed file, read whole at the start: its records, and the next one. */
static uint8_t *g_replay;
static uint32_t g_replay_count;
static uint32_t g_replay_next;
static int g_replaying;

static FILE *g_record;
static int g_record_failed;

/* The pad script: each line's first frame, frame count, controller, buttons and stick. */
typedef struct {
    uint32_t frame, frames;
    int pad;
    uint16_t buttons;
    int has_x, has_y;
    int8_t x, y;
} ScriptPress;
static ScriptPress *g_script;
static size_t g_script_count;
static unsigned g_script_pads; /* bit n: the script plays controller n + 1 */

/* The pad bot: its random numbers and, for each controller, the stick and how long it is still held. */
static int g_bot;
static uint32_t g_bot_random;
static int8_t g_bot_stick[4][2];
static uint32_t g_bot_hold[4];

/* ---- The window ---- */

void dev_pads_set_window(int channel, uint16_t buttons, int8_t stick_x, int8_t stick_y) {
    if (channel >= 0 && channel < 4) {
        g_window[channel].buttons = buttons;
        g_window[channel].stick_x = stick_x;
        g_window[channel].stick_y = stick_y;
    }
}

void dev_pads_window(GamePad pads[4]) {
    memcpy(pads, g_window, sizeof(g_window));
}

int dev_pads_window_owns_ports(void) {
    return !g_replaying && g_record == NULL && g_script_pads == 0 && !g_bot;
}

/* ---- The script ---- */

/* Reads one INPUT of a line into *press. Returns 0 if it is none. */
static int script_input(const char *name, ScriptPress *press) {
    static const struct {
        const char *name;
        uint16_t bits;
    } kNames[] = { { "A", 0x8000 },     { "B", 0x4000 },     { "Z", 0x2000 },     { "START", 0x1000 },
                   { "DUP", 0x0800 },   { "DDOWN", 0x0400 }, { "DLEFT", 0x0200 }, { "DRIGHT", 0x0100 },
                   { "L", 0x0020 },     { "R", 0x0010 },     { "CUP", 0x0008 },   { "CDOWN", 0x0004 },
                   { "CLEFT", 0x0002 }, { "CRIGHT", 0x0001 }, { "NONE", 0 } };
    size_t k;

    if ((name[0] == 'X' || name[0] == 'Y') && name[1] == '=') {
        char *end;
        long value = strtol(name + 2, &end, 10);

        if (name[2] == '\0' || *end != '\0' || value < -128 || value > 127) {
            return 0;
        }
        if (name[0] == 'X') {
            press->has_x = 1;
            press->x = (int8_t)value;
        } else {
            press->has_y = 1;
            press->y = (int8_t)value;
        }
        return 1;
    }
    for (k = 0; k < sizeof(kNames) / sizeof(kNames[0]); k++) {
        if (strcmp(kNames[k].name, name) == 0) {
            press->buttons |= kNames[k].bits;
            return 1;
        }
    }
    return 0;
}

static int script_load(const char *path, char *why, size_t size) {
    FILE *f = fopen(path, "r");
    char line[256];
    unsigned n = 0;

    if (f == NULL) {
        snprintf(why, size, "%s: %s", path, strerror(errno));
        return 0;
    }
    while (fgets(line, sizeof(line), f) != NULL) {
        char inputs[128], more[2];
        unsigned frame, frames = 1, pad = 1;
        char *hash = strchr(line, '#');
        ScriptPress press;
        int got;

        n++;
        if (hash != NULL) {
            *hash = '\0';
        }
        if (line[strspn(line, " \t\r\n")] == '\0') {
            continue;
        }
        got = sscanf(line, "%u %127s %u %u %1s", &frame, inputs, &frames, &pad, more);
        if (got < 2 || got > 4 || frames == 0 || pad < 1 || pad > 4) {
            snprintf(why, size, "%s, line %u: a line is FRAME INPUTS [FRAMES [PAD]], with PAD 1 to 4", path, n);
            fclose(f);
            return 0;
        }
        memset(&press, 0, sizeof(press));
        press.frame = frame;
        press.frames = frames;
        press.pad = (int)pad - 1;
        for (char *name = strtok(inputs, "+"); name != NULL; name = strtok(NULL, "+")) {
            if (!script_input(name, &press)) {
                snprintf(why, size, "%s, line %u: \"%s\" is no button, nor X=N or Y=N from -128 to 127", path, n,
                         name);
                fclose(f);
                return 0;
            }
        }
        if (g_script_count % 64 == 0) {
            ScriptPress *grown = realloc(g_script, (g_script_count + 64) * sizeof(*g_script));

            if (grown == NULL) {
                port_fatal("dev-match: no memory for the pad script");
            }
            g_script = grown;
        }
        g_script[g_script_count++] = press;
        g_script_pads |= 1u << press.pad;
    }
    fclose(f);
    if (g_script_count == 0) {
        snprintf(why, size, "%s: the pad script has no press", path);
        return 0;
    }
    return 1;
}

int dev_pads_scripted(int pad) {
    return (g_script_pads >> pad) & 1;
}

void dev_pads_script(uint32_t frame, GamePad pads[4]) {
    size_t i;
    int k;

    for (k = 0; k < 4; k++) {
        if (dev_pads_scripted(k)) {
            memset(&pads[k], 0, sizeof(pads[k]));
        }
    }
    for (i = 0; i < g_script_count; i++) {
        const ScriptPress *p = &g_script[i];

        if (frame >= p->frame && frame - p->frame < p->frames) {
            pads[p->pad].buttons |= p->buttons;
            if (p->has_x) {
                pads[p->pad].stick_x = p->x;
            }
            if (p->has_y) {
                pads[p->pad].stick_y = p->y;
            }
        }
    }
}

/* ---- The files ---- */

static int replay_load(const char *path, char *why, size_t size) {
    FILE *f = fopen(path, "rb");
    uint8_t *data = NULL;
    size_t length = 0;
    size_t room = 0;

    if (f == NULL) {
        snprintf(why, size, "%s: %s", path, strerror(errno));
        return 0;
    }
    for (;;) {
        size_t got;

        if (length == room) {
            uint8_t *grown = realloc(data, room + 65536);

            if (grown == NULL) {
                port_fatal("dev-match: no memory for the pad file");
            }
            data = grown;
            room += 65536;
        }
        got = fread(data + length, 1, room - length, f);
        length += got;
        if (got == 0) {
            break;
        }
    }
    fclose(f);
    if (length < MAGIC_SIZE || memcmp(data, MAGIC, MAGIC_SIZE) != 0 || (length - MAGIC_SIZE) % RECORD_SIZE != 0) {
        snprintf(why, size, "%s is no pad file: --record-pads writes one", path);
        free(data);
        return 0;
    }
    g_replay = data;
    g_replay_count = (uint32_t)((length - MAGIC_SIZE) / RECORD_SIZE);
    g_replaying = 1;
    return 1;
}

int dev_pads_open(const char *replay, const char *record, const char *script, int bot, char *why, size_t size) {
    g_bot = bot;
    if (replay != NULL && !replay_load(replay, why, size)) {
        return 0;
    }
    if (script != NULL && !script_load(script, why, size)) {
        return 0;
    }
    if (record != NULL) {
        g_record = log_file_open(record, MAGIC "%n");
        if (g_record == NULL) {
            snprintf(why, size, "%s: %s", record, log_file_error());
            return 0;
        }
        g_record_failed = fwrite(MAGIC, MAGIC_SIZE, 1, g_record) != 1;
    }
    return 1;
}

int dev_pads_close(void) {
    int ok = 1;

    if (g_record != NULL) {
        ok = !g_record_failed && fclose(g_record) == 0;
        g_record = NULL;
    }
    free(g_replay);
    free(g_script);
    g_replay = NULL;
    g_replay_count = g_replay_next = 0;
    g_replaying = 0;
    g_script = NULL;
    g_script_count = 0;
    g_script_pads = 0;
    g_bot = 0;
    g_bot_random = 0;
    g_record_failed = 0;
    memset(g_window, 0, sizeof(g_window));
    return ok;
}

int dev_pads_replaying(void) {
    return g_replaying;
}

void dev_pads_match_start(void) {
    if (g_replay_next == g_replay_count) {
        g_replay_next = 0;
    }
}

static uint32_t get32(const uint8_t *at) {
    return (uint32_t)at[0] | (uint32_t)at[1] << 8 | (uint32_t)at[2] << 16 | (uint32_t)at[3] << 24;
}

int dev_pads_replay(uint32_t frame, GamePad pads[4], unsigned *plugged, char *why, size_t size) {
    const uint8_t *at;
    uint32_t wanted;
    int k;

    if (g_replay_next == g_replay_count) {
        snprintf(why, size, "the pad file has ended after %u reads, and the game reads on", g_replay_count);
        return 0;
    }
    at = g_replay + MAGIC_SIZE + (size_t)g_replay_next * RECORD_SIZE;
    wanted = get32(at);
    if (wanted != ANY_FRAME && wanted != frame) {
        snprintf(why, size, "the pad file is out of step: its read %u is for frame %u, and the game reads at frame %u "
                            "(was it recorded with other options?)", g_replay_next + 1, wanted, frame);
        return 0;
    }
    *plugged = at[4] & 0xF;
    for (k = 0; k < 4; k++) {
        const uint8_t *pad = at + 8 + 4 * k;

        pads[k].buttons = (uint16_t)(pad[0] | pad[1] << 8);
        pads[k].stick_x = (int8_t)pad[2];
        pads[k].stick_y = (int8_t)pad[3];
    }
    g_replay_next++;
    return 1;
}

uint32_t dev_pads_replay_left(void) {
    return g_replay_count - g_replay_next;
}

void dev_pads_record(uint32_t frame, unsigned plugged, const GamePad pads[4]) {
    uint8_t e[RECORD_SIZE];
    int k;

    if (g_record == NULL) {
        return;
    }
    memset(e, 0, sizeof(e));
    e[0] = (uint8_t)(frame & 0xFF);
    e[1] = (uint8_t)(frame >> 8 & 0xFF);
    e[2] = (uint8_t)(frame >> 16 & 0xFF);
    e[3] = (uint8_t)(frame >> 24);
    e[4] = (uint8_t)(plugged & 0xF);
    for (k = 0; k < 4; k++) {
        uint8_t *pad = e + 8 + 4 * k;

        pad[0] = (uint8_t)(pads[k].buttons & 0xFF);
        pad[1] = (uint8_t)(pads[k].buttons >> 8);
        pad[2] = (uint8_t)pads[k].stick_x;
        pad[3] = (uint8_t)pads[k].stick_y;
    }
    if (fwrite(e, RECORD_SIZE, 1, g_record) != 1) {
        g_record_failed = 1;
    }
}

/* ---- The pad bot ---- */

static uint32_t bot_random(void) {
    uint32_t x = g_bot_random;

    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    g_bot_random = x;
    return x;
}

void dev_pads_bot_start(uint32_t seed) {
    g_bot_random = seed != 0 ? seed : 1;
    memset(g_bot_stick, 0, sizeof(g_bot_stick));
    memset(g_bot_hold, 0, sizeof(g_bot_hold));
}

/* As Turnbuckle Dive's bot: the stick held in one of eight directions (or let go) for 10 to 40 reads at a time, and now
 * and then a press of A, B, R, Z, L or a C button. Never Start, which pauses, and never two buttons at once, so never Z
 * with a C button, which can hand a man over to the computer (func_80118368). */
void dev_pads_bot(int pad, GamePad *state) {
    static const uint16_t kPresses[] = { 0x8000, 0x8000, 0x8000, 0x4000, 0x4000, 0x4000, 0x0010,
                                         0x2000, 0x0020, 0x0008, 0x0004, 0x0002, 0x0001 };
    static const int8_t kDirections[9][2] = { { 0, 0 },    { 0, 80 },   { 56, 56 },   { 80, 0 },  { 56, -56 },
                                              { 0, -80 }, { -56, -56 }, { -80, 0 }, { -56, 56 } };

    if (g_bot_hold[pad] == 0) {
        const unsigned d = bot_random() % 9;

        g_bot_stick[pad][0] = kDirections[d][0];
        g_bot_stick[pad][1] = kDirections[d][1];
        g_bot_hold[pad] = 10 + bot_random() % 31;
    }
    g_bot_hold[pad]--;
    state->stick_x = g_bot_stick[pad][0];
    state->stick_y = g_bot_stick[pad][1];
    state->buttons = 0;
    if (bot_random() % 12 == 0) {
        state->buttons = kPresses[bot_random() % (sizeof(kPresses) / sizeof(kPresses[0]))];
    }
}

/* ---- Random buttons ---- */

#define PAD_START 0x1000

/* The next random number for the buttons: a linear congruential generator, as the C library's example has it. */
static uint32_t random_number(uint32_t *state) {
    *state = *state * 1103515245u + 12345u;
    return *state >> 8;
}

void dev_pads_random(uint32_t *state, GamePad pads[4], int with_start) {
    int i;

    for (i = 0; i < 4; i++) {
        pads[i].buttons = random_number(state) % 3 != 0 ? 0 : (uint16_t)(1u << (random_number(state) % 16));
        if (!with_start) {
            pads[i].buttons &= (uint16_t)~PAD_START;
        }
        pads[i].stick_x = (int8_t)(random_number(state) % 3 != 0 ? 0 : (int)(random_number(state) % 160) - 80);
        pads[i].stick_y = (int8_t)(random_number(state) % 3 != 0 ? 0 : (int)(random_number(state) % 160) - 80);
    }
}
