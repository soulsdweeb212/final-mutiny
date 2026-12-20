/* The third part of the test for the developer boot: runs the functions of overlays 1 and 2 that read the resources
 * the boot adds (src/res_convert.c's text sheets, "TEX" pictures, frame bank, and resources 0x68 and 0x69), compiled
 * for the PC, beside the ROM's own instructions for the same functions (n64.c), and compares what they give back.
 *
 * Most of these functions give back an address inside a resource. The two sides keep their resources at different
 * addresses, so the test compares the place: the address minus the start of the resource it lies in. They read no
 * text's bytes, so a resource whose numbers are wrong (main.c's faults) gives wrong places rather than reads outside
 * the resource.
 *
 * Overlay 1's cache (func_800DF3BC_ovl1) needs overlay 1's heap and frames; both sides use a stand-in instead, which
 * hands out the resources that the test loaded beforehand: func_800DF3BC_ovl1 below on the PC, n64_cache_resource for
 * the ROM's instructions. Like readers.c, this file is compiled with the game's headers and settings. */
#include "common.h"

#include "n64.h"
#include "readers.h"
#include "res_convert.h"

/* ---- The game's functions that port_decls.h does not declare (the types of their definitions) ---- */

u8 *func_8010CC10_ovl2(s32 sheet, s32 index);
void *func_800DD6F4_ovl1(s32 sheet, s32 index);
void *func_800E7644_ovl1(u32 part);
void *func_800E83A0_ovl1(s32 group, s32 index);

/* ---- The game's variables that those functions use ---- */

u8 D_800F3684[1];           /* the text for a code that has none: not reached here */
void *D_800F3290[0xFD];     /* overlay 1's own texts, for codes 0xF0CE to 0xF1CA: not reached here */
u16 D_800F3938[15 * 3];     /* the character sheets: first code, last code, resource id; from the ROM */
u8 *D_800F87EC[6];          /* the six text banks, 0x6A to 0x6F (func_800E7188_ovl1 sets them) */
u16 *D_800F8804;            /* resource 0x69 */
u16 *D_800F8808;            /* resource 0x68 */
u8 *D_8010644C;             /* four groups of moves for each wrestler (kGroupsPerWrestler) */
u16 D_80133CA0[0xF588 / 2]; /* overlay 2's text sheet: room for the largest, 0x1E6 */

/* ---- The two sides' places ---- */

#define N64_TEXT_SHEET 0x80133CA0u           /* D_80133CA0 */
#define N64_BANKS (N64_FREE + 0x100000u)     /* the cached resources, BANK_ROOM bytes apart */
#define BANK_ROOM 0x10000u
#define N64_MOVE_LISTS (N64_FREE + 0x300000u) /* resource 0x68 */
#define N64_MOVE_TEXTS (N64_FREE + 0x310000u) /* resource 0x69 */
#define N64_GROUPS (N64_FREE + 0x320000u)    /* D_8010644C's bytes */
#define N64_PICTURE N64_FREE                 /* one "TEX" picture, or the frame bank */
#define N64_OUT (N64_FREE + 0x400000u)       /* the words a function writes */

#define MOVE_LISTS_ID 0x68
#define MOVE_TEXTS_ID 0x69
#define MOVE_TEXTS_COUNT 0x41B4  /* 16-bit numbers in 0x69 */
#define GROUP_COUNT 0x8A         /* the groups of moves in 0x68 (its first number) */
#define WRESTLERS 35             /* enough wrestlers for four groups each to name every group */
#define GROUPS_PER_WRESTLER 4
#define FIRST_BANK 0x6A          /* the six text banks: 0x6A to 0x6F */
#define BANK_COUNT 6
#define LAST_BANK_TEXTS 0xB0     /* the offsets in use in bank 0x6F */
#define CHARACTER_SHEET_ROWS 15  /* the rows of D_800F3938 */
#define RESOURCE_70_PARTS 5      /* func_800E7644_ovl1 gives parts 0 to 4 of resource 0x70 */
#define TEXT_SHEET_ROWS 8        /* the rows of D_80125CC4 */
#define FRAME_BANK_ID 0xF7
#define NO_PLACE 0xFFFFFFFFu     /* the place of a NULL result */

/* ---- The PC's stand-in for overlay 1's cache ---- */

#define CACHED_MAX 32

typedef struct {
    u32 id;
    u8 *data;
} CachedResource;

static CachedResource sCached[CACHED_MAX];
static s32 sCachedCount;

/* The resource key, loaded with the game's loader and turned by port_res_loaded the first time it is asked for. */
void *func_800DF3BC_ovl1(MenuKey key, s32 flags) {
    s32 size;
    s32 i;

    (void)flags;
    for (i = 0; i < sCachedCount; i++) {
        if (sCached[i].id == key) {
            return sCached[i].data;
        }
    }
    if (sCachedCount == CACHED_MAX) {
        port_fatal("boot_readers: more than %d resources in the stand-in for overlay 1's cache", CACHED_MAX);
    }
    sCached[sCachedCount].id = (u32)key;
    sCached[sCachedCount].data = test_load((u32)key, &size);
    sCachedCount++;
    return sCached[sCachedCount - 1].data;
}

static void empty_cache(void) {
    s32 i;

    for (i = 0; i < sCachedCount; i++) {
        func_8000093C(sCached[i].data);
    }
    sCachedCount = 0;
}

/* The place of a PC address in resource id (which the stand-in holds), or NO_PLACE for NULL. */
static u32 pc_place(const void *address, u32 id) {
    const u8 *start;

    if (address == NULL) {
        return NO_PLACE;
    }
    start = func_800DF3BC_ovl1(id, 0);
    return (u32)((const u8 *)address - start);
}

/* The place of an N64 address in the resource that starts at start, or NO_PLACE for 0. */
static u32 n64_place(u32 address, u32 start) {
    if (address == 0) {
        return NO_PLACE;
    }
    return address - start;
}

/* Where the N64 side keeps the cached resource number index. */
static u32 n64_bank_address(u32 index) {
    return N64_BANKS + BANK_ROOM * index;
}

/* ---- "TEX" pictures ---- */

static int menu_pictures(void) {
    static Check check = { "menu pictures: func_800E0660_ovl1 and the header's numbers", 0, 0, 0 };
    u32 id;

    for (id = 1; id <= RES_COUNT; id++) {
        MenuPicture *picture;
        u8 *texels;
        u16 *palette;
        s32 size;
        u32 texelsPlace;
        u32 palettePlace;
        u32 n64TexelsPlace;
        u32 n64PalettePlace;

        if (res_kind(id) != RES_MENU_PICTURE) {
            continue;
        }
        picture = (MenuPicture *)test_load(id, &size);
        n64_load(id, N64_PICTURE);
        check_value(&check, "width", id, 4, picture->width, n64_u16(N64_PICTURE + 4));
        check_value(&check, "height", id, 6, picture->height, n64_u16(N64_PICTURE + 6));
        check_value(&check, "bits per texel", id, 8, picture->bitsPerTexel, *n64_at(N64_PICTURE + 8));
        check_value(&check, "palette entries", id, 0xA, picture->paletteCount, n64_u16(N64_PICTURE + 0xA));
        func_800E0660_ovl1(picture, &texels, &palette);
        n64_call(0x800E0660, N64_PICTURE, N64_OUT, N64_OUT + 4, 0); /* a1: where the texels go, a2: the palette */
        texelsPlace = (u32)(texels - (u8 *)picture);
        palettePlace = (u32)((u8 *)palette - (u8 *)picture);
        n64TexelsPlace = n64_u32(N64_OUT) - N64_PICTURE;
        n64PalettePlace = n64_u32(N64_OUT + 4) - N64_PICTURE;
        check_value(&check, "texels", id, 0, texelsPlace, n64TexelsPlace);
        check_value(&check, "palette", id, 0, palettePlace, n64PalettePlace);
        func_8000093C(picture);
        check.runs++;
    }
    return check_report(&check);
}

/* ---- Text sheets ---- */

/* Overlay 2's eight sheets, loaded into D_80133CA0 as func_8010CCC8_ovl2 does; every entry of each. */
static void overlay2_sheets(Check *check) {
    u32 row;

    for (row = 0; row < TEXT_SHEET_ROWS; row++) {
        u32 id = n64_u16(0x80125CC4 + 6 * row + 4); /* D_80125CC4[row].resourceId */
        u32 entries;
        u32 index;

        func_80003C94((u16)id, D_80133CA0);
        n64_load(id, N64_TEXT_SHEET);
        entries = n64_u16(N64_TEXT_SHEET) / 2; /* the table ends where its first text starts */
        for (index = 0; index < entries; index++) {
            u8 *text = func_8010CC10_ovl2((s32)row, (s32)index);
            u32 n64Text = n64_call(0x8010CC10, row, index, 0, 0);
            u32 textPlace = (u32)(text - (u8 *)D_80133CA0);
            u32 n64TextPlace = n64_place(n64Text, N64_TEXT_SHEET);

            check_value(check, "func_8010CC10_ovl2", id, index, textPlace, n64TextPlace);
        }
        check->runs++;
    }
}

/* The character sheets of D_800F3938, every code of each row that names an entry of the sheet's table, through
 * func_800DD740_ovl1 and func_800DD6F4_ovl1; and the five parts of resource 0x70 (func_800E7644_ovl1). The N64 side
 * caches each sheet at n64_bank_address(row).
 *
 * The row of sheet 0x39 has 0x344 codes, but the sheet's table only 0x1B6 offsets: for the codes after them both
 * sides would take two bytes of a text for an offset, each in its own byte order, so they are left out. */
static void character_sheets(Check *check) {
    u32 row;
    u32 part;

    for (row = 0; row < CHARACTER_SHEET_ROWS; row++) {
        n64_cache_resource(D_800F3938[row * 3 + 2], n64_bank_address(row));
    }
    n64_cache_resource(0x70, n64_bank_address(CHARACTER_SHEET_ROWS));
    for (row = 0; row < CHARACTER_SHEET_ROWS; row++) {
        u32 firstCode = D_800F3938[row * 3];
        u32 lastCode = D_800F3938[row * 3 + 1];
        u32 id = D_800F3938[row * 3 + 2];
        u32 entries = n64_u16(n64_bank_address(row)) / 2; /* the table ends where its first text starts */
        u32 code;

        if (lastCode >= firstCode + entries) {
            lastCode = firstCode + entries - 1;
        }
        for (code = firstCode; code <= lastCode; code++) {
            void *text = func_800DD740_ovl1((s32)code);
            u32 n64Text = n64_call(0x800DD740, code, 0, 0, 0);
            u32 textPlace = pc_place(text, id);
            u32 n64TextPlace = n64_place(n64Text, n64_bank_address(row));

            check_value(check, "func_800DD740_ovl1", id, code, textPlace, n64TextPlace);
        }
        check->runs++;
    }
    for (part = 0; part <= RESOURCE_70_PARTS; part++) { /* part 5 gives NULL */
        void *start = func_800E7644_ovl1(part);
        u32 n64Start = n64_call(0x800E7644, part, 0, 0, 0);
        u32 startPlace = pc_place(start, 0x70);
        u32 n64StartPlace = n64_place(n64Start, n64_bank_address(CHARACTER_SHEET_ROWS));

        check_value(check, "func_800E7644_ovl1", 0x70, part, startPlace, n64StartPlace);
    }
    check->runs++;
}

static int text_sheets(void) {
    static Check check = {
        "text sheets: func_8010CC10_ovl2, func_800DD740_ovl1, func_800DD6F4_ovl1, func_800E7644_ovl1", 0, 0, 0
    };
    u32 i;

    for (i = 0; i < CHARACTER_SHEET_ROWS * 3; i++) {
        D_800F3938[i] = n64_u16(0x800F3938 + 2 * i);
    }
    overlay2_sheets(&check);
    character_sheets(&check);
    return check_report(&check);
}

/* ---- The text banks, and the lists of moves of 0x68 and 0x69 ---- */

/* The copies of 0x68 and 0x69 that the PC's functions read, with zeros behind them: with the fault "lists" they read
 * numbers as large as 0xFFFF, which must stay inside memory. */
static u16 sMoveLists[0x40000];
static u16 sMoveTexts[0x10000];
static u8 sGroups[WRESTLERS * GROUPS_PER_WRESTLER];

/* Loads 0x68 and 0x69 for both sides, and gives each wrestler four groups, the same on both. */
static void load_move_lists(void) {
    s32 size;
    u8 *loaded;
    u32 i;

    loaded = test_load(MOVE_LISTS_ID, &size);
    __builtin_memcpy(sMoveLists, loaded, (u32)size);
    func_8000093C(loaded);
    loaded = test_load(MOVE_TEXTS_ID, &size);
    __builtin_memcpy(sMoveTexts, loaded, (u32)size);
    func_8000093C(loaded);
    n64_load(MOVE_LISTS_ID, N64_MOVE_LISTS);
    n64_load(MOVE_TEXTS_ID, N64_MOVE_TEXTS);
    for (i = 0; i < sizeof(sGroups); i++) {
        sGroups[i] = (u8)(i % GROUP_COUNT);
        *n64_at(N64_GROUPS + i) = sGroups[i];
    }
    D_800F8808 = sMoveLists;
    D_800F8804 = sMoveTexts;
    D_8010644C = sGroups;
    n64_set_u32(0x800F8808, N64_MOVE_LISTS);
    n64_set_u32(0x800F8804, N64_MOVE_TEXTS);
    n64_set_u32(0x8010644C, N64_GROUPS);
}

/* How many moves the four groups of a wrestler list, from the N64 side's 0x68: group g's count is its number 2g + 2. */
static u32 wrestler_moves(u32 wrestler) {
    u32 total = 0;
    u32 j;

    for (j = 0; j < GROUPS_PER_WRESTLER; j++) {
        u32 group = sGroups[wrestler * GROUPS_PER_WRESTLER + j];

        total += n64_u16(N64_MOVE_LISTS + 2 * (2 * group + 2));
    }
    return total;
}

/* Compares the text that func_800E83A0_ovl1(group, index) finds, once both sides agree on its text number code (bank
 * << 9 | entry); a code of another bank would make the PC read outside D_800F87EC. */
static void check_find_text(Check *check, u32 code, u32 n64Code, s32 group, s32 index) {
    u32 bank = code >> 9;
    void *text;
    u32 n64Text;
    u32 textPlace;
    u32 n64TextPlace;

    if (code != n64Code || bank >= BANK_COUNT) {
        return;
    }
    text = func_800E83A0_ovl1(group, index);
    n64Text = n64_call(0x800E83A0, (u32)group, (u32)index, 0, 0);
    textPlace = pc_place(text, FIRST_BANK + bank);
    n64TextPlace = n64_place(n64Text, n64_bank_address(bank));
    check_value(check, "func_800E83A0_ovl1", FIRST_BANK + bank, code, textPlace, n64TextPlace);
}

static int text_banks(void) {
    static Check check = { "text banks and move lists: func_800E83A0_ovl1, func_800E7188_ovl1, func_800E75E0_ovl1, "
                           "func_800E7558_ovl1, func_800E74B8_ovl1",
                           0, 0, 0 };
    u32 wrestler;
    u32 bank;
    u32 i;

    for (bank = 0; bank < BANK_COUNT; bank++) {
        n64_cache_resource(FIRST_BANK + bank, n64_bank_address(bank));
    }
    load_move_lists();
    for (wrestler = 0; wrestler < WRESTLERS; wrestler++) {
        u32 moves = wrestler_moves(wrestler);
        u32 index;

        for (index = 0; index < moves; index++) {
            u32 place = wrestler << 16 | index; /* what check_value prints as the place */
            u32 move = func_800E7558_ovl1((s32)wrestler, (s32)index);
            u32 n64Move = n64_call(0x800E7558, wrestler, index, 0, 0) & 0xFFFF; /* a u16 */
            u32 code = func_800E75E0_ovl1((s32)wrestler, (s32)index);
            u32 n64Code = n64_call(0x800E75E0, wrestler, index, 0, 0) & 0xFFFF;
            u32 position = (u32)func_800E74B8_ovl1((s32)wrestler, (s32)n64Move);
            u32 n64Position = n64_call(0x800E74B8, wrestler, n64Move, 0, 0);

            check_value(&check, "func_800E7558_ovl1", MOVE_LISTS_ID, place, move, n64Move);
            check_value(&check, "func_800E75E0_ovl1", MOVE_TEXTS_ID, place, code, n64Code);
            check_value(&check, "func_800E74B8_ovl1", MOVE_LISTS_ID, place, position, n64Position);
            check_find_text(&check, code, n64Code, (s32)wrestler, (s32)index);
        }
        check.runs++;
    }
    for (i = 0; i < MOVE_TEXTS_COUNT; i++) { /* group -1: the text number of move i, from 0x69 */
        u32 code = sMoveTexts[i];
        u32 n64Code = n64_u16(N64_MOVE_TEXTS + 2 * i);

        check_value(&check, "0x69", MOVE_TEXTS_ID, i, code, n64Code);
        check_find_text(&check, code, n64Code, -1, (s32)i);
    }
    check.runs++;
    for (i = 0; i < LAST_BANK_TEXTS; i++) { /* index -1: text i of the last bank, 0x6F */
        u32 code = (BANK_COUNT - 1) << 9 | i;

        check_find_text(&check, code, code, (s32)i, -1);
    }
    check.runs++;
    return check_report(&check);
}

/* ---- The frame bank ---- */

static int frame_bank(void) {
    static Check check = { "frame bank: func_800DF938_ovl1", 0, 0, 0 };
    s32 size;
    u8 *bank = test_load(FRAME_BANK_ID, &size);
    s32 frame;

    n64_load(FRAME_BANK_ID, N64_PICTURE);
    /* -1 gives the bank itself. 4 and 5 are past the table: the count that the game builds is 0x04000000 (bytes
     * least significant first), so both sides read the four bytes after the table (frame 4) or the first texels
     * (frame 5) as an offset. Both are 0xFFFFFFFF in the ROM, the same in either byte order. */
    for (frame = -1; frame <= 5; frame++) {
        u8 *texels = func_800DF938_ovl1(bank, frame);
        u32 n64Texels = n64_call(0x800DF938, N64_PICTURE, (u32)frame, 0, 0);
        u32 texelsPlace = (u32)(texels - bank);
        u32 n64TexelsPlace = n64Texels - N64_PICTURE;

        check_value(&check, "func_800DF938_ovl1", FRAME_BANK_ID, (u32)frame, texelsPlace, n64TexelsPlace);
    }
    func_8000093C(bank);
    check.runs++;
    return check_report(&check);
}

int test_boot_readers(void) {
    int failed = 0;

    n64_load_front_end();
    failed += menu_pictures();
    failed += text_sheets();
    failed += text_banks();
    failed += frame_bank();
    empty_cache();
    return failed;
}
