// The synthesizer's sound to the sound device (src/audio/sound_output.h): LibUltraShip's audio player, opened at the
// synthesizer's rate (src/context.cpp), which converts it to the device's own.
//
// The synthesizer makes its sound as the game's retraces come, 480 samples a retrace on average, which is what the
// device plays in that time. Each sub-frame goes to the player at once. When the player has run dry (at the start,
// or after the game was held up), a little silence goes first, to bring it back to its "desired buffered" amount, so
// that the sound does not break up at every frame; when the PC's clock and the device's drift apart the other way,
// the player itself drops what comes past its limit.
//
// Adapted from Turnbuckle Dive's src/audio/sound_output.cpp (MIT, Copyright (c) 2026 soulsdweeb212).
#include "audio/sound_output.h"

#include <cstdint>
#include <vector>

#include "ship/audio/Audio.h"
#include "ship/core/Context.h"

extern "C" {
#include "audio/sound.h"
}

namespace {

std::shared_ptr<Ship::AudioPlayer> sPlayer;
bool sMuted = false; // set and read on the game's thread, which makes the sound

void PlaySubFrame(void* context, const int16_t* samples, int frames) {
    (void)context;
    if (sMuted || sPlayer == nullptr || !sPlayer->IsInitialized()) {
        return;
    }
    const int32_t queued = sPlayer->Buffered();
    if (queued == 0) {
        const int32_t silenceFrames = sPlayer->GetDesiredBuffered() - frames;
        if (silenceFrames > 0) {
            std::vector<int16_t> silence(static_cast<size_t>(silenceFrames) * 2, 0);
            sPlayer->Play(reinterpret_cast<const uint8_t*>(silence.data()), silence.size() * sizeof(int16_t));
        }
    }
    const size_t bytes = static_cast<size_t>(frames) * 2 * sizeof(int16_t);
    sPlayer->Play(reinterpret_cast<const uint8_t*>(samples), bytes);
}

} // namespace

namespace fm {

bool OpenSoundOutput(const std::shared_ptr<Ship::Context>& ctx) {
    std::shared_ptr<Ship::Audio> audio = nullptr;
    if (ctx != nullptr) {
        audio = ctx->GetChildren().GetFirst<Ship::Audio>();
    }
    sPlayer = audio != nullptr ? audio->GetAudioPlayer() : nullptr;
    if (sPlayer == nullptr || !sPlayer->IsInitialized()) {
        sPlayer = nullptr;
        return false;
    }
    sound_set_output(PlaySubFrame, nullptr);
    return true;
}

void CloseSoundOutput() {
    sound_set_output(nullptr, nullptr);
    sPlayer = nullptr;
}

void MuteSoundOutput(bool muted) {
    sMuted = muted;
}

} // namespace fm
