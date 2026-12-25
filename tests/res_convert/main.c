/* res_convert: checks that the game sees the right numbers in the resources that the match program and the developer
 * boot load, once src/res_convert.c has turned them into the PC's byte order.
 *
 * 1. Layouts: every resource of a kind has that kind's layout: sizes, counts, vertex numbers, the bits that make up an
 *    animation's poses, the offsets of the names. So a kind's ids in src/res_convert.c hold nothing else.
 * 2. Numbers: it loads each of them with the game's own loader, converts it as port_res_loaded does, and compares each
 *    number, read as the plain C integer that the game reads, with the one this test puts together from the ROM's
 *    bytes, which it unpacks itself. Every other byte must still be the ROM's.
 * 3. Readers: it runs the game's functions that read the resources, compiled for the PC, and the ROM's own instructions
 *    for the same functions in a small interpreter (n64.c), and compares what they leave: those of the match program
 *    (readers.c), then those of overlays 1 and 2 that the developer boot adds (boot_readers.c).
 * And the menus' backdrops (RES_BACKDROP_TILE), whose first ids it reads from overlay 3's table in the ROM: each
 * backdrop's 40 resources, with their sizes, and their palettes and texels as the ROM has them once loaded. Part 3
 * also runs overlay 5's readers of create-a-wrestler's lists and tables (editor_readers.c).
 *
 * It needs the ROM and the decompilation, so CI never runs it. Without a ROM it ends with exit code 77, which CTest
 * reports as skipped.
 *
 * Usage: res_convert [--all] [--fault NAME]
 * - --all decodes every pose of every animation, not at most three of each (a minute instead of seconds).
 * - --fault plants one mistake, which the test must report (tests.cmake runs each): none (nothing is converted), twice
 *   (everything is converted twice) and layout (one byte of a mesh changed) for parts 1 and 2; backdrops (the
 *   backdrops' palettes are turned as if they were numbers of a converted kind) for the backdrops; halves (the moves'
 *   32-bit words are turned as two 16-bit numbers), names (one offset is another name's), palettes (the palettes
 *   are converted too) and pose (one bit of each piece of an animation changed) for part 3, which then runs without
 *   parts 1 and 2 (the backdrops are checked with every fault); and for the developer boot's kinds, also part 3:
 *   sheets (the text sheets' offsets left as the ROM has them), pictures (the same for the "TEX" pictures' headers),
 *   frames (the same for the frame bank's offsets) and lists (the same for resources 0x68 and 0x69); and for
 *   create-a-wrestler's kind, also part 3: editor (its lists and tables turned as if they held 16-bit numbers).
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

/* The menus' backdrops (src/res_convert.c, RES_BACKDROP_TILE). */
#define BACKDROP_TABLE_ROM 0x000F0A10u /* overlay 3's D_80148DE0: its data starts at ROM 0xEFB10, address 0x80147EE0 */
#define BACKDROP_TABLE_ENTRIES 24      /* D_80148DE0's 16-bit entries, up to the display list that follows them */
#define BACKDROP_COUNT 16              /* its entries that are not 0 */
#define BACKDROP_TILES 40              /* the resources of one backdrop: 8 rows of 5 tiles */
#define BACKDROP_PALETTE_SIZE 0x20     /* 16 colours of 16 bits, before the first tile */
#define BACKDROP_TILE_SIZE 0x3C0       /* one tile: 64 by 30 texels of 4 bits */

/* The faults of part 3 come last, from FAULT_HALVES on. */
typedef enum {
    FAULT_NO,
    FAULT_NONE,
    FAULT_TWICE,
    FAULT_LAYOUT,
    FAULT_BACKDROPS,
    FAULT_HALVES,
    FAULT_NAMES,
    FAULT_PALETTES,
    FAULT_POSE,
    FAULT_SHEETS,
    FAULT_PICTURES,
    FAULT_FRAMES,
    FAULT_LISTS,
    FAULT_EDITOR,
    FAULT_COUNT
} Fault;

/* The names of the faults for --fault, in the order of Fault. */
static const char *const kFaultNames[FAULT_COUNT] = { "",         "none", "twice",  "layout",   "backdrops",
                                                      "halves",   "names", "palettes", "pose", "sheets",
                                                      "pictures", "frames", "lists", "editor" };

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

/* Whether the fault leaves the developer boot's kind of resource id as the ROM has it. */
static int undoes_conversion(Fault fault, uint32_t id) {
    ResKind kind = res_kind(id);

    switch (fault) {
    case FAULT_SHEETS:
        return kind == RES_TEXT_SHEET;
    case FAULT_PICTURES:
        return kind == RES_MENU_PICTURE;
    case FAULT_FRAMES:
        return kind == RES_FRAME_BANK;
    case FAULT_LISTS:
        return id == 0x68 || id == 0x69;
    default:
        return 0;
    }
}

/* The test reads the ROM, never the game's archive: the loader always reads the ROM itself. */
int32_t port_res_read(uint32_t id, void *buf, int32_t size) {
    (void)id;
    (void)buf;
    (void)size;
    return 0;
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
    } else if (g_fault == FAULT_BACKDROPS && res_kind(id) == RES_BACKDROP_TILE &&
               size == BACKDROP_PALETTE_SIZE + BACKDROP_TILE_SIZE) {
        for (i = 0; i < BACKDROP_PALETTE_SIZE; i += 2) {
            swap2(p + i); /* the palette's colours turned, as if they were plain numbers */
        }
    } else if (g_fault == FAULT_EDITOR && res_kind(id) == RES_EDITOR_TABLE) {
        for (i = 0; i + 1 < size; i += 2) {
            swap2(p + i); /* turned as if the table held 16-bit numbers */
        }
    } else if (undoes_conversion(g_fault, id)) {
        res_convert(id, p, size); /* a second conversion turns the numbers back to the ROM's order */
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
    int severalOf4Bits;

    if (size == 0x20 || size == 0x40 || size == 0x200 || size == 0x400) {
        return 1; /* a palette: any numbers will do */
    }
    /* Overlay 5's backgrounds and letters hold more 4-bit texels than their header says, a whole number of pictures of
     * its size (src/res_convert.c, RES_PICTURE). */
    severalOf4Bits = b[2] == 0 && size > 8 && (size - 8) % (pixels / 2) == 0;
    /* 0x10B1 and 0x10ED say 8 bits and have 4. */
    return b[2] <= 1 && (size - 8 == pixels / (b[2] ? 1 : 2) || (b[2] && size - 8 == pixels / 2) || severalOf4Bits);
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

/* 0x1F0 holds animation numbers from 0x3322 on, 0x1F1 rows of 0x1EF, 0x69 text numbers of the banks 0x6A to 0x6E
 * (bank << 9 | entry), and 0x68 places in 0x69 (and a few counts, all smaller). */
static int good_numbers(uint32_t id, const uint8_t *b, uint32_t size) {
    uint32_t i, limit;

    if (id == 0x68) {
        limit = 0x8368 / 2;
    } else if (id == 0x69) {
        limit = 5 << 9;
    } else if (id == 0x1F0) {
        limit = 0x4474 - 0x3322;
    } else {
        limit = 0x12C60 / 0x24;
    }
    for (i = 0; i < size; i += 2) {
        if (be(b + i, 2) >= limit) {
            return 0;
        }
    }
    return size == (id == 0x68 ? 0x1060u : 0x8368u);
}

/* How many 16-bit offsets the table at the start of a text sheet has: up to the first text, where the first offset
 * points; bank 0x6F has 0x100, then 0x100 bytes that are not offsets. */
static uint32_t text_sheet_offsets(uint32_t id, const uint8_t *b) {
    if (id == 0x6F) {
        return 0x100;
    }
    return be(b, 2) / 2;
}

/* Every offset is 0 or the start of a text behind the table, and the last text ends the resource. */
static int good_text_sheet(uint32_t id, const uint8_t *b, uint32_t size) {
    uint32_t count = text_sheet_offsets(id, b);
    uint32_t tableEnd = be(b, 2);
    uint32_t i;

    if (tableEnd < 2 * count || tableEnd >= size) {
        return 0;
    }
    for (i = 0; i < count; i++) {
        uint32_t at = be(b + 2 * i, 2);

        if (at != 0 && (at < tableEnd || at >= size || (at > tableEnd && b[at - 1] != 0))) {
            return 0;
        }
    }
    return b[size - 1] == 0;
}

/* "TEX", a zero byte, 4 or 8 bits per texel with a palette of 16 or 256 entries, four zero bytes, and the size that
 * the header gives. */
static int good_menu_picture(const uint8_t *b, uint32_t size) {
    uint32_t width = be(b + 4, 2);
    uint32_t height = be(b + 6, 2);
    uint32_t bits = b[8];
    uint32_t colours = be(b + 0xA, 2);
    int goodDepth = (bits == 4 && colours == 16) || (bits == 8 && colours == 256);

    if (size < 0x10 || memcmp(b, "TEX", 4) != 0 || be(b + 0xC, 4) != 0 || !goodDepth) {
        return 0;
    }
    return size == 0x10 + 2 * colours + width * height * bits / 8;
}

/* A count of 4 (most significant byte first), four offsets to frames of 0x800 bytes, the first after the table. */
static int good_frame_bank(const uint8_t *b, uint32_t size) {
    uint32_t frame;

    if (be(b, 4) != 4) {
        return 0;
    }
    for (frame = 0; frame < 4; frame++) {
        if (be(b + 4 + 4 * frame, 4) != 0x18 + 0x800 * frame) {
            return 0;
        }
    }
    return size == 0x18 + 4 * 0x800;
}

/* Rows of three 16-bit numbers; the last is three -1s. */
static int good_unlocks(const uint8_t *b, uint32_t size) {
    return size >= 6 && size % 6 == 0 && be(b + size - 6, 4) == 0xFFFFFFFFu && be(b + size - 2, 2) == 0xFFFF;
}

/* ---- Create-a-wrestler's lists and tables (RES_EDITOR_TABLE): each walked as its readers walk it ---- */

/* The place after the string that starts at at, or size when it has no end inside the resource. */
static uint32_t after_name(const uint8_t *b, uint32_t size, uint32_t at) {
    while (at < size && b[at] != 0) {
        at++;
    }
    return at < size ? at + 1 : size + 1;
}

/* 0x4A53 to 0x4A55: a count, then a byte and a name for each entry. Returns the place after the last. */
static uint32_t walk_names(const uint8_t *b, uint32_t size) {
    uint32_t at = 1;
    uint32_t entry;

    for (entry = 0; entry < b[0] && at <= size; entry++) {
        at = after_name(b, size, at + 1);
    }
    return at;
}

/* 0x4A56 to 0x4A67: a count and a byte, then for each group a name, its number of items and two bytes, then for each
 * item a byte, a name and two bytes. */
static uint32_t walk_settings(const uint8_t *b, uint32_t size) {
    uint32_t at = 2;
    uint32_t group;
    uint32_t item;

    for (group = 0; group < b[0] && at <= size; group++) {
        uint32_t items;

        at = after_name(b, size, at);
        if (at >= size) {
            return size + 1;
        }
        items = b[at];
        at += 3;
        for (item = 0; item < items && at <= size; item++) {
            at = after_name(b, size, at + 1) + 2;
        }
    }
    return at;
}

/* 0x4AA9 to 0x4AAB: a count, then for each entry a 32-bit number, two bytes, two 16-bit numbers, a name and a text. */
static uint32_t walk_shop(const uint8_t *b, uint32_t size) {
    uint32_t at = 1;
    uint32_t entry;

    for (entry = 0; entry < b[0] && at <= size; entry++) {
        at = after_name(b, size, after_name(b, size, at + 10));
    }
    return at;
}

/* 0x4B79 to 0x4C02: a count, then for each move a byte, five 16-bit numbers and a name. */
static uint32_t walk_moves(const uint8_t *b, uint32_t size) {
    uint32_t at = 1;
    uint32_t move;

    for (move = 0; move < b[0] && at <= size; move++) {
        at = after_name(b, size, at + 11);
    }
    return at;
}

/* The walk of each kind of table must end at the resource's end, or one byte before it (a byte that fills it to an
 * even size); 0x4AAC is rows of 12 bytes and 0x49B4 a count and entries of 5 bytes. */
static int good_editor_table(uint32_t id, const uint8_t *b, uint32_t size) {
    uint32_t end;

    if (id == 0x49B4) {
        end = 1 + 5 * (uint32_t)b[0];
    } else if (id == 0x4AAC) {
        return size % 12 == 0;
    } else if (id <= 0x4A55) {
        end = walk_names(b, size);
    } else if (id <= 0x4A67) {
        end = walk_settings(b, size);
    } else if (id <= 0x4AAB) {
        end = walk_shop(b, size);
    } else {
        end = walk_moves(b, size);
    }
    return end <= size && size - end <= 1;
}

/* The size of each font: glyphs or small pictures, and 0x1DA's 0x24 bytes before its 0x51 glyphs of 0x120. */
static uint32_t font_size(uint32_t id) {
    if (id == 0x396) {
        return 0x8C4;
    }
    if (id == 0x1DA) {
        return 0x24 + 0x51 * 0x120;
    }
    if (id == 0x4993) {
        return 0xC00;
    }
    if (id == 0x4477 || (id >= 0x447A && id <= 0x4482)) {
        return 0x1DA9;
    }
    return 0xD20;
}

static int good_layout(uint32_t id, ResKind kind, const uint8_t *b, uint32_t size) {
    switch (kind) {
    case RES_COSTUMES: return size == 260 * 0x26;
    case RES_FLAGS: return size == 0x858 / 4;
    case RES_BITS: return size >= 30 && size <= 184;
    case RES_ANIMATION_INFO: return size == 0x169B * 0x24;
    case RES_ANIMATION: return good_animation(b, size);
    case RES_FONT: return size == font_size(id);
    case RES_UNLOCKS: return good_unlocks(b, size);
    case RES_EDITOR_TABLE: return good_editor_table(id, b, size);
    case RES_MESH: return good_mesh(b, size);
    case RES_PICTURE: return good_picture(b, size);
    case RES_TEXELS: return size == 0x800 || size == 0x400;
    case RES_BACKDROP_TILE: return size == BACKDROP_TILE_SIZE || size == BACKDROP_PALETTE_SIZE + BACKDROP_TILE_SIZE;
    case RES_SONG: return be(b, 4) == 0x215;
    case RES_NAMES: return good_names(b, size);
    case RES_MOVES: return good_moves(b, size);
    case RES_NUMBERS: return good_numbers(id, b, size);
    case RES_TEXT_SHEET: return good_text_sheet(id, b, size);
    case RES_MENU_PICTURE: return good_menu_picture(b, size);
    case RES_FRAME_BANK: return good_frame_bank(b, size);
    default: return 0;
    }
}

/* ---- 2. Numbers ---- */

/* The width of the number that starts at place at of resource id, as the game's C declares it; 1 for a single byte.
 * rom is the resource as the ROM has it. */
static int width_at(ResKind kind, uint32_t id, const uint8_t *rom, uint32_t at) {
    switch (kind) {
    case RES_NAMES: return at < 0x400 ? 2 : 1;
    case RES_MOVES: return at % 0x24 < 6 || at % 0x24 == 0x1C ? 2 : at % 0x24 == 0x20 ? 4 : 1;
    case RES_NUMBERS: return 2;
    case RES_TEXT_SHEET: return at < 2 * text_sheet_offsets(id, rom) ? 2 : 1;
    case RES_MENU_PICTURE: return at == 4 || at == 6 || at == 0xA ? 2 : 1;
    case RES_FRAME_BANK: return at >= 4 && at < 4 + 4 * 4 ? 4 : 1;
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

/* The kinds' names, in the order of ResKind. */
static const char *const kNames[] = { "unsorted",   "costumes", "flags",  "bits",          "animation info",
                                      "animations", "fonts",    "unlocks", "editor tables", "meshes",  "pictures",
                                      "texels",     "backdrop tiles", "songs", "names",    "moves",
                                      "numbers",    "text sheets", "menu pictures", "frame banks" };
#define KINDS (sizeof(kNames) / sizeof(kNames[0]))
_Static_assert(KINDS == RES_FRAME_BANK + 1, "kNames has a name for each ResKind");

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
            int width = width_at((ResKind)kind, id, rom, at);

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

/* ---- The menus' backdrops ---- */

/* Overlay 3's table D_80148DE0 holds the first resource id of each backdrop. For each one, this check takes its 40
 * resources: each must have the kind RES_BACKDROP_TILE and the size of its place (the first: the palette and a tile;
 * the others: a tile). Once loaded by the game's loader and passed through port_res_loaded, the palette's colours, read
 * big-endian as LibUltraShip reads them, and the texels must still be the ROM's. And no other resource may have the
 * kind. */
static int test_menu_backdrops(void) {
    static Check check = { "menu backdrops", 0, 0, 0 };
    const uint8_t *table = g_rom.data + BACKDROP_TABLE_ROM;
    uint32_t backdrops = 0;
    uint32_t resourcesOfKind = 0;
    uint32_t entry;
    uint32_t tile;
    uint32_t id;
    uint32_t at;

    for (entry = 0; entry < BACKDROP_TABLE_ENTRIES; entry++) {
        uint32_t firstId = be(table + 2 * entry, 2);

        if (firstId == 0) {
            continue;
        }
        backdrops++;
        for (tile = 0; tile < BACKDROP_TILES; tile++) {
            uint32_t paletteSize = tile == 0 ? BACKDROP_PALETTE_SIZE : 0;
            uint32_t romSize;
            int32_t pcSize;
            uint8_t *rom;
            uint8_t *pc;
            int isBackdrop;

            id = firstId + tile;
            isBackdrop = res_kind(id) == RES_BACKDROP_TILE;
            check_value(&check, "kind", id, 0, (uint32_t)isBackdrop, 1);
            rom = read_resource(id, &romSize);
            check_value(&check, "size in the ROM", id, 0, romSize, paletteSize + BACKDROP_TILE_SIZE);
            pc = test_load(id, &pcSize);
            check_value(&check, "size once loaded", id, 0, (uint32_t)pcSize, romSize);
            if ((uint32_t)pcSize == romSize) {
                for (at = 0; at < paletteSize; at += 2) {
                    check_value(&check, "palette", id, at, be(pc + at, 2), be(rom + at, 2));
                }
                for (at = paletteSize; at < romSize; at++) {
                    check_value(&check, "texels", id, at, pc[at], rom[at]);
                }
            }
            check.runs++;
            func_8000093C(pc);
            free(rom);
        }
    }
    check_value(&check, "backdrops in D_80148DE0", 0, 0, backdrops, BACKDROP_COUNT);
    for (id = 1; id <= GAME_RES_COUNT; id++) {
        if (res_kind(id) == RES_BACKDROP_TILE) {
            resourcesOfKind++;
        }
    }
    check_value(&check, "resources of the kind", 0, 0, resourcesOfKind, backdrops * BACKDROP_TILES);
    return check_report(&check);
}

int main(int argc, char **argv) {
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
            for (f = FAULT_COUNT - 1; f > 0 && strcmp(argv[i], kFaultNames[f]) != 0; f--) {
            }
        }
        if (f == 0) {
            fprintf(stderr, "usage: res_convert [--all] [--fault none|twice|layout|backdrops|halves|names|palettes|"
                            "pose|sheets|pictures|frames|lists|editor]\n");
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
    failed += test_menu_backdrops();
    if (failed == 0) { /* with wrong numbers the game's functions would read outside their tables */
        failed = test_readers(all, g_fault == FAULT_POSE);
        failed += test_boot_readers();
        failed += test_editor_readers();
    }
    printf("%llu of the ROM's instructions run\n", n64_instructions());
    printf(failed ? "FAIL: %d checks failed\n" : "PASS: every check passed\n", failed);
    rom_free(&g_rom);
    return failed != 0;
}
