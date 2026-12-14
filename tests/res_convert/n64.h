/* A small interpreter for the ROM's own instructions (n64.c). The test runs a function of the game as the N64 would,
 * on memory in the N64's byte order, and compares what it leaves there with what the PC's version leaves. */
#ifndef FM_TEST_N64_H
#define FM_TEST_N64_H

#include <stdint.h>

#include "rom.h"

/* Free memory for the test's own data, above everything that the game's segments use. */
#define N64_FREE 0x80200000u
#define N64_FREE_END 0x80700000u

/* Clears the memory and loads the main segment and overlay 4 as the game does. */
void n64_start(const Rom *rom);

/* Runs the function at address with up to four integer arguments, until it returns. Returns its v0. A bad address or an
 * unknown instruction stops the program with a message. */
uint32_t n64_call(uint32_t address, uint32_t a0, uint32_t a1, uint32_t a2, uint32_t a3);

/* Loads a resource with the ROM's own loader func_80003C94. */
void n64_load(uint32_t id, uint32_t address);

/* Writes argument number index (4 or more) to where the next n64_call's function looks for it on the stack. */
void n64_stack_argument(int index, uint32_t value);

/* The memory at an address, and the big-endian numbers in it. */
uint8_t *n64_at(uint32_t address);
uint32_t n64_u32(uint32_t address);
uint16_t n64_u16(uint32_t address);
void n64_set_u32(uint32_t address, uint32_t value);
void n64_set_u16(uint32_t address, uint16_t value);

/* How many instructions have run since the program started. */
unsigned long long n64_instructions(void);

#endif
