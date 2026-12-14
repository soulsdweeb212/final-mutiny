/* res_convert: checks that the game sees the right numbers in the resources that the match program loads, once
 * src/res_convert.c has turned them into the PC's byte order.
 *
 * 1. Layouts: every resource of a kind has that kind's layout: sizes, counts, vertex numbers, the bits that make up an
 *    animation's poses, the offsets of the names. So a kind's ids in src/res_convert.c hold nothing else.
 * 2. Numbers: it loads each of them with the game's own loader, converts it as port_res_loaded does, and compares each
 *    number, read as the plain C integer that the game reads, with the one this test puts together from the ROM's
 *    bytes, which it unpacks itself. Every other byte must still be the ROM's.
 * 3. Readers: it runs the game's functions that read the resources, compiled for the PC, and the ROM's own instructions
 *    for the same functions in a small interpreter (n64.c), and compares what they leave (readers.c).
 *
 * It needs the ROM and the decompilation, so CI never runs it. Without a ROM it ends with exit code 77, which CTest
 * reports as skipped.
 *
 * Usage: res_convert [--all] [--fault NAME]
 * - --all decodes every pose of every animation, not at most three of each (a minute instead of seconds).
 * - --fault plants one mistake, which the test must report (tests.cmake runs each): none (nothing is converted), twice
 *   (everything is converted twice) and layout (one byte of a mesh changed) for parts 1 and 2; halves (the moves'
 *   32-bit words are turned as two 16-bit numbers), names (one offset is another name's), palettes (the palettes
 *   are converted too) and pose (one bit of each piece of an animation changed) for part 3, which then runs without the
 *   others.
 * Exit code: 0 passed, 1 failed, 2 wrong arguments, 77 skipped (no ROM). */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "n64.h"
#include "readers.h"
#include "res_convert.h"
#include "rom.h"

#define EXIT_SKIP 77
#define RES_BASE 0x001BD150u  /* port.h's ROM_RES_BASE and ROM_RES_TABLE */
#define RES_TABLE 0x016C31D8u

/* The faults of part 3 come last. */
typedef enum {
    FAULT_NO, FAULT_NONE, FAULT_TWICE, FAULT_LAYOUT, FAULT_HALVES, FAULT_NAMES, FAULT_PALETTES, FAULT_POSE
} Fault;

static Fault g_fault;
static Rom g_rom;

/* ---- What the game's files need from the port ---- */

_Noreturn void port_fatal(const char *fmt, ...) {
    va_list args;

    fflush(stdout);
    va_start(args, fmt);
    vfprintf(stderr, fmt, args);
    va_end(args);
    fputc('\n', stderr);
    exit(1);
}

static void swap2(uint8_t *p) {
    uint8_t t = p[0];

    p[0] = p[1];
    p[1] = t;
}

void port_res_loaded(uint32_t id, void *buf, int32_t size) {
    uint8_t *p = buf;
    int32_t i;

    if (g_fault == FAULT_NONE) {
        return;
    }
    res_convert(id, p, size);
    if (g_fault == FAULT_TWICE) {
        res_convert(id, p, size);
    } else if (g_fault == FAULT_HALVES && res_kind(id) == RES_MOVES) {
        for (i = 0x20; i < size; i += 0x24) {
            uint8_t t[2] = { p[i], p[i + 1] };

            memcpy(p + i, p + i + 2, 2);
            memcpy(p + i + 2, t, 2);
        }
    } else if (g_fault == FAULT_NAMES && res_kind(id) == RES_NAMES) {
        memcpy(p + 2 * 4, p + 2 * 3, 2);
    } else if (g_fault == FAULT_PALETTES && res_kind(id) == RES_PICTURE &&
               (size == 0x20 || size == 0x40 || size == 0x200)) {
        for (i = 0; i < size; i += 2) {
            swap2(p + i);
        }
    }
}

/* ---- Reporting ---- */

void check_value(Check *check, const char *where, uint32_t id, uint32_t place, uint32_t pc, uint32_t n64) {
    check->values++;
    if (pc != n64) {
        if (check->wrong++ < 3) {
            printf("  %s: 0x%X, place 0x%X: 0x%X on the PC, 0x%X on the N64\n", where, id, place, pc, n64);
        }
    }
}

int check_report(const Check *check) {
    printf("%s: %s: %u runs, %llu values, %llu different\n", check->wrong || !check->values ? "FAIL" : "ok",
           check->name, check->runs, check->values, check->wrong);
    fflush(stdout);
    return check->wrong != 0 || check->values == 0;
}

uint8_t *test_load(uint32_t id, int32_t *size) {
    GameResDesc desc;
    uint8_t *buf;

    func_80003BD0(&desc, (uint16_t)id);
    buf = port_heap_alloc((uint32_t)desc.size);
    D_800A945C++; /* as func_800007D4 counts it, because func_8000093C frees it */
    func_80003C94((uint16_t)id, buf);
    *size = desc.size;
    return buf;
}

/* ---- The test's own reading of the ROM ---- */

static uint32_t be(const uint8_t *p, int width) {
    uint32_t v = 0;
    int i;

    for (i = 0; i < width; i++) {
        v = v << 8 | p[i];
    }
    return v;
}

/* The resource's bytes as the ROM has them, unpacked: a flag byte for each 8 items, lowest bit first, 1 for a byte, 0
 * for a run of 3 to 18 earlier bytes, named by their place in a window of 0x1000 that the output fills from 0xFEE on.
 * Written from the format, without the game's unpacker. */
static uint8_t *read_resource(uint32_t id, uint32_t *size) {
    const uint8_t *entry = g_rom.data + RES_TABLE + 4 * (id - 1);
    uint32_t start = be(entry, 4), end = be(entry + 4, 4) & ~1u;
    const uint8_t *in = g_rom.data + RES_BASE + (start & ~1u);
    uint8_t window[0x1000] = { 0 };
    uint32_t place = 0xFEE, done = 0, flags = 0, bits = 0;
    uint8_t *out;

    *size = start & 1 ? be(in, 4) : end - start;
    out = malloc(*size + 1);
    if (out == NULL) {
        port_fatal("no memory");
    }
    if (!(start & 1)) {
        memcpy(out, in, *size);
        return out;
    }
    in += 4;
    while (done < *size) {
        uint32_t from, count;

        if (bits == 0) {
            flags = *in++;
            bits = 8;
        }
        if (flags & 1) {
            out[done++] = window[place] = *in++;
            place = (place + 1) & 0xFFF;
        } else {
            from = in[0] | (uint32_t)(in[1] & 0xF0) << 4;
            count = (in[1] & 0xFu) + 3;
            in += 2;
            while (count-- > 0 && done < *size) {
                out[done++] = window[place] = window[from];
                place = (place + 1) & 0xFFF;
                from = (from + 1) & 0xFFF;
            }
        }
        flags >>= 1;
        bits--;
    }
    return out;
}

/* ---- 1. Layouts ---- */

static int good_mesh(const uint8_t *b, uint32_t size) {
    uint32_t vertices = b[1] & 0x7F, triangles = b[2], from = 8 + 8 * vertices, i;

    if (vertices == 0 || triangles == 0 || size > 0x600 || size - (from + 3 * triangles) > 1) {
        return 0;
    }
    for (i = 0; i < 3 * triangles; i++) {
        if (b[from + i] >= vertices) {
            return 0;
        }
    }
    return 1;
}

static int good_picture(const uint8_t *b, uint32_t size) {
    uint32_t pixels = (b[0] + 1u) * (b[1] + 1u);

    if (size == 0x20 || size == 0x40 || size == 0x200 || size == 0x400) {
        return 1; /* a palette: any numbers will do */
    }
    /* 0x10B1 and 0x10ED say 8 bits and have 4. */
    return b[2] <= 1 && (size - 8 == pixels / (b[2] ? 1 : 2) || (b[2] && size - 8 == pixels / 2));
}

/* The head and whole poses. A pose is 19 entries: an angle word, and, when its bit 31 is set, a place behind it, 3
 * bytes with bit 30 set and 4 without (func_800135D0). */
static int good_animation(const uint8_t *b, uint32_t size) {
    uint32_t at, frames = be(b + 2, 2), poses = (size - 4) / 0x62;

    if ((size - 4) % 0x62 != 0 || poses < frames / 2 + 1 || poses > frames / 2 + 2) {
        return 0;
    }
    for (at = 4; at < size;) {
        uint32_t start = at;
        int entry;

        for (entry = 0; entry < 19; entry++) {
            at += 4 + (b[at] & 0x80 ? (b[at] & 0x40 ? 3 : 4) : 0);
        }
        if (at - start != 0x62) {
            return 0;
        }
    }
    return 1;
}

static int good_names(const uint8_t *b, uint32_t size) {
    uint32_t i;

    for (i = 0; i < 0x200; i++) {
        uint32_t at = be(b + 2 * i, 2);

        if (at != 0 && (at < 0x400 || at >= size || (at > 0x400 && b[at - 1] != 0))) {
            return 0; /* not in the strings, or not at the start of one */
        }
    }
    return b[size - 1] == 0;
}

static int good_moves(const uint8_t *b, uint32_t size) {
    uint32_t i;

    for (i = 0; i < size; i += 0x24) { /* small numbers, so one of the wrong width or order would be large */
        if (be(b + i, 2) != 0 || be(b + i + 2, 2) > 0xFF || be(b + i + 4, 2) > 0xFF || be(b + i + 0x1E, 2) != 0 ||
            be(b + i + 0x1C, 2) >= 0x858) { /* +0x1C is a move's number, or 0 */
            return 0;
        }
    }
    return size % 0x24 == 0;
}

/* 0x1F0 holds animation numbers from 0x3322 on, 0x1F1 rows of 0x1EF. */
static int good_numbers(uint32_t id, const uint8_t *b, uint32_t size) {
    uint32_t i, limit = id == 0x1F0 ? 0x4474 - 0x3322 : 0x12C60 / 0x24;

    for (i = 0; i < size; i += 2) {
        if (be(b + i, 2) >= limit) {
            return 0;
        }
    }
    return size == 0x8368;
}

static int good_layout(uint32_t id, ResKind kind, const uint8_t *b, uint32_t size) {
    switch (kind) {
    case RES_COSTUMES: return size == 260 * 0x26;
    case RES_FLAGS: return size == 0x858 / 4;
    case RES_BITS: return size >= 30 && size <= 184;
    case RES_ANIMATION_INFO: return size == 0x169B * 0x24;
    case RES_ANIMATION: return good_animation(b, size);
    case RES_FONT: return size == (id == 0x396 ? 0x8C4u : id == 0x4477 ? 0x1DA9u : id == 0x4993 ? 0xC00u : 0xD20u);
    case RES_MESH: return good_mesh(b, size);
    case RES_PICTURE: return good_picture(b, size);
    case RES_SONG: return be(b, 4) == 0x215;
    case RES_NAMES: return good_names(b, size);
    case RES_MOVES: return good_moves(b, size);
    case RES_NUMBERS: return good_numbers(id, b, size);
    default: return 0;
    }
}

/* ---- 2. Numbers ---- */

/* The width of the number that starts at place at of a resource, as the game's C declares it; 1 for a single byte. */
static int width_at(ResKind kind, uint32_t at) {
    switch (kind) {
    case RES_NAMES: return at < 0x400 ? 2 : 1;
    case RES_MOVES: return at % 0x24 < 6 || at % 0x24 == 0x1C ? 2 : at % 0x24 == 0x20 ? 4 : 1;
    case RES_NUMBERS: return 2;
    default: return 1;
    }
}

static uint32_t pc_number(const uint8_t *p, int width) {
    uint16_t half;
    uint32_t word;

    if (width == 1) {
        return *p;
    }
    if (width == 2) {
        memcpy(&half, p, 2);
        return half;
    }
    memcpy(&word, p, 4);
    return word;
}

static const char *const kNames[] = { "unsorted", "costumes", "flags", "bits", "animation info", "animations",
                                      "fonts", "meshes", "pictures", "songs", "names", "moves", "numbers" };
#define KINDS (sizeof(kNames) / sizeof(kNames[0]))

static int test_numbers(void) {
    static Check layouts = { "layouts of every sorted resource", 0, 0, 0 };
    static Check numbers = { "numbers after the conversion", 0, 0, 0 };
    uint32_t count[KINDS] = { 0 };
    unsigned long long wide[KINDS] = { 0 };
    uint32_t id, at;
    size_t i;

    for (id = 1; id <= GAME_RES_COUNT; id++) {
        int kind = (int)res_kind(id);
        uint32_t size;
        int32_t pc_size;
        uint8_t *rom, *pc;

        if (kind < 0 || kind >= (int)KINDS) {
            port_fatal("resource 0x%X has the unknown kind %d", id, (int)kind);
        }
        count[kind]++;
        if (kind == RES_UNSORTED) {
            continue;
        }
        rom = read_resource(id, &size);
        if (g_fault == FAULT_LAYOUT && id == 0x54B) {
            rom[size - 2] ^= 0x7F; /* a vertex number */
        }
        check_value(&layouts, kNames[kind], id, 0, (uint32_t)good_layout(id, (ResKind)kind, rom, size), 1);
        if (g_fault == FAULT_LAYOUT && id == 0x54B) {
            rom[size - 2] ^= 0x7F;
        }
        layouts.runs++;
        pc = test_load(id, &pc_size);
        check_value(&numbers, "size", id, 0, (uint32_t)pc_size, size);
        for (at = 0; at < size && (uint32_t)pc_size == size;) {
            int width = width_at((ResKind)kind, at);

            check_value(&numbers, kNames[kind], id, at, pc_number(pc + at, width), be(rom + at, width));
            wide[kind] += width > 1;
            at += (uint32_t)width;
        }
        numbers.runs++;
        func_8000093C(pc);
        free(rom);
    }
    for (i = 0; i < KINDS; i++) {
        printf("  %-14s %5u resources, %llu converted numbers\n", kNames[i], count[i], wide[i]);
    }
    return check_report(&layouts) + check_report(&numbers);
}

int main(int argc, char **argv) {
    static const char *const faults[] = { "", "none", "twice", "layout", "halves", "names", "palettes", "pose" };
    RomStatus status;
    int all = 0, failed, i;

    for (i = 1; i < argc; i++) {
        int f = 0;

        if (strcmp(argv[i], "--all") == 0) {
            all = 1;
            continue;
        }
        if (strcmp(argv[i], "--fault") == 0 && i + 1 < argc) {
            i++;
            for (f = FAULT_POSE; f > 0 && strcmp(argv[i], faults[f]) != 0; f--) {
            }
        }
        if (f == 0) {
            fprintf(stderr, "usage: res_convert [--all] [--fault none|twice|layout|halves|names|palettes|pose]\n");
            return 2;
        }
        g_fault = (Fault)f;
    }
    status = rom_load(rom_find(NULL), &g_rom);
    if (status != ROM_OK) {
        printf("SKIP: %s\n", rom_status_text(status));
        return EXIT_SKIP;
    }
    rom_attach(&g_rom);
    func_80003AB0();
    n64_start(&g_rom);
    failed = g_fault < FAULT_HALVES ? test_numbers() : 0;
    if (failed == 0) { /* with wrong numbers the game's functions would read outside their tables */
        failed = test_readers(all, g_fault == FAULT_POSE);
    }
    printf("%llu of the ROM's instructions run\n", n64_instructions());
    printf(failed ? "FAIL: %d checks failed\n" : "PASS: every check passed\n", failed);
    rom_free(&g_rom);
    return failed != 0;
}
