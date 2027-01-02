/* The draw log, for the tests of the draw switches (src/draw_switches.h): what each frame of a match drew
 * (src/dev/draw_log.c). C only. */
#ifndef FM_DRAW_LOG_H
#define FM_DRAW_LOG_H

#include <stdint.h>

/* Opens the file for the log (src/log_file.h). Returns 0 if it cannot be opened; log_file_error says why. */
int draw_log_open(const char *path);

/* Ends the log. Returns 0 if something could not be written, else 1. Without a log, 1. */
int draw_log_close(void);

/* Adds the frame that has just been drawn, if there is a log: the match's number and the frame's, both from 1. */
void draw_log_frame(uint32_t match, uint32_t frame);

#endif
