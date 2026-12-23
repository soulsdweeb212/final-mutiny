/* Loading an overlay on the PC. The N64 has too little memory for the whole game, so the menus, the match and the other
 * modes are overlays, which share two places in memory, the slots:
 * - slot 1 at 0x800D9960 holds overlay 1 (the front end that the title and the menus share) or overlay 4 (the match);
 * - slot 2 at 0x80106760 holds overlay 2 (logos, intro, title), 3 (the menus) or 5 (create-a-wrestler), beside overlay
 *   1. Overlay 4 is so large that it fills both slots: while it is loaded, slot 2 holds nothing.
 * The main loop (func_80026888) loads the one it needs next with func_8000073C, which gets a row of the overlay table:
 * nine words (src/overlay.h). It clears the CPU's caches for the overlay's code and data, copies both from the ROM, and
 * clears the variables that start as zeros.
 *
 * On the PC every overlay's code is part of the program, and each variable has memory of its own. What is left of the
 * loading is what the game relies on: an overlay's variables start each time with the values of the ROM, or as zeros,
 * whatever the last run of it left in them. func_8000073C calls port_overlay_load for that.
 * - Only the overlay's own variables are touched. The main program's variables, the heap and the frame buffers keep
 *   what they hold, as on the N64, whose copy and clearing end inside the overlay's own memory.
 * - The variables do not move, so a pointer or a handle to one of them, kept anywhere, still names it after the next
 *   load, as the N64's addresses do.
 * - Which overlay each slot holds is remembered (port_loaded_overlay): game code that calls an address where several
 *   overlays have a function asks it, and the map of the variables looks an N64 address up among the overlays that are
 *   in memory (game_vars_set_in_memory).
 *
 * The match program has overlay 4 alone: its map of the variables has no overlay 1 or 2, so a load of overlay 1 only
 * notes the slot, and any other overlay stops the program. The developer boot has overlays 1, 2, 3 and 4; a load of
 * overlay 5 stops it with the phase of the port that will add it.
 *
 * Adapted in part from Turnbuckle Dive's src/game_vars.c (MIT, Copyright (c) 2026 soulsdweeb212). */
#include "overlay.h"

#include <stddef.h>

#include "crash_report.h"
#include "error_log.h"
#include "game.h"
#include "game_vars.h"

/* Where an overlay starts in the ROM tells which one it is (the decompilation's build.json, its segments ovl1 to
 * ovl5). */
#define OVERLAY1_ROM 0x57310u
#define OVERLAY2_ROM 0x81210u
#define OVERLAY3_ROM 0xAE390u
#define OVERLAY5_ROM 0xFD250u
#define OVERLAY4_ROM 0x144BE0u

/* The nine words of a row of the overlay table, by name. */
typedef struct {
    uint32_t rom_start;    /* where the overlay starts in the ROM */
    uint32_t rom_end;      /* and where it ends */
    uint32_t load_address; /* the N64 address its first byte goes to: its slot */
    uint32_t code_start;   /* its code in memory */
    uint32_t code_end;
    uint32_t data_start;   /* its data in memory, which comes from the ROM */
    uint32_t data_end;
    uint32_t bss_start;    /* its variables that start as zeros */
    uint32_t bss_end;
} OverlayRow;

static void (*g_hook)(int number);

/* The overlay in each slot (0 before the first load, and in slot 2 while overlay 4 fills both). */
static int32_t g_slot1_overlay;
static int32_t g_slot2_overlay;

/* D_8016B9D0: overlay 4's variable that holds, for each man, the port whose controller he reads (from 0). It is found
 * through the map of the game's variables, as everything in this file finds them. */
#define MATCH_MAN_PORTS_N64 0x8016B9D0u

void port_overlay_set_hook(void (*hook)(int number)) {
    g_hook = hook;
}

/* The overlay's number from where it starts in the ROM; 0 for none of the five. */
static int overlay_number(uint32_t rom_start) {
    switch (rom_start) {
    case OVERLAY1_ROM:
        return 1;
    case OVERLAY2_ROM:
        return 2;
    case OVERLAY3_ROM:
        return 3;
    case OVERLAY4_ROM:
        return 4;
    case OVERLAY5_ROM:
        return 5;
    default:
        return 0;
    }
}

/* Stops the program if the map's sections of the overlay do not describe the same memory as the game's own row. */
static void check_row(int number, const OverlayRow *row, GameVarSectionId data_id, GameVarSectionId bss_id) {
    const GameVarSection *data = &game_var_map.sections[data_id];
    const GameVarSection *bss = &game_var_map.sections[bss_id];
    const uint32_t data_bytes = data->end - data->start;
    const int rom_agrees = row->rom_end == data->rom + data_bytes &&
                           data->rom - row->rom_start == data->start - row->load_address;
    const int memory_agrees = row->data_start == data->start && row->data_end == data->end &&
                              row->bss_start == bss->start && row->bss_end == bss->end;

    if (!rom_agrees || !memory_agrees) {
        port_fatal("func_8000073C: overlay %d's row of the overlay table does not agree with the map of the game's "
                   "variables: data 0x%08X to 0x%08X, zeros 0x%08X to 0x%08X",
                   number, row->data_start, row->data_end, row->bss_start, row->bss_end);
    }
}

/* The sections of the game's variables that are in the N64's memory with these overlays in the slots. The variable of
 * overlays.bss lies in slot 2: beside overlay 2 or 3 that memory is the overlay's own (overlay 2's picture cache
 * D_80152750, overlay 3's menu screens D_80158360_ovl3 on the N64), so the variable counts only when neither is
 * there. */
static uint32_t sections_in_memory(int32_t slot1, int32_t slot2) {
    uint32_t sections = GAME_VARS_BIT(GAME_VARS_MAIN_DATA) | GAME_VARS_BIT(GAME_VARS_MAIN_BSS) |
                        GAME_VARS_BIT(GAME_VARS_OTHER);

    if (slot1 == 1) {
        sections |= GAME_VARS_BIT(GAME_VARS_OVL1_DATA) | GAME_VARS_BIT(GAME_VARS_OVL1_BSS);
    }
    if (slot1 == 4) {
        sections |= GAME_VARS_BIT(GAME_VARS_OVL4_DATA) | GAME_VARS_BIT(GAME_VARS_OVL4_BSS);
    }
    if (slot2 == 2) {
        sections |= GAME_VARS_BIT(GAME_VARS_OVL2_DATA) | GAME_VARS_BIT(GAME_VARS_OVL2_BSS);
    } else if (slot2 == 3) {
        sections |= GAME_VARS_BIT(GAME_VARS_OVL3_DATA) | GAME_VARS_BIT(GAME_VARS_OVL3_BSS);
    } else {
        sections |= GAME_VARS_BIT(GAME_VARS_OVERLAYS_BSS);
    }
    return sections;
}

/* Gives a loaded overlay its variables and notes its slot. */
static void load_overlay(int number, const OverlayRow *row) {
    switch (number) {
    case 1:
        check_row(1, row, GAME_VARS_OVL1_DATA, GAME_VARS_OVL1_BSS);
        g_slot1_overlay = 1;
        break;
    case 2:
        check_row(2, row, GAME_VARS_OVL2_DATA, GAME_VARS_OVL2_BSS);
        g_slot2_overlay = 2;
        break;
    case 3:
        check_row(3, row, GAME_VARS_OVL3_DATA, GAME_VARS_OVL3_BSS);
        g_slot2_overlay = 3;
        break;
    default: /* 4, the only other one with variables (port_overlay_load) */
        check_row(4, row, GAME_VARS_OVL4_DATA, GAME_VARS_OVL4_BSS);
        g_slot1_overlay = 4;
        g_slot2_overlay = 0;
        break;
    }
    /* The overlay's data may hold addresses of its own variables and of the overlays beside it, so those must be in
     * memory before it is filled. */
    game_vars_set_in_memory(sections_in_memory(g_slot1_overlay, g_slot2_overlay));
    crash_report_note_slots(g_slot1_overlay, g_slot2_overlay);
    game_vars_load_overlay(number);
}

void port_overlay_load(const int32_t *words) {
    OverlayRow row;

    row.rom_start = (uint32_t)words[0];
    row.rom_end = (uint32_t)words[1];
    row.load_address = (uint32_t)words[2];
    row.code_start = (uint32_t)words[3];
    row.code_end = (uint32_t)words[4];
    row.data_start = (uint32_t)words[5];
    row.data_end = (uint32_t)words[6];
    row.bss_start = (uint32_t)words[7];
    row.bss_end = (uint32_t)words[8];
    const int number = overlay_number(row.rom_start);
    const int has_overlay1 = game_vars_has_section(GAME_VARS_OVL1_DATA);
    const int has_overlay2 = game_vars_has_section(GAME_VARS_OVL2_DATA);
    const int has_overlay3 = game_vars_has_section(GAME_VARS_OVL3_DATA);

    error_log_write("overlay %d loaded (ROM 0x%X)", number, row.rom_start);
    if (number == 1 && !has_overlay1) {
        /* The match program: the main loop loads overlay 1, the menus' common part, at the start of every pass, also
         * when the pass only runs a match. Nothing of it is in this program, and the match's own overlay then takes its
         * place. */
        g_slot1_overlay = 1;
        crash_report_note_slots(g_slot1_overlay, g_slot2_overlay);
    } else if (number == 1 || (number == 2 && has_overlay2) || (number == 3 && has_overlay3) || number == 4) {
        load_overlay(number, &row);
    } else if (number == 5 && has_overlay2) {
        /* The developer boot: the game goes to create-a-wrestler. The hook may end the run first
         * (src/dev/dev_boot.c). */
        if (g_hook != NULL) {
            g_hook(number);
        }
        port_fatal("func_8000073C: the game loads overlay 5 (create-a-wrestler), which the developer boot does not have "
                   "yet (step 16, phase D)");
    } else {
        /* The main loop loads the other overlays only to run them, through func_800007AC. So it stops here, before the
         * game would run code on variables it does not have. */
        const char *overlays_here = "overlay 4";
        if (has_overlay3) {
            overlays_here = "overlays 1, 2, 3 and 4";
        } else if (has_overlay2) {
            overlays_here = "overlays 1, 2 and 4";
        }
        port_fatal("func_8000073C: the overlay at ROM address 0x%X is not in this program, which has only %s "
                   "(D_800A10B0 says which overlays the main loop runs)",
                   row.rom_start, overlays_here);
    }
    if (g_hook != NULL) {
        g_hook(number);
    }
}

int32_t port_loaded_overlay(int32_t slot) {
    if (slot == 1) {
        return g_slot1_overlay;
    }
    if (slot == 2) {
        return g_slot2_overlay;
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
