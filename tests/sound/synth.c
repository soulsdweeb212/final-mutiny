/* The synthesizer (src/audio/synth.c), with the game's banks, pan gains, resampling filter and big room from the ROM
 * (src/audio/sound.c). It checks:
 * - pitch 1: a voice all to the left and dry gives the sample as decoded through the resampler's filter (which mixes in
 *   each sample's neighbours a little even at pitch 1), three samples late, scaled by its volume once its ramp of no
 *   time is over (the microcode steps the level every sample, by an eighth of the rate: 8 samples); the right is silent;
 * - loop: a looping sample goes round its loop with no seam: after the loop's end the output is the loop's start again;
 * - known pitches: at pitch 0.5 a sample lasts twice as long, at 2 half as long;
 * - pan: all to the left leaves the right silent, the middle gives both sides the same;
 * - ramp: a volume that falls to 0 over a frame time (16666 microseconds) takes 552 samples, three sub-frames;
 * - fall: during that fall the level steps at every sample, as the microcode's envelope mixer does (n_audio's rate is
 *   per 8 samples; the microcode adds an eighth of it each sample), not once every 8 samples;
 * - reverb: a sound sent all to it comes out the same on both sides, and fuller once its delays have gone by;
 * - tick: a voice started in the player's tick due at sample 480 starts at sample 552: libmus's first audio frame (736
 *   samples) holds that tick, and n_audio's envelope mixer takes the start at the end of the sub-frame at 368, the one
 *   the tick's time falls on the far half of;
 * - stress: odd values on every call for 3000 ticks (check_stress says which).
 * Without the ROM it is skipped (77).
 *
 * Controls (one argument), each a fault the test must report:
 *   no-loop  the looping sample's loop taken away: "FAIL: loop"
 *   pitch    pitch 1 played where 2 is asked: "FAIL: pitch 2"
 *   late     the voice started a tick later: "FAIL: tick: "
 *   pan      pan 127 where 0 is asked: "FAIL: pan 0"
 *   steps    the fall's level held for 8 samples at a time: "FAIL: fall" */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio/sound.h"
#include "rom.h"

#define SKIPPED 77
#define FRAME_US 16666 /* libmus's tick, D_8008D298 */
#define RAMP_IN 8       /* samples a volume of no time takes to reach its level */

static int g_failed;
static const char *g_control = "";
static const uint8_t *g_rom;
static size_t g_rom_size;
static int16_t g_eqpower[SYNTH_EQPOWER_WINDOW];
static int16_t g_resample[256];
static SynthReverb g_big_room;
static Synth g_synth;

#define CHECK(cond, ...)                                                                                               \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            printf("FAIL: " __VA_ARGS__);                                                                              \
            printf("\n");                                                                                              \
            g_failed = 1;                                                                                              \
        }                                                                                                              \
    } while (0)

static int is_control(const char *name) {
    return strcmp(g_control, name) == 0;
}

/* A fresh synthesizer for each check, so that none hears another's reverb. */
static Synth *fresh(void) {
    synth_free(&g_synth);
    if (synth_init(&g_synth, g_rom, g_rom_size, g_eqpower, g_resample, &g_big_room, 8000) != 0) {
        printf("FAIL: synth_init\n");
        exit(1);
    }
    return &g_synth;
}

/* Renders voice 0 until it ends (at most `limit` frames) into a new buffer; returns the number of frames it played. */
static int16_t *play(Synth *synth, int limit, int *frames) {
    int16_t *out = calloc((size_t)limit * 2, sizeof(int16_t));
    int done = 0;

    synth_render(synth, out, 1);
    done = 1;
    /* A sub-frame is made at once and handed out as asked: what is left of the voice's last one is played too. */
    while (done < limit && (synth_voice_playing(synth, 0) || synth->render_left > 0)) {
        int step = synth->render_left > 0 ? synth->render_left : SYNTH_SUBFRAME;

        if (step > limit - done) {
            step = limit - done;
        }

        synth_render(synth, out + 2 * done, step);
        done += step;
    }
    *frames = done;
    return out;
}

static const SoundWave *first_wave(const SoundBank *bank, int looping) {
    uint32_t i;

    for (i = 0; i < bank->count; i++) {
        const SoundWave *wave = &bank->waves[i];

        if (wave->has_loop == looping && sound_wave_samples(wave) > 4000 &&
            (!looping || wave->loop_end - wave->loop_start > 1000)) {
            return wave;
        }
    }
    return NULL;
}

/* What the resampler makes at pitch 1 from the samples it reads, seq[0..n): output i is the four samples before seq[i]
 * through the filter's first row (the samples before the first are 0). */
static int16_t filtered(const Synth *synth, const int16_t *seq, uint32_t n, uint32_t i) {
    const int16_t *w = synth->resample[0];
    int32_t x[4];
    int32_t sum;
    int k;

    for (k = 0; k < 4; k++) {
        int64_t j = (int64_t)i - 4 + k;

        x[k] = (j >= 0 && j < (int64_t)n) ? seq[j] : 0;
    }
    sum = (x[0] * w[0] + x[1] * w[1] + x[2] * w[2] + x[3] * w[3]) >> 15;
    return (int16_t)(sum < -32768 ? -32768 : sum > 32767 ? 32767 : sum);
}

static void check_exact(const SoundWave *wave) {
    Synth *synth = fresh();
    uint32_t n = sound_wave_samples(wave);
    int16_t *decoded = malloc(n * sizeof(int16_t));
    int16_t *out;
    int frames;
    uint32_t i;
    uint32_t bad = 0;

    sound_wave_decode(wave, g_rom, g_rom_size, decoded);
    synth_voice_start(synth, 0, wave, 1.0f, 32767, 0, 0, 0);
    out = play(synth, (int)n + 64, &frames);
    for (i = RAMP_IN; i < (uint32_t)frames; i++) {
        /* Full volume (its square, 32766), all to the left (n_eqpower[0], 32767) and dry (32767): up to 4 less. */
        if (abs(out[2 * i] - filtered(synth, decoded, n, i)) > 4 || out[2 * i + 1] != 0) {
            bad++;
        }
    }
    printf("pitch 1: %d samples, %u differ\n", frames, (unsigned)bad);
    CHECK(frames >= (int)n, "pitch 1: the voice stopped after %d of %u samples", frames, (unsigned)n);
    CHECK(bad == 0, "pitch 1: %u of %d samples differ from the decoded sample", (unsigned)bad, frames);
    free(out);
    free(decoded);
}

static void check_loop(const SoundWave *wave) {
    Synth *synth = fresh();
    SoundWave copy = *wave;
    uint32_t n = sound_wave_samples(wave);
    uint32_t length = wave->loop_end - wave->loop_start;
    uint32_t total = wave->loop_end + 2 * length;
    int16_t *decoded = malloc(n * sizeof(int16_t));
    int16_t *seq = malloc((total + 4) * sizeof(int16_t));
    int16_t *out;
    int frames;
    uint32_t i;
    uint32_t bad = 0;

    if (is_control("no-loop")) {
        copy.has_loop = 0;
    }
    sound_wave_decode(wave, g_rom, g_rom_size, decoded);
    for (i = 0; i < total + 4; i++) {
        seq[i] = i < wave->loop_end ? decoded[i] : decoded[wave->loop_start + (i - wave->loop_end) % length];
    }
    synth_voice_start(synth, 0, &copy, 1.0f, 32767, 0, 0, 0);
    out = play(synth, (int)total, &frames);
    for (i = wave->loop_end; i < (uint32_t)frames; i++) {
        if (abs(out[2 * i] - filtered(synth, seq, total + 4, i)) > 4) {
            bad++;
        }
    }
    printf("loop: %u..%u, %d samples, %u differ after the loop's end\n", (unsigned)wave->loop_start,
           (unsigned)wave->loop_end, frames, (unsigned)bad);
    CHECK(frames == (int)total, "loop: a looping sample stopped after %d samples", frames);
    CHECK(bad == 0, "loop: %u samples after the loop's end are not the loop's again", (unsigned)bad);
    free(out);
    free(seq);
    free(decoded);
}

static void check_pitch(const SoundWave *wave) {
    static const float pitches[] = { 0.5f, 2.0f };
    uint32_t n = sound_wave_samples(wave);
    int k;

    for (k = 0; k < 2; k++) {
        Synth *synth = fresh();
        float asked = pitches[k];
        float played = (asked == 2.0f && is_control("pitch")) ? 1.0f : asked;
        double expected = n / (asked > SYNTH_MAX_PITCH ? SYNTH_MAX_PITCH : asked);
        int frames;
        int16_t *out;

        synth_voice_start(synth, 0, wave, played, 32767, 64, 0, 0);
        out = play(synth, (int)n * 3, &frames);
        printf("pitch %.1f: %d samples, expected about %.0f\n", asked, frames, expected);
        /* The voice ends within the sub-frame after its last sample. */
        CHECK(fabs(frames - expected) <= SYNTH_SUBFRAME + 4, "pitch %.1f: %d samples, expected about %.0f", asked,
              frames, expected);
        free(out);
    }
}

static void check_pan(const SoundWave *wave) {
    Synth *synth = fresh();
    int frames;
    int i;
    int unequal = 0;
    int right_heard = 0;
    int left_heard = 0;
    int16_t *out;

    synth_voice_start(synth, 0, wave, 1.0f, 32767, 64, 0, 0);
    out = play(synth, 4000, &frames);
    for (i = 0; i < frames; i++) {
        /* n_eqpower[64] and n_eqpower[63] differ slightly; the middle is 64. */
        if (abs(out[2 * i] - out[2 * i + 1]) > abs(out[2 * i]) / 50 + 2) {
            unequal++;
        }
    }
    CHECK(unequal == 0, "pan 64: %d samples differ between the sides", unequal);
    free(out);
    synth = fresh();
    synth_voice_start(synth, 0, wave, 1.0f, 32767, is_control("pan") ? 127 : 0, 0, 0);
    out = play(synth, 4000, &frames);
    for (i = 0; i < frames; i++) {
        right_heard += out[2 * i + 1] != 0;
        left_heard += out[2 * i] != 0;
    }
    printf("pan: 64 %d unequal; 0 left %d right %d samples heard\n", unequal, left_heard, right_heard);
    CHECK(right_heard == 0 && left_heard > 0, "pan 0: the right has %d samples heard, the left %d", right_heard,
          left_heard);
    free(out);
}

/* A voice at full volume is told to fall to 0 over a frame time: n_audio makes that 480 samples (rounded to 16) and the
 * envelope mixer whole sub-frames, 552. The fall starts at the next sub-frame; it is not over before its last 8. */
static void check_ramp(const SoundWave *wave) {
    Synth *synth = fresh();
    int16_t *out = calloc(4 * SYNTH_SUBFRAME * 2, sizeof(int16_t));
    int last_heard = -1;
    int i;

    synth_voice_start(synth, 0, wave, 1.0f, 32767, 0, 0, 0);
    synth_render(synth, out, SYNTH_SUBFRAME);
    synth_voice_set_volume(synth, 0, 0, FRAME_US);
    synth_render(synth, out, 4 * SYNTH_SUBFRAME);
    for (i = 0; i < 4 * SYNTH_SUBFRAME; i++) {
        if (abs(out[2 * i]) > 2) {
            last_heard = i;
        }
    }
    printf("ramp: %d samples (ramp of %d)\n", last_heard + 1, synth_time_to_samples(FRAME_US));
    CHECK(synth_time_to_samples(FRAME_US) == 480, "ramp: a frame time is %d samples, not 480",
          synth_time_to_samples(FRAME_US));
    CHECK(last_heard >= 3 * SYNTH_SUBFRAME - 16 && last_heard < 3 * SYNTH_SUBFRAME,
          "ramp: the voice is heard until sample %d of the fall, expected the end of the third sub-frame", last_heard);
    free(out);
}

/* The fall of check_ramp at pitch 1, all to the left and dry, against the sample through the resampler's filter: their
 * ratio is the level heard. It falls about 59 of 32767 a sample; within each group of 8 samples the level between the
 * group's first and last loud samples must have fallen by at least half that a sample (only samples above 2000 are
 * looked at, where rounding is far smaller). Held for 8 samples, it would not have fallen at all. */
static void check_fall(const SoundWave *wave) {
    enum { FALL_START = 2 * SYNTH_SUBFRAME, FALL_LENGTH = 3 * SYNTH_SUBFRAME, TOTAL = FALL_START + FALL_LENGTH };
    Synth *synth = fresh();
    uint32_t n = sound_wave_samples(wave);
    int16_t *decoded = malloc(n * sizeof(int16_t));
    int16_t *out = calloc(TOTAL * 2, sizeof(int16_t));
    double level[TOTAL];
    int groups = 0;
    int fell = 0;
    int i;

    sound_wave_decode(wave, g_rom, g_rom_size, decoded);
    synth_voice_start(synth, 0, wave, 1.0f, 32767, 0, 0, 0);
    synth_render(synth, out, FALL_START);
    synth_voice_set_volume(synth, 0, 0, FRAME_US);
    synth_render(synth, out + 2 * FALL_START, FALL_LENGTH);
    for (i = 0; i < TOTAL; i++) {
        int16_t heard_unscaled = filtered(synth, decoded, n, (uint32_t)i);

        level[i] = abs(heard_unscaled) > 2000 ? (double)out[2 * i] / heard_unscaled : -1.0;
    }
    if (is_control("steps")) {
        for (i = FALL_START; i < TOTAL; i++) {
            if (i % 8 != 0 && level[i - i % 8] >= 0.0 && level[i] >= 0.0) {
                level[i] = level[i - i % 8];
            }
        }
    }
    for (i = FALL_START; i < TOTAL; i += 8) {
        int first = -1;
        int last = -1;
        int k;

        for (k = i; k < i + 8; k++) {
            if (level[k] > 0.05) {
                if (first < 0) {
                    first = k;
                }
                last = k;
            }
        }
        if (first >= 0 && last - first >= 4) {
            groups++;
            fell += level[first] - level[last] > (last - first) * 0.0009;
        }
    }
    printf("fall: the level fell within %d of %d groups of 8 samples\n", fell, groups);
    CHECK(groups >= 10 && fell * 10 >= groups * 9, "fall: the level fell within only %d of %d groups of 8 samples", fell,
          groups);
    free(out);
    free(decoded);
}

static void check_reverb(const SoundWave *wave) {
    Synth *synth = fresh();
    int frames;
    int i;
    int unequal = 0;
    int early = 0;
    int loudest = 0;
    int16_t *out;
    uint32_t delay = (uint32_t)-1;
    int s;

    /* The first section that gives output: until its output tap's delay, only the all-pass sections' feed-forward
     * parts are heard. */
    for (s = 0; s < synth->reverb.sections; s++) {
        if (synth->reverb.section[s].gain != 0 && synth->reverb.section[s].output < delay) {
            delay = synth->reverb.section[s].output;
        }
    }
    synth_voice_start(synth, 0, wave, 1.0f, 32767, 64, 127, 0);
    out = play(synth, 20000, &frames);
    for (i = 0; i < frames; i++) {
        int level = abs(out[2 * i]);

        if (i < (int)delay - SYNTH_SUBFRAME && level > early) {
            early = level;
        }
        if (level > loudest) {
            loudest = level;
        }
        if (out[2 * i] != out[2 * i + 1]) {
            unequal++;
        }
    }
    printf("reverb: loudest %d, before its delay %d, %d unequal\n", loudest, early, unequal);
    CHECK(loudest > 0, "reverb: no sound came out");
    CHECK(early * 2 < loudest, "reverb: as loud before its delay (%d) as after (%d)", early, loudest);
    CHECK(unequal == 0, "reverb: %d samples differ between the sides", unequal);
    free(out);
}

typedef struct {
    int16_t samples[8 * SYNTH_FRAME_LONG * 2];
    int frames;
} Captured;

static void capture(void *context, const int16_t *samples, int frames) {
    Captured *captured = context;
    int room = (int)(sizeof(captured->samples) / sizeof(captured->samples[0]) / 2) - captured->frames;
    int count = frames < room ? frames : room;

    memcpy(captured->samples + 2 * captured->frames, samples, (size_t)count * 2 * sizeof(int16_t));
    captured->frames += count;
}

/* The first sample of the wave played at pitch 1 that is heard (more than 2 either way), counted from its start. */
static int first_loud(const SoundWave *wave) {
    uint32_t n = sound_wave_samples(wave);
    int16_t *decoded = malloc(n * sizeof(int16_t));
    int found = -1;
    uint32_t i;

    sound_wave_decode(wave, g_rom, g_rom_size, decoded);
    for (i = 0; i < n + 4 && found < 0; i++) {
        if (abs(filtered(&g_synth, decoded, n, i)) > 2) {
            found = (int)i;
        }
    }
    free(decoded);
    return found;
}

static void check_tick(const SoundWave *wave) {
    static Captured captured;
    Synth *synth = fresh();
    int start_tick = is_control("late") ? 2 : 1;
    int expected = 552 + first_loud(wave);
    int first_heard = -1;
    int tick;
    int i;

    memset(&captured, 0, sizeof(captured));
    synth->output = capture;
    synth->output_context = &captured;
    for (tick = 0; tick < 6; tick++) {
        synth_tick_begin(synth);
        if (tick == start_tick) {
            synth_voice_set_pitch(synth, 0, 1.0f);
            synth_voice_set_pan(synth, 0, 0);
            synth_voice_set_fxmix(synth, 0, 0);
            synth_voice_set_volume(synth, 0, 32767, 0);
            synth_voice_play(synth, 0, wave);
        }
        synth_tick_end(synth, FRAME_US);
    }
    for (i = 0; i < captured.frames; i++) {
        if (abs(captured.samples[2 * i]) > 2) {
            first_heard = i;
            break;
        }
    }
    printf("tick: %d samples made in 6 ticks, the voice first heard at sample %d (expected %d)\n", captured.frames,
           first_heard, expected);
    CHECK(first_heard == expected, "tick: the voice was first heard at sample %d, expected %d (552 and the wave's "
          "first loud sample)", first_heard, expected);
    CHECK(captured.frames >= 4 * 480 && captured.frames <= 6 * 480, "tick: %d samples made in 6 ticks",
          captured.frames);
}

/* Every call with odd values, for 3000 ticks (50 seconds) on all voices, from all three banks: pitches above the
 * limit, pans past 127 (which read n_eqpower's neighbours), sends past 127, starts without stops and, in one tick, more
 * updates than n_audio's pool holds, which it drops. Under AddressSanitizer this shows the synthesizer reads and
 * writes nothing outside its own; here it checks that the sound keeps coming and that the lost updates are counted. */
static void check_stress(const SoundBank *const banks[3]) {
    static Captured captured;
    Synth *synth = fresh();
    uint32_t seed = 12345;
    int made = 0;
    int tick;

    synth->output = capture;
    synth->output_context = &captured;
    for (tick = 0; tick < 3000; tick++) {
        int calls = tick == 100 ? SYNTH_UPDATES + 50 : (int)(seed % 40);
        int c;

        synth_tick_begin(synth);
        for (c = 0; c < calls; c++) {
            int voice;
            int what;
            const SoundBank *bank;

            seed = seed * 1103515245u + 12345u;
            voice = (int)((seed >> 8) % SYNTH_VOICES);
            what = (int)((seed >> 16) % 6);
            bank = banks[(seed >> 4) % 3];
            switch (what) {
            case 0:
                synth_voice_play(synth, voice, &bank->waves[(seed >> 12) % bank->count]);
                break;
            case 1:
                synth_voice_stop(synth, voice);
                break;
            case 2:
                synth_voice_set_pitch(synth, voice, (float)((seed >> 10) % 300) / 100.0f);
                break;
            case 3:
                synth_voice_set_volume(synth, voice, (int16_t)((seed >> 9) % 32768), (int32_t)((seed >> 5) % 50000));
                break;
            case 4:
                synth_voice_set_pan(synth, voice, (int)((seed >> 11) % 256));
                break;
            default:
                synth_voice_set_fxmix(synth, voice, (int)((seed >> 13) % 256));
                break;
            }
        }
        synth_tick_end(synth, FRAME_US);
        made += captured.frames;
        captured.frames = 0;
    }
    printf("stress: %d samples made in 3000 ticks, %u updates lost\n", made, (unsigned)synth->updates_lost);
    CHECK(made > 2990 * 480 && made <= 3000 * 480, "stress: %d samples made in 3000 ticks", made);
    CHECK(synth->updates_lost > 0, "stress: a tick with more updates than the pool lost none");
}

int main(int argc, char **argv) {
    static const char *const controls[] = { "no-loop", "pitch", "late", "pan", "steps" };
    SoundBank effects;
    SoundBank songs;
    SoundBank jingles;
    const SoundWave *plain;
    const SoundWave *looping;
    Rom rom;
    RomStatus status;
    size_t c;

    if (argc > 1) {
        for (c = 0; c < sizeof(controls) / sizeof(controls[0]); c++) {
            if (strcmp(argv[1], controls[c]) == 0) {
                g_control = controls[c];
            }
        }
        if (g_control[0] == '\0') {
            printf("unknown control %s (no-loop, pitch, late, pan, steps)\n", argv[1]);
            return 2;
        }
    }
    status = rom_load(rom_find(NULL), &rom);
    if (status != ROM_OK) {
        printf("%s: skipped\n", status == ROM_NOT_FOUND ? "no ROM" : "not the supported ROM");
        if (status == ROM_WRONG_HASH) {
            rom_free(&rom);
        }
        return SKIPPED;
    }
    g_rom = rom.data;
    g_rom_size = rom.size;
    if (sound_read_eqpower(g_rom, g_rom_size, g_eqpower) != 0 || sound_read_resample(g_rom, g_rom_size, g_resample) != 0 ||
        sound_read_effect(g_rom, g_rom_size, SOUND_EFFECT_BIG_ROOM, &g_big_room) != 0 ||
        sound_bank_load(&effects, g_rom, g_rom_size, SOUND_BANK_EFFECTS_START, SOUND_BANK_EFFECTS_WAVES) != 0 ||
        sound_bank_load(&songs, g_rom, g_rom_size, SOUND_BANK_SONGS_START, SOUND_BANK_SONGS_WAVES) != 0 ||
        sound_bank_load(&jingles, g_rom, g_rom_size, SOUND_BANK_JINGLES_START, SOUND_BANK_JINGLES_WAVES) != 0) {
        printf("FAIL: the sound tables do not read\n");
        rom_free(&rom);
        return 1;
    }
    plain = first_wave(&effects, 0);
    looping = first_wave(&songs, 1);
    CHECK(plain != NULL && looping != NULL, "no sample to play");
    if (plain != NULL && looping != NULL) {
        check_exact(plain);
        check_loop(looping);
        check_pitch(plain);
        check_pan(plain);
        check_ramp(looping);
        check_fall(plain);
        check_reverb(plain);
        check_tick(looping);
    }
    {
        const SoundBank *const banks[3] = { &songs, &effects, &jingles };

        check_stress(banks);
    }
    synth_free(&g_synth);
    sound_bank_free(&effects);
    sound_bank_free(&songs);
    sound_bank_free(&jingles);
    rom_free(&rom);
    if (!g_failed) {
        printf("all synthesizer checks passed\n");
    }
    return g_failed;
}
