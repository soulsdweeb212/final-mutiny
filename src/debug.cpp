// Adapted from Turnbuckle Dive's src/debug.cpp (MIT, Copyright (c) 2026 soulsdweeb212).
#include "debug.h"

#include <imgui.h>

#include <string>
#include <vector>

#include "context.h"
#include "fast/Fast3dWindow.h"
#include "fast/debug/GfxDebugger.h"
#include "ship/config/ConsoleVariable.h"
#include "ship/core/Context.h"
#include "ship/window/gui/Gui.h"
#include "ship/window/gui/GuiMenuBar.h"
#include "ship/window/gui/GuiWindow.h"

namespace fm {

namespace {

// The menu bar. LibUltraShip shows and hides it on F1 (Gui::DrawMenu), and draws it inside its full-window "Main -
// Deck" window, which it opens with a menu bar of its own when this one is showing; so DrawElement fills that window's
// menu bar (ImGui::BeginMenuBar), not a bar of its own. A GuiMenuBar is given its ConsoleVariable and Window here, in
// its constructor: without them it cannot remember whether it is showing.
class DebugMenuBar : public Ship::GuiMenuBar {
  public:
    DebugMenuBar(std::shared_ptr<Ship::ConsoleVariable> cvars, std::shared_ptr<Ship::Window> window,
                 std::vector<std::string> settings)
        : Ship::GuiMenuBar(std::move(cvars), window, "gOpenMenuBar", false), mWindow(std::move(window)),
          mSettings(std::move(settings)) {
    }

  protected:
    // LibUltraShip calls this every frame, with the bar showing or not. While the bar shows, the mouse cursor stays
    // visible; otherwise LibUltraShip hides it a few seconds after the mouse last moved (MouseStateManager), and when
    // the bar closes that countdown starts again. Under a debugger and under WSL the cursor always stays visible
    // (KeepCursorShown, src/context.h).
    void UpdateElement() override {
        bool showing = IsVisible() || mAlwaysShown;

        if (showing == mCursorKept) {
            return;
        }
        mCursorKept = showing;
        mWindow->SetForceCursorVisibility(showing);
        if (showing) {
            mWindow->SetCursorVisibility(true);
        } else {
            mWindow->GetMouseStateManager()->ResetCursorVisibilityTimer();
        }
    }

    // The Settings menu (left out when it has no windows), the Debug menu, then Quit at the bar's right-hand end.
    void DrawElement() override {
        if (!ImGui::BeginMenuBar()) {
            return;
        }
        DrawWindowMenu("Settings", mSettings);
        DrawWindowMenu("Debug", { "Console", "Stats", "Gfx Debugger" });
        DrawQuit();
        ImGui::EndMenuBar();
    }

  private:
    // A menu of GUI windows by name. Each item shows whether its window is open; choosing it opens or closes the
    // window, and LibUltraShip remembers that in the window's CVar (for its own three: "gConsoleEnabled",
    // "gStatsEnabled", "gGfxDebuggerEnabled"; for the Input Editor, "gInputEditorShown").
    void DrawWindowMenu(const char* label, const std::vector<std::string>& names) {
        if (names.empty() || !ImGui::BeginMenu(label)) {
            return;
        }
        for (const std::string& name : names) {
            auto guiWindow = mWindow->GetGui()->GetGuiWindow(name);

            if (guiWindow != nullptr && ImGui::MenuItem(name.c_str(), nullptr, guiWindow->IsVisible())) {
                guiWindow->ToggleVisibility();
            }
        }
        ImGui::EndMenu();
    }

    // Quit, at the right-hand end of the bar. An item in a menu bar takes its text's width and one item spacing
    // (ImGui's MenuItem), so it starts that far from the bar's end. Quit closes the window, as its close button does:
    // the program sees it at its next frame and ends.
    void DrawQuit() {
        const ImGuiStyle& style = ImGui::GetStyle();
        float width = ImGui::CalcTextSize("Quit").x + style.ItemSpacing.x;

        ImGui::SetCursorPosX(ImGui::GetWindowWidth() - width - style.WindowPadding.x);
        if (ImGui::MenuItem("Quit")) {
            mWindow->Close();
        }
    }

    std::shared_ptr<Ship::Window> mWindow;
    std::vector<std::string> mSettings; // the Settings menu's windows
    bool mCursorKept = false; // the cursor is being kept visible (the bar shows, or KeepCursorShown)
    bool mAlwaysShown = KeepCursorShown();
};

} // namespace

void AddDebugMenu(const std::shared_ptr<Fast::Fast3dWindow>& window, std::vector<std::string> settingsWindows) {
    auto cvars = window->GetContext()->GetChildren().GetFirst<Ship::ConsoleVariable>();

    window->GetGui()->SetMenuBar(std::make_shared<DebugMenuBar>(cvars, window, std::move(settingsWindows)));
}

// The Gfx Debugger window's Debug button only asks for a frame (GfxDebugger::RequestDebugging). The program answers by
// giving it a frame's list (DebugDisplayList), and from then on each run of Fast3D (Interpreter::Run) stops at the
// command chosen in the debugger's tree. So the frame is drawn again and again from the same list while the user looks
// at it. LibUltraShip's C helper functions for this (GfxDebuggerRequestDebugging and the rest) find no debugger in this
// setup, so the window's own GfxDebugger is used.
void HoldForGfxDebugger(const std::shared_ptr<Fast::Fast3dWindow>& window, Gfx* frame) {
    auto debugger = window->GetGfxDebugger();

    if (debugger == nullptr || !debugger->IsDebuggingRequested()) {
        return;
    }
    debugger->DebugDisplayList(reinterpret_cast<Fast::F3DGfx*>(frame));
    while (debugger->IsDebugging() && WindowIsRunning()) {
        window->HandleEvents();
        window->DrawAndRunGraphicsCommands(frame, {});
    }
}

} // namespace fm
