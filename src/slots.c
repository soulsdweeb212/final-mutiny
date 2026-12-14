/* The handle table behind port.h's PTR_TO_SLOT and SLOT_TO_PTR. Some of the game's records keep their N64 layout on the
 * PC, because many game files reach their fields at N64 offsets, and such a record has only 4 bytes for each address it
 * holds. A 64-bit pointer does not fit there, so on the PC the field holds a 32-bit handle instead: a number that this
 * table turns back into the address. The decompilation's docs/port.md says which fields hold handles.
 *
 * The rules:
 * - One handle per address. The first port_ptr_to_slot of an address gives it the next free number; every later call
 *   with the same address gives the same number back, for the whole run. A handle is never released: when the game
 *   frees a heap block and the heap later gives out the same address again, the old handle names the new block, just
 *   as the N64's old 32-bit address would.
 * - The numbers follow the order in which the addresses are first asked for, never the addresses themselves. The system
 *   loads a program at another place each time it starts, so two runs of the same match have other addresses but the
 *   same handles, and their records can be compared byte by byte.
 * - NULL is handle 0 and handle 0 is NULL, without the table.
 * - port_slot_to_ptr of a number the table never gave out stops the program with port_fatal. A handle field that holds
 *   a raw value or a cut pointer stops there, instead of being followed (src/slots.h says what helps to tell).
 * - The table holds at most PORT_SLOT_CAP handles, 0 included. One more stops the program with a message.
 *
 * Speed: the match turns handles into addresses and back hundreds of thousands of times each second, so both
 * directions read the table without a lock. Only an address that has no handle yet takes the lock.
 * - Handle to address: one load from an array that never moves.
 * - Address to handle: a hash table. A bucket holds the address and its handle side by side, so a lookup reads one
 *   place in memory as a rule. When the hash table gets half full, a table twice as big takes its place. The old one is
 *   kept to the end of the run, because another thread may still be reading it; all the old ones together are smaller
 *   than the one in use.
 *
 * More than one thread may use the table at once. A writer stores an entry's parts in an order that a reader can trust:
 * the handle's address first, then the bucket's handle, then the bucket's address, each with an atomic store that other
 * threads see after everything stored before it. A reader that finds nothing, because it looked a moment too early or
 * in the old hash table, takes the lock and looks again before it decides.
 *
 * The lock is a pthread mutex, or an SRWLOCK on Windows. Both can be set up by an initialiser in the variable's
 * definition, so the table needs no start-up call.
 * Adapted from Turnbuckle Dive's src/slots.c (MIT, Copyright (c) 2026 soulsdweeb212). */
#include <stdlib.h>

#include "game.h"
#include "slots.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <pthread.h>
#endif

/* ---- The lock, and the atomic loads and stores ---- */

#ifdef _WIN32
static SRWLOCK g_lock = SRWLOCK_INIT;
static void table_lock(void) {
    AcquireSRWLockExclusive(&g_lock);
}
static void table_unlock(void) {
    ReleaseSRWLockExclusive(&g_lock);
}
#else
static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static void table_lock(void) {
    pthread_mutex_lock(&g_lock);
}
static void table_unlock(void) {
    pthread_mutex_unlock(&g_lock);
}
#endif

/* GCC and Clang (clang-cl too) have the __atomic built-ins. Visual Studio's own compiler has C11's <stdatomic.h> only
 * behind an experimental option; on x64, the only Windows the port is built for, it gives a volatile store release
 * order and a volatile load acquire order (its option /volatile:ms, the default there). */
#if defined(__GNUC__) || defined(__clang__)
#define STORE_RELEASE(place, value) __atomic_store_n((place), (value), __ATOMIC_RELEASE)
#define LOAD_ACQUIRE(place) __atomic_load_n((place), __ATOMIC_ACQUIRE)
typedef void *Address;
typedef uint32_t Handle;
#elif defined(_MSC_VER) && defined(_M_X64)
#define STORE_RELEASE(place, value) (*(place) = (value))
#define LOAD_ACQUIRE(place) (*(place))
typedef void *volatile Address;
typedef volatile uint32_t Handle;
#else
#error "src/slots.c needs atomic loads and stores for this compiler"
#endif

/* ---- The table ---- */

/* The address of each handle, by its number without PORT_SLOT_BASE; entry 0 stays NULL. A static array: the system
 * gives it memory only for the pages the table writes, so its 8 MiB cost little until they are used. */
static Address g_addresses[PORT_SLOT_CAP];
/* The number of the last handle given out, which is also how many there are. Changed only under the lock. */
static uint32_t g_count;

typedef struct {
    Address address; /* NULL: an empty bucket */
    Handle handle;
} Bucket;

typedef struct Index {
    struct Index *older; /* the half as big table this one replaced */
    uint32_t mask;       /* the number of buckets, a power of 2, minus 1 */
    Bucket buckets[];
} Index;

/* The hash table in use. NULL until the first handle. */
#if defined(__GNUC__) || defined(__clang__)
static Index *g_index;
#else
static Index *volatile g_index;
#endif

/* Mixes the address's bits so that addresses a few bytes apart land in buckets far apart (Fibonacci hashing: the upper
 * half of a product with 2^64 divided by the golden ratio, after the address's own upper bits are folded in). */
static uint32_t hash_address(const void *p) {
    uint64_t x = (uint64_t)(uintptr_t)p;

    x ^= x >> 32;
    x *= 0x9E3779B97F4A7C15u;
    return (uint32_t)(x >> 32);
}

/* The handle of p in index, or 0 if it is not there. */
static uint32_t find(Index *index, const void *p) {
    uint32_t i;

    if (index == NULL) {
        return 0;
    }
    for (i = hash_address(p) & index->mask;; i = (i + 1) & index->mask) {
        const void *found = LOAD_ACQUIRE(&index->buckets[i].address);

        if (found == p) {
            return index->buckets[i].handle;
        }
        if (found == NULL) {
            return 0;
        }
    }
}

/* Puts p, which is not in index, into it. Under the lock. */
static void insert(Index *index, void *p, uint32_t handle) {
    uint32_t i = hash_address(p) & index->mask;

    while (index->buckets[i].address != NULL) {
        i = (i + 1) & index->mask;
    }
    index->buckets[i].handle = handle;
    STORE_RELEASE(&index->buckets[i].address, p);
}

/* Puts a hash table twice as big in the place of the one in use (1024 buckets the first time). Under the lock. */
static Index *grow(void) {
    Index *old = g_index;
    uint32_t size = old != NULL ? (old->mask + 1) * 2 : 1024;
    Index *index = calloc(1, sizeof(*index) + size * sizeof(index->buckets[0]));
    uint32_t n;

    if (index == NULL) {
        port_fatal("PTR_TO_SLOT: no memory for a hash table of %u handles", size);
    }
    index->older = old;
    index->mask = size - 1;
    for (n = 1; n <= g_count; n++) {
        insert(index, g_addresses[n], PORT_SLOT_BASE + n);
    }
    STORE_RELEASE(&g_index, index);
    return index;
}

uint32_t port_ptr_to_slot(void *p) {
    Index *index;
    uint32_t handle;

    if (p == NULL) {
        return 0;
    }
    handle = find(LOAD_ACQUIRE(&g_index), p);
    if (handle != 0) {
        return handle;
    }
    table_lock();
    index = g_index;
    handle = find(index, p);
    if (handle == 0) {
        if (g_count + 1 >= PORT_SLOT_CAP) {
            port_fatal("PTR_TO_SLOT: the handle table is full: all 0x%X handles are in use, none is left for %p",
                       (unsigned)PORT_SLOT_CAP, p);
        }
        if (index == NULL || (g_count + 1) * 2 > index->mask) {
            index = grow();
        }
        g_count++;
        handle = PORT_SLOT_BASE + g_count;
        STORE_RELEASE(&g_addresses[g_count], p);
        insert(index, p, handle);
    }
    table_unlock();
    return handle;
}

void *port_slot_to_ptr(uint32_t slot) {
    uint32_t n = slot - PORT_SLOT_BASE; /* a number below the base wraps around to one far beyond the table's end */
    void *p = NULL;

    if (slot == 0) {
        return NULL;
    }
    if (n < PORT_SLOT_CAP) {
        p = LOAD_ACQUIRE(&g_addresses[n]);
        if (p == NULL) {
            /* Either a number never given out, or a new handle that came to this thread through a plain field of a
             * record: on some processors the field can be seen before the table's entry. The entry was stored under
             * the lock, so behind it the entry is there if it exists. */
            table_lock();
            p = g_addresses[n];
            table_unlock();
        }
    }
    if (p == NULL) {
        port_fatal("SLOT_TO_PTR: handle 0x%X was never issued", slot);
    }
    return p;
}

uint32_t port_slot_count(void) {
    uint32_t count;

    table_lock();
    count = g_count;
    table_unlock();
    return count;
}

size_t port_slot_memory(void) {
    const Index *index;
    size_t bytes = 0;

    table_lock();
    for (index = g_index; index != NULL; index = index->older) {
        bytes += sizeof(*index) + (index->mask + (size_t)1) * sizeof(index->buckets[0]);
    }
    table_unlock();
    return bytes;
}
