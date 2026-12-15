/* What the two halves of the game_sdk_frame test share: frame.c (the port's side, with the ROM and the checks) and
 * frame_game.c (the game's side, compiled with the game's headers and settings). */
#ifndef FM_TEST_GAME_SDK_FRAME_H
#define FM_TEST_GAME_SDK_FRAME_H

#include <stdint.h>

/* ---- frame_game.c ---- */

/* The game's main thread for each part of the test. */
void frame_main(void);
void stream_main(void);
void song_main(void);
void pads_main(void);
void rumble_main(void);

/* Which fault a control plants (frame.c lists them); "" for none. */
extern const char *g_fault;

/* ---- frame.c ---- */

void frame_expect(int ok, const char *what);
void frame_note(const char *text);
/* Compares size bytes at loaded with the ROM at address rom. */
int frame_same_as_rom(const void *loaded, uint32_t rom, uint32_t size);

#endif
