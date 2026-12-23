/* Loading an overlay on the PC (src/overlay.c). The decompilation's port.h declares port_overlay_load for the game. */
#ifndef FM_OVERLAY_H
#define FM_OVERLAY_H

#include <stdint.h>

/* row: the nine words of the game's overlay table that its loader func_8000073C gets. In this order: where the overlay
 * starts and ends in the ROM; the N64 address it is loaded at; where its code starts and ends in memory; its data; and
 * its variables that start as zeros. */
void port_overlay_load(const int32_t *row);

/* Calls hook(number) at the end of each port_overlay_load, with the overlay's number: 1 at the start of every pass of
 * the game's main loop (func_80026888), 2 before the logos, the intro and the title and 3 before the menus (the
 * developer boot), and 4 right before a match starts. It runs on the game's main thread, so it may call game functions, and between a match's end
 * and the next one's start every variable may be changed. In the developer boot it is also called with 5 for the
 * overlay that the program does not have, before the program stops: the hook may end the run (game_sdk_stop). NULL
 * ends that. */
void port_overlay_set_hook(void (*hook)(int number));

/* Which overlay is loaded in a slot: slot 1 at 0x800D9960 holds overlay 1 or 4, slot 2 at 0x80106760 overlay 2 or 3 (in the
 * developer boot; 5 stops the program); 0 before the first load, and for slot 2 while overlay 4 fills both. The
 * decompilation's port.h declares it for game code that calls an address where several overlays have a function. */
int32_t port_loaded_overlay(int32_t slot);

/* The port, from 0, whose controller man reads in the match: overlay 4's D_8016B9D0[man]. The main program's
 * func_80017780 calls it to start a rumble, only while overlay 4 is loaded; it stops the program otherwise. */
int32_t port_match_man_port(int32_t man);

#endif
