/* Which resources the game's C reads as plain integers, and their conversion to the PC's byte order.
 *
 * Resources come from the ROM in the N64's byte order, most significant byte first. A PC's 16- and 32-bit integers have
 * the least significant byte first. The game's loader func_80003C94 reports each resource to port_res_loaded once it is
 * in memory, and there the numbers of five resources are turned around, once. Every other resource that the match
 * program loads stays as the ROM has it, for one of two reasons:
 *
 * The game reads it byte by byte, so it has no byte order:
 * - RES_COSTUMES (0x1): 260 rows of 0x26 bytes, one per costume (func_8000B60C).
 * - RES_FLAGS (0x1F2 to 0x1F7): two bits for each of the 0x858 moves (func_800EC7D8).
 * - RES_BITS (0x1F9 to 0x2BE): bit fields, most significant bit first (bits_read), of two sorts: a wrestler's moves
 *   (func_8013CBAC) and his looks (func_800063BC).
 * - RES_ANIMATION_INFO (0x2BF): a row of 0x24 bytes for each of the 0x169B animations (func_80011BD8, func_80013860).
 * - RES_ANIMATION (0x2DD9 to 0x4473): a head of 4 bytes, then poses of 0x62 bytes, which func_800135D0 puts together
 *   from single bytes. func_80011340 reads the poses from the ROM into two buffers in turn, so they never pass
 *   port_res_loaded and need no conversion. The head is two 16-bit numbers; func_800119A4 reads it from the ROM too,
 *   with READ_BE16.
 * - RES_FONT (0x396, 0x4477 to 0x4479, 0x4993): glyphs of one bit per pixel and small pictures of four
 *   (func_800E15E0, func_80008AEC, func_80008D50).
 *
 * Something reads it big-endian:
 * - RES_MESH: an 8-byte header and 8 bytes per vertex, then 3 bytes per triangle. Only the s and t of the vertices
 *   with 16-bit texture coordinates are wider than a byte, and only func_8000C1A8 reads them, with READ_BE16. The
 *   vertices it writes are in the PC's order, as LibUltraShip's renderer reads them.
 * - RES_PICTURE: a texture has an 8-byte header of single bytes (width - 1, height - 1, 1 for 8-bit texels, one more,
 *   then cms, cmt, masks, maskt) and texels of 4 or 8 bits. func_800E1540 reads the header's bytes 2 and 3 as one
 *   16-bit number, with READ_BE16. A palette has 16, 32, 256 or (0x10F5) 512 entries of 16 bits. LibUltraShip reads
 *   palettes big-endian, and so do the game's functions that look at their entries or change them (READ_BE16,
 *   WRITE_BE16).
 * - RES_SONG (0x2C0 to 0x2DA): libmus's song files, which the port's sound code reads.
 *
 * RES_UNSORTED are the resources that only the menus load, texts and pictures above all. Whoever compiles that code
 * for the PC decides on them and moves them to another kind here.
 * Adapted from Turnbuckle Dive's src/res_convert.c (MIT, Copyright (c) 2026 soulsdweeb212). */
#include "res_convert.h"

#include <stddef.h>

#include "game.h"

typedef struct {
    uint16_t first, last;
    ResKind kind;
} Range;

/* In the order of the ids, without overlaps. Where meshes and pictures alternate, the ranges are short. */
static const Range kRanges[] = {
    { 0x0001, 0x0001, RES_COSTUMES },
    { 0x0002, 0x0002, RES_NAMES },
    { 0x0003, 0x0003, RES_MESH },
    { 0x0004, 0x001B, RES_PICTURE },
    { 0x001C, 0x0026, RES_MESH },
    { 0x0027, 0x0038, RES_PICTURE },
    { 0x01EE, 0x01EF, RES_MOVES },
    { 0x01F0, 0x01F1, RES_NUMBERS },
    { 0x01F2, 0x01F7, RES_FLAGS },
    { 0x01F9, 0x02BE, RES_BITS },
    { 0x02BF, 0x02BF, RES_ANIMATION_INFO },
    { 0x02C0, 0x02DA, RES_SONG },
    { 0x02DB, 0x0395, RES_PICTURE },
    { 0x0396, 0x0396, RES_FONT },
    { 0x0397, 0x04ED, RES_PICTURE },
    { 0x04EE, 0x07B2, RES_MESH },
    { 0x07B3, 0x0A8E, RES_PICTURE },
    { 0x0A8F, 0x0E15, RES_MESH },
    { 0x0E16, 0x10C8, RES_PICTURE },
    { 0x10C9, 0x10C9, RES_MESH },
    { 0x10CA, 0x10CB, RES_PICTURE },
    { 0x10CC, 0x10CC, RES_MESH },
    { 0x10CD, 0x10CE, RES_PICTURE },
    { 0x10CF, 0x10CF, RES_MESH },
    { 0x10D0, 0x10D1, RES_PICTURE },
    { 0x10D2, 0x10D2, RES_MESH },
    { 0x10D3, 0x10D4, RES_PICTURE },
    { 0x10D5, 0x10D5, RES_MESH },
    { 0x10D6, 0x10DF, RES_PICTURE },
    { 0x10E0, 0x10E0, RES_MESH },
    { 0x10E1, 0x10E2, RES_PICTURE },
    { 0x10E3, 0x10E3, RES_MESH },
    { 0x10E4, 0x10E5, RES_PICTURE },
    { 0x10E6, 0x10E7, RES_MESH },
    { 0x10E8, 0x10EB, RES_PICTURE },
    { 0x10EC, 0x10EC, RES_MESH },
    { 0x10ED, 0x10F5, RES_PICTURE },
    { 0x10F6, 0x1805, RES_MESH },
    { 0x1806, 0x2CB2, RES_PICTURE },
    { 0x2CB3, 0x2CF2, RES_MESH },
    { 0x2CF3, 0x2D38, RES_PICTURE },
    { 0x2D39, 0x2D88, RES_MESH },
    { 0x2D89, 0x2DD8, RES_PICTURE },
    { 0x2DD9, 0x4473, RES_ANIMATION },
    { 0x4477, 0x4479, RES_FONT },
    { 0x4993, 0x4993, RES_FONT },
};

/* The converted resources' layouts. The sizes are the ROM's, so a resource of another size is not the one meant.
 * - RES_NAMES: 0x200 offsets from the resource's start, not in order, 0 where a number has no string; then the strings,
 *   each with its terminating NUL (func_8000B780).
 * - RES_MOVES: 16-bit numbers at +0, +2 and +4 (func_8013CBAC) and at +0x1C (func_80112074, in the copy that
 *   func_800EC8EC makes of a row), a 32-bit word of flags at +0x20, single bytes between them.
 * - RES_NUMBERS: 0x41B4 16-bit numbers (func_80130878, func_8013CBAC). */
#define NAMES_SIZE 0xB2D
#define NAMES_COUNT 0x200
#define MOVE_ROW 0x24
#define MOVES_SIZE_1EE 0x2400
#define MOVES_SIZE_1EF 0x12C60
#define NUMBERS_SIZE 0x8368

ResKind res_kind(uint32_t id) {
    size_t i;

    for (i = 0; i < sizeof(kRanges) / sizeof(kRanges[0]); i++) {
        if (id >= kRanges[i].first && id <= kRanges[i].last) {
            return kRanges[i].kind;
        }
    }
    return RES_UNSORTED;
}

static void swap(uint8_t *p, int32_t width) {
    int32_t i;

    for (i = 0; i < width / 2; i++) {
        uint8_t t = p[i];

        p[i] = p[width - 1 - i];
        p[width - 1 - i] = t;
    }
}

static void swap_numbers(uint8_t *p, int32_t count) {
    int32_t i;

    for (i = 0; i < count; i++) {
        swap(p + 2 * i, 2);
    }
}

static void check_size(uint32_t id, int32_t size, int32_t expected) {
    if (size != expected) {
        port_fatal("res_convert: resource 0x%X has 0x%X bytes, not 0x%X", id, (unsigned)size, (unsigned)expected);
    }
}

void res_convert(uint32_t id, uint8_t *buf, int32_t size) {
    int32_t i;

    switch (res_kind(id)) {
    case RES_NAMES:
        check_size(id, size, NAMES_SIZE);
        swap_numbers(buf, NAMES_COUNT);
        break;
    case RES_MOVES:
        check_size(id, size, id == 0x1EE ? MOVES_SIZE_1EE : MOVES_SIZE_1EF);
        for (i = 0; i < size; i += MOVE_ROW) {
            swap_numbers(buf + i, 3);
            swap(buf + i + 0x1C, 2);
            swap(buf + i + 0x20, 4);
        }
        break;
    case RES_NUMBERS:
        check_size(id, size, NUMBERS_SIZE);
        swap_numbers(buf, NUMBERS_SIZE / 2);
        break;
    default:
        break;
    }
}
