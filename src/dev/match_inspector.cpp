// The Match Inspector (src/dev/match_inspector.h).
//
// ---- Where it runs ----
// The window draws in the hook of the frame's last graphics task (src/dev/match_window.cpp), on the game's thread, while
// the game's own threads stand still. So the records it reads do not change while it reads them. A pause keeps the game
// in that hook: HoldWhilePaused draws the same frame again and again, and the game's memory, which the frame's list
// points into, stays as it is. The pads are not read meanwhile, and no retrace comes, so the game and its sound stand
// still. Slow motion makes each retrace take longer (src/dev/retrace_clock.h); the game still counts one retrace at a
// time, so it plays as at normal speed, only slower. Its sound is muted meanwhile, since the synthesizer then makes too
// little of it to play without breaks.
//
// Adapted from Turnbuckle Dive's src/dev/inspector.cpp (MIT, Copyright (c) 2026 soulsdweeb212).
#include "dev/match_inspector.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include <imgui.h>

#include "audio/sound_output.h"
#include "debug.h"
#include "fast/Fast3dWindow.h"
#include "ship/config/ConsoleVariable.h"
#include "ship/core/Context.h"
#include "ship/debug/Console.h"
#include "ship/window/gui/GameOverlay.h"
#include "ship/window/gui/Gui.h"
#include "ship/window/gui/GuiWindow.h"

namespace fm {

namespace {

// The window's size the first time it shows.
const ImVec2 kWindowSize(520.0f, 460.0f);

// The slow motion: F8 doubles it up to kSlowMotionByKey, then goes back to normal; the slowmo command takes up to
// kSlowMotionMost.
constexpr uint32_t kNormalSpeed = 1;
constexpr uint32_t kSlowMotionByKey = 8;
constexpr uint32_t kSlowMotionMost = 16;

// The ring map: kMapSize pixels wide, showing x and z from -kMapRange to kMapRange. The ring's corners are at
// (+-230, +-230) (D_8014D1A8), so the apron and some of the floor around it are on the map too.
constexpr float kMapSize = 260.0f;
constexpr float kMapRange = 460.0f;
constexpr float kRingHalf = 230.0f;
constexpr float kHeadingLine = 40.0f; // the length of the line that shows where a man faces, in the game's units
constexpr float kManDot = 5.0f;
constexpr int32_t kAnglesInTurn = 0x1000; // the game's angle of a full turn
constexpr int32_t kAngleInOneTurn = kAnglesInTurn - 1; // the angles of one turn, 0 to 0xFFF
constexpr float kFullTurn = static_cast<float>(kAnglesInTurn);
constexpr int32_t kDegreesInTurn = 360;
constexpr float kTwoPi = 6.2831853f;

// Where "PAUSED" shows, from the window's top left corner, in pixels.
constexpr float kPausedX = 20.0f;
constexpr float kPausedY = 20.0f;

// The scene's draw groups in the order in which the game draws them (4, 1 and 2 together), and what each one holds: seen
// by hiding each one at a time (docs/GAME_CODE.md, "Draw groups").
struct DrawGroup {
    int group;
    const char* what;
};
constexpr DrawGroup kDrawGroups[] = {
    { 0, "arena, men outside on the far side" },
    { 6, "ring mat" },
    { 3, "ring posts, turnbuckles, cage" },
    { 4, "men in the ring, ropes" },
    { 1, "men at the ropes, far side" },
    { 2, "men at the ropes, near side" },
    { 5, "HUD, lens flares, men outside on the near side" },
};

// The table of the draw order: at most as many chains as the game's list of the scene holds, and its height in pixels.
constexpr size_t kMostDrawBlocks = 900;
constexpr float kDrawOrderHeight = 240.0f;

// The colours of the four men, in the table's headers and on the map.
const ImVec4 kManColour[INSPECTOR_MEN] = { { 1.0f, 0.85f, 0.2f, 1.0f },
                                           { 0.4f, 0.75f, 1.0f, 1.0f },
                                           { 0.6f, 1.0f, 0.5f, 1.0f },
                                           { 1.0f, 0.5f, 0.6f, 1.0f } };

// What the inspector asks of the game. Never saved. Only the game's thread touches it: the window draws in its hook.
struct InspectorControl {
    bool paused = false;
    int stepsLeft = 0;          // game frames still to run before the pause holds again
    uint32_t slow = kNormalSpeed; // how many times as long each retrace takes
};

InspectorControl sControl;
uint32_t sPicturesShown = 0;
uint32_t sPicturesInMatch = 0; // of those, the ones in which the reader found a match

void TogglePause() {
    sControl.paused = !sControl.paused;
    sControl.stepsLeft = 0;
}

void Step(int frames) {
    sControl.paused = true;
    sControl.stepsLeft = frames > 0 ? frames : 1;
}

void SetSlowMotion(uint32_t slow) {
    sControl.slow = slow;
    MuteSoundOutput(slow > kNormalSpeed);
}

void CycleSlowMotion() {
    if (sControl.slow >= kSlowMotionByKey) {
        SetSlowMotion(kNormalSpeed);
    } else {
        SetSlowMotion(sControl.slow * 2);
    }
}

// "NAME (0x001)", or the id alone for a man whom nothing names.
std::string WrestlerText(const InspectorMan& man) {
    char id[16];

    std::snprintf(id, sizeof(id), "0x%03X", static_cast<unsigned>(man.wrestler_id) & 0xFFFF);
    if (man.name[0] == '\0') {
        return id;
    }
    return std::string(man.name) + " (" + id + ")";
}

std::string RoleText(const InspectorMan& man) {
    std::string text = (man.role & INSPECTOR_ROLE_COMPUTER) != 0 ? "computer" : "player";

    if ((man.role & INSPECTOR_ROLE_REFEREE) != 0) {
        text += ", referee";
    }
    if ((man.role & INSPECTOR_ROLE_MANAGER) != 0) {
        text += ", manager or run-in";
    }
    if ((man.role & INSPECTOR_ROLE_OTHER_TEAM) != 0) {
        text += ", other team";
    }
    return text;
}

std::string PlaceText(uint16_t place) {
    if ((place & INSPECTOR_PLACE_RING) != 0) {
        return "in the ring";
    }
    if ((place & INSPECTOR_PLACE_APRON) != 0) {
        return "on the apron";
    }
    char text[16];
    std::snprintf(text, sizeof(text), "0x%X", place);
    return text;
}

class MatchInspector : public Ship::GuiWindow {
  public:
    MatchInspector(std::shared_ptr<Ship::ConsoleVariable> cvars, std::shared_ptr<Fast::Fast3dWindow> window,
                   InspectorReadMen read, const InspectorDrawSwitches* drawSwitches)
        : Ship::GuiWindow(std::move(cvars), window, kMatchInspectorShown, false, kMatchInspectorWindow, kWindowSize,
                          ImGuiWindowFlags_None),
          mGameWindow(std::move(window)), mRead(read), mDrawSwitches(drawSwitches) {
    }

  protected:
    // LibUltraShip calls this for every window at every picture, shown or not, so the keys work with the window
    // hidden too.
    void UpdateElement() override {
        if (ImGui::IsKeyPressed(ImGuiKey_F5, false)) {
            ToggleVisibility();
        }
        if (ImGui::IsKeyPressed(ImGuiKey_F6, false)) {
            TogglePause();
        }
        if (ImGui::IsKeyPressed(ImGuiKey_F7, false)) {
            Step(1);
        }
        if (ImGui::IsKeyPressed(ImGuiKey_F8, false)) {
            CycleSlowMotion();
        }
        if (sControl.paused) {
            // TextDraw draws only in the picture it is called for, so it is called for each.
            const ImVec4 white(1.0f, 1.0f, 1.0f, 1.0f);
            mGameWindow->GetGui()->GetGameOverlay()->TextDraw(kPausedX, kPausedY, true, white, "PAUSED");
        }
    }

    void DrawElement() override {
        InspectorMan men[INSPECTOR_MEN];
        InspectorMatch match;
        const bool inMatch = mRead(men, &match) != 0;

        sPicturesShown++;
        if (inMatch) {
            sPicturesInMatch++;
        }
        DrawButtons();
        if (!inMatch) {
            ImGui::Text("frame %u", match.game_frame);
            ImGui::TextUnformatted("No match: the table fills while a match is played.");
            return;
        }
        DrawMatchLines(match);
        DrawTable(men);
        DrawRing(men, match);
        if (mDrawSwitches != nullptr) {
            DrawGroups(*mDrawSwitches);
            DrawOrder(*mDrawSwitches);
        }
    }

  private:
    static void DrawButtons() {
        const char* pause = sControl.paused ? "Resume (F6)" : "Pause (F6)";

        if (ImGui::Button(pause)) {
            TogglePause();
        }
        ImGui::SameLine();
        if (ImGui::Button("Step (F7)")) {
            Step(1);
        }
        ImGui::SameLine();
        if (ImGui::Button("Slow motion (F8)")) {
            CycleSlowMotion();
        }
        ImGui::SameLine();
        ImGui::Text("x%u", sControl.slow);
    }

    static void DrawMatchLines(const InspectorMatch& match) {
        ImGui::Text("frame %u   match frame %u   phase %d (%s)   seed %08X", match.game_frame, match.match_frame,
                    match.phase, match.phase_name, match.seed);
        const bool backstage = match.area >= INSPECTOR_FIRST_BACKSTAGE_AREA;
        const char* areaKind = backstage ? "backstage area" : "ring";
        ImGui::Text("men %d   match flags %08X   %s %d", match.men, match.match_flags, areaKind, match.area);
        if (match.pause_menu != 0) {
            ImGui::SameLine();
            ImGui::Text("   pause menu (controller %d)", match.paused_by);
        }
    }

    // One row of the table: its name, then a cell for each man, left empty for a place without one.
    template <typename Cell> static void Row(const char* name, const InspectorMan (&men)[INSPECTOR_MEN], Cell cell) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(name);
        for (int index = 0; index < INSPECTOR_MEN; index++) {
            ImGui::TableNextColumn();
            if (men[index].wrestler_id != INSPECTOR_NO_MAN) {
                cell(men[index]);
            }
        }
    }

    static void DrawTable(const InspectorMan (&men)[INSPECTOR_MEN]) {
        const ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg;

        if (!ImGui::BeginTable("men", 1 + INSPECTOR_MEN, flags)) {
            return;
        }
        ImGui::TableNextRow(ImGuiTableRowFlags_Headers);
        ImGui::TableNextColumn();
        for (int index = 0; index < INSPECTOR_MEN; index++) {
            ImGui::TableNextColumn();
            ImGui::TextColored(kManColour[index], "man %d", index);
        }
        Row("wrestler", men, [](const InspectorMan& man) { ImGui::TextWrapped("%s", WrestlerText(man).c_str()); });
        Row("costume", men, [](const InspectorMan& man) {
            if (man.costume == INSPECTOR_NO_COSTUME) {
                ImGui::TextUnformatted("?");
            } else {
                ImGui::Text("%d", man.costume);
            }
        });
        Row("plays", men, [](const InspectorMan& man) { ImGui::TextUnformatted(RoleText(man).c_str()); });
        Row("state", men, [](const InspectorMan& man) {
            const char* name = man.state_name != nullptr ? man.state_name : "";
            ImGui::Text("%02X %s", static_cast<unsigned>(man.state), name);
        });
        Row("step", men, [](const InspectorMan& man) { ImGui::Text("%d", man.step); });
        Row("animation", men, [](const InspectorMan& man) {
            ImGui::Text("%04X frame %d", static_cast<unsigned>(man.anim_id & 0xFFFF), man.anim_frame);
        });
        Row("frames left", men, [](const InspectorMan& man) { ImGui::Text("%d", man.anim_frames_left); });
        Row("x y z", men, [](const InspectorMan& man) { ImGui::Text("%.0f %.0f %.0f", man.x, man.y, man.z); });
        Row("angle", men, [](const InspectorMan& man) {
            const int32_t inOneTurn = man.angle & kAngleInOneTurn; // as tools/gdb/man.py shows it too
            const int32_t degrees = inOneTurn * kDegreesInTurn / kAnglesInTurn;
            ImGui::Text("0x%03X (%d deg)", static_cast<unsigned>(inOneTurn), degrees);
        });
        Row("place", men, [](const InspectorMan& man) { ImGui::TextUnformatted(PlaceText(man.place).c_str()); });
        Row("health", men, [](const InspectorMan& man) { ImGui::Text("%d / %d", man.health, man.health_max); });
        Row("spirit", men, [](const InspectorMan& man) {
            if (man.special_on) {
                ImGui::Text("SPECIAL %d", man.special);
            } else {
                ImGui::Text("%d", man.spirit);
            }
        });
        Row("body", men, [](const InspectorMan& man) {
            ImGui::Text("%.0f %.0f %.0f %.0f %.0f", man.body[0], man.body[1], man.body[2], man.body[3], man.body[4]);
        });
        Row("opponent", men, [](const InspectorMan& man) { ImGui::Text("%d", man.opponent); });
        Row("distance", men, [](const InspectorMan& man) { ImGui::Text("%.0f", man.distance); });
        Row("partner", men, [](const InspectorMan& man) { ImGui::Text("%d", man.partner); });
        Row("held by (inferred)", men, [](const InspectorMan& man) { ImGui::Text("%d", man.held_by); });
        Row("2nd attacker (inferred)", men, [](const InspectorMan& man) { ImGui::Text("%d", man.second_attacker); });
        ImGui::EndTable();
    }

    // The ring from above: x to the right, z up. Each man is a dot in his colour with a line where he faces. Which way
    // angle 0 faces is not established: the line takes Turnbuckle Dive's, 0 towards +z and 0x400 towards +x (inferred).
    static void DrawRing(const InspectorMan (&men)[INSPECTOR_MEN], const InspectorMatch& match) {
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        ImDrawList* draw = ImGui::GetWindowDrawList();
        auto at = [&origin](float x, float z) {
            const float left = (x + kMapRange) / (2.0f * kMapRange) * kMapSize;
            const float down = (kMapRange - z) / (2.0f * kMapRange) * kMapSize;
            return ImVec2(origin.x + left, origin.y + down);
        };

        ImGui::Dummy(ImVec2(kMapSize, kMapSize));
        draw->AddRectFilled(at(-kMapRange, kMapRange), at(kMapRange, -kMapRange), IM_COL32(30, 30, 40, 255));
        draw->AddRectFilled(at(-kRingHalf, kRingHalf), at(kRingHalf, -kRingHalf), IM_COL32(70, 70, 90, 255));
        draw->AddRect(at(-kRingHalf, kRingHalf), at(kRingHalf, -kRingHalf), IM_COL32(220, 220, 220, 255));
        for (int index = 0; index < INSPECTOR_MEN; index++) {
            const InspectorMan& man = men[index];

            if (man.wrestler_id == INSPECTOR_NO_MAN || !std::isfinite(man.x) || !std::isfinite(man.z)) {
                continue;
            }
            const float turn = static_cast<float>(man.angle) * kTwoPi / kFullTurn;
            const ImU32 colour = ImGui::ColorConvertFloat4ToU32(kManColour[index]);
            const ImVec2 place = at(man.x, man.z);
            const ImVec2 facing = at(man.x + std::sin(turn) * kHeadingLine, man.z + std::cos(turn) * kHeadingLine);
            draw->AddLine(place, facing, colour, 2.0f);
            draw->AddCircleFilled(place, kManDot, colour);
        }
        if (match.area >= INSPECTOR_FIRST_BACKSTAGE_AREA) {
            ImGui::TextUnformatted("Backstage: the map shows the ring's place only.");
        }
    }

    // A box for each draw group, ticked while it shows, and one for the HUD alone.
    static void DrawGroups(const InspectorDrawSwitches& switches) {
        ImGui::SeparatorText("Draw groups");
        uint32_t hidden = switches.groups();
        for (const DrawGroup& entry : kDrawGroups) {
            const uint32_t bit = 1u << entry.group;
            const std::string label = std::to_string(entry.group) + ": " + entry.what;
            bool shown = (hidden & bit) == 0;
            if (ImGui::Checkbox(label.c_str(), &shown)) {
                hidden ^= bit;
                switches.set_groups(hidden);
            }
        }
        bool hudShown = switches.hud_inspector() == 0;
        if (ImGui::Checkbox("HUD only (keeps the pause menu and fades)", &hudShown)) {
            switches.set_hud_inspector(hudShown ? 0 : 1);
        }
        if (switches.hud_elsewhere() != 0) {
            ImGui::TextDisabled("The HUD is hidden by F1, Enhancements or --hide-hud.");
        }
        ImGui::TextDisabled("From the next frame; F7 shows it while paused.");
    }

    static const char* KindText(const InspectorDrawBlock& block) {
        if (block.mesh != 0) {
            return block.flat != 0 ? "mesh 2D" : "mesh";
        }
        return block.flat != 0 ? "list 2D" : "list";
    }

    static const char* DrawnText(const InspectorDrawBlock& block) {
        if (block.hidden_by_game != 0) {
            return "hidden";
        }
        return block.switched_off != 0 ? "switched off" : "yes";
    }

    static void DrawOrderRow(int number, const InspectorDrawBlock& block) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::Text("%d", number);
        ImGui::TableNextColumn();
        ImGui::Text("%u", static_cast<unsigned>(block.group));
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(KindText(block));
        ImGui::TableNextColumn();
        ImGui::Text("%.0f", block.depth);
        ImGui::TableNextColumn();
        ImGui::Text("%.0f", block.z);
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(DrawnText(block));
    }

    // The scene's chains in the order that the game has sorted them in. A match has no depth buffer, so this order,
    // within the order of the draw groups, decides what covers what.
    static void DrawOrder(const InspectorDrawSwitches& switches) {
        static InspectorDrawBlock blocks[kMostDrawBlocks];
        const ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY;

        if (!ImGui::CollapsingHeader("Draw order (depth sort)")) {
            return;
        }
        const size_t inScene = switches.read_blocks(blocks, kMostDrawBlocks);
        const int count = static_cast<int>(std::min(inScene, kMostDrawBlocks));
        ImGui::Text("%d chains of work blocks, farthest first", count);
        if (!ImGui::BeginTable("order", 6, flags, ImVec2(0.0f, kDrawOrderHeight))) {
            return;
        }
        ImGui::TableSetupScrollFreeze(0, 1); // the headers stay in view
        for (const char* name : { "#", "group", "kind", "depth", "z", "drawn" }) {
            ImGui::TableSetupColumn(name);
        }
        ImGui::TableHeadersRow();
        ImGuiListClipper clipper;
        clipper.Begin(count);
        while (clipper.Step()) {
            for (int index = clipper.DisplayStart; index < clipper.DisplayEnd; index++) {
                DrawOrderRow(index, blocks[index]);
            }
        }
        ImGui::EndTable();
    }

    std::shared_ptr<Fast::Fast3dWindow> mGameWindow;
    InspectorReadMen mRead;
    const InspectorDrawSwitches* mDrawSwitches;
};

// The number after a console command, or fallback when it has none. Returns false for a number out of least..most.
bool CommandNumber(const std::vector<std::string>& args, long least, long most, long fallback, long* number) {
    if (args.size() < 2) {
        *number = fallback;
        return true;
    }
    char* end = nullptr;
    const long given = std::strtol(args[1].c_str(), &end, 10);
    if (end == args[1].c_str() || *end != '\0' || given < least || given > most) {
        return false;
    }
    *number = given;
    return true;
}

int32_t PauseCommand(std::shared_ptr<Ship::Console>, std::vector<std::string>, std::string*) {
    TogglePause();
    return 0;
}

int32_t StepCommand(std::shared_ptr<Ship::Console>, std::vector<std::string> args, std::string* output) {
    const long most = 1000000;
    long frames = 0;

    if (!CommandNumber(args, 1, most, 1, &frames)) {
        if (output != nullptr) {
            *output = "step: a number of frames from 1 to 1000000";
        }
        return 1;
    }
    Step(static_cast<int>(frames));
    return 0;
}

int32_t SlowMotionCommand(std::shared_ptr<Ship::Console>, std::vector<std::string> args, std::string* output) {
    long slow = 0;

    if (!CommandNumber(args, kNormalSpeed, kSlowMotionMost, kNormalSpeed, &slow)) {
        if (output != nullptr) {
            *output = "slowmo: a factor from 1 to 16";
        }
        return 1;
    }
    SetSlowMotion(static_cast<uint32_t>(slow));
    return 0;
}

void AddConsoleCommands(const std::shared_ptr<Fast::Fast3dWindow>& window) {
    auto console = window->GetContext()->GetChildren().GetFirst<Ship::Console>();
    const Ship::CommandArgument frames = { "frames", Ship::ArgumentType::NUMBER, true };
    const Ship::CommandArgument factor = { "factor", Ship::ArgumentType::NUMBER, true };

    if (console == nullptr) {
        return;
    }
    console->AddCommand("pause", { PauseCommand, "Pause or resume the game (F6)", {} });
    console->AddCommand("step", { StepCommand, "Run that many frames (1 if left out), then pause (F7)", { frames } });
    console->AddCommand("slowmo",
                        { SlowMotionCommand, "Make each retrace take that many times as long, 1 to 16 (F8)", { factor } });
}

} // namespace

void AddMatchInspector(const std::shared_ptr<Fast::Fast3dWindow>& window, InspectorReadMen read,
                       const InspectorDrawSwitches* drawSwitches) {
    auto cvars = window->GetContext()->GetChildren().GetFirst<Ship::ConsoleVariable>();

    window->GetGui()->AddGuiWindow(std::make_shared<MatchInspector>(cvars, window, read, drawSwitches));
    AddConsoleCommands(window);
}

void HoldWhilePaused(const std::shared_ptr<Fast::Fast3dWindow>& window, Gfx* frame) {
    while (MatchInspectorHolds() && WindowIsRunning()) {
        window->HandleEvents();
        window->DrawAndRunGraphicsCommands(frame, {});
        HoldForGfxDebugger(window, frame);
    }
    if (sControl.stepsLeft > 0) {
        sControl.stepsLeft--;
    }
}

bool MatchInspectorHolds() {
    return sControl.paused && sControl.stepsLeft == 0;
}

uint32_t MatchInspectorSlowMotion() {
    return sControl.slow;
}

uint32_t MatchInspectorPicturesShown() {
    return sPicturesShown;
}

uint32_t MatchInspectorPicturesInMatch() {
    return sPicturesInMatch;
}

} // namespace fm
