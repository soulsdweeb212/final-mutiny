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
 *   block finds zeros there. It rounds `bytes` up to a whole number of 16-byte units, as func_800007D4 does.
 *   It has no size limit like the N64's heap; if the PC itself runs out of memory, it stops the program.
 * - port_heap_free takes back a block of port_heap_alloc; the game's func_8000093C has already ignored NULL. It does not
 *   hand the block to the C library at once: the N64's func_8000093C leaves a freed block's bytes as they were, until
 *   the heap hands the block out again, and the game reads freed blocks. The menus' help texts (func_80117714_ovl3,
 *   from func_80117A84_ovl3) go on fading out for about 16 frames after the menus' cache has freed the text sheet that
 *   they point into (func_800DF694_ovl1 frees a resource that nothing has asked for in three frames). So the last
 *   FREED_KEPT blocks stay as they were, and each block that comes in sends the oldest one to free(). Turnbuckle Dive
 *   frees at once; its games were not seen reading a freed block.
 *
 * What follows a block: PORT_HEAP_FOLLOWER bytes of zeros, because the game's drawing reads past some blocks. On the
 * N64 that is memory like any other: the next block's header, then its bytes. Three places are known:
 * - func_800DB2A4_ovl1, which draws the intro's turned and zoomed pictures in tiles of 64 by 48 texels, loads one texel
 *   more on each side of a tile, and stops at row `height` and column `width` of the picture. The last ones are
 *   `height` - 1 and `width` - 1 (its sister func_800DB9E8_ovl1 stops there). So the bottom tiles load the row under
 *   the picture: for one of 128 by 128 texels at 4 bits, up to 33 bytes that are not the picture's.
 * - func_8011CE80_ovl3, which draws the menus' wide texts in strips, loads rows 0 to `height`: one too many as well.
 * - func_8013DCA4_ovl5, a slanted bar of the Smackdown Mall, makes a block of 4 vertices, and its list loads 8.
 * None of it shows: the texture coordinates of the first two end at row `height` - 1, and the bar's triangles use its 4
 * vertices. But the N64's RDP and RSP load it, and so does LibUltraShip's Fast3D, which reads the whole load of texels
 * to tell whether the texture has changed, and again to decode it. Turnbuckle Dive met reads past a picture in WCW/nWo
 * Revenge, whose drawing has the same routines; there they stay inside the 16-byte rounding.
 *
 * In the asan build the following bytes are closed to everyone but the drawing, and --capture, which writes down what
 * the drawing loads (port_heap_set_drawing). So AddressSanitizer still reports any other access past a block's last
 * unit, and the drawing's past the following bytes.
 * Adapted from Turnbuckle Dive's src/game_heap.c (MIT, Copyright (c) 2026 soulsdweeb212). */
#include <stdlib.h>

#include "game.h"

#if defined(__SANITIZE_ADDRESS__) /* GCC */
#define WITH_ASAN 1
#elif defined(__has_feature) /* Clang */
#if __has_feature(address_sanitizer)
#define WITH_ASAN 1
#endif
#endif

#define HEAP_UNIT 16   /* the N64's heap counts in units of this many bytes */
#define FREED_KEPT 256 /* freed blocks whose bytes stay as they were */

static uint32_t g_follower_bytes = PORT_HEAP_FOLLOWER;

/* The freed blocks that are kept, a ring: g_freed_next is where the next one goes, over the oldest. */
static void *g_freed[FREED_KEPT];
static unsigned g_freed_next;

/* ---- AddressSanitizer: who may read the bytes after a block ---- */

#if defined(WITH_ASAN)
#include <sanitizer/asan_interface.h>

/* The blocks that the game's heap holds, the freed ones that are kept too, and what follows each. */
typedef struct {
    void *block;
    char *follower;
    size_t follower_bytes;
} HeapBlock;

static HeapBlock *g_blocks;
static size_t g_block_count;
static size_t g_block_room;

static void follower_close(const HeapBlock *entry) {
    ASAN_POISON_MEMORY_REGION(entry->follower, entry->follower_bytes);
}

static void follower_open(const HeapBlock *entry) {
    ASAN_UNPOISON_MEMORY_REGION(entry->follower, entry->follower_bytes);
}

static void follower_add(void *block, size_t block_bytes) {
    HeapBlock entry;

    if (g_block_count == g_block_room) {
        const size_t room = g_block_room + 1024;
        HeapBlock *grown = realloc(g_blocks, room * sizeof(*grown));

        if (grown == NULL) {
            port_fatal("func_800007D4: no memory for the list of the heap's blocks");
        }
        g_blocks = grown;
        g_block_room = room;
    }
    entry.block = block;
    entry.follower = (char *)block + block_bytes;
    entry.follower_bytes = g_follower_bytes;
    follower_close(&entry);
    g_blocks[g_block_count] = entry;
    g_block_count++;
}

static void follower_remove(const void *block) {
    size_t i;

    for (i = 0; i < g_block_count; i++) {
        if (g_blocks[i].block == block) {
            g_block_count--;
            g_blocks[i] = g_blocks[g_block_count];
            return;
        }
    }
}

void port_heap_set_drawing(int drawing) {
    size_t i;

    for (i = 0; i < g_block_count; i++) {
        if (drawing) {
            follower_open(&g_blocks[i]);
        } else {
            follower_close(&g_blocks[i]);
        }
    }
}
#else
static void follower_add(void *block, size_t block_bytes) {
    (void)block;
    (void)block_bytes;
}

static void follower_remove(const void *block) {
    (void)block;
}

void port_heap_set_drawing(int drawing) {
    (void)drawing;
}
#endif

/* ---- The heap ---- */

void *port_heap_alloc(uint32_t bytes) {
    const size_t units = ((size_t)bytes + HEAP_UNIT - 1) / HEAP_UNIT;
    const size_t block_bytes = units != 0 ? units * HEAP_UNIT : HEAP_UNIT;
    void *block = calloc(1, block_bytes + g_follower_bytes);

    if (block == NULL) {
        port_fatal("func_800007D4: no memory for 0x%X bytes", bytes);
    }
    follower_add(block, block_bytes);
    return block;
}

/* Hands a freed block to the C library; NULL is ignored. */
static void release(void *block) {
    if (block != NULL) {
        follower_remove(block);
        free(block);
    }
}

void port_heap_free(void *block) {
    void *oldest = g_freed[g_freed_next];

    g_freed[g_freed_next] = block;
    g_freed_next = (g_freed_next + 1) % FREED_KEPT;
    release(oldest); /* NULL while the ring is not yet full */
}

void port_heap_release_freed(void) {
    unsigned i;

    for (i = 0; i < FREED_KEPT; i++) {
        release(g_freed[i]);
        g_freed[i] = NULL;
    }
    g_freed_next = 0;
}

void port_heap_set_follower(uint32_t bytes) {
    g_follower_bytes = bytes < PORT_HEAP_FOLLOWER ? bytes : PORT_HEAP_FOLLOWER;
}
