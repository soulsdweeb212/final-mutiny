/* splash_faces: makes the splash screen's cube faces from the user's ROM (src/splash_faces.c) and checks them against
 * Kane's masks, which it decodes itself with code of its own.
 *
 * 1. splash_faces_load makes the five faces, and leaves the game's state as it found it: the resource tables closed
 *    again (D_80062C10 and D_80062C14 NULL) and every heap block given back (D_800A945C as before).
 * 2. In each face, every texel is opaque. The mask is in columns 16 to 47:
 *    - each of its texels whose colour is a grey, a black or the silver (saturation 0.25 or less) is the ROM's colour;
 *    - each of its saturated texels (the reds) is the ROM's colour on the red sides and on the top, and on the blue,
 *      green and purple sides has the ROM colour's value (within one step of 31) and, where it is bright enough for 5
 *      bits a channel to give it (value HUE_LEAST or more), the side's hue (220, 120 and 280 degrees, within
 *      HUE_TOLERANCE);
 *    - every other texel (the columns around the mask and its transparent texels) is one dark colour of the side's
 *      hue: the fill.
 * Nothing of the ROM is written anywhere: the faces stay in memory.
 *
 * It needs the ROM: without one it exits with 77, which CTest reports as skipped. It looks for the ROM as the program
 * does (rom_find in src/rom.c).
 * Usage: splash_faces [shifted]. "shifted" is the test's control: it expects the blue, green and purple sides' hues 40
 * degrees further on, so it must fail with "FAIL: face 1".
 * Exit code: 0 passed, 1 failed, 2 wrong arguments, 77 skipped (no ROM). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "resources.h"
#include "rom.h"
#include "splash_faces.h"

#define EXIT_SKIP 77

#define KANE_MASK_TEXTURE 0x2652
#define KANE_MASK_PALETTE 0x2651
#define KANE_RED_MASK_TEXTURE 0x2650
#define KANE_RED_MASK_PALETTE 0x264F
#define MASK_WIDTH 32
#define MASK_HEIGHT 64
#define MASK_LEFT 16
#define HEADER_BYTES 8

#define SATURATED 0.25
#define HUE_TOLERANCE 15.0
#define HUE_LEAST 0.25 /* darker colours have too few steps of 31 for their hue: 2, 2, 3 is already 240 degrees */
#define VALUE_TOLERANCE (1.0 / 31.0 + 1e-6)
#define FILL_BRIGHTEST 0.25 /* the fill is dark: no channel above this */
#define SHIFT_DEGREES 40.0  /* the control's wrong hues */
#define NO_HUE -1.0         /* a face whose mask keeps the ROM's reds */

typedef struct {
    const char *name;
    uint16_t texture;
    uint16_t palette;
    double maskHue; /* NO_HUE: the ROM's reds */
    double fillHue;
} ExpectedFace;

static const ExpectedFace kFaces[SPLASH_FACES] = {
    { "red side", KANE_MASK_TEXTURE, KANE_MASK_PALETTE, NO_HUE, 0.0 },
    { "blue side", KANE_MASK_TEXTURE, KANE_MASK_PALETTE, 220.0, 220.0 },
    { "green side", KANE_MASK_TEXTURE, KANE_MASK_PALETTE, 120.0, 120.0 },
    { "purple side", KANE_MASK_TEXTURE, KANE_MASK_PALETTE, 280.0, 280.0 },
    { "top", KANE_RED_MASK_TEXTURE, KANE_RED_MASK_PALETTE, NO_HUE, 0.0 },
};

/* A mask as the ROM has it: one RGBA16 colour per texel. */
typedef struct {
    uint16_t texels[MASK_WIDTH * MASK_HEIGHT];
} RomMask;

typedef struct {
    double hue; /* degrees */
    double saturation;
    double value;
} Hsv;

static Hsv hsv_of(uint16_t colour) {
    const double r = ((colour >> 11) & 0x1F) / 31.0;
    const double g = ((colour >> 6) & 0x1F) / 31.0;
    const double b = ((colour >> 1) & 0x1F) / 31.0;
    const double largest = fmax(r, fmax(g, b));
    const double smallest = fmin(r, fmin(g, b));
    const double range = largest - smallest;
    Hsv hsv;

    hsv.value = largest;
    hsv.saturation = largest > 0.0 ? range / largest : 0.0;
    hsv.hue = 0.0;
    if (range > 0.0) {
        if (largest == r) {
            hsv.hue = 60.0 * ((g - b) / range);
        } else if (largest == g) {
            hsv.hue = 60.0 * ((b - r) / range + 2.0);
        } else {
            hsv.hue = 60.0 * ((r - g) / range + 4.0);
        }
    }
    if (hsv.hue < 0.0) {
        hsv.hue += 360.0;
    }
    return hsv;
}

/* How far apart two hues are, the short way round the circle. */
static double hue_distance(double a, double b) {
    const double d = fmod(fabs(a - b), 360.0);

    return d > 180.0 ? 360.0 - d : d;
}

/* Loads a CI4 32x64 texture and its palette with the game's loader and decodes it here, with the test's own code. */
static int load_rom_mask(uint16_t texture_id, uint16_t palette_id, RomMask *mask) {
    GameResDesc textureDesc;
    GameResDesc paletteDesc;
    uint8_t *texture = res_load(texture_id, &textureDesc);
    uint8_t *palette = res_load(palette_id, &paletteDesc);
    const int ci4 = textureDesc.size >= HEADER_BYTES && texture[2] != 1;
    const int shape = textureDesc.size >= HEADER_BYTES && texture[6] == 5 && texture[7] == 6; /* 32 x 64 */
    const int whole = textureDesc.size >= HEADER_BYTES + MASK_WIDTH * MASK_HEIGHT / 2 && paletteDesc.size >= 32;
    int i;

    if (!ci4 || !shape || !whole) {
        printf("FAIL: resource 0x%X is not a 32x64 CI4 texture with a 16-colour palette 0x%X\n", texture_id,
               palette_id);
        free(texture);
        free(palette);
        return 0;
    }
    for (i = 0; i < MASK_WIDTH * MASK_HEIGHT; i++) {
        const uint8_t pair = texture[HEADER_BYTES + i / 2];
        const int index = i % 2 == 0 ? pair >> 4 : pair & 0xF;

        mask->texels[i] = (uint16_t)(palette[index * 2] << 8 | palette[index * 2 + 1]);
    }
    free(texture);
    free(palette);
    return 1;
}

static uint16_t face_texel(const uint8_t *face, int x, int y) {
    const uint8_t *bytes = face + (y * SPLASH_FACE_SIZE + x) * 2;

    return (uint16_t)(bytes[0] << 8 | bytes[1]);
}

/* What one face's check found. */
typedef struct {
    int greys;      /* the mask's unsaturated texels, each the ROM's colour */
    int reds;       /* its saturated ones */
    int hued;       /* those of them bright enough for their hue to be checked */
    double lowHue;  /* the reds' hues on a recoloured side, as found */
    double highHue;
    int fills;      /* texels of the fill */
    uint16_t fill;  /* the fill's colour */
} FaceCount;

/* Checks one face. Returns 1, or 0 after printing the first texel that is wrong. */
static int check_face(int k, const uint8_t *face, const RomMask *mask, double shift, FaceCount *count) {
    const ExpectedFace *expected = &kFaces[k];
    const int recoloured = expected->maskHue != NO_HUE;
    const double maskHue = recoloured ? fmod(expected->maskHue + shift, 360.0) : NO_HUE;
    const double fillHue = recoloured ? fmod(expected->fillHue + shift, 360.0) : expected->fillHue;
    int y;

    memset(count, 0, sizeof(*count));
    count->lowHue = 360.0;
    count->fill = 0;
    for (y = 0; y < SPLASH_FACE_SIZE; y++) {
        int x;

        for (x = 0; x < SPLASH_FACE_SIZE; x++) {
            const uint16_t colour = face_texel(face, x, y);
            const int maskColumn = x - MASK_LEFT;
            const int inMask = maskColumn >= 0 && maskColumn < MASK_WIDTH;
            const uint16_t romColour = inMask ? mask->texels[y * MASK_WIDTH + maskColumn] : 0;
            const int romOpaque = (romColour & 1) != 0;

            if ((colour & 1) == 0) {
                printf("FAIL: face %d (%s), texel %d,%d: not opaque\n", k, expected->name, x, y);
                return 0;
            }
            if (inMask && romOpaque) {
                const Hsv rom = hsv_of(romColour);
                const Hsv made = hsv_of(colour);

                if (rom.saturation <= SATURATED || maskHue == NO_HUE) {
                    if (colour != romColour) {
                        printf("FAIL: face %d (%s), texel %d,%d: %04X, the ROM's colour is %04X\n", k, expected->name,
                               x, y, colour, romColour);
                        return 0;
                    }
                    if (rom.saturation <= SATURATED) {
                        count->greys++;
                    } else {
                        count->reds++;
                    }
                    continue;
                }
                const int hueShows = made.value >= HUE_LEAST;
                const int hueWrong = hueShows && hue_distance(made.hue, maskHue) > HUE_TOLERANCE;

                if (hueWrong || fabs(made.value - rom.value) > VALUE_TOLERANCE) {
                    printf("FAIL: face %d (%s), texel %d,%d: %04X has hue %.1f and value %.3f; expected hue %.0f "
                           "and the ROM colour's value %.3f\n",
                           k, expected->name, x, y, colour, made.hue, made.value, maskHue, rom.value);
                    return 0;
                }
                count->reds++;
                if (hueShows) {
                    count->hued++;
                    count->lowHue = fmin(count->lowHue, made.hue);
                    count->highHue = fmax(count->highHue, made.hue);
                }
                continue;
            }
            /* The fill. */
            if (count->fills == 0) {
                const Hsv fill = hsv_of(colour);

                if (fill.value > FILL_BRIGHTEST || hue_distance(fill.hue, fillHue) > HUE_TOLERANCE) {
                    printf("FAIL: face %d (%s): the fill %04X has hue %.1f and value %.3f; expected a dark colour of "
                           "hue %.0f\n",
                           k, expected->name, colour, fill.hue, fill.value, fillHue);
                    return 0;
                }
                count->fill = colour;
            } else if (colour != count->fill) {
                printf("FAIL: face %d (%s), texel %d,%d: %04X, but the fill is %04X\n", k, expected->name, x, y, colour,
                       count->fill);
                return 0;
            }
            count->fills++;
        }
    }
    if (recoloured && count->hued == 0) {
        printf("FAIL: face %d (%s): no red texel bright enough to show its hue\n", k, expected->name);
        return 0;
    }
    if (count->reds == 0 || count->greys == 0) {
        printf("FAIL: face %d (%s): %d red and %d grey texels; Kane's mask has both\n", k, expected->name, count->reds,
               count->greys);
        return 0;
    }
    return 1;
}

int main(int argc, char **argv) {
    static uint8_t faces[SPLASH_FACES * SPLASH_FACE_BYTES];
    const char *env = getenv("FM_ROM");
    double shift = 0.0;
    RomMask masks[SPLASH_FACES];
    const char *path;
    RomStatus status;
    Rom rom;
    int ok = 1;
    int k;

    if (argc == 2 && strcmp(argv[1], "shifted") == 0) {
        shift = SHIFT_DEGREES;
    } else if (argc != 1) {
        fprintf(stderr, "Usage: splash_faces [shifted]\n");
        return 2;
    }
    path = rom_find(NULL);
    status = rom_load(path, &rom);
    if (status == ROM_NOT_FOUND && (env == NULL || env[0] == '\0')) {
        printf("SKIP: no ROM found (set FM_ROM to your ROM, or put it in the decompilation's folder as "
               "baserom.z64)\n");
        return EXIT_SKIP;
    }
    if (status != ROM_OK) {
        printf("FAIL: ROM %s: %s\n", path, rom_status_text(status));
        rom_free(&rom);
        return EXIT_FAILURE;
    }
    printf("ROM: %s\n", path);
    rom_attach(&rom);

    const int32_t blocksBefore = D_800A945C;
    if (splash_faces_load(faces) != 0) {
        printf("FAIL: splash_faces_load could not make the faces\n");
        ok = 0;
    }
    if (D_80062C10 != NULL || D_80062C14 != NULL) {
        printf("FAIL: the resource tables are still open after splash_faces_load\n");
        ok = 0;
    }
    if (D_800A945C != blocksBefore) {
        printf("FAIL: the game's heap has %d blocks in use after splash_faces_load, %d before\n", (int)D_800A945C,
               (int)blocksBefore);
        ok = 0;
    }
    if (ok) {
        printf("splash_faces_load: 5 faces; the resource tables closed again and %d heap blocks in use, as before\n",
               (int)D_800A945C);
    }

    res_tables_open();
    for (k = 0; k < SPLASH_FACES && ok; k++) {
        ok = load_rom_mask(kFaces[k].texture, kFaces[k].palette, &masks[k]);
    }
    res_tables_close();

    for (k = 0; k < SPLASH_FACES && ok; k++) {
        FaceCount count;

        ok = check_face(k, faces + k * SPLASH_FACE_BYTES, &masks[k], shift, &count);
        if (!ok) {
            break;
        }
        if (kFaces[k].maskHue == NO_HUE) {
            printf("face %d (%s): %d grey and %d red texels, all the ROM's colours; the fill %04X in %d texels\n", k,
                   kFaces[k].name, count.greys, count.reds, count.fill, count.fills);
        } else {
            printf("face %d (%s): %d grey texels as in the ROM; %d red ones recoloured, %d of them bright enough to show "
                   "hues %.1f to %.1f; the fill %04X in %d texels\n",
                   k, kFaces[k].name, count.greys, count.reds, count.hued, count.lowHue, count.highHue, count.fill,
                   count.fills);
        }
    }
    rom_attach(NULL);
    rom_free(&rom);
    if (!ok) {
        return EXIT_FAILURE;
    }
    printf("PASS: the five faces of the splash screen\n");
    return EXIT_SUCCESS;
}
