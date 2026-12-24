/* --sound-dump (src/audio/sound_dump.h). A check of the bank reader and the ADPCM decoder that needs nothing else of
 * the sound code: the files can be listened to. A sample has no pitch of its own: the music library plays it at the
 * pitch of each note, tuned by the sample's tuning (samples.txt). The files are written at the game's output rate,
 * the speed at which a note whose tuned pitch is 0 plays the sample. They hold the ROM's sound: write them only to a
 * folder outside any repository.
 * Adapted from Turnbuckle Dive's src/audio/sound_dump.c (MIT, Copyright (c) 2026 soulsdweeb212). */
#include "audio/sound_dump.h"

#include <stdio.h>
#include <stdlib.h>

#include "audio/sound_bank.h"
#include "audio/synth.h"

static void put16(FILE *file, uint32_t value) {
    fputc((int)(value & 0xFF), file);
    fputc((int)((value >> 8) & 0xFF), file);
}

static void put32(FILE *file, uint32_t value) {
    put16(file, value & 0xFFFF);
    put16(file, value >> 16);
}

/* A mono 16-bit WAV file at SYNTH_RATE. */
static int write_wav(const char *path, const int16_t *samples, uint32_t count) {
    FILE *file = fopen(path, "wb");
    uint32_t i;
    int ok;

    if (file == NULL) {
        return -1;
    }
    fwrite("RIFF", 1, 4, file);
    put32(file, 36 + count * 2);
    fwrite("WAVEfmt ", 1, 8, file);
    put32(file, 16);
    put16(file, 1);              /* PCM */
    put16(file, 1);              /* mono */
    put32(file, SYNTH_RATE);
    put32(file, SYNTH_RATE * 2); /* bytes a second */
    put16(file, 2);              /* bytes a frame */
    put16(file, 16);             /* bits a sample */
    fwrite("data", 1, 4, file);
    put32(file, count * 2);
    for (i = 0; i < count; i++) {
        put16(file, (uint16_t)samples[i]);
    }
    ok = !ferror(file);
    return fclose(file) == 0 && ok ? 0 : -1;
}

static int dump_bank(const uint8_t *rom, size_t rom_size, const char *dir, const char *name, uint32_t start,
                     uint32_t waves, FILE *list) {
    SoundBank bank;
    uint32_t i;
    int result = 0;

    if (sound_bank_load(&bank, rom, rom_size, start, waves) != 0) {
        return 1;
    }
    for (i = 0; i < bank.count; i++) {
        const SoundWave *wave = &bank.waves[i];
        int16_t *samples = malloc(((size_t)sound_wave_samples(wave) + 1) * sizeof(int16_t));
        char path[1024];
        uint32_t count;

        if (samples == NULL) {
            result = 1;
            break;
        }
        count = sound_wave_decode(wave, rom, rom_size, samples);
        snprintf(path, sizeof(path), "%s/%s_%03u.wav", dir, name, (unsigned)i);
        if (write_wav(path, samples, count) != 0) {
            fprintf(stderr, "sound-dump: could not write %s\n", path);
            result = 1;
        }
        fprintf(list, "%s_%03u.wav rom=0x%07X bytes=%u samples=%u type=%s loop=%s", name, (unsigned)i,
                (unsigned)wave->rom, (unsigned)wave->length, (unsigned)count,
                wave->type == SOUND_WAVE_ADPCM ? "adpcm" : "raw16", wave->has_loop ? "yes" : "no");
        if (wave->has_loop) {
            fprintf(list, " (%u..%u x%d)", (unsigned)wave->loop_start, (unsigned)wave->loop_end,
                    (int)wave->loop_count);
        }
        fprintf(list, " tune=%+.2f\n", wave->tune);
        free(samples);
    }
    printf("sound-dump: %u %s samples\n", (unsigned)bank.count, name);
    sound_bank_free(&bank);
    return result;
}

int sound_dump(const uint8_t *rom, size_t rom_size, const char *dir) {
    char path[1024];
    FILE *list;
    int result;

    snprintf(path, sizeof(path), "%s/samples.txt", dir);
    list = fopen(path, "w");
    if (list == NULL) {
        fprintf(stderr, "sound-dump: could not write %s (does the folder exist?)\n", path);
        return 1;
    }
    result = dump_bank(rom, rom_size, dir, "song", SOUND_BANK_SONGS_START, SOUND_BANK_SONGS_WAVES, list);
    result |= dump_bank(rom, rom_size, dir, "effect", SOUND_BANK_EFFECTS_START, SOUND_BANK_EFFECTS_WAVES, list);
    result |= dump_bank(rom, rom_size, dir, "jingle", SOUND_BANK_JINGLES_START, SOUND_BANK_JINGLES_WAVES, list);
    fclose(list);
    return result;
}
