/* The port's sound: the game's three sample banks, the synthesizer that plays them, set up from the ROM, and where its
 * sound goes (the sound device, a WAV file) (src/audio/sound.c). C and C++.
 *
 * The music player (libmus's work, src/audio/music.c) drives it: once a retrace it runs a tick of the player with
 * sound_tick, and the player's voice calls come here as n_audio's six calls (sound_voice_*). */
#ifndef FM_SOUND_H
#define FM_SOUND_H

#include <stddef.h>
#include <stdint.h>

#include "audio/sound_bank.h"
#include "audio/synth.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SOUND_BANK_SONGS 0
#define SOUND_BANK_EFFECTS 1
#define SOUND_BANK_JINGLES 2
#define SOUND_BANKS 3

/* libmus's reverb tables (ChangeCustomEffect, func_8002AE10): 6, of which the game uses the big room, table 2. */
#define SOUND_EFFECT_TABLES 6
#define SOUND_EFFECT_BIG_ROOM 2

/* Reads the banks, n_eqpower, the microcode's resampling filter and libmus's reverb tables from rom, which must stay
 * loaded, and sets up the synthesizer with the big room. Returns 0, or -1 with a message on stderr. */
int sound_start(const uint8_t *rom, size_t rom_size);
void sound_end(void);
int sound_started(void);

/* NULL before sound_start. sound_bank_at_waves: the bank whose samples start at that ROM address (the wbk of the game's
 * MusInitialize and MusPtrBankInitialize calls), or NULL. */
const SoundBank *sound_bank(int which);
const SoundBank *sound_bank_at_waves(uint32_t waves_rom);
Synth *sound_synth(void);

/* func_8002AE10: below SOUND_EFFECT_TABLES the reverb becomes that table, its line cleared, and the answer is 0; else
 * nothing changes and the answer is 1. -1: a table the synthesizer cannot run (the chorus and the flange). */
int sound_change_effect(int number);

/* A tick of the player: player runs between synth_tick_begin and synth_tick_end, which it tells the time to its next
 * tick in microseconds. Before sound_start it only runs the player. */
void sound_tick(int32_t (*player)(void *context), void *context);

/* n_audio's six calls, on the synthesizer's voices (src/audio/synth.h says what each does). sound_voice_start plays the
 * wave `index` of the bank whose samples start at samples_rom. Nothing happens before sound_start. */
void sound_voice_start(int voice, uint32_t samples_rom, uint32_t index);
void sound_voice_stop(int voice);
void sound_voice_set_volume(int voice, int16_t volume, int32_t time_us);
void sound_voice_set_pan(int voice, uint8_t pan);
void sound_voice_set_pitch(int voice, float ratio);
void sound_voice_set_fxmix(int voice, uint8_t fxmix);

/* Where the sound goes: the sound device (src/audio/sound_output.cpp sets it; NULL: none) and, besides, a 16-bit
 * stereo WAV file at SYNTH_RATE (sound_capture_start; 0 or -1). Without either, the sound is made and thrown away. */
void sound_set_output(SynthOutput output, void *context);
int sound_capture_start(const char *path);
void sound_capture_stop(void);

/* The tables sound_start reads, here for the tests. */
int sound_read_eqpower(const uint8_t *rom, size_t rom_size, int16_t window[SYNTH_EQPOWER_WINDOW]);
int sound_read_resample(const uint8_t *rom, size_t rom_size, int16_t resample[256]);
int sound_read_effect(const uint8_t *rom, size_t rom_size, int number, SynthReverb *reverb);

#ifdef __cplusplus
}
#endif

#endif
