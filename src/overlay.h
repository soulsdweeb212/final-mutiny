/* Loading an overlay on the PC (src/overlay.c). The decompilation's port.h declares port_overlay_load for the game. */
#ifndef FM_OVERLAY_H
#define FM_OVERLAY_H

#include <stdint.h>

/* row: the nine words of the game's overlay table that its loader func_8000073C gets. In this order: where the overlay
 * starts and ends in the ROM; the N64 address it is loaded at; where its code starts and ends in memory; its data; and
 * its variables that start as zeros. */
void port_overlay_load(const int32_t *row);

#endif
