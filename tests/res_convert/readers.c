/* Runs the game's functions that read resources, compiled for the PC, beside the ROM's own instructions for the same
 * functions (n64.c), and compares their results number by number (readers.h). It is compiled with the game's headers
 * and settings, like a game file, because the functions work on the game's records.
 *
 * The game's variables that these functions use are defined here, so that the test needs no other part of the game:
 * those that the N64 takes from its ROM are filled from the player's ROM (fill_variables), the rest start as zeros. */
#include "common.h"

#include "n64.h"
#include "readers.h"
#include "res_convert.h"

/* ---- The game's functions that port_decls.h does not declare ---- */

void bzero(void *to, s32 size);
void func_8000C02C(void *part, u8 *mesh);
void func_800119A4(void);
void func_80011B68(void);
void func_80011BD8(void *out, s16 id);
void func_80012B24(s16 channel);
void func_80013234(s16 channel);
void func_8000B1FC(void);
void func_800DC5A8(void *part, void *out);
s32 func_800E1658(u8 *picture, s32 x, u8 c);
s32 func_800E175C(u8 c);
s32 func_80008594(u8 *chr, s32 flags);

/* ---- The game's variables ---- */

u32 *D_80062C10;                    /* the resource table and the sizes (func_80003AB0) */
u32 *D_80062C14;
s32 D_800A945C;
u8 D_800457C0[0x80];                /* the characters of the fonts */
u8 D_80045880[0x40];                /* glyphs for a character that is in no font */
u8 D_800458C0[0x80];
u8 D_80064260[0xD20];               /* the three fonts */
u8 D_80065060[0xD20];
u8 D_80065E60[0x1DA9];
u8 D_80069661;                      /* the colour that func_80008AEC draws with */
u8 *D_80047EA4;                     /* the names (func_8000B1FC) */
s32 D_80047FF4;                     /* 1 until func_800119A4 has run */
struct P4 *D_8006A220;              /* the animations' heads (func_800119A4) */
u8 *D_8006A224;                     /* their rows (func_80011B68) */
AnimChannel D_80069F20[4];
f32 D_80069F10[3];
u8 D_800A1130[4][23][0x7C];         /* the poses */
s16 D_80063554;                     /* bits_read's place */
s16 D_80063556;
s16 *D_800442DC[2];                 /* func_8013CBAC's tables */
s16 D_800442E4[138];
s16 *D_80045500[138];
s16 D_8014DCE0[0x2A];
s16 D_8014DD34[0x7C];
u8 D_8014DE2C[0x88];
u8 D_8014DEB4[0x100];
s16 D_80162A90[0x41B4];             /* resource 0x1F1 */
s16 D_8015A700[0x41B4];             /* resource 0x1F0 */
struct Move *D_8016B344;            /* resource 0x1EF */
s16 D_8008FA70[4][0x224];
u8 D_8009FF78[0x18 + 4 * 0x448];
s8 D_800A5720[4][0x224];
u8 D_800AA050[0x40 + 4 * 0x4D10];
f64 D_80055B30, D_80055B40, D_80055B48;
u16 D_8005002C[2];
u8 D_80050030[2];
s32 D_80050034;
u16 D_80076D20[0x200];              /* resource 0x10F5 */
ModelPart D_800A4050[4][28];
s8 D_80144C1C[3];
u8 D_80144820[0x70];                /* the characters of the name bar's font */
u8 D_80155F90[0x8C4 + 4];           /* that font, resource 0x396 */

/* ---- Nintendo's functions: a read is done as soon as it is asked for ---- */

static int g_spoil; /* 1: one bit of each piece is wrong (main.c's --fault pose) */

void *osCartRomInit(void) {
    return NULL;
}

void osInvalDCache(void *addr, s32 len) {
    (void)addr;
    (void)len;
}

s32 func_8002EDA0(void *handle, void *request, s32 direction) {
    __typeof__(D_80069F20[0].mb[0]) *r = request;

    (void)handle;
    (void)direction;
    port_rom_read(r->dramAddr, (u32)r->devAddr, (u32)r->size);
    r->dramAddr[0] ^= (u8)g_spoil;
    return 0;
}

s32 func_80036CD0(void *queue, void *message, s32 block) {
    (void)queue;
    (void)message;
    (void)block;
    return 0;
}

/* ---- Filling the variables from the ROM, as n64_start has them in its memory ---- */

static void fill16(void *to, u32 address, u32 size) {
    u32 i;

    for (i = 0; i < size / 2; i++) {
        ((u16 *)to)[i] = n64_u16(address + 2 * i);
    }
}

static void fill8(void *to, u32 address, u32 size) {
    __builtin_memcpy(to, n64_at(address), size);
}

static f64 double_at(u32 address) {
    u64 bits = (u64)n64_u32(address) << 32 | n64_u32(address + 4);
    f64 value;

    __builtin_memcpy(&value, &bits, 8);
    return value;
}

/* Rows of a 16-bit id, two unused bytes and 32 bits. */
static void fill_bit_rows(u8 *to, u32 address, u32 size) {
    u32 i;

    for (i = 0; i < size; i += 8) {
        *(s16 *)(to + i) = (s16)n64_u16(address + i);
        *(s32 *)(to + i + 4) = (s32)n64_u32(address + i + 4);
    }
}

static void fill_variables(void) {
    static s16 entries[(0x800442DC - 0x80043670) / 2]; /* what D_800442DC's and D_80045500's addresses point into */
    static s16 moves[(0x80045500 - 0x80044510) / 2];
    u32 i;

    fill8(D_800457C0, 0x800457C0, sizeof(D_800457C0));
    fill8(D_80045880, 0x80045880, sizeof(D_80045880));
    fill8(D_800458C0, 0x800458C0, sizeof(D_800458C0));
    D_80047FF4 = (s32)n64_u32(0x80047FF4);
    fill16(entries, 0x80043670, sizeof(entries));
    fill16(moves, 0x80044510, sizeof(moves));
    for (i = 0; i < 2; i++) {
        D_800442DC[i] = entries + (n64_u32(0x800442DC + 4 * i) - 0x80043670) / 2;
    }
    for (i = 0; i < 138; i++) {
        D_80045500[i] = moves + (n64_u32(0x80045500 + 4 * i) - 0x80044510) / 2;
    }
    fill16(D_800442E4, 0x800442E4, sizeof(D_800442E4));
    fill16(D_8014DCE0, 0x8014DCE0, sizeof(D_8014DCE0));
    fill16(D_8014DD34, 0x8014DD34, sizeof(D_8014DD34));
    fill_bit_rows(D_8014DE2C, 0x8014DE2C, sizeof(D_8014DE2C));
    fill_bit_rows(D_8014DEB4, 0x8014DEB4, sizeof(D_8014DEB4));
    D_80055B30 = double_at(0x80055B30);
    D_80055B40 = double_at(0x80055B40);
    D_80055B48 = double_at(0x80055B48);
    fill16(D_8005002C, 0x8005002C, sizeof(D_8005002C));
    fill8(D_80050030, 0x80050030, sizeof(D_80050030));
    D_80050034 = (s32)n64_u32(0x80050034);
    fill8(D_80144C1C, 0x80144C1C, sizeof(D_80144C1C));
    fill8(D_80144820, 0x80144820, sizeof(D_80144820));
}

/* ---- Comparing ---- */

/* The N64 side's places: a resource, what a function writes, and a second block for a palette's texture. */
#define N64_RES N64_FREE
#define N64_OUT (N64_FREE + 0x80000)
#define N64_OUT2 (N64_FREE + 0x90000)

static void check8(Check *check, const char *where, u32 id, const void *pc, u32 n64, u32 count) {
    u32 i;

    for (i = 0; i < count; i++) {
        check_value(check, where, id, i, ((const u8 *)pc)[i], *n64_at(n64 + i));
    }
}

static void check16(Check *check, const char *where, u32 id, const void *pc, u32 n64, u32 count) {
    u32 i;

    for (i = 0; i < count; i++) {
        check_value(check, where, id, 2 * i, ((const u16 *)pc)[i], n64_u16(n64 + 2 * i));
    }
}

static void check32(Check *check, const char *where, u32 id, const void *pc, u32 n64, u32 count) {
    u32 i;

    for (i = 0; i < count; i++) {
        check_value(check, where, id, 4 * i, ((const u32 *)pc)[i], n64_u32(n64 + 4 * i));
    }
}

/* ---- Meshes: vertices and triangle lists ---- */

static void check_commands(Check *check, const char *where, u32 id, const Gfx *pc, u32 n64, u32 count) {
    u32 i;

    for (i = 0; i < count; i++) {
        check_value(check, where, id, 8 * i, (u32)pc[i].w0, n64_u32(n64 + 8 * i));
        check_value(check, where, id, 8 * i + 4, (u32)pc[i].w1, n64_u32(n64 + 8 * i + 4));
    }
}

static int meshes(void) {
    static Check check = { "meshes: func_8000C1A8, func_8000BEB0, func_8000C02C", 0, 0, 0 };
    static s16 vertices[0x80][8];
    static Gfx list[0x100];
    static ModelPart part;
    static MeshPart ring;
    u32 id;
    u32 i;

    for (id = 1; id <= RES_COUNT; id++) {
        s32 size;
        u8 *mesh;
        u32 count;

        if (res_kind(id) != RES_MESH) {
            continue;
        }
        mesh = test_load(id, &size);
        n64_load(id, N64_RES);
        count = mesh[1] & 0x7F;
        func_8000C1A8(vertices, mesh);
        n64_call(0x8000C1A8, N64_OUT, N64_RES, 0, 0);
        for (i = 0; i < count; i++) { /* x, y, z, a flag, s, t, then four bytes */
            check16(&check, "vertex", id, vertices[i], N64_OUT + 16 * i, 6);
            check8(&check, "vertex colour", id, &vertices[i][6], N64_OUT + 16 * i + 12, 4);
        }
        part.vtxCount = ring.vtxCount = (s8)count;
        part.triCount = (s8)mesh[2];
        ring.triCount = mesh[2];
        part.tri = ring.tri = list;
        *n64_at(N64_OUT + 1) = mesh[2];
        *n64_at(N64_OUT + 2) = (u8)count;
        n64_set_u32(N64_OUT + 0x1C, N64_OUT2);
        n64_set_u32(N64_OUT + 8, N64_OUT2);
        func_8000BEB0(&part, mesh);
        n64_call(0x8000BEB0, N64_OUT, N64_RES, 0, 0);
        check_commands(&check, "triangle list", id, list, N64_OUT2, (u32)(part.triCount / 2 + 4));
        func_8000C02C(&ring, mesh);
        n64_call(0x8000C02C, N64_OUT, N64_RES, 0, 0);
        check_commands(&check, "second triangle list", id, list, N64_OUT2, (u32)(part.triCount / 2 + 4));
        func_8000093C(mesh);
        check.runs++;
    }
    return check_report(&check);
}

/* ---- Palettes and textures ---- */

static int palettes(void) {
    static Check check = { "palettes: func_80010800, C674, 196F0, 19550, 800DC52C, 800DC5A8", 0, 0, 0 };
    static const s8 levels[4][4] = { { 0, 0, 3, 0 }, { 0, 0, 0, 9 }, { 0, 0, 31, 1 }, { 0, 0, 32, 40 } };
    u16 *copy = func_800007D4(0x400);
    u32 id;
    u32 i;

    for (id = 1; id <= RES_COUNT; id++) {
        static ModelPart part;
        s32 size;
        u8 *palette;
        u32 tint[9] = { 0 };

        if (res_kind(id) != RES_PICTURE) {
            continue;
        }
        palette = test_load(id, &size);
        if (size != 0x20 && size != 0x40 && size != 0x200) { /* a texture (0x10F5 is func_80019550's) */
            func_8000093C(palette);
            continue;
        }
        n64_load(id, N64_RES);
        for (i = 0; i < 3; i++) {
            __builtin_memcpy(copy, palette, (u32)size);
            func_80010800(copy, (s32)i);
            __builtin_memcpy(n64_at(N64_OUT), n64_at(N64_RES), (u32)size);
            n64_call(0x80010800, N64_OUT, i, 0, 0);
            check8(&check, "func_80010800", id, copy, N64_OUT, (u32)size);
        }
        __builtin_memcpy(copy, palette, (u32)size);
        func_8000C674(copy, (u16)(size / 2));
        __builtin_memcpy(n64_at(N64_OUT), n64_at(N64_RES), (u32)size);
        n64_call(0x8000C674, N64_OUT, (u32)size / 2, 0, 0);
        check8(&check, "func_8000C674", id, copy, N64_OUT, (u32)size);

        part.pal = (u16 *)palette;
        n64_set_u32(N64_OUT + 0x24, N64_RES);
        check_value(&check, "func_800DC52C", id, 0, func_800DC52C(&part), n64_call(0x800DC52C, N64_OUT, 0, 0, 0));
        func_800DC5A8(&part, tint);
        n64_set_u32(N64_OUT2 + 0x20, 0);
        n64_call(0x800DC5A8, N64_OUT, N64_OUT2, 0, 0);
        check8(&check, "func_800DC5A8", id, (u8 *)tint + 0x20, N64_OUT2 + 0x20, 3);

        if (size >= 0x40) {
            u16 a[4] = { 0 };
            u16 b[4] = { 0 };

            bzero(n64_at(N64_OUT), 0x20);
            check_value(&check, "func_800196F0", id, 0, func_800196F0((u16 *)palette, 0, a, b),
                        n64_call(0x800196F0, N64_RES, 0, N64_OUT, N64_OUT + 0x10));
            check16(&check, "func_800196F0's colours", id, a, N64_OUT, 2);
            check16(&check, "func_800196F0's entries", id, b, N64_OUT + 0x10, 2);
            for (i = 0; i < 4; i++) {
                s8 level[4];
                u32 from = size == 0x200 ? 0x20 * i : 0;

                __builtin_memcpy(level, levels[i], 4);
                __builtin_memcpy(copy, palette, (u32)size);
                D_800A4050[1][3].pal = copy;
                func_80019550(1, level, 3, (s32)from);
                __builtin_memcpy(n64_at(N64_OUT), n64_at(N64_RES), (u32)size);
                __builtin_memcpy(n64_at(N64_OUT2), level, 4);
                n64_set_u32(0x800A4074 + 0x34 * (28 * 1 + 3), N64_OUT);
                n64_call(0x80019550, 1, N64_OUT2, 3, from);
                check8(&check, "func_80019550", id, copy, N64_OUT, (u32)size);
            }
        }
        func_8000093C(palette);
        check.runs++;
    }
    func_8000093C(copy);
    return check_report(&check);
}

static int textures(void) {
    static Check check = { "textures: func_800E1540", 0, 0, 0 };
    u32 id;
    u32 i;

    for (id = 1; id <= RES_COUNT; id++) {
        s32 size;
        u8 *texture;

        if (res_kind(id) != RES_PICTURE) {
            continue;
        }
        texture = test_load(id, &size);
        if (size == 0x20 || size == 0x40 || size == 0x200 || size == 0x400) {
            func_8000093C(texture);
            continue;
        }
        n64_load(id, N64_RES);
        for (i = 0; i < 6; i++) {
            s32 x = (texture[0] * (s32)i / 5) | (s32)(i & 1);
            s32 y = texture[1] * (s32)i / 12; /* the upper half: a texture's mask can be larger than its picture */

            n64_call(0x800E1540, N64_RES, (u32)x, (u32)y, i + 5);
            func_800E1540(texture, x, y, (s32)i + 5);
        }
        check8(&check, "texture", id, texture, N64_RES, (u32)size);
        func_8000093C(texture);
        check.runs++;
    }
    return check_report(&check);
}

/* ---- Fonts ---- */

static int fonts(void) {
    static Check check = { "fonts: func_80008594, func_80008AEC, func_800E1658, func_800E175C", 0, 0, 0 };
    static const s32 flags[6] = { 0, 4, 0x2000, 0x2004, 0x8000, 0x8004 };
    static u8 canvas[0x400];
    s32 size;
    u8 *bar = test_load(0x395, &size);
    u32 c;
    u32 i;

    func_80003C94(0x4478, D_80064260);
    func_80003C94(0x4479, D_80065060);
    func_80003C94(0x4477, D_80065E60);
    func_80003C94(0x396, D_80155F90);
    n64_load(0x4478, 0x80064260);
    n64_load(0x4479, 0x80065060);
    n64_load(0x4477, 0x80065E60);
    n64_load(0x396, 0x80155F90);
    n64_load(0x395, N64_RES);
    D_80069661 = 5;
    *n64_at(0x80069661) = 5;
    for (c = 1; c < 0x100; c++) {
        u8 text[2] = { (u8)c, 0 };

        *n64_at(N64_OUT2) = (u8)c;
        for (i = 0; i < 6; i++) {
            check_value(&check, "func_80008594", c, i, (u32)func_80008594(text, flags[i]),
                        n64_call(0x80008594, N64_OUT2, (u32)flags[i], 0, 0));
            bzero(canvas, sizeof(canvas));
            bzero(n64_at(N64_OUT), sizeof(canvas));
            n64_stack_argument(4, 0x40);
            n64_stack_argument(5, (u32)flags[i]);
            check_value(&check, "func_80008AEC", c, i, (u32)func_80008AEC(text, canvas, 3, 1, 0x40, flags[i]),
                        n64_call(0x80008AEC, N64_OUT2, N64_OUT, 3, 1));
            check8(&check, "func_80008AEC's picture", c, canvas, N64_OUT, sizeof(canvas));
        }
        check_value(&check, "func_800E175C", c, 0, (u32)func_800E175C((u8)c), n64_call(0x800E175C, c, 0, 0, 0));
        check_value(&check, "func_800E1658", c, 0, (u32)func_800E1658(bar, (s32)(c % 0x50), (u8)c),
                    n64_call(0x800E1658, N64_RES, c % 0x50, c, 0));
        check.runs++;
    }
    check8(&check, "the name bar", 0x395, bar, N64_RES, (u32)size);
    func_8000093C(bar);
    return check_report(&check);
}

/* ---- Names and costumes ---- */

static int names(void) {
    static Check check = { "names and costumes: func_8000AFD4, func_8000B780, func_8000B60C", 0, 0, 0 };
    static u8 record[0x50];
    static u8 text[0x100];
    s32 size;
    u8 *costumes = test_load(1, &size);
    u32 i;

    func_8000B1FC();
    n64_call(0x8000B1FC, 0, 0, 0, 0);
    for (i = 0; i < 0x200; i++) {
        u32 table = n64_u32(0x80047EA4);

        if (n64_u16(table + 2 * i) == 0) {
            check_value(&check, "an unused number", i, 0, ((u16 *)D_80047EA4)[i], 0);
            continue;
        }
        bzero(text, sizeof(text));
        bzero(n64_at(N64_OUT), sizeof(text));
        func_8000AFD4(text, (s32)i);
        n64_call(0x8000AFD4, N64_OUT, i, 0, 0);
        check8(&check, "func_8000AFD4", i, text, N64_OUT, sizeof(text));
        if (i < 0x1FE && n64_u16(table + 2 * i + 2) != 0 && n64_u16(table + 2 * i + 4) != 0) {
            bzero(text, sizeof(text));
            bzero(n64_at(N64_OUT), sizeof(text));
            func_8000B780(text, (s32)i);
            n64_call(0x8000B780, N64_OUT, i, 0, 0);
            check8(&check, "func_8000B780", i, text, N64_OUT, sizeof(text));
        }
        check.runs++;
    }
    func_8000093C(D_80047EA4);
    D_80047EA4 = NULL;

    n64_load(1, N64_RES);
    for (i = 0; i < (u32)size / 0x26; i++) {
        bzero(record, sizeof(record));
        bzero(n64_at(N64_OUT), sizeof(record));
        func_8000B60C(record, costumes + 0x26 * i);
        n64_call(0x8000B60C, N64_OUT, N64_RES + 0x26 * i, 0, 0);
        check8(&check, "func_8000B60C", i, record, N64_OUT, sizeof(record));
        check.runs++;
    }
    func_8000093C(costumes);
    return check_report(&check);
}

/* ---- Moves ---- */

/* The record that func_800063BC fills: its numbers, {offset, width, count}. */
static const u8 kLooks[][3] = { { 0x00, 1, 27 }, { 0x1C, 2, 1 }, { 0x1E, 1, 2 },  { 0x20, 2, 1 }, { 0x22, 1, 6 },
                                { 0x28, 2, 4 },  { 0x30, 1, 4 }, { 0x34, 4, 2 }, { 0x3C, 2, 1 }, { 0x3E, 1, 1 } };

static void check_looks(Check *check, u32 id, const u8 *looks) {
    u32 i;

    for (i = 0; i < sizeof(kLooks) / sizeof(kLooks[0]); i++) {
        u32 at = kLooks[i][0];

        if (kLooks[i][1] == 1) {
            check8(check, "looks", id, looks + at, N64_OUT + at, kLooks[i][2]);
        } else if (kLooks[i][1] == 2) {
            check16(check, "looks", id, looks + at, N64_OUT + at, kLooks[i][2]);
        } else {
            check32(check, "looks", id, looks + at, N64_OUT + at, kLooks[i][2]);
        }
    }
}

static void check_move_row(Check *check, const char *where, u32 id, const u8 *row, u32 n64) {
    check16(check, where, id, row, n64, 3);
    check8(check, where, id, row + 6, n64 + 6, 0x16);
    check16(check, where, id, row + 0x1C, n64 + 0x1C, 1);
    check16(check, where, id, row + 0x1E, n64 + 0x1E, 1);
    check32(check, where, id, row + 0x20, n64 + 0x20, 1);
}

/* Loads a stream of bits into both sides' blocks of 0x100 bytes, with zeros behind it: the game's buffers are that
 * large too, and what lies behind a stream there differs from run to run. Returns its size. */
static s32 load_stream(u8 *stream, u32 id) {
    s32 size;
    u8 *bits = test_load(id, &size);

    bzero(stream, 0x100);
    __builtin_memcpy(stream, bits, (u32)size);
    func_8000093C(bits);
    bzero(n64_at(N64_OUT2), 0x100);
    n64_load(id, N64_OUT2);
    return size;
}

static void unpack_looks(Check *check, u32 id, u8 *stream, u32 *looks) {
    bzero(looks, 0x40);
    bzero(n64_at(N64_OUT), 0x40);
    func_800063BC(looks, stream);
    n64_call(0x800063BC, N64_OUT, N64_OUT2, 0, 0);
    check_looks(check, id, (const u8 *)looks);
}

static int moves(void) {
    static Check check = { "moves: func_8013CBAC, func_800063BC, func_80130878", 0, 0, 0 };
    static u32 looks[0x10];
    static u8 stream[0x100];
    static u32 man[0x358 / 4];
    s32 size;
    u32 row;
    u32 id;
    u32 i;

    D_8016B344 = (struct Move *)test_load(0x1EF, &size);
    func_80003C94(0x1F1, D_80162A90);
    func_80003C94(0x1F0, D_8015A700);
    n64_set_u32(0x8016B344, N64_RES);
    n64_load(0x1EF, N64_RES);
    n64_load(0x1F1, 0x80162A90);
    n64_load(0x1F0, 0x8015A700);
    for (id = 1; id <= RES_COUNT; id++) { /* every looks stream; the game has none longer than 0x20 bytes */
        if (res_kind(id) == RES_BITS && load_stream(stream, id) <= 0x20) {
            unpack_looks(&check, id, stream, looks);
            check.runs++;
        }
    }
    for (row = 0; row < 0x54; row++) {
        /* A wrestler's first record has the ids of his moves and his looks at +0xA and +0xC (func_8000B914). */
        u32 record = n64_u32(0x80047124 + 0x10 * row);
        u32 n = row % 4;

        id = n64_u16(record + 0xA);
        if (id == 0) {
            continue;
        }
        load_stream(stream, n64_u16(record + 0xC));
        unpack_looks(&check, id, stream, looks);
        load_stream(stream, id);
        func_8013CBAC((s32)n, stream, (struct Looks *)looks);
        n64_call(0x8013CBAC, n, N64_OUT2, N64_OUT, 0);
        check_looks(&check, id, (const u8 *)looks);
        check16(&check, "D_8008FA70", id, D_8008FA70[n], 0x8008FA70 + 0x448 * n, 0x224);
        check16(&check, "D_8009FF90", id, D_8009FF78 + 0x18 + 0x448 * n, 0x8009FF90 + 0x448 * n, 0x224);
        check8(&check, "D_800A5720", id, D_800A5720[n], 0x800A5720 + 0x224 * n, 0x224);
        for (i = 0; i < 0x224; i++) {
            check_move_row(&check, "D_800AA090", id, D_800AA050 + 0x40 + 0x4D10 * n + 0x24 * i,
                           0x800AA090 + 0x4D10 * n + 0x24 * i);
        }
        check.runs++;
    }
    func_8000093C(D_8016B344);
    for (i = 0; i < 0x41B4; i++) {
        *(s16 *)((u8 *)man + 0x30A) = (s16)i;
        n64_set_u16(N64_OUT + 0x30A, (u16)i);
        check_value(&check, "func_80130878", 0x1F0, i, (u32)func_80130878((struct Man *)man, 0),
                    n64_call(0x80130878, N64_OUT, 0, 0, 0));
    }
    return check_report(&check);
}

/* ---- Animations ---- */

static u32 float_bits(f32 f) {
    u32 bits;

    __builtin_memcpy(&bits, &f, 4);
    return bits;
}

static int animations(int all) {
    static Check heads = { "animation heads: func_800119A4, func_80011A54, 11AC0, 11BD8", 0, 0, 0 };
    static Check poses = { "animation poses: func_80012A8C, func_80011340, func_80013234, func_800135D0", 0, 0, 0 };
    static u32 out[0x1C / 4];
    u32 id;
    u32 i;

    func_800119A4();
    func_80011B68();
    n64_call(0x800119A4, 0, 0, 0, 0);
    n64_call(0x80011B68, 0, 0, 0, 0);
    for (id = 0x2DD9; id <= 0x4473; id++) {
        u32 arg = (u32)(s32)(s16)id;

        check_value(&heads, "func_80011A54", id, 0, (u32)func_80011A54((s32)id), n64_call(0x80011A54, arg, 0, 0, 0));
        check_value(&heads, "func_80011AC0", id, 0, func_80011AC0((s32)id), n64_call(0x80011AC0, arg, 0, 0, 0));
        func_80011BD8(out, (s16)id);
        n64_call(0x80011BD8, N64_OUT, arg, 0, 0);
        check32(&heads, "func_80011BD8", id, out, N64_OUT, 1);
        check8(&heads, "func_80011BD8", id, &out[1], N64_OUT + 4, 0x17);
        heads.runs++;
    }

    for (i = 0; i < 2; i++) {
        D_80069F20[0].buf[i] = func_800007D4(0x80);
        n64_set_u32(0x80069F28 + 4 * i, N64_OUT + 0x80 * i);
    }
    for (id = 0x2DD9; id <= 0x4473; id++) {
        ResDesc desc;
        s32 count;
        s32 pose;

        func_80003BD0(&desc, (u16)id);
        count = (desc.size - 4) / 0x62;
        if (!all && count > 3) {
            count = 3;
        }
        func_80012A8C(0, (s32)id);
        n64_call(0x80012A8C, 0, id, 0, 0);
        for (pose = 0; pose < count; pose++) {
            s32 bone;

            func_80013234(0);
            n64_call(0x80013234, 0, 0, 0, 0);
            for (bone = 1; bone < 20; bone++) { /* three angles and a place, six floats */
                for (i = 0; i < 6; i++) {
                    check_value(&poses, "pose", id, (u32)(pose * 0x1000 + bone * 0x10) + i,
                                float_bits(((f32 *)D_800A1130[0][bone])[i]),
                                n64_u32(0x800A1130 + 0x7C * (u32)bone + 4 * i));
                }
            }
            func_80012B24(0);
            n64_call(0x80012B24, 0, 0, 0, 0);
        }
        poses.runs++;
    }
    return check_report(&heads) + check_report(&poses);
}

int test_readers(int all, int spoil) {
    int failed = 0;

    g_spoil = spoil;
    fill_variables();
    failed += meshes();
    failed += palettes();
    failed += textures();
    failed += fonts();
    failed += names();
    failed += moves();
    failed += animations(all);
    return failed;
}
