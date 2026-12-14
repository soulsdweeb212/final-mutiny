/* Loading an overlay on the PC (src/overlay.c). The decompilation's port.h declares port_overlay_load for the game. */
#ifndef FM_OVERLAY_H
#define FM_OVERLAY_H

#include <stdint.h>

/* row: the nine words of the game's overlay table that its loader func_8000073C gets. In this order: where the overlay
 * starts and ends in the ROM; the N64 address it is loaded at; where its code starts and ends in memory; its data; and
 * its variables that start as zeros. */
void port_overlay_load(const int32_t *row);

/* Calls hook(number) at the end of each port_overlay_load, with the overlay's number: 1 at the start of every pass of
 * the game's main loop (func_80026888), and 4 right before a match starts. It runs on the game's main thread, so it may
 * call game functions, and between a match's end and the next one's start every variable may be changed. NULL ends
 * that. */
void port_overlay_set_hook(void (*hook)(int number));

#endif
