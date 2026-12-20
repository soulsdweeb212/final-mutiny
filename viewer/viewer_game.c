/* The viewer's calls into the game's own code (viewer.h says how the viewer's files fit together). This file includes
 * the game's headers, because it fills in the game's records, whose layouts on the PC only those headers know
 * (ModelPart and SpritePair in the decompilation's port.h). So CMake compiles it with the game's settings, like the
 * game files themselves. It includes no C library header before common.h, whose NULL would then redefine the
 * library's: it takes its memory from the game's heap, like the game, and clears records by assignment. viewer.h comes
 * after common.h, and its <stddef.h> replaces common.h's NULL with its own, which is the same.
 * Adapted from Turnbuckle Dive's viewer/viewer_game.c (MIT, Copyright (c) 2026 soulsdweeb212). */
#include "common.h"

#include "viewer.h"

/* The game data this file reads beside the game's functions (the port's src/game_data.c fills it from the ROM): the
 * effect sprites' colours, one table each for red, green, blue and alpha with a byte per kind of sprite, and overlay
 * 1's render settings for pictures, a display list of six N64 commands. The game files that read them declare them
 * this way (func_8002365C.c, func_800DC3C0_ovl1.c). */
extern u8 D_80052CC4[];
extern u8 D_80052CCC[];
extern u8 D_80052CD4[];
extern u8 D_80052CDC[];
extern u8 D_F3780[];

/* The game's func_8000C58C gives a model part its mesh: it sets the part's pool to its own argument (0, the heap, for
 * the ring's corners, which func_8001B548 builds) and calls func_8000C398, which loads the mesh into the game's mesh
 * buffer and builds the part's vertices, triangle list and untextured material list in one heap block. Then
 * func_8001B548 calls func_8000CA18, which loads the texture and its palette (func_8000C8CC) and writes the material
 * list again with them (func_8000E784, mode 0: with the render state the game draws the ring's parts with). The viewer
 * calls the same functions in the same order; what func_8000C58C does besides (the scene node it hangs the part on) is
 * the viewer's frame's work. */
void viewer_part_load(uint32_t mesh, uint32_t texture, uint32_t palette, ViewerPart *view) {
    ModelPart *part;

    *view = (ViewerPart){ 0 };
    part = func_800007D4(sizeof(*part));
    *part = (ModelPart){ 0 };
    part->pool = NULL;
    func_8000C398(part, (u16)mesh);
    func_8000CA18(part, (s16)texture, (s16)palette);

    view->mesh = mesh;
    view->texture = texture;
    view->palette = palette;
    view->record = part;
    view->vertices = part->vtx;
    view->vertex_count = (u32)part->vtxCount;
    view->first_vertex = (u32)part->firstVtx;
    view->material_list = part->dl;
    view->triangle_list = part->tri;
    /* func_8000C314 gives the triangle list triangles / 2 + 5 commands: 2 geometry-mode commands, one per two
     * triangles (plus one for an odd last triangle), a pipe sync and the end. */
    view->triangle_list_size = (u32)(part->triCount / 2 + 5);
    view->triangle_count = (u32)part->triCount;
}

void viewer_part_free(ViewerPart *view) {
    ModelPart *part = view->record;

    if (part != NULL) {
        func_8000093C(part->block);
        func_8000093C(part->tex);
        func_8000093C(part->pal);
        func_8000093C(part);
    }
    *view = (ViewerPart){ 0 };
}

/* The room for a sprite's material list: the game gives each of its sprites' lists 0x200 bytes, 64 of the N64's 8-byte
 * commands. Here a command is 16 bytes, so 64 of them keep the same room. func_80023250 writes 18. */
#define SPRITE_COMMANDS 64

/* The game's func_80023E9C loads each effect sprite's texture and palette into a pair of buffers (func_8000F944), turns
 * the palette into IA16 (func_80010800, mode 1), and makes the four vertices all its sprites share (func_8001072C);
 * func_8002365C then sets the sprite kind's colour and writes the sprite's material list (func_80023250), whose last
 * command it overwrites with its own. The viewer does the same, and leaves func_80023250's G_ENDDL at the list's end:
 * its frame writes the commands func_8002365C adds after it (viewer/main.cpp). */
void viewer_sprite_load(uint32_t texture, uint32_t palette, uint32_t kind, ViewerSprite *sprite) {
    SpritePair *pair;
    u8 *vertices;
    Gfx *list;
    u32 colour;

    *sprite = (ViewerSprite){ 0 };
    if (kind > 7) {
        port_fatal("viewer_sprite_load: sprite kind %u; the game's tables have kinds 0 to 7", kind);
    }
    pair = func_800007D4(sizeof(*pair));
    *pair = (SpritePair){ 0 };
    func_8000F944(pair, (s16)texture, (s16)palette);
    func_80010800(pair->pal, 1);

    vertices = func_800007D4(4 * 16);
    func_8001072C(vertices + 0 * 16, -0x28, -0x28, 0x10, 0x3F0, 0, 0, 0, 0xFF);
    func_8001072C(vertices + 1 * 16, 0x28, -0x28, 0x3EF, 0x3F0, 0, 0, 0, 0xFF);
    func_8001072C(vertices + 2 * 16, -0x28, 0x28, 0x10, 0xF, 0, 0, 0, 0xFF);
    func_8001072C(vertices + 3 * 16, 0x28, 0x28, 0x3EF, 0xF, 0, 0, 0, 0xFF);

    list = func_800007D4(SPRITE_COMMANDS * sizeof(Gfx));
    func_80023250(pair, list, (u16)kind);

    /* The colour func_8002365C sets: in the game's grey mode a fixed grey (white for kind 6), else the kind's colour
     * from the tables. */
    if (D_80047EB0 == 1) {
        colour = kind == 6 ? 0xFFFFFF7F : 0x7F7F7F7F;
    } else {
        colour = ((u32)D_80052CC4[kind] << 24) | ((u32)D_80052CCC[kind] << 16) | ((u32)D_80052CD4[kind] << 8) |
                 D_80052CDC[kind];
    }

    sprite->texture = texture;
    sprite->palette = palette;
    sprite->kind = kind;
    sprite->pair = pair;
    sprite->colour[0] = (uint8_t)(colour >> 24);
    sprite->colour[1] = (uint8_t)(colour >> 16);
    sprite->colour[2] = (uint8_t)(colour >> 8);
    sprite->colour[3] = (uint8_t)colour;
    sprite->vertices = vertices;
    sprite->material_list = list;
}

void viewer_sprite_free(ViewerSprite *sprite) {
    SpritePair *pair = sprite->pair;

    if (pair != NULL) {
        func_8000093C(pair->tex);
        func_8000093C(pair->pal);
        func_8000093C(pair);
        func_8000093C((void *)sprite->vertices);
        func_8000093C((void *)sprite->material_list);
    }
    *sprite = (ViewerSprite){ 0 };
}

/* The game finds its pictures in overlay 1's picture cache (func_800DF3BC_ovl1), which the port cannot run yet. So the
 * viewer loads a picture with the game's loader into a block of the game's heap, and reads it as func_800E0680_ovl1
 * does: the palette 16 bytes in, after the header, and the texels after the palette's entries, whose count is the
 * header's paletteCount. The header is port_decls.h's MenuPicture, whose numbers the loader has turned into the PC's
 * byte order (src/res_convert.c). */
void viewer_picture_load(uint32_t id, ViewerPicture *picture) {
    ResDesc desc;
    u8 *data;
    MenuPicture *header;

    *picture = (ViewerPicture){ 0 };
    func_80003BD0(&desc, (u16)id);
    data = func_800007D4((u32)desc.size);
    func_80003C94((u16)id, data);

    header = (MenuPicture *)data;
    picture->id = id;
    picture->data = data;
    picture->width = header->width;
    picture->height = header->height;
    picture->bits = header->bitsPerTexel;
    picture->palette_entries = header->paletteCount;
    picture->palette = data + 0x10;
    picture->texels = picture->palette + picture->palette_entries * 2;
}

void viewer_picture_free(ViewerPicture *picture) {
    func_8000093C(picture->data);
    *picture = (ViewerPicture){ 0 };
}

/* func_800DACD8_ovl1 draws a picture in tiles 64 texels wide and 48 rows high (4-bit pictures) or 24 (8-bit ones), with
 * 10 commands per tile. Before them come the call of the render settings, the palette's load (6 commands) and the
 * texture perspective. */
uint32_t viewer_picture_max_commands(const ViewerPicture *picture) {
    uint32_t rows = picture->bits == 4 ? 48 : 24;

    return 8 + ((picture->width + 63) / 64) * ((picture->height + rows - 1) / rows) * 10;
}

/* Overlay 1's render settings for pictures (D_F3780) as the PC's commands: the ROM's six 8-byte commands, each word
 * read big-endian into a 16-byte command. None of them holds an address, which would need DL_ADDR: they clear the
 * depth buffer and culling from the geometry mode, read palettes as RGBA16, set the colour combiner and turn texture
 * perspective on, and the last ends the list. */
static Gfx sPictureSettings[6];

static void picture_settings(void) {
    static const u8 kOpcodes[6] = { 0xE7, 0xD9, 0xE3, 0xFC, 0xE3, 0xDF };
    u32 i;

    for (i = 0; i < 6; i++) {
        sPictureSettings[i].w0 = READ_BE32(D_F3780 + i * 8);
        sPictureSettings[i].w1 = READ_BE32(D_F3780 + i * 8 + 4);
        if ((sPictureSettings[i].w0 >> 24) != kOpcodes[i]) {
            port_fatal("viewer: command %u of overlay 1's picture settings (D_F3780) is 0x%08X; the viewer expects the "
                       "opcode 0x%02X there",
                       (unsigned)i, (unsigned)sPictureSettings[i].w0, kOpcodes[i]);
        }
    }
}

/* func_800DC3C0_ovl1 draws a picture at its own size (its flag 0x20) this way: it calls the render settings, loads the
 * palette (16 or 256 RGBA16 entries) into the upper half of texture memory, turns texture perspective off, and lets
 * func_800DACD8_ovl1 write the tiles, with the picture's width and height for both the size it has and the size it is
 * drawn at. The words are the game's. */
uint32_t viewer_picture_draw(const ViewerPicture *picture, int32_t x, int32_t y, void *commands, uint32_t capacity) {
    Gfx *start = commands;
    Gfx *g = start;

    if (capacity < viewer_picture_max_commands(picture)) {
        port_fatal("viewer_picture_draw: room for %u commands, and a %ux%u picture can take %u", capacity,
                   picture->width, picture->height, viewer_picture_max_commands(picture));
    }
    picture_settings();
    g->w0 = 0xDE000000;
    g->w1 = DL_ADDR(sPictureSettings);
    g++;
    g->w0 = 0xFD100000;
    g->w1 = DL_ADDR(picture->palette);
    g++;
    g->w0 = 0xE8000000;
    g->w1 = 0;
    g++;
    g->w0 = 0xF5000100;
    g->w1 = 0x07000000;
    g++;
    g->w0 = 0xE6000000;
    g->w1 = 0;
    g++;
    g->w0 = 0xF0000000;
    g->w1 = picture->bits == 8 ? 0x073FC000 : 0x0703C000;
    g++;
    g->w0 = 0xE7000000;
    g->w1 = 0;
    g++;
    g->w0 = 0xE3000C00;
    g->w1 = 0;
    g++;
    func_800DACD8_ovl1(&g, (void *)picture->texels, picture->bits == 8, x, y, (s32)picture->width,
                       (s32)picture->height, (s32)picture->width, (s32)picture->height);
    return (uint32_t)(g - start);
}
