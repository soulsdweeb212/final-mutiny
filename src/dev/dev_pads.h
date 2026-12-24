/* The controllers of the developer match and the developer boot (src/dev/dev_pads.c): pad files to record and replay,
 * the pad script, the pad bot, random buttons and the window's controllers. C and C++.
 *
 * One read is one time that the game reads its controllers (func_80034618, osContGetReadData): all four at once. The
 * frame of a read is the number of frames that the match had drawn when it came, so 0 for a match's first read; the
 * read of frame F is the one that the match's frame F + 1 is made with.
 *
 * A pad file is the 8 bytes "FMPADS01", then one 24-byte record per read, in the order of the reads, little-endian:
 * u32 frame (0xFFFFFFFF: any frame), u8 the controllers that are plugged in (bit n for controller n + 1; 0: as they
 * are), three bytes 0, then for controllers 1 to 4: u16 buttons, s8 stick x, s8 stick y.
 *
 * A pad script is a text file with one press a line, "FRAME INPUTS [FRAMES [PAD]]", and # starts a comment. INPUTS are
 * names joined with +: A, B, Z, START, L, R, DUP, DDOWN, DLEFT, DRIGHT, CUP, CDOWN, CLEFT, CRIGHT, and X=N and Y=N for
 * the stick, or NONE. The press lasts FRAMES frames (1 if left out), on controller PAD (1 to 4, 1 if left out).
 *
 * The buttons are the N64's bits: A 0x8000, B 0x4000, Z 0x2000, Start 0x1000, the d-pad 0x0F00 (up, down, left, right),
 * L 0x20, R 0x10, the C buttons 0x0F (up, down, left, right). The stick goes from -80 to 80 on a real controller.
 *
 * Adapted from Turnbuckle Dive's src/dev/dev_pads.h (MIT, Copyright (c) 2026 soulsdweeb212). */
#ifndef FM_DEV_PADS_H
#define FM_DEV_PADS_H

#include <stddef.h>
#include <stdint.h>

#include "game_sdk.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The window's controller `channel` (0 to 3) for the game's next reads. The window sets all four at every retrace, from
 * LibUltraShip's controllers, on the thread that runs the hooks. */
void dev_pads_set_window(int channel, uint16_t buttons, int8_t stick_x, int8_t stick_y);
/* Gives the window's four controllers. */
void dev_pads_window(GamePad pads[4]);

/* 1 when the controllers come from the window alone: no pad file is replayed or recorded, and no script or bot plays.
 * Only then may the window say which controllers are plugged in and which have a Rumble Pak. Otherwise the run keeps
 * all four plugged in and no Rumble Pak, as without a window, so that a recording replays the same without one. */
int dev_pads_window_owns_ports(void);

/* ---- For the developer match (src/dev/dev_match.c) ----
 * Each of these returns 0 with the reason in why when something is wrong, else 1. */

/* Opens the pad file to replay, the pad file to record and the pad script, each of which may be NULL; bot is 1 when the
 * pad bot plays. */
int dev_pads_open(const char *replay, const char *record, const char *script, int bot, char *why, size_t size);
/* Closes the files. Returns 0 if the recorded file could not be written whole, else 1. */
int dev_pads_close(void);

int dev_pads_replaying(void);
/* 1 when the pad script names controller `pad` (0 to 3), which is then the script's for the whole match. */
int dev_pads_scripted(int pad);

/* Starts a match. The replay goes on where the last match left the file, so that a recording of several matches
 * replays each with its own reads; a file whose reads are all used starts again from its beginning, so that one
 * match's recording serves every match of --matches N. */
void dev_pads_match_start(void);

/* The next record of the replayed file into pads, for a read of frame `frame`, and its plugged mask into *plugged (0:
 * as it is). Returns 0 when the file has ended, or when its record is for another frame. */
int dev_pads_replay(uint32_t frame, GamePad pads[4], unsigned *plugged, char *why, size_t size);
/* How many records of the replayed file are left. */
uint32_t dev_pads_replay_left(void);

/* Puts the script's presses for a read of frame `frame` on the controllers that it names. */
void dev_pads_script(uint32_t frame, GamePad pads[4]);

/* Writes one read to the recorded file, if there is one. */
void dev_pads_record(uint32_t frame, unsigned plugged, const GamePad pads[4]);

/* The pad bot: starts it from a seed, as each match does; then gives controller `pad`'s state (0 to 3) for one read. */
void dev_pads_bot_start(uint32_t seed);
void dev_pads_bot(int pad, GamePad *state);

/* Random buttons on all four controllers for one read (--random-pads), from the random numbers in *state, which it
 * moves on: on each controller a third of the time one button of the sixteen bits, and a third of the time each a
 * stick direction. Start is left out unless with_start is 1. These numbers are not the game's, so they never change
 * its seed. */
void dev_pads_random(uint32_t *state, GamePad pads[4], int with_start);

#ifdef __cplusplus
}
#endif

#endif
