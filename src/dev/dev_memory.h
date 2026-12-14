/* How much memory the program holds (src/dev/dev_memory.c), for the developer match's search for leaks. C only. */
#ifndef FM_DEV_MEMORY_H
#define FM_DEV_MEMORY_H

#include <stdint.h>

/* The bytes that malloc has handed out and not had back, in the whole program. 0 where the system cannot say. */
uint64_t dev_memory_in_use(void);

#endif
