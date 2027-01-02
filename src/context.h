// Starting and stopping LibUltraShip (LUS) for the port's programs: hello, the viewer and final-mutiny. LUS is
// made of parts (the log, the settings, the resource archive, the window, the GUI, the controllers, sound and others)
// that must be created and started in a fixed order; StartLibUltraShip does that once, the same way for every program,
// and says why each step is where it is. C++ only.
// Adapted from Turnbuckle Dive's src/context.h (MIT, Copyright (c) 2026 soulsdweeb212).
#ifndef FM_CONTEXT_H
#define FM_CONTEXT_H

#include <memory>

namespace Ship {
class Context;
} // namespace Ship
namespace Fast {
class Fast3dWindow;
} // namespace Fast
namespace LUS {
class UltraBridge;
} // namespace LUS

namespace fm {

// LibUltraShip's parts only hold the context weakly, so whoever starts it must keep the context alive.
struct LibUltraShip {
    std::shared_ptr<Ship::Context> ctx;
    std::shared_ptr<Fast::Fast3dWindow> window;
    std::shared_ptr<LUS::UltraBridge> bridge;
    // When window is null: true if the window could not open because there is no screen, or no OpenGL that can draw
    // on it (a machine without a display or a graphics driver, where a test is skipped); false for a fault of the
    // program's own, such as a log that cannot be written or a missing f3d.o2r.
    bool noScreen = false;
};

// Under WSL, Mesa draws on the CPU (llvmpipe) unless it is told to use the GPU through Direct3D 12. This sets that up
// before the window opens, unless GALLIUM_DRIVER is already set. It does nothing outside Linux.
void PreferWslGpu();

// Starts LibUltraShip for the program named program ("hello"). The name goes into the log's file name,
// logs/<program>.log, and the settings file, <program>.cfg.json, both in the folder that holds the program
// (LibUltraShip patch 0011), and into the window's title. In the player's windowed launch the console log owns that log
// file (src/console_log.h), and LibUltraShip's lines reach it through the standard output; a log file that cannot be
// opened leaves them on the standard output alone and does not stop the start. With SDL_AUDIO_DRIVER set, as the tests
// set it, the sound goes through LibUltraShip's SDL player on every system, and the settings file keeps the player it
// named. withCrashHandler adds LUS's crash handler, which answers a crash with a message box that waits for someone to
// close it: leave it out in checks that run with nobody watching, as on CI. width and height: the window's size the
// first time it opens, before the settings file remembers one (0: Fast3D's own size). graphics: whether the window
// starts with the graphics settings of the settings file (src/graphics_settings.h), which are corrected first when
// someone edited them out of range, or with their starting values, for the tests' runs, which leaves the file as it
// was. If a step fails, for example when there is no screen to open the window on, it prints why and returns a
// LibUltraShip whose window is null, and says in noScreen whether the screen was the reason.
enum class StartGraphics {
    FromSettingsFile,
    Defaults,
};
LibUltraShip StartLibUltraShip(const char* program, bool withCrashHandler, int width = 0, int height = 0,
                               StartGraphics graphics = StartGraphics::FromSettingsFile);

// Whether the mouse cursor stays shown all the time instead of hiding a few seconds after the mouse last moved: under a
// debugger (stopped at a breakpoint, the program runs no frame that could show it again), and under WSL, where the
// window's cursor did not show at all until the program used WSLg's Wayland display (StartLibUltraShip), so it is kept
// rather than hidden and shown there. StartLibUltraShip keeps it shown from the window's first frame then.
bool KeepCursorShown();

// The resolution a picture that is read back is drawn at, in multiples of the window's.
constexpr float kReadBackResolution = 2.0f;

// Shows the game's picture, 480x240 pixels, at 4:3 in the window, at 60 frames per second. readBack: Fast3D draws the
// picture at kReadBackResolution, into a framebuffer of its own that a check can read back (ReadPicture in
// src/frame.h); this is not saved in the settings.
void ShowGamePicture(const std::shared_ptr<Fast::Fast3dWindow>& window, bool readBack);

// Closes the window if it is still open and lets LibUltraShip go, in the order its parts need.
void StopLibUltraShip(LibUltraShip* lus);

#ifdef _WIN32
// After StopLibUltraShip, for a program that goes on running: closes the window for good. LibUltraShip's parts hold on
// to each other, so the window otherwise stays on the screen until the program ends. Call it on the thread that started
// LibUltraShip.
void CloseWindowLeftOpen();
#endif

} // namespace fm

#endif
