/* Loading the game's resources with the game's own loader (func_80003AB0, func_80003BD0 and func_80003C94, compiled
 * from the decompilation), for the program and the tests. Only in builds with game code.
 * Adapted from Turnbuckle Dive's src/resources.h (MIT, Copyright (c) 2026 soulsdweeb212). */
#ifndef FM_RESOURCES_H
#define FM_RESOURCES_H

#include <stdint.h>

#include "game.h"

/* Copies the game data the game keeps in its ROM (game_data_init in src/game.h), then opens the resource tables
 * (res_tables_open), both from the attached ROM (rom_attach). Not in final-mutiny, whose boot fills the game's
 * variables itself (src/resources.c says why). */
void res_init(void);

/* Runs the game's func_80003AB0 alone, which builds the resource tables from the attached ROM, without game_data_init:
 * for the splash screen (src/splash_faces.c), which loads its pictures after the developer boot has filled the game's
 * variables and before the game builds the tables again itself. */
void res_tables_open(void);

/* Loads resource id (1 to GAME_RES_COUNT) with the game's func_80003C94 into a new buffer of exactly the resource's
 * size, fills desc, and returns the buffer, which the caller frees with free(). */
uint8_t *res_load(uint32_t id, GameResDesc *desc);

/* The same bytes as res_load's, in a new buffer of exactly *size bytes, which the caller frees with free(), read
 * without the game's loader: nothing is taken from the game's heap, and the resource log and the count of loaded
 * resources stay as they are. So a window may call it on any screen while the game stands still. NULL while the
 * resource tables are not open, or when there is no memory. */
uint8_t *res_copy(uint32_t id, uint32_t *size);

/* Gives back the tables res_init made. The N64 builds them once at boot and keeps them; the port's tests load several
 * ROMs in one run, so each run gives them back. */
void res_shutdown(void);

/* Gives back the tables res_tables_open made, through the game's func_8000093C, and sets their pointers back to NULL,
 * as they are before the game builds them. res_shutdown does the same. */
void res_tables_close(void);

#endif
