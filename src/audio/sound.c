/* The port's sound (src/audio/sound.h).
 * Adapted in part from Turnbuckle Dive's src/audio/sound.c (MIT, Copyright (c) 2026 soulsdweeb212). */
#include "audio/sound.h"

#include <stdio.h>
#include <string.h>

/* Game data in the ROM: a main-program RAM address minus 0x7FFFF400. */
#define MAIN_RAM_TO_ROM 0x7FFFF400u
/* n_eqpower (D_80053300), the pan gains the envelope mixer reads. */
#define ROM_EQPOWER (0x80053300u - MAIN_RAM_TO_ROM)
/* libmus's reverb tables: their number (D_80053120), the list of their addresses (D_80053124), and the one CustomInit
 * (func_8002AD70) starts with (D_80052F98). */
#define ROM_EFFECT_COUNT (0x80053120u - MAIN_RAM_TO_ROM)
#define ROM_EFFECT_LIST (0x80053124u - MAIN_RAM_TO_ROM)
#define RAM_EFFECT_START 0x80052F98u
/* The audio microcode's resampling filter, in its data (D_80054D20 + 0xB0, which the audio thread hands the RSP). */
#define ROM_RESAMPLE 0x559D0u
#define EFFECT_SECTION_WORDS 8

static const uint32_t g_bank_places[SOUND_BANKS][2] = {
    { SOUND_BANK_SONGS_START, SOUND_BANK_SONGS_WAVES },
    { SOUND_BANK_EFFECTS_START, SOUND_BANK_EFFECTS_WAVES },
    { SOUND_BANK_JINGLES_START, SOUND_BANK_JINGLES_WAVES },
};

static SoundBank g_banks[SOUND_BANKS];
static Synth g_synth;
static SynthReverb g_effects[SOUND_EFFECT_TABLES];
static int g_started;
static SynthOutput g_device;
static void *g_device_context;
static FILE *g_capture;
static uint32_t g_capture_frames;

static int32_t be32s(const uint8_t *p) {
    return (int32_t)((uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]);
}

static int16_t be16s(const uint8_t *p) {
    return (int16_t)(uint16_t)((unsigned)p[0] << 8 | p[1]);
}

int sound_read_eqpower(const uint8_t *rom, size_t rom_size, int16_t window[SYNTH_EQPOWER_WINDOW]) {
    uint32_t first = ROM_EQPOWER - 2 * SYNTH_EQPOWER_BEFORE;
    int i;

    if (rom_size < first + 2 * SYNTH_EQPOWER_WINDOW) {
        return -1;
    }
    for (i = 0; i < SYNTH_EQPOWER_WINDOW; i++) {
        window[i] = be16s(rom + first + 2 * i);
    }
    /* From 1 at the left to 0 at the right. */
    if (window[SYNTH_EQPOWER_BEFORE] != 32767 || window[SYNTH_EQPOWER_BEFORE + 127] != 0) {
        return -1;
    }
    return 0;
}

int sound_read_resample(const uint8_t *rom, size_t rom_size, int16_t resample[256]) {
    int i;

    if (rom_size < ROM_RESAMPLE + 512) {
        return -1;
    }
    for (i = 0; i < 256; i++) {
        resample[i] = be16s(rom + ROM_RESAMPLE + 2 * i);
    }
    /* Each row's weights add up to about 1 (32768). */
    for (i = 0; i < 64; i++) {
        int32_t sum = resample[4 * i] + resample[4 * i + 1] + resample[4 * i + 2] + resample[4 * i + 3];

        if (sum < 32768 - 64 || sum > 32768 + 64) {
            return -1;
        }
    }
    return 0;
}

/* A table (func_8002AA90 reads it): the number of sections and the line's length, then 8 words a section: the input
 * and output taps, the feedback and feed-forward coefficients, the output gain, the chorus's rate and depth, and the
 * low-pass filter's pole (all 32-bit, big-endian). */
int sound_read_effect(const uint8_t *rom, size_t rom_size, int number, SynthReverb *reverb) {
    uint32_t address;
    uint32_t place;
    const uint8_t *table;
    int32_t sections;
    int32_t length;
    int s;

    memset(reverb, 0, sizeof(*reverb));
    if (number < 0 || number >= SOUND_EFFECT_TABLES || rom_size < ROM_EFFECT_LIST + 4 * SOUND_EFFECT_TABLES ||
        be32s(rom + ROM_EFFECT_COUNT) != SOUND_EFFECT_TABLES) {
        return -1;
    }
    address = (uint32_t)be32s(rom + ROM_EFFECT_LIST + 4 * number);
    place = address - MAIN_RAM_TO_ROM;
    if (place >= rom_size || rom_size - place < 8) {
        return -1;
    }
    table = rom + place;
    sections = be32s(table);
    length = be32s(table + 4);
    if (sections < 1 || sections > SYNTH_REVERB_SECTIONS || length < SYNTH_SUBFRAME || length > 0x10000 ||
        rom_size - place < 8 + (size_t)sections * EFFECT_SECTION_WORDS * 4) {
        return -1;
    }
    reverb->length = (uint32_t)length;
    reverb->sections = sections;
    for (s = 0; s < sections; s++) {
        const uint8_t *words = table + 8 + EFFECT_SECTION_WORDS * 4 * s;
        SynthReverbSection *section = &reverb->section[s];
        int32_t input = be32s(words);
        int32_t output = be32s(words + 4);

        if (input < 0 || output < 0 || input >= length || output >= length) {
            return -1;
        }
        section->input = (uint32_t)input;
        section->output = (uint32_t)output;
        section->fbcoef = (int16_t)be32s(words + 8);
        section->ffcoef = (int16_t)be32s(words + 12);
        section->gain = (int16_t)be32s(words + 16);
        section->chorus_rate = be32s(words + 20);
        section->chorus_depth = be32s(words + 24);
        section->lowpass = (int16_t)be32s(words + 28);
    }
    return 0;
}

/* The big room must be the table CustomInit starts with. */
static int read_effects(const uint8_t *rom, size_t rom_size, uint32_t *longest) {
    int n;

    *longest = 0;
    if ((uint32_t)be32s(rom + ROM_EFFECT_LIST + 4 * SOUND_EFFECT_BIG_ROOM) != RAM_EFFECT_START) {
        return -1;
    }
    for (n = 0; n < SOUND_EFFECT_TABLES; n++) {
        if (sound_read_effect(rom, rom_size, n, &g_effects[n]) != 0) {
            return -1;
        }
        if (g_effects[n].length > *longest) {
            *longest = g_effects[n].length;
        }
    }
    return 0;
}

static void send_output(void *context, const int16_t *samples, int frames);

int sound_start(const uint8_t *rom, size_t rom_size) {
    int16_t eqpower[SYNTH_EQPOWER_WINDOW];
    int16_t resample[256];
    uint32_t longest;
    int b;

    if (g_started) {
        return 0;
    }
    if (rom == NULL || sound_read_eqpower(rom, rom_size, eqpower) != 0 ||
        sound_read_resample(rom, rom_size, resample) != 0 || read_effects(rom, rom_size, &longest) != 0) {
        fprintf(stderr, "sound: the pan gains, the resampling filter or the reverb tables are not where they should be "
                        "in the ROM\n");
        return -1;
    }
    for (b = 0; b < SOUND_BANKS; b++) {
        if (sound_bank_load(&g_banks[b], rom, rom_size, g_bank_places[b][0], g_bank_places[b][1]) != 0) {
            while (b > 0) {
                b--;
                sound_bank_free(&g_banks[b]);
            }
            return -1;
        }
    }
    if (synth_init(&g_synth, rom, rom_size, eqpower, resample, &g_effects[SOUND_EFFECT_BIG_ROOM], longest) != 0) {
        for (b = 0; b < SOUND_BANKS; b++) {
            sound_bank_free(&g_banks[b]);
        }
        return -1;
    }
    g_synth.output = send_output;
    g_started = 1;
    return 0;
}

void sound_end(void) {
    int b;

    if (!g_started) {
        return;
    }
    synth_free(&g_synth);
    for (b = 0; b < SOUND_BANKS; b++) {
        sound_bank_free(&g_banks[b]);
    }
    g_started = 0;
}

int sound_started(void) {
    return g_started;
}

const SoundBank *sound_bank(int which) {
    if (!g_started || which < 0 || which >= SOUND_BANKS) {
        return NULL;
    }
    return &g_banks[which];
}

const SoundBank *sound_bank_at_waves(uint32_t waves_rom) {
    int b;

    if (!g_started) {
        return NULL;
    }
    for (b = 0; b < SOUND_BANKS; b++) {
        if (g_banks[b].waves_rom == waves_rom) {
            return &g_banks[b];
        }
    }
    return NULL;
}

Synth *sound_synth(void) {
    return g_started ? &g_synth : NULL;
}

int sound_change_effect(int number) {
    if (number >= SOUND_EFFECT_TABLES) {
        return 1;
    }
    if (!g_started || number < 0 || synth_set_reverb(&g_synth, &g_effects[number]) != 0) {
        return -1;
    }
    return 0;
}

void sound_tick(int32_t (*player)(void *context), void *context) {
    int32_t next_us;

    if (!g_started) {
        player(context);
        return;
    }
    synth_tick_begin(&g_synth);
    next_us = player(context);
    synth_tick_end(&g_synth, next_us);
}

void sound_voice_start(int voice, uint32_t samples_rom, uint32_t index) {
    const SoundBank *bank = sound_bank_at_waves(samples_rom);

    if (bank == NULL || index >= bank->count) {
        return;
    }
    synth_voice_play(&g_synth, voice, &bank->waves[index]);
}

void sound_voice_stop(int voice) {
    if (g_started) {
        synth_voice_stop(&g_synth, voice);
    }
}

void sound_voice_set_volume(int voice, int16_t volume, int32_t time_us) {
    if (g_started) {
        synth_voice_set_volume(&g_synth, voice, volume, time_us);
    }
}

void sound_voice_set_pan(int voice, uint8_t pan) {
    if (g_started) {
        synth_voice_set_pan(&g_synth, voice, pan);
    }
}

void sound_voice_set_pitch(int voice, float ratio) {
    if (g_started) {
        synth_voice_set_pitch(&g_synth, voice, ratio);
    }
}

void sound_voice_set_fxmix(int voice, uint8_t fxmix) {
    if (g_started) {
        synth_voice_set_fxmix(&g_synth, voice, fxmix);
    }
}

/* ---- Where the sound goes ---- */

static void put16(FILE *file, uint32_t value) {
    fputc((int)(value & 0xFF), file);
    fputc((int)((value >> 8) & 0xFF), file);
}

static void put32(FILE *file, uint32_t value) {
    put16(file, value & 0xFFFF);
    put16(file, value >> 16);
}

/* A 16-bit stereo WAV header for `frames` frames at SYNTH_RATE. */
static void write_wav_header(FILE *file, uint32_t frames) {
    uint32_t data_bytes = frames * 4;

    fwrite("RIFF", 1, 4, file);
    put32(file, 36 + data_bytes);
    fwrite("WAVEfmt ", 1, 8, file);
    put32(file, 16);
    put16(file, 1);             /* PCM */
    put16(file, 2);             /* stereo */
    put32(file, SYNTH_RATE);
    put32(file, SYNTH_RATE * 4); /* bytes a second */
    put16(file, 4);             /* bytes a frame */
    put16(file, 16);            /* bits a sample */
    fwrite("data", 1, 4, file);
    put32(file, data_bytes);
}

static void send_output(void *context, const int16_t *samples, int frames) {
    (void)context;
    if (g_device != NULL) {
        g_device(g_device_context, samples, frames);
    }
    if (g_capture != NULL) {
        int i;

        for (i = 0; i < frames * 2; i++) {
            put16(g_capture, (uint16_t)samples[i]);
        }
        g_capture_frames += (uint32_t)frames;
    }
}

void sound_set_output(SynthOutput output, void *context) {
    g_device = output;
    g_device_context = context;
}

int sound_capture_start(const char *path) {
    sound_capture_stop();
    g_capture = fopen(path, "wb");
    if (g_capture == NULL) {
        fprintf(stderr, "sound: could not write %s\n", path);
        return -1;
    }
    g_capture_frames = 0;
    write_wav_header(g_capture, 0);
    return 0;
}

void sound_capture_stop(void) {
    if (g_capture == NULL) {
        return;
    }
    fseek(g_capture, 0, SEEK_SET);
    write_wav_header(g_capture, g_capture_frames);
    fclose(g_capture);
    g_capture = NULL;
}
