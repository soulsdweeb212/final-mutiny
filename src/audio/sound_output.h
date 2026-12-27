/* The synthesizer's sound to the sound device (src/audio/sound_output.cpp). C++.
 * Adapted from Turnbuckle Dive's src/audio/sound_output.h (MIT, Copyright (c) 2026 soulsdweeb212). */
#ifndef FM_SOUND_OUTPUT_H
#define FM_SOUND_OUTPUT_H

#include <memory>

namespace Ship {
class Context;
}

namespace fm {

// Hands the synthesizer's sound (src/audio/sound.h) to the audio player of LibUltraShip's context from now on. Returns
// false when the program has no working sound device (the sound is then made and thrown away).
bool OpenSoundOutput(const std::shared_ptr<Ship::Context>& ctx);
void CloseSoundOutput();

// While muted, the synthesizer's sound is thrown away instead of played: the synthesizer and the music run on as
// before, so the game's sound is where it would be when the mute ends. The Match Inspector's slow motion mutes it
// (src/dev/match_inspector.h).
void MuteSoundOutput(bool muted);

} // namespace fm

#endif
