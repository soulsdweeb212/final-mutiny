/* save_order: the flash save's bytes in the N64's order, under the game's own code (compiled from the decompilation,
 * on the user's ROM). The flash chip that src/game_saves.c keeps must hold exactly the bytes the N64's chip holds, so
 * that a save file is the same on both machines (an emulator's .fla file loads and exports). save_order_game.c checks,
 * against values worked out from the game's assembly (not against a save file):
 * 1. the header page that func_80004CE4 writes to a new flash: its numbers big-endian, its checksum the N64's;
 * 2. the chunk pages and the header that func_80004EE8 writes: each chunk's 0x78 bytes of the save image as they are,
 *    the links, numbers and counts big-endian;
 * 3. that the game reads its own save back (func_80004C28, func_80004DD8) into the same image;
 * 4. the run's block of the save image (func_800ECFFC_ovl1): every 16-bit number big-endian, the rows of matches too,
 *    and that func_800ECEF0_ovl1 reads the run back as it was.
 *
 * Usage: save_order [CONTROL]. Each control plants what the port did before step 17, which the test must find:
 *   unturned-page  the new flash's header page in the PC's order: "FAIL: page 0x0 \+0x2 \(number\)"
 *   unturned-rows  the run's rows copied into the image as they are: "FAIL: run block \+0x14 \(row 0's first code\)"
 * Exit code: 0 passed, 1 failed, 2 wrong arguments, 3 the port stopped the program, 77 skipped (no ROM). */
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game_sdk.h"
#include "game_vars.h"
#include "rom.h"

#include "save_order.h"

#define EXIT_SKIP 77

const char *g_save_order_fault = "";
static int g_failures;

void save_order_expect(const char *what, uint32_t actual, uint32_t expected) {
    if (actual != expected) {
        printf("FAIL: %s is 0x%X, the N64's is 0x%X\n", what, (unsigned)actual, (unsigned)expected);
        g_failures++;
    }
}

/* port_fatal ends in abort(); CTest reads the message only when the program ends with an exit code. */
static void on_abort(int signal_number) {
    (void)signal_number;
    _Exit(3);
}

int main(int argc, char **argv) {
    static const char *const controls[] = { "unturned-page", "unturned-rows" };
    const char *path;
    RomStatus status;
    Rom rom;
    size_t i;

    signal(SIGABRT, on_abort);
    if (argc == 2) {
        for (i = 0; i < sizeof(controls) / sizeof(controls[0]); i++) {
            if (strcmp(argv[1], controls[i]) == 0) {
                g_save_order_fault = argv[1];
            }
        }
    }
    if (argc > 2 || (argc == 2 && g_save_order_fault[0] == '\0')) {
        fprintf(stderr, "usage: save_order [unturned-page | unturned-rows]\n");
        return 2;
    }
    path = rom_find(NULL);
    status = rom_load(path, &rom);
    if (status == ROM_NOT_FOUND) {
        printf("save_order: skipped, no ROM at %s (set FM_ROM to its path)\n", path);
        return EXIT_SKIP;
    }
    if (status != ROM_OK) {
        printf("FAIL: %s: %s\n", path, rom_status_text(status));
        return 1;
    }
    rom_attach(&rom);
    game_vars_load_main();
    game_vars_load_overlay(1);
    game_sdk_run(save_order_main, NULL);
    rom_free(&rom);
    printf("save_order: %s\n", g_failures == 0 ? "passed" : "FAILED");
    return g_failures == 0 ? 0 : 1;
}
