/* Functions the game's C calls in the port, as the decompilation's include/port.h declares them. port_rom_read is in
 * rom.c, next to the ROM image it reads, and the heap is in game_heap.c.
 * Adapted from Turnbuckle Dive's src/port.c (MIT, Copyright (c) 2026 soulsdweeb212). */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

#include "error_log.h"
#include "game.h"
#include "res_convert.h"
#include "res_log.h"

/* The crash report (src/crash_report.c) reads these from a signal handler, on whichever thread crashed. */
static volatile uint32_t g_res_loaded;
static volatile uint32_t g_res_last;
static volatile uint32_t g_frame;
static int (*g_res_source)(uint32_t id, void *buf, int32_t size);

/* stdout is flushed first so that everything the program printed before stays in order with the message. abort()
 * rather than exit(): under a debugger the program stops right here, and the call stack shows which game function
 * gave up. */
_Noreturn void port_fatal(const char *fmt, ...) {
    va_list args;
    char message[1024];

    va_start(args, fmt);
    vsnprintf(message, sizeof(message), fmt, args);
    va_end(args);
    fflush(stdout);
    fprintf(stderr, "Final Mutiny stopped: %s\n", message);
    error_log_write("port_fatal: %s", message);
#ifdef _MSC_VER
    /* Windows' Debug C library would first show abort()'s message in a dialog and wait until someone closes it (a test
     * run would hang there); the line above says why already. Under a debugger abort() still stops the program here. */
    _set_abort_behavior(0, _WRITE_ABORT_MSG);
#endif
    abort();
}

/* func_80003C94 (the game's resource loader) calls this once a whole resource is in RAM: the one place every resource
 * it loads passes. It checks what the loader passes, counts the call, and turns the numbers of the resources that the
 * game's C reads as plain integers into the PC's byte order (res_convert.c). Then the resource goes into the resource
 * log (res_log.c). */
void port_res_loaded(uint32_t id, void *buf, int32_t size) {
    if (id < 1 || id > GAME_RES_COUNT) {
        port_fatal("port_res_loaded: resource id 0x%X is outside 1..0x%X", id, GAME_RES_COUNT);
    }
    if (size < 0 || (size > 0 && buf == NULL)) {
        port_fatal("port_res_loaded: resource 0x%X has size %d at %p", id, (int)size, buf);
    }
    g_res_loaded++;
    g_res_last = id;
    if (res_kind(id) == RES_UNSORTED) {
        error_log_write("resource 0x%04X: res_convert has no kind for it, so it stays in the ROM's byte order", id);
    }
    res_convert(id, buf, size);
    res_log_add(g_frame, id);
}

void port_res_source(int (*source)(uint32_t id, void *buf, int32_t size)) {
    g_res_source = source;
}

int32_t port_res_read(uint32_t id, void *buf, int32_t size) {
    if (g_res_source == NULL) {
        return 0;
    }
    return g_res_source(id, buf, size) != 0;
}

uint32_t port_res_loaded_count(void) {
    return g_res_loaded;
}

uint32_t port_res_last(void) {
    return g_res_last;
}

void port_set_frame(uint32_t frame) {
    g_frame = frame;
}

uint32_t port_frame(void) {
    return g_frame;
}
