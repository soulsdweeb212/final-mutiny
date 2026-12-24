/* The third part of the test for create-a-wrestler (overlay 5): runs overlay 5's functions that read its lists and
 * tables (src/res_convert.c's RES_EDITOR_TABLE), compiled for the PC, beside the ROM's own instructions for the same
 * functions (n64.c), and compares what they give back: counts, numbers, bytes and names.
 *
 * Each function loads its resource itself, through func_801084CC_ovl5, which keeps one resource in D_8014EDD0: on the PC
 * with the game's loader and port_res_loaded, on the N64 side with the ROM's loader. The functions put the numbers
 * together from single bytes, so a table whose bytes were turned as numbers (main.c's fault "editor") gives other
 * values. Like readers.c, this file is compiled with the game's headers and settings. */
#include "common.h"

#include "n64.h"
#include "readers.h"
#include "res_convert.h"

/* ---- The game's functions that port_decls.h does not declare (the types of their definitions) ---- */

u8 *func_8011B2CC_ovl5(s32 index, u8 *out);
u8 *func_8011B518_ovl5(s32 index, u8 *out, s32 hiddenCount, s16 *hidden);
u8 *func_8011B63C_ovl5(s32 index, u8 *out, s32 hiddenCount, s16 *hidden);
s32 func_8011B760_ovl5(s32 number, u8 *out, s32 hiddenCount, s16 *hidden);
s32 func_8011B87C_ovl5(s32 number, u8 *out, s32 hiddenCount, s16 *hidden);
u8 *func_8011B998_ovl5(s32 kind, s32 index, u8 *out);
u8 func_8011BB20_ovl5(s32 kind, s32 group, s32 which);
void func_8011BE74_ovl5(s32 kind, s32 number, u8 *out);
void func_801272A4_ovl5(void *move, s32 index, s16 *lists);
s32 func_801286E0_ovl5(s16 *lists);
s32 func_80128750_ovl5(s16 list);
u8 func_80130C6C_ovl5(s16 file, s32 index, s32 *price, u8 *kind, u8 *name, u8 *text, u8 *type, s16 *first,
                      s16 *second);

/* ---- The game's variables that those functions use ---- */

Ovl5Resource D_8014EDD0;     /* the one resource that func_801084CC_ovl5 keeps */
s16 D_80147950[0x1B];        /* the ids of the lists of settings: copied from the ROM's overlay 5 */
u8 D_8014C708[] = "Error";   /* the text for an index past the end: not reached here */

/* The libultra sprintf that func_8011B998_ovl5 calls with a setting's name as the format. The names hold no '%', so the
 * text is the name itself; the N64 side runs the ROM's sprintf. */
s32 func_80036AD0(u8 *buf, u8 *fmt, ...) {
    s32 length = 0;

    while (fmt[length] != 0) {
        if (fmt[length] == '%') {
            port_fatal("editor_readers: the name \"%s\" holds a '%%', which the stand-in of sprintf does not format", fmt);
        }
        buf[length] = fmt[length];
        length++;
    }
    buf[length] = 0;
    return length;
}

/* ---- The two sides' places ---- */

#define N64_OUT N64_FREE              /* what a function writes */
#define N64_NAME (N64_FREE + 0x400)   /* func_80130C6C_ovl5's name */
#define N64_TEXT (N64_FREE + 0x800)   /* and its text */
#define N64_LISTS (N64_FREE + 0xC00)  /* the five list numbers that func_801272A4_ovl5 and func_801286E0_ovl5 take */
#define OUT_SIZE 0x400

#define NAMES_FIRST 0x4A53            /* the lists of names: 0x4A53, 0x4A54, 0x4A55 */
#define SETTINGS_FIRST_KIND 4         /* the entries of D_80147950 that name a list of settings */
#define SETTINGS_KINDS 0x1B
#define SHOP_FIRST 0x4AA9             /* the Shop's three lists */
#define SHOP_LISTS 3
#define MOVE_LISTS_FIRST 0x4B79       /* the lists of moves: 0x4B79 + a list's number */
#define MOVE_LISTS 0x8A
#define MOVE_RECORD_SIZE 0x50         /* func_801272A4_ovl5's view of a move */
#define LISTS_PER_CALL 5

/* Compares the out bytes that both sides wrote, up to and with the end of the name that starts at nameStart. */
static void check_out(Check *check, const char *where, u32 id, u32 place, const u8 *pc, u32 n64, u32 nameStart) {
    u32 at;

    for (at = 0; at < OUT_SIZE; at++) {
        check_value(check, where, id, place << 12 | at, pc[at], *n64_at(n64 + at));
        if (at >= nameStart && pc[at] == 0) {
            break;
        }
    }
}

static void clear_out(u8 *pc) {
    u32 at;

    for (at = 0; at < OUT_SIZE; at++) {
        pc[at] = 0;
        *n64_at(N64_OUT + at) = 0;
    }
}

/* ---- 0x4A53 to 0x4A55: a count, then a number and a name for each entry ---- */

static void name_lists(Check *check) {
    static u8 out[OUT_SIZE];
    u8 *(*const byIndex[2])(s32, u8 *, s32, s16 *) = { func_8011B518_ovl5, func_8011B63C_ovl5 };
    s32 (*const byNumber[2])(s32, u8 *, s32, s16 *) = { func_8011B760_ovl5, func_8011B87C_ovl5 };
    const u32 n64ByIndex[2] = { 0x8011B518u, 0x8011B63Cu };
    const u32 n64ByNumber[2] = { 0x8011B760u, 0x8011B87Cu };
    u32 list;
    s32 count;
    s32 index;
    s32 number;

    for (list = 0; list < 2; list++) {
        u32 id = NAMES_FIRST + list;

        clear_out(out);
        byIndex[list](-1, out, 0, NULL);
        n64_call(n64ByIndex[list], (u32)-1, N64_OUT, 0, 0);
        check_value(check, "the count", id, 0, out[0], *n64_at(N64_OUT));
        count = out[0];
        for (index = 0; index < count; index++) {
            clear_out(out);
            byIndex[list](index, out, 0, NULL);
            n64_call(n64ByIndex[list], (u32)index, N64_OUT, 0, 0);
            check_out(check, "an entry by its place", id, (u32)index, out, N64_OUT, 1);
        }
        for (number = 0; number < 0x100; number++) {
            s32 place;
            u32 n64Place;

            clear_out(out);
            place = byNumber[list](number, out, 0, NULL);
            n64Place = n64_call(n64ByNumber[list], (u32)number, N64_OUT, 0, 0);
            check_value(check, "an entry's place by its number", id, (u32)number, (u32)place, n64Place);
            check_out(check, "an entry by its number", id, (u32)number, out, N64_OUT, 1);
        }
        check->runs++;
    }
    clear_out(out);
    func_8011B2CC_ovl5(-1, out);
    n64_call(0x8011B2CCu, (u32)-1, N64_OUT, 0, 0);
    check_value(check, "the count", NAMES_FIRST + 2, 0, out[0], *n64_at(N64_OUT));
    count = out[0];
    for (index = 0; index < count; index++) {
        clear_out(out);
        func_8011B2CC_ovl5(index, out);
        n64_call(0x8011B2CCu, (u32)index, N64_OUT, 0, 0);
        check_out(check, "an entry by its place", NAMES_FIRST + 2, (u32)index, out, N64_OUT, 1);
    }
    check->runs++;
}

/* ---- 0x4A56 to 0x4A67, the lists of settings that D_80147950 names ---- */

static void setting_lists(Check *check) {
    static u8 out[OUT_SIZE];
    s32 kind;
    s32 question;
    s32 group;
    s32 number;

    for (kind = SETTINGS_FIRST_KIND; kind < SETTINGS_KINDS; kind++) {
        u32 id = (u16)D_80147950[kind];
        s32 count;

        for (question = -4; question <= -1; question++) { /* -1 the count, -2 the first choice, -3 and -4 counts */
            clear_out(out);
            func_8011B998_ovl5(kind, question, out);
            n64_call(0x8011B998u, (u32)kind, (u32)question, N64_OUT, 0);
            check_value(check, "func_8011B998_ovl5's answers", id, (u32)-question, out[0], *n64_at(N64_OUT));
        }
        clear_out(out);
        func_8011B998_ovl5(kind, -1, out);
        count = out[0];
        for (group = 0; group < count; group++) {
            u8 first = func_8011BB20_ovl5(kind, group, 0);
            u8 second = func_8011BB20_ovl5(kind, group, 1);
            u32 n64First = n64_call(0x8011BB20u, (u32)kind, (u32)group, 0, 0) & 0xFF;
            u32 n64Second = n64_call(0x8011BB20u, (u32)kind, (u32)group, 1, 0) & 0xFF;

            check_value(check, "a group's first byte", id, (u32)group, first, n64First);
            check_value(check, "a group's second byte", id, (u32)group, second, n64Second);
            clear_out(out);
            func_8011B998_ovl5(kind, group, out);
            n64_call(0x8011B998u, (u32)kind, (u32)group, N64_OUT, 0);
            check_out(check, "a group's name", id, (u32)group, out, N64_OUT, 0);
        }
        for (number = 0; number < 0x100; number++) {
            clear_out(out);
            func_8011BE74_ovl5(kind, number, out);
            n64_call(0x8011BE74u, (u32)kind, (u32)number, N64_OUT, 0);
            check_out(check, "an item by its number", id, (u32)number, out, N64_OUT, 3);
        }
        check->runs++;
    }
}

/* ---- 0x4AA9 to 0x4AAB, the Shop's lists ---- */

static void shop_lists(Check *check) {
    static u8 name[OUT_SIZE];
    static u8 text[OUT_SIZE];
    u32 list;
    s32 index;

    for (list = 0; list < SHOP_LISTS; list++) {
        s16 id = (s16)(SHOP_FIRST + list);
        u8 count = func_80130C6C_ovl5(id, -1, NULL, NULL, NULL, NULL, NULL, NULL, NULL);
        u32 n64Count = n64_call(0x80130C6Cu, (u32)id, (u32)-1, 0, 0) & 0xFF;

        check_value(check, "the count", (u32)id, 0, count, n64Count);
        for (index = 0; index < count; index++) {
            s32 price = 0;
            u8 kind = 0;
            u8 type = 0;
            s16 first = 0;
            s16 second = 0;
            u32 at;

            for (at = 0; at < OUT_SIZE; at++) {
                name[at] = 0;
                text[at] = 0;
                *n64_at(N64_NAME + at) = 0;
                *n64_at(N64_TEXT + at) = 0;
            }
            func_80130C6C_ovl5(id, index, &price, &kind, name, text, &type, &first, &second);
            n64_stack_argument(4, N64_NAME);
            n64_stack_argument(5, N64_TEXT);
            n64_stack_argument(6, N64_OUT + 8);   /* the type, a byte */
            n64_stack_argument(7, N64_OUT + 12);  /* the first 16-bit number */
            n64_stack_argument(8, N64_OUT + 14);  /* the second */
            n64_call(0x80130C6Cu, (u32)id, (u32)index, N64_OUT, N64_OUT + 4); /* the price, the kind (a byte) */
            check_value(check, "the price", (u32)id, (u32)index, (u32)price, n64_u32(N64_OUT));
            check_value(check, "the kind", (u32)id, (u32)index, kind, *n64_at(N64_OUT + 4));
            check_value(check, "the type", (u32)id, (u32)index, type, *n64_at(N64_OUT + 8));
            check_value(check, "the first number", (u32)id, (u32)index, (u16)first, n64_u16(N64_OUT + 12));
            check_value(check, "the second number", (u32)id, (u32)index, (u16)second, n64_u16(N64_OUT + 14));
            check_out(check, "the name", (u32)id, (u32)index, name, N64_NAME, 0);
            check_out(check, "the text", (u32)id, (u32)index, text, N64_TEXT, 0);
        }
        check->runs++;
    }
}

/* ---- 0x4B79 to 0x4C02, the lists of moves ---- */

/* Writes the five list numbers that func_801272A4_ovl5 and func_801286E0_ovl5 take, for both sides: list, then -1. */
static void set_lists(s16 *lists, s16 list) {
    s32 i;

    for (i = 0; i < LISTS_PER_CALL; i++) {
        lists[i] = i == 0 ? list : -1;
        n64_set_u16(N64_LISTS + 2 * (u32)i, (u16)lists[i]);
    }
}

static void move_lists(Check *check) {
    static u8 move[MOVE_RECORD_SIZE];
    s16 lists[LISTS_PER_CALL];
    s16 list;
    s32 index;

    for (list = 0; list < MOVE_LISTS; list++) {
        u32 id = MOVE_LISTS_FIRST + (u32)list;
        s32 count = func_80128750_ovl5(list);
        u32 n64Count = n64_call(0x80128750u, (u32)list, 0, 0, 0);
        s32 total;
        u32 n64Total;

        check_value(check, "func_80128750_ovl5's count", id, 0, (u32)count, n64Count);
        set_lists(lists, list);
        total = func_801286E0_ovl5(lists);
        n64Total = n64_call(0x801286E0u, N64_LISTS, 0, 0, 0);
        check_value(check, "func_801286E0_ovl5's count", id, 0, (u32)total, n64Total);
        for (index = 0; index < count; index++) {
            u32 at;

            for (at = 0; at < MOVE_RECORD_SIZE; at++) {
                move[at] = 0;
                *n64_at(N64_OUT + at) = 0;
            }
            func_801272A4_ovl5(move, index, lists);
            n64_call(0x801272A4u, N64_OUT, (u32)index, N64_LISTS, 0);
            check_value(check, "a move's number", id, (u32)index, move[0], *n64_at(N64_OUT));
            for (at = 2; at < 0xC; at += 2) { /* five 16-bit numbers */
                u16 number;

                __builtin_memcpy(&number, move + at, 2);
                check_value(check, "a move's numbers", id, (u32)index << 8 | at, number, n64_u16(N64_OUT + at));
            }
            check_out(check, "a move's name", id, (u32)index, move + 0xC, N64_OUT + 0xC, 0);
        }
        check->runs++;
    }
}

int test_editor_readers(void) {
    static Check check = { "editor tables: func_8011B2CC_ovl5, func_8011B518_ovl5, func_8011B63C_ovl5, "
                           "func_8011B760_ovl5, func_8011B87C_ovl5, func_8011B998_ovl5, func_8011BB20_ovl5, "
                           "func_8011BE74_ovl5, func_80130C6C_ovl5, func_801272A4_ovl5, func_801286E0_ovl5, "
                           "func_80128750_ovl5",
                           0, 0, 0 };
    s32 i;

    n64_load_editor();
    for (i = 0; i < SETTINGS_KINDS; i++) {
        D_80147950[i] = (s16)n64_u16(0x80147950u + 2 * (u32)i);
    }
    D_8014EDD0.id = 0;
    name_lists(&check);
    setting_lists(&check);
    shop_lists(&check);
    move_lists(&check);
    return check_report(&check);
}
