// The Match Inspector (src/dev/match_inspector.cpp): a window of F1's Debug menu that shows the match as data, the four
// men and the match's own values, with a map of the ring, and that can pause the game, run it a frame at a time and slow
// it down. Its draw groups hide parts of the scene from the picture, and its draw order lists what the scene draws. It
// reads the game only through the functions its program gives it (src/dev/inspector_data.h). C++ only.
//
// Keys, keyboard only (no game pad button opens or drives it): F5 shows and hides it, F6 pauses and resumes, F7 runs one
// frame and pauses, F8 changes the slow motion (1, 2, 4 and 8 times as long). They work with the window hidden too. The
// Console (F1, Debug, Console) takes the commands pause, step [frames] and slowmo [1 to 16]. None of it is saved: each
// start is at normal speed and not paused, with every draw group shown. Only whether the window shows is saved, in
// gMatchInspectorShown.
//
// Adapted from Turnbuckle Dive's src/dev/inspector.cpp (MIT, Copyright (c) 2026 soulsdweeb212).
#ifndef FM_MATCH_INSPECTOR_H
#define FM_MATCH_INSPECTOR_H

#include <cstdint>
#include <memory>

#include "dev/inspector_data.h"
#include "libultraship/libultraship.h"

namespace Fast {
class Fast3dWindow;
} // namespace Fast

namespace fm {

// The window's name in the Debug menu, and the settings file's name for whether it shows.
constexpr const char* kMatchInspectorWindow = "Match Inspector";
constexpr const char* kMatchInspectorShown = "gMatchInspectorShown";

// Adds the window, hidden unless the settings file says otherwise, and its console commands. Call it once, after
// StartLibUltraShip and before AddDebugMenu (src/debug.h), and list kMatchInspectorWindow in the Debug menu.
// drawSwitches: the draw switches (src/draw_switches.h), or NULL for an inspector without its draw groups and draw order.
void AddMatchInspector(const std::shared_ptr<Fast::Fast3dWindow>& window, InspectorReadMen read,
                       const InspectorDrawSwitches* drawSwitches);

// Call it after each frame is drawn, with the frame's display list, while the game stands still. While the game is
// paused, it keeps drawing that frame, without returning, until the pause ends, a step is asked for or the window
// closes; the Gfx Debugger (src/debug.h) still works meanwhile. Then it counts the frame against the steps asked for.
// The caller must leave the list and everything it points to unchanged until this returns.
void HoldWhilePaused(const std::shared_ptr<Fast::Fast3dWindow>& window, Gfx* frame);

// 1 while the game is paused and no step is left to run, so that HoldWhilePaused will hold the frame.
bool MatchInspectorHolds();

// How many times as long each retrace takes: 1 at normal speed (also in a program without the inspector), 2, 4 and 8
// with F8, up to 16 with the slowmo command.
uint32_t MatchInspectorSlowMotion();

// How many pictures have shown the window, and in how many of those it read a match, for the tests
// (match_window_close prints both).
uint32_t MatchInspectorPicturesShown();
uint32_t MatchInspectorPicturesInMatch();

} // namespace fm

#endif
