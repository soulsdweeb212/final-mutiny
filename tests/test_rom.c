/* The ROM check on the player's own ROM. It is found as the program finds it (rom_find: $FM_ROM, baserom.z64 in the
 * current folder, or the decompilation's baserom.z64). Without a ROM the test is skipped (exit code 77, which CTest
 * reports as "Skipped"), so it never fails on CI.
 *
 * The supported ROM must be accepted; copies of it in .n64 and .v64 order, made in memory, must be accepted with the
 * same SHA-1; and a copy with one changed byte must be refused, which shows the check really compares. No copy of the
 * ROM is ever written to disk. */
#include <stdio.h>
#include <string.h>

#include "rom.h"
#include "rom_test_util.h"

#define SKIPPED 77

static int failures;

static void expect(int ok, const char *what) {
    if (!ok) {
        printf("FAIL %s\n", what);
        failures++;
    }
}

int main(void) {
    static const RomByteOrder orders[] = { ROM_ORDER_N64, ROM_ORDER_V64 };
    static const char *const order_names[] = { "n64", "v64" };
    const char *path = rom_find(NULL);
    char label[80];
    RomStatus status;
    Rom rom, other;
    uint8_t *copy;
    size_t i;

    status = rom_load(path, &rom);
    if (status == ROM_NOT_FOUND) {
        printf("rom_check: skipped, no ROM at %s (set FM_ROM to its path)\n", path);
        return SKIPPED;
    }
    printf("rom_check: %s\n", path);
    expect(status == ROM_OK, "the ROM is the supported one");
    if (status != ROM_OK) {
        printf("  status: %s; SHA-1 %s, expected %s\n", rom_status_text(status), rom.sha1, FM_ROM_SHA1);
        rom_free(&rom);
        return 1;
    }

    for (i = 0; i < 2; i++) {
        copy = copy_in_order(rom.data, rom.size, orders[i]);
        expect(copy != NULL, "memory for a copy");
        if (copy == NULL) {
            break;
        }
        status = rom_load_memory(copy, rom.size, &other);
        snprintf(label, sizeof(label), "%s copy: accepted", order_names[i]);
        expect(status == ROM_OK, label);
        snprintf(label, sizeof(label), "%s copy: byte order found", order_names[i]);
        expect(other.order == orders[i], label);
        snprintf(label, sizeof(label), "%s copy: same SHA-1", order_names[i]);
        expect(strcmp(other.sha1, rom.sha1) == 0, label);
        rom_free(&other);
    }

    /* The negative control: one changed byte, in the middle of the ROM, must be refused. */
    copy = copy_in_order(rom.data, rom.size, ROM_ORDER_Z64);
    if (copy != NULL) {
        copy[rom.size / 2] ^= 1;
        status = rom_load_memory(copy, rom.size, &other);
        expect(status == ROM_WRONG_HASH, "a copy with one changed byte is refused");
        expect(strcmp(other.sha1, FM_ROM_SHA1) != 0, "a copy with one changed byte has another SHA-1");
        rom_free(&other);
    }

    rom_free(&rom);
    if (failures == 0) {
        printf("rom_check: all checks passed\n");
    }
    return failures != 0;
}
