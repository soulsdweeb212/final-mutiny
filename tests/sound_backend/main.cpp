// Checks which sound player LibUltraShip starts when SDL_AUDIO_DRIVER is set, as every test sets it ("dummy", for
// silence), and that the settings file keeps the player it named (src/context.cpp, StartSound). Only LibUltraShip's
// SDL player obeys the variable; on Windows LibUltraShip would play through WASAPI, aloud.
//
// test_sound_backend: LibUltraShip started as the programs start it, with a window (SDL's offscreen driver will do)
// and a settings file of its own, sound_backend.cfg.json beside the test, that names WASAPI, as a Windows player's
// does:
// - the sound goes through LibUltraShip's SDL player, which has started;
// - when the program has ended, the settings file still names WASAPI.
// test_sound_backend no-player: the same with a settings file that names no player: it still names none.
//
// The controls, which must fail:
//   test_sound_backend null-player  the test switches to LibUltraShip's null player after the start: "FAILED: the
//                                   sound goes through LibUltraShip's SDL player"
//   test_sound_backend saved        the test starts the SDL player again after the start, which writes it into the
//                                   settings file, as LibUltraShip does without the port's rule: "FAILED: the settings
//                                   file still names"
// Run it with SDL_AUDIO_DRIVER=dummy, as CTest does. Prints what failed and ends with code 1; 0 when all is right; 77
// when there is no screen for the window.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <memory>
#include <string>

#include <nlohmann/json.hpp>

#include "context.h"
#include "ship/audio/Audio.h"
#include "ship/core/Context.h"

namespace {

constexpr const char* kProgram = "sound_backend";
constexpr const char* kSettingsFile = "sound_backend.cfg.json";
constexpr const char* kSoundDriverVariable = "SDL_AUDIO_DRIVER";
constexpr const char* kWasapi = "wasapi";

int gFailures = 0;

void Expect(bool ok, const std::string& what) {
    if (!ok) {
        std::printf("FAILED: %s\n", what.c_str());
        gFailures++;
    }
}

void WriteSettings(const std::string& path, const std::string& player) {
    std::ofstream file(path, std::ios::trunc);
    if (player.empty()) {
        file << "{}\n";
    } else {
        file << "{\"Window\": {\"AudioBackend\": \"" << player << "\"}}\n";
    }
}

// The player the settings file names, or "" for none.
std::string PlayerInSettings(const std::string& path) {
    std::ifstream file(path);
    const nlohmann::json settings = nlohmann::json::parse(file, nullptr, false);
    if (!settings.is_object() || !settings.contains("Window") || !settings["Window"].is_object() ||
        !settings["Window"].contains("AudioBackend")) {
        return "";
    }
    const nlohmann::json& player = settings["Window"]["AudioBackend"];
    return player.is_string() ? player.get<std::string>() : "(not a name)";
}

const char* NameOf(Ship::AudioBackend backend) {
    switch (backend) {
        case Ship::AudioBackend::WASAPI:
            return "WASAPI";
        case Ship::AudioBackend::SDL:
            return "SDL";
        case Ship::AudioBackend::COREAUDIO:
            return "Core Audio";
        case Ship::AudioBackend::NUL:
            return "null";
    }
    return "unknown";
}

int Test(const std::string& playerBefore, const std::string& control) {
    const std::string settings = Ship::Context::GetPathRelativeToAppDirectory(kSettingsFile);
    WriteSettings(settings, playerBefore);

    fm::LibUltraShip lus = fm::StartLibUltraShip(kProgram, false);
    if (lus.window == nullptr) {
        if (lus.noScreen) {
            std::printf("sound_backend: skipped, no screen for the window\n");
            return 77;
        }
        std::printf("FAILED: LibUltraShip did not start\n");
        return 1;
    }
    std::shared_ptr<Ship::Audio> audio = lus.ctx->GetChildren().GetFirst<Ship::Audio>();
    if (audio == nullptr) {
        std::printf("FAILED: LibUltraShip has no sound part\n");
        fm::StopLibUltraShip(&lus);
        return 1;
    }
    if (control == "null-player") {
        audio->SetCurrentAudioBackend(Ship::AudioBackend::NUL);
    } else if (control == "saved") {
        audio->SetCurrentAudioBackend(Ship::AudioBackend::SDL);
    }
    const Ship::AudioBackend backend = audio->GetCurrentAudioBackend();
    std::shared_ptr<Ship::AudioPlayer> player = audio->GetAudioPlayer();
    const bool playerStarted = player != nullptr && player->IsInitialized();
    std::printf("sound_backend: %s=%s, LibUltraShip's %s player\n", kSoundDriverVariable,
                std::getenv(kSoundDriverVariable), NameOf(backend));
    Expect(backend == Ship::AudioBackend::SDL && playerStarted,
           std::string("the sound goes through LibUltraShip's SDL player, which has started: the ") + NameOf(backend) +
               " player, " + (playerStarted ? "started" : "not started"));
    player = nullptr;
    audio = nullptr;
    fm::StopLibUltraShip(&lus);

    const std::string playerAfter = PlayerInSettings(settings);
    const std::string before = playerBefore.empty() ? "no player" : playerBefore;
    const std::string after = playerAfter.empty() ? "no player" : playerAfter;
    Expect(playerAfter == playerBefore, "the settings file still names " + before + ": it names " + after);
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    std::string playerBefore = kWasapi;
    std::string control;
    if (argc == 2 && std::strcmp(argv[1], "no-player") == 0) {
        playerBefore = "";
    } else if (argc == 2 && (std::strcmp(argv[1], "null-player") == 0 || std::strcmp(argv[1], "saved") == 0)) {
        control = argv[1];
    } else if (argc != 1) {
        std::fprintf(stderr, "usage: test_sound_backend [no-player | null-player | saved]\n");
        return 2;
    }
    const char* driver = std::getenv(kSoundDriverVariable);
    if (driver == nullptr || driver[0] == '\0') {
        std::fprintf(stderr, "test_sound_backend: run it with %s=dummy, as CTest does\n", kSoundDriverVariable);
        return 2;
    }
    const int code = Test(playerBefore, control);
    if (code != 0) {
        return code;
    }
    if (gFailures != 0) {
        return 1;
    }
    std::printf("sound_backend: all checks passed\n");
    return 0;
}
