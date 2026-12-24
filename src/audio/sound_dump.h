/* --sound-dump DIR (src/audio/sound_dump.c): every sample of the game's three banks, decoded, as a WAV file in DIR, and
 * a list of them, samples.txt. C and C++. */
#ifndef FM_SOUND_DUMP_H
#define FM_SOUND_DUMP_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Returns 0, or 1 when a bank does not read or a file cannot be written. */
int sound_dump(const uint8_t *rom, size_t rom_size, const char *dir);

#ifdef __cplusplus
}
#endif

#endif
