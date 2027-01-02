/* The game as the tests man_records and man_events have it: the variables that src/dev/man_records.c reads, the port's
 * functions that it calls, and a roster that makes up its names. C only. */
#ifndef FM_TEST_FAKE_GAME_H
#define FM_TEST_FAKE_GAME_H

#include <stddef.h>
#include <stdint.h>

#include "dev/inspector_data.h"

#define MAN_SIZE 0x358
#define MATCH_SLOT 1
#define MATCH_OVERLAY 4
#define MENUS_OVERLAY 1

extern uint8_t D_80159990[INSPECTOR_MEN * MAN_SIZE];
extern int16_t D_8016B920[INSPECTOR_MEN];
extern int16_t D_8015961C[INSPECTOR_MEN];
extern uint32_t D_80144CAC;
extern int32_t D_801591FC;
extern uint32_t D_80053780;
extern int16_t D_80158F10;
extern uint8_t D_80097EC0[0x100];
extern int32_t D_80159628;
extern int16_t D_80151EDC;
extern int16_t D_80151EDE;

extern int32_t fake_overlay; /* the one in slot 1 */
extern uint32_t fake_frame;  /* port_frame's */
extern void (*fake_anim_hook)(int slot, int anim, int previous, int blend); /* what game_sdk_set_anim_hook was given */

/* A wrestler whom the roster does not know, and one who has no short name. */
#define NAMELESS_ID 200
#define NO_SHORT_NAME_ID 201

/* The long and the short name that the roster makes up for a wrestler, as "L101-0" and "S101-0": his id and the costume
 * it was asked for. */
void fake_name(char name[INSPECTOR_NAME_SIZE], char kind, int32_t wrestler_id, int32_t costume);

/* Writes a value into man's record at its N64 offset, byte by byte. */
void put8(int man, uint32_t offset, uint8_t value);
void put16(int man, uint32_t offset, int16_t value);
void put32(int man, uint32_t offset, int32_t value);
void put_float(int man, uint32_t offset, float value);

#endif
