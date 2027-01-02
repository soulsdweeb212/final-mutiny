// The Player Console (src/dev/player_console.cpp): a window of F1's Debug menu with each man of the match, live, and a
// log of what happens to the men: every animation that the game starts on one, the animation it replaces, and a man's
// way into the ring and onto the apron. It reads the game only through the functions its program gives it
// (src/dev/inspector_data.h). C++ only.
//
// Keyboard and mouse only: no game pad button opens it. The log keeps its last 5000 lines; Copy and Save take the ones
// that the filters show. Only whether the window shows is saved, in gPlayerConsoleShown.
//
// Adapted from Turnbuckle Dive's src/dev/player_console.h (MIT, Copyright (c) 2026 soulsdweeb212).
#ifndef FM_PLAYER_CONSOLE_H
#define FM_PLAYER_CONSOLE_H

#include <cstdint>
#include <memory>

#include "dev/inspector_data.h"

namespace Fast {
class Fast3dWindow;
} // namespace Fast

namespace fm {

// The window's name in the Debug menu, and the settings file's name for whether it shows.
constexpr const char* kPlayerConsoleWindow = "Player Console";
constexpr const char* kPlayerConsoleShown = "gPlayerConsoleShown";

// Adds the window, hidden unless the settings file says otherwise, and its console command, and starts listening to the
// game, so that the log has what came before the window is opened. Call it once, after StartLibUltraShip and before
// AddDebugMenu (src/debug.h), and list kPlayerConsoleWindow in the Debug menu.
void AddPlayerConsole(const std::shared_ptr<Fast::Fast3dWindow>& window, InspectorReadMen readMen,
                      const InspectorPlayers* players);

// Call it once for each of the game's frames, before the frame is drawn, while the game stands still: moves what
// happened in the frame into the log. Nothing happens in a program without the Player Console.
void PlayerConsoleGameFrame();

// For match_window_close's line: how many pictures have shown the window, and what its log has heard of.
struct PlayerConsoleCounts {
    uint32_t picturesShown = 0;
    uint32_t animations = 0;  // INSPECTOR_EVENT_ANIM
    uint32_t setDirectly = 0; // INSPECTOR_EVENT_ANIM_DIRECT
    uint32_t elsewhere = 0;   // INSPECTOR_EVENT_ANIM_ELSEWHERE
};
PlayerConsoleCounts GetPlayerConsoleCounts();

// Ends the file of the console's player_log command, if there is one. Call it when the window closes.
void ClosePlayerLog();

} // namespace fm

#endif
