/* The program side of two tests of the debugging tools, with the game files of the match linked. It needs no ROM: the
 * game's variables are all zeros, and it writes what the tests need.
 *
 *     debug_match_test read INDEX    calls func_801161E8, which first reads the state of man INDEX. There are four
 *                                    records, so with 4 AddressSanitizer must stop it (tests/debug_kit/check.py).
 *                                    The state is 0x14 bytes into the record: GCC only guards the 32 bytes behind
 *                                    such a variable
 *     debug_match_test men [FAULT]   fills in three of the four records and calls func_8011D3C0(1), where
 *                                    tests/debug_kit/gdb_check.py stops it and has gdb print them. The fault "health"
 *                                    gives one man another health, which that test must notice. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "crash_report.h"
#include "slots.h"

#define MAN_BYTES 0x358

/* The men's records, and two game functions that only read them. */
extern unsigned char D_80159990[4 * MAN_BYTES];
int func_8011D3C0(int man);
int32_t func_801161E8(int32_t man);

static void put(int man, int offset, const void *value, size_t size) {
    memcpy(D_80159990 + man * MAN_BYTES + offset, value, size);
}
static void put32(int man, int offset, int32_t value) {
    put(man, offset, &value, sizeof(value));
}
static void put16(int man, int offset, int value) {
    int16_t number = (int16_t)value;

    put(man, offset, &number, sizeof(number));
}
static void put_float(int man, int offset, float value) {
    put(man, offset, &value, sizeof(value));
}

static void fill_men(int health) {
    int i;

    for (i = 0; i < 4; i++) {
        put16(i, 0x9E, i);
        put16(i, 0xA0, -1);
    }
    for (i = 0; i < 3; i++) {
        put16(i, 0xA0, 0x21 + i);
        put32(i, 0x08, i == 0);
        put32(i, 0x0C, 2);
        put32(i, 0x14, 0x7E + i);
        put32(i, 0x18, i);
        put16(i, 0xA2, 18);
        put16(i, 0xA4, 12);
        put16(i, 0xA6, 0x2E70 + i);
        put16(i, 0xAA, 200 - i);
        put16(i, 0xAC, 255);
        put32(i, 0x10C, 0x800 - 0x400 * i);
        put_float(i, 0x120, 85.0f);
        put_float(i, 0x124, 124.0f);
        put_float(i, 0x128, -60.5f);
        put_float(i, 0x2B8, 120.25f);
        put16(i, 0x82, 1 << i);
        D_80159990[i * MAN_BYTES + 0xE9] = (unsigned char)(i == 1 ? 0x38 : 0x10);
    }
    put16(1, 0xAA, health);
}

int main(int argc, char **argv) {
    crash_report_install();
    if (argc == 3 && strcmp(argv[1], "read") == 0) {
        func_801161E8(atoi(argv[2]));
        return 0;
    }
    if (argc >= 2 && strcmp(argv[1], "men") == 0) {
        fill_men(argc > 2 && strcmp(argv[2], "health") == 0 ? 150 : 199);
        /* The first handle, 0x51000001, stands for man 2, as the game's records name a man. */
        port_ptr_to_slot(D_80159990 + 2 * MAN_BYTES);
        return func_8011D3C0(1);
    }
    fprintf(stderr, "Usage: debug_match_test read INDEX | men [FAULT]\n");
    return 2;
}
