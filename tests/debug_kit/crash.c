/* The program side of the tests of the crash report (src/crash_report.c): it counts 12 frames and 5 retraces and loads
 * 2 resources, as a program that runs the game does, and then goes wrong in the way that its argument names.
 * tests/debug_kit/check.py runs it and reads what it printed. It needs no ROM and no game code.
 *
 *     crash_report_test MODE [no-report]
 *
 * "clean" goes wrong in no way and must print nothing. "no-report" leaves crash_report_install out, which check.py must
 * notice. The comment "here: MODE" marks the line that check.py expects in the report. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "crash_report.h"
#include "game.h"
#include "game_sdk.h"

#if defined(__GNUC__)
#define NOINLINE __attribute__((noinline))
#else
#define NOINLINE
#endif

#ifdef __linux__
#include <pthread.h>
#include <unistd.h>

static void *watchdog(void *unused) {
    (void)unused;
    sleep(1);
    crash_report_hang(1);
}
#endif

/* Volatile, so that the compiler does not know what comes. */
static volatile uintptr_t g_bad_address = 0x10;
static volatile uintptr_t g_wild_address = 0x8877665544332210u;
static volatile int g_zero = 0;
static volatile int g_sink;
static void (*volatile g_no_function)(void);
static int32_t g_numbers[4];
static int32_t *volatile g_table = g_numbers;

NOINLINE static void crash_read(uintptr_t address) {
    g_sink = *(volatile int *)address; /* here: read, wild */
}

NOINLINE static void crash_call(void) {
    g_no_function(); /* here: call */
    g_sink = 1;
}

NOINLINE static void crash_divide(void) {
    g_sink = 100 / g_zero; /* here: divide */
}

NOINLINE static void crash_fatal(void) {
    port_fatal("the test asks for it"); /* here: fatal */
}

NOINLINE static int crash_stack(int depth) {
    volatile char used[4096];

    used[depth & 0xFFF] = (char)depth;
    return g_zero == 0 ? crash_stack(depth + 1) + used[0] : 0; /* here: stack */
}

NOINLINE static void crash_hang(void) {
    while (g_zero == 0) { /* here: hang */
    }
}

/* Both of these are right for the machine and wrong for C: only the sanitizers notice them. */
NOINLINE static void crash_overread(int index) {
    g_sink = g_table[index]; /* here: overread */
}

NOINLINE static void crash_shift(int bits) {
    g_sink = 1 << bits; /* here: shift */
}

static const char *g_mode;

/* The "game": its main thread, as func_80026888 is in a match. */
static void game(void) {
    static struct { void *words[8]; } queue;
    static int32_t messages[2];
    static int sc, client;
    static uint8_t resource[16];
    int32_t message;
    int i;

    crash_report_thread();
    func_80036B60(&queue, messages, 2);
    func_80000D38(&sc, &client, &queue);
    for (i = 0; i < 5; i++) {
        func_80036CD0(&queue, &message, 1);
    }
    port_res_loaded(0x10, resource, sizeof(resource));
    port_set_frame(12);
    port_res_loaded(0x11, resource, sizeof(resource));
    if (strcmp(g_mode, "read") == 0) {
        crash_read(g_bad_address);
    } else if (strcmp(g_mode, "wild") == 0) {
        crash_read(g_wild_address);
    } else if (strcmp(g_mode, "call") == 0) {
        crash_call(); /* here: call-from */
    } else if (strcmp(g_mode, "divide") == 0) {
        crash_divide();
    } else if (strcmp(g_mode, "fatal") == 0) {
        crash_fatal();
    } else if (strcmp(g_mode, "stack") == 0) {
        g_sink = crash_stack(0);
    } else if (strcmp(g_mode, "hang") == 0) {
        crash_hang();
    } else if (strcmp(g_mode, "overread") == 0) {
        crash_overread(4 - g_zero);
    } else if (strcmp(g_mode, "shift") == 0) {
        crash_shift(40 - g_zero);
    }
}

int main(int argc, char **argv) {
#ifdef __linux__
    pthread_t thread;
#endif

    if (argc < 2) {
        fprintf(stderr, "Usage: crash_report_test MODE [no-report]\n");
        return 2;
    }
    g_mode = argv[1];
    if (argc < 3) {
        crash_report_install();
    }
#ifdef __linux__
    if (strcmp(g_mode, "hang") == 0 && pthread_create(&thread, NULL, watchdog, NULL) != 0) {
        return 2;
    }
#endif
    game_sdk_run(game, NULL);
    return 0;
}
