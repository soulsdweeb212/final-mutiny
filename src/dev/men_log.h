/* The men's log: the whole records of the four men at each frame of a match, to be compared with the same match of the
 * original game (src/dev/men_log.c, tools/n64_compare.py). C only. */
#ifndef FM_MEN_LOG_H
#define FM_MEN_LOG_H

#include <stdint.h>

/* Opens the file for the log (src/log_file.h). Returns 0 if it cannot be opened; log_file_error says why. */
int men_log_open(const char *path);

/* Ends the log. Returns 0 if something could not be written, else 1. Without a log, 1. */
int men_log_close(void);

/* Adds the frame that has just been drawn, if there is a log: the match's number and the frame's, both from 1. */
void men_log_frame(uint32_t match, uint32_t frame);

#endif
