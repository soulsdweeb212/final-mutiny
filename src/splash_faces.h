/* The pictures on the splash screen's cube (src/splash.cpp): Kane's mask in red, blue, green and purple on the four
 * sides, and his other mask on the top, each stretched edge to edge across its face, made from the textures of the
 * user's ROM when the program starts (src/splash_faces.c). Nothing of the ROM is kept in the repository. C and C++.
 * Adapted from Turnbuckle Dive's src/splash_faces.h (MIT, Copyright (c) 2026 soulsdweeb212). */
#ifndef FM_SPLASH_FACES_H
#define FM_SPLASH_FACES_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Five faces of 64x64 texels, RGBA16 in the N64's byte order (most significant byte first), as LibUltraShip's
 * renderer reads a texture: 8192 bytes each, one after the other. Faces 0 to 3 are the sides (red, blue, green,
 * purple), face 4 the top. */
#define SPLASH_FACES 5
#define SPLASH_SIDE_FACES 4
#define SPLASH_TOP_FACE 4
#define SPLASH_FACE_SIZE 64
#define SPLASH_FACE_BYTES (SPLASH_FACE_SIZE * SPLASH_FACE_SIZE * 2)

/* Loads the masks from the attached ROM (rom_attach) with the game's loader and makes the five faces in out. The
 * resource tables are opened for it and given back, so the game finds the heap as it would without the splash.
 * Returns 0, or -1 after printing why when a texture is not what the splash expects. */
int splash_faces_load(uint8_t out[SPLASH_FACES * SPLASH_FACE_BYTES]);

#ifdef __cplusplus
}
#endif

#endif
