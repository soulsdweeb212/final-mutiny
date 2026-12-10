/* Helpers shared by the ROM tests. They turn a .z64 image into the other two byte orders with code of their own, not
 * rom.c's, so that a mistake in rom.c's conversion cannot cancel itself out. Every copy stays in memory. */
#ifndef FM_ROM_TEST_UTIL_H
#define FM_ROM_TEST_UTIL_H

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "rom.h"

/* A malloc'd copy of a .z64 image in the given byte order. .n64 reverses each 4-byte word; .v64 swaps each pair of
 * bytes. */
static uint8_t *copy_in_order(const uint8_t *z64, size_t size, RomByteOrder order) {
    uint8_t *out = malloc(size);
    size_t i;

    if (out == NULL) {
        return NULL;
    }
    for (i = 0; i < size; i++) {
        size_t from = i;

        if (order == ROM_ORDER_N64) {
            from = (i & ~(size_t)3) | (3 - (i & 3));
        } else if (order == ROM_ORDER_V64) {
            from = i ^ 1;
        }
        out[i] = z64[from];
    }
    return out;
}

#endif
