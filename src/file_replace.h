/* A finished file taking the place of an older one in one step (src/file_replace.c): the save file and the game's
 * archive are written under a second name first, and only a whole file then takes the real name. C and C++. */
#ifndef FM_FILE_REPLACE_H
#define FM_FILE_REPLACE_H

#ifdef __cplusplus
extern "C" {
#endif

/* Renames the file from to the name to, replacing a file of that name if there is one, in one step: at every moment
 * the name to leads to the old file or the new one, whole. On Windows it also waits until the disk holds the change.
 * Returns 0 if it could not; both files are then as they were. */
int file_replace(const char *from, const char *to);

#ifdef __cplusplus
}
#endif

#endif
