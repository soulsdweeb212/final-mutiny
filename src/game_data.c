/* Game variables that the compiled game files use, defined by hand until the game's own data is compiled for the PC
 * (a later step of the port plan); then that replaces this file. Each definition has the name the game files use and
 * the type that the decompilation's include/port_decls.h gives it. They start as zeros, like the N64's BSS.
 * Adapted from Turnbuckle Dive's src/game_data.c (MIT, Copyright (c) 2026 soulsdweeb212). */
#include "game.h"

/* The resource table, copied unchanged from ROM by func_80003AB0: 0x1300C bytes of big-endian words. */
uint32_t *D_80062C10;

/* Each resource's size once loaded, in the PC's byte order, filled by func_80003AB0: 0x13008 bytes, one word per
 * resource id from 1 to GAME_RES_COUNT. */
uint32_t *D_80062C14;

/* How many blocks of the game's heap are in use: func_800007D4 adds one, func_8000093C takes one away. */
int32_t D_800A945C;
