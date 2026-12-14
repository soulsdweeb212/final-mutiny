/* The handle table behind port.h's PTR_TO_SLOT and SLOT_TO_PTR (src/slots.c): what the port and its tests may know
 * about it. The game itself only calls port_ptr_to_slot and port_slot_to_ptr. C only.
 * Adapted from Turnbuckle Dive's src/slots.c (MIT, Copyright (c) 2026 soulsdweeb212). */
#ifndef FM_SLOTS_H
#define FM_SLOTS_H

#include <stddef.h>
#include <stdint.h>

/* The first handle is PORT_SLOT_BASE + 1, the next PORT_SLOT_BASE + 2, and so on up to
 * PORT_SLOT_BASE + PORT_SLOT_CAP - 1. The base makes a handle look unlike the numbers a field may hold by mistake: a
 * small count, an N64 address (0x80000000 and up) and almost every float stop the program when they are used as a
 * handle, where handles that counted from 1 would let the small ones through. As an s32 a handle is positive. */
#define PORT_SLOT_BASE 0x51000000u
#define PORT_SLOT_CAP 0x100000u

/* The handle of address p, the same one for the whole run. 0 for NULL. Stops the program when the table is full. */
uint32_t port_ptr_to_slot(void *p);
/* The address of a handle that port_ptr_to_slot gave. NULL for 0. Any other number stops the program. */
void *port_slot_to_ptr(uint32_t slot);

/* How many handles the table has given out since the program started. */
uint32_t port_slot_count(void);

/* The bytes of heap memory that the table holds. It only grows. */
size_t port_slot_memory(void);

#endif
