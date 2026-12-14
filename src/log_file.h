/* Opening a file that the program writes for the player: the match log, the resource log, the viewer's screenshot and
 * every later one (src/log_file.c). A mistyped command must not cost anyone a file, such as the ROM, so such a file is
 * never opened with fopen alone. C and C++. */
#ifndef FM_LOG_FILE_H
#define FM_LOG_FILE_H

#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Opens the file at path to write a log from its start, and creates it if there is none. A file that is there already
 * is only emptied when it is an older log of the same kind: when its first 255 bytes match the pattern, a format for
 * sscanf that reads nothing and ends with %n. Any other file that is not empty stays as it is, under whatever name or
 * link path leads to it. Nor does it open a file that a log is being written to, by this program or another one.
 * Returns NULL if it cannot be opened, with the reason in errno. */
FILE *log_file_open(const char *path, const char *pattern);

/* Right after that: the reason in words. */
const char *log_file_error(void);

#ifdef __cplusplus
}
#endif

#endif
