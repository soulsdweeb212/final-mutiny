/* Opening a file that the program writes for the player (src/log_file.h). */
#ifndef _WIN32
#define _GNU_SOURCE /* fileno, ftruncate, flock */
#endif
#include "log_file.h"

#include <errno.h>
#include <string.h>

#ifdef _WIN32
#include <io.h>
#include <share.h>
#else
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

/* Opens the file without emptying it, for this log alone: two names can lead to one file, so the system must tell. */
static FILE *open_alone(const char *path) {
#ifdef _WIN32
    return _fsopen(path, "a+b", _SH_DENYWR);
#else
    FILE *file = fopen(path, "a+b");
    struct stat info;

    /* Only a real file: any number of logs may go to /dev/null. */
    if (file != NULL && fstat(fileno(file), &info) == 0 && S_ISREG(info.st_mode) &&
        flock(fileno(file), LOCK_EX | LOCK_NB) != 0 && errno == EWOULDBLOCK) {
        fclose(file);
        errno = EBUSY;
        return NULL;
    }
    return file;
#endif
}

static int make_empty(FILE *file) {
#ifdef _WIN32
    return _chsize(_fileno(file), 0) == 0;
#else
    return ftruncate(fileno(file), 0) == 0;
#endif
}

FILE *log_file_open(const char *path, const char *pattern) {
    FILE *file = open_alone(path);
    char start[256];
    int matched = 0;
    int reason;

    /* A pipe or a terminal has no end to go to, and nothing in it that could be lost. */
    if (file == NULL || fseek(file, 0, SEEK_END) != 0 || ftell(file) == 0) {
        return file;
    }
    rewind(file);
    start[fread(start, 1, sizeof(start) - 1, file)] = '\0';
    sscanf(start, pattern, &matched);
    rewind(file);
    if (matched != 0 && make_empty(file)) {
        return file;
    }
    reason = matched != 0 ? errno : EEXIST;
    fclose(file);
    errno = reason;
    return NULL;
}

const char *log_file_error(void) {
    return errno == EEXIST ? "this file is not an older one of the same kind, so it stays as it is"
           : errno == EBUSY ? "this file is being written to already"
                            : strerror(errno);
}
