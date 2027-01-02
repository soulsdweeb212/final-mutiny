/* Tests the game's heap on PC (src/game_heap.c): what a block holds, what follows it and who may read that. It needs no
 * ROM and no game code. In the asan build it also asks AddressSanitizer which bytes it would report.
 *
 * Usage: game_heap [CONTROL]. A control plants a mistake, which the test must report:
 *   exact     the blocks are followed by nothing (the asan build only: the other builds cannot tell)
 *   left-open the drawing is never said to have ended (the asan build only)
 * Exit code: 0 all right, 1 not. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "game.h"

#if defined(__SANITIZE_ADDRESS__) /* GCC */
#define WITH_ASAN 1
#elif defined(__has_feature) /* Clang */
#if __has_feature(address_sanitizer)
#define WITH_ASAN 1
#endif
#endif

#if defined(WITH_ASAN)
#include <sanitizer/asan_interface.h>
#endif

#define PICTURE_BYTES 8240 /* a picture of 128 by 128 texels at 4 bits, with its header and palette */
#define ODD_BYTES 33       /* rounded up to 48 */
#define ODD_BYTES_ROUNDED 48
#define BLOCKS 3000        /* more than the list of the heap's blocks first has room for */

static int g_failed;

static void expect(int ok, const char *what) {
    printf("%s: %s\n", ok ? "ok" : "FAIL", what);
    if (!ok) {
        g_failed = 1;
    }
}

static int all_zero(const uint8_t *bytes, size_t count) {
    size_t i;

    for (i = 0; i < count; i++) {
        if (bytes[i] != 0) {
            return 0;
        }
    }
    return 1;
}

/* Whether AddressSanitizer lets a program read count bytes; 1 in a build without it. */
static int may_read(const uint8_t *bytes, size_t count) {
#if defined(WITH_ASAN)
    return __asan_region_is_poisoned((void *)bytes, count) == NULL;
#else
    (void)bytes;
    (void)count;
    return 1;
#endif
}

/* Whether AddressSanitizer reports a read of this one byte; 1 in a build without it. */
static int is_reported(const uint8_t *byte) {
#if defined(WITH_ASAN)
    return __asan_address_is_poisoned(byte);
#else
    (void)byte;
    return 1;
#endif
}

/* The first and the last byte that follow a block, and the one after those. */
static void check_closed(const uint8_t *block, size_t block_bytes, const char *what) {
    const uint8_t *follower = block + block_bytes;

    expect(is_reported(follower) && is_reported(follower + PORT_HEAP_FOLLOWER - 1) &&
               is_reported(follower + PORT_HEAP_FOLLOWER), what);
}

static void check_open(const uint8_t *block, size_t block_bytes, const char *what) {
    const uint8_t *follower = block + block_bytes;
    const int readable = may_read(follower, PORT_HEAP_FOLLOWER);

    expect(readable && all_zero(follower, PORT_HEAP_FOLLOWER), what);
}

int main(int argc, char **argv) {
    const char *control = argc > 1 ? argv[1] : "";
    const int left_open = strcmp(control, "left-open") == 0;
    static uint8_t *blocks[BLOCKS];
    uint8_t *picture;
    uint8_t *odd;
    uint8_t *empty;
    int i;

    if (strcmp(control, "exact") == 0) {
        port_heap_set_follower(0);
    }

    /* The blocks themselves. */
    picture = port_heap_alloc(PICTURE_BYTES);
    odd = port_heap_alloc(ODD_BYTES);
    empty = port_heap_alloc(0);
    expect((uintptr_t)picture % 16 == 0 && (uintptr_t)odd % 16 == 0, "a block starts at a multiple of 16 bytes");
    expect(all_zero(picture, PICTURE_BYTES) && all_zero(odd, ODD_BYTES_ROUNDED) && all_zero(empty, 16),
           "a new block holds zeros, to the end of its last 16 bytes");

    /* What follows them: for the drawing only. */
    check_closed(picture, PICTURE_BYTES, "the game's own read past a picture is reported");
    check_closed(odd, ODD_BYTES_ROUNDED, "the game's own read past a rounded block is reported");
    port_heap_set_drawing(1);
    check_open(picture, PICTURE_BYTES, "the drawing may read the zeros that follow a picture");
    check_open(odd, ODD_BYTES_ROUNDED, "the drawing may read the zeros that follow a rounded block");
    expect(is_reported(picture + PICTURE_BYTES + PORT_HEAP_FOLLOWER), "the drawing's read past those is reported");
    if (!left_open) {
        port_heap_set_drawing(0);
    }
    check_closed(picture, PICTURE_BYTES, "after the drawing the read past a picture is reported again");

    /* Freed blocks: the menus' texts are still drawn for some frames. */
    memset(picture, 0x5A, PICTURE_BYTES);
    port_heap_free(picture);
    port_heap_set_drawing(1);
    expect(may_read(picture, PICTURE_BYTES) && picture[0] == 0x5A && picture[PICTURE_BYTES - 1] == 0x5A,
           "a freed block keeps its bytes");
    check_open(picture, PICTURE_BYTES, "the drawing may read the zeros that follow a freed block");
    port_heap_set_drawing(0);

    /* Many blocks, freed in another order than they were made in. */
    for (i = 0; i < BLOCKS; i++) {
        blocks[i] = port_heap_alloc(16);
    }
    for (i = 0; i < BLOCKS; i += 2) {
        port_heap_free(blocks[i]);
    }
    port_heap_release_freed();
    port_heap_set_drawing(1);
    check_open(blocks[1], 16, "with half of many blocks freed, the drawing may read what follows the first kept");
    check_open(blocks[BLOCKS - 1], 16, "and what follows the last");
    port_heap_set_drawing(0);
    check_closed(blocks[1], 16, "after the drawing the read past the first kept is reported");
    check_closed(blocks[BLOCKS - 1], 16, "and the read past the last");
    for (i = 1; i < BLOCKS; i += 2) {
        port_heap_free(blocks[i]);
    }
    port_heap_free(odd);
    port_heap_free(empty);
    port_heap_release_freed();

    printf("game_heap: %s\n", g_failed ? "FAILED" : "passed");
    return g_failed;
}
