/* Game variables that the compiled game files use, defined by hand until the game's own data is compiled for the PC
 * (a later step of the port plan); then that replaces this file. Each definition has the name the game files use and
 * the type that the decompilation's include/port_decls.h gives it. They start as zeros, like the N64's BSS. The
 * repository holds none of the game's values: the ones the game keeps in its ROM are copied from the user's ROM when
 * the game's code starts (game_data_init, below).
 * Adapted from Turnbuckle Dive's src/game_data.c (MIT, Copyright (c) 2026 soulsdweeb212). */
#include <stddef.h>
#include <string.h>

#include "game.h"

/* The resource table, copied unchanged from ROM by func_80003AB0: 0x1300C bytes of big-endian words. */
uint32_t *D_80062C10;

/* Each resource's size once loaded, in the PC's byte order, filled by func_80003AB0: 0x13008 bytes, one word per
 * resource id from 1 to GAME_RES_COUNT. */
uint32_t *D_80062C14;

/* How many blocks of the game's heap are in use: func_800007D4 adds one, func_8000093C takes one away. */
int32_t D_800A945C;

/* ---- Game data the model, sprite and picture builders read (step 8, the asset viewer) ---- */

/* The grey mode: when it is 1, func_8000C8CC turns each palette it loads grey (func_8000C674). */
uint16_t D_80047EB0;
/* func_8000F278 and func_8000E784 pick their colour combiner and render settings by it. */
uint16_t D_80047EB2;
/* func_8000C674's weights for green and blue, and the factor that turns the sum of red, green and blue into a grey
 * level. The game files declare them const; they are filled at run time, so here they are not. */
double D_80055B30;
double D_80055B40;
double D_80055B48;
/* Overlay 1's 1.0, by which func_800DACD8_ovl1 scales the height it draws a picture at. With 0 every picture it draws
 * would be 0 pixels high. */
double D_80103260;
/* The buffer func_8000C398 loads each mesh into: 0x600 bytes of the N64's BSS. */
uint8_t D_800698F0[0x600];
/* The colour of each kind of effect sprite, one byte per kind in each table: red, green, blue and alpha. The game's
 * func_8002365C sets it as the primitive colour before a sprite's material list (func_80023250). */
uint8_t D_80052CC4[8];
uint8_t D_80052CCC[8];
uint8_t D_80052CD4[8];
uint8_t D_80052CDC[8];
/* Overlay 1's display list of the render settings for pictures, which func_800DC3C0_ovl1 calls before it draws one:
 * six commands of the N64's 8 bytes, as the ROM has them (big-endian words). */
uint8_t D_F3780[48];

/* Where each value above is in the ROM, as an offset into the ROM image, and how big it is. The N64 copies the main
 * segment from ROM 0x1060 to 0x80000460 (so a main address minus 0x7FFFF400 is its ROM offset), and overlay 1's data
 * from ROM 0x702F0 to 0x800F2940 (the decompilation's build.json lists both). Values are big-endian in the ROM. */
#define MAIN_ROM(address) ((address) - 0x7FFFF400u)
#define OVL1_DATA_ROM(address) (0x702F0u + ((address) - 0x800F2940u))

typedef enum { VALUE_U16, VALUE_F64, VALUE_BYTES } RomValueKind;

typedef struct {
    void *value;
    uint32_t rom;
    uint32_t size;
    RomValueKind kind;
} RomValue;

static const RomValue kRomValues[] = {
    { &D_80047EB0, MAIN_ROM(0x80047EB0u), 2, VALUE_U16 },
    { &D_80047EB2, MAIN_ROM(0x80047EB2u), 2, VALUE_U16 },
    { &D_80055B30, MAIN_ROM(0x80055B30u), 8, VALUE_F64 },
    { &D_80055B40, MAIN_ROM(0x80055B40u), 8, VALUE_F64 },
    { &D_80055B48, MAIN_ROM(0x80055B48u), 8, VALUE_F64 },
    { &D_80103260, OVL1_DATA_ROM(0x80103260u), 8, VALUE_F64 },
    { D_80052CC4, MAIN_ROM(0x80052CC4u), sizeof(D_80052CC4), VALUE_BYTES },
    { D_80052CCC, MAIN_ROM(0x80052CCCu), sizeof(D_80052CCC), VALUE_BYTES },
    { D_80052CD4, MAIN_ROM(0x80052CD4u), sizeof(D_80052CD4), VALUE_BYTES },
    { D_80052CDC, MAIN_ROM(0x80052CDCu), sizeof(D_80052CDC), VALUE_BYTES },
    { D_F3780, OVL1_DATA_ROM(0x800F3780u), sizeof(D_F3780), VALUE_BYTES },
};

void game_data_init(void) {
    size_t i;

    for (i = 0; i < sizeof(kRomValues) / sizeof(kRomValues[0]); i++) {
        const RomValue *v = &kRomValues[i];
        uint8_t bytes[8];
        uint64_t word = 0;
        uint32_t j;

        if (v->kind == VALUE_BYTES) {
            port_rom_read(v->value, v->rom, v->size);
            continue;
        }
        port_rom_read(bytes, v->rom, v->size);
        for (j = 0; j < v->size; j++) {
            word = (word << 8) | bytes[j];
        }
        if (v->kind == VALUE_U16) {
            *(uint16_t *)v->value = (uint16_t)word;
        } else {
            /* The 64 bits are the double's IEEE 754 bits, the same format on the N64 and the PC. */
            memcpy(v->value, &word, sizeof(word));
        }
    }
}
