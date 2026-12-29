/* The splash screen's cube faces (src/splash_faces.h), made from Kane's masks in the user's ROM.
 *
 * Kane is the wrestler with id 4. The game loads his mask as texture 0x2652 with palette 0x2651 for costumes 0, 2 and
 * 3 (red, black and silver), and as 0x2650 with 0x264F for costume 1 (mostly red); which body part each one is was
 * read from the pictures, not traced in the code (inferred). Both are CI4, 32 texels wide and 64 high, and transparent
 * around the mask. A side of the cube is 64x64: the mask's opaque box (the smallest rectangle holding all its opaque
 * texels, found in each mask) is stretched across the whole side, edge to edge, each texel of the side taking the
 * nearest texel of the box (no blending). The mask's transparent texels inside the box take a dark tint of the side's
 * colour.
 *
 * The colours change in the palette alone, so the mask keeps its shading: each palette colour whose saturation is
 * above SATURATED (the mask's reds) takes the side's hue and keeps its saturation and value; the greys, the blacks and
 * the silver stay as they are.
 *
 * A texture starts with an 8-byte header: byte 2 is 1 for 8-bit palette indices (CI8), else they are 4-bit (CI4);
 * bytes 6 and 7 give the width and height as powers of two. A palette is RGBA16 colours (5 bits each of red, green and
 * blue, then 1 of alpha), most significant byte first. Both stay in the N64's byte order when they are loaded
 * (src/res_convert.c: RES_PICTURE).
 *
 * Adapted from Turnbuckle Dive's src/splash_faces.c (MIT, Copyright (c) 2026 soulsdweeb212). */
#include "splash_faces.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "resources.h"

#define KANE_MASK_TEXTURE 0x2652     /* costumes 0, 2 and 3 */
#define KANE_MASK_PALETTE 0x2651
#define KANE_RED_MASK_TEXTURE 0x2650 /* costume 1 */
#define KANE_RED_MASK_PALETTE 0x264F

#define MASK_WIDTH 32
#define MASK_HEIGHT 64
#define MASK_TEXELS (MASK_WIDTH * MASK_HEIGHT)
#define PALETTE_COLOURS 16 /* a CI4 texture's palette */
#define TEXTURE_HEADER_BYTES 8
#define TEXTURE_FORMAT_BYTE 2 /* 1: CI8 */
#define TEXTURE_WIDTH_BYTE 6  /* log2 of the width */
#define TEXTURE_HEIGHT_BYTE 7 /* log2 of the height */
#define FORMAT_CI8 1

#define SATURATED 0.25f       /* a palette colour more saturated than this is one of the mask's reds */
#define FILL_SATURATION 0.85f /* the dark tint where the mask is transparent */
#define FILL_VALUE 0.20f

#define RED_HUE 0.0f /* the fill of the red sides; their masks keep the ROM's reds */
#define BLUE_HUE 220.0f
#define GREEN_HUE 120.0f
#define PURPLE_HUE 280.0f

#define RGBA16_OPAQUE 0x0001
#define RGBA16_CHANNEL_MAX 31.0f

typedef struct {
    uint16_t texture;
    uint16_t palette;
    int recolour;     /* 1: the mask's reds take hueDegrees; 0: they stay as the ROM has them */
    float hueDegrees; /* the side's colour: the mask's new hue, and the fill's */
} SplashSide;

/* The faces in splash_faces.h's order: the four sides as the cube turns, then the top. */
static const SplashSide kSides[SPLASH_FACES] = {
    { KANE_MASK_TEXTURE, KANE_MASK_PALETTE, 0, RED_HUE },
    { KANE_MASK_TEXTURE, KANE_MASK_PALETTE, 1, BLUE_HUE },
    { KANE_MASK_TEXTURE, KANE_MASK_PALETTE, 1, GREEN_HUE },
    { KANE_MASK_TEXTURE, KANE_MASK_PALETTE, 1, PURPLE_HUE },
    { KANE_RED_MASK_TEXTURE, KANE_RED_MASK_PALETTE, 0, RED_HUE },
};

/* A mask as palette indices, one per texel, row after row, and its palette's colours. */
typedef struct {
    uint8_t indices[MASK_TEXELS];
    uint16_t palette[PALETTE_COLOURS];
} Mask;

/* The smallest rectangle of a mask that holds every opaque texel, in the mask's texels. */
typedef struct {
    int left;
    int top;
    int width;
    int height;
} MaskBox;

/* A colour with each channel from 0 to 1. */
typedef struct {
    float r;
    float g;
    float b;
} Rgb;

/* Hue in degrees, from 0 to 360; saturation and value from 0 to 1. */
typedef struct {
    float h;
    float s;
    float v;
} Hsv;

static Rgb rgb_from_rgba16(uint16_t colour) {
    Rgb rgb;

    rgb.r = (float)((colour >> 11) & 0x1F) / RGBA16_CHANNEL_MAX;
    rgb.g = (float)((colour >> 6) & 0x1F) / RGBA16_CHANNEL_MAX;
    rgb.b = (float)((colour >> 1) & 0x1F) / RGBA16_CHANNEL_MAX;
    return rgb;
}

static uint16_t channel_bits(float channel) {
    const long rounded = lroundf(channel * RGBA16_CHANNEL_MAX);

    if (rounded < 0) {
        return 0;
    }
    if (rounded > 0x1F) {
        return 0x1F;
    }
    return (uint16_t)rounded;
}

static uint16_t rgba16_from_rgb(Rgb rgb, uint16_t alpha) {
    const uint16_t red = channel_bits(rgb.r);
    const uint16_t green = channel_bits(rgb.g);
    const uint16_t blue = channel_bits(rgb.b);

    return (uint16_t)(red << 11 | green << 6 | blue << 1 | alpha);
}

static Hsv hsv_from_rgb(Rgb rgb) {
    const float largest = fmaxf(rgb.r, fmaxf(rgb.g, rgb.b));
    const float smallest = fminf(rgb.r, fminf(rgb.g, rgb.b));
    const float range = largest - smallest;
    Hsv hsv;

    hsv.v = largest;
    hsv.s = largest > 0.0f ? range / largest : 0.0f;
    if (range == 0.0f) {
        hsv.h = 0.0f;
    } else if (largest == rgb.r) {
        hsv.h = 60.0f * fmodf((rgb.g - rgb.b) / range, 6.0f);
    } else if (largest == rgb.g) {
        hsv.h = 60.0f * ((rgb.b - rgb.r) / range + 2.0f);
    } else {
        hsv.h = 60.0f * ((rgb.r - rgb.g) / range + 4.0f);
    }
    if (hsv.h < 0.0f) {
        hsv.h += 360.0f;
    }
    return hsv;
}

static Rgb rgb_from_hsv(Hsv hsv) {
    const float chroma = hsv.v * hsv.s;
    const float sector = hsv.h / 60.0f;
    const float second = chroma * (1.0f - fabsf(fmodf(sector, 2.0f) - 1.0f));
    const float lift = hsv.v - chroma;
    Rgb rgb = { 0.0f, 0.0f, 0.0f };

    if (sector < 1.0f) {
        rgb.r = chroma;
        rgb.g = second;
    } else if (sector < 2.0f) {
        rgb.r = second;
        rgb.g = chroma;
    } else if (sector < 3.0f) {
        rgb.g = chroma;
        rgb.b = second;
    } else if (sector < 4.0f) {
        rgb.g = second;
        rgb.b = chroma;
    } else if (sector < 5.0f) {
        rgb.r = second;
        rgb.b = chroma;
    } else {
        rgb.r = chroma;
        rgb.b = second;
    }
    rgb.r += lift;
    rgb.g += lift;
    rgb.b += lift;
    return rgb;
}

/* The palette with every saturated colour turned to hueDegrees; the alpha bits stay. */
static void recolour_palette(const uint16_t in[PALETTE_COLOURS], float hueDegrees, uint16_t out[PALETTE_COLOURS]) {
    int i;

    for (i = 0; i < PALETTE_COLOURS; i++) {
        const uint16_t colour = in[i];
        const uint16_t alpha = colour & RGBA16_OPAQUE;
        Hsv hsv = hsv_from_rgb(rgb_from_rgba16(colour));

        if (hsv.s > SATURATED) {
            hsv.h = hueDegrees;
            out[i] = rgba16_from_rgb(rgb_from_hsv(hsv), alpha);
        } else {
            out[i] = colour;
        }
    }
}

/* The dark tint of a side's colour, where its mask is transparent. */
static uint16_t fill_colour(float hueDegrees) {
    Hsv tint;

    tint.h = hueDegrees;
    tint.s = FILL_SATURATION;
    tint.v = FILL_VALUE;
    return rgba16_from_rgb(rgb_from_hsv(tint), RGBA16_OPAQUE);
}

static uint16_t read_be16(const uint8_t *bytes) {
    return (uint16_t)(bytes[0] << 8 | bytes[1]);
}

/* Loads a texture and its palette and checks that they are a 32x64 CI4 mask. Returns 0, or -1 after printing why. */
static int load_mask(uint16_t texture_id, uint16_t palette_id, Mask *mask) {
    GameResDesc textureDesc;
    GameResDesc paletteDesc;
    uint8_t *texture = res_load(texture_id, &textureDesc);
    uint8_t *palette = res_load(palette_id, &paletteDesc);
    const int hasHeader = textureDesc.size >= TEXTURE_HEADER_BYTES;
    int ok = 0;

    if (hasHeader && texture[TEXTURE_WIDTH_BYTE] <= 7 && texture[TEXTURE_HEIGHT_BYTE] <= 7) {
        const int ci4 = texture[TEXTURE_FORMAT_BYTE] != FORMAT_CI8;
        const int width = 1 << texture[TEXTURE_WIDTH_BYTE];
        const int height = 1 << texture[TEXTURE_HEIGHT_BYTE];
        const int indexByteCount = MASK_TEXELS / 2;
        const int rightShape = ci4 && width == MASK_WIDTH && height == MASK_HEIGHT;
        const int wholeTexture = textureDesc.size >= TEXTURE_HEADER_BYTES + indexByteCount;
        const int wholePalette = paletteDesc.size >= PALETTE_COLOURS * 2;

        ok = rightShape && wholeTexture && wholePalette;
    }
    if (ok) {
        const uint8_t *indexBytes = texture + TEXTURE_HEADER_BYTES;
        int i;

        for (i = 0; i < MASK_TEXELS; i++) {
            const uint8_t pair = indexBytes[i / 2];

            mask->indices[i] = i % 2 == 0 ? (uint8_t)(pair >> 4) : (uint8_t)(pair & 0xF);
        }
        for (i = 0; i < PALETTE_COLOURS; i++) {
            mask->palette[i] = read_be16(palette + i * 2);
        }
    } else {
        printf("splash: resource 0x%X with palette 0x%X is not the %dx%d CI4 texture the splash expects; the original "
               "boot\n",
               texture_id, palette_id, MASK_WIDTH, MASK_HEIGHT);
    }
    free(texture);
    free(palette);
    return ok ? 0 : -1;
}

static int is_opaque(uint16_t colour) {
    return (colour & RGBA16_OPAQUE) != 0;
}

/* Finds the mask's opaque box. Returns 1, or 0 when the mask has no opaque texel. */
static int find_opaque_box(const Mask *mask, MaskBox *box) {
    int left = MASK_WIDTH;
    int right = -1;
    int top = MASK_HEIGHT;
    int bottom = -1;
    int y;

    for (y = 0; y < MASK_HEIGHT; y++) {
        int x;

        for (x = 0; x < MASK_WIDTH; x++) {
            const uint16_t colour = mask->palette[mask->indices[y * MASK_WIDTH + x]];

            if (is_opaque(colour)) {
                left = x < left ? x : left;
                right = x > right ? x : right;
                top = y < top ? y : top;
                bottom = y > bottom ? y : bottom;
            }
        }
    }
    if (right < 0) {
        return 0;
    }
    box->left = left;
    box->top = top;
    box->width = right - left + 1;
    box->height = bottom - top + 1;
    return 1;
}

/* The mask's palette index for face texel (x, y): the box stretched over the whole face, nearest texel. */
static uint8_t mask_index_at(const Mask *mask, const MaskBox *box, int x, int y) {
    const int maskColumn = box->left + x * box->width / SPLASH_FACE_SIZE;
    const int maskRow = box->top + y * box->height / SPLASH_FACE_SIZE;

    return mask->indices[maskRow * MASK_WIDTH + maskColumn];
}

/* One face: the side's mask, coloured, stretched across it from its opaque box, the fill in its transparent texels,
 * every texel opaque. */
static void make_face(const Mask *mask, const MaskBox *box, const SplashSide *side, uint8_t *face) {
    const uint16_t fill = fill_colour(side->hueDegrees);
    uint16_t palette[PALETTE_COLOURS];
    int y;

    if (side->recolour) {
        recolour_palette(mask->palette, side->hueDegrees, palette);
    } else {
        memcpy(palette, mask->palette, sizeof(palette));
    }
    for (y = 0; y < SPLASH_FACE_SIZE; y++) {
        int x;

        for (x = 0; x < SPLASH_FACE_SIZE; x++) {
            const uint16_t maskColour = palette[mask_index_at(mask, box, x, y)];
            uint16_t colour = fill;
            uint8_t *texel = face + (y * SPLASH_FACE_SIZE + x) * 2;

            if (is_opaque(maskColour)) {
                colour = maskColour;
            }
            colour |= RGBA16_OPAQUE;
            texel[0] = (uint8_t)(colour >> 8);
            texel[1] = (uint8_t)(colour & 0xFF);
        }
    }
}

int splash_faces_load(uint8_t out[SPLASH_FACES * SPLASH_FACE_BYTES]) {
    Mask mask;
    MaskBox box;
    int result = 0;
    int k;

    res_tables_open();
    for (k = 0; k < SPLASH_FACES && result == 0; k++) {
        const SplashSide *side = &kSides[k];

        if (load_mask(side->texture, side->palette, &mask) != 0) {
            result = -1;
        } else if (!find_opaque_box(&mask, &box)) {
            printf("splash: resource 0x%X with palette 0x%X has no opaque texel; the original boot\n", side->texture,
                   side->palette);
            result = -1;
        } else {
            make_face(&mask, &box, side, out + k * SPLASH_FACE_BYTES);
        }
    }
    /* The game builds the tables again itself when its main loop starts (func_80026888). The blocks the loader freed
     * go to the C library at once, so that the game starts with the heap's ring of freed blocks empty, as without the
     * splash (src/game_heap.c). */
    res_tables_close();
    port_heap_release_freed();
    return result;
}
