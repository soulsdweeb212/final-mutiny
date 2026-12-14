/* What the two game_sdk tests share: checks, the log of events, and an exit code when port_fatal stops the program. */
#ifndef FM_TEST_GAME_SDK_CHECK_H
#define FM_TEST_GAME_SDK_CHECK_H

#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_failures;

static inline void expect(int ok, const char *what) {
    if (!ok) {
        printf("FAIL: %s\n", what);
        g_failures++;
    }
}

/* The events of a run, in order, as one line of text. */
static char g_log[1024];

static inline void note(const char *format, ...) {
    size_t used = strlen(g_log);
    va_list args;

    va_start(args, format);
    vsnprintf(g_log + used, sizeof(g_log) - used, format, args);
    va_end(args);
}

static inline void expect_log(const char *expected, const char *what) {
    if (strcmp(g_log, expected) != 0) {
        printf("FAIL: %s: the order of events is\n  %s\nexpected\n  %s\n", what, g_log, expected);
        g_failures++;
    }
    g_log[0] = '\0';
}

/* port_fatal ends in abort(). A control that must stop there passes on the message, and CTest only looks for it when
 * the program ends with an exit code, not with a signal. */
static void on_abort(int signal_number) {
    (void)signal_number;
    _Exit(3);
}

static inline void exit_on_abort(void) {
    signal(SIGABRT, on_abort);
}

#endif
