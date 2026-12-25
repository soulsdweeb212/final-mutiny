/* The viewer's three source files and what they share:
 * - main.cpp is the program: its options, the window (LibUltraShip), the frame it draws, --check and --dump. It uses
 *   LibUltraShip's headers, which a file that includes the game's headers must not (both define Gfx).
 * - viewer_rom.c opens the ROM, reads resource ids and checks that each resource is of the kind it is used as, before
 *   the game's code sees it. It is port code like src/, compiled with the port's strict settings.
 * - viewer_game.c calls the game's own functions, compiled from the decompilation, to turn a model, a sprite or a
 *   picture into display lists. It includes the game's headers to use the game's types, so it is compiled with the
 *   game's settings.
 * This header uses only C types, so all three can include it. The display-list commands the game writes are 16 bytes,
 * two pointer-sized words, the layout of LibUltraShip's Gfx (the decompilation's port.h checks it).
 * Adapted from Turnbuckle Dive's viewer/viewer.h (MIT, Copyright (c) 2026 soulsdweeb212). */
#ifndef FM_VIEWER_H
#define FM_VIEWER_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- viewer_rom.c ---- */

/* Exit code of a check that cannot run because there is no ROM; CTest reports such a test as skipped. */
#define VIEWER_EXIT_SKIP 77

/* Finds and checks the ROM, as final-mutiny-match does (src/rom.h: the path given, else $FM_ROM, else baserom.z64 in
 * the current folder, else in the decompilation's folder), and starts the game's code on it (res_init). Returns 0, or
 * VIEWER_EXIT_SKIP when no ROM was given and none was found, or 1 after printing why the ROM cannot be used. */
int viewer_open_rom(const char *path);
/* Lets the ROM go again. */
void viewer_close_rom(void);

/* Reads a resource id written in decimal or in hex with 0x. Returns 1 and sets *id if it is one of the game's ids
 * (1 to 0x4C02), else prints why not, naming the option it was given to, and returns 0. */
int viewer_parse_id(const char *option, const char *text, uint32_t *id);
/* The same check for an id that is already a number, read from where: 1 if it is one of the game's ids, else 0 after
 * printing why not. */
int viewer_check_id(const char *where, uint32_t id);

/* Each checks that a resource is of the kind named and prints why not: 1 if it is, 0 if not. A mesh: its counts of
 * vertices (at most 64) and triangles fit its size and the game's mesh buffer, and every triangle names vertices it
 * has. A texture of the kind the game draws on models (CI4 or CI8, with the 8-byte header func_8000E784 reads): its
 * size fits its header, and it fits in the N64's texture memory. A sprite texture: the same header, always read as CI4
 * (func_80023250). A palette: big enough for the texture (16 entries for CI4, 256 for CI8). A picture: a TEX resource
 * whose texels and palette fit its size. */
int viewer_check_mesh(uint32_t id);
int viewer_check_texture(uint32_t id, uint32_t *paletteEntries);
int viewer_check_sprite_texture(uint32_t id);
int viewer_check_palette(uint32_t id, uint32_t entries);
int viewer_check_picture(uint32_t id);

/* ---- viewer_game.c ---- */

/* One part of a model, such as a corner of the ring, made ready to draw by the game's own code, the way the game's
 * func_8000C58C (load a mesh with func_8000C398) and func_8000CA18 (give it a texture) do it. */
typedef struct {
    uint32_t mesh;
    uint32_t texture;
    uint32_t palette;
    void *record; /* the game's record of the part (ModelPart in the decompilation's port.h) */

    /* What the frame needs: a G_VTX of the vertices into slots first_vertex and up, then a G_DL to material_list,
     * which sets the render state, loads the texture and goes on to the triangle list. */
    const void *vertices; /* vertex_count Vtx, 16 bytes each, written by the game's func_8000C1A8 */
    uint32_t vertex_count;
    uint32_t first_vertex;
    const void *material_list;   /* written by the game's func_8000E784 */
    const void *triangle_list;   /* written by the game's func_8000BEB0; ends with G_ENDDL */
    uint32_t triangle_list_size; /* the commands its buffer holds */
    uint32_t triangle_count;
} ViewerPart;

/* Loads a mesh, a texture and its palette with the game's own functions and builds the part's display lists with
 * them. The ids must have passed the viewer_check_ functions first: the game's functions trust what they are given. */
void viewer_part_load(uint32_t mesh, uint32_t texture, uint32_t palette, ViewerPart *part);
void viewer_part_free(ViewerPart *part);

/* One of the game's effect sprites (the frames of the sprite animations it plays in a match) made ready to draw by the
 * game's own code, the way its func_80023E9C loads it and func_8002365C draws it: a CI4 texture whose palette the game
 * turns into IA16 (func_80010800), and a primitive colour from the game's table for the sprite's kind. */
typedef struct {
    uint32_t texture;
    uint32_t palette;
    uint32_t kind;
    void *pair; /* the texture's and the palette's buffers (SpritePair in the decompilation's port.h) */

    /* What the frame needs: the primitive colour, then a G_DL to material_list, which sets the render state and loads
     * the palette and the texels; then the palette type IA16, a G_VTX of the four vertices into slots 0 to 3 and two
     * triangles. */
    uint8_t colour[4];     /* red, green, blue and alpha */
    const void *vertices;  /* 4 Vtx, 16 bytes each, written by the game's func_8001072C */
    const void *material_list; /* written by the game's func_80023250; ends with G_ENDDL */
} ViewerSprite;

/* Loads an effect sprite's texture and palette with the game's own functions and builds its material list with them,
 * for a sprite of the given kind (0 to 7). The ids must have passed viewer_check_sprite_texture and
 * viewer_check_palette (16 entries) first. */
void viewer_sprite_load(uint32_t texture, uint32_t palette, uint32_t kind, ViewerSprite *sprite);
void viewer_sprite_free(ViewerSprite *sprite);

/* A TEX picture loaded by the game's loader, and the parts of it the game draws: the palette of 16 or 256 big-endian
 * RGBA5551 entries, and the texels, 4 or 8 bits each, row by row. */
typedef struct {
    uint32_t id;
    void *data; /* the whole resource, from the game's heap */
    uint32_t width;
    uint32_t height;
    uint32_t bits;
    uint32_t palette_entries;
    const uint8_t *palette;
    const uint8_t *texels;
} ViewerPicture;

/* Loads a picture that passed viewer_check_picture. */
void viewer_picture_load(uint32_t id, ViewerPicture *picture);
void viewer_picture_free(ViewerPicture *picture);

/* The most commands viewer_picture_draw can write for picture. */
uint32_t viewer_picture_max_commands(const ViewerPicture *picture);
/* Writes the commands with which the game's func_800DC3C0_ovl1 draws picture at its own size with its top left corner
 * at (x, y) of the 480x240 frame, into commands, which holds capacity of them, and returns how many it wrote: a call
 * of the game's render settings for pictures, the palette's load, and the tiles of the game's func_800DACD8_ovl1. The
 * caller sets the rest of the render state first, as the game's frame does. */
uint32_t viewer_picture_draw(const ViewerPicture *picture, int32_t x, int32_t y, void *commands, uint32_t capacity);

#ifdef __cplusplus
}
#endif

#endif
