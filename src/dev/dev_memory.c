/* How much memory the program holds (src/dev/dev_memory.h).
 * Adapted from Turnbuckle Dive's src/dev/dev_memory.c (MIT, Copyright (c) 2026 soulsdweeb212). */
#include "dev/dev_memory.h"

#if defined(__SANITIZE_ADDRESS__) /* GCC */
#define WITH_ASAN 1
#elif defined(__has_feature) /* Clang */
#if __has_feature(address_sanitizer)
#define WITH_ASAN 1
#endif
#endif

#if defined(WITH_ASAN)
#include <stddef.h>
/* AddressSanitizer's own count. GCC's and Clang's runtimes both have it, but only Clang ships its header
 * (sanitizer/allocator_interface.h), so it is declared here. */
size_t __sanitizer_get_current_allocated_bytes(void);

uint64_t dev_memory_in_use(void) {
    return __sanitizer_get_current_allocated_bytes();
}

#elif defined(__GLIBC__) || defined(__linux__)
#include <malloc.h>

uint64_t dev_memory_in_use(void) {
#if defined(__GLIBC__) && (__GLIBC__ > 2 || (__GLIBC__ == 2 && __GLIBC_MINOR__ >= 33))
    struct mallinfo2 info = mallinfo2();

    return info.uordblks + info.hblkhd; /* the blocks in the heap, and those that were mapped on their own */
#else
    return 0;
#endif
}

#elif defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <string.h>
#include <windows.h>

/* The C library (the UCRT) allocates from the process's heap: the sum of its busy blocks. HeapLock keeps the other
 * threads from changing the heap during the walk. As Turnbuckle Dive's heap_in_use. */
uint64_t dev_memory_in_use(void) {
    HANDLE heap = GetProcessHeap();
    PROCESS_HEAP_ENTRY entry;
    uint64_t total = 0;

    if (!HeapLock(heap)) {
        return 0;
    }
    memset(&entry, 0, sizeof(entry));
    while (HeapWalk(heap, &entry)) {
        if (entry.wFlags & PROCESS_HEAP_ENTRY_BUSY) {
            total += entry.cbData;
        }
    }
    HeapUnlock(heap);
    return total;
}

#else

uint64_t dev_memory_in_use(void) {
    return 0;
}

#endif
