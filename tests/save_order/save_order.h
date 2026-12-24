/* What the two halves of the save_order test share: main.c (the port's side: the ROM, the game's variables, the
 * report) and save_order_game.c (the game's side, compiled with the game's headers and settings). */
#ifndef FM_TEST_SAVE_ORDER_H
#define FM_TEST_SAVE_ORDER_H

#include <stdint.h>

/* ---- save_order_game.c ---- */

/* The game's main thread of the test: the flash save and the run's block, each checked byte by byte. */
void save_order_main(void);

/* Which fault a control plants (main.c lists them); "" for none. */
extern const char *g_save_order_fault;

/* ---- main.c ---- */

/* One value that the test read, against the N64's: a FAIL line when they differ. */
void save_order_expect(const char *what, uint32_t actual, uint32_t expected);

#endif
