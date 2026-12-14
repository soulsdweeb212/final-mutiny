/* Turns the numbers in a loaded resource into the PC's byte order (res_convert.c). */
#ifndef FM_RES_CONVERT_H
#define FM_RES_CONVERT_H

#include <stdint.h>

/* What a resource holds, as far as the byte order goes. res_convert.c has the ids of each kind, and its layout. */
typedef enum {
    RES_UNSORTED = 0,  /* no file of the match program loads it, and nobody has decided on its byte order */
    /* Left as the ROM has them: the game reads them one byte or bit field at a time. */
    RES_COSTUMES,      /* rows of 0x26 bytes */
    RES_FLAGS,         /* two bits per move */
    RES_BITS,          /* a stream of bit fields */
    RES_ANIMATION_INFO, /* rows of 0x24 bytes, one per animation */
    RES_ANIMATION,     /* a pose stream, read from the ROM piece by piece */
    RES_FONT,          /* glyphs or small pictures without a header */
    /* Left big-endian: LibUltraShip's renderer, or the port's sound code, reads them so, and the game's PC code reads
     * their few 16-bit values with READ_BE16. */
    RES_MESH,
    RES_PICTURE,       /* a texture with its 8-byte header, or a palette */
    RES_SONG,
    /* Converted: the game's code reads their numbers as plain C integers. */
    RES_NAMES,         /* a table of 16-bit offsets, then the strings */
    RES_MOVES,         /* rows of 0x24 bytes */
    RES_NUMBERS        /* 16-bit numbers only */
} ResKind;

/* The kind of resource id, which runs from 1 to GAME_RES_COUNT. */
ResKind res_kind(uint32_t id);

/* Reverses the bytes of each number of a converted kind in place; the other kinds stay as they are. buf holds the
 * whole resource id, size bytes. Call it once for each load, from port_res_loaded. A second call undoes the first. A
 * converted resource of another size than the ROM's stops the program. */
void res_convert(uint32_t id, uint8_t *buf, int32_t size);

#endif
