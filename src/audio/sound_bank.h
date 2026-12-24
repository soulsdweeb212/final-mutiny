/* The game's sample banks, read from the ROM into the PC's own records (src/audio/sound_bank.c). C and C++.
 *
 * A sample bank ("N64 PtrTablesV2", the music library libmus's format) is a table that describes the samples, and the
 * samples' data after it in the ROM, which the N64 reads a little at a time while it plays them. The table holds
 * 32-bit offsets, which libmus turns into addresses in place (__MusIntRemapPtrBank, func_80029244); on the PC a bank
 * is read once into the records below, with host pointers and the PC's byte order. The sample data stays in the ROM,
 * read where it lies.
 *
 * No Mercy has three such banks; func_80003420 reads their tables from the ROM and hands them to libmus with the ROM
 * address of their samples: the songs' (MusInitialize's ptr and wbk), the sound effects' and the jingles'
 * (MusPtrBankInitialize). Each table ends where its samples start.
 *
 * Adapted from Turnbuckle Dive's src/audio/sound_bank.h (MIT, Copyright (c) 2026 soulsdweeb212). */
#ifndef FM_SOUND_BANK_H
#define FM_SOUND_BANK_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SOUND_BANK_SONGS_START 0x016F32A0u
#define SOUND_BANK_SONGS_WAVES 0x016F6F10u
#define SOUND_BANK_EFFECTS_START 0x01858030u
#define SOUND_BANK_EFFECTS_WAVES 0x0185EDB0u
#define SOUND_BANK_JINGLES_START 0x01967410u
#define SOUND_BANK_JINGLES_WAVES 0x01969880u

/* The sample types of the N64's audio library: ADPCM (9-byte frames of 16 samples) or plain 16-bit samples. */
#define SOUND_WAVE_ADPCM 0
#define SOUND_WAVE_RAW16 1

#define SOUND_LOOP_FOREVER 0xFFFFFFFFu

/* One sample, as the N64's ALWaveTable describes it. */
typedef struct {
    uint32_t rom;    /* the ROM address of its data */
    uint32_t length; /* its data's size in bytes */
    uint8_t type;    /* SOUND_WAVE_ADPCM or SOUND_WAVE_RAW16 */
    /* The loop, when has_loop: from sample loop_start to loop_end, loop_count times (SOUND_LOOP_FOREVER: for ever),
     * with the ADPCM decoder's state at loop_start, so that each pass decodes as the first. */
    int has_loop;
    uint32_t loop_start;
    uint32_t loop_end;
    uint32_t loop_count;
    int16_t loop_state[16];
    /* The ADPCM codebook: `predictors` sets of `order` x 8 coefficients (book[p * order * 8 + k * 8 + i]). */
    int32_t order;
    int32_t predictors;
    const int16_t *book;
    /* The sample's tuning in semitones, which libmus adds to a note's: the bank's fine tune in hundredths, then its
     * detune byte minus 48 (func_80029244). A note whose tuned pitch is 0 plays the sample at the output rate. */
    float tune;
} SoundWave;

typedef struct {
    uint32_t count;
    SoundWave *waves;
    int16_t *books; /* the waves' codebooks, one block */
    uint32_t waves_rom; /* where its samples start in the ROM */
} SoundBank;

/* Reads the bank whose table is rom[start..waves) and whose samples' data starts at rom[waves] into bank. Returns 0,
 * or -1 with a message on stderr when the table is not one of libmus's. Free the bank with sound_bank_free. */
int sound_bank_load(SoundBank *bank, const uint8_t *rom, size_t rom_size, uint32_t start, uint32_t waves);
void sound_bank_free(SoundBank *bank);

/* How many samples a wave holds, and its whole decode (its loop once) into out, which must hold that many. Returns the
 * number written. */
uint32_t sound_wave_samples(const SoundWave *wave);
uint32_t sound_wave_decode(const SoundWave *wave, const uint8_t *rom, size_t rom_size, int16_t *out);

#ifdef __cplusplus
}
#endif

#endif
