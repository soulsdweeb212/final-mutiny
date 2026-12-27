/* The music player: the port's own C for No Mercy's music library libmus (a release of the 3.x line, close to 3.14:
 * docs/sdk_functions.md in the decompilation), written from the decompiled functions in src/main 80026D40..8002B9B0
 * (src/audio/music.c). C and C++.
 *
 * libmus plays songs and effects, streams of notes and commands, on 28 channels: the first 4 play songs' master tracks
 * (tempo and markers, no sound), the other 24 each play on one voice of the synthesizer. Each tick (once a retrace, as
 * the N64's audio thread runs the player) every channel's clock moves on by its tempo, the notes and commands that
 * have come due are read, and the envelope, vibrato and the rest set its voice's pitch, volume and pan through the six
 * calls of MusicVoices. The game starts and stops sounds through the functions below, which are libmus's.
 *
 * The banks stay as the game loaded them (big-endian bytes in its memory) and are read where they lie; songs are
 * resources that the port leaves big-endian (src/res_convert.c, RES_SONG). Where libmus turns a bank's offsets into
 * addresses in place, the player keeps the offsets and adds the bank's address when it reads them.
 *
 * Adapted in part from Turnbuckle Dive's src/audio/music.h (MIT, Copyright (c) 2026 soulsdweeb212). */
#ifndef FM_MUSIC_H
#define FM_MUSIC_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MUSIC_MASTER_CHANNELS 4  /* the channels of songs' master tracks, before the voices' */
#define MUSIC_VOICES 24          /* the game's MusInitialize asks for 0x18 */
#define MUSIC_CHANNELS (MUSIC_MASTER_CHANNELS + MUSIC_VOICES)
#define MUSIC_LOOPS 4            /* loops one inside another (Ffor) */
#define MUSIC_FIFO 64            /* the pause and unpause commands waiting for the next tick (__MusIntFifoOpen's least) */
#define MUSIC_PTR_BANKS 4        /* sample banks the game sets up (it has three) */
#define MUSIC_FX_BANKS 4         /* effect banks the game sets up (it has two) */
#define MUSIC_MAX_WAVES 512      /* waves in a sample bank (the game's have at most 0xA5) */
#define MUSIC_NOT_STOPPING (-1)  /* a channel's stop countdown while it does not fade out */

/* The classes of MusStop, MusAsk and MusSetMasterVolume: libmus's MUSFLAG_EFFECTS and MUSFLAG_SONGS. */
#define MUSIC_EFFECTS_CLASS 1
#define MUSIC_SONGS_CLASS 2

/* A wave as the player hands it to the synthesizer (n_alSynStartVoice takes the bank's ALWaveTable). */
typedef struct {
    uint32_t samples_rom; /* the ROM address of its bank's samples (MusPtrBankInitialize's wbk): names the bank */
    uint32_t index;       /* its number in the bank's wave table */
    const uint8_t *table; /* its ALWaveTable, big-endian, in the game's copy of the bank */
} MusicWave;

/* The synthesizer's side: the six n_audio calls of libmus's player. time_us is always the player's period. */
typedef struct MusicVoices {
    void *context;
    void (*start)(void *context, int voice, const MusicWave *wave);           /* n_alSynStartVoice */
    void (*stop)(void *context, int voice);                                   /* n_alSynStopVoice */
    void (*set_volume)(void *context, int voice, int16_t volume, int32_t time_us); /* n_alSynSetVol */
    void (*set_pan)(void *context, int voice, uint8_t pan);                   /* n_alSynSetPan */
    void (*set_pitch)(void *context, int voice, float ratio);                 /* n_alSynSetPitch */
    void (*set_fxmix)(void *context, int voice, uint8_t fxmix);               /* n_alSynSetFXMix */
} MusicVoices;

/* A sample bank ("N64 PtrTablesV2"), as MusPtrBankInitialize sets it up: its waves and their tunes. */
typedef struct {
    const uint8_t *bytes;  /* the game's copy of the bank (NULL: the place is free) */
    uint32_t samples_rom;  /* wbk: where its samples' data starts in the ROM */
    uint32_t wave_count;   /* N64 +0x20 */
    float tune[MUSIC_MAX_WAVES]; /* semitones: detune (N64 +0x24) - 0x30 + fine tune (N64 +0x28) / 100 */
} MusicPtrBank;

/* An effect bank, as MusFxBankInitialize sets it up. Its effects are streams in its bytes. */
typedef struct {
    const uint8_t *bytes;           /* the game's copy of the bank (NULL: the place is free) */
    const MusicPtrBank *ptr_bank;   /* N64 +0x10: MusFxBankSetPtrBank's */
} MusicFxBank;

/* One loop of Ffor, kept until its Fnext. */
typedef struct {
    const uint8_t *stream;      /* N64 +0xE0: where the loop starts */
    const uint8_t *volume_at;   /* N64 +0xF0 */
    const uint8_t *bend_at;     /* N64 +0x100 */
    uint16_t volume_hold;       /* N64 +0x110 */
    uint16_t bend_hold;         /* N64 +0x118 */
    uint8_t count;              /* N64 +0x120: times left; 0xFF for ever */
    uint8_t volume;             /* N64 +0x124 */
    float bend_value;           /* N64 +0x128 */
} MusicLoop;

/* A channel: libmus's 0x13C-byte record. Times count 1/256 of a tick and wrap as the N64's 32-bit ones do. */
typedef struct {
    uint32_t flags;              /* N64 +0x00: MUSIC_FLAG_PAUSED, MUSIC_FLAG_MASTER */
    const uint8_t *stream;       /* N64 +0x04: the next command or note; NULL: the channel is free */
    MusicWave pending;           /* N64 +0x08: a wave to start at the next tick (__MusIntFlushPending); table NULL:
                                  * none */
    uint32_t now;                /* N64 +0x0C */
    int32_t stop_countdown;      /* N64 +0x10: ticks left of a fade, less one; MUSIC_NOT_STOPPING */
    uint32_t volume_clock;       /* N64 +0x14 */
    uint32_t bend_clock;         /* N64 +0x18 */
    uint32_t stop_length;        /* N64 +0x1C: the fade's length in ticks (at least 1) */
    float vibrato_depth;         /* N64 +0x20: semitones */
    float bend;                  /* N64 +0x24: semitones */
    float last_pitch;            /* N64 +0x28: the last sent before the power of 2 (99.9: send again) */
    float pitch;                 /* N64 +0x2C: note + the wave's tune + transpose, semitones */
    float offset;                /* N64 +0x30: frequency offset and detune, semitones */
    const uint8_t *bend_at;      /* N64 +0x34: the bend stream */
    const uint8_t *volume_at;    /* N64 +0x38: the volume stream */
    uint32_t next_note;          /* N64 +0x3C */
    uint32_t note_start;         /* N64 +0x40 */
    int32_t handle;              /* N64 +0x44: 0 for none */
    int32_t priority;            /* N64 +0x48 */
    float glide_from;            /* N64 +0x4C: portamento */
    float glide_at;              /* N64 +0x50 */
    uint32_t release_at;         /* N64 +0x54 */
    float attack_step;           /* N64 +0x58 */
    float decay_step;            /* N64 +0x5C */
    float release_step;          /* N64 +0x60 */
    uint32_t env_factor;         /* N64 +0x64: 0x400 / the envelope's speed */
    float vibrato_value;         /* N64 +0x68 */
    float bend_range;            /* N64 +0x6C: semitones a unit of bend */
    float bend_value;            /* N64 +0x70: -64 to 63 */
    const uint8_t *song;         /* N64 +0x74: the song's header; NULL for an effect */
    const MusicFxBank *fx_bank;  /* N64 +0x78: the effect's bank; NULL for a song */
    const MusicPtrBank *ptr_bank; /* N64 +0x7C: the bank of its waves */
    const uint8_t *stream_base;  /* N64 +0x80: where Fgoto counts from */
    const uint8_t *drums;        /* N64 +0x84: the drum map; NULL: none */
    const uint8_t *bend_base;    /* N64 +0x88 */
    const uint8_t *volume_base;  /* N64 +0x8C */
    float detune;                /* N64 +0x90: Fdistort's part of offset */
    uint32_t sweep_clock;        /* N64 +0x94 */
    int16_t tempo_scale;         /* N64 +0x98: 0x80 as written */
    uint16_t length;             /* N64 +0x9A: the note's, in ticks; MUSIC_ENDLESS */
    uint16_t tempo;              /* N64 +0x9C: clock gain a tick */
    int16_t volume_scale;        /* N64 +0x9E: the handle's volume, 0x80 as written */
    uint16_t last_volume;        /* N64 +0xA0: 0xFFFF: send again */
    uint16_t volume_hold;        /* N64 +0xA2 */
    uint16_t bend_hold;          /* N64 +0xA4 */
    uint16_t effect;             /* N64 +0xA6: the effect's number in its bank */
    int16_t unscaled_tempo;      /* N64 +0xA8 */
    uint16_t ticks;              /* N64 +0xAA: since the note started */
    uint16_t fixed_length;       /* N64 +0xAC: 0: each note gives its own */
    uint16_t wave;               /* N64 +0xAE: the wave number, in the song's or effect bank's wave table */
    int16_t pan_scale;           /* N64 +0xB0 */
    uint16_t cutoff;             /* N64 +0xB2: release this many ticks after the note starts */
    uint16_t endit;              /* N64 +0xB4: or this many before it ends */
    uint8_t vibrato_delay;       /* N64 +0xB6: ticks */
    uint8_t ignore_length;       /* N64 +0xB7: the next note gives its own length */
    uint8_t glide;               /* N64 +0xB8: portamento length in ticks; 0 off */
    uint8_t transpose;           /* N64 +0xB9: signed */
    uint8_t ignore_transpose;    /* N64 +0xBA */
    uint8_t velocity;            /* N64 +0xBB */
    uint8_t volume;              /* N64 +0xBC */
    uint8_t pan;                 /* N64 +0xBD */
    uint8_t last_pan;            /* N64 +0xBE: 0xFF: send again */
    uint8_t env_speed;           /* N64 +0xBF */
    uint8_t env_start;           /* N64 +0xC0 */
    uint8_t env_peak;            /* N64 +0xC1 */
    uint8_t env_sustain;         /* N64 +0xC2 */
    uint8_t env_phase;           /* N64 +0xC3: MUSIC_ENV_* */
    uint8_t env_level;           /* N64 +0xC4 */
    uint8_t env_countdown;       /* N64 +0xC5: set, never read by this release */
    uint8_t env_attack;          /* N64 +0xC6: steps */
    uint8_t env_decay;           /* N64 +0xC7 */
    uint8_t env_release;         /* N64 +0xC8 */
    uint8_t sounding;            /* N64 +0xC9: its voice was started and not stopped */
    uint8_t reverb;              /* N64 +0xCA */
    uint8_t reverb_base;         /* N64 +0xCB: the handle's */
    uint8_t last_reverb;         /* N64 +0xCC: 0xFF: send again */
    uint8_t release_level;       /* N64 +0xCD */
    uint8_t wobble_on;           /* N64 +0xCE: ticks */
    uint8_t wobble_off;          /* N64 +0xCF */
    uint8_t wobble_count;        /* N64 +0xD0 */
    int8_t wobble_value;         /* N64 +0xD1 */
    uint8_t velocity_on;         /* N64 +0xD2: each note carries a velocity */
    uint8_t default_velocity;    /* N64 +0xD3 */
    uint8_t sweep_speed;         /* N64 +0xD4 */
    uint8_t vibrato_speed;       /* N64 +0xD5: ticks a cycle; 0 off */
    uint8_t env_off;             /* N64 +0xD6: notes leave the envelope alone */
    uint8_t retrigger_off;       /* N64 +0xD7: notes keep the wave playing */
    uint8_t wobble_depth;        /* N64 +0xD8 */
    uint8_t sweep_fraction;      /* N64 +0xD9 */
    uint8_t sweep_down;          /* N64 +0xDA */
    uint8_t loops;               /* N64 +0xDB */
    float vibrato_step;          /* N64 +0xDC: radians a tick */
    MusicLoop loop[MUSIC_LOOPS]; /* N64 +0xE0 to +0x138 */
} MusicChannel;

#define MUSIC_FLAG_PAUSED 1u /* bit 0: the channel stands still */
#define MUSIC_FLAG_MASTER 2u /* bit 1: a song's master track */

/* The commands of the player's fifo, which the next tick carries out (__MusIntFifoProcessCommand). */
typedef enum { MUSIC_FIFO_PAUSE = 0, MUSIC_FIFO_UNPAUSE = 1, MUSIC_FIFO_FX_TYPE = 2 } MusicFifoCommand;

typedef struct Music {
    MusicChannel channel[MUSIC_CHANNELS]; /* D_8008D28C */
    MusicPtrBank ptr_bank[MUSIC_PTR_BANKS];
    const MusicPtrBank *single_ptr_bank;  /* D_8008D2A8: the next sound's, once */
    const MusicPtrBank *current_ptr_bank; /* D_8008D2AC */
    MusicFxBank fx_bank[MUSIC_FX_BANKS];
    const MusicFxBank *default_fx_bank;   /* D_8008D2B8 */
    const MusicFxBank *single_fx_bank;    /* D_8008D2BC: the next effect's, once */
    int32_t next_handle;                  /* D_8008D2A0 */
    uint32_t random_seed;                 /* D_8008D2A4 */
    uint16_t master_effects;              /* D_8008D29C */
    uint16_t master_songs;                /* D_8008D29E */
    int32_t pan_to_middle;                /* D_80052E70 (func_80029CC4) */
    int32_t period_us;                    /* D_8008D298: 1000000 / the retrace rate */
    int32_t retrace_rate;                 /* D_8008D294: 60, or 50 on a PAL console */
    struct {
        uint8_t command;
        int32_t value;
    } fifo[MUSIC_FIFO];                   /* D_8008D2D0 */
    int fifo_read;                        /* D_8008D2C4 */
    int fifo_write;                       /* D_8008D2C8 */
    MusicVoices voices;
    int started;                          /* MusInitialize has run */
} Music;

/* MusInitialize's part of the set-up: the channels, the handles, the master volumes; retrace_rate is 60 (NTSC). The
 * banks come with music_ptr_bank_initialize and music_fx_bank_initialize, as the game's calls give them. */
void music_initialize(Music *music, int32_t retrace_rate);
/* Back to before MusInitialize: no channels, no banks; the voices stay. */
void music_forget(Music *music);
/* Where the player's six synthesizer calls go (all NULL: nowhere). */
void music_set_voices(Music *music, const MusicVoices *voices);

/* libmus's functions, as the game calls them. A handle of 0 means no sound. */
void music_ptr_bank_initialize(Music *music, const uint8_t *bank, uint32_t samples_rom);  /* MusPtrBankInitialize */
void music_fx_bank_initialize(Music *music, const uint8_t *bank);                          /* MusFxBankInitialize */
void music_fx_bank_set_ptr_bank(Music *music, const uint8_t *fx_bank, const uint8_t *ptr_bank); /* MusFxBankSetPtrBank */
void music_fx_bank_set_single(Music *music, const uint8_t *fx_bank);                       /* MusFxBankSetSingle */
void music_set_master_volume(Music *music, int32_t classes, uint16_t volume);              /* MusSetMasterVolume */
int32_t music_start_song(Music *music, const uint8_t *song);                               /* MusStartSong */
int32_t music_start_effect(Music *music, int32_t number);                                  /* MusStartEffect */
int32_t music_start_effect2(Music *music, int32_t number, int32_t volume, int32_t pan, int32_t restart,
                            int32_t priority);                                             /* MusStartEffect2 */
void music_stop(Music *music, int32_t classes, int32_t speed);                             /* MusStop */
int32_t music_ask(const Music *music, int32_t classes);                                    /* MusAsk */
int32_t music_handle_stop(Music *music, int32_t handle, int32_t speed);                    /* MusHandleStop */
int32_t music_handle_ask(const Music *music, int32_t handle);                              /* MusHandleAsk */
int32_t music_handle_set_volume(Music *music, int32_t handle, int16_t volume);             /* MusHandleSetVolume */
int32_t music_handle_set_pan(Music *music, int32_t handle, int16_t pan);                   /* MusHandleSetPan */
int32_t music_handle_set_reverb(Music *music, int32_t handle, int32_t reverb);             /* MusHandleSetReverb */
void music_set_pan_to_middle(Music *music, int32_t pan_to_middle);                         /* func_80029CC4 */

/* Where effect `number` of the default effect bank (the game's effects, not its jingles) is kept: its stream's offset
 * from the bank's start, and its priority. Only reads. Returns 0 when there is no default bank yet or the bank has no
 * such effect (number at or past the count in its header). For the Sound Player's list (src/dev/sound_player.cpp). */
typedef struct {
    uint32_t stream_offset;
    int32_t priority;
} MusicEffectInfo;
int music_effect_info(const Music *music, int32_t number, MusicEffectInfo *info);

/* Whether any channel that MusAsk(classes) counts is fading out. */
int music_fading(const Music *music, int32_t classes);

/* One tick of the player (__MusIntMain); returns the microseconds to the next. */
int32_t music_frame(Music *music);

/* 2 to the power x as libmus works it out (__MusIntPowerOf2). */
float music_power_of_2(float x);

#ifdef __cplusplus
}
#endif

#endif
