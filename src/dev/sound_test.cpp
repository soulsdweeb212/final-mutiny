// The Sound Test (src/dev/sound_test.h).
//
// The window starts each sample at the note that plays it as it was recorded, 48 for most. It never calls the game, and
// the game never asks the synthesizer what it plays, so the Sound Test changes the sound and nothing else. The sound is
// made at the game's retraces (src/audio/synth.h): while the game is paused, nothing is heard.
//
// Adapted from Turnbuckle Dive's src/dev/sound_test.cpp (MIT, Copyright (c) 2026 soulsdweeb212).
#include "dev/sound_test.h"

#include <array>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include <imgui.h>

#include "fast/Fast3dWindow.h"
#include "ship/config/ConsoleVariable.h"
#include "ship/core/Context.h"
#include "ship/debug/Console.h"
#include "ship/window/gui/Gui.h"
#include "ship/window/gui/GuiWindow.h"

extern "C" {
#include "audio/sound.h"
#include "audio/sound_test_voice.h"
#include "game.h"
}

namespace {

const ImVec2 kWindowSize(380.0f, 300.0f);

constexpr std::array<const char*, SOUND_BANKS> kBankNames = { "Songs", "Sound effects", "Jingles" };

// What the window starts with.
constexpr int kStartingNote = 48;
constexpr int kStartingVolume = 100;
constexpr int kMiddlePan = 64;
constexpr int kNoReverb = 0;

// What the window is for, the note of its "info" box.
constexpr const char* kNote =
    "A developer check of the port's synthesizer. It skips the game's code and plays the raw instrument and voice "
    "samples of the sound banks straight on the synthesizer, at the note, volume, pan and reverb you choose, so you "
    "can hear whether it sounds each sample right. The synthesizer makes its sound as the game runs, so nothing plays "
    "while the game is paused. The game's own songs and sounds are in Enhancements, Sound Player.";

// "info" in grey in a grey box, as tall as the window's other controls, that shows the note when hovered. The box is a
// Dummy item, so the tooltip asks about it as about any other.
void DrawNote() {
    const char* label = "info";
    const ImVec2 pad = ImGui::GetStyle().FramePadding;
    const ImVec2 text = ImGui::CalcTextSize(label);
    const ImVec2 corner = ImGui::GetCursorScreenPos();
    const ImVec2 size(text.x + 2.0f * pad.x, text.y + 2.0f * pad.y);
    const ImVec2 oppositeCorner(corner.x + size.x, corner.y + size.y);
    const ImVec2 textCorner(corner.x + pad.x, corner.y + pad.y);
    const ImU32 grey = ImGui::GetColorU32(ImGuiCol_TextDisabled);
    ImDrawList* draw = ImGui::GetWindowDrawList();

    ImGui::Dummy(size);
    draw->AddRect(corner, oppositeCorner, grey, ImGui::GetStyle().FrameRounding);
    draw->AddText(textCorner, grey, label);
    if (ImGui::BeginItemTooltip()) {
        ImGui::PushTextWrapPos(ImGui::GetFontSize() * 35.0f);
        ImGui::TextUnformatted(kNote);
        ImGui::PopTextWrapPos();
        ImGui::EndTooltip();
    }
}

void Say(const std::string& text) {
    std::printf("Sound Test: frame %u: %s\n", port_frame(), text.c_str());
    std::fflush(stdout);
}

bool SoundIsOn() {
    return sound_started() && sound_synth() != nullptr;
}

// The sample that settings name, or null when its bank has none of that number.
const SoundWave* WaveOf(const SoundTestSettings& settings) {
    const SoundBank* bank = sound_bank(settings.bank);

    if (bank == nullptr || settings.sample < 0 || settings.sample >= static_cast<int>(bank->count)) {
        return nullptr;
    }
    return &bank->waves[settings.sample];
}

class SoundTest : public Ship::GuiWindow {
  public:
    SoundTest(std::shared_ptr<Ship::ConsoleVariable> cvars, const std::shared_ptr<Ship::Window>& window)
        : Ship::GuiWindow(std::move(cvars), window, fm::kSoundTestShown, false, fm::kSoundTestWindow, kWindowSize,
                          ImGuiWindowFlags_None) {
    }

    // Plays the sample as the Play button does. wave is the one that settings name.
    void Play(const SoundTestSettings& settings, const SoundWave& wave) {
        char text[128];

        mSettings = settings;
        if (!sound_test_play(sound_synth(), &wave, &settings)) {
            Say("not played: too much waits for the game to go on");
            return;
        }
        mSent = settings;
        mStarted = &wave;
        std::snprintf(text, sizeof(text), "bank %d sample %d plays at note %d (pitch %.3f)", settings.bank,
                      settings.sample, settings.note, sound_test_pitch(&wave, settings.note));
        Say(text);
    }

    // Stops the sample as the Stop button does.
    void Stop() {
        if (mStarted == nullptr) {
            return;
        }
        mStarted = nullptr;
        sound_test_stop(sound_synth());
        Say("stopped");
    }

  protected:
    void UpdateElement() override {
    }

    void DrawElement() override {
        DrawNote();
        if (!SoundIsOn()) {
            ImGui::TextWrapped("Sound is off: the game has not started it yet, or its sound banks could not be read.");
            return;
        }
        const SoundWave* wave = DrawSampleChoice();
        if (wave == nullptr) {
            return;
        }
        ImGui::SliderInt("Note", &mSettings.note, 0, SOUND_TEST_MOST, "%d", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SliderInt("Volume", &mSettings.volume, 0, SOUND_TEST_MOST, "%d", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SliderInt("Pan", &mSettings.pan, 0, SOUND_TEST_MOST, "%d", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("0 left, 64 middle, 127 right");
        ImGui::SliderInt("Reverb", &mSettings.reverb, 0, SOUND_TEST_MOST, "%d", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("How much goes to the game's reverb (the big room)");

        const float pitch = sound_test_pitch(wave, mSettings.note);
        const bool tooHigh = pitch > SYNTH_MAX_PITCH;
        ImGui::TextDisabled("Pitch %.3f%s", pitch, tooHigh ? " (too high: played at the limit, 2)" : "");
        DrawButtons(*wave);
    }

  private:
    // The bank and the sample, and what the sample is. Another sample starts at the note it was recorded at.
    const SoundWave* DrawSampleChoice() {
        bool changed = ImGui::Combo("Bank", &mSettings.bank, kBankNames.data(), static_cast<int>(kBankNames.size()));
        const SoundBank* bank = sound_bank(mSettings.bank);

        if (bank == nullptr || bank->count == 0) {
            return nullptr;
        }
        const int last = static_cast<int>(bank->count) - 1;
        if (mSettings.sample > last) {
            mSettings.sample = last;
        }
        changed |= ImGui::SliderInt("Sample", &mSettings.sample, 0, last, "%d", ImGuiSliderFlags_AlwaysClamp);

        const SoundWave* wave = &bank->waves[mSettings.sample];
        if (changed) {
            mSettings.note = sound_test_recorded_note(wave);
        }
        const uint32_t samples = sound_wave_samples(wave);
        const double seconds = samples / static_cast<double>(SYNTH_RATE);
        ImGui::PushTextWrapPos();
        ImGui::TextDisabled("%u samples (%.2f s as recorded), %s, tuning %.2f", samples, seconds,
                            wave->has_loop ? "loops" : "no loop", wave->tune);
        ImGui::PopTextWrapPos();
        return wave;
    }

    void DrawButtons(const SoundWave& wave) {
        if (ImGui::Button("Play")) {
            Play(mSettings, wave);
        }
        ImGui::SameLine();
        if (ImGui::Button("Stop")) {
            Stop();
        }
        if (sound_test_playing(sound_synth(), mStarted)) {
            ImGui::SameLine();
            ImGui::TextDisabled("playing");
            // Changes are heard at once while it plays.
            sound_test_update(sound_synth(), &wave, &mSettings, &mSent);
        }
    }

    SoundTestSettings mSettings = { SOUND_BANK_EFFECTS, 0, kStartingNote, kStartingVolume, kMiddlePan, kNoReverb };
    SoundTestSettings mSent = {};        // what the synthesizer's voice was last given
    const SoundWave* mStarted = nullptr; // the sample played last; null: none, or stopped
};

// The window, for the console commands. The GUI owns it.
std::weak_ptr<SoundTest> sSoundTest;

// Reads a whole number from least to most.
bool ReadNumber(const std::string& text, int least, int most, int* number) {
    char* end = nullptr;
    const long value = std::strtol(text.c_str(), &end, 10);

    if (end == text.c_str() || *end != '\0' || value < least || value > most) {
        return false;
    }
    *number = static_cast<int>(value);
    return true;
}

// The command's arguments: BANK SAMPLE, then any of NOTE VOLUME PAN REVERB. What is left out is the recorded note and
// the window's starting values. Returns the sample, or null when an argument is wrong.
const SoundWave* ReadArguments(const std::vector<std::string>& args, SoundTestSettings* settings) {
    constexpr size_t kFewest = 3;
    const std::array<int*, 4> optional = { &settings->note, &settings->volume, &settings->pan, &settings->reverb };
    const size_t most = kFewest + optional.size();

    if (args.size() < kFewest || args.size() > most) {
        return nullptr;
    }
    if (!ReadNumber(args[1], 0, SOUND_BANKS - 1, &settings->bank)) {
        return nullptr;
    }
    const int samples = static_cast<int>(sound_bank(settings->bank)->count);
    if (!ReadNumber(args[2], 0, samples - 1, &settings->sample)) {
        return nullptr;
    }
    const SoundWave* wave = WaveOf(*settings);
    settings->note = sound_test_recorded_note(wave);
    for (size_t i = kFewest; i < args.size(); i++) {
        if (!ReadNumber(args[i], 0, SOUND_TEST_MOST, optional[i - kFewest])) {
            return nullptr;
        }
    }
    return wave;
}

int32_t Refuse(std::string* output, const char* why) {
    if (output != nullptr) {
        *output = why;
    }
    return 1;
}

// sound_test BANK SAMPLE [NOTE VOLUME PAN REVERB]: as the Play button.
int32_t SoundTestCommand(std::shared_ptr<Ship::Console>, std::vector<std::string> args, std::string* output) {
    SoundTestSettings settings = { SOUND_BANK_EFFECTS, 0, kStartingNote, kStartingVolume, kMiddlePan, kNoReverb };
    auto soundTest = sSoundTest.lock();

    if (soundTest == nullptr) {
        return 1;
    }
    if (!SoundIsOn()) {
        return Refuse(output, "sound_test: sound is off in this run");
    }
    const SoundWave* wave = ReadArguments(args, &settings);
    if (wave == nullptr) {
        return Refuse(output, "sound_test: BANK (0 songs, 1 sound effects, 2 jingles), SAMPLE, a number of the bank, "
                              "then NOTE VOLUME PAN REVERB if wanted, each 0 to 127");
    }
    soundTest->Play(settings, *wave);
    return 0;
}

// sound_test_stop: as the Stop button.
int32_t SoundTestStopCommand(std::shared_ptr<Ship::Console>, std::vector<std::string>, std::string*) {
    auto soundTest = sSoundTest.lock();

    if (soundTest == nullptr) {
        return 1;
    }
    soundTest->Stop();
    return 0;
}

void AddConsoleCommands(const std::shared_ptr<Fast::Fast3dWindow>& window) {
    auto console = window->GetContext()->GetChildren().GetFirst<Ship::Console>();

    if (console == nullptr) {
        return;
    }
    const std::vector<Ship::CommandArgument> arguments = {
        { "bank", Ship::ArgumentType::NUMBER, false }, { "sample", Ship::ArgumentType::NUMBER, false },
        { "note", Ship::ArgumentType::NUMBER, true },  { "volume", Ship::ArgumentType::NUMBER, true },
        { "pan", Ship::ArgumentType::NUMBER, true },   { "reverb", Ship::ArgumentType::NUMBER, true },
    };
    console->AddCommand("sound_test",
                        { SoundTestCommand, "Play a raw sample of a sound bank (Sound Test)", arguments });
    console->AddCommand("sound_test_stop", { SoundTestStopCommand, "Stop the Sound Test's sample", {} });
}

} // namespace

void fm::AddSoundTest(const std::shared_ptr<Fast::Fast3dWindow>& window) {
    auto cvars = window->GetContext()->GetChildren().GetFirst<Ship::ConsoleVariable>();

    auto soundTest = std::make_shared<SoundTest>(cvars, window);
    window->GetGui()->AddGuiWindow(soundTest);
    sSoundTest = soundTest;
    AddConsoleCommands(window);
}
