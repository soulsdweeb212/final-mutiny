/* The synthesizer: the port's own n_audio, the N64 audio library that No Mercy's music library (libmus) plays its
 * voices with, and the RSP audio microcode's work, on the CPU (src/audio/synth.c). C and C++.
 *
 * It plays SYNTH_VOICES voices: each streams one sample of a bank (src/audio/sound_bank.h) from the ROM, decoding it a
 * frame at a time and going round its loop, at a pitch (read between the samples with the microcode's four-point
 * filter), with a volume that ramps to new values, a pan and a reverb send. The voices are summed into a dry pair of
 * channels and a wet pair; the wet pair goes through the reverb, whose output joins the dry. It makes stereo 16-bit
 * sound in sub-frames of SYNTH_SUBFRAME samples, as n_audio does.
 *
 * How time goes, as on the N64:
 * - The player (libmus) runs in ticks, one every 480 samples (its period, 16666 microseconds). The voice calls it
 *   makes in a tick are n_audio's updates: each is queued, stamped with the tick's time, and taken by the voice's
 *   envelope mixer (n_alEnvmixerPull) in the sub-frame it falls in (rounded to the nearest sub-frame boundary).
 * - The sound is made in audio frames of 368, 552 or 736 samples (libmus's audio thread, func_8002B5B8, picks the
 *   length at each retrace by how much the audio interface still has to play, func_8002B924). At the start of a frame
 *   the N64 runs every tick that falls inside it, so a frame's updates are all queued before its first sub-frame, and
 *   no update of a later tick is: which sub-frame takes an update depends on that (a start that falls on a sub-frame's
 *   far half silences the voice for that sub-frame, as n_alEnvmixerPull does).
 * - On the PC the player ticks once a retrace (src/game_sdk.c), between synth_tick_begin and synth_tick_end. After each
 *   tick the synthesizer runs one retrace of libmus's audio thread (a frame or none) and mixes every frame whose ticks
 *   have all run, and hands the sound to its output.
 *
 * Everything here runs on the thread that has the game's turn; nothing is shared with another.
 *
 * Adapted in part from Turnbuckle Dive's src/audio/synth.h (MIT, Copyright (c) 2026 soulsdweeb212). */
#ifndef FM_SYNTH_H
#define FM_SYNTH_H

#include <stddef.h>
#include <stdint.h>

#include "audio/sound_bank.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SYNTH_RATE 28800        /* the output rate the game asks for (func_80003420's configuration, 0x7080) */
#define SYNTH_OUTPUT_RATE 28806 /* what osAiSetFrequency(28800) gives back on an NTSC console: n_audio's times use it */
#define SYNTH_VOICES 24         /* MusInitialize's channels (0x18): libmus allocates all 24 n_audio voices at start */
#define SYNTH_SUBFRAME 184      /* samples a sub-frame, n_audio's */
#define SYNTH_UPDATES 256       /* n_audio's pool of updates (the configuration's syn_updates, 0x100) */
#define SYNTH_MAX_PITCH 1.99996 /* n_alResamplePull's limit */
#define SYNTH_REVERB_SECTIONS 8
#define SYNTH_EQPOWER_BEFORE 128 /* n_eqpower is read with pan and 127 - pan; the window around it (synth.c) */
#define SYNTH_EQPOWER_WINDOW (SYNTH_EQPOWER_BEFORE + 256)
/* The audio frames of libmus's audio thread (func_8002B880 with 28806 Hz, 60 retraces, 10%): */
#define SYNTH_FRAME_NORMAL 552 /* the frame it makes most of the time */
#define SYNTH_FRAME_SHORT 368  /* when the audio interface has more than SYNTH_AI_PLENTY samples left */
#define SYNTH_FRAME_LONG 736   /* when it has fewer than SYNTH_AI_LOW */
#define SYNTH_AI_LOW 55        /* 552 x 10 / 100 */
#define SYNTH_AI_PLENTY (SYNTH_AI_LOW + SYNTH_SUBFRAME)
/* Samples the audio interface plays at each retrace, in the port's model of it: the device's rate over 60 retraces a
 * second, so that the port makes what the device plays. */
#define SYNTH_RETRACE_SAMPLES (SYNTH_RATE / 60.0)

/* The reverb, as libmus's effect tables describe one (the big room, the game's, and five more: src/audio/sound.c reads
 * them from the ROM). One delay line of `length` samples, into which the wet sound is written, and sections that each
 * read it at two places (taps), `input` and `output` samples back:
 * - the output tap's block gains the input tap's times ffcoef (feed-forward);
 * - the input tap's block gains the output tap's times fbcoef (feedback), and is written back;
 * - when lowpass is not 0, the output tap's block goes through a one-pole low-pass filter (lowpass is the pole);
 * - the output tap's block is written back, and joins the reverb's output times gain.
 * The coefficients have 15 fractional bits (32767 is 1). Sections that sway their output tap (chorus_rate not 0: the
 * chorus and flange tables) are not run: the game never asks for them. */
typedef struct {
    uint32_t input;
    uint32_t output;
    int16_t fbcoef;
    int16_t ffcoef;
    int16_t gain;
    int32_t chorus_rate;
    int32_t chorus_depth;
    int16_t lowpass;
} SynthReverbSection;

typedef struct {
    uint32_t length; /* 0: no reverb */
    int sections;
    SynthReverbSection section[SYNTH_REVERB_SECTIONS];
} SynthReverb;

/* n_audio's update types (its AL_FILTER_* numbers, the ALParam's +0x8). */
typedef enum {
    SYNTH_UPDATE_PITCH = 7,
    SYNTH_UPDATE_VOLUME = 11,
    SYNTH_UPDATE_PAN = 12,
    SYNTH_UPDATE_START = 14,
    SYNTH_UPDATE_STOP = 15,
    SYNTH_UPDATE_FXMIX = 16
} SynthUpdateType;

/* One update, n_audio's ALParam. */
typedef struct SynthUpdate {
    struct SynthUpdate *next;
    int64_t time;          /* +0x4: the tick's time, in samples (n_audio's paramSamples) */
    int64_t due;           /* when the tick was due: the frame that holds it queues the update */
    SynthUpdateType type;  /* +0x8 */
    int32_t value;         /* +0xC: the volume, pan or send */
    float pitch;           /* +0xC for SYNTH_UPDATE_PITCH */
    int32_t ramp_samples;  /* +0x10: a volume's ramp, _n_timeToSamples of its time */
    const SoundWave *wave; /* +0xC for SYNTH_UPDATE_START */
    int voice;
} SynthUpdate;

/* What a voice was told, for a trace (S2's comparison with the original): the wave for a start; the volume and its ramp
 * in microseconds; the pitch; the pan or the send in `value`. Called as each update is queued. */
typedef enum { SYNTH_TRACE_START, SYNTH_TRACE_STOP, SYNTH_TRACE_VOLUME, SYNTH_TRACE_PITCH, SYNTH_TRACE_PAN, SYNTH_TRACE_FXMIX } SynthTraceOp;
typedef void (*SynthTrace)(void *context, int voice, SynthTraceOp op, const SoundWave *wave, int32_t value,
                           int32_t ramp_us, float pitch);

/* Where the sound goes: `frames` stereo samples (left, right), at each sub-frame. */
typedef void (*SynthOutput)(void *context, const int16_t *samples, int frames);

/* One voice: n_audio's physical voice (its decoder, resampler and envelope mixer, which n_audio keeps in one record;
 * the N64 offsets are the record's) and the state the microcode keeps for it between sub-frames. */
typedef struct {
    /* The updates queued for it (the envelope mixer's list, +0x7C and +0x80). */
    SynthUpdate *updates;
    SynthUpdate *updates_tail;

    /* The decoder (n_alAdpcmPull's load filter). */
    const SoundWave *wave;   /* NULL: none loaded */
    int started;             /* a start since the last stop: a start without a stop is reported once */
    uint32_t position;       /* the next sample to read */
    uint32_t loops_left;     /* how many more times the loop is gone round (SOUND_LOOP_FOREVER: for ever) */
    uint32_t frame_number;   /* the frame decoded last, and its 16 samples */
    int16_t frame[16];
    int16_t decoder_state[16];
    int ended;               /* the sample has played out and only zeros follow */

    /* The resampler (n_alResamplePull) and the microcode's resample state: the last four samples read (zeros at a
     * reset), how far the output is between the second and third (16 fractional bits) and the step. */
    float pitch;             /* +0x44 */
    int16_t history[4];
    uint32_t fraction;

    /* The envelope mixer (n_alEnvmixerPull and _n_pullSubFrame). Levels have 15 fractional bits. */
    int16_t pan;                  /* +0x58 */
    int16_t level;                /* +0x5A the volume squared */
    int16_t left_from;            /* +0x5C where the left level's ramp starts */
    int16_t right_from;           /* +0x5E */
    int16_t dry_gain;             /* +0x60 n_eqpower[send] */
    int16_t wet_gain;             /* +0x62 n_eqpower[127 - send] */
    uint16_t left_rate_fraction;  /* +0x64 the ramp's step every 8 samples, 16 fractional bits */
    int16_t left_rate_whole;      /* +0x66 */
    int16_t left_target;          /* +0x68 */
    uint16_t right_rate_fraction; /* +0x6A */
    int16_t right_rate_whole;     /* +0x6C */
    int16_t right_target;         /* +0x6E */
    int32_t ramp_elapsed;         /* +0x70 samples mixed since the ramp started */
    int32_t ramp_length;          /* +0x74 */
    int ramp_restart;             /* +0x78 the next sub-frame starts a new ramp */
    int moving;                   /* +0x84 the voice is mixed */
    /* The microcode's envelope state (A_INIT sets it, A_CONTINUE goes on from it): each side's level being heard, its
     * step every sample (the ramp's rate over 8) and the level it stops at, all with 16 fractional bits. A step becomes
     * 0 once its level is reached. */
    int32_t heard_left;
    int32_t heard_right;
    int32_t heard_step_left;
    int32_t heard_step_right;
    int32_t heard_end_left;
    int32_t heard_end_right;
} SynthVoice;

typedef struct {
    const uint8_t *rom;
    size_t rom_size;
    /* n_eqpower, the gains for a pan or a send ([0] is 1, [127] is 0), with SYNTH_EQPOWER_BEFORE entries of the main
     * program's data before it and 128 after, which a pan past 127 reads on the N64. eqpower(i) is eqpower_window[i +
     * SYNTH_EQPOWER_BEFORE]. */
    int16_t eqpower_window[SYNTH_EQPOWER_WINDOW];
    /* The resampler's filter, the audio microcode's: for each of 64 places between two samples, the weights (15
     * fractional bits) of the sample before, the two either side and the one after. */
    int16_t resample[64][4];
    SynthVoice voice[SYNTH_VOICES];

    /* The reverb's delay line and where the next sub-frame is written in it, and the low-pass filters' last values. */
    SynthReverb reverb;
    int16_t *line;
    uint32_t line_capacity;
    uint32_t line_at;
    float lowpass_last[SYNTH_REVERB_SECTIONS];

    /* n_audio's pool of updates, and the updates of ticks whose frame has not started. */
    SynthUpdate pool[SYNTH_UPDATES];
    SynthUpdate *free_updates;
    SynthUpdate *pending;
    SynthUpdate *pending_tail;
    uint32_t updates_lost;

    /* Time, in samples from the start: the start of the next sub-frame to mix; the next tick's due time (n_audio's
     * client sample count, which grows by the tick's period) and the stamp of the tick under way. */
    int64_t time;
    int64_t tick_due;
    int in_tick;
    int64_t tick_time;
    int64_t tick_now_due;

    /* The audio frames made and not yet mixed, and the model of the audio interface (two buffers: the one playing and
     * one waiting). When frame_lengths is set, it gives the frames instead, in order (frame_lengths_left of them), as a
     * recording of the N64's audio buffers does; after the last, no more frames are made. */
    int32_t frames[8];
    int frame_count;
    const uint16_t *frame_lengths;
    size_t frame_lengths_left;
    double retrace_samples;
    struct {
        int32_t queue[2];
        int queued;
        double played;
        int32_t made;
        int started;
        int middle_seen; /* func_8002B924's flag D_80053160 */
    } ai;

    SynthTrace trace;
    void *trace_context;
    SynthOutput output;
    void *output_context;

    /* synth_render's sub-frame, and how much of it is still to be handed out. */
    int16_t render_block[SYNTH_SUBFRAME * 2];
    int render_left;
} Synth;

/* Sets up synth to play samples of rom, with the eqpower window, the resampler's filter (64 rows of 4) and the given
 * reverb (copied; the line is made as long as the longest of libmus's tables, line_capacity). Returns 0, or -1 when the
 * line cannot be made. Free with synth_free. */
int synth_init(Synth *synth, const uint8_t *rom, size_t rom_size, const int16_t eqpower_window[SYNTH_EQPOWER_WINDOW],
               const int16_t resample[256], const SynthReverb *reverb, uint32_t line_capacity);
void synth_free(Synth *synth);

/* libmus's ChangeCustomEffect (func_8002AA90's rebuild): the reverb becomes `reverb`, its line cleared. Returns -1 and
 * changes nothing for a table with a swaying tap or one longer than the line. */
int synth_set_reverb(Synth *synth, const SynthReverb *reverb);

/* A tick of the player. synth_tick_end: the next tick is due next_us microseconds after this one. */
void synth_tick_begin(Synth *synth);
void synth_tick_end(Synth *synth, int32_t next_us);

/* The voices, by number (0 to SYNTH_VOICES - 1): n_audio's six calls that libmus makes, each queued as an update.
 * synth_voice_play: n_alSynStartVoice (the wave from its start; pitch, volume, pan and send stay); synth_voice_stop:
 * n_alSynStopVoice; synth_voice_set_volume: n_alSynSetVol (volume 0 to 32767, heard as its square; the ramp takes
 * ramp_us microseconds, rounded to whole sub-frames); synth_voice_set_pan: n_alSynSetPan (0 left, 64 middle, 127 right;
 * only the low 8 bits count); synth_voice_set_fxmix: n_alSynSetFXMix (0 dry, 127 all to the reverb; 128 and above
 * are 127); synth_voice_set_pitch: n_alSynSetPitch. synth_voice_start (for tests) is a play with the four settings,
 * its volume moving from nothing over ramp_us. */
void synth_voice_play(Synth *synth, int voice, const SoundWave *wave);
void synth_voice_stop(Synth *synth, int voice);
void synth_voice_set_pitch(Synth *synth, int voice, float pitch);
void synth_voice_set_volume(Synth *synth, int voice, int16_t volume, int32_t ramp_us);
void synth_voice_set_pan(Synth *synth, int voice, int pan);
void synth_voice_set_fxmix(Synth *synth, int voice, int fxmix);
void synth_voice_start(Synth *synth, int voice, const SoundWave *wave, float pitch, int16_t volume, int pan, int fxmix,
                       int32_t ramp_us);
/* Whether the voice is mixed (started and not stopped) and its sample has not played out. */
int synth_voice_playing(const Synth *synth, int voice);

/* For tests and tools without a player: queues every update made so far at once and mixes `frames` stereo samples
 * (left, right) into out, a sub-frame at a time (what is left of a sub-frame is kept for the next call). */
void synth_render(Synth *synth, int16_t *out, int frames);

/* n_audio's conversions of a time in microseconds to samples (_n_timeToSamples, _n_timeToSamplesNoRound). */
int32_t synth_time_to_samples(int32_t us);
int32_t synth_time_to_samples_no_round(int32_t us);

#ifdef __cplusplus
}
#endif

#endif
