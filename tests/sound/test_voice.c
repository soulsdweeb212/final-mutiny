/* The Sound Test's voice (src/audio/sound_test_voice.c) on the game's sound banks from the ROM. The sound goes into
 * memory: no sound device, no window. It checks:
 * - notes: in every bank, the note that a sample starts at plays it within half a semitone of how it was recorded, or
 *   is the nearest note there is;
 * - play: effect sample 0 at full volume, all to the left and dry is heard on the left, is silent on the right, and is
 *   sample for sample what the synthesizer makes of the same values given to it directly;
 * - update: with nothing changed the synthesizer gets no call, so its pool of updates, which the game's music shares,
 *   stays as it was; a changed volume is one call, and so is each other value;
 * - play again: a sample played a second time sounds as it did the first time;
 * - pause: while no sound is made, neither Play nor changed values take the updates that the game's music needs, and
 *   the last change is sent when the sound goes on;
 * - playing: a voice that another sample has taken is not the Sound Test's any more;
 * - stop: nothing is heard after the sub-frame that follows the stop's own.
 * Without the ROM it is skipped (77).
 *
 * Controls (one argument), each a fault the test must report:
 *   every-draw  every value sent at every picture, as Turnbuckle Dive's window does: "FAIL: an unchanged Sound Test
 *               sent updates"
 *   no-tune     the pitch worked out without the sample's tuning: "FAIL: the recorded note" */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio/sound.h"
#include "audio/sound_test_voice.h"
#include "rom.h"

#define SKIPPED 77
#define RENDERED_SUBFRAMES 8
#define RENDERED_FRAMES (RENDERED_SUBFRAMES * SYNTH_SUBFRAME)
#define ALL_LEFT 0
#define MIDDLE 64
#define NOT_SENT (-1)

static int g_failed;
static const char *g_control = "";

static int is_control(const char *name) {
    return strcmp(g_control, name) == 0;
}

static void check(int ok, const char *what) {
    if (!ok) {
        printf("FAIL: %s\n", what);
        g_failed = 1;
    }
}

/* ---- The notes ---- */

static float pitch_of(const SoundWave *wave, int note) {
    SoundWave untuned = *wave;

    if (is_control("no-tune")) {
        untuned.tune = 0.0f;
        return sound_test_pitch(&untuned, note);
    }
    return sound_test_pitch(wave, note);
}

static void check_notes(void) {
    const float half_semitone_up = powf(2.0f, 0.5f / 12.0f) + 1e-4f;
    const float half_semitone_down = 1.0f / half_semitone_up;
    uint32_t samples = 0;
    uint32_t clamped = 0;
    uint32_t wrong = 0;
    int which;

    for (which = 0; which < SOUND_BANKS; which++) {
        const SoundBank *bank = sound_bank(which);
        uint32_t i;

        for (i = 0; i < bank->count; i++) {
            const SoundWave *wave = &bank->waves[i];
            const int note = sound_test_recorded_note(wave);
            const float pitch = pitch_of(wave, note);
            const int at_end = note == 0 || note == SOUND_TEST_MOST;

            samples++;
            clamped += at_end;
            if (!at_end && (pitch < half_semitone_down || pitch > half_semitone_up)) {
                wrong++;
            }
        }
    }
    printf("notes: %u samples in %d banks, %u at the first or last note, %u not as recorded\n", samples, SOUND_BANKS,
           clamped, wrong);
    check(samples > 0 && clamped < samples, "the banks have samples with a recorded note");
    check(wrong == 0, "the recorded note plays each sample as it was recorded");
}

/* ---- The voice ---- */

typedef struct {
    int16_t samples[RENDERED_FRAMES * 2];
} Rendered;

static void render(Synth *synth, Rendered *out) {
    synth_render(synth, out->samples, RENDERED_FRAMES);
}

/* The synthesizer as sound_start sets it up, started again so that nothing from the check before is heard. */
static Synth *fresh_synth(const Rom *rom) {
    sound_end();
    if (sound_start(rom->data, rom->size) != 0) {
        printf("FAIL: sound_start\n");
        exit(1);
    }
    return sound_synth();
}

static const SoundWave *effect_wave(int sample) {
    return &sound_bank(SOUND_BANK_EFFECTS)->waves[sample];
}

static int loudest(const Rendered *rendered, int side, int first_frame) {
    int most = 0;
    int i;

    for (i = first_frame; i < RENDERED_FRAMES; i++) {
        const int sample = abs(rendered->samples[2 * i + side]);

        most = sample > most ? sample : most;
    }
    return most;
}

static void check_play(const Rom *rom) {
    static Rendered from_sound_test;
    static Rendered from_synth;
    SoundTestSettings settings = { SOUND_BANK_EFFECTS, 0, 0, SOUND_TEST_MOST, ALL_LEFT, 0 };
    Synth *synth = fresh_synth(rom);
    const SoundWave *wave = effect_wave(0);
    float pitch;

    settings.note = sound_test_recorded_note(wave);
    check(!sound_test_playing(synth, NULL), "nothing plays before the first play");
    sound_test_play(synth, wave, &settings);
    render(synth, &from_sound_test);
    check(sound_test_playing(synth, wave), "the sample plays");
    check(!sound_test_playing(synth, effect_wave(1)), "a voice with another sample is not the Sound Test's");

    synth = fresh_synth(rom);
    wave = effect_wave(0);
    pitch = (float)pow(2.0, ((double)settings.note + wave->tune) / 12.0);
    synth_voice_start(synth, SYNTH_VOICES - 1, wave, pitch, 32767, ALL_LEFT, 0, 0);
    render(synth, &from_synth);

    printf("play: effect sample 0 at note %d, loudest left %d, right %d\n", settings.note,
           loudest(&from_sound_test, 0, 0), loudest(&from_sound_test, 1, 0));
    check(loudest(&from_sound_test, 0, 0) > 0, "the left side is heard");
    check(loudest(&from_sound_test, 1, 0) == 0, "the right side is silent");
    check(memcmp(&from_sound_test, &from_synth, sizeof(from_synth)) == 0,
          "the sound is what the synthesizer makes of the same values");
}

static int free_updates(const Synth *synth) {
    const SynthUpdate *update;
    int count = 0;

    for (update = synth->free_updates; update != NULL; update = update->next) {
        count++;
    }
    return count;
}

/* One picture of the window: what it sends to the synthesizer. */
static int draw(Synth *synth, const SoundWave *wave, const SoundTestSettings *wanted, SoundTestSettings *sent) {
    if (is_control("every-draw")) {
        sent->note = NOT_SENT;
        sent->volume = NOT_SENT;
        sent->pan = NOT_SENT;
        sent->reverb = NOT_SENT;
    }
    return sound_test_update(synth, wave, wanted, sent);
}

static void check_update(const Rom *rom) {
    SoundTestSettings wanted = { SOUND_BANK_EFFECTS, 0, 0, 100, MIDDLE, 0 };
    SoundTestSettings sent;
    Synth *synth = fresh_synth(rom);
    const SoundWave *wave = effect_wave(0);
    int before;
    int calls;

    wanted.note = sound_test_recorded_note(wave);
    sent = wanted;
    sound_test_play(synth, wave, &wanted);
    before = free_updates(synth);
    calls = draw(synth, wave, &wanted, &sent);
    check(calls == 0 && free_updates(synth) == before, "an unchanged Sound Test sent updates");

    wanted.volume = 50;
    before = free_updates(synth);
    calls = draw(synth, wave, &wanted, &sent);
    check(calls == 1 && free_updates(synth) == before - 1, "a changed volume is one update");
    calls = draw(synth, wave, &wanted, &sent);
    check(calls == 0, "a changed volume is sent once");

    wanted.note++;
    wanted.pan = ALL_LEFT;
    wanted.reverb = 20;
    calls = draw(synth, wave, &wanted, &sent);
    check(calls == 3, "a changed note, pan and reverb are one update each");
    wanted.sample = 1;
    calls = draw(synth, effect_wave(1), &wanted, &sent);
    check(calls == 1, "another sample's tuning is one update");
    check(synth->updates_lost == 0, "no update is lost");
}

/* A sample played again sounds as it did the first time, with nothing left of the first. */
static void check_play_again(const Rom *rom) {
    static Rendered first;
    static Rendered again;
    SoundTestSettings settings = { SOUND_BANK_EFFECTS, 0, 0, SOUND_TEST_MOST, MIDDLE, 0 };
    Synth *synth = fresh_synth(rom);
    const SoundWave *wave = effect_wave(0);

    settings.note = sound_test_recorded_note(wave) - 5;
    sound_test_play(synth, wave, &settings);
    render(synth, &first);
    sound_test_play(synth, wave, &settings);
    render(synth, &again);
    check(memcmp(&first, &again, sizeof(first)) == 0, "a sample played again sounds the same");
}

/* While the game is paused no sound is made, and no update comes back to the pool. */
static void check_pause(const Rom *rom) {
    static Rendered sound;
    SoundTestSettings wanted = { SOUND_BANK_EFFECTS, 0, 0, 0, MIDDLE, 0 };
    SoundTestSettings sent;
    Synth *synth = fresh_synth(rom);
    const SoundWave *wave = effect_wave(0);
    int i;

    wanted.note = sound_test_recorded_note(wave);
    sent = wanted;
    for (i = 0; i < SYNTH_UPDATES; i++) {
        sound_test_play(synth, wave, &wanted);
    }
    check(synth->updates_lost == 0, "pressing Play while the game is paused loses no update");
    check(!sound_test_play(synth, wave, &wanted), "too many plays in a pause are refused");
    render(synth, &sound);
    check(sound_test_play(synth, wave, &wanted), "the sample can be played again when the game goes on");
    render(synth, &sound);
    for (i = 1; i <= 2 * SYNTH_UPDATES; i++) {
        wanted.volume = i % SOUND_TEST_MOST;
        draw(synth, wave, &wanted, &sent);
    }
    printf("pause: %d of %d updates free after %d changes of the volume\n", free_updates(synth), SYNTH_UPDATES,
           2 * SYNTH_UPDATES);
    check(synth->updates_lost == 0 && free_updates(synth) >= SOUND_TEST_LEAVES_FREE - 1,
          "the changes made while the game is paused leave room for the game's music");
    render(synth, &sound);
    draw(synth, wave, &wanted, &sent);
    check(sent.volume == wanted.volume, "the last change is sent when the game goes on");
}

static void check_stop(const Rom *rom) {
    static Rendered playing;
    static Rendered stopped;
    SoundTestSettings settings = { SOUND_BANK_EFFECTS, 0, 0, SOUND_TEST_MOST, MIDDLE, 0 };
    Synth *synth = fresh_synth(rom);
    const SoundWave *wave = effect_wave(0);

    settings.note = sound_test_recorded_note(wave);
    sound_test_play(synth, wave, &settings);
    render(synth, &playing);
    check(loudest(&playing, 0, RENDERED_FRAMES - SYNTH_SUBFRAME) > 0, "the sample still plays when it is stopped");
    sound_test_stop(synth);
    render(synth, &stopped);
    check(loudest(&stopped, 0, 2 * SYNTH_SUBFRAME) == 0 && loudest(&stopped, 1, 2 * SYNTH_SUBFRAME) == 0,
          "nothing is heard after the stop");
    check(!sound_test_playing(synth, wave), "a stopped sample does not play");
}

int main(int argc, char **argv) {
    Rom rom;
    const char *path = rom_find(NULL);
    RomStatus status;

    if (argc > 1) {
        g_control = argv[1];
    }
    status = rom_load(path, &rom);
    if (status == ROM_NOT_FOUND) {
        printf("SKIP: no ROM found (set FM_ROM to your ROM)\n");
        return SKIPPED;
    }
    if (status != ROM_OK) {
        printf("FAIL: ROM %s: %s\n", path, rom_status_text(status));
        rom_free(&rom);
        return 1;
    }
    fresh_synth(&rom);
    check_notes();
    check_play(&rom);
    check_update(&rom);
    check_play_again(&rom);
    check_pause(&rom);
    check_stop(&rom);
    sound_end();
    rom_free(&rom);
    printf("sound_test_voice: %s\n", g_failed ? "FAILED" : "passed");
    return g_failed;
}
