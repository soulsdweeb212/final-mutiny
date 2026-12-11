/* Loading the game's resources with the game's own loader (func_80003AB0, func_80003BD0 and func_80003C94, compiled
 * from the decompilation), for the program and the tests. Only in builds with game code.
 * Adapted from Turnbuckle Dive's src/resources.h (MIT, Copyright (c) 2026 soulsdweeb212). */
#ifndef FM_RESOURCES_H
#define FM_RESOURCES_H

#include <stdint.h>

#include "game.h"

/* Copies the game data the game keeps in its ROM (game_data_init in src/game.h), then runs the game's func_80003AB0,
 * which reads the resource table, both from the attached ROM (rom_attach). */
void res_init(void);

/* Loads resource id (1 to GAME_RES_COUNT) with the game's func_80003C94 into a new buffer of exactly the resource's
 * size, fills desc, and returns the buffer, which the caller frees with free(). */
uint8_t *res_load(uint32_t id, GameResDesc *desc);

/* Gives back the tables res_init made. The N64 builds them once at boot and keeps them; the port's tests load several
 * ROMs in one run, so each run gives them back. */
void res_shutdown(void);

#endif
