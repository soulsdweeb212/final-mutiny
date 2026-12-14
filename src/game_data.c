/* The game's data in programs that use game code: the main program's variables, which the build writes from the
 * decompilation's map of them (src/game_vars.h), and two of overlay 1's that the picture builders use. The map does not
 * list those two, so they are defined here by hand, each with the name the game files use and the type that the
 * decompilation's include/port_decls.h gives it. The repository holds none of the game's values: they are copied from
 * the user's ROM when the game's code starts (game_data_init, below).
 * Adapted from Turnbuckle Dive's src/game_data.c (MIT, Copyright (c) 2026 soulsdweeb212). */
#include <string.h>

#include "game.h"
#include "game_vars.h"

/* Overlay 1's 1.0, by which func_800DACD8_ovl1 scales the height it draws a picture at. With 0 every picture it draws
 * would be 0 pixels high. */
double D_80103260;
/* Overlay 1's display list of the render settings for pictures, which func_800DC3C0_ovl1 calls before it draws one:
 * six commands of the N64's 8 bytes, as the ROM has them (big-endian words). */
uint8_t D_F3780[48];

/* Where overlay 1's data is in the ROM: the N64 copies it from ROM 0x702F0 to 0x800F2940 (the decompilation's
 * build.json lists both). */
#define OVL1_DATA_ROM(address) (0x702F0u + ((address) - 0x800F2940u))

void game_data_init(void) {
    uint8_t bytes[8];
    uint64_t bits = 0;
    int i;

    game_vars_load_main();
    /* A double is the same 64 bits on the N64 and the PC, but the ROM has their highest byte first. */
    port_rom_read(bytes, OVL1_DATA_ROM(0x80103260u), sizeof(bytes));
    for (i = 0; i < 8; i++) {
        bits = (bits << 8) | bytes[i];
    }
    memcpy(&D_80103260, &bits, sizeof(bits));
    port_rom_read(D_F3780, OVL1_DATA_ROM(0x800F3780u), sizeof(D_F3780));
}
