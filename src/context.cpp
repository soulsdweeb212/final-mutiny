// Adapted from Turnbuckle Dive's src/context.cpp (MIT, Copyright (c) 2026 soulsdweeb212). Its game pad mappings, game
// pad list, sound rate and graphics settings are left out until the port's own steps for them.
#include "context.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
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
#include <spdlog/spdlog.h>

#include "fast/Fast3dWindow.h"
#include "frame.h"
#include "opengl_check.h"
#include "libultraship/bridge/UltraBridge.h"
#include "libultraship/controller/controldeck/ControlDeck.h"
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

namespace fm {

namespace {

// The bitmask of connected controller ports. The control deck keeps a pointer to it, so it must outlive startup.
uint8_t sControllerBits;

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
LibUltraShip StartLibUltraShip(const char* program, bool withCrashHandler, int width, int height) {
    std::string name = std::string("Final Mutiny ") + program;
    LibUltraShip screenMissing; // what a step returns that finds no screen, or no OpenGL for it
    screenMissing.noScreen = true;

    // The logger is made before the context so that, when startup fails, it is destroyed after the context: the
    // context's destructor shuts the log down while the config, which logs as it goes away, is still alive.
    std::string logPath = Ship::Context::GetPathRelativeToAppDirectory(std::string("logs/") + program + ".log");
    auto logger = std::make_shared<Ship::Logger>(name, logPath);
    auto ctx = Ship::Context::CreateInstance(name, std::string("fm") + program);
    ctx->GetChildren().Add(logger);
    try {
        logger->Init();
    } catch (const std::exception& e) {
        std::fprintf(stderr, "%s: could not start the log %s: %s\n", program, logPath.c_str(), e.what());
        return {};
    }

    auto config = std::make_shared<Ship::Config>(
        Ship::Context::GetPathRelativeToAppDirectory(std::string(program) + ".cfg.json"));
    ctx->GetChildren().Add(config);
    auto cvars = std::make_shared<Ship::ConsoleVariable>(config);
    ctx->GetChildren().Add(cvars);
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
    // The window comes before the control deck, which needs it; the deck must be in the context before the window
    // initialises, because the GUI looks it up then. Until the port's controller step, the deck has LibUltraShip's own
    // default mappings.
    auto window = std::make_shared<Fast::Fast3dWindow>(config, cvars, nullptr);
    ctx->GetChildren().Add(window);
    auto deck = std::make_shared<LUS::ControlDeck>(window, cvars);
    ctx->GetChildren().Add(deck);

    // Sound is opened at LibUltraShip's default rate until the port plays the game's own sound.
    auto audio = std::make_shared<Ship::Audio>(Ship::AudioSettings{}, config);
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
    window->Init();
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
    audio->Init();
    bridge->UpdateCaches(ctx);

    deck->Init(&sControllerBits);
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
    if (WindowIsRunning()) {
        lus->window->Close();
    }
    // Drop the bridge's global pointers before the parts they point to go away.
    lus->bridge->ClearCaches();
    *lus = {};
}

} // namespace fm
