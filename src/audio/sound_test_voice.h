/* What the Sound Test window (src/dev/sound_test.h) does to the synthesizer: it plays one sample of the game's banks on
 * a voice, and passes on what is changed while it plays (src/audio/sound_test_voice.c). Apart from the window, so that
 * a test can run it without one. C and C++.
 * Adapted from Turnbuckle Dive's src/dev/sound_test.cpp (MIT, Copyright (c) 2026 soulsdweeb212). */
#ifndef FM_SOUND_TEST_VOICE_H
#define FM_SOUND_TEST_VOICE_H

#include <stdint.h>

#include "audio/synth.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The voice it plays on: the last, which the music player hands out last. */
#define SOUND_TEST_VOICE (SYNTH_VOICES - 1)

/* The note, volume, pan and reverb go from 0 to this. */
#define SOUND_TEST_MOST 127

typedef struct SoundTestSettings {
    int bank;   /* SOUND_BANK_SONGS, SOUND_BANK_EFFECTS or SOUND_BANK_JINGLES (src/audio/sound.h) */
    int sample; /* its number in the bank */
    int note;
    int volume;
    int pan;    /* 0 left, 64 middle, 127 right */
    int reverb; /* how much goes to the reverb */
} SoundTestSettings;

/* The note that plays the sample as it was recorded, or the nearest that there is. */
int sound_test_recorded_note(const SoundWave *wave);

/* How many times as fast as recorded a note plays the sample, as the music library works it out (__MusIntSetPitch):
 * 2 to the power (note + the sample's tuning) / 12. The synthesizer stops at SYNTH_MAX_PITCH. */
float sound_test_pitch(const SoundWave *wave, int note);

/* The synthesizer's volume, 0 to 32767. */
int16_t sound_test_volume(int volume);

/* Every call takes one or more of the synthesizer's SYNTH_UPDATES updates, which the game's music needs too, until the
 * next sound is made, and while the game is paused none is. So the Sound Test sends nothing but a stop while fewer than
 * this many are free. The game itself has used at most 33 at a picture (the boot and the attract demo's match). */
#define SOUND_TEST_LEAVES_FREE 128

/* Starts the sample from its beginning. wave is the one that settings' bank and sample name. Returns 0, and starts
 * nothing, when too few updates are free. */
int sound_test_play(Synth *synth, const SoundWave *wave, const SoundTestSettings *settings);
void sound_test_stop(Synth *synth);

/* Whether the voice still plays started, the sample last given to sound_test_play (NULL: none). A game's sound that has
 * taken the voice since does not count. */
int sound_test_playing(const Synth *synth, const SoundWave *started);

/* Gives the voice what differs between wanted and sent, which then becomes equal to wanted, and returns how many calls
 * that took. When too few updates are free it sends nothing and leaves sent as it is, for a later picture. */
int sound_test_update(Synth *synth, const SoundWave *wave, const SoundTestSettings *wanted, SoundTestSettings *sent);

#ifdef __cplusplus
}
#endif

#endif
