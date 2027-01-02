// The debugging tools in a LibUltraShip window: a menu bar that F1 shows and hides, with a Settings menu (the program's
// own settings, such as the Input Editor and the graphics settings), an Enhancements menu (what the port adds to the
// game), a Debug menu that opens LibUltraShip's Console, Stats and Gfx Debugger windows, and Quit at its right-hand
// end; and the frozen frame that the Gfx Debugger's Debug button asks for. C++ only.
// Adapted from Turnbuckle Dive's src/debug.h (MIT, Copyright (c) 2026 soulsdweeb212).
#ifndef FM_DEBUG_H
#define FM_DEBUG_H

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "libultraship/libultraship.h"

namespace Fast {
class Fast3dWindow;
} // namespace Fast

namespace fm {

// Gives the window the menu bar. Call it once, after StartLibUltraShip (src/context.h). The bar starts hidden; F1 shows
// it, and LibUltraShip remembers in the program's settings file whether it was showing. Its menus, left to right, each
// list the GUI windows they open by name and draw their own items (ImGui calls), in the order below; a menu with
// neither is left out:
// - Settings, the program's own settings: settingsWindows ("Input Editor"), then drawSettings (the graphics settings).
// - Enhancements, what the port adds to the game, in a menu of its own as Ship of Harkinian has one: drawEnhancements
//   first, then enhancementWindows.
// - Debug: extraWindows, the program's own GUI windows, then LibUltraShip's Console, Stats and Gfx Debugger.
//   drawDebug, when given, draws the program's own items after them.
// At the bar's right-hand end, Quit closes the window; Reset, shown only when onReset is given, calls it: the game's
// windows give it (src/dev/match_window.cpp), the asset viewer does not.
void AddDebugMenu(const std::shared_ptr<Fast::Fast3dWindow>& window, std::vector<std::string> extraWindows = {},
                  std::vector<std::string> settingsWindows = {}, std::function<void()> onReset = {},
                  std::function<void()> drawSettings = {}, std::vector<std::string> enhancementWindows = {},
                  std::function<void()> drawEnhancements = {}, std::function<void()> drawDebug = {});

// Call it after each frame is drawn, with the frame's display list. When the Gfx Debugger's Debug button was pressed,
// it hands the list to the Gfx Debugger and then keeps drawing that same frame, without returning, until the
// debugger's Resume Game button is pressed or the window closes. Meanwhile the debugger shows the frame's commands as a
// tree, and clicking a command draws the frame only up to it. The caller must leave the list and everything it points
// to unchanged until this returns.
void HoldForGfxDebugger(const std::shared_ptr<Fast::Fast3dWindow>& window, Gfx* frame);

} // namespace fm

#endif
