/* Stand-ins for what the developer boot does not have: the functions of overlay 5 (create-a-wrestler) that overlay 1
 * names. Overlay 1, the front end, runs beside overlay 2, 3 or 5 and has code for all three; its calls into overlay 5
 * run only while overlay 5 is loaded, and the boot stops when the game loads it (src/overlay.c, src/dev/dev_boot.c).
 * The program must still link, so each such function has a stand-in here. If one is ever called, the boot has gone
 * on past a load of overlay 5 it should have stopped at, so the stand-in stops the program with its name (port_fatal,
 * which also writes the error log, src/error_log.h); going on would run overlay 1 on create-a-wrestler's state with
 * nothing of overlay 5 behind it.
 *
 * The decompilation's tools/port_filelist.py lists the functions (STAND_INS, the set menus): a new call into overlay 5
 * in a boot file stops that tool, and then the link here, until it gets a stand-in. Each stand-in has the types of the
 * caller's declaration, so the debugger shows what the call passed.
 *
 * Compiled with the game's settings, so the types are the decompilation's. */
#include "common.h"

_Noreturn static void stand_in_reached(const char *name, const char *what) {
    port_fatal("%s: overlay 5's %s, which the developer boot does not have (step 16, phase D); overlay 1 called it "
               "while overlay %d is loaded in slot 2",
               name, what, (int)port_loaded_overlay(PORT_SLOT_2));
}

/* ---- The entries of the second slot ----
 * Overlay 1 calls the first, second and third function of the overlay in slot 2 (func_800DA0B0_ovl1,
 * func_800DA26C_ovl1, func_800DAAE8_ovl1, which ask port_loaded_overlay). */

void func_80106760_ovl5(void) {
    stand_in_reached("func_80106760_ovl5", "first entry (its set-up)");
}

void func_8010677C_ovl5(void) {
    stand_in_reached("func_8010677C_ovl5", "second entry");
}

s32 func_80106798_ovl5(void) {
    stand_in_reached("func_80106798_ovl5", "third entry (one frame)");
}

/* ---- Called by func_800E6EBC_ovl1 in the state that create-a-wrestler uses ---- */

void func_8010684C_ovl5(s32 wrestler) {
    (void)wrestler;
    stand_in_reached("func_8010684C_ovl5", "function for each wrestler of create-a-wrestler's screen");
}
