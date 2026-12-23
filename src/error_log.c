/* The error log (src/error_log.h). The file starts with the line HEADER, which is how log_file_open knows it may empty
 * an older one. */
#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L /* fileno */
#endif
#include "error_log.h"

#include <stdarg.h>
#include <stdio.h>

#include "game.h"
#include "log_file.h"

#ifdef _WIN32
#include <io.h>
#define fileno _fileno
#endif

#define HEADER "Final Mutiny error log\n"
#define HEADER_PATTERN "Final Mutiny error log%n"

static FILE *g_file;

int error_log_open(const char *path) {
    g_file = log_file_open(path, HEADER_PATTERN);
    if (g_file == NULL) {
        return 0;
    }
    setvbuf(g_file, NULL, _IONBF, 0); /* each line reaches the file at once, also when the program crashes next */
    fputs(HEADER, g_file);
    return 1;
}

void error_log_close(void) {
    if (g_file != NULL) {
        fclose(g_file);
        g_file = NULL;
    }
}

void error_log_write(const char *format, ...) {
    va_list args;
    char line[1024];
    uint32_t frame = port_frame();

    if (g_file == NULL) {
        return;
    }
    va_start(args, format);
    vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    fprintf(g_file, "frame %u: %s\n", (unsigned)frame, line);
}

int error_log_fd(void) {
    if (g_file == NULL) {
        return -1;
    }
    int fd = fileno(g_file);
    return fd;
}
