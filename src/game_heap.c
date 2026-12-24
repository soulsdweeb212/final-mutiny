/* The game's heap on PC: port_heap_alloc and port_heap_free, which the game's func_800007D4 and func_8000093C (the
 * decompilation's src/main) call on PC.
 *
 * Why the game's own heap cannot run on a 64-bit PC as it is: every heap block starts with a header
 * {next pointer, u32 size, u64 magic}, which is 16 bytes on the N64 but 24 on a 64-bit PC, where the pointer is 8 bytes
 * and the u64 must start at a multiple of 8. func_800007D4 counts the heap's size (0x22180) and each request in 16-byte
 * units, but it moves from block to block in units of a header; with 24-byte units the heap would reach 1.5 times past
 * the 0x221800 bytes it clears, its memory at the N64 address D_8016E000, which the PC build does not have either.
 * So on PC the two game functions hand the work to these, on top of calloc and free:
 * - port_heap_alloc returns a block of at least `bytes` bytes, aligned for any type like the game's 16-byte heap
 *   units, and filled with zeros: the N64 clears its whole heap the first time it allocates, so the first use of each
 *   block finds zeros there. It rounds `bytes` up to a whole number of 16-byte units, as func_800007D4 does, because
 *   game code may read into that rounding: Turnbuckle Dive found such reads in WCW/nWo Revenge's menus, whose heap is
 *   the same design; whether No Mercy's code has them is not known yet.
 *   AddressSanitizer (the asan preset) reports an access past the rounded block. It has no size limit like the N64's
 *   heap; if the PC itself runs out of memory, it stops the program.
 * - port_heap_free takes back a block of port_heap_alloc; the game's func_8000093C has already ignored NULL. It does not
 *   hand the block to the C library at once: the N64's func_8000093C leaves a freed block's bytes as they were, until
 *   the heap hands the block out again, and the game reads freed blocks. The menus' help texts (func_80117714_ovl3,
 *   from func_80117A84_ovl3) go on fading out for about 16 frames after the menus' cache has freed the text sheet that
 *   they point into (func_800DF694_ovl1 frees a resource that nothing has asked for in three frames). So the last
 *   FREED_KEPT blocks stay as they were, and each block that comes in sends the oldest one to free(). Turnbuckle Dive
 *   frees at once; its games were not seen reading a freed block.
 * Adapted from Turnbuckle Dive's src/game_heap.c (MIT, Copyright (c) 2026 soulsdweeb212). */
#include <stdlib.h>

#include "game.h"

#define FREED_KEPT 256 /* freed blocks whose bytes stay as they were */

/* The freed blocks that are kept, a ring: g_freed_next is where the next one goes, over the oldest. */
static void *g_freed[FREED_KEPT];
static unsigned g_freed_next;

void *port_heap_alloc(uint32_t bytes) {
    size_t rounded = ((size_t)bytes + 15) & ~(size_t)15; /* the game's 16-byte units */
    void *block = calloc(1, rounded != 0 ? rounded : 16);

    if (block == NULL) {
        port_fatal("func_800007D4: no memory for 0x%X bytes", bytes);
    }
    return block;
}

void port_heap_free(void *block) {
    void *oldest = g_freed[g_freed_next];

    g_freed[g_freed_next] = block;
    g_freed_next = (g_freed_next + 1) % FREED_KEPT;
    free(oldest); /* NULL while the ring is not yet full */
}

void port_heap_release_freed(void) {
    unsigned i;

    for (i = 0; i < FREED_KEPT; i++) {
        free(g_freed[i]);
        g_freed[i] = NULL;
    }
    g_freed_next = 0;
}
