/* The capture of single frames, to compare them with the game on an N64 (docs/GAME_CODE.md, "A match in a window").
 * For each frame asked for, a folder gets dl_NNNNN.txt, the frame's display lists as text, and, from a program with a
 * window, port_NNNNN.png, its picture (src/dev/match_window.h). Both are made from the player's ROM, so the folder
 * belongs in the build folder. src/dev/frame_capture.c describes the text. C only. */
#ifndef FM_FRAME_CAPTURE_H
#define FM_FRAME_CAPTURE_H

#include <stdint.h>

#include "game_sdk.h"

/* Captures into the folder dir, which must exist, the frames that the text names: numbers from 1 and ranges, with
 * commas between them, such as "30,300-302". Both texts must stay as they are until frame_capture_close. Returns 0 if
 * the second one is no such list. */
int frame_capture_open(const char *dir, const char *frames);

/* Takes one graphics task of this frame; every task of every frame may be handed over. Returns 0, with the reason in
 * frame_capture_error, if a file could not be written or the task's display lists are broken: they call each other
 * without end, do not end at all, or lead into a segment that the task has not set. */
int frame_capture_task(uint32_t frame, const GameSdkTask *task);

/* Where the picture of this frame belongs, or NULL if the frame was not asked for. Valid until the next call. */
const char *frame_capture_picture(uint32_t frame);

/* The last frame asked for; 0 without a capture. */
uint32_t frame_capture_last(void);

/* Why frame_capture_task failed. */
const char *frame_capture_error(void);

void frame_capture_close(void);

#endif
