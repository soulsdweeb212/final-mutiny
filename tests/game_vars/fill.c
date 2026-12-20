/* Tests of how the game's variables are filled (src/game_vars_fill.c), on a small map and a ROM made here: no ROM
 * and no game code needed. The map has one object of every kind and a field of every code.
 *
 * Without arguments it fills the objects and compares every byte of them, and prints "FAIL" and a reason for each check
 * that does not hold.
 *
 * With an argument it spoils one thing that must stop the program, and CTest passes it only when the output holds the
 * message (CMakeLists.txt lists them). If the program goes on, it prints "FAIL" and ends with exit code 1. */
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "game_vars.h"
#include "overlay.h"
#include "slots.h"

/* ---- The objects ----
 * N64 0x80040000: a record with a value of each width, twice, with two bytes of padding behind the first value;
 * 0x80040030: a table of two rows {s16, address, handle, number or address, function}; 0x80040058: three display-list
 * commands; 0x80040070: four bytes that stay as they are. 0x80150000, zeros: three rows {address, s16, s16}, which are
 * longer on the PC. */
_Alignas(16) static unsigned char g_values[0x30];
_Alignas(16) static unsigned char g_table[0x50];
_Alignas(16) static unsigned char g_list[0x30];
_Alignas(4) static unsigned char g_raw[4];
_Alignas(16) static unsigned char g_rows[0x30];

static GameVarField g_fields[] = {
    { 0x0, 0x0, '2' },  { 0x4, 0x4, '4' },   { 0x8, 0x8, '8' },   { 0x10, 0x10, '1' }, { 0x11, 0x11, '1' },
    { 0x0, 0x0, '2' },  { 0x4, 0x8, 'p' },   { 0x8, 0x10, 'h' },  { 0xC, 0x18, 'n' },  { 0x10, 0x20, 'f' },
    { 0x0, 0x0, 'g' },  { 0x0, 0x0, '1' },
    { 0x0, 0x0, 'p' },  { 0x4, 0x8, '2' },   { 0x6, 0xA, '2' },
};
static GameVarPart g_parts[] = {
    { 2, 0x18, 0x18, 0, 5 },
    { 2, 0x14, 0x28, 5, 5 },
    { 3, 0x8, 0x10, 10, 1 },
    { 4, 0x1, 0x1, 11, 1 },
    { 3, 0x8, 0x10, 12, 3 },
};
static GameVar g_vars[] = {
    { "values", g_values, 0x80040000u, 0x30, 0x30, 0, 1, GAME_VARS_MAIN_DATA, GAME_VAR_FILL },
    { "table", g_table, 0x80040030u, 0x28, 0x50, 1, 1, GAME_VARS_MAIN_DATA, GAME_VAR_FILL },
    { "list", g_list, 0x80040058u, 0x18, 0x30, 2, 1, GAME_VARS_MAIN_DATA, GAME_VAR_FILL },
    { "raw", g_raw, 0x80040070u, 0x4, 0x4, 3, 1, GAME_VARS_MAIN_DATA, GAME_VAR_FILL },
    { "rows", g_rows, 0x80150000u, 0x18, 0x30, 4, 1, GAME_VARS_OVL4_BSS, GAME_VAR_ZERO },
};
/* The sections this map has; the others are empty. Each lists its objects of g_vars: the first and how many. */
static GameVarSection g_sections[GAME_VARS_SECTIONS] = {
    [GAME_VARS_MAIN_DATA] = { 0x80040000u, 0x80040080u, 0x100, 0, 4 },
    [GAME_VARS_MAIN_BSS] = { 0x80050000u, 0x80050000u, GAME_VARS_NO_ROM, 0, 0 },
    [GAME_VARS_OVL4_DATA] = { 0x80140000u, 0x80150000u, 0x1000, 0, 0 },
    [GAME_VARS_OVL4_BSS] = { 0x80150000u, 0x80150100u, GAME_VARS_NO_ROM, 4, 1 },
    [GAME_VARS_OTHER] = { 0, 0xFFFFFFFFu, GAME_VARS_NO_ROM, 0, 0 },
};
/* Named as the generated map is, because src/overlay.c reads that one. */
const GameVarMap game_var_map = {
    g_sections, g_vars, sizeof(g_vars) / sizeof(g_vars[0]), g_parts, sizeof(g_parts) / sizeof(g_parts[0]),
    g_fields, sizeof(g_fields) / sizeof(g_fields[0]),
};

static void function_a(void) {
}
static void function_b(void) {
}
static const GameVarFunction kFunctions[] = { { 0x80001000u, function_a }, { 0x80002000u, function_b } };

/* ---- The ROM ---- */

static uint8_t g_rom[0x200];

static void read_rom(void *dst, uint32_t rom, uint32_t size) {
    if (rom > sizeof(g_rom) || size > sizeof(g_rom) - rom) {
        port_fatal("the test's ROM ends before 0x%X + 0x%X", rom, size);
    }
    memcpy(dst, g_rom + rom, size);
}

/* Writes a value of width bytes at N64 address n64 of the data section, big-endian. */
static void put(uint32_t n64, unsigned width, uint64_t value) {
    uint32_t i;

    for (i = 0; i < width; i++) {
        g_rom[0x100 + (n64 - 0x80040000u) + i] = (uint8_t)(value >> (8 * (width - 1 - i)));
    }
}

static void make_rom(void) {
    memset(g_rom, 0xEE, sizeof(g_rom)); /* so that padding which is copied shows */
    put(0x80040000u, 2, 0x8001);
    put(0x80040004u, 4, 0x11223344);
    put(0x80040008u, 8, 0x400921FB54442D18u);
    put(0x80040010u, 1, 0x7A);
    put(0x80040011u, 1, 0x7B);
    put(0x80040018u, 2, 2);
    put(0x8004001Cu, 4, 3);
    put(0x80040020u, 8, 4);
    put(0x80040028u, 2, 0x0506);
    /* The first row points at the start of values, into row 2 of rows, and at the second function. */
    put(0x80040030u, 2, 0xFFFE);
    put(0x80040034u, 4, 0x80040000u);
    put(0x80040038u, 4, 0x80150014u);
    put(0x8004003Cu, 4, 0x80150010u);
    put(0x80040040u, 4, 0x80002000u);
    /* The second holds no address: 0, 0, a negative number, 0. */
    put(0x80040044u, 2, 7);
    put(0x80040048u, 4, 0);
    put(0x8004004Cu, 4, 0);
    put(0x80040050u, 4, 0xFFFFFFFFu);
    put(0x80040054u, 4, 0);
    /* A load of vertices by physical address, a colour that looks like an address, and the end. */
    put(0x80040058u, 8, 0x0100401000040018u);
    put(0x80040060u, 8, 0xFA00000080040000u);
    put(0x80040068u, 8, 0xDF00000000000000u);
    put(0x80040070u, 4, 0x01020304u);
}

/* ---- The checks ---- */

static int g_failures;

static void check(int ok, const char *what) {
    if (!ok) {
        printf("FAIL: %s\n", what);
        g_failures++;
    }
}

static uint64_t get(const unsigned char *p, unsigned width) {
    uint64_t value = 0;

    memcpy(&value, p, width); /* the PC is little-endian: the value's low bytes come first */
    return value;
}

static int is_function(const unsigned char *p, void (*function)(void)) {
    return memcmp(p, &function, sizeof(function)) == 0;
}

static void check_filled(void) {
    uint32_t handle;
    int i;

    check(get(g_values, 4) == 0x8001, "a 2-byte value, and the padding behind it is 0");
    check(get(g_values + 4, 4) == 0x11223344, "a 4-byte value");
    check(get(g_values + 8, 8) == 0x400921FB54442D18u, "an 8-byte value");
    check(get(g_values + 16, 8) == 0x7B7A, "two bytes, and the padding behind them is 0");
    check(get(g_values + 24, 4) == 2 && get(g_values + 28, 4) == 3 && get(g_values + 32, 8) == 4 &&
              get(g_values + 40, 8) == 0x0605, "the second row");

    check(get(g_table, 8) == 0xFFFE, "a value in a table, and the padding behind it is 0");
    check(get(g_table + 8, 8) == (uintptr_t)g_values, "an address");
    handle = (uint32_t)get(g_table + 16, 4);
    check(handle != 0 && port_slot_to_ptr(handle) == g_rows + 0x28, "a handle, into a row that is longer on the PC");
    check(get(g_table + 20, 4) == 0, "the bytes behind a handle");
    check(get(g_table + 24, 8) == (uintptr_t)(g_rows + 0x20), "a number or an address: an address");
    check(is_function(g_table + 32, function_b), "a function");
    check(get(g_table + 40, 8) == 7 && get(g_table + 48, 8) == 0 && get(g_table + 56, 8) == 0, "an empty row");
    check(get(g_table + 64, 8) == UINT64_MAX, "a number or an address: a negative number");
    check(get(g_table + 72, 8) == 0, "no function");

    check(get(g_list, 8) == 0x01004010 && get(g_list + 8, 8) == (uintptr_t)(g_values + 0x18),
          "a command with an address");
    check(get(g_list + 16, 8) == 0xFA000000 && get(g_list + 24, 8) == 0x80040000u, "a command with a number");
    check(get(g_list + 32, 8) == 0xDF000000 && get(g_list + 40, 8) == 0, "the last command");
    check(g_raw[0] == 1 && g_raw[1] == 2 && g_raw[2] == 3 && g_raw[3] == 4, "bytes that stay as they are");
    for (i = 0; i < (int)sizeof(g_rows); i++) {
        check(g_rows[i] == 0, "an object of zeros");
    }

    check(game_vars_find(&game_var_map, 0x80150016u) == g_rows + 0x2A, "an address in a row that is longer on the PC");
    check(game_vars_find(&game_var_map, 0x80040074u) == NULL, "an address behind the last object of a section");
    check(game_vars_find(&game_var_map, 0x80150018u) == NULL, "the end of an object");
    check(game_vars_find(&game_var_map, 0x80150009u) == NULL, "the middle of an address");
    check(game_vars_find(&game_var_map, 0x8003FFFFu) == NULL, "an address before the first object");
}

static void fill(void) {
    game_vars_fill_section(&game_var_map, GAME_VARS_OVL4_BSS, read_rom);
    game_vars_fill_section(&game_var_map, GAME_VARS_MAIN_DATA, read_rom);
}

/* Spoils what the argument names. 0 if there is no such control. */
static int spoil(const char *control) {
    static const int32_t overlay2[9] = { 0x81210 };
    static const int32_t overlay4[9] = { 0x144BE0 };

    if (strcmp(control, "no-object") == 0) {
        put(0x80040034u, 4, 0x80040074u); /* an address behind the last object */
    } else if (strcmp(control, "padding") == 0) {
        g_fields[14].code = '1'; /* byte 7 of a row of rows is now in no field */
        put(0x80040034u, 4, 0x80150007u);
    } else if (strcmp(control, "no-function") == 0) {
        put(0x80040040u, 4, 0x80001004u);
    } else if (strcmp(control, "number-is-address") == 0) {
        put(0x80040050u, 4, 0x80700000u);
    } else if (strcmp(control, "segment") == 0) {
        put(0x80040060u, 8, 0xDB06000000040000u);
    } else if (strcmp(control, "small-object") == 0) {
        g_vars[1].pc_bytes -= 8;
    } else if (strcmp(control, "small-n64-object") == 0) {
        g_vars[1].n64_bytes -= 4;
    } else if (strcmp(control, "uncovered") == 0) {
        g_vars[4].pc_bytes += 8;
    } else if (strcmp(control, "long-field") == 0) {
        g_fields[9].pc += 4;
    } else if (strcmp(control, "huge-count") == 0) {
        g_parts[1].count = 0x80000001u;
    } else if (strcmp(control, "unknown-code") == 0) {
        g_fields[2].code = 'x';
    } else if (strcmp(control, "overlap") == 0) {
        g_vars[1].n64 -= 4;
    } else if (strcmp(control, "outside-section") == 0) {
        g_sections[GAME_VARS_MAIN_DATA].end = 0x80040070u;
    } else if (strcmp(control, "no-functions") == 0) {
        game_vars_use_functions(NULL, 0);
    } else if (strcmp(control, "two-sections") == 0) {
        /* overlay 2's zeros at the same N64 addresses as overlay 4's, both counted as in memory: an address there is
         * in two objects */
        g_sections[GAME_VARS_OVL2_BSS] = g_sections[GAME_VARS_OVL4_BSS];
    } else if (strcmp(control, "not-in-memory") == 0) {
        /* overlay 4's zeros not in memory: an address there is in no object */
        game_vars_set_in_memory(GAME_VARS_BIT(GAME_VARS_MAIN_DATA) | GAME_VARS_BIT(GAME_VARS_MAIN_BSS) |
                                GAME_VARS_BIT(GAME_VARS_OTHER));
    } else if (strcmp(control, "overlay2") == 0) {
        port_overlay_load(overlay2);
    } else if (strcmp(control, "overlay-row") == 0) {
        port_overlay_load(overlay4);
    } else {
        return 0;
    }
    return 1;
}

/* port_fatal ends with abort(), and CTest fails a test that aborts whatever it printed. So a control turns abort into a
 * plain exit with code 3, and CTest judges it by its output. */
static void on_abort(int sig) {
    (void)sig;
    _Exit(3);
}

int main(int argc, char **argv) {
    make_rom();
    game_vars_use_functions(kFunctions, 2);
    if (argc > 1) {
        signal(SIGABRT, on_abort);
#ifdef _MSC_VER
        _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT); /* no dialog and no crash report on Windows */
#endif
        if (!spoil(argv[1])) {
            printf("FAIL: no control named %s\n", argv[1]);
            return 1;
        }
        fill();
        printf("FAIL: %s did not stop the program\n", argv[1]);
        return 1;
    }
    fill();
    check_filled();
    /* A second fill gives the same, whatever the objects held: the values, the pointers and the handle. */
    memset(g_values, 0x55, sizeof(g_values));
    memset(g_table, 0x55, sizeof(g_table));
    memset(g_list, 0x55, sizeof(g_list));
    memset(g_rows, 0x55, sizeof(g_rows));
    fill();
    check_filled();
    if (g_failures != 0) {
        return 1;
    }
    printf("ok: every kind of object and every kind of field, filled twice\n");
    return 0;
}
