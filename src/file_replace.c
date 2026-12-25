/* A finished file taking the place of an older one in one step (src/file_replace.h). */
#include "file_replace.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <stdio.h>
#endif

int file_replace(const char *from, const char *to) {
#ifdef _WIN32
    /* Windows' rename refuses a name that a file already has; MoveFileEx replaces it in one step. The names are in the
     * system's code page, as fopen takes them. */
    const DWORD flags = MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH;

    return MoveFileExA(from, to, flags) != 0;
#else
    /* POSIX's rename replaces the file in one step. */
    return rename(from, to) == 0;
#endif
}
