/* Turns the numbers in a loaded resource into the PC's byte order (res_convert.c). */
#ifndef FM_RES_CONVERT_H
#define FM_RES_CONVERT_H

#include <stdint.h>

/* What a resource holds, as far as the byte order goes. res_convert.c has the ids of each kind, and its layout. */
typedef enum {
    RES_UNSORTED = 0,  /* no code was found that loads it */
    /* Left as the ROM has them: the game reads them one byte or bit field at a time. */
    RES_COSTUMES,      /* rows of 0x26 bytes */
    RES_FLAGS,         /* two bits per move */
    RES_BITS,          /* a stream of bit fields */
    RES_ANIMATION_INFO, /* rows of 0x24 bytes, one per animation */
    RES_ANIMATION,     /* a pose stream, read from the ROM piece by piece */
    RES_FONT,          /* glyphs or small pictures */
    RES_UNLOCKS,       /* rows of three 16-bit numbers, which the game puts together from single bytes */
    RES_EDITOR_TABLE,  /* create-a-wrestler's lists of names, settings and moves, and its tables of parts */
    /* Left big-endian: LibUltraShip's renderer, or the port's sound code, reads them so, and the game's PC code reads
     * their few 16-bit values with READ_BE16. */
    RES_MESH,
    RES_PICTURE,       /* a texture with its 8-byte header, or a palette */
    RES_TEXELS,        /* the texels of a picture, without a header */
    RES_BACKDROP_TILE, /* one of the 40 tiles of a menu's backdrop; a backdrop's first tile has the palette first */
    RES_SONG,
    /* Converted: the game's code reads their numbers as plain C integers. */
    RES_NAMES,         /* a table of 16-bit offsets, then the strings */
    RES_MOVES,         /* rows of 0x24 bytes */
    RES_NUMBERS,       /* 16-bit numbers only */
    RES_TEXT_SHEET,    /* a table of 16-bit offsets, then the texts */
    RES_MENU_PICTURE,  /* a "TEX" picture: its header's three 16-bit numbers; the palette and texels stay */
    RES_FRAME_BANK     /* a count, a table of 32-bit offsets, then the frames' texels */
} ResKind;

/* The kind of resource id, which runs from 1 to GAME_RES_COUNT. */
ResKind res_kind(uint32_t id);

/* Reverses the bytes of each number of a converted kind in place; the other kinds stay as they are. buf holds the
 * whole resource id, size bytes. Call it once for each load, from port_res_loaded. A second call undoes the first. A
 * converted resource of another size or layout than the ROM's stops the program. */
void res_convert(uint32_t id, uint8_t *buf, int32_t size);

#endif
