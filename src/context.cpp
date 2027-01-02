// Adapted from Turnbuckle Dive's src/context.cpp (MIT, Copyright (c) 2026 soulsdweeb212). Its sound rate is left out
// until the port's own step for it.
#include "context.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

#ifdef __linux__
#include <unistd.h>
#endif
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX // CMakeLists.txt defines it for fm_window on Windows already
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include <SDL3/SDL.h>
#include <spdlog/sinks/stdout_sinks.h>
#include <spdlog/spdlog.h>

#include "audio/sound_output.h"
#include "fast/Fast3dWindow.h"
#include "frame.h"
#include "graphics_settings.h"
#include "log_level.h"
#include "opengl_check.h"
#include "pad_ports.h"
#include "libultraship/bridge/UltraBridge.h"
#include "libultraship/controller/controldeck/ControlDeck.h"
#include "libultraship/controller/controldevice/controller/mapping/ControllerDefaultMappings.h"
#include "libultraship/libultraship.h"
#include "ship/audio/Audio.h"
#include "ship/config/Config.h"
#include "ship/config/ConsoleVariable.h"
#include "ship/core/Context.h"
#include "ship/debug/Console.h"
#include "ship/debug/CrashHandler.h"
#include "ship/events/Events.h"
#include "ship/log/Logger.h"
#include "ship/resource/ResourceManager.h"
#include "ship/thread/ThreadPool.h"
#include "ship/window/FileDrop.h"

extern "C" {
#include "audio/synth.h"
#include "console_log.h"
}

namespace fm {

namespace {

// The bitmask of connected controller ports. The control deck keeps a pointer to it, so it must outlive startup.
uint8_t sControllerBits;

// Which version of the port's default mappings (DefaultMappings) the settings file's controller mappings started from.
// A settings file with an older number, or without one, holds mappings that started from other defaults: without
// one, LibUltraShip's own (the port had no defaults then); 1, the first keyboard layout (I J K L the C buttons, U L,
// O R). Its mappings are dropped once, so that the current defaults apply; the file then holds the current number,
// and the user's own changes from then on are kept. Raise the number when the defaults change.
constexpr const char* kControllerDefaults = "gControllerDefaults";
constexpr int32_t kControllerDefaultsVersion = 2;

// LibUltraShip's line pattern and levels (lib/libultraship/src/ship/log/Logger.cpp). The console log takes info in a
// Release build, where LibUltraShip writes only warnings: the window's backend, the archive and the game pads.
constexpr const char* kLogPattern = "[%Y-%m-%d %H:%M:%S.%e] [%@] [%l] %v";
#ifdef NDEBUG
constexpr spdlog::level::level_enum kConsoleLogLevel = spdlog::level::info;
#else
constexpr spdlog::level::level_enum kConsoleLogLevel = spdlog::level::debug;
#endif
// LibUltraShip asks for _DEBUG, which Windows' Debug C library defines and Linux never does.
#ifdef _DEBUG
constexpr spdlog::level::level_enum kLibUltraShipLevel = spdlog::level::debug;
#else
constexpr spdlog::level::level_enum kLibUltraShipLevel = spdlog::level::warn;
#endif

// LibUltraShip's Logger, for two cases it does not handle. In the player's windowed launch the console log
// (src/console_log.h) owns logs/final-mutiny.log, so the lines go to the standard output, which it copies into the
// file; a second writer on the file would fail on Windows. And a log file that cannot be opened, such as one that
// another program of the port holds on Windows, must not stop the start: the lines then go to the standard output
// alone.
class GameLogger : public Ship::Logger {
  public:
    GameLogger(const std::string& appName, const std::string& logFilePath)
        : Ship::Logger(appName, logFilePath), mAppName(appName) {
    }

  protected:
    void OnInit(const nlohmann::json& initArgs) override {
        if (console_log_started()) {
            StartOnStandardOutput(kConsoleLogLevel);
            return;
        }
        try {
            Ship::Logger::OnInit(initArgs);
        } catch (const std::exception& e) {
            std::fprintf(stderr, "LibUltraShip's log file cannot be opened (%s); its lines go to the standard output "
                                 "only\n",
                         e.what());
            StartOnStandardOutput(kLibUltraShipLevel);
        }
    }

  private:
    // A plain sink, without colour codes, so that the file has no escape bytes; synchronous, so that each line is in
    // the file before the next printf.
    void StartOnStandardOutput(spdlog::level::level_enum level) {
        auto sink = std::make_shared<spdlog::sinks::stdout_sink_mt>();
        auto logger = std::make_shared<spdlog::logger>(mAppName, sink);
        logger->set_level(level);
        logger->flush_on(spdlog::level::info);
        logger->set_pattern(kLogPattern);
        spdlog::drop(mAppName);
        spdlog::register_logger(logger);
        spdlog::set_default_logger(logger);
    }

    std::string mAppName;
};

// The tests stay silent with SDL_AUDIO_DRIVER=dummy, which only LibUltraShip's SDL sound player obeys; on Windows
// LibUltraShip plays through WASAPI unless the settings file names another player. So when the variable is set, the
// sound goes through the SDL player on every system. LibUltraShip writes the player it starts into the settings file,
// so the file then gets back the player it named before, or none. A player who never sets the variable gets
// LibUltraShip's own choice.
constexpr const char* kSoundDriverVariable = "SDL_AUDIO_DRIVER";
constexpr const char* kSoundPlayerKey = "Window.AudioBackend";
constexpr const char* kSdlSoundPlayer = "sdl";

void StartSound(Ship::Audio& audio, Ship::Config& config) {
    const char* driver = std::getenv(kSoundDriverVariable);
    if (driver == nullptr || driver[0] == '\0') {
        audio.Init();
        return;
    }
    const std::string playerInFile = config.GetString(kSoundPlayerKey); // "" when the file names none
    config.SetString(kSoundPlayerKey, kSdlSoundPlayer);
    audio.Init();
    if (playerInFile.empty()) {
        config.Erase(kSoundPlayerKey);
    } else {
        config.SetString(kSoundPlayerKey, playerInFile);
    }
    config.Save();
}

#ifdef _WIN32
// Where the settings file keeps the window's backend (what draws it): LibUltraShip's number for it and its name.
constexpr const char* kBackendId = "Window.Backend.Id";
constexpr const char* kBackendName = "Window.Backend.Name";
#endif

// Whether LibUltraShip's window really opened, with an OpenGL it can draw with; if not, prints what is missing. When
// SDL cannot create the window, LibUltraShip's SDL backend logs it and carries on without one; when SDL cannot create
// the window's OpenGL context, it carries on without logging anything; and an OpenGL older than 3.0 lets it start too.
// The first frame then crashes. So this asks SDL and OpenGL themselves (src/opengl_check.h). Only SDL's OpenGL backend,
// the one Linux uses and Windows' default, is asked: Windows' other backend, DXGI (DirectX 11), opens its window
// without SDL.
bool WindowOpened(const char* program, const std::shared_ptr<Fast::Fast3dWindow>& window) {
    if (window->GetWindowBackend() != Fast::FAST3D_SDL_OPENGL) {
        return true;
    }
    int count = 0;
    SDL_Window** windows = SDL_GetWindows(&count);
    SDL_free(windows);
    if (count == 0) {
        std::fprintf(stderr, "%s: could not open a window (LibUltraShip's log says why)\n", program);
        return false;
    }
    if (SDL_GL_GetCurrentContext() == nullptr) {
        std::fprintf(stderr, "%s: could not start OpenGL in the window\n", program);
        return false;
    }
    std::string problem = CurrentOpenGlProblem();
    if (!problem.empty()) {
        std::fprintf(stderr, "%s: %s\n", program, problem.c_str());
        return false;
    }
    return true;
}

// Whether the program runs under WSL: /proc/sys/kernel/osrelease names WSL's kernel ("...-microsoft-standard-WSL2").
// Nothing asks on Windows, so it is not built there.
#ifndef _WIN32
bool OnWsl() {
#ifdef __linux__
    std::ifstream release("/proc/sys/kernel/osrelease");
    std::string line;

    return std::getline(release, line) && line.find("microsoft") != std::string::npos;
#else
    return false;
#endif
}
#endif

// The names of the N64's buttons, as LibUltraShip's own control deck gives them; its input editor shows them.
std::unordered_map<CONTROLLERBUTTONS_T, std::string> ButtonNames() {
    return { { BTN_A, "A" },          { BTN_B, "B" },           { BTN_L, "L" },          { BTN_R, "R" },
             { BTN_Z, "Z" },          { BTN_START, "Start" },   { BTN_CLEFT, "CLeft" },  { BTN_CRIGHT, "CRight" },
             { BTN_CUP, "CUp" },      { BTN_CDOWN, "CDown" },   { BTN_DLEFT, "DLeft" },  { BTN_DRIGHT, "DRight" },
             { BTN_DUP, "DUp" },      { BTN_DDOWN, "DDown" } };
}

// The defaults, until the settings file holds mappings of its own (LibUltraShip uses these only then; the input editor
// changes them, and the settings file then keeps the changes): controller 1 gets the keyboard's and the game pad's,
// controllers 2 to 4 the game pad's.
// - Keyboard: the arrow keys the stick, W A S D the d-pad (up, left, down, right), H A, Y B, T L, I R, Z Z, U C-up,
//   G C-left, J C-down, K C-right, the space bar Start.
// - Gamepad, by an Xbox controller's names (SDL's south, east, west and north buttons): the right stick the stick;
//   the left stick and the d-pad both the d-pad; A A, X B, B C-down, Y C-up, LB C-left, RB C-right, LT L, RT R,
//   Menu Start, View Z.
// Every table that LibUltraShip would fill with its own defaults when it is empty is given; the one left empty (pad
// buttons that move the stick) stays empty.
std::shared_ptr<LUS::ControllerDefaultMappings> DefaultMappings() {
    using Ship::KbScancode;
    std::unordered_map<CONTROLLERBUTTONS_T, std::unordered_set<KbScancode>> keys = {
        { BTN_A, { KbScancode::LUS_KB_H } },          { BTN_B, { KbScancode::LUS_KB_Y } },
        { BTN_L, { KbScancode::LUS_KB_T } },          { BTN_R, { KbScancode::LUS_KB_I } },
        { BTN_Z, { KbScancode::LUS_KB_Z } },          { BTN_START, { KbScancode::LUS_KB_SPACE } },
        { BTN_CUP, { KbScancode::LUS_KB_U } },        { BTN_CLEFT, { KbScancode::LUS_KB_G } },
        { BTN_CDOWN, { KbScancode::LUS_KB_J } },      { BTN_CRIGHT, { KbScancode::LUS_KB_K } },
        { BTN_DUP, { KbScancode::LUS_KB_W } },        { BTN_DLEFT, { KbScancode::LUS_KB_A } },
        { BTN_DDOWN, { KbScancode::LUS_KB_S } },      { BTN_DRIGHT, { KbScancode::LUS_KB_D } },
    };
    std::unordered_map<Ship::StickIndex, std::vector<std::pair<Ship::Direction, KbScancode>>> keyStick = {
        { Ship::LEFT_STICK,
          { { Ship::UP, KbScancode::LUS_KB_ARROWKEY_UP },
            { Ship::DOWN, KbScancode::LUS_KB_ARROWKEY_DOWN },
            { Ship::LEFT, KbScancode::LUS_KB_ARROWKEY_LEFT },
            { Ship::RIGHT, KbScancode::LUS_KB_ARROWKEY_RIGHT } } },
    };
    std::unordered_map<CONTROLLERBUTTONS_T, std::unordered_set<SDL_GamepadButton>> padButtons = {
        { BTN_A, { SDL_GAMEPAD_BUTTON_SOUTH } },
        { BTN_B, { SDL_GAMEPAD_BUTTON_WEST } },
        { BTN_CDOWN, { SDL_GAMEPAD_BUTTON_EAST } },
        { BTN_CUP, { SDL_GAMEPAD_BUTTON_NORTH } },
        { BTN_CLEFT, { SDL_GAMEPAD_BUTTON_LEFT_SHOULDER } },
        { BTN_CRIGHT, { SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER } },
        { BTN_START, { SDL_GAMEPAD_BUTTON_START } },
        { BTN_Z, { SDL_GAMEPAD_BUTTON_BACK } },
        { BTN_DUP, { SDL_GAMEPAD_BUTTON_DPAD_UP } },
        { BTN_DDOWN, { SDL_GAMEPAD_BUTTON_DPAD_DOWN } },
        { BTN_DLEFT, { SDL_GAMEPAD_BUTTON_DPAD_LEFT } },
        { BTN_DRIGHT, { SDL_GAMEPAD_BUTTON_DPAD_RIGHT } },
    };
    std::unordered_map<CONTROLLERBUTTONS_T, std::vector<std::pair<SDL_GamepadAxis, int32_t>>> padAxisButtons = {
        { BTN_L, { { SDL_GAMEPAD_AXIS_LEFT_TRIGGER, 1 } } },
        { BTN_R, { { SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, 1 } } },
        { BTN_DUP, { { SDL_GAMEPAD_AXIS_LEFTY, -1 } } },
        { BTN_DDOWN, { { SDL_GAMEPAD_AXIS_LEFTY, 1 } } },
        { BTN_DLEFT, { { SDL_GAMEPAD_AXIS_LEFTX, -1 } } },
        { BTN_DRIGHT, { { SDL_GAMEPAD_AXIS_LEFTX, 1 } } },
    };
    std::unordered_map<Ship::StickIndex, std::vector<std::pair<Ship::Direction, std::pair<SDL_GamepadAxis, int32_t>>>>
        padStick = {
            { Ship::LEFT_STICK,
              { { Ship::LEFT, { SDL_GAMEPAD_AXIS_RIGHTX, -1 } },
                { Ship::RIGHT, { SDL_GAMEPAD_AXIS_RIGHTX, 1 } },
                { Ship::UP, { SDL_GAMEPAD_AXIS_RIGHTY, -1 } },
                { Ship::DOWN, { SDL_GAMEPAD_AXIS_RIGHTY, 1 } } } },
        };
    return std::make_shared<LUS::ControllerDefaultMappings>(
        keys, keyStick, padButtons,
        std::unordered_map<Ship::StickIndex, std::vector<std::pair<Ship::Direction, SDL_GamepadButton>>>(),
        padAxisButtons, padStick);
}

// SDL_GameControllerDB's list of game pads (lib/SDL_GameControllerDB, zlib licence), which tells SDL where the buttons
// and sticks are on pads it has no mapping of its own for, as the other LibUltraShip ports ship it. The program's own
// folder (beside the settings) is looked at first, so that a player can drop in a newer list, then the folder the
// program came with (the same on Windows; inside the AppImage on Linux). std::filesystem::exists with an error code:
// its other form throws when a folder cannot be read, which stopped BattleShip's Windows releases at start-up.
// Without the list SDL still knows the common pads (Xbox pads, PlayStation, Switch).
void AddControllerDatabase() {
    for (const std::string& path : { Ship::Context::GetPathRelativeToAppDirectory("gamecontrollerdb.txt"),
                                     Ship::Context::GetPathRelativeToAppBundle("gamecontrollerdb.txt") }) {
        std::error_code error;
        if (std::filesystem::exists(path, error)) {
            const int added = SDL_AddGamepadMappingsFromFile(path.c_str());
            if (added < 0) {
                SPDLOG_ERROR("Could not read the game pad list {}: {}", path, SDL_GetError());
            } else {
                SPDLOG_INFO("Game pads: {} mappings from {}", added, path);
            }
            return;
        }
    }
}

} // namespace

// On Linux, /proc/self/status names the program's tracer (a debugger); on Windows, IsDebuggerPresent.
bool KeepCursorShown() {
#ifdef _WIN32
    return IsDebuggerPresent() != 0;
#else
    std::ifstream status("/proc/self/status");
    std::string line;

    while (std::getline(status, line)) {
        if (line.rfind("TracerPid:", 0) == 0 && std::stoi(line.substr(10)) != 0) {
            return true;
        }
    }
    return OnWsl();
#endif
}

void PreferWslGpu() {
#ifdef __linux__
    // /dev/dxg only exists in WSL with GPU support, and an explicit GALLIUM_DRIVER always wins.
    if (std::getenv("GALLIUM_DRIVER") == nullptr && access("/dev/dxg", F_OK) == 0) {
        setenv("GALLIUM_DRIVER", "d3d12", 0);
        std::printf("WSL: using the GPU through Direct3D 12 (set GALLIUM_DRIVER=llvmpipe to draw on the CPU)\n");
    }
#endif
}

// Starting the log, finding a screen to draw on and opening f3d.o2r are the steps a bad setup breaks (a folder the
// program cannot write to, no display or no OpenGL for it, a missing archive). LibUltraShip reports a log or archive
// problem by throwing, and the program checks the screen itself. These steps run before the window is added, because
// destroying a context that holds a window which never started crashes; only whether the window really opened has to
// wait until it has started (WindowOpened).
LibUltraShip StartLibUltraShip(const char* program, bool withCrashHandler, int width, int height,
                               StartGraphics graphics) {
    std::string name = std::string("Final Mutiny ") + program;
    LibUltraShip screenMissing; // what a step returns that finds no screen, or no OpenGL for it
    screenMissing.noScreen = true;

    // The logger is made before the context so that, when startup fails, it is destroyed after the context: the
    // context's destructor shuts the log down while the config, which logs as it goes away, is still alive.
    std::string logPath = Ship::Context::GetPathRelativeToAppDirectory(std::string("logs/") + program + ".log");
    auto logger = std::make_shared<GameLogger>(name, logPath);
    auto ctx = Ship::Context::CreateInstance(name, std::string("fm") + program);
    ctx->GetChildren().Add(logger);
    try {
        logger->Init();
    } catch (const std::exception& e) {
        std::fprintf(stderr, "%s: could not start the log %s: %s\n", program, logPath.c_str(), e.what());
        return {};
    }
    RememberLogLevelAsBuilt();

    auto config = std::make_shared<Ship::Config>(
        Ship::Context::GetPathRelativeToAppDirectory(std::string(program) + ".cfg.json"));
    ctx->GetChildren().Add(config);
    auto cvars = std::make_shared<Ship::ConsoleVariable>(config);
    ctx->GetChildren().Add(cvars);
    if (graphics == StartGraphics::FromSettingsFile) { // not in the tests' runs, which start from the defaults
        ApplyLogLevel(*cvars);
    }
    if (cvars->GetInteger(kControllerDefaults, 0) != kControllerDefaultsVersion) {
        // LibUltraShip's CVAR_PREFIX_CONTROLLERS (its cmake/cvars.cmake, which defines it for its own files only).
        // ClearBlock writes the file and reads it again.
        cvars->ClearBlock("gControllers");
        cvars->SetInteger(kControllerDefaults, kControllerDefaultsVersion);
        cvars->Save();
    }
    auto threads = std::make_shared<Ship::ThreadPool>(std::max(1u, std::thread::hardware_concurrency() / 2));
    ctx->GetChildren().Add(threads);
    auto resources = std::make_shared<Ship::ResourceManager>(threads);
    ctx->GetChildren().Add(resources);
    if (withCrashHandler) {
        ctx->GetChildren().Add(std::make_shared<Ship::CrashHandler>());
    }
    auto console = std::make_shared<Ship::Console>();
    ctx->GetChildren().Add(console);

#ifndef _WIN32
    // On Linux and macOS, SDL opens LibUltraShip's window, and it needs a screen to show it on (on Linux, an X11 or
    // Wayland display). Without one SDL cannot start its video, which LibUltraShip only logs before carrying on without
    // a window. So the program starts SDL's video first. SDL counts the starts, so LibUltraShip's own start of it later
    // only counts it again. This comes before f3d.o2r is opened, after which the resource manager's parts hold on to
    // each other, so that a program that ends here leaves none of them behind.
#ifdef __linux__
    // Under WSL, SDL would pick WSLg's X11 display, where no mouse cursor shows over the window (SDL sets one, and
    // WSLg does not draw it); on WSLg's Wayland display it shows. Both draw on the GPU (PreferWslGpu). An explicit
    // SDL_VIDEO_DRIVER always wins, and X11 stays the fallback.
    if (OnWsl() && std::getenv("SDL_VIDEO_DRIVER") == nullptr && std::getenv("WAYLAND_DISPLAY") != nullptr) {
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "wayland,x11");
    }
#endif
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
        std::fprintf(stderr, "%s: there is no screen to open a window on: %s\n", program, SDL_GetError());
        return screenMissing;
    }
#ifndef __APPLE__
    // On Linux the window always draws with OpenGL, which SDL must be able to load for that screen (an X11 display
    // without GLX has none, nor has SDL's dummy video driver). LibUltraShip would only log that too, and then ask
    // OpenGL for its limits without OpenGL, which leaves them unset. SDL counts this load as well. An X server that has
    // GLX but refuses OpenGL contexts makes Xlib end the program here, with Xlib's own message.
    if (!SDL_GL_LoadLibrary(nullptr)) {
        std::fprintf(stderr, "%s: cannot draw with OpenGL on this screen: %s\n", program, SDL_GetError());
        return screenMissing;
    }
#endif
#endif

    std::string archivePath = Ship::Context::GetPathRelativeToAppBundle("f3d.o2r");
    nlohmann::json resourceArgs;
    resourceArgs["archivePaths"] = std::vector<std::string>{ archivePath };
    resourceArgs["validHashes"] = std::vector<uint32_t>{};
    try {
        resources->Init(resourceArgs);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "%s: could not open %s: %s\n", program, archivePath.c_str(), e.what());
        return {};
    }

#ifdef _WIN32
    // On Windows the window draws with OpenGL too, unless the settings file names DirectX 11 (Window.Backend.Id 1):
    // LibUltraShip would otherwise pick DirectX 11, the first it lists. One renderer on every system keeps the pictures
    // alike. A saved backend is kept.
    if (config->GetInt(kBackendId, -1) < 0) {
        config->SetInt(kBackendId, Fast::FAST3D_SDL_OPENGL);
    }
    // Where OpenGL cannot draw (src/opengl_check.h), the window draws with DirectX 11 this time.
    bool openGlMissing = false;
    if (config->GetInt(kBackendId, -1) == Fast::FAST3D_SDL_OPENGL) {
        std::string problem = OpenGlProblem();
        if (!problem.empty()) {
            openGlMissing = true;
            std::printf("%s: OpenGL cannot draw here (%s), so the window draws with DirectX 11 instead\n", program,
                        problem.c_str());
            std::fflush(stdout);
            SPDLOG_WARN("OpenGL cannot draw here ({}), so the window draws with DirectX 11 instead", problem);
            config->SetInt(kBackendId, Fast::FAST3D_DXGI_DX11);
        }
    }
#endif
    // The window's size, until the settings file remembers one: LibUltraShip saves the size the window had when the
    // program ended, and opens it at that size next time. (Config::Contains cannot tell: for a dotted key whose parts
    // are missing it answers true, so the value is read with a default instead.) It is set here, just before the window
    // is made, because the console variables reload the settings file when they are made, which would undo it.
    if (width > 0 && height > 0 && config->GetInt("Window.Width", 0) <= 0) {
        config->SetInt("Window.Width", width);
        config->SetInt("Window.Height", height);
    }
    // The window reads its graphics settings when it starts, as the settings file has them.
    CheckGraphicsSettings(*cvars);
    // The window comes before the control deck, which needs it; the deck must be in the context before the window
    // initialises, because the GUI looks it up then. The deck has the port's default mappings (DefaultMappings).
    auto window = std::make_shared<Fast::Fast3dWindow>(config, cvars, nullptr);
    ctx->GetChildren().Add(window);
    auto deck = std::make_shared<LUS::ControlDeck>(std::vector<CONTROLLERBUTTONS_T>(), DefaultMappings(), ButtonNames(),
                                                   window, cvars);
    ctx->GetChildren().Add(deck);

    // The sound device is opened at the game's own rate (the synthesizer's, src/audio/synth.h); the device converts it.
    Ship::AudioSettings audioSettings;
    audioSettings.SampleRate = SYNTH_RATE;
    auto audio = std::make_shared<Ship::Audio>(audioSettings, config);
    ctx->GetChildren().Add(audio);
    ctx->GetChildren().Add(std::make_shared<Ship::Events>());
    auto fileDrop = std::make_shared<Ship::FileDrop>(window);
    ctx->GetChildren().Add(fileDrop);
    // Without the bridge, the C functions (WindowIsRunning and the rest) cannot find the window.
    auto bridge = std::make_shared<LUS::UltraBridge>();
    ctx->GetChildren().Add(bridge);
    // All the parts are in place. The context's own Init() only marks it ready, and the window's GUI will not start
    // until it is.
    ctx->Init();

    console->Init();
    std::vector<SetAsideSetting> setAside;
    if (graphics == StartGraphics::Defaults) {
        setAside = UseDefaultGraphicsSettings(*cvars);
    }
    window->Init();
    PutBackGraphicsSettings(*cvars, setAside);
#ifdef _WIN32
    // LibUltraShip saved DirectX 11 as the backend when the window opened. The settings file goes back to OpenGL, so
    // that the next start tries it again: after a driver update, say, it may work.
    if (openGlMissing) {
        config->SetInt(kBackendId, Fast::FAST3D_SDL_OPENGL);
        config->SetString(kBackendName, "OpenGL");
        config->Save();
    }
#endif
    if (!WindowOpened(program, window)) {
        // The window is taken out of the context before the context is let go, which would otherwise save the size and
        // place of a window that does not exist in the settings file. What WindowOpened finds missing is the screen's:
        // SDL could not make a window or an OpenGL context on it, or its OpenGL is too old.
        ctx->GetChildren().Remove(window);
        return screenMissing;
    }
    if (KeepCursorShown()) {
        window->SetForceCursorVisibility(true);
        window->SetCursorVisibility(true);
    }
    fileDrop->Init();
    StartSound(*audio, *config);
    // The game's sound goes to the device from now on (src/audio/sound_output.h); without one it is made and dropped.
    if (!OpenSoundOutput(ctx)) {
        SPDLOG_WARN("No sound device: the game plays silent");
    }
    bridge->UpdateCaches(ctx);

    // Game pads (XInput and other pads on Windows, any pad SDL knows on Linux). LibUltraShip starts SDL's game pad part
    // in its osContInit, which the port does not use (the game's osContInit is game_sdk.c's, because LibUltraShip's
    // writes past the game's pad records: docs/GAME_CODE.md, "Playing with a game pad or the keyboard"), so the program
    // does what it does, here: it gives SDL the controller database, then starts the game pad part, with SDL reading
    // the pads on a thread of its own, which the DirectX 11 window also needs, since SDL does not run that window's
    // messages. Then the pads plugged in already are opened; one plugged in later is opened when SDL reports it
    // (LibUltraShip's SDLAddRemoveDeviceEventHandler). Without the game pad part the keyboard still plays.
    AddControllerDatabase();
    SDL_SetHint(SDL_HINT_JOYSTICK_THREAD, "1");
    if (SDL_InitSubSystem(SDL_INIT_GAMEPAD)) {
        deck->GetConnectedPhysicalDeviceManager()->RefreshConnectedSDLGamepads();
    } else {
        std::fprintf(stderr, "%s: game pads cannot be read: %s\n", program, SDL_GetError());
    }
    deck->Init(&sControllerBits);
    // Controller 1 has its mappings now (the keyboard's and a game pad's, LibUltraShip's Init). Controllers 2 to 4 get
    // a game pad's, the same buttons, the first time the program starts, so that a second pad plays controller 2 at
    // once (src/pad_ports.h). The settings file keeps them, and any change made in F1, Settings, Input Editor.
    for (uint8_t port = 1; port < 4; port++) {
        auto controller = deck->GetControllerByPort(port);
        if (controller != nullptr && !controller->HasConfig()) {
            controller->AddDefaultMappings(Ship::PhysicalDeviceType::SDLGamepad);
        }
    }
    return { ctx, window, bridge, false };
}

void ShowGamePicture(const std::shared_ptr<Fast::Fast3dWindow>& window, bool readBack) {
    GfxSetNativeDimensions(kGameWidth, kGameHeight);
    CVarSetInteger("gAdvancedResolution.Enabled", 1);
    CVarSetFloat("gAdvancedResolution.AspectRatioX", 4.0f);
    CVarSetFloat("gAdvancedResolution.AspectRatioY", 3.0f);
    window->SetTargetFps(60);
    if (readBack) {
        // When the picture's resolution equals its place in the window, Fast3D draws it straight to the window, which
        // cannot be read back. Drawing at twice that resolution sends it through Fast3D's own framebuffer instead,
        // whatever the window's shape.
        window->SetResolutionMultiplier(kReadBackResolution);
    }
}

void StopLibUltraShip(LibUltraShip* lus) {
    if (lus->window == nullptr) {
        return;
    }
    // A pad left rumbling would go on after the program ends.
    if (auto deck = lus->ctx->GetChildren().GetFirst<LUS::ControlDeck>()) {
        StopRumble(*deck);
    }
    if (WindowIsRunning()) {
        lus->window->Close();
    }
    CloseSoundOutput();
    // Drop the bridge's global pointers before the parts they point to go away.
    lus->bridge->ClearCaches();
    *lus = {};
}

#ifdef _WIN32
// Windows' own window procedure takes over first: LibUltraShip's would go on with the parts that are gone.
static BOOL CALLBACK CloseVisibleWindow(HWND window, LPARAM) {
    if (IsWindowVisible(window)) {
        SetWindowLongPtrW(window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(DefWindowProcW));
        DestroyWindow(window);
    }
    return TRUE;
}

void CloseWindowLeftOpen() {
    SDL_GLContext openGl = SDL_GL_GetCurrentContext();
    if (openGl != nullptr) {
        SDL_GL_DestroyContext(openGl);
    }
    SDL_Quit(); // the OpenGL window and the game pads
    EnumThreadWindows(GetCurrentThreadId(), CloseVisibleWindow, 0); // the DirectX 11 window, which is not SDL's
}
#endif

} // namespace fm
