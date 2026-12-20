/* Loading an overlay on the PC. The N64 has too little memory for the whole game, so the menus, the match and the other
 * modes are overlays, which share two places in memory. The main loop (func_80026888) loads the one it needs next with
 * func_8000073C, which gets a row of the overlay table: nine words (src/overlay.h). It clears the CPU's caches for the
 * overlay's code and data, copies both from the ROM, and clears the variables that start as zeros.
 *
 * On the PC every overlay's code is part of the program, and each variable has memory of its own. What is left of the
 * loading is what the game relies on: an overlay's variables start each time with the values of the ROM, or as zeros,
 * whatever the last match left in them. func_8000073C calls port_overlay_load for that.
 * - Only the overlay's own variables are touched. The main program's variables, the heap and the frame buffers keep
 *   what they hold, as on the N64, whose copy and clearing end inside the overlay's own memory.
 * - The variables do not move, so a pointer or a handle to one of them, kept anywhere, still names it after the next
 *   load, as the N64's addresses do.
 *
 * Adapted in part from Turnbuckle Dive's src/game_vars.c (MIT, Copyright (c) 2026 soulsdweeb212). */
#include "overlay.h"

#include <stddef.h>

#include "game.h"
#include "game_vars.h"

/* Where an overlay starts in the ROM tells which one it is. */
#define OVERLAY1_ROM 0x57310u
#define OVERLAY4_ROM 0x144BE0u

static void (*g_hook)(int number);

/* The overlay the main loop last loaded into slot 1 (1 or 4; 0 before the first load). This program never loads one
 * into slot 2. */
static int32_t g_slot1_overlay;

/* D_8016B9D0: overlay 4's variable that holds, for each man, the port whose controller he reads (from 0). It is found
 * through the map of the game's variables, as everything in this file finds them. */
#define MATCH_MAN_PORTS_N64 0x8016B9D0u

void port_overlay_set_hook(void (*hook)(int number)) {
    g_hook = hook;
}

void port_overlay_load(const int32_t *row) {
    const GameVarSection *data = &game_var_map.sections[GAME_VARS_OVL4_DATA];
    const GameVarSection *bss = &game_var_map.sections[GAME_VARS_OVL4_BSS];
    uint32_t words[9];
    int i;

    for (i = 0; i < 9; i++) {
        words[i] = (uint32_t)row[i];
    }
    if (words[0] == OVERLAY1_ROM) {
        /* The main loop loads overlay 1, the menus' common part, at the start of every pass, also when the pass only
         * runs a match. Nothing of it is in this program, and the match's own overlay then takes its place. */
        g_slot1_overlay = 1;
        if (g_hook != NULL) {
            g_hook(1);
        }
        return;
    }
    if (words[0] != OVERLAY4_ROM) {
        /* The main loop loads the other three only to run them, through func_800007AC, which in this program always
         * calls overlay 4's first function. So it stops here, before the match would run on old variables. */
        port_fatal("func_8000073C: the overlay at ROM address 0x%X is not in this program, which has only overlay 4 "
                   "(D_800A10B0 says which overlays the main loop runs)",
                   words[0]);
    }
    /* The map of the variables must describe the same memory as the game's own table. */
    if (words[1] != data->rom + (data->end - data->start) || words[5] != data->start || words[6] != data->end ||
        words[7] != bss->start || words[8] != bss->end || data->rom - words[0] != data->start - words[2]) {
        port_fatal("func_8000073C: overlay 4's row of the overlay table does not agree with the map of the game's "
                   "variables: data 0x%08X to 0x%08X, zeros 0x%08X to 0x%08X",
                   words[5], words[6], words[7], words[8]);
    }
    game_vars_load_overlay4();
    g_slot1_overlay = 4;
    if (g_hook != NULL) {
        g_hook(4);
    }
}

int32_t port_loaded_overlay(int32_t slot) {
    if (slot == 1) {
        return g_slot1_overlay;
    }
    return 0;
}

int32_t port_match_man_port(int32_t man) {
    if (g_slot1_overlay != 4) {
        port_fatal("port_match_man_port: called while overlay %d is loaded; only the match (overlay 4) has the ports "
                   "of its men",
                   (int)g_slot1_overlay);
    }
    const int32_t *ports = game_vars_address(MATCH_MAN_PORTS_N64);
    int32_t port = ports[man];
    return port;
}
