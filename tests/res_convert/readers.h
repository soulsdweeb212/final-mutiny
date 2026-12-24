/* The test's two halves: main.c (the port's settings) compares the resources' numbers, readers.c (the game's settings
 * and headers) runs the game's functions that read them. */
#ifndef FM_TEST_READERS_H
#define FM_TEST_READERS_H

#include <stdint.h>

/* What one check compared, and how much of it was different. */
typedef struct {
    const char *name;
    uint32_t runs;             /* calls of the game's functions, or resources */
    unsigned long long values; /* numbers or bytes compared */
    unsigned long long wrong;
} Check;

/* Adds one comparison to check; prints the first few that differ: where is a text for the reader, id the resource. */
void check_value(Check *check, const char *where, uint32_t id, uint32_t place, uint32_t pc, uint32_t n64);

/* The whole resource id in the game's heap, loaded by the game's func_80003C94 and turned by port_res_loaded. */
uint8_t *test_load(uint32_t id, int32_t *size);

/* Runs each reader on the PC and, with the ROM's own instructions, on the N64's memory, and compares what they leave.
 * all: every pose of every animation, not at most three of each. spoil: the PC gets one bit of each piece of an
 * animation wrong. Prints a line per check; returns the number of checks
 * that failed. The ROM must be attached, func_80003AB0 called and n64_start done. */
int test_readers(int all, int spoil);

/* The same for the functions of overlays 1 and 2 that read the resources the developer boot adds (boot_readers.c).
 * Run it after test_readers: it puts overlays 1 and 2 where the ROM's overlay 4 was (n64_load_front_end). */
int test_boot_readers(void);

/* The same for overlay 5's functions that read create-a-wrestler's lists and tables (editor_readers.c). Run it last:
 * it puts overlays 1 and 5 where the ROM's overlay 4 was (n64_load_editor). */
int test_editor_readers(void);

/* main.c's line for a finished check. Returns 1 if it failed. */
int check_report(const Check *check);

#endif
