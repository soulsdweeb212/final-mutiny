// The graphics settings: what the window does with the game's picture, chosen in the F1 menu's Settings menu, under
// Graphics. LibUltraShip does the work and keeps each value in the program's settings file; this file draws the items
// and keeps the values in range. Left alone, every setting keeps its starting value, and the game looks and costs the
// same as without them. C++ only.
// Adapted from Turnbuckle Dive's src/graphics_settings.h (MIT, Copyright (c) 2026 soulsdweeb212).
#ifndef FM_GRAPHICS_SETTINGS_H
#define FM_GRAPHICS_SETTINGS_H

#include <cstdint>
#include <memory>
#include <vector>

namespace Fast {
class Fast3dWindow;
} // namespace Fast
namespace Ship {
class ConsoleVariable;
} // namespace Ship

namespace fm {

// The settings file's names for the settings ("CVars"). LibUltraShip chose them (its cmake/cvars.cmake).
constexpr const char* kInternalResolution = "gInternalResolution";
constexpr const char* kAntiAliasing = "gMSAAValue";
constexpr const char* kTextureFilter = "gTextureFilter";
constexpr const char* kVsync = "gVsyncEnabled";
constexpr const char* kBorderlessFullscreen = "gSdlWindowedFullscreen";

// Whether the player wants VSync: 1 (the default) or 0. The port's own name. LibUltraShip's kVsync is not saved: the
// game's window works it out from this and from the screen (ChooseVsync in src/dev/match_window.cpp), and turns VSync
// off on a screen of fewer than 40 refreshes a second and in the tests' full-speed runs, whatever this says.
constexpr const char* kVsyncWanted = "gVsyncWanted";

// How many pictures the window draws a second, 30 or 60 (src/frame_blend.h). The port's own name, Turnbuckle Dive's;
// the game's window looks it up at each of the game's frames (src/dev/match_window.cpp).
constexpr const char* kFrameRate = "gFrameRate";

// The settings' starting values, LibUltraShip's.
constexpr float kDefaultResolution = 1.0f;
constexpr int kDefaultAntiAliasing = 1;
constexpr int kDefaultBorderlessFullscreen = 0;
constexpr int kDefaultVsyncWanted = 1;
constexpr int kDefaultFrameRate = 30; // the game's own

// The frame rate that draws a picture between every two of the game's frames.
constexpr int kSixtyFrameRate = 60;

// VSync stays off on a screen of fewer refreshes a second than this: the game draws 30 pictures a second, and a picture
// that waits for a refresh of a slow screen would take time from the game.
constexpr uint32_t kLeastRefreshRateForVsync = 40;

// The internal resolution, in multiples of the picture's size in the window: 0.5 to 2.
constexpr float kLeastResolution = 0.5f;
constexpr float kMostResolution = 2.0f;

// The setting a value from the settings file stands for, which someone may have edited: the nearest one that the menu
// can choose (any internal resolution in range is kept). Anti-aliasing is 1 (off), 2, 4 or 8 samples a pixel. The frame
// rate is 30 or 60.
float ValidResolution(float value);
int ValidAntiAliasing(int value);
int ValidTextureFilter(int value);
int ValidFrameRate(int value);

// Corrects the settings' values that are out of range. Call it before the window starts (Fast3dWindow::Init), which
// reads them as they are: DirectX 11 looks the number of samples up in a table without checking it.
void CheckGraphicsSettings(Ship::ConsoleVariable& cvars);

// One setting of the settings file that a test run sets aside (UseDefaultGraphicsSettings): its name and its value,
// a whole number or, for the internal resolution, a real one.
struct SetAsideSetting {
    const char* name;
    bool isReal;
    int32_t integer;
    float real;
};

// For the tests' runs, which must draw the same whatever the player chose: gives the settings that the window reads
// when it starts (resolution, anti-aliasing, texture filter, borderless fullscreen) their starting values in memory,
// without writing the settings file, and returns what they were. Call it just before Fast3dWindow::Init, and
// PutBackGraphicsSettings with what it returned just after, so that a later save of the settings (the controllers
// save theirs when they start) writes the player's values back as they were. Settings the file does not have, or has
// with a type LibUltraShip does not read, already give the starting value and are left alone.
std::vector<SetAsideSetting> UseDefaultGraphicsSettings(Ship::ConsoleVariable& cvars);
void PutBackGraphicsSettings(Ship::ConsoleVariable& cvars, const std::vector<SetAsideSetting>& setAside);

// Draws the settings' items, for a menu (ImGui calls).
void DrawGraphicsSettings(const std::shared_ptr<Fast::Fast3dWindow>& window);

} // namespace fm

#endif
