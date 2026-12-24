/* Which resources the game's C reads as plain integers, and their conversion to the PC's byte order.
 *
 * Resources come from the ROM in the N64's byte order, most significant byte first. A PC's 16- and 32-bit integers have
 * the least significant byte first. The game's loader func_80003C94 reports each resource to port_res_loaded once it is
 * in memory, and there the numbers of the converted kinds are turned around, once. Every other resource that the match
 * program, the developer boot, the menus (overlay 3) or create-a-wrestler (overlay 5) load stays as the ROM has it, for
 * one of two reasons:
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
 *   (func_800E15E0, func_80008AEC, func_80008D50). The developer boot adds 0x447A to 0x4482, nine more versions of
 *   0x4477 that func_8000A470 loads in its place (the ids of D_80045980), and 0x1DA, overlay 1's font: 0x24 bytes that
 *   no code of the boot reads, then 0x51 glyphs of 0x120 bytes, each a width byte and 4-bit texels (func_800F0B4C_ovl1,
 *   func_800F0C50_ovl1).
 * - RES_UNLOCKS (0x4A68 to 0x4A70, the ids of D_80103240): rows of three 16-bit numbers (item, sub, flag), up to a row
 *   of three -1s, which func_800D9AB0_ovl1 and func_800D9DE8_ovl1 put together from single bytes, most significant
 *   first.
 * - RES_EDITOR_TABLE: create-a-wrestler's lists and tables, which overlay 5 loads one at a time into D_8014EDD0 with
 *   func_801084CC_ovl5 and reads byte by byte from its data; a 16- or 32-bit number in them is put together from single
 *   bytes, most significant first. "A name" below is a string with its terminating NUL. The layouts:
 *   - 0x4A53, 0x4A54 and 0x4A55: a count, then for each entry a byte (a number) and a name (func_8011B518_ovl5 and
 *     func_8011B760_ovl5 read 0x4A53, func_8011B63C_ovl5 and func_8011B87C_ovl5 0x4A54, func_8011B2CC_ovl5 0x4A55).
 *   - 0x4A56 to 0x4A67, the ids in D_80147950's entries 4 to 0x1A: a count and a byte (the first choice), then for
 *     each group a name, the number of its items and two bytes, then for each item a byte (its number), a name and two
 *     bytes (func_8011B998_ovl5, func_8011BB20_ovl5, func_8011BBD0_ovl5, func_8011BE74_ovl5, func_8011BF94_ovl5).
 *   - 0x4AA9 to 0x4AAB, the Shop's lists (func_8012FF2C_ovl5 puts one of the three into D_801507B0): a count, then for
 *     each entry a 32-bit number (the price), two bytes, two 16-bit numbers, a name and a text (func_80130C6C_ovl5).
 *   - 0x4AAC: rows of 12 bytes, each byte a part's number or 0 (func_8013086C_ovl5 reads row i).
 *   - 0x49B4: a count, then for each entry a byte (a number) and two 16-bit numbers (func_801366E4_ovl5).
 *   - 0x4B79 to 0x4C02, the lists of moves (0x4B79 + a list's number, a byte of the table D_80148390): a count, then
 *     for each move a byte (its number), five 16-bit numbers and a name (func_8012422C_ovl5, func_801272A4_ovl5; the
 *     count alone: func_801286E0_ovl5, func_80128750_ovl5).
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
 *   Overlay 5's pictures are of this kind too (0x4994 to 0x4A52, 0x4A71 to 0x4AA8 and 0x4AAD to 0x4B78, without the
 *   tables among them): a 16-colour palette, and at the next id a texture of 4-bit texels, which func_8000F944 loads
 *   as a pair for func_801407C8_ovl5 (most of them, through func_801390A8_ovl5), func_80141034_ovl5 and
 *   func_80142C60_ovl5. Some ids are worked out: the icons icon * 2 + 0x4AAE with their palettes icon * 2 + 0x4AAD
 *   (func_80109954_ovl5 and others), up to 0x4B78. func_8013B0D8_ovl5 reads the header's first three bytes. Two sorts
 *   hold more texels than their header says: the backgrounds 0x4995, 0x4997, 0x4999 and 0x4A72 are 320 by 240 (the
 *   header says 64 by 240; func_8013A690_ovl5 draws them as 20 strips of 320 by 12 and does not read it), and the
 *   letters 0x4A50 are 256 by 264 (the header says 256 by 8; func_80142C60_ovl5 reads 256 by 264). Ids that no recorded
 *   run loads are sorted by their shape (inferred): each is a palette or a texture that fits its header, and they lie
 *   among the pictures that the code names.
 * - RES_TEXELS (0x7C to 0xBE, 0xF8 to 0x192): 4-bit texels without a header, 0x800 or 0x400 bytes, which overlay 2
 *   hands to LibUltraShip as textures: the frames of its animated pictures (func_80116394_ovl2, from id 0x7C and 0xAB)
 *   and the small pictures of its models (func_8011BE78_ovl2, by the ranges of D_80131348).
 * - RES_SONG (0x2C0 to 0x2DA): libmus's song files, which the port's sound code reads.
 * - RES_BACKDROP_TILE (0x44B4 to 0x457B, 0x468D to 0x4844): the tiles of the menus' 16 backdrops, the full-screen
 *   pictures behind some menus. A backdrop is 40 resources in a row; overlay 3's table D_80148DE0 holds the id of each
 *   backdrop's first one (0 where an entry has none). The picture is 8 rows of 5 tiles, and a tile is 64 by 30 texels
 *   of 4 bits, 0x3C0 bytes. The first resource holds the backdrop's palette, 16 colours of 16 bits (0x20 bytes), and
 *   then the first tile; each of the other 39 holds one tile. func_80117CCC_ovl3 draws backdrop k: it asks
 *   func_800DF42C_ovl1 for tile n, the resource D_80148DE0[k] + n, which func_800DF744_ovl1 then loads into row n of
 *   overlay 1's table of tiles D_80105EA8 (the rows' bytes are in the block D_80106140), and it hands the palette and
 *   the texels to LibUltraShip as they are. Its one caller, func_8011A81C_ovl3, asks for the backdrops 0xA, 0xB, 0xC
 *   and 0xD + D_800BD4D0.unkD0 (0xD to 0x16 hold ids); the three at 1, 3 and 9 (0x44B4, 0x44DC, 0x4504) are in the
 *   table, but no call asks for them (inferred from the calls).
 *
 * The converted kinds and their layouts are below the table of ranges.
 *
 * RES_UNSORTED: seven resources that no code of any overlay was found to load: 0x3B (4-bit texels), 0x72 (a palette and
 * texels), 0x79 to 0x7B and 0xBF (4-bit texels, like their neighbours of RES_TEXELS) and 0x1F8 (a list of short
 * names).
 *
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
    { 0x0039, 0x003A, RES_TEXT_SHEET },
    { 0x003C, 0x0067, RES_MENU_PICTURE },
    { 0x0068, 0x0069, RES_NUMBERS },
    { 0x006A, 0x0071, RES_TEXT_SHEET },
    { 0x0073, 0x0078, RES_MENU_PICTURE },
    { 0x007C, 0x00BE, RES_TEXELS },
    { 0x00C0, 0x00F6, RES_MENU_PICTURE },
    { 0x00F7, 0x00F7, RES_FRAME_BANK },
    { 0x00F8, 0x0192, RES_TEXELS },
    { 0x0193, 0x01D9, RES_MENU_PICTURE },
    { 0x01DA, 0x01DA, RES_FONT },
    { 0x01DB, 0x01DB, RES_MENU_PICTURE },
    { 0x01DC, 0x01ED, RES_TEXT_SHEET },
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
    { 0x4474, 0x4476, RES_TEXT_SHEET },
    { 0x4477, 0x4482, RES_FONT },
    { 0x4483, 0x44B3, RES_MENU_PICTURE },
    { 0x44B4, 0x457B, RES_BACKDROP_TILE },
    { 0x457C, 0x468C, RES_MENU_PICTURE },
    { 0x468D, 0x4844, RES_BACKDROP_TILE },
    { 0x4845, 0x4992, RES_MENU_PICTURE },
    { 0x4993, 0x4993, RES_FONT },
    { 0x4994, 0x49B3, RES_PICTURE },
    { 0x49B4, 0x49B4, RES_EDITOR_TABLE },
    { 0x49B5, 0x4A52, RES_PICTURE },
    { 0x4A53, 0x4A67, RES_EDITOR_TABLE },
    { 0x4A68, 0x4A70, RES_UNLOCKS },
    { 0x4A71, 0x4AA8, RES_PICTURE },
    { 0x4AA9, 0x4AAC, RES_EDITOR_TABLE },
    { 0x4AAD, 0x4B78, RES_PICTURE },
    { 0x4B79, 0x4C02, RES_EDITOR_TABLE },
};

/* The converted resources' layouts. The sizes are the ROM's, so a resource of another size is not the one meant.
 * - RES_NAMES: 0x200 offsets from the resource's start, not in order, 0 where a number has no string; then the strings,
 *   each with its terminating NUL (func_8000B780).
 * - RES_MOVES: 16-bit numbers at +0, +2 and +4 (func_8013CBAC) and at +0x1C (func_80112074, in the copy that
 *   func_800EC8EC makes of a row), a 32-bit word of flags at +0x20, single bytes between them.
 * - RES_NUMBERS: 16-bit numbers only. 0x1F0 and 0x1F1: 0x41B4 each (func_80130878, func_8013CBAC). 0x68: overlay 1's
 *   lists of moves: the number of groups, then for each group where its list starts and how long it is, then the
 *   lists (func_800E7558_ovl1, func_800E74B8_ovl1, func_800E84CC_ovl1). 0x69: a text number for each move (bank << 9
 *   | entry, func_800E75E0_ovl1, func_800E83A0_ovl1). func_800E7238_ovl1 loads both.
 * - RES_TEXT_SHEET: like RES_NAMES, a table of 16-bit offsets from the resource's start, then the texts, each with its
 *   terminating NUL; an offset of 0 names no text. The code takes the text of entry n as sheet + sheet[n]. Which
 *   sheets there are, and how many entries each table has, is in kTextSheets below.
 * - RES_MENU_PICTURE: a "TEX" picture, port_decls.h's MenuPicture: a 16-byte header ("TEX" and a zero byte; the 16-bit
 *   width at +4 and height at +6; the bits per texel at +8 and a byte at +9; the 16-bit number of palette entries at
 *   +0xA; four zero bytes), then the palette (16-bit entries, big-endian, as LibUltraShip reads palettes), then the
 *   texels. The code reads the three 16-bit numbers as plain integers (func_800E0660_ovl1, func_801108F8_ovl2,
 *   func_80108038_ovl2 and the other picture loaders of overlays 1 and 2), so only they are turned. Overlay 3 draws
 *   its pictures through overlay 1's functions (func_800E06D8_ovl1, func_800E0680_ovl1, func_800E0890_ovl1,
 *   func_800E0AF0_ovl1, func_800DC3C0_ovl1, func_800DE4D4_ovl1, and func_800E0804_ovl1 for the rows of D_801056F0).
 *   Every key it gives them is a "TEX" picture: its constants; the 16-bit ids in its tables D_80147F60 to D_801481FF,
 *   D_801497FC's rows, D_80149FBC, D_80149FC8 and D_8014A60C to D_8014A6A0; 0xC0 + n (func_800DE4D4_ovl1); and the
 *   wrestlers' portraits, 0x45B3 + func_8000AB9C (func_8011DCC4_ovl3, func_80123588_ovl3). func_800DE954_ovl1 reads
 *   the 16 entries of such a palette as 16-bit numbers (for func_80113DB4_ovl3 and func_8011D894_ovl3); the palette
 *   stays big-endian, so the PC version of that function must read them with READ_BE16.
 * - RES_FRAME_BANK (0xF7, which func_8011B190_ovl2 loads): the number of frames, 32 bits, then a 32-bit offset from the
 *   resource's start for each frame, then the frames' 4-bit texels. func_800DF938_ovl1 reads an offset as a plain
 *   integer. It puts the count together from single bytes, least significant first, so the count's bytes stay as they
 *   are and the game reads the same number as the N64 does: 0x04000000, not 4, as the ROM holds 00 00 00 04. So its
 *   check of the frame number lets frames past 3 through on both machines; overlay 2 asks only for frames 0 to 3
 *   (func_8011BF68_ovl2, by the ranges of D_80131348). */
#define NAMES_SIZE 0xB2D
#define NAMES_COUNT 0x200
#define MOVE_ROW 0x24
#define MOVES_SIZE_1EE 0x2400
#define MOVES_SIZE_1EF 0x12C60
#define NUMBERS_SIZE 0x8368          /* 0x1F0, 0x1F1 and 0x69 */
#define MOVE_LISTS_ID 0x68
#define MOVE_LISTS_SIZE 0x1060
#define MENU_PICTURE_HEADER_SIZE 0x10 /* sizeof(MenuPicture) */
#define MENU_PICTURE_WIDTH 0x4       /* the header's 16-bit numbers */
#define MENU_PICTURE_HEIGHT 0x6
#define MENU_PICTURE_PALETTE_COUNT 0xA
#define FRAME_BANK_SIZE 0x2018
#define FRAME_BANK_FRAMES 4          /* the frames, and so the offsets to turn (the count at +0, big-endian) */
#define FRAME_BANK_OFFSETS 0x4       /* where the table of offsets starts */

/* One text sheet: its id, its size in the ROM, and how many 16-bit offsets its table has. The table ends where the
 * first text starts, at the first offset, except in 0x6F: its first 0x100 entries are offsets (0xB0 of them in use),
 * and 0x100 bytes follow that no code of the boot reads (inferred: no other reader of the bank was found). The last of
 * 0x3A's 0xF3 offsets is 0. */
typedef struct {
    uint16_t id;
    uint16_t size;
    uint16_t offsetCount;
} TextSheetLayout;

/* Who reads them: 0x39, 0x71, 0x1DC to 0x1E5 and 0x4474 to 0x4476 are the character sheets of D_800F3938, which
 * func_800DD740_ovl1 reads through func_800DD6F4_ovl1; 0x6A to 0x6F are the six text banks of func_800E7188_ovl1, which
 * func_800E83A0_ovl1 reads; 0x70 is read by func_800E7644_ovl1 (five parts); 0x1E6 to 0x1ED are overlay 2's sheets
 * (D_80125CC4), which func_8010CCC8_ovl2 loads and func_8010CC10_ovl2 reads. Overlay 3 reads the character sheets and
 * the text banks through the same functions of overlay 1 (func_800DD6C4_ovl1, func_800DD7E8_ovl1, func_800E83A0_ovl1).
 * 0x3A holds the Japanese texts of the Controller Pak's screens. Only func_801133F4_ovl3 loads it, and nothing calls
 * that function or holds its address (inferred: none was found in the code or the data of any overlay); so no code
 * reads its texts, and it has the layout of a sheet. */
static const TextSheetLayout kTextSheets[] = {
    { 0x0039, 0x189A, 0x1B6 },
    { 0x003A, 0x0FF8, 0x0F3 },
    { 0x006A, 0x1F23, 0x200 },
    { 0x006B, 0x1FC7, 0x200 },
    { 0x006C, 0x1C24, 0x200 },
    { 0x006D, 0x19B5, 0x200 },
    { 0x006E, 0x07DE, 0x200 },
    { 0x006F, 0x1424, 0x100 },
    { 0x0070, 0x0414, 0x200 },
    { 0x0071, 0x0D20, 0x0B1 },
    { 0x01DC, 0x0120, 0x015 },
    { 0x01DD, 0x19C5, 0x14E },
    { 0x01DE, 0x1427, 0x035 },
    { 0x01DF, 0x1CC5, 0x039 },
    { 0x01E0, 0x2297, 0x044 },
    { 0x01E1, 0x1800, 0x032 },
    { 0x01E2, 0x2165, 0x039 },
    { 0x01E3, 0x0E47, 0x01A },
    { 0x01E4, 0x0B89, 0x015 },
    { 0x01E5, 0x023D, 0x009 },
    { 0x01E6, 0xF587, 0x387 },
    { 0x01E7, 0x3765, 0x0DF },
    { 0x01E8, 0x5D3F, 0x138 },
    { 0x01E9, 0x3207, 0x0BE },
    { 0x01EA, 0x2D4D, 0x096 },
    { 0x01EB, 0x1F75, 0x065 },
    { 0x01EC, 0x1953, 0x057 },
    { 0x01ED, 0x378E, 0x0DF },
    { 0x4474, 0x01F8, 0x029 },
    { 0x4475, 0x0A51, 0x00C },
    { 0x4476, 0x0BC3, 0x0A5 },
};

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

/* The size of a RES_NUMBERS resource in the ROM. */
static int32_t numbers_size(uint32_t id) {
    if (id == MOVE_LISTS_ID) {
        return MOVE_LISTS_SIZE;
    }
    return NUMBERS_SIZE;
}

/* The row of kTextSheets for id; the program stops for an id that has none. */
static const TextSheetLayout *find_text_sheet(uint32_t id) {
    size_t i;

    for (i = 0; i < sizeof(kTextSheets) / sizeof(kTextSheets[0]); i++) {
        if (kTextSheets[i].id == id) {
            return &kTextSheets[i];
        }
    }
    port_fatal("res_convert: resource 0x%X is a text sheet, but kTextSheets has no row for it", id);
}

/* Turns the table of offsets at the start of a text sheet; the texts are bytes and stay. */
static void convert_text_sheet(uint32_t id, uint8_t *buf, int32_t size) {
    const TextSheetLayout *sheet = find_text_sheet(id);

    check_size(id, size, sheet->size);
    swap_numbers(buf, sheet->offsetCount);
}

/* Turns the three 16-bit numbers of a "TEX" picture's header. The header's other bytes, the palette and the texels
 * stay as they are. */
static void convert_menu_picture(uint32_t id, uint8_t *buf, int32_t size) {
    int isPicture = size >= MENU_PICTURE_HEADER_SIZE && buf[0] == 'T' && buf[1] == 'E' && buf[2] == 'X' && buf[3] == 0;

    if (!isPicture) {
        port_fatal("res_convert: resource 0x%X (0x%X bytes) is not a \"TEX\" picture", id, (unsigned)size);
    }
    swap(buf + MENU_PICTURE_WIDTH, 2);
    swap(buf + MENU_PICTURE_HEIGHT, 2);
    swap(buf + MENU_PICTURE_PALETTE_COUNT, 2);
}

/* Turns the frame bank's 32-bit offsets; its count and the frames stay as they are. */
static void convert_frame_bank(uint32_t id, uint8_t *buf, int32_t size) {
    int32_t frame;

    check_size(id, size, FRAME_BANK_SIZE);
    for (frame = 0; frame < FRAME_BANK_FRAMES; frame++) {
        swap(buf + FRAME_BANK_OFFSETS + 4 * frame, 4);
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
        check_size(id, size, numbers_size(id));
        swap_numbers(buf, size / 2);
        break;
    case RES_TEXT_SHEET:
        convert_text_sheet(id, buf, size);
        break;
    case RES_MENU_PICTURE:
        convert_menu_picture(id, buf, size);
        break;
    case RES_FRAME_BANK:
        convert_frame_bank(id, buf, size);
        break;
    default:
        break;
    }
}
