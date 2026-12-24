/* The game's three sample banks (src/audio/sound_bank.c) and the ADPCM decoder (src/audio/vadpcm.c), on the player's
 * own ROM. It checks the banks' sizes, a checksum of every decoded sample and a checksum of the samples' tunes. The
 * expected values were made with a decoder written separately, in Python, from the textbook form of the format (each
 * half frame as one 8 x (order + 8) matrix times the samples before and the frame's values) and the tune as
 * func_80029244 works it out; the port's decoder matched it sample for sample. Without the ROM it is skipped (77).
 *
 * Controls (one argument), each a fault the test must report, made in a copy of the ROM in memory:
 *   flip  one byte of a song sample's data changed: "FAIL: the checksum of the decoded samples"
 *   tune  one detune byte of the songs' table changed: "FAIL: the tunes" */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio/sound_bank.h"
#include "rom.h"

#define SKIPPED 77
#define EXPECTED_CHECKSUM 0x592A7532u
#define EXPECTED_TUNES 0xFB511C10u
#define FNV_START 2166136261u
#define FNV_PRIME 16777619u

static const struct {
    const char *name;
    uint32_t start;
    uint32_t waves;
    uint32_t count;
} g_banks[] = {
    { "songs", SOUND_BANK_SONGS_START, SOUND_BANK_SONGS_WAVES, 85 },
    { "effects", SOUND_BANK_EFFECTS_START, SOUND_BANK_EFFECTS_WAVES, 165 },
    { "jingles", SOUND_BANK_JINGLES_START, SOUND_BANK_JINGLES_WAVES, 43 },
};
#define BANK_COUNT (sizeof(g_banks) / sizeof(g_banks[0]))

static uint32_t fnv_byte(uint32_t hash, uint8_t byte) {
    return (hash ^ byte) * FNV_PRIME;
}

/* FNV-1a over every decoded sample's two bytes, low byte first, and over every tune's four bytes as the PC keeps
 * them. Returns 0, or -1 when a bank does not load or has the wrong number of samples. */
static int checksum_banks(const uint8_t *rom, size_t size, uint32_t *samples_hash, uint32_t *tunes_hash) {
    size_t b;

    *samples_hash = FNV_START;
    *tunes_hash = FNV_START;
    for (b = 0; b < BANK_COUNT; b++) {
        SoundBank bank;
        uint32_t i;

        if (sound_bank_load(&bank, rom, size, g_banks[b].start, g_banks[b].waves) != 0) {
            printf("FAIL: the %s bank does not load\n", g_banks[b].name);
            return -1;
        }
        printf("%s: %u samples\n", g_banks[b].name, (unsigned)bank.count);
        if (bank.count != g_banks[b].count) {
            printf("FAIL: the %s bank should have %u samples\n", g_banks[b].name, (unsigned)g_banks[b].count);
            sound_bank_free(&bank);
            return -1;
        }
        for (i = 0; i < bank.count; i++) {
            const SoundWave *wave = &bank.waves[i];
            int16_t *samples = malloc(((size_t)sound_wave_samples(wave) + 1) * sizeof(int16_t));
            uint32_t decoded = 0;
            uint8_t tune_bytes[4];
            uint32_t k;

            if (samples != NULL) {
                decoded = sound_wave_decode(wave, rom, size, samples);
            }
            for (k = 0; k < decoded; k++) {
                uint16_t value = (uint16_t)samples[k];

                *samples_hash = fnv_byte(*samples_hash, (uint8_t)(value & 0xFF));
                *samples_hash = fnv_byte(*samples_hash, (uint8_t)(value >> 8));
            }
            free(samples);
            memcpy(tune_bytes, &wave->tune, sizeof(tune_bytes));
            for (k = 0; k < 4; k++) {
                *tunes_hash = fnv_byte(*tunes_hash, tune_bytes[k]);
            }
        }
        sound_bank_free(&bank);
    }
    return 0;
}

/* A byte of the songs bank's first sample (inside its data), or of its first detune byte. */
static size_t control_place(const uint8_t *rom, const char *control) {
    const uint8_t *table = rom + SOUND_BANK_SONGS_START;
    uint32_t detunes = (uint32_t)table[0x24] << 24 | (uint32_t)table[0x25] << 16 | (uint32_t)table[0x26] << 8 |
                       table[0x27];

    if (strcmp(control, "tune") == 0) {
        return SOUND_BANK_SONGS_START + detunes;
    }
    return SOUND_BANK_SONGS_WAVES + 100;
}

int main(int argc, char **argv) {
    const char *control = argc > 1 ? argv[1] : NULL;
    Rom rom;
    RomStatus status = rom_load(rom_find(NULL), &rom);
    uint8_t *data;
    uint32_t samples_hash;
    uint32_t tunes_hash;
    int failed = 0;

    if (control != NULL && strcmp(control, "flip") != 0 && strcmp(control, "tune") != 0) {
        printf("unknown control %s (flip, tune)\n", control);
        return 2;
    }
    if (status != ROM_OK) {
        printf("%s: skipped\n", status == ROM_NOT_FOUND ? "no ROM" : "not the supported ROM");
        if (status == ROM_WRONG_HASH) {
            rom_free(&rom);
        }
        return SKIPPED;
    }
    data = rom.data;
    if (control != NULL) {
        data = malloc(rom.size);
        if (data == NULL) {
            rom_free(&rom);
            return 1;
        }
        memcpy(data, rom.data, rom.size);
        data[control_place(rom.data, control)] ^= 0x5A;
    }
    if (checksum_banks(data, rom.size, &samples_hash, &tunes_hash) != 0) {
        failed = 1;
    } else {
        printf("checksum of the decoded samples 0x%08X, of the tunes 0x%08X\n", (unsigned)samples_hash,
               (unsigned)tunes_hash);
        if (samples_hash != EXPECTED_CHECKSUM) {
            printf("FAIL: the checksum of the decoded samples should be 0x%08X\n", (unsigned)EXPECTED_CHECKSUM);
            failed = 1;
        }
        if (tunes_hash != EXPECTED_TUNES) {
            printf("FAIL: the tunes should give 0x%08X\n", (unsigned)EXPECTED_TUNES);
            failed = 1;
        }
    }
    if (data != rom.data) {
        free(data);
    }
    rom_free(&rom);
    if (!failed) {
        printf("all sample bank checks passed\n");
    }
    return failed;
}
