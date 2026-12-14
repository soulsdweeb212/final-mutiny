/* The match log: one line of text for each frame of a match, the same from every build of the same code, so that two
 * runs can be compared frame by frame (src/dev/match_log.c, tools/match_log.py). C only. */
#ifndef FM_MATCH_LOG_H
#define FM_MATCH_LOG_H

#include <stdint.h>
#include <stdio.h>

/* Opens the file for the log (src/log_file.h). Returns 0 if it cannot be opened; log_file_error says why. */
int match_log_open(const char *path);

/* Ends the log. Returns 0 if a line could not be written, else 1. Without a log, 1. */
int match_log_close(void);

/* A new match starts: its number from 1, and its name. */
void match_log_start(uint32_t number, const char *name);

/* Adds one display list to the checksum of the frame's drawing. Call it for each graphics task, also without a log: it
 * reads every command, vertex and matrix of the list, which is how a build with the sanitizers sees a list that points
 * to memory that is no longer there. commands: port.h's 16-byte Gfx; count: how many. */
void match_log_draw(const void *commands, uint32_t count);

/* Writes the line of the frame that has just been drawn, if there is a log. */
void match_log_frame(uint32_t frame);

#endif
