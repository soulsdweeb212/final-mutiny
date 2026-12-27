/* The music player (src/audio/music.h), from No Mercy's libmus in the decompilation: each function names the one it
 * follows. Channel numbers here count the master tracks' four first, as libmus's array does; a channel's voice is its
 * number less MUSIC_MASTER_CHANNELS.
 * Adapted in part from Turnbuckle Dive's src/audio/music.c (MIT, Copyright (c) 2026 soulsdweeb212). */
#include "music.h"

#include <string.h>

#define TICK 0x100u          /* clock units a tick */
#define REST 0x60            /* the note that plays nothing */
#define MUSIC_ENDLESS 0x7FFF /* a note length: for ever */
#define NO_PITCH 99.9f       /* last_pitch: send the pitch again */
#define NO_WAVE 0xFFFFu      /* a song's wave table entry: the note is a rest */

/* The song's header (big-endian; libmus turns the offsets into addresses in place, the port adds them when it reads). */
#define SONG_LINES 0x04         /* the number of lines */
#define SONG_STREAMS 0x0C       /* the offset of a table of each line's stream (0: none) */
#define SONG_VOLUMES 0x10       /* each line's volume stream */
#define SONG_BENDS 0x14         /* each line's bend stream */
#define SONG_ENVELOPES 0x18     /* the envelope table, 7 bytes an envelope */
#define SONG_DRUMS 0x1C         /* the drum table, 6 bytes a drum */
#define SONG_WAVES 0x20         /* the wave table: for each wave number, its number in the ptr bank */
#define SONG_MASTER 0x24        /* the master track's stream */

/* An effect bank's header. */
#define FX_COUNT 0x00
#define FX_WAVES 0x14           /* the offset of its wave table */
#define FX_EFFECTS 0x18         /* each effect: its stream's offset and its priority */

/* A sample bank's header ("N64 PtrTablesV2"). */
#define PTR_COUNT 0x20
#define PTR_DETUNE 0x24         /* one byte a wave */
#define PTR_FINE 0x28           /* four bytes a wave, the fine tune in the first */
#define PTR_WAVES 0x2C          /* the offset of each wave's ALWaveTable */

/* A drum: its wave, envelope, pan and note. */
#define DRUM_SIZE 6
#define ENVELOPE_SIZE 7

static uint16_t be16(const uint8_t *p) {
    return (uint16_t)(p[0] << 8 | p[1]);
}

static uint32_t be32(const uint8_t *p) {
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

/* An address that libmus keeps in a word of a bank or song: the base plus the offset, or NULL for an offset of 0. */
static const uint8_t *relocated(const uint8_t *base, uint32_t offset) {
    if (offset == 0) {
        return NULL;
    }
    return base + offset;
}

/* A length: one byte below 0x80, or two giving 15 bits. */
static uint16_t read_length(const uint8_t **p) {
    uint16_t length = *(*p)++;

    if (length >= 0x80) {
        length = (uint16_t)((length & 0x7F) << 8 | *(*p)++);
    }
    return length;
}

/* ---- The synthesizer's calls ---- */

static int voice_of(int index) {
    return index - MUSIC_MASTER_CHANNELS;
}

static void voice_start(Music *music, int index, const MusicWave *wave) {
    int voice = voice_of(index);

    if (voice >= 0 && music->voices.start != NULL) {
        music->voices.start(music->voices.context, voice, wave);
    }
}

static void voice_stop(Music *music, int index) {
    int voice = voice_of(index);

    if (voice >= 0 && music->voices.stop != NULL) {
        music->voices.stop(music->voices.context, voice);
    }
}

static void voice_set_volume(Music *music, int index, int16_t volume) {
    int voice = voice_of(index);

    if (voice >= 0 && music->voices.set_volume != NULL) {
        music->voices.set_volume(music->voices.context, voice, volume, music->period_us);
    }
}

static void voice_set_pan(Music *music, int index, uint8_t pan) {
    int voice = voice_of(index);

    if (voice >= 0 && music->voices.set_pan != NULL) {
        music->voices.set_pan(music->voices.context, voice, pan);
    }
}

static void voice_set_pitch(Music *music, int index, float ratio) {
    int voice = voice_of(index);

    if (voice >= 0 && music->voices.set_pitch != NULL) {
        music->voices.set_pitch(music->voices.context, voice, ratio);
    }
}

static void voice_set_fxmix(Music *music, int index, uint8_t fxmix) {
    int voice = voice_of(index);

    if (voice >= 0 && music->voices.set_fxmix != NULL) {
        music->voices.set_fxmix(music->voices.context, voice, fxmix);
    }
}

/* ---- The pieces ---- */

/* __MusIntPowerOf2 (func_800290B0): e to the power x ln 2, its series to the sixth power in double; for a negative x,
 * 1 over the value at -x. The coefficients are those in the game's data (D_80055E98 to D_80055F00): ln 2 to the power
 * n over n factorial. */
float music_power_of_2(float x) {
    static const double c1 = 0x1.62E42FEFA39ECp-1;
    static const double c2 = 0x1.EBFBDFF82C599p-3;
    static const double c3 = 0x1.C6B08D704A0C2p-5;
    static const double c4 = 0x1.3B2AB6FBA4E79p-7;
    static const double c5 = 0x1.5D87FE78A671Dp-10;
    static const double c6 = 0x1.430912F86C784p-13;
    float square;
    float fourth;
    double sum;

    if (x == 0.0f) {
        return 1.0f;
    }
    if (x > 0.0f) {
        square = x * x;
        sum = (double)x * c1 + 1.0 + (double)square * c2 + (double)(square * x) * c3 +
              (double)(square * square) * c4 + (double)(square * square * x) * c5 +
              (double)(square * square * square) * c6;
        return (float)sum;
    }
    x = -x;
    square = x * x;
    fourth = square * square;
    sum = (double)x * c1 + 1.0 + (double)square * c2 + (double)(square * x) * c3 + (double)fourth * c4 +
          (double)(fourth * x) * c5 + (double)(fourth * square) * c6;
    return (float)(1.0 / sum);
}

/* libultra's sinf (gu/sinf.c; the game's func_80036460), which the player's vibrato goes through: a polynomial on
 * the argument brought within a half turn of 0 by multiples of pi. Its numbers are libultra's (D_800563B8 on). */
static float libultra_sinf(float x) {
    static const double p1 = -0x1.55554BC83656Dp-3;
    static const double p2 = 0x1.110ED3804C2A0p-7;
    static const double p3 = -0x1.9F6FFEEA56814p-13;
    static const double p4 = 0x1.5DBDF0E314BFEp-19;
    static const double one_over_pi = 0x1.45F306DC9C883p-2;
    static const double pi_high = 0x1.921FB50000000p+1;
    static const double pi_low = 0x1.110B4611A6263p-25;
    uint32_t bits;
    int32_t exponent;
    double dx;
    double square;
    double polynomial;
    double result;
    double turns;
    int32_t n;

    memcpy(&bits, &x, sizeof(bits));
    exponent = (int32_t)(bits >> 22) & 0x1FF;
    if (exponent < 255) {
        if (exponent < 230) {
            return x;
        }
        dx = x;
        square = dx * dx;
        polynomial = ((p4 * square + p3) * square + p2) * square + p1;
        result = dx + dx * square * polynomial;
        return (float)result;
    }
    if (exponent < 310) {
        dx = x;
        turns = dx * one_over_pi;
        if (turns >= 0.0) {
            n = (int32_t)(turns + 0.5);
        } else {
            n = (int32_t)(turns - 0.5);
        }
        turns = n;
        dx -= turns * pi_high;
        dx -= turns * pi_low;
        square = dx * dx;
        polynomial = ((p4 * square + p3) * square + p2) * square + p1;
        result = dx + dx * square * polynomial;
        if ((n & 1) == 0) {
            return (float)result;
        }
        return -(float)result;
    }
    if (x != x) {
        return x; /* libultra gives its own quiet NaN */
    }
    return 0.0f;
}

/* __MusIntRandom (func_800293DC): the seed shifts left eight times, the bit shifted in being bit 27's. */
static int32_t random_value(Music *music, int32_t range) {
    int i;

    for (i = 0; i < 8; i++) {
        uint32_t feedback = music->random_seed >> 27 & 1;

        music->random_seed = music->random_seed << 1 | feedback;
    }
    return (int32_t)((float)range * (((float)(int32_t)music->random_seed / 65536.0f) / 65536.0f));
}

static int16_t tempo_of(const Music *music, int32_t beats_per_minute) {
    return (int16_t)(beats_per_minute * 0x6000 / 120 / music->retrace_rate);
}

/* __MusIntInitialiseChannel (func_80029470): every field to its start; whether the voice sounds carries over. */
static void channel_reset(Music *music, MusicChannel *c) {
    uint8_t sounding = c->sounding;
    int16_t tempo = tempo_of(music, 120);

    memset(c, 0, sizeof(*c));
    c->last_reverb = 0xFF;
    c->last_pan = 0xFF;
    c->unscaled_tempo = tempo;
    c->tempo = (uint16_t)tempo;
    c->default_velocity = 0x7F;
    c->volume = 0x7F;
    c->env_peak = 0x7F;
    c->pan = 0x40;
    c->env_speed = 1;
    c->env_attack = 1;
    c->env_release = 0xF;
    c->env_decay = 0xFF;
    c->env_sustain = 0x7F;
    c->last_volume = 0xFFFF;
    c->length = 1;
    c->volume_hold = 1;
    c->bend_hold = 1;
    c->stop_countdown = MUSIC_NOT_STOPPING;
    c->volume_scale = 0x80;
    c->pan_scale = 0x80;
    c->tempo_scale = 0x80;
    c->last_pitch = NO_PITCH;
    c->bend_range = 0.03125f;
    c->attack_step = 1.0f;
    c->decay_step = 0.003921569f;
    c->release_step = 0.06666667f;
    c->ptr_bank = music->single_ptr_bank != NULL ? music->single_ptr_bank : music->current_ptr_bank;
    c->sounding = sounding;
}

/* An envelope's seven bytes (Fdefa, func_80029D4C; Fenvelope, func_80026D40; a drum's in __MusIntGetNewNote): speed,
 * start level, attack length, peak level, decay length, sustain level, release length. */
static void set_envelope(MusicChannel *c, const uint8_t *e) {
    uint8_t speed = e[0] != 0 ? e[0] : 1;

    c->env_speed = speed;
    c->env_factor = 0x400 / speed;
    c->env_start = e[1];
    c->env_attack = e[2];
    c->attack_step = (float)((1.0 / (float)c->env_attack) * (float)(e[3] - c->env_start));
    c->env_peak = e[3];
    c->env_decay = e[4];
    c->decay_step = (float)((1.0 / (float)c->env_decay) * (float)(e[5] - c->env_peak));
    c->env_sustain = e[5];
    c->env_release = e[6];
    c->release_step = (float)(1.0 / (float)c->env_release);
}

/* __MusIntFlushPending (func_8002880C): the pending wave starts on the channel's voice. */
static void flush_pending(Music *music, int index) {
    MusicChannel *c = &music->channel[index];

    if (c->sounding) {
        voice_stop(music, index);
    }
    c->sounding = 1;
    voice_start(music, index, &c->pending);
    c->pending.table = NULL;
}

/* ---- The sample and effect banks ---- */

static const MusicPtrBank *ptr_bank_find(const Music *music, const uint8_t *bytes) {
    int i;

    for (i = 0; i < MUSIC_PTR_BANKS; i++) {
        if (music->ptr_bank[i].bytes == bytes) {
            return &music->ptr_bank[i];
        }
    }
    return NULL;
}

static MusicFxBank *fx_bank_find(Music *music, const uint8_t *bytes) {
    int i;

    for (i = 0; i < MUSIC_FX_BANKS; i++) {
        if (music->fx_bank[i].bytes == bytes) {
            return &music->fx_bank[i];
        }
    }
    return NULL;
}

/* MusPtrBankInitialize (func_80027AD8) with __MusIntRemapPtrBank (func_80029244): each wave's tune, once a bank. */
void music_ptr_bank_initialize(Music *music, const uint8_t *bytes, uint32_t samples_rom) {
    MusicPtrBank *bank;
    const uint8_t *detune;
    const uint8_t *fine;
    uint32_t i;

    if (bytes == NULL) {
        return;
    }
    bank = (MusicPtrBank *)ptr_bank_find(music, bytes);
    if (bank == NULL) {
        bank = (MusicPtrBank *)ptr_bank_find(music, NULL);
        if (bank == NULL) {
            return;
        }
        bank->bytes = bytes;
        bank->samples_rom = samples_rom;
        bank->wave_count = be32(bytes + PTR_COUNT);
        if (bank->wave_count > MUSIC_MAX_WAVES) {
            bank->wave_count = MUSIC_MAX_WAVES;
        }
        detune = bytes + be32(bytes + PTR_DETUNE);
        fine = bytes + be32(bytes + PTR_FINE);
        for (i = 0; i < bank->wave_count; i++) {
            float fine_part = (float)(int8_t)fine[4 * i];
            float semitones = (float)(int8_t)(uint8_t)(detune[i] - 0x30);

            bank->tune[i] = (float)(fine_part / 100.0);
            bank->tune[i] += semitones;
        }
    }
    if (music->current_ptr_bank == NULL) {
        music->current_ptr_bank = bank;
    }
}

/* MusFxBankInitialize (func_80027CA0): once a bank; it loses any ptr bank it had, and the first is the default. */
void music_fx_bank_initialize(Music *music, const uint8_t *bytes) {
    MusicFxBank *bank;

    if (bytes == NULL || fx_bank_find(music, bytes) != NULL) {
        return;
    }
    bank = fx_bank_find(music, NULL);
    if (bank == NULL) {
        return;
    }
    if (music->default_fx_bank == NULL) {
        music->default_fx_bank = bank;
    }
    bank->bytes = bytes;
    bank->ptr_bank = NULL;
}

/* MusFxBankSetPtrBank (func_80027D50). */
void music_fx_bank_set_ptr_bank(Music *music, const uint8_t *fx_bytes, const uint8_t *ptr_bytes) {
    MusicFxBank *bank = fx_bank_find(music, fx_bytes);

    if (bank != NULL && fx_bytes != NULL) {
        bank->ptr_bank = ptr_bank_find(music, ptr_bytes);
    }
}

/* MusFxBankSetSingle (func_80027D38). */
void music_fx_bank_set_single(Music *music, const uint8_t *fx_bytes) {
    music->single_fx_bank = fx_bytes != NULL ? fx_bank_find(music, fx_bytes) : NULL;
}

static const uint8_t *effect_stream(const MusicFxBank *bank, int32_t number) {
    return relocated(bank->bytes, be32(bank->bytes + FX_EFFECTS + 8 * number));
}

static int32_t effect_priority(const MusicFxBank *bank, int32_t number) {
    return (int32_t)be32(bank->bytes + FX_EFFECTS + 8 * number + 4);
}

int music_effect_info(const Music *music, int32_t number, MusicEffectInfo *info) {
    const MusicFxBank *bank = music->default_fx_bank;
    uint32_t count;

    if (bank == NULL || bank->bytes == NULL || number < 0) {
        return 0;
    }
    count = be32(bank->bytes + FX_COUNT);
    if ((uint32_t)number >= count) {
        return 0;
    }
    info->stream_offset = be32(bank->bytes + FX_EFFECTS + 8 * number);
    info->priority = effect_priority(bank, number);
    return 1;
}

/* The wave a note's wave number names: through the song's or the effect bank's wave table, its number in the ptr
 * bank. */
static uint32_t wave_index(const MusicChannel *c) {
    if (c->song != NULL) {
        return be16(relocated(c->song, be32(c->song + SONG_WAVES)) + 2 * c->wave);
    }
    return be16(relocated(c->fx_bank->bytes, be32(c->fx_bank->bytes + FX_WAVES)) + 2 * c->wave);
}

static MusicWave wave_of(const MusicPtrBank *bank, uint32_t index) {
    MusicWave wave;

    wave.samples_rom = bank->samples_rom;
    wave.index = index;
    wave.table = bank->bytes + be32(bank->bytes + be32(bank->bytes + PTR_WAVES) + 4 * index);
    return wave;
}

/* ---- Starting sounds ---- */

/* The effect's fields, as __MusIntStartEffect (func_800297AC) and the two copies of it in func_8002985C set them. */
static int32_t effect_begin(Music *music, MusicChannel *c, const MusicFxBank *bank, int32_t number, int32_t volume,
                            int32_t pan, int32_t priority) {
    const uint8_t *stream;

    channel_reset(music, c);
    c->effect = (uint16_t)number;
    c->fx_bank = bank;
    c->volume_scale = (int16_t)volume;
    c->pan_scale = (int16_t)pan;
    c->priority = priority;
    c->handle = music->next_handle;
    music->next_handle++;
    if (bank->ptr_bank != NULL) {
        c->ptr_bank = bank->ptr_bank;
    }
    stream = effect_stream(bank, number);
    c->stream_base = stream;
    c->stream = stream;
    return c->handle;
}

/* func_8002985C (no SDK name): an effect on the first free voice channel, or on the effect channel of lowest priority
 * (the first of equals) when that is below the new effect's. 0: none. */
static int32_t effect_start_free(Music *music, const MusicFxBank *bank, int32_t number, int32_t volume, int32_t pan,
                                 int32_t priority) {
    MusicChannel *lowest = NULL;
    int32_t lowest_priority;
    int i;

    if (priority == -1) {
        priority = effect_priority(bank, number);
    }
    lowest_priority = priority + 1;
    for (i = MUSIC_MASTER_CHANNELS; i < MUSIC_CHANNELS; i++) {
        MusicChannel *c = &music->channel[i];

        if (c->stream == NULL) {
            return effect_begin(music, c, bank, number, volume, pan, priority);
        }
        if (c->fx_bank != NULL && c->priority < lowest_priority) {
            lowest_priority = c->priority;
            lowest = c;
        }
    }
    if (lowest_priority < priority) {
        return effect_begin(music, lowest, bank, number, volume, pan, priority);
    }
    return 0;
}

/* The bank of the next effect: the single bank once, else the default (MusStartEffect, MusStartEffect2). */
static const MusicFxBank *effect_bank(Music *music) {
    const MusicFxBank *bank = music->single_fx_bank;

    if (bank == NULL) {
        return music->default_fx_bank;
    }
    music->single_fx_bank = NULL;
    return bank;
}

/* MusStartEffect (func_80027494). */
int32_t music_start_effect(Music *music, int32_t number) {
    const MusicFxBank *bank = effect_bank(music);
    int32_t handle;

    if (bank == NULL) {
        music->single_ptr_bank = NULL;
        return 0;
    }
    if (music->single_ptr_bank == NULL) {
        music->single_ptr_bank = bank->ptr_bank;
    }
    handle = effect_start_free(music, bank, number, 0x80, 0x80, -1);
    music->single_ptr_bank = NULL;
    return handle;
}

/* MusStartEffect2 (func_80027514): with restart, on the channel that already plays the effect, if one does. */
int32_t music_start_effect2(Music *music, int32_t number, int32_t volume, int32_t pan, int32_t restart,
                            int32_t priority) {
    const MusicFxBank *bank = effect_bank(music);
    int32_t handle;
    int i;

    if (bank == NULL) {
        music->single_ptr_bank = NULL;
        return 0;
    }
    if (music->single_ptr_bank == NULL) {
        music->single_ptr_bank = bank->ptr_bank;
    }
    if (restart != 0) {
        for (i = MUSIC_MASTER_CHANNELS; i < MUSIC_CHANNELS; i++) {
            MusicChannel *c = &music->channel[i];

            if ((int32_t)c->effect == number && c->fx_bank == bank) {
                if (priority == -1) {
                    priority = effect_priority(bank, number);
                }
                handle = effect_begin(music, c, bank, number, volume, pan, priority);
                music->single_ptr_bank = NULL;
                return handle;
            }
        }
    }
    handle = effect_start_free(music, bank, number, volume, pan, priority);
    music->single_ptr_bank = NULL;
    return handle;
}

/* __MusIntFindChannel (func_800295AC): a channel for line `line` of song (-1: its master track). The searches are the
 * N64's, the third included, which looks at the first voice channel only. */
static int find_song_channel(const Music *music, const uint8_t *song, int line) {
    const MusicChannel *first = &music->channel[MUSIC_MASTER_CHANNELS];
    int32_t lowest_priority = 0x7FFFFFFF;
    int lowest = MUSIC_MASTER_CHANNELS - 1;
    int i;

    if (line < 0) {
        for (i = 0; i < MUSIC_MASTER_CHANNELS; i++) {
            if (music->channel[i].stream == NULL) {
                return i;
            }
        }
    }
    for (i = MUSIC_MASTER_CHANNELS; i < MUSIC_CHANNELS; i++) {
        if (music->channel[i].stream == NULL) {
            return i;
        }
    }
    for (i = MUSIC_MASTER_CHANNELS; i < MUSIC_CHANNELS; i++) {
        const MusicChannel *c = &music->channel[i];

        if (c->fx_bank != NULL && c->priority <= lowest_priority) {
            lowest_priority = c->priority;
            lowest = i;
        }
    }
    if (lowest >= MUSIC_MASTER_CHANNELS) {
        return lowest;
    }
    /* The N64's loop here never moves on from the first voice channel. */
    if (first->fx_bank == NULL && first->song != song) {
        return MUSIC_MASTER_CHANNELS;
    }
    if (line >= 0) {
        const uint8_t *streams = relocated(song, be32(song + SONG_STREAMS));
        const uint8_t *stream = relocated(song, be32(streams + 4 * line));

        for (i = MUSIC_MASTER_CHANNELS; i < MUSIC_CHANNELS; i++) {
            const MusicChannel *c = &music->channel[i];

            if (c->song == song && c->stream_base == stream) {
                return i;
            }
        }
    }
    return line % MUSIC_VOICES + MUSIC_MASTER_CHANNELS;
}

static void fifo_add(Music *music, MusicFifoCommand command, int32_t value) {
    int next = (music->fifo_write + 1) % MUSIC_FIFO;

    if (next == music->fifo_read) {
        return; /* full: the command is lost, as on the N64 */
    }
    music->fifo[music->fifo_write].command = (uint8_t)command;
    music->fifo[music->fifo_write].value = value;
    music->fifo_write = next;
}

/* __MusIntStartSong (func_80029A04) and MusStartSong (func_80027214): the master track and each line on a channel,
 * all paused until the next tick (MusHandleUnPause's command). */
int32_t music_start_song(Music *music, const uint8_t *song) {
    uint32_t lines = be32(song + SONG_LINES);
    const uint8_t *streams = relocated(song, be32(song + SONG_STREAMS));
    const uint8_t *volumes = relocated(song, be32(song + SONG_VOLUMES));
    const uint8_t *bends = relocated(song, be32(song + SONG_BENDS));
    int32_t handle = music->next_handle;
    MusicChannel *c;
    uint32_t line;

    music->next_handle++;
    c = &music->channel[find_song_channel(music, song, -1)];
    channel_reset(music, c);
    c->velocity_on = 1;
    c->song = song;
    c->flags |= MUSIC_FLAG_PAUSED | MUSIC_FLAG_MASTER;
    c->stream_base = relocated(song, be32(song + SONG_MASTER));
    c->stream = c->stream_base;
    c->handle = handle;
    for (line = 0; line < lines; line++) {
        const uint8_t *stream = relocated(song, be32(streams + 4 * line));

        if (stream == NULL) {
            continue;
        }
        c = &music->channel[find_song_channel(music, song, (int)line)];
        channel_reset(music, c);
        c->velocity_on = 1;
        c->song = song;
        c->flags |= MUSIC_FLAG_PAUSED;
        c->volume_base = volumes != NULL ? relocated(song, be32(volumes + 4 * line)) : NULL;
        c->volume_at = c->volume_base;
        c->bend_base = bends != NULL ? relocated(song, be32(bends + 4 * line)) : NULL;
        c->bend_at = c->bend_base;
        c->stream_base = stream;
        c->stream = stream;
        c->handle = handle;
    }
    music->single_ptr_bank = NULL;
    fifo_add(music, MUSIC_FIFO_UNPAUSE, handle);
    return handle;
}

/* ---- Stopping, asking and changing ---- */

static int in_classes(const MusicChannel *c, int32_t classes) {
    if (c->fx_bank != NULL) {
        return (classes & MUSIC_EFFECTS_CLASS) != 0;
    }
    return (classes & MUSIC_SONGS_CLASS) != 0;
}

/* The fade of MusStop and MusHandleStop: a channel still paused since its start ends at the next tick. */
static void channel_stop(MusicChannel *c, int32_t speed) {
    if (c->flags & MUSIC_FLAG_PAUSED) {
        c->stop_length = 1;
        c->stop_countdown = 0;
        c->flags &= ~MUSIC_FLAG_PAUSED;
        return;
    }
    c->stop_length = speed != 0 ? (uint32_t)speed : 1;
    c->stop_countdown = speed;
}

/* MusStop (func_8002762C). */
void music_stop(Music *music, int32_t classes, int32_t speed) {
    int i;

    for (i = 0; i < MUSIC_CHANNELS; i++) {
        MusicChannel *c = &music->channel[i];

        if (in_classes(c, classes) && c->stream != NULL && c->stop_countdown == MUSIC_NOT_STOPPING) {
            channel_stop(c, speed);
        }
    }
}

/* MusAsk (func_800276F8). */
int32_t music_ask(const Music *music, int32_t classes) {
    int32_t count = 0;
    int i;

    for (i = 0; i < MUSIC_CHANNELS; i++) {
        const MusicChannel *c = &music->channel[i];

        if (c->stream != NULL && in_classes(c, classes)) {
            count++;
        }
    }
    return count;
}

int music_fading(const Music *music, int32_t classes) {
    int i;

    for (i = 0; i < MUSIC_CHANNELS; i++) {
        const MusicChannel *c = &music->channel[i];

        if (c->stream != NULL && in_classes(c, classes) && c->stop_countdown != MUSIC_NOT_STOPPING) {
            return 1;
        }
    }
    return 0;
}

/* MusHandleStop (func_80027778). */
int32_t music_handle_stop(Music *music, int32_t handle, int32_t speed) {
    int32_t count = 0;
    int i;

    if (handle == 0) {
        return 0;
    }
    for (i = 0; i < MUSIC_CHANNELS; i++) {
        MusicChannel *c = &music->channel[i];

        if (c->handle == handle && c->stop_countdown == MUSIC_NOT_STOPPING) {
            channel_stop(c, speed);
            count++;
        }
    }
    return count;
}

/* MusHandleAsk (func_8002782C). */
int32_t music_handle_ask(const Music *music, int32_t handle) {
    int32_t count = 0;
    int i;

    if (handle == 0) {
        return 0;
    }
    for (i = 0; i < MUSIC_CHANNELS; i++) {
        if (music->channel[i].handle == handle) {
            count++;
        }
    }
    return count;
}

/* MusHandleSetVolume (func_80027884). */
int32_t music_handle_set_volume(Music *music, int32_t handle, int16_t volume) {
    int32_t count = 0;
    int i;

    if (handle == 0) {
        return 0;
    }
    for (i = 0; i < MUSIC_CHANNELS; i++) {
        MusicChannel *c = &music->channel[i];

        if (c->handle == handle) {
            c->volume_scale = volume;
            count++;
        }
    }
    return count;
}

/* MusHandleSetPan (func_800278E4). */
int32_t music_handle_set_pan(Music *music, int32_t handle, int16_t pan) {
    int32_t count = 0;
    int i;

    if (handle == 0) {
        return 0;
    }
    for (i = 0; i < MUSIC_CHANNELS; i++) {
        MusicChannel *c = &music->channel[i];

        if (c->handle == handle) {
            count++;
            c->pan_scale = pan;
            c->last_pan = 0xFF;
        }
    }
    return count;
}

/* MusHandleSetReverb (func_80027A50): heard from each channel's next note. */
int32_t music_handle_set_reverb(Music *music, int32_t handle, int32_t reverb) {
    int32_t count = 0;
    int i;

    if (handle == 0) {
        return 0;
    }
    if (reverb < 0) {
        reverb = 0;
    } else if (reverb >= 0x80) {
        reverb = 0x7F;
    }
    for (i = 0; i < MUSIC_CHANNELS; i++) {
        MusicChannel *c = &music->channel[i];

        if (c->handle == handle) {
            count++;
            c->reverb_base = (uint8_t)reverb;
            c->last_reverb = 0xFF;
        }
    }
    return count;
}

/* MusSetMasterVolume (func_800271E8). */
void music_set_master_volume(Music *music, int32_t classes, uint16_t volume) {
    if (classes & MUSIC_EFFECTS_CLASS) {
        music->master_effects = volume;
    }
    if (classes & MUSIC_SONGS_CLASS) {
        music->master_songs = volume;
    }
}

/* func_80029CC4 (no SDK name): every pan sent goes to the middle (the menus' mono option). */
void music_set_pan_to_middle(Music *music, int32_t pan_to_middle) {
    music->pan_to_middle = pan_to_middle;
}

/* ---- The commands of a stream (the table D_80052E74, 0x80 to 0xAC) ----
 * Each reads its arguments after the command byte and returns where the stream goes on; NULL: it has stopped. */

typedef const uint8_t *(*Command)(Music *music, MusicChannel *c, const uint8_t *p);

/* Fstop (func_80029CD0). */
static const uint8_t *command_stop(Music *music, MusicChannel *c, const uint8_t *p) {
    (void)music;
    (void)p;
    c->volume_at = NULL;
    c->bend_at = NULL;
    c->song = NULL;
    c->fx_bank = NULL;
    c->handle = 0;
    c->pending.table = NULL;
    return NULL;
}

/* Fwave (func_80029CF0). */
static const uint8_t *command_wave(Music *music, MusicChannel *c, const uint8_t *p) {
    (void)music;
    c->wave = read_length(&p);
    return p;
}

/* Fport (func_80029D20): portamento, from the note now playing. */
static const uint8_t *command_portamento(Music *music, MusicChannel *c, const uint8_t *p) {
    (void)music;
    c->glide = *p++;
    if (c->glide != 0) {
        c->glide_at = c->pitch;
    }
    return p;
}

/* Fportoff (func_80029D40). */
static const uint8_t *command_portamento_off(Music *music, MusicChannel *c, const uint8_t *p) {
    (void)music;
    c->glide = 0;
    return p;
}

/* Fdefa (func_80029D4C): an envelope given here. */
static const uint8_t *command_envelope_here(Music *music, MusicChannel *c, const uint8_t *p) {
    (void)music;
    set_envelope(c, p);
    return p + ENVELOPE_SIZE;
}

/* Ftempo (func_80029E74): an effect's own, or every channel that plays the same song (at this channel's scale). */
static const uint8_t *command_tempo(Music *music, MusicChannel *c, const uint8_t *p) {
    int16_t tempo = tempo_of(music, *p++);
    int16_t scaled = (int16_t)((tempo * c->tempo_scale) >> 7);
    int i;

    if (c->fx_bank != NULL) {
        c->tempo = (uint16_t)tempo;
        return p;
    }
    for (i = 0; i < MUSIC_CHANNELS; i++) {
        MusicChannel *other = &music->channel[i];

        if (other->song == c->song) {
            other->unscaled_tempo = tempo;
            other->tempo = (uint16_t)scaled;
        }
    }
    return p;
}

/* Fcutoff (func_80029F6C): release this many ticks after the note starts. */
static const uint8_t *command_cutoff(Music *music, MusicChannel *c, const uint8_t *p) {
    (void)music;
    c->endit = 0;
    c->cutoff = be16(p);
    return p + 2;
}

/* Fendit (func_80029F58): release this many ticks before the note ends. */
static const uint8_t *command_endit(Music *music, MusicChannel *c, const uint8_t *p) {
    (void)music;
    c->cutoff = 0;
    c->endit = *p++;
    return p;
}

/* Fvibup (func_80029F90) and Fvibdown (func_8002A000): delay, ticks a cycle, depth in fiftieths of a semitone. The
 * step is 6.2831852 over the speed, the game's data's number for two pi (D_80055F20). */
static const uint8_t *command_vibrato_up(Music *music, MusicChannel *c, const uint8_t *p) {
    (void)music;
    c->vibrato_delay = *p++;
    c->vibrato_speed = *p++;
    c->vibrato_depth = (float)((float)*p / 50.0);
    c->vibrato_step = (float)(0x1.921FB4D12D84Ap+2 / (float)c->vibrato_speed);
    return p + 1;
}

static const uint8_t *command_vibrato_down(Music *music, MusicChannel *c, const uint8_t *p) {
    double step;
    double depth;

    (void)music;
    c->vibrato_delay = *p++;
    c->vibrato_speed = *p++;
    step = 0x1.921FB4D12D84Ap+2 / (float)c->vibrato_speed;
    depth = -(float)*p / 50.0;
    c->vibrato_step = (float)step;
    c->vibrato_depth = (float)depth;
    return p + 1;
}

/* Fviboff (func_8002A074). */
static const uint8_t *command_vibrato_off(Music *music, MusicChannel *c, const uint8_t *p) {
    (void)music;
    c->vibrato_speed = 0;
    c->vibrato_value = 0.0f;
    return p;
}

/* Flength (func_8002A084): every note this long. */
static const uint8_t *command_length(Music *music, MusicChannel *c, const uint8_t *p) {
    (void)music;
    c->fixed_length = read_length(&p);
    return p;
}

/* Fignore (func_8002A0B4): the next note gives its own length. */
static const uint8_t *command_ignore_length(Music *music, MusicChannel *c, const uint8_t *p) {
    (void)music;
    c->ignore_length = 1;
    return p;
}

/* Ftrans (func_8002A0C4). */
static const uint8_t *command_transpose(Music *music, MusicChannel *c, const uint8_t *p) {
    (void)music;
    c->transpose = *p;
    return p + 1;
}

/* Fignore_trans (func_8002A0D4): transpose no more. */
static const uint8_t *command_ignore_transpose(Music *music, MusicChannel *c, const uint8_t *p) {
    (void)music;
    c->ignore_transpose = 1;
    return p;
}

/* Fdistort (func_8002A0E4): detune, in hundredths of a semitone. */
static const uint8_t *command_detune(Music *music, MusicChannel *c, const uint8_t *p) {
    int8_t hundredths = (int8_t)*p++;
    float detune = (float)((double)(float)hundredths / 100.0);

    (void)music;
    c->offset = (c->offset - c->detune) + detune;
    c->detune = detune;
    return p;
}

/* Fenvelope (func_80026D40): an envelope from the song's table. An effect has none (the N64 would read through a NULL
 * song); the number is passed over. */
static const uint8_t *command_envelope(Music *music, MusicChannel *c, const uint8_t *p) {
    uint16_t number = read_length(&p);

    (void)music;
    if (c->song != NULL) {
        set_envelope(c, relocated(c->song, be32(c->song + SONG_ENVELOPES)) + ENVELOPE_SIZE * number);
    }
    return p;
}

/* Fenvoff (func_8002A13C), Fenvon (func_8002A14C): whether notes start the envelope again. */
static const uint8_t *command_envelope_off(Music *music, MusicChannel *c, const uint8_t *p) {
    (void)music;
    c->env_off = 1;
    return p;
}

static const uint8_t *command_envelope_on(Music *music, MusicChannel *c, const uint8_t *p) {
    (void)music;
    c->env_off = 0;
    return p;
}

/* Ftroff (func_8002A158), Ftron (func_8002A168): whether notes start their wave again (tied notes). */
static const uint8_t *command_retrigger_off(Music *music, MusicChannel *c, const uint8_t *p) {
    (void)music;
    c->retrigger_off = 1;
    return p;
}

static const uint8_t *command_retrigger_on(Music *music, MusicChannel *c, const uint8_t *p) {
    (void)music;
    c->retrigger_off = 0;
    return p;
}

/* Ffor (func_8002A174): a loop, this many times (0xFF for ever). The N64 keeps no more than four. */
static const uint8_t *command_for(Music *music, MusicChannel *c, const uint8_t *p) {
    MusicLoop *loop;

    (void)music;
    if (c->loops >= MUSIC_LOOPS) {
        return p + 1;
    }
    loop = &c->loop[c->loops];
    loop->count = *p++;
    loop->stream = p;
    loop->volume_at = c->volume_at;
    loop->bend_at = c->bend_at;
    loop->volume = c->volume;
    loop->bend_value = c->bend_value;
    loop->volume_hold = c->volume_hold;
    loop->bend_hold = c->bend_hold;
    c->loops++;
    return p;
}

/* Fnext (func_80026E8C): round the loop again, or on past it; either way everything is sent again, the pan goes to
 * the middle and the bend range to its start. */
static const uint8_t *command_next(Music *music, MusicChannel *c, const uint8_t *p) {
    int depth = c->loops - 1;

    (void)music;
    if (depth >= 0) {
        MusicLoop *loop = &c->loop[depth];

        if (loop->count != 0xFF) {
            loop->count--;
            if (loop->count == 0) {
                c->loops = (uint8_t)depth;
                depth = -1;
            }
        }
        if (depth >= 0) {
            p = loop->stream;
            c->volume_at = loop->volume_at;
            c->bend_at = loop->bend_at;
            c->volume = loop->volume;
            c->bend_value = loop->bend_value;
            c->volume_hold = loop->volume_hold;
            c->bend_hold = loop->bend_hold;
            c->bend = c->bend_value * c->bend_range;
        }
    }
    c->last_volume = 0xFFFF;
    c->last_reverb = 0xFF;
    c->last_pan = 0xFF;
    c->pan = 0x40;
    c->last_pitch = NO_PITCH;
    c->bend_range = 0.03125f;
    return p;
}

/* Fwobble (func_8002A1E0): semitones, ticks on, ticks off. Fwobbleoff (func_8002A208). */
static const uint8_t *command_wobble(Music *music, MusicChannel *c, const uint8_t *p) {
    (void)music;
    c->wobble_depth = *p++;
    c->wobble_on = *p++;
    c->wobble_off = *p++;
    return p;
}

static const uint8_t *command_wobble_off(Music *music, MusicChannel *c, const uint8_t *p) {
    (void)music;
    c->wobble_on = 0;
    return p;
}

/* Fvelon (func_8002A214), Fveloff (func_8002A224): whether each note carries a velocity. Fvelocity (func_8002A230):
 * every note this velocity. */
static const uint8_t *command_velocity_on(Music *music, MusicChannel *c, const uint8_t *p) {
    (void)music;
    c->velocity_on = 1;
    return p;
}

static const uint8_t *command_velocity_off(Music *music, MusicChannel *c, const uint8_t *p) {
    (void)music;
    c->velocity_on = 0;
    return p;
}

static const uint8_t *command_velocity(Music *music, MusicChannel *c, const uint8_t *p) {
    (void)music;
    c->velocity_on = 0;
    c->default_velocity = *p;
    return p + 1;
}

/* Fpan (func_8002A244): 0 to 255. */
static const uint8_t *command_pan(Music *music, MusicChannel *c, const uint8_t *p) {
    (void)music;
    c->last_pan = 0xFF;
    c->pan = *p >> 1;
    return p + 1;
}

/* Fstereo (func_8002A260): not used by this release. Fprint (func_8002A2BC): for the composer's tools. */
static const uint8_t *command_stereo(Music *music, MusicChannel *c, const uint8_t *p) {
    (void)music;
    (void)c;
    return p + 2;
}

static const uint8_t *command_print(Music *music, MusicChannel *c, const uint8_t *p) {
    (void)music;
    (void)c;
    return p + 1;
}

/* Fdrums (func_8002A268): a map from the song's drum table. Fdrumsoff (func_8002A2B0). */
static const uint8_t *command_drums(Music *music, MusicChannel *c, const uint8_t *p) {
    uint16_t number = read_length(&p);

    (void)music;
    if (c->song != NULL) {
        c->drums = relocated(c->song, be32(c->song + SONG_DRUMS)) + DRUM_SIZE * number;
    }
    return p;
}

static const uint8_t *command_drums_off(Music *music, MusicChannel *c, const uint8_t *p) {
    (void)music;
    c->drums = NULL;
    return p;
}

/* Fgoto (func_8002A2C4): to these offsets of the stream, the volume stream and the bend stream. */
static const uint8_t *command_goto(Music *music, MusicChannel *c, const uint8_t *p) {
    uint16_t to_stream = be16(p);
    uint16_t to_volume = be16(p + 2);
    uint16_t to_bend = be16(p + 4);

    (void)music;
    c->volume_hold = 1;
    c->volume_at = c->volume_base != NULL ? c->volume_base + to_volume : NULL;
    c->bend_hold = 1;
    c->bend_at = c->bend_base != NULL ? c->bend_base + to_bend : NULL;
    return c->stream_base + to_stream;
}

/* Freverb (func_8002A334): from the next note. */
static const uint8_t *command_reverb(Music *music, MusicChannel *c, const uint8_t *p) {
    (void)music;
    c->reverb = *p;
    return p + 1;
}

/* FrandNote (func_8002A344), FrandVolume (func_8002A394), FrandPan (func_8002A3E4): range, base. */
static const uint8_t *command_random_transpose(Music *music, MusicChannel *c, const uint8_t *p) {
    int8_t value = (int8_t)random_value(music, *p++);

    c->transpose = (uint8_t)(value + *p++);
    return p;
}

static const uint8_t *command_random_volume(Music *music, MusicChannel *c, const uint8_t *p) {
    int8_t value = (int8_t)random_value(music, *p++);

    c->volume = (uint8_t)(value + *p++);
    return p;
}

static const uint8_t *command_random_pan(Music *music, MusicChannel *c, const uint8_t *p) {
    int8_t value = (int8_t)random_value(music, *p++);

    c->pan = (uint8_t)(value + *p++);
    return p;
}

/* Fvolume (func_8002A434). */
static const uint8_t *command_volume(Music *music, MusicChannel *c, const uint8_t *p) {
    (void)music;
    c->volume = *p;
    return p + 1;
}

/* Fstartfx (func_8002A444): another effect of the same bank, at the handle's volume and pan, which answers to this
 * channel's handle and plays on its ptr bank. Meanwhile this channel's priority is one higher, so the new effect,
 * started at that priority, cannot take it. */
static const uint8_t *command_start_effect(Music *music, MusicChannel *c, const uint8_t *p) {
    uint16_t number = read_length(&p);
    int32_t handle;
    int i;

    if (c->fx_bank == NULL) {
        return p; /* a song's stream: the N64 would read through a NULL bank */
    }
    c->priority++;
    handle = effect_start_free(music, c->fx_bank, number, c->volume_scale, c->pan_scale, c->priority);
    c->priority--;
    if (handle != 0) {
        for (i = 0; i < MUSIC_CHANNELS; i++) {
            MusicChannel *other = &music->channel[i];

            if (other->handle == handle) {
                other->handle = c->handle;
                other->ptr_bank = c->ptr_bank;
            }
        }
    }
    return p;
}

/* Fbendrange (func_8002A514): in 64ths of a semitone a unit of bend. */
static const uint8_t *command_bend_range(Music *music, MusicChannel *c, const uint8_t *p) {
    (void)music;
    c->bend_range = (float)((float)*p * 0.015625);
    c->bend = c->bend_value * c->bend_range;
    return p + 1;
}

/* Fsweep (func_8002A550): the pan sweep's speed. */
static const uint8_t *command_sweep(Music *music, MusicChannel *c, const uint8_t *p) {
    (void)music;
    c->sweep_speed = *p;
    return p + 1;
}

/* Fchangefx (func_8002A560): changes the reverb only after MusSetSongFxChange(1), which the game never calls. */
static const uint8_t *command_change_fx(Music *music, MusicChannel *c, const uint8_t *p) {
    (void)music;
    (void)c;
    return p + 1;
}

/* Fmarker (func_8002A5A4): a marker for MusStartSongFromMarker, and for MusSetMarkerCallback's function, which the
 * game never sets. */
static const uint8_t *command_marker(Music *music, MusicChannel *c, const uint8_t *p) {
    (void)music;
    (void)c;
    p++;
    read_length(&p);
    return p;
}

/* Flength0 (func_8002A614): each note gives its own length again. */
static const uint8_t *command_length_off(Music *music, MusicChannel *c, const uint8_t *p) {
    (void)music;
    c->fixed_length = 0;
    return p;
}

static const Command g_commands[] = {
    command_stop,           command_wave,          command_portamento,       command_portamento_off,
    command_envelope_here,  command_tempo,         command_cutoff,           command_endit,
    command_vibrato_up,     command_vibrato_down,  command_vibrato_off,      command_length,
    command_ignore_length,  command_transpose,     command_ignore_transpose, command_detune,
    command_envelope,       command_envelope_off,  command_envelope_on,      command_retrigger_off,
    command_retrigger_on,   command_for,           command_next,             command_wobble,
    command_wobble_off,     command_velocity_on,   command_velocity_off,     command_velocity,
    command_pan,            command_stereo,        command_drums,            command_drums_off,
    command_print,          command_goto,          command_reverb,           command_random_transpose,
    command_random_volume,  command_random_pan,    command_volume,           command_start_effect,
    command_bend_range,     command_sweep,         command_change_fx,        command_marker,
    command_length_off,
};

#define COMMAND_COUNT (sizeof(g_commands) / sizeof(g_commands[0]))

/* ---- Notes ---- */

/* __MusIntInitEnvelope (func_80028AFC): the release comes `cutoff` ticks after the note's start, or `endit` before its
 * end; never for an endless note. */
static void start_envelope(MusicChannel *c) {
    if (c->length != MUSIC_ENDLESS) {
        if (c->cutoff != 0) {
            c->release_at = c->note_start + ((uint32_t)c->cutoff << 8);
        } else {
            c->release_at = c->next_note - ((uint32_t)c->endit << 8);
        }
    } else {
        c->release_at = c->note_start + 0x7FFFFFFFu;
    }
    c->env_phase = 1;
    c->env_level = c->env_start;
    c->env_countdown = c->env_speed;
}

/* __MusIntInitSweep (func_80028D48). */
static void start_sweep(MusicChannel *c) {
    c->sweep_fraction = 0;
    c->sweep_clock = c->note_start;
    c->sweep_down = c->pan & 0x40;
}

static uint16_t note_length(MusicChannel *c) {
    if (c->fixed_length == 0) {
        return read_length(&c->stream);
    }
    if (c->ignore_length == 0) {
        return c->fixed_length;
    }
    c->ignore_length = 0;
    return read_length(&c->stream);
}

/* A drum's wave, pan, envelope and note (6 bytes: wave, envelope number, pan, note). */
static uint8_t play_drum(MusicChannel *c, uint8_t note) {
    const uint8_t *drum = c->drums + DRUM_SIZE * note;
    const uint8_t *envelope = relocated(c->song, be32(c->song + SONG_ENVELOPES)) + ENVELOPE_SIZE * be16(drum + 2);

    c->wave = be16(drum);
    c->pan = drum[4] >> 1;
    set_envelope(c, envelope);
    return drum[5];
}

/* __MusIntGetNewNote (func_800282C0): runs the commands up to the next note and starts it. */
static void read_note(Music *music, int index) {
    MusicChannel *c = &music->channel[index];
    const uint8_t *p = c->stream;
    int32_t note;

    while (p != NULL && *p >= 0x80) {
        uint8_t op = *p & 0x7F;

        if (op >= COMMAND_COUNT) {
            p = NULL; /* not a command of this release: the stream stops (the N64 would jump through its table) */
            break;
        }
        p = g_commands[op](music, c, p + 1);
    }
    c->stream = p;
    if (p == NULL) {
        if (c->sounding) {
            c->sounding = 0;
            voice_set_volume(music, index, 0);
            voice_stop(music, index);
        }
        return;
    }
    c->glide_from = c->glide_at;
    note = *c->stream++;
    if (c->velocity_on) {
        uint8_t velocity = *c->stream++;

        if (velocity >= 0x80) {
            velocity &= 0x7F;
            c->velocity_on = 0;
            c->default_velocity = velocity;
        }
        if (note != REST) {
            c->velocity = velocity;
        }
    } else {
        c->velocity = c->default_velocity;
    }
    c->length = note_length(c);
    c->note_start = c->next_note;
    c->next_note += (uint32_t)c->length << 8;
    c->ticks = 0;
    c->wobble_value = 0;
    c->wobble_count = c->wobble_off;
    if (c->song != NULL && c->drums == NULL &&
        be16(relocated(c->song, be32(c->song + SONG_WAVES)) + 2 * c->wave) == NO_WAVE) {
        note = REST;
    }
    if (note == REST) {
        /* A rest lets the note before it go into its release. */
        if (c->env_phase < 4) {
            c->env_phase = 4;
            c->env_countdown = 1;
            c->release_at = c->now;
            c->release_level = c->env_level;
        }
        return;
    }
    if (c->drums != NULL) {
        note = play_drum(c, (uint8_t)note);
    }
    if (c->env_off == 0) {
        start_envelope(c);
    }
    if (c->sweep_speed != 0) {
        start_sweep(c);
    }
    if (c->ptr_bank == NULL || wave_index(c) >= c->ptr_bank->wave_count) {
        return; /* no such wave: the N64 would read past its tables */
    }
    {
        uint32_t index_in_bank = wave_index(c);
        float pitch;
        int8_t transpose;

        if (c->retrigger_off == 0) {
            c->pending = wave_of(c->ptr_bank, index_in_bank);
            if (c->sounding && c->last_volume != 0) {
                /* The voice is heard: it fades out over this tick and the new wave starts at the next. */
                c->last_volume = 0;
                voice_set_volume(music, index, 0);
            } else {
                flush_pending(music, index);
            }
        }
        pitch = (float)note + c->ptr_bank->tune[index_in_bank];
        transpose = (int8_t)(uint8_t)(c->transpose * (1 - c->ignore_transpose));
        c->pitch = pitch + (float)transpose;
    }
    if (c->reverb != c->last_reverb) {
        c->last_reverb = c->reverb;
        voice_set_fxmix(music, index, (uint8_t)(c->reverb_base + (((0x80 - c->reverb_base) * c->last_reverb) >> 7)));
    }
}

/* ---- What changes each tick ---- */

/* __MusIntProcessContinuousVolume (func_80028ED8) and __MusIntProcessContinuousPitchBend (func_80028F9C): a value
 * below 0x80 lasts a tick; 0x80 and up is a value (its low 7 bits) followed by a length, and lasts the length plus 2
 * ticks. */
static uint8_t stream_item(const uint8_t **p, uint16_t *hold) {
    uint8_t value = *(*p)++;
    uint8_t length;

    if (value < 0x80) {
        *hold = 1;
        return value;
    }
    length = *(*p)++;
    if (length < 0x80) {
        *hold = (uint16_t)(length + 2);
    } else {
        *hold = (uint16_t)(((length & 0x7F) << 8) + 2 + *(*p)++);
    }
    return value & 0x7F;
}

static void volume_stream(MusicChannel *c) {
    do {
        c->volume_clock += TICK;
        c->volume_hold--;
        if (c->volume_hold == 0) {
            c->volume = stream_item(&c->volume_at, &c->volume_hold);
        }
    } while ((int32_t)(c->volume_clock - c->now) < 0);
}

static void bend_stream(MusicChannel *c) {
    do {
        c->bend_clock += TICK;
        c->bend_hold--;
        if (c->bend_hold == 0) {
            uint8_t value = stream_item(&c->bend_at, &c->bend_hold);

            c->bend_value = (float)((float)value - 64.0);
            c->bend = c->bend_value * c->bend_range;
        }
    } while ((int32_t)(c->bend_clock - c->now) < 0);
}

/* __MusIntProcessEnvelope (func_80028B6C): the level by how many of the envelope's steps the note has gone through;
 * this release works it out at every tick. */
static void envelope(MusicChannel *c) {
    uint32_t steps;
    int32_t decay_steps;

    if ((int32_t)(c->release_at - c->now) < 0 && c->env_phase < 4) {
        c->env_phase = 4;
        c->env_countdown = 1;
        c->release_level = c->env_level;
    }
    c->env_countdown = c->env_speed;
    switch (c->env_phase) {
    case 1:
        steps = (((c->now - c->note_start) >> 8) * c->env_factor) >> 10;
        if ((int32_t)steps < c->env_attack) {
            c->env_level = (uint8_t)(c->env_start + (int32_t)(c->attack_step * (float)(int32_t)steps));
        } else {
            c->env_phase++;
            c->env_level = c->env_peak;
        }
        break;
    case 2:
        decay_steps = (int32_t)(((((c->now - c->note_start) >> 8) * c->env_factor) >> 10) - c->env_attack);
        if (decay_steps < c->env_decay) {
            c->env_level = (uint8_t)(c->env_peak + (int32_t)(c->decay_step * (float)decay_steps));
        } else {
            c->env_phase++;
            c->env_level = c->env_sustain;
        }
        break;
    case 4:
        steps = (((c->now - c->release_at) >> 8) * c->env_factor) >> 10;
        if ((int32_t)steps < c->env_release) {
            c->env_level = (uint8_t)(c->release_level -
                                     (int32_t)(c->release_step * (float)(int32_t)steps * (float)c->release_level));
        } else {
            c->env_phase++;
            c->env_level = 0;
        }
        break;
    default:
        break;
    }
}

/* __MusIntProcessSweep (func_80028D64): the pan moves speed / 64 a tick, back and forth between 0 and 127. */
static void sweep(MusicChannel *c) {
    do {
        uint32_t fraction = (uint32_t)c->sweep_fraction + c->sweep_speed;

        c->sweep_clock += TICK;
        if (fraction < 0x40) {
            c->sweep_fraction = (uint8_t)fraction;
        } else {
            uint8_t move = (uint8_t)(fraction >> 6);

            c->sweep_fraction = (uint8_t)(fraction & 0x3F);
            if (c->sweep_down == 0) {
                c->pan = (uint8_t)(c->pan + move);
                if (c->pan >= 0x80) {
                    c->pan = 0x7F;
                    c->sweep_down = 1;
                }
            } else {
                c->pan = (uint8_t)(c->pan - move);
                if (c->pan >= 0x80 || c->pan == 0) {
                    c->pan = 0;
                    c->sweep_down = 0;
                }
            }
        }
    } while ((int32_t)(c->sweep_clock - c->now) < 0);
}

/* __MusIntProcessWobble (func_80028E1C): the pitch jumps by its depth for `on` ticks, then back for `off` ticks. */
static float wobble(MusicChannel *c) {
    c->wobble_count--;
    if (c->wobble_count == 0) {
        if (c->wobble_value == 0) {
            c->wobble_value = (int8_t)c->wobble_depth;
            c->wobble_count = c->wobble_on;
        } else {
            c->wobble_value = 0;
            c->wobble_count = c->wobble_off;
        }
    }
    return (float)c->wobble_value;
}

/* __MusIntProcessVibrato (func_80028E74): a sine of the ticks since the note started, after its delay. */
static float vibrato(MusicChannel *c) {
    int32_t ticks = (int32_t)c->ticks - c->vibrato_delay;
    float value;

    if (ticks <= 0) {
        return 0.0f;
    }
    value = libultra_sinf((float)ticks * c->vibrato_step) * c->vibrato_depth;
    c->vibrato_value = value;
    return value;
}

/* __MusIntSetPitch (func_800289F0): the note (sliding when there is portamento), plus this tick's offset and the bend,
 * sent as a ratio when it has changed. Above twice the wave's own rate the note goes silent. */
static void send_pitch(Music *music, int index, float offset) {
    MusicChannel *c = &music->channel[index];
    float pitch = c->pitch;
    float ratio;

    if (c->glide != 0) {
        if (c->glide >= c->ticks) {
            pitch = c->glide_from + (pitch - c->glide_from) / (float)c->glide * (float)c->ticks;
        }
        c->glide_at = pitch;
    }
    pitch += offset + c->bend;
    if (pitch == c->last_pitch) {
        return;
    }
    c->last_pitch = pitch;
    ratio = music_power_of_2((float)(pitch * 0x1.5555555555555p-4));
    if (ratio > 2.0) {
        ratio = 2.0f;
        c->velocity = 0;
    }
    voice_set_pitch(music, index, ratio);
}

/* __MusIntSetVolumeAndPan (func_80028888): the channel's volume, times the envelope's level, the velocity and the
 * handle's scale, under the songs' or the effects' master volume and any fade; then the pan. Each is sent when it has
 * changed. */
static void send_volume_and_pan(Music *music, int index) {
    MusicChannel *c = &music->channel[index];
    uint32_t volume = (uint32_t)(c->volume * c->env_level * c->velocity * c->volume_scale) >> 13;
    uint32_t master = c->fx_bank == NULL ? music->master_songs : music->master_effects;
    uint32_t pan;

    if (volume > 0x7FFF) {
        volume = 0x7FFF;
    }
    volume = (volume * master) >> 15;
    if (c->stop_countdown != MUSIC_NOT_STOPPING) {
        volume = (volume * (uint32_t)c->stop_countdown) / c->stop_length;
    }
    if (volume != c->last_volume) {
        c->last_volume = (uint16_t)volume;
        voice_set_volume(music, index, (int16_t)volume);
    }
    pan = (uint32_t)((c->pan * c->pan_scale) >> 7) & 0x7F;
    if (pan != c->last_pan) {
        c->last_pan = (uint8_t)pan;
        if (music->pan_to_middle != 0) {
            pan = 0x40;
        }
        voice_set_pan(music, index, (uint8_t)pan);
    }
}

/* The channel ends: what __MusIntMain does when a fade's countdown runs out. */
static void channel_end(Music *music, int index) {
    MusicChannel *c = &music->channel[index];

    c->volume_at = NULL;
    c->bend_at = NULL;
    c->song = NULL;
    c->fx_bank = NULL;
    c->handle = 0;
    c->pending.table = NULL;
    c->stream = NULL;
    if (c->sounding) {
        c->sounding = 0;
        voice_stop(music, index);
    }
}

/* __MusIntFifoProcessCommand (func_80027EB8) through __MusIntHandleSetFlag (func_80029C70). */
static void fifo_run(Music *music) {
    while (music->fifo_read != music->fifo_write) {
        uint8_t command = music->fifo[music->fifo_read].command;
        int32_t handle = music->fifo[music->fifo_read].value;
        int i;

        for (i = 0; i < MUSIC_CHANNELS && command != MUSIC_FIFO_FX_TYPE; i++) {
            MusicChannel *c = &music->channel[i];

            if (c->handle == handle) {
                c->flags &= ~MUSIC_FLAG_PAUSED;
                if (command == MUSIC_FIFO_PAUSE) {
                    c->flags |= MUSIC_FLAG_PAUSED;
                }
            }
        }
        music->fifo_read = (music->fifo_read + 1) % MUSIC_FIFO;
    }
}

/* __MusIntMain (func_80027FD0). */
int32_t music_frame(Music *music) {
    int i;

    fifo_run(music);
    for (i = 0; i < MUSIC_CHANNELS; i++) {
        MusicChannel *c = &music->channel[i];

        if (c->stream == NULL || (c->flags & MUSIC_FLAG_PAUSED)) {
            continue;
        }
        if (c->pending.table != NULL) {
            flush_pending(music, i);
        }
        c->now += c->tempo;
        if (c->length != MUSIC_ENDLESS) {
            while ((int32_t)(c->next_note - c->now) < 0 && c->stream != NULL) {
                read_note(music, i);
            }
            if (c->stream == NULL) {
                continue;
            }
        }
        if (c->volume_at != NULL && (int32_t)(c->volume_clock - c->now) < 0) {
            volume_stream(c);
        }
        if (c->bend_at != NULL && (int32_t)(c->bend_clock - c->now) < 0) {
            bend_stream(c);
        }
        if (c->stop_countdown != MUSIC_NOT_STOPPING) {
            c->stop_countdown--;
            if (c->stop_countdown == MUSIC_NOT_STOPPING) {
                channel_end(music, i);
            }
        }
        if (c->sounding) {
            float offset;

            if (c->env_phase != 0) {
                envelope(c);
            }
            if (c->sweep_speed != 0 && (int32_t)(c->sweep_clock - c->now) < 0) {
                sweep(c);
            }
            offset = c->offset;
            if (c->vibrato_speed != 0) {
                offset += vibrato(c);
            }
            if (c->wobble_on != 0) {
                offset += wobble(c);
            }
            if (c->pending.table == NULL) {
                send_pitch(music, i, offset);
                send_volume_and_pan(music, i);
            }
        }
        c->ticks = (uint16_t)((c->now - c->note_start) >> 8);
    }
    return music->period_us;
}

/* MusInitialize's part (func_80026F60). */
void music_initialize(Music *music, int32_t retrace_rate) {
    int i;

    memset(music, 0, sizeof(*music));
    music->retrace_rate = retrace_rate;
    music->period_us = 1000000 / retrace_rate;
    music->master_effects = 0x7FFF;
    music->master_songs = 0x7FFF;
    music->next_handle = 1;
    music->random_seed = 0x12345678u;
    for (i = 0; i < MUSIC_CHANNELS; i++) {
        channel_reset(music, &music->channel[i]);
    }
    music->started = 1;
}

void music_set_voices(Music *music, const MusicVoices *voices) {
    if (voices != NULL) {
        music->voices = *voices;
    } else {
        memset(&music->voices, 0, sizeof(music->voices));
    }
}

void music_forget(Music *music) {
    MusicVoices voices = music->voices;

    memset(music, 0, sizeof(*music));
    music->voices = voices;
}
