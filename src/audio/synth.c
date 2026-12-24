/* The synthesizer (src/audio/synth.h).
 *
 * The N64 functions it follows are No Mercy's n_audio, from the decompilation: n_alEnvmixerPull (func_8002BF70, a
 * later n_env.c than Revenge's), n_alEnvmixerParam (func_8002C4E8), _n_pullSubFrame (func_8002C58C), _n_getRate
 * (func_8002C7AC), _n_getVol (func_8002C8EC), n_alAdpcmPull (func_8002C940), n_alLoadParam (func_8002CD88),
 * n_alResamplePull (func_8002D060), n_alFxPull (func_8002D240), n_alMainBusPull (func_8002E870), n_alAudioFrame
 * (func_8002E4E0), the six n_alSyn* calls and _n_timeToSamples (func_8002E774, func_8002E724), and libmus's audio
 * thread (func_8002B5B8, func_8002B924). What the RSP microcode does with the commands they write (ADPCM, RESAMPLE,
 * ENVMIXER, MIXER, POLEF) is Turnbuckle Dive's CPU version, which matched Project64's recordings of Revenge; No Mercy's
 * microcode, text and data, is byte for byte Revenge's.
 *
 * Adapted in part from Turnbuckle Dive's src/audio/synth.c (MIT, Copyright (c) 2026 soulsdweeb212). */
#include "audio/synth.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio/vadpcm.h"

/* How the reverb takes the wet pair in (n_alFxPull): the left is mixed into itself at -0.293 (0xDA83, 15 fractional
 * bits), which leaves 0.707 of it, then the right is mixed in at 0.707 (0x5A82): one channel, saturating at each
 * step. */
#define REVERB_SELF ((int16_t)0xDA83)
#define REVERB_FROM_RIGHT 0x5A82
/* The reverb's output joins the main pair at 0x7FFF, a hair under 1 (n_alMainBusPull). */
#define REVERB_OUT 0x7FFF
#define HALF_SUBFRAME (SYNTH_SUBFRAME / 2)
#define RATE_SAMPLES 8 /* n_audio's ramp rates are per 8 samples; the microcode steps the level every sample */
#define RESAMPLE_ONE 0x10000u /* one sample, in the resampler's 16 fractional bits */
#define FRAME_NONE 0xFFFFFFFFu

/* ---- Arithmetic of the microcode ---- */

static int16_t clamp16(int32_t value) {
    if (value < -32768) {
        return -32768;
    }
    if (value > 32767) {
        return 32767;
    }
    return (int16_t)value;
}

/* A product with 15 fractional bits, rounded, as the microcode's vector multiplies give it. */
static int32_t mul15(int32_t a, int32_t b) {
    return (a * b + 0x4000) >> 15;
}

/* Adds block `in` times gain (15 fractional bits) to block `out`, saturating, as the RSP's MIXER command does. */
static void mix_block(int16_t *out, const int16_t *in, int16_t gain) {
    int i;

    for (i = 0; i < SYNTH_SUBFRAME; i++) {
        int32_t scaled = (in[i] * gain) >> 15;

        out[i] = clamp16(out[i] + scaled);
    }
}

static int16_t eqpower(const Synth *synth, int32_t index) {
    return synth->eqpower_window[index + SYNTH_EQPOWER_BEFORE];
}

/* n_audio's rounding of a count of samples to whole sub-frames (the nearest; C's division, which truncates). */
static int32_t whole_subframes(int32_t samples) {
    return (samples + HALF_SUBFRAME) / SYNTH_SUBFRAME * SYNTH_SUBFRAME;
}

/* ---- n_audio's times ---- */

int32_t synth_time_to_samples(int32_t us) {
    float scaled = (float)us * (float)SYNTH_OUTPUT_RATE;
    float samples = (float)((double)scaled / 1000000.0 + 0.5);

    return (int32_t)samples & ~0xF;
}

int32_t synth_time_to_samples_no_round(int32_t us) {
    float scaled = (float)us * (float)SYNTH_OUTPUT_RATE;
    float samples = (float)((double)scaled / 1000000.0 + 0.5);

    return (int32_t)samples;
}

/* ---- Setting up ---- */

static void voice_reset(SynthVoice *v);

int synth_init(Synth *synth, const uint8_t *rom, size_t rom_size, const int16_t eqpower_window[SYNTH_EQPOWER_WINDOW],
               const int16_t resample[256], const SynthReverb *reverb, uint32_t line_capacity) {
    int i;

    memset(synth, 0, sizeof(*synth));
    synth->rom = rom;
    synth->rom_size = rom_size;
    memcpy(synth->eqpower_window, eqpower_window, sizeof(synth->eqpower_window));
    memcpy(synth->resample, resample, sizeof(synth->resample));
    for (i = 0; i < SYNTH_UPDATES; i++) {
        synth->pool[i].next = synth->free_updates;
        synth->free_updates = &synth->pool[i];
    }
    /* n_alSynAllocVoice resets each voice when libmus allocates it (MusInitialize). */
    for (i = 0; i < SYNTH_VOICES; i++) {
        voice_reset(&synth->voice[i]);
        synth->voice[i].heard_left = 1 << 16;
        synth->voice[i].heard_right = 1 << 16;
    }
    synth->retrace_samples = SYNTH_RETRACE_SAMPLES;
    /* func_8002B924's flag D_80053160 starts as 1 (main's data): the first frame is a long one. */
    synth->ai.middle_seen = 1;
    if (line_capacity != 0) {
        synth->line = calloc(line_capacity, sizeof(int16_t));
        if (synth->line == NULL) {
            return -1;
        }
        synth->line_capacity = line_capacity;
    }
    if (reverb != NULL && synth_set_reverb(synth, reverb) != 0) {
        synth_free(synth);
        return -1;
    }
    return 0;
}

void synth_free(Synth *synth) {
    free(synth->line);
    memset(synth, 0, sizeof(*synth));
}

int synth_set_reverb(Synth *synth, const SynthReverb *reverb) {
    int s;

    if (reverb->sections > SYNTH_REVERB_SECTIONS || reverb->length > synth->line_capacity) {
        return -1;
    }
    for (s = 0; s < reverb->sections; s++) {
        const SynthReverbSection *section = &reverb->section[s];

        if (section->chorus_rate != 0) {
            return -1;
        }
        if (reverb->length != 0 && (section->input >= reverb->length || section->output >= reverb->length)) {
            return -1;
        }
    }
    synth->reverb = *reverb;
    synth->line_at = 0;
    if (synth->line != NULL) {
        memset(synth->line, 0, synth->line_capacity * sizeof(int16_t));
    }
    memset(synth->lowpass_last, 0, sizeof(synth->lowpass_last));
    return 0;
}

/* ---- Updates (n_alSyn*: __n_allocParam, then n_alEnvmixerParam's ADD_UPDATE) ---- */

static SynthVoice *voice_at(Synth *synth, int voice) {
    if (voice < 0 || voice >= SYNTH_VOICES) {
        return NULL;
    }
    return &synth->voice[voice];
}

static void trace(Synth *synth, int voice, SynthTraceOp op, const SoundWave *wave, int32_t value, int32_t ramp_us,
                  float pitch) {
    if (synth->trace != NULL && voice >= 0 && voice < SYNTH_VOICES) {
        synth->trace(synth->trace_context, voice, op, wave, value, ramp_us, pitch);
    }
}

/* A new update for a voice, stamped with the tick's time, or NULL when the pool is empty (n_audio drops it). */
static SynthUpdate *update_new(Synth *synth, int voice, SynthUpdateType type) {
    SynthUpdate *update = synth->free_updates;

    if (voice_at(synth, voice) == NULL) {
        return NULL;
    }
    if (update == NULL) {
        synth->updates_lost++;
        return NULL;
    }
    synth->free_updates = update->next;
    memset(update, 0, sizeof(*update));
    update->type = type;
    update->voice = voice;
    if (synth->in_tick) {
        update->time = synth->tick_time;
        update->due = synth->tick_now_due;
    } else {
        /* Outside a tick (a test, a tool): it waits for the next frame and lands on its start. */
        update->time = synth->time;
        update->due = synth->time;
    }
    return update;
}

/* Waits with the tick's other updates until the frame that holds the tick starts. */
static void update_queue(Synth *synth, SynthUpdate *update) {
    update->next = NULL;
    if (synth->pending_tail != NULL) {
        synth->pending_tail->next = update;
    } else {
        synth->pending = update;
    }
    synth->pending_tail = update;
}

static void update_free(Synth *synth, SynthUpdate *update) {
    update->next = synth->free_updates;
    synth->free_updates = update;
}

/* The frame starting now ends at frame_end: the updates of the ticks due before it go to their voices. */
static void updates_release(Synth *synth, int64_t frame_end) {
    while (synth->pending != NULL && synth->pending->due < frame_end) {
        SynthUpdate *update = synth->pending;
        SynthVoice *v = &synth->voice[update->voice];

        synth->pending = update->next;
        if (synth->pending == NULL) {
            synth->pending_tail = NULL;
        }
        update->next = NULL;
        if (v->updates_tail != NULL) {
            v->updates_tail->next = update;
        } else {
            v->updates = update;
        }
        v->updates_tail = update;
    }
}

void synth_voice_play(Synth *synth, int voice, const SoundWave *wave) {
    SynthUpdate *update;

    trace(synth, voice, SYNTH_TRACE_START, wave, 0, 0, 0.0f);
    update = update_new(synth, voice, SYNTH_UPDATE_START);
    if (update != NULL) {
        update->wave = wave;
        update_queue(synth, update);
    }
}

void synth_voice_stop(Synth *synth, int voice) {
    SynthUpdate *update;

    trace(synth, voice, SYNTH_TRACE_STOP, NULL, 0, 0, 0.0f);
    update = update_new(synth, voice, SYNTH_UPDATE_STOP);
    if (update != NULL) {
        update_queue(synth, update);
    }
}

void synth_voice_set_pitch(Synth *synth, int voice, float pitch) {
    SynthUpdate *update;

    trace(synth, voice, SYNTH_TRACE_PITCH, NULL, 0, 0, pitch);
    update = update_new(synth, voice, SYNTH_UPDATE_PITCH);
    if (update != NULL) {
        update->pitch = pitch;
        update_queue(synth, update);
    }
}

void synth_voice_set_volume(Synth *synth, int voice, int16_t volume, int32_t ramp_us) {
    SynthUpdate *update;

    trace(synth, voice, SYNTH_TRACE_VOLUME, NULL, volume, ramp_us, 0.0f);
    update = update_new(synth, voice, SYNTH_UPDATE_VOLUME);
    if (update != NULL) {
        update->value = volume;
        update->ramp_samples = synth_time_to_samples(ramp_us);
        update_queue(synth, update);
    }
}

void synth_voice_set_pan(Synth *synth, int voice, int pan) {
    SynthUpdate *update;

    trace(synth, voice, SYNTH_TRACE_PAN, NULL, pan, 0, 0.0f);
    update = update_new(synth, voice, SYNTH_UPDATE_PAN);
    if (update != NULL) {
        update->value = pan & 0xFF;
        update_queue(synth, update);
    }
}

void synth_voice_set_fxmix(Synth *synth, int voice, int fxmix) {
    SynthUpdate *update;
    int32_t send = fxmix & 0xFF;

    trace(synth, voice, SYNTH_TRACE_FXMIX, NULL, fxmix, 0, 0.0f);
    update = update_new(synth, voice, SYNTH_UPDATE_FXMIX);
    if (update != NULL) {
        if (send >= 0x80) {
            send = 0x7F;
        }
        update->value = send;
        update_queue(synth, update);
    }
}

void synth_voice_start(Synth *synth, int voice, const SoundWave *wave, float pitch, int16_t volume, int pan, int fxmix,
                       int32_t ramp_us) {
    synth_voice_set_pitch(synth, voice, pitch);
    synth_voice_set_pan(synth, voice, pan);
    synth_voice_set_fxmix(synth, voice, fxmix);
    synth_voice_set_volume(synth, voice, volume, ramp_us);
    synth_voice_play(synth, voice, wave);
}

int synth_voice_playing(const Synth *synth, int voice) {
    const SynthVoice *v;

    if (voice < 0 || voice >= SYNTH_VOICES) {
        return 0;
    }
    v = &synth->voice[voice];
    return v->moving == 1 && v->wave != NULL && !v->ended;
}

/* ---- The decoder (n_alLoadParam, n_alAdpcmPull) ---- */

/* RESET (n_alEnvmixerParam, n_alLoadParam): the voice is not mixed; its level is almost nothing and its ramp ends at
 * once (No Mercy's n_env.c also clears the ramp's length); the decoder and the resampler start from nothing. */
static void voice_reset(SynthVoice *v) {
    v->ramp_restart = 1;
    v->moving = 0;
    v->level = 1;
    v->ramp_length = 0;
    v->started = 0;
    v->position = 0;
    v->frame_number = FRAME_NONE;
    memset(v->decoder_state, 0, sizeof(v->decoder_state));
    memset(v->history, 0, sizeof(v->history));
    v->fraction = 0;
    v->ended = 0;
    if (v->wave != NULL) {
        v->loops_left = v->wave->loop_count;
    }
}

/* A start (n_alLoadParam's SET_WAVETABLE): the wave from its first sample, its loop count afresh. */
static void voice_load(SynthVoice *v, const SoundWave *wave, int voice) {
    if (v->started) {
        static int reported;

        if (!reported) {
            reported = 1;
            fprintf(stderr, "sound: voice %d started again without a stop; n_audio would go on with the old wave's "
                            "decoder state (not followed)\n", voice);
        }
        memset(v->decoder_state, 0, sizeof(v->decoder_state));
    }
    v->wave = wave;
    v->started = 1;
    v->position = 0;
    v->frame_number = FRAME_NONE;
    v->ended = 0;
    v->loops_left = wave != NULL ? wave->loop_count : 0;
}

static int16_t be16s(const uint8_t *p) {
    return (int16_t)(uint16_t)((unsigned)p[0] << 8 | p[1]);
}

/* The next sample of a voice's stream: its loop gone round as often as the sample says, and 0 once past its end. */
static int16_t stream_next(const Synth *synth, SynthVoice *v) {
    const SoundWave *w = v->wave;
    uint32_t total;
    uint32_t frame;
    int16_t sample;

    if (w == NULL || w->rom == 0 || w->rom > synth->rom_size || w->length > synth->rom_size - w->rom) {
        v->ended = 1;
        return 0;
    }
    total = sound_wave_samples(w);
    if (w->has_loop && v->position == w->loop_end && v->loops_left != 0) {
        /* Round the loop. The bank keeps the decoded frame that holds the loop's start (the decoder's state there), so
         * the stream goes on from inside that frame and decodes the next one from it. */
        v->position = w->loop_start;
        v->frame_number = w->loop_start / VADPCM_FRAME_SAMPLES;
        memcpy(v->frame, w->loop_state, sizeof(v->frame));
        memcpy(v->decoder_state, w->loop_state, sizeof(v->decoder_state));
        if (v->loops_left != SOUND_LOOP_FOREVER) {
            v->loops_left--;
        }
    }
    if (v->position >= total) {
        /* Zeros from here on; the last sample is heard once it has gone through the resampler's four. */
        if (!v->ended) {
            v->position++;
        }
        if (v->position >= total + 4) {
            v->ended = 1;
        }
        return 0;
    }
    frame = v->position / VADPCM_FRAME_SAMPLES;
    if (frame != v->frame_number) {
        if (w->type == SOUND_WAVE_ADPCM) {
            /* Frames are only ever read in order (a loop restarts from a kept frame), so the state is the last one's. */
            const uint8_t *data = synth->rom + w->rom + VADPCM_FRAME_BYTES * frame;

            vadpcm_decode_frame(data, w->book, w->order, w->predictors, v->decoder_state, v->frame);
        } else {
            const uint8_t *data = synth->rom + w->rom + 2 * VADPCM_FRAME_SAMPLES * frame;
            uint32_t i;

            for (i = 0; i < VADPCM_FRAME_SAMPLES && frame * VADPCM_FRAME_SAMPLES + i < total; i++) {
                v->frame[i] = be16s(data + 2 * i);
            }
        }
        v->frame_number = frame;
    }
    sample = v->frame[v->position % VADPCM_FRAME_SAMPLES];
    v->position++;
    return sample;
}

/* ---- The envelope mixer (n_alEnvmixerPull, _n_pullSubFrame, _n_getRate, _n_getVol) ---- */

/* _n_getRate: the step every 8 samples to go from `from` to `to` in `samples` samples, as a whole part and a fraction
 * of 16 bits (the fraction scaled by 65535). No time: at once; No Mercy's version answers a fall with -0x8000 where
 * Revenge's answers 0. */
static int16_t ramp_rate(double from, double to, int32_t samples, uint16_t *fraction_out) {
    double per_sample;
    double value;
    double fraction;
    int16_t whole;
    int16_t carry;

    if (samples == 0) {
        if (from <= to) {
            *fraction_out = 0xFFFF;
            return 0x7FFF;
        }
        *fraction_out = 0;
        return -0x8000;
    }
    per_sample = 1.0 / samples;
    if (to < 1.0) {
        to = 1.0;
    }
    if (from <= 0.0) {
        from = 1.0;
    }
    value = (to - from) * per_sample * 8.0;
    whole = (int16_t)value;
    fraction = value - whole + 1.0;
    carry = (int16_t)fraction;
    *fraction_out = (uint16_t)(uint32_t)((fraction - carry) * 65535.0);
    whole = (int16_t)(whole - 1 + carry);
    return whole;
}

/* _n_getVol: where a ramp from `from` has got to after `elapsed` samples. */
static int16_t level_after(int32_t from, int32_t elapsed, int16_t rate_whole, uint16_t rate_fraction) {
    int32_t steps = elapsed >> 3;
    int32_t level;

    if (steps == 0) {
        return (int16_t)from;
    }
    level = from + ((int32_t)(rate_fraction * steps) >> 16) + rate_whole * steps;
    return (int16_t)level;
}

static int16_t side_level(const Synth *synth, int32_t level, int32_t pan) {
    return (int16_t)((level * eqpower(synth, pan)) >> 15);
}

/* A level with 16 fractional bits, as the microcode keeps it. */
static int32_t heard_level(int16_t level) {
    return (int32_t)((uint32_t)(uint16_t)level << 16);
}

/* The step every sample of a ramp whose rate (per 8 samples) is whole and fraction: the microcode's A_INIT. */
static int32_t heard_step(int16_t whole, uint16_t fraction) {
    int32_t rate = (int32_t)((uint32_t)(uint16_t)whole << 16 | fraction);

    return rate / RATE_SAMPLES;
}

/* One sample's step along a level's ramp; once the step reaches or passes the end, the level stays there. (The
 * microcode adds in 32 bits; whether a sum past 0x7FFFFFFF wraps there is not known. Only a ramp of no time to nearly
 * full volume gets that far, which libmus never asks for: a volume always comes with a time, and a stop's ramp of no
 * time is replaced by the start's volume before any sub-frame is mixed.) */
static int16_t heard_next(int32_t *heard, int32_t *step, int32_t end) {
    int64_t level = (int64_t)*heard + *step;
    int reached;

    if (*step <= 0) {
        reached = level <= end;
    } else {
        reached = level >= end;
    }
    if (reached) {
        level = end;
        *step = 0;
    }
    *heard = (int32_t)level;
    return (int16_t)(level >> 16);
}

/* The resampler's sub-frame: SYNTH_SUBFRAME samples read between the stream's samples with the microcode's filter, the
 * row for where it is between the second and third of the last four samples. The pitch goes to the microcode with 15
 * fractional bits, and it steps with 16. */
static void resample_subframe(const Synth *synth, SynthVoice *v, int16_t out[SYNTH_SUBFRAME]) {
    float pitch = v->pitch;
    uint32_t step;
    int16_t *h = v->history;
    int i;

    if ((double)pitch > SYNTH_MAX_PITCH) {
        pitch = (float)SYNTH_MAX_PITCH;
    }
    pitch = (float)(int32_t)(pitch * 32768.0f) / 32768.0f;
    v->pitch = pitch;
    step = (uint32_t)((int32_t)(pitch * 32768.0f) & 0xFFFF) << 1;
    for (i = 0; i < SYNTH_SUBFRAME; i++) {
        const int16_t *weights = synth->resample[v->fraction >> 10];
        int32_t sum = h[0] * weights[0] + h[1] * weights[1] + h[2] * weights[2] + h[3] * weights[3];

        out[i] = clamp16(sum >> 15);
        v->fraction += step;
        while (v->fraction >= RESAMPLE_ONE) {
            v->fraction -= RESAMPLE_ONE;
            h[0] = h[1];
            h[1] = h[2];
            h[2] = h[3];
            h[3] = stream_next(synth, v);
        }
    }
}

/* _n_pullSubFrame: one sub-frame of the voice into the dry and wet pairs, when it is mixed and count is not 0 (the
 * envelope mixer always mixes a whole sub-frame). A new ramp starts from where the levels are to the targets of the
 * level and the pan, over the whole ramp's length. */
static void voice_mix(Synth *synth, SynthVoice *v, int32_t count, int16_t *dry, int16_t *wet) {
    int16_t samples[SYNTH_SUBFRAME];
    int i;

    if (v->moving != 1 || count == 0) {
        return;
    }
    resample_subframe(synth, v, samples);
    if (v->ramp_restart) {
        v->ramp_restart = 0;
        v->left_target = side_level(synth, v->level, v->pan);
        v->left_rate_whole = ramp_rate(v->left_from, v->left_target, v->ramp_length, &v->left_rate_fraction);
        v->right_target = side_level(synth, v->level, 0x7F - v->pan);
        v->right_rate_whole = ramp_rate(v->right_from, v->right_target, v->ramp_length, &v->right_rate_fraction);
        v->heard_left = heard_level(v->left_from);
        v->heard_right = heard_level(v->right_from);
        v->heard_step_left = heard_step(v->left_rate_whole, v->left_rate_fraction);
        v->heard_step_right = heard_step(v->right_rate_whole, v->right_rate_fraction);
        v->heard_end_left = heard_level(v->left_target);
        v->heard_end_right = heard_level(v->right_target);
    }
    for (i = 0; i < SYNTH_SUBFRAME; i++) {
        int32_t sample = samples[i];
        int32_t left = heard_next(&v->heard_left, &v->heard_step_left, v->heard_end_left);
        int32_t right = heard_next(&v->heard_right, &v->heard_step_right, v->heard_end_right);
        int32_t left_part;
        int32_t right_part;

        /* Each side, then its dry and wet parts, added to the buses, which saturate at each voice as the N64's do. */
        left_part = mul15(sample, left);
        right_part = mul15(sample, right);
        dry[2 * i] = clamp16(dry[2 * i] + mul15(left_part, v->dry_gain));
        dry[2 * i + 1] = clamp16(dry[2 * i + 1] + mul15(right_part, v->dry_gain));
        wet[2 * i] = clamp16(wet[2 * i] + mul15(left_part, v->wet_gain));
        wet[2 * i + 1] = clamp16(wet[2 * i + 1] + mul15(right_part, v->wet_gain));
    }
    v->ramp_elapsed += SYNTH_SUBFRAME;
}

/* A volume, pan or send update: the levels where it finds them (the ramp's end once its time is over, else where it
 * has got to), never 0. No Mercy's n_alEnvmixerPull no longer takes an update that lands on the sub-frame's start as
 * one at the ramp's end, as Revenge's does. */
static void voice_change_levels(Synth *synth, SynthVoice *v, const SynthUpdate *update) {
    if (v->ramp_elapsed >= v->ramp_length) {
        v->left_target = side_level(synth, v->level, v->pan);
        v->right_target = side_level(synth, v->level, 0x7F - v->pan);
        v->ramp_elapsed = v->ramp_length;
        v->left_from = v->left_target;
        v->right_from = v->right_target;
    } else {
        v->left_from = level_after(v->left_from, v->ramp_elapsed, v->left_rate_whole, v->left_rate_fraction);
        v->right_from = level_after(v->right_from, v->ramp_elapsed, v->right_rate_whole, v->right_rate_fraction);
    }
    if (v->left_from == 0) {
        v->left_from = 1;
    }
    if (v->right_from == 0) {
        v->right_from = 1;
    }
    if (update->type == SYNTH_UPDATE_PAN) {
        v->pan = (int16_t)update->value;
    }
    if (update->type == SYNTH_UPDATE_VOLUME) {
        v->ramp_elapsed = 0;
        v->level = (int16_t)((update->value * update->value) >> 15);
        v->ramp_length = whole_subframes(update->ramp_samples);
    }
    if (update->type == SYNTH_UPDATE_FXMIX) {
        v->dry_gain = eqpower(synth, update->value);
        v->wet_gain = eqpower(synth, 0x7F - update->value);
    }
    v->ramp_restart = 1;
}

/* n_alEnvmixerPull: the voice's sub-frame starting at `time`. Each queued update is taken in its turn: the samples
 * from the last one's time to its own, rounded to whole sub-frames, are mixed first (at most this sub-frame's), then
 * the update is applied; an update further off waits for a later sub-frame. A start mixes nothing before it, so a
 * start that falls on the far half of the sub-frame leaves the voice silent for it. */
static void voice_pull(Synth *synth, int voice, int64_t time, int16_t *dry, int16_t *wet) {
    SynthVoice *v = &synth->voice[voice];
    int32_t left = SYNTH_SUBFRAME;
    int64_t now = time;

    while (v->updates != NULL) {
        SynthUpdate *update = v->updates;
        int64_t before = now;
        int32_t samples;

        now = update->time;
        samples = whole_subframes((int32_t)(now - before));
        if (samples == 0) {
            now = before;
        }
        if (left < samples) {
            break;
        }
        switch (update->type) {
        case SYNTH_UPDATE_START:
            voice_load(v, update->wave, voice);
            v->moving = 1;
            break;
        case SYNTH_UPDATE_VOLUME:
        case SYNTH_UPDATE_PAN:
        case SYNTH_UPDATE_FXMIX:
            voice_mix(synth, v, samples, dry, wet);
            voice_change_levels(synth, v, update);
            break;
        case SYNTH_UPDATE_STOP:
            voice_mix(synth, v, samples, dry, wet);
            voice_reset(v);
            break;
        case SYNTH_UPDATE_PITCH:
            voice_mix(synth, v, samples, dry, wet);
            v->pitch = update->pitch;
            break;
        }
        left -= samples;
        v->updates = update->next;
        if (v->updates == NULL) {
            v->updates_tail = NULL;
        }
        update_free(synth, update);
    }
    voice_mix(synth, v, left, dry, wet);
    if (v->ramp_elapsed > v->ramp_length) {
        v->ramp_elapsed = v->ramp_length;
    }
}

/* ---- The reverb (n_alFxPull) ---- */

static uint32_t line_place(const Synth *synth, uint32_t back) {
    uint32_t length = synth->reverb.length;

    return (synth->line_at + length - back % length) % length;
}

static void line_read(const Synth *synth, uint32_t back, int16_t *block) {
    uint32_t at = line_place(synth, back);
    int i;

    for (i = 0; i < SYNTH_SUBFRAME; i++) {
        block[i] = synth->line[at];
        at++;
        if (at == synth->reverb.length) {
            at = 0;
        }
    }
}

static void line_write(Synth *synth, uint32_t back, const int16_t *block) {
    uint32_t at = line_place(synth, back);
    int i;

    for (i = 0; i < SYNTH_SUBFRAME; i++) {
        synth->line[at] = block[i];
        at++;
        if (at == synth->reverb.length) {
            at = 0;
        }
    }
}

/* One pole: each value is the input times 1 - k plus the last value times k, k = lowpass / 32768. (The microcode's
 * POLEF does this in fixed point; in the game's big room the filtered block is written back where no tap reads it
 * again, so it is not heard.) */
static void lowpass_block(Synth *synth, int section, int16_t lowpass, int16_t *block) {
    float k = lowpass / 32768.0f;
    float last = synth->lowpass_last[section];
    int i;

    for (i = 0; i < SYNTH_SUBFRAME; i++) {
        last = block[i] * (1.0f - k) + last * k;
        block[i] = clamp16((int32_t)last);
    }
    synth->lowpass_last[section] = last;
}

/* A sub-frame of the wet pair through the reverb, into out (one channel, which goes to both sides). */
static void reverb_run(Synth *synth, const int16_t *wet, int16_t *out) {
    int16_t in[SYNTH_SUBFRAME];
    int16_t input_tap[SYNTH_SUBFRAME];
    int16_t output_tap[SYNTH_SUBFRAME];
    int s;
    int i;

    for (i = 0; i < SYNTH_SUBFRAME; i++) {
        int32_t left = wet[2 * i];
        int32_t right = wet[2 * i + 1];
        int16_t left_kept = clamp16(left + ((left * REVERB_SELF) >> 15));

        in[i] = clamp16(left_kept + ((right * REVERB_FROM_RIGHT) >> 15));
        out[i] = 0;
    }
    line_write(synth, 0, in);
    for (s = 0; s < synth->reverb.sections; s++) {
        const SynthReverbSection *d = &synth->reverb.section[s];

        line_read(synth, d->input, input_tap);
        line_read(synth, d->output, output_tap);
        if (d->ffcoef != 0) {
            mix_block(output_tap, input_tap, d->ffcoef);
        }
        if (d->fbcoef != 0) {
            mix_block(input_tap, output_tap, d->fbcoef);
            line_write(synth, d->input, input_tap);
        }
        if (d->lowpass != 0) {
            lowpass_block(synth, s, d->lowpass, output_tap);
        }
        line_write(synth, d->output, output_tap);
        if (d->gain != 0) {
            mix_block(out, output_tap, d->gain);
        }
    }
    synth->line_at = (synth->line_at + SYNTH_SUBFRAME) % synth->reverb.length;
}

/* ---- Sub-frames and frames ---- */

/* n_alSavePull for one sub-frame: every voice, the reverb, the main bus. The voices go from the last to the first:
 * n_audio's aux bus holds them in the order libmus's allocations took them from its free list, which is the reverse of
 * their numbers, and the buses saturate at each voice. */
static void make_subframe(Synth *synth, int16_t out[SYNTH_SUBFRAME * 2]) {
    int16_t wet[SYNTH_SUBFRAME * 2];
    int k;
    int i;

    memset(out, 0, SYNTH_SUBFRAME * 2 * sizeof(int16_t));
    memset(wet, 0, sizeof(wet));
    for (k = SYNTH_VOICES - 1; k >= 0; k--) {
        voice_pull(synth, k, synth->time, out, wet);
    }
    if (synth->line != NULL && synth->reverb.length != 0) {
        int16_t reverb[SYNTH_SUBFRAME];

        reverb_run(synth, wet, reverb);
        for (i = 0; i < SYNTH_SUBFRAME; i++) {
            int32_t heard = (reverb[i] * REVERB_OUT) >> 15;

            out[2 * i] = clamp16(out[2 * i] + heard);
            out[2 * i + 1] = clamp16(out[2 * i + 1] + heard);
        }
    }
    synth->time += SYNTH_SUBFRAME;
}

/* One audio frame (n_alAudioFrame): its ticks' updates go to the voices, then its sub-frames are mixed and handed out. */
static void make_frame(Synth *synth, int32_t length) {
    int32_t done;

    updates_release(synth, synth->time + length);
    for (done = 0; done < length; done += SYNTH_SUBFRAME) {
        int16_t block[SYNTH_SUBFRAME * 2];

        make_subframe(synth, block);
        if (synth->output != NULL) {
            synth->output(synth->output_context, block, SYNTH_SUBFRAME);
        }
    }
}

/* The audio interface plays retrace_samples between two retraces, from the buffer playing into the one waiting. */
static void ai_play_retrace(Synth *synth) {
    double play = synth->retrace_samples;

    while (play > 0.0 && synth->ai.queued > 0) {
        double rest = synth->ai.queue[0] - synth->ai.played;

        if (play >= rest) {
            play -= rest;
            synth->ai.queue[0] = synth->ai.queue[1];
            synth->ai.queued--;
            synth->ai.played = 0.0;
        } else {
            synth->ai.played += play;
            play = 0.0;
        }
    }
}

/* func_8002B924: the next frame's length, from the samples the audio interface has left of the buffer playing. */
static int32_t frame_length_for(Synth *synth, uint32_t left) {
    if ((uint32_t)SYNTH_AI_PLENTY < left) {
        if (synth->ai.middle_seen) {
            synth->ai.middle_seen = 0;
            return SYNTH_FRAME_SHORT;
        }
    } else if (left < (uint32_t)SYNTH_AI_LOW) {
        if (synth->ai.middle_seen) {
            synth->ai.middle_seen = 0;
            return SYNTH_FRAME_LONG;
        }
    } else {
        synth->ai.middle_seen = 1;
    }
    return SYNTH_FRAME_NORMAL;
}

/* One retrace of libmus's audio thread (func_8002B5B8): unless the audio interface has both its buffers full, the
 * frame made last goes to it and a new frame is made. Returns the new frame's length, or 0. */
static int32_t audio_thread_retrace(Synth *synth) {
    uint32_t left;
    int32_t length;

    if (synth->ai.started) {
        ai_play_retrace(synth);
    }
    synth->ai.started = 1;
    if (synth->ai.queued >= 2) {
        return 0;
    }
    left = 0;
    if (synth->ai.queued > 0) {
        left = (uint32_t)(synth->ai.queue[0] - synth->ai.played);
    }
    if (synth->ai.made != 0) {
        synth->ai.queue[synth->ai.queued] = synth->ai.made;
        synth->ai.queued++;
    }
    length = frame_length_for(synth, left);
    synth->ai.made = length;
    return length;
}

void synth_tick_begin(Synth *synth) {
    synth->in_tick = 1;
    synth->tick_now_due = synth->tick_due;
    synth->tick_time = synth->tick_due & ~(int64_t)0xF;
}

static int frames_full(const Synth *synth) {
    return synth->frame_count >= (int)(sizeof(synth->frames) / sizeof(synth->frames[0]));
}

static void frame_queue(Synth *synth, int32_t length) {
    if (length > 0 && !frames_full(synth)) {
        synth->frames[synth->frame_count] = length;
        synth->frame_count++;
    }
}

/* Where the frames queued so far end. */
static int64_t frames_end(const Synth *synth) {
    int64_t end = synth->time;
    int i;

    for (i = 0; i < synth->frame_count; i++) {
        end += synth->frames[i];
    }
    return end;
}

void synth_tick_end(Synth *synth, int32_t next_us) {
    synth->in_tick = 0;
    synth->tick_due += synth_time_to_samples_no_round(next_us);
    if (synth->frame_lengths != NULL) {
        /* A recording's frames, in order: as many as start before the next tick. */
        while (synth->frame_lengths_left > 0 && !frames_full(synth) && frames_end(synth) < synth->tick_due) {
            frame_queue(synth, *synth->frame_lengths);
            synth->frame_lengths++;
            synth->frame_lengths_left--;
        }
    } else {
        frame_queue(synth, audio_thread_retrace(synth));
    }
    /* A frame is made once every tick due before its end has run, as the N64 runs them all at its start. */
    while (synth->frame_count > 0 && synth->time + synth->frames[0] <= synth->tick_due) {
        int32_t next = synth->frames[0];
        int i;

        for (i = 1; i < synth->frame_count; i++) {
            synth->frames[i - 1] = synth->frames[i];
        }
        synth->frame_count--;
        make_frame(synth, next);
    }
}

void synth_render(Synth *synth, int16_t *out, int frames) {
    while (frames > 0) {
        int count;
        int16_t *from;

        if (synth->render_left == 0) {
            updates_release(synth, INT64_MAX);
            make_subframe(synth, synth->render_block);
            synth->render_left = SYNTH_SUBFRAME;
        }
        count = frames < synth->render_left ? frames : synth->render_left;
        from = synth->render_block + 2 * (SYNTH_SUBFRAME - synth->render_left);
        memcpy(out, from, (size_t)count * 2 * sizeof(int16_t));
        out += 2 * count;
        frames -= count;
        synth->render_left -= count;
    }
}
