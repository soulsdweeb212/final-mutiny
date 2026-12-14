/* The resource log (src/res_log.h). The line has the form of Turnbuckle Dive's log (MIT, Copyright (c) 2026
 * soulsdweeb212), so that one tool can read both. */
#include "res_log.h"

#include <stdio.h>

#include "log_file.h"

/* Only one thread of the program runs the game at a time (src/game_sdk.c), so these need no lock. */
static FILE *g_file;
static int g_failed; /* a line could not be written */
static ResLogWatch g_watch;
static void *g_watch_user;

int res_log_open(const char *path) {
    res_log_close();
    g_failed = 0;
    g_file = log_file_open(path, "frame %*u: resource 0x%*x%n");
    return g_file != NULL;
}

int res_log_close(void) {
    if (g_file != NULL) {
        if (fclose(g_file) != 0) {
            g_failed = 1;
        }
        g_file = NULL;
    }
    return !g_failed;
}

void res_log_watch(ResLogWatch watch, void *user) {
    g_watch = watch;
    g_watch_user = user;
}

void res_log_add(uint32_t frame, uint32_t id) {
    if (g_file != NULL && (fprintf(g_file, "frame %u: resource 0x%04X\n", frame, id) < 0 || fflush(g_file) != 0)) {
        g_failed = 1;
    }
    if (g_watch != NULL) {
        g_watch(g_watch_user, frame, id);
    }
}
