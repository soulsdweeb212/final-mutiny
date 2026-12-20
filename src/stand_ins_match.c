/* A stand-in for the one function of overlay 1 that the match program's game files name: overlay 1's entry, which
 * func_800007AC calls while overlay 1 is loaded in slot 1 (it asks port_loaded_overlay). The match program has no
 * overlay 1, and its main loop calls the entry only with overlay 4 loaded (it skips overlays 2, 3 and 5), so this never
 * runs; it stops the program with its name if it does. The decompilation's tools/port_filelist.py lists it (STAND_INS,
 * the set match). The developer boot has overlay 1 and does not link this file (src/stand_ins_boot.c is its own). */
#include "game.h"

void func_800D9960_ovl1(void);

void func_800D9960_ovl1(void) {
    port_fatal("func_800D9960_ovl1: overlay 1's entry, which the match program does not have; func_800007AC called it "
               "while overlay 1 was loaded in slot 1");
}
