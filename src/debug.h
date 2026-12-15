// The debugging tools in a LibUltraShip window: a menu bar that F1 shows and hides, with a Settings menu of the
// program's settings windows (such as the Input Editor), a Debug menu that opens LibUltraShip's Console, Stats and Gfx
// Debugger windows, and Quit at its right-hand end; and the frozen frame that the Gfx Debugger's Debug button asks for.
// C++ only.
// Adapted from Turnbuckle Dive's src/debug.h (MIT, Copyright (c) 2026 soulsdweeb212), without its Enhancements menu
// and its Reset item, which belong to parts of the port that do not exist yet.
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
// it, and LibUltraShip remembers in the program's settings file whether it was showing. settingsWindows: the names of
// the GUI windows that the Settings menu opens and closes, which the program has added to the window's GUI; without
// any, there is no Settings menu.
void AddDebugMenu(const std::shared_ptr<Fast::Fast3dWindow>& window, std::vector<std::string> settingsWindows = {});

// Call it after each frame is drawn, with the frame's display list. When the Gfx Debugger's Debug button was pressed,
// it hands the list to the Gfx Debugger and then keeps drawing that same frame, without returning, until the
// debugger's Resume Game button is pressed or the window closes. Meanwhile the debugger shows the frame's commands as a
// tree, and clicking a command draws the frame only up to it. The caller must leave the list and everything it points
// to unchanged until this returns.
void HoldForGfxDebugger(const std::shared_ptr<Fast::Fast3dWindow>& window, Gfx* frame);

} // namespace fm

#endif
