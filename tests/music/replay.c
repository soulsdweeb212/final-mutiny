/* music_replay: plays the game's libmus calls from a recording of the original game (the notes' nm_sound.js in
 * Project64: calls.txt and the songs song_TICK_ADDRESS.bin) on the port's player (src/audio/music.c), each call between
 * the same two ticks of the player as in the recording, and writes what the player answered and asked of the
 * synthesizer in the recording's own format, so that tools/sound_compare.py can compare the two line by line:
 *     r TICK FRAME NAME VALUE   an answer
 *     s TICK V WHAT ARGS        a synthesizer call (start BANK WAVE, stop, vol VOLUME MICROSECONDS, pitch BITS, pan P,
 *                               fx MIX)
 * The banks are read from the player's ROM where the game's func_80003420 loads them from.
 *
 * With --sound WAV (a build with the synthesizer, src/audio/sound.h) it also makes the sound on the port's synthesizer,
 * in the recording's own audio frames (its 'b' lines), so that it lines up sample for sample with the recording's
 * audio.raw (tools/sound_compare.py DIR --audio-wav WAV).
 *
 * Usage: music_replay [--fault pitch] [--sound WAV] RECORDING_FOLDER OUT_FILE [ROM]. --fault pitch writes the 100th
 * pitch one step off, for the control of tests/music/replay_test.py. Exit code: 0 done, 1 a problem (said on stderr), 2
 * wrong arguments. A development tool: the recordings hold sound made from the ROM and stay out of the repository. */
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio/music.h"
#ifdef FM_MUSIC_REPLAY_SOUND
#include "audio/sound.h"
#endif
#include "rom.h"

/* The game's banks in the ROM (func_80003420's loads), and where each sample bank's samples start. */
typedef struct {
    const char *name; /* as nm_sound.js names them */
    uint32_t start;
    uint32_t end;
    uint8_t *bytes;
} Bank;

static Bank g_banks[] = {
    { "songs_ptr", 0x016F32A0u, 0x016F6F10u, NULL },
    { "effects", 0x01855F90u, 0x01858030u, NULL },
    { "effects_ptr", 0x01858030u, 0x0185EDB0u, NULL },
    { "jingles", 0x01965C50u, 0x01967410u, NULL },
    { "jingles_ptr", 0x01967410u, 0x01969880u, NULL },
};

#define BANK_COUNT (sizeof(g_banks) / sizeof(g_banks[0]))
#define SONGS_SAMPLES 0x016F6F10u
#define SONG_BYTES 0x8000
#define MAX_SONGS 256
#define LINE_BYTES 512

#define FAULT_PITCH 100 /* --fault pitch: the pitch call that is written one step off */

static Music g_music;
static FILE *g_out;
static uint32_t g_tick;
static int g_fault_pitch;
static uint32_t g_pitches;

static uint8_t *bank_bytes(const char *name) {
    size_t i;

    for (i = 0; i < BANK_COUNT; i++) {
        if (strcmp(g_banks[i].name, name) == 0) {
            return g_banks[i].bytes;
        }
    }
    if (strcmp(name, "none") != 0) {
        fprintf(stderr, "music_replay: no bank called %s\n", name);
    }
    return NULL;
}

static const char *bank_of_samples(uint32_t samples_rom) {
    size_t i;

    for (i = 0; i < BANK_COUNT; i++) {
        if (g_banks[i].end == samples_rom) {
            return g_banks[i].name;
        }
    }
    return "?";
}

/* ---- The synthesizer's calls, written as nm_sound.js writes the original's ---- */

#ifdef FM_MUSIC_REPLAY_SOUND
/* --sound: the calls go to the synthesizer as well. */
static int g_sound;
#define MAX_AUDIO_FRAMES 0x40000
static uint16_t g_audio_frames[MAX_AUDIO_FRAMES];
static size_t g_audio_frame_count;
#endif

static void trace_start(void *context, int voice, const MusicWave *wave) {
    (void)context;
#ifdef FM_MUSIC_REPLAY_SOUND
    /* PC: --sound: on the synthesizer too */
    if (g_sound) {
        sound_voice_start(voice, wave->samples_rom, wave->index);
    }
#endif
    fprintf(g_out, "s %" PRIu32 " %d start %s %" PRIu32 "\n", g_tick, voice, bank_of_samples(wave->samples_rom),
            wave->index);
}

static void trace_stop(void *context, int voice) {
    (void)context;
#ifdef FM_MUSIC_REPLAY_SOUND
    /* PC: --sound */
    if (g_sound) {
        sound_voice_stop(voice);
    }
#endif
    fprintf(g_out, "s %" PRIu32 " %d stop\n", g_tick, voice);
}

static void trace_volume(void *context, int voice, int16_t volume, int32_t time_us) {
    (void)context;
#ifdef FM_MUSIC_REPLAY_SOUND
    /* PC: --sound */
    if (g_sound) {
        sound_voice_set_volume(voice, volume, time_us);
    }
#endif
    fprintf(g_out, "s %" PRIu32 " %d vol %d %" PRId32 "\n", g_tick, voice, volume, time_us);
}

static void trace_pan(void *context, int voice, uint8_t pan) {
    (void)context;
#ifdef FM_MUSIC_REPLAY_SOUND
    /* PC: --sound */
    if (g_sound) {
        sound_voice_set_pan(voice, pan);
    }
#endif
    fprintf(g_out, "s %" PRIu32 " %d pan %u\n", g_tick, voice, pan);
}

static void trace_pitch(void *context, int voice, float ratio) {
    uint32_t bits;

    (void)context;
#ifdef FM_MUSIC_REPLAY_SOUND
    /* PC: --sound */
    if (g_sound) {
        sound_voice_set_pitch(voice, ratio);
    }
#endif
    memcpy(&bits, &ratio, sizeof(bits));
    g_pitches++;
    if (g_fault_pitch && g_pitches == FAULT_PITCH) {
        bits++;
    }
    fprintf(g_out, "s %" PRIu32 " %d pitch %08" PRIX32 "\n", g_tick, voice, bits);
}

static void trace_fxmix(void *context, int voice, uint8_t fxmix) {
    (void)context;
#ifdef FM_MUSIC_REPLAY_SOUND
    /* PC: --sound */
    if (g_sound) {
        sound_voice_set_fxmix(voice, fxmix);
    }
#endif
    fprintf(g_out, "s %" PRIu32 " %d fx %u\n", g_tick, voice, fxmix);
}

/* ---- The songs ---- */

/* A song as the recording has it, at the call of MusStartSong: libmus turns its offsets into addresses the first time
 * it starts it (the word at +0x28 is then 1), so a song started before comes back with addresses, which are turned back
 * into offsets here. */
typedef struct {
    uint32_t address;
    uint8_t bytes[SONG_BYTES];
} Song;

static Song *g_songs[MAX_SONGS];
static int g_song_count;

static uint32_t get32(const uint8_t *p) {
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

static void put32(uint8_t *p, uint32_t value) {
    p[0] = (uint8_t)(value >> 24);
    p[1] = (uint8_t)(value >> 16);
    p[2] = (uint8_t)(value >> 8);
    p[3] = (uint8_t)value;
}

static void unrelocate(uint8_t *at, uint32_t address) {
    uint32_t value = get32(at);

    if (value != 0) {
        put32(at, value - address);
    }
}

static void song_back_to_offsets(Song *song) {
    uint8_t *b = song->bytes;
    uint32_t lines = get32(b + 4);
    uint32_t table;
    uint32_t i;
    int k;

    if (get32(b + 0x28) == 0) {
        return;
    }
    for (k = 0; k < 7; k++) {
        unrelocate(b + 0xC + 4 * k, song->address);
    }
    for (k = 0; k < 3; k++) {
        table = get32(b + 0xC + 4 * k);
        for (i = 0; i < lines && table != 0 && table + 4 * i + 4 <= SONG_BYTES; i++) {
            unrelocate(b + table + 4 * i, song->address);
        }
    }
    put32(b + 0x28, 0);
}

static const uint8_t *song_load(const char *folder, uint32_t tick, uint32_t address) {
    char path[1024];
    FILE *f;
    Song *song;

    if (g_song_count == MAX_SONGS) {
        fprintf(stderr, "music_replay: more than %d songs\n", MAX_SONGS);
        exit(1);
    }
    snprintf(path, sizeof(path), "%s/song_%" PRIu32 "_%08" PRIX32 ".bin", folder, tick, address);
    f = fopen(path, "rb");
    if (f == NULL) {
        snprintf(path, sizeof(path), "%s/song_%" PRIu32 "_%08" PRIx32 ".bin", folder, tick, address);
        f = fopen(path, "rb");
    }
    if (f == NULL) {
        fprintf(stderr, "music_replay: no %s\n", path);
        exit(1);
    }
    song = calloc(1, sizeof(*song));
    if (song == NULL || fread(song->bytes, 1, SONG_BYTES, f) == 0) {
        fprintf(stderr, "music_replay: cannot read %s\n", path);
        exit(1);
    }
    fclose(f);
    song->address = address;
    song_back_to_offsets(song);
    g_songs[g_song_count++] = song;
    return song->bytes;
}

/* ---- The calls ---- */

static void answer(uint32_t frame, const char *name, int32_t value) {
    fprintf(g_out, "r %" PRIu32 " %" PRIu32 " %s %" PRId32 "\n", g_tick, frame, name, value);
}

/* One of the game's calls ("a TICK FRAME NAME ARGS..."), done as src/game_sdk.c does it. */
static void call(const char *folder, uint32_t frame, const char *name, char *args) {
    char word[3][64] = { "", "", "" };
    long number[5] = { 0, 0, 0, 0, 0 };
    int count = sscanf(args, "%63s %63s %63s", word[0], word[1], word[2]);
    int i;

    for (i = 0; i < count && i < 3; i++) {
        number[i] = strtol(word[i], NULL, 0);
    }
    if (strcmp(name, "MusStartEffect2") == 0) {
        sscanf(args, "%ld %ld %ld %ld %ld", &number[0], &number[1], &number[2], &number[3], &number[4]);
    }
    if (strcmp(name, "MusInitialize") == 0) {
        MusicVoices voices = g_music.voices;

        music_initialize(&g_music, 60);
        music_set_voices(&g_music, &voices);
        music_ptr_bank_initialize(&g_music, bank_bytes("songs_ptr"), SONGS_SAMPLES);
        music_fx_bank_initialize(&g_music, bank_bytes("effects"));
    } else if (strcmp(name, "MusSetMasterVolume") == 0) {
        music_set_master_volume(&g_music, (int32_t)number[0], (uint16_t)number[1]);
    } else if (strcmp(name, "MusPtrBankInitialize") == 0) {
        music_ptr_bank_initialize(&g_music, bank_bytes(word[0]), (uint32_t)number[1]);
    } else if (strcmp(name, "MusFxBankInitialize") == 0) {
        music_fx_bank_initialize(&g_music, bank_bytes(word[0]));
    } else if (strcmp(name, "MusFxBankSetSingle") == 0) {
        music_fx_bank_set_single(&g_music, bank_bytes(word[0]));
    } else if (strcmp(name, "MusFxBankSetPtrBank") == 0) {
        music_fx_bank_set_ptr_bank(&g_music, bank_bytes(word[0]), bank_bytes(word[1]));
    } else if (strcmp(name, "MusStartSong") == 0) {
        uint32_t address = (uint32_t)strtoul(word[0] + strlen("song@"), NULL, 16);

        answer(frame, name, music_start_song(&g_music, song_load(folder, g_tick, address)));
    } else if (strcmp(name, "MusStartEffect") == 0) {
        answer(frame, name, music_start_effect(&g_music, (int16_t)number[0]));
    } else if (strcmp(name, "MusStartEffect2") == 0) {
        answer(frame, name,
               music_start_effect2(&g_music, (int16_t)number[0], (int16_t)number[1], (int16_t)number[2],
                                   (int16_t)number[3], (int16_t)number[4]));
    } else if (strcmp(name, "MusStop") == 0) {
        music_stop(&g_music, (int32_t)number[0], (int32_t)number[1]);
    } else if (strcmp(name, "MusAsk") == 0) {
        answer(frame, name, music_ask(&g_music, (int32_t)number[0]));
    } else if (strcmp(name, "MusHandleStop") == 0) {
        answer(frame, name, music_handle_stop(&g_music, (int32_t)number[0], (int16_t)number[1]));
    } else if (strcmp(name, "MusHandleAsk") == 0) {
        answer(frame, name, music_handle_ask(&g_music, (int32_t)number[0]));
    } else if (strcmp(name, "MusHandleSetVolume") == 0) {
        answer(frame, name, music_handle_set_volume(&g_music, (int32_t)number[0], (int16_t)number[1]));
    } else if (strcmp(name, "MusHandleSetPan") == 0) {
        answer(frame, name, music_handle_set_pan(&g_music, (int32_t)number[0], (int16_t)number[1]));
    } else if (strcmp(name, "MusHandleSetReverb") == 0) {
        answer(frame, name, music_handle_set_reverb(&g_music, (int32_t)number[0], (int32_t)number[1]));
    } else if (strcmp(name, "func_80029CC4") == 0) {
        music_set_pan_to_middle(&g_music, (int32_t)number[0]);
    } else {
        fprintf(stderr, "music_replay: unknown call %s\n", name);
        exit(1);
    }
}

static int32_t tick_player(void *music) {
    return music_frame(music);
}

static void ticks_until(uint32_t tick) {
    while (g_tick < tick) {
        g_tick++;
        if (!g_music.started) {
            continue;
        }
#ifdef FM_MUSIC_REPLAY_SOUND
        /* PC: --sound: each tick inside one of the synthesizer's */
        if (g_sound) {
            sound_tick(tick_player, &g_music);
            continue;
        }
#endif
        tick_player(&g_music);
    }
}

#ifdef FM_MUSIC_REPLAY_SOUND
/* The recording's audio frames ('b TICK BYTES'), in samples, for the synthesizer to make its frames by. */
static int read_audio_frames(const char *folder) {
    char path[1024];
    char line[LINE_BYTES];
    FILE *f;

    snprintf(path, sizeof(path), "%s/calls.txt", folder);
    f = fopen(path, "r");
    if (f == NULL) {
        return 0;
    }
    while (fgets(line, sizeof(line), f) != NULL && g_audio_frame_count < MAX_AUDIO_FRAMES) {
        uint32_t tick;
        uint32_t bytes;

        if (line[0] == 'b' && sscanf(line + 2, "%" SCNu32 " %" SCNu32, &tick, &bytes) == 2) {
            g_audio_frames[g_audio_frame_count++] = (uint16_t)(bytes / 4);
        }
    }
    fclose(f);
    return 1;
}
#endif

int main(int argc, char **argv) {
    static const MusicVoices voices = { NULL, trace_start, trace_stop, trace_volume, trace_pan, trace_pitch, trace_fxmix };
    char path[1024];
    char line[LINE_BYTES];
    uint32_t last_tick = 0;
    FILE *calls;
    Rom rom;
    RomStatus status;
    size_t i;

#ifdef FM_MUSIC_REPLAY_SOUND
    const char *wav = NULL;

    if (argc > 2 && strcmp(argv[1], "--sound") == 0) {
        wav = argv[2];
        argc -= 2;
        argv += 2;
    }
#endif
    if (argc > 2 && strcmp(argv[1], "--fault") == 0) {
        if (strcmp(argv[2], "pitch") != 0) {
            fprintf(stderr, "music_replay: the only fault is pitch\n");
            return 2;
        }
        g_fault_pitch = 1;
        argc -= 2;
        argv += 2;
    }
    if (argc < 3 || argc > 4) {
        fprintf(stderr, "usage: music_replay [--fault pitch] RECORDING_FOLDER OUT_FILE [ROM]\n");
        return 2;
    }
    status = rom_load(rom_find(argc == 4 ? argv[3] : NULL), &rom);
    if (status != ROM_OK) {
        fprintf(stderr, "music_replay: the ROM: %s\n", rom_status_text(status));
        return 1;
    }
    for (i = 0; i < BANK_COUNT; i++) {
        g_banks[i].bytes = malloc(g_banks[i].end - g_banks[i].start);
        if (g_banks[i].bytes == NULL) {
            return 1;
        }
        memcpy(g_banks[i].bytes, rom.data + g_banks[i].start, g_banks[i].end - g_banks[i].start);
    }
    snprintf(path, sizeof(path), "%s/calls.txt", argv[1]);
    calls = fopen(path, "r");
    g_out = fopen(argv[2], "w");
    if (calls == NULL || g_out == NULL) {
        fprintf(stderr, "music_replay: cannot open %s or %s\n", path, argv[2]);
        return 1;
    }
#ifdef FM_MUSIC_REPLAY_SOUND
    /* PC: --sound: the synthesizer, in the recording's frames, into a WAV file */
    if (wav != NULL) {
        if (sound_start(rom.data, rom.size) != 0 || !read_audio_frames(argv[1]) || sound_capture_start(wav) != 0) {
            fprintf(stderr, "music_replay: the sound could not be set up\n");
            return 1;
        }
        sound_synth()->frame_lengths = g_audio_frames;
        sound_synth()->frame_lengths_left = g_audio_frame_count;
        g_sound = 1;
    }
#endif
    music_forget(&g_music);
    music_set_voices(&g_music, &voices);
    while (fgets(line, sizeof(line), calls) != NULL) {
        uint32_t tick;
        uint32_t frame;
        char name[64];
        int used = 0;

        line[strcspn(line, "\r\n")] = '\0';
        if (line[0] == 's' || line[0] == 'b') {
            if (sscanf(line + 2, "%" SCNu32, &tick) == 1 && tick > last_tick) {
                last_tick = tick;
            }
            continue;
        }
        if (line[0] != 'a' || sscanf(line + 2, "%" SCNu32 " %" SCNu32 " %63s %n", &tick, &frame, name, &used) < 3) {
            continue;
        }
        ticks_until(tick);
        call(argv[1], frame, name, line + 2 + used);
        if (tick > last_tick) {
            last_tick = tick;
        }
    }
    ticks_until(last_tick);
    fclose(calls);
    fclose(g_out);
#ifdef FM_MUSIC_REPLAY_SOUND
    /* PC: --sound */
    if (g_sound) {
        sound_capture_stop();
        sound_end();
    }
#endif
    rom_free(&rom);
    printf("music_replay: %" PRIu32 " ticks, %d songs\n", g_tick, g_song_count);
    return 0;
}
