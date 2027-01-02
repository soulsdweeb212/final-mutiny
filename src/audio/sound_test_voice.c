/* The Sound Test's voice (src/audio/sound_test_voice.h).
 * Adapted from Turnbuckle Dive's src/dev/sound_test.cpp (MIT, Copyright (c) 2026 soulsdweeb212). */
#include "audio/sound_test_voice.h"

#include <math.h>

#define SEMITONES_IN_OCTAVE 12.0f
#define SYNTH_FULL_VOLUME 32767
#define AT_ONCE 0 /* a volume's ramp, in microseconds */

int sound_test_recorded_note(const SoundWave *wave) {
    const long note = lroundf(-wave->tune);

    if (note < 0) {
        return 0;
    }
    if (note > SOUND_TEST_MOST) {
        return SOUND_TEST_MOST;
    }
    return (int)note;
}

float sound_test_pitch(const SoundWave *wave, int note) {
    const float semitones = (float)note + wave->tune;

    return powf(2.0f, semitones / SEMITONES_IN_OCTAVE);
}

int16_t sound_test_volume(int volume) {
    return (int16_t)(volume * SYNTH_FULL_VOLUME / SOUND_TEST_MOST);
}

static int enough_updates_free(const Synth *synth) {
    const SynthUpdate *update = synth->free_updates;
    int count = 0;

    while (update != NULL && count < SOUND_TEST_LEAVES_FREE) {
        update = update->next;
        count++;
    }
    return count == SOUND_TEST_LEAVES_FREE;
}

int sound_test_play(Synth *synth, const SoundWave *wave, const SoundTestSettings *settings) {
    const float pitch = sound_test_pitch(wave, settings->note);
    const int16_t volume = sound_test_volume(settings->volume);

    if (!enough_updates_free(synth)) {
        return 0;
    }
    /* The voice may have a sample, which the synthesizer wants stopped first, as the music library does it. */
    synth_voice_stop(synth, SOUND_TEST_VOICE);
    synth_voice_start(synth, SOUND_TEST_VOICE, wave, pitch, volume, settings->pan, settings->reverb, AT_ONCE);
    return 1;
}

void sound_test_stop(Synth *synth) {
    synth_voice_stop(synth, SOUND_TEST_VOICE);
}

int sound_test_playing(const Synth *synth, const SoundWave *started) {
    if (started == NULL || !synth_voice_playing(synth, SOUND_TEST_VOICE)) {
        return 0;
    }
    return synth->voice[SOUND_TEST_VOICE].wave == started;
}

int sound_test_update(Synth *synth, const SoundWave *wave, const SoundTestSettings *wanted, SoundTestSettings *sent) {
    /* Another sample has another tuning, so the same note is another pitch. */
    const int other_sample = wanted->bank != sent->bank || wanted->sample != sent->sample;
    int calls = 0;

    if (!enough_updates_free(synth)) {
        return 0;
    }
    if (other_sample || wanted->note != sent->note) {
        synth_voice_set_pitch(synth, SOUND_TEST_VOICE, sound_test_pitch(wave, wanted->note));
        calls++;
    }
    if (wanted->volume != sent->volume) {
        synth_voice_set_volume(synth, SOUND_TEST_VOICE, sound_test_volume(wanted->volume), AT_ONCE);
        calls++;
    }
    if (wanted->pan != sent->pan) {
        synth_voice_set_pan(synth, SOUND_TEST_VOICE, wanted->pan);
        calls++;
    }
    if (wanted->reverb != sent->reverb) {
        synth_voice_set_fxmix(synth, SOUND_TEST_VOICE, wanted->reverb);
        calls++;
    }
    *sent = *wanted;
    return calls;
}
