/* Stand-ins for the functions and variables of overlays that a program does not have (src/stand_ins_boot.c for the
 * developer boot, src/stand_ins_match.c for the match program). C only. */
#ifndef FM_STAND_INS_H
#define FM_STAND_INS_H

/* The developer boot: stops the program, with the variable's name, if overlay 1 has written one of overlay 3's
 * variables (stand_ins_boot.c). On the N64 their memory is then the second slot's overlay's own, so a write means that
 * the game has run code of the menus. Called by the boot after every frame. */
void stand_ins_check(void);

#endif
