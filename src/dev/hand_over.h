/* The hand-over log of the developer boot (src/dev/hand_over.c): what the menus have written for the match, in the
 * game's variables, each time the main loop starts overlay 4. Each match is written as Project64's script nm_boot.js
 * writes its match_N.txt (the decompilation's notes, pj64/Scripts), field by field with the same names and N64
 * addresses, so that a recording of the original and the port's run can be compared line by line. C only. */
#ifndef FM_HAND_OVER_H
#define FM_HAND_OVER_H

#include <stdint.h>

/* Opens the file at path (src/log_file.h). Returns 0 if it cannot be opened; log_file_error says why. */
int hand_over_open(const char *path);

/* Ends the file, if there is one. Returns 0 if something could not be written, else 1. */
int hand_over_close(void);

/* Writes match `number` (from 1), which starts at frame `frame`, if there is a file. Called at overlay 4's load. */
void hand_over_write(uint32_t number, uint32_t frame);

#endif
