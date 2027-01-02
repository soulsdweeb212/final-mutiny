// The Player Console (src/dev/player_console.h).
//
// Once a frame of the game, in the hook of its last graphics task (src/dev/match_window.cpp), the window takes what has
// happened to the men since the frame before and makes a line of each, whether it shows or not. The lines name a man as
// the game's short name has him at that moment.
//
// Adapted from Turnbuckle Dive's src/dev/player_console.cpp (MIT, Copyright (c) 2026 soulsdweeb212).
#include "dev/player_console.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <deque>
#include <string>
#include <vector>

#include <imgui.h>

#include "fast/Fast3dWindow.h"
#include "log_file.h"
#include "ship/config/ConsoleVariable.h"
#include "ship/core/Context.h"
#include "ship/debug/Console.h"
#include "ship/window/gui/Gui.h"
#include "ship/window/gui/GuiWindow.h"

extern "C" {
#include "game.h"
}

namespace fm {

namespace {

// The window's size the first time it shows, and its place from the game window's top left corner: below F1's menu bar
// and whole, its close box too, in a game window of 640x480, its first size. ImGui's own first place is 60 pixels in.
const ImVec2 kWindowSize(600.0f, 420.0f);
const ImVec2 kWindowPlace(20.0f, 30.0f);

constexpr size_t kMostLines = 5000;
constexpr size_t kEventsAtOnce = 256;

// Save's file, in the folder of the settings file, and the first line of it and of player_log's, by which log_file_open
// knows a file that it may write over.
constexpr const char* kSaveName = "player_console.txt";
constexpr const char* kFirstLine = "Final Mutiny's Player Console\n";
constexpr const char* kFirstLinePattern = "Final Mutiny's Player Console%n";

// Where the values lie on the N64, for the Memory list: the men's records D_80159990, with a wrestler's id at +0xA0, and
// the costumes D_8015961C.
constexpr uint32_t kN64Men = 0x80159990;
constexpr uint32_t kN64ManSize = 0x358;
constexpr uint32_t kN64WrestlerId = 0xA0;
constexpr uint32_t kN64Costumes = 0x8015961C;
constexpr uint32_t kN64CostumeSize = 2;

const ImVec4 kInRingColour(0.5f, 1.0f, 0.5f, 1.0f);
const ImVec4 kPlaceColour(1.0f, 0.85f, 0.4f, 1.0f);
const ImVec4 kSetDirectlyColour(0.6f, 0.8f, 1.0f, 1.0f);

// What a line of the log tells of; the first three are the filter's boxes.
enum LineKind { kAnimationLine, kSetDirectlyLine, kPlaceLine, kLostLine };
constexpr int kFilteredKinds = 3;
constexpr int kNoMan = -1;

struct Line {
    LineKind kind;
    int man; // 0 to 3, or kNoMan
    std::string text;
};

// The lines that the log shows: one box for each kind and each man.
struct Filter {
    std::array<bool, kFilteredKinds> kinds = { true, true, true };
    std::array<bool, INSPECTOR_MEN> men = { true, true, true, true };

    bool Lets(const Line& line) const {
        const bool kind = line.kind >= kFilteredKinds || kinds[line.kind];
        const bool man = line.man == kNoMan || men[line.man];

        return kind && man;
    }
};

// Only the game's thread touches these: the window draws and takes the events in its hook.
InspectorReadMen sReadMen = nullptr;
const InspectorPlayers* sPlayers = nullptr;
std::deque<Line> sLines;
PlayerConsoleCounts sCounts;
std::FILE* sPlayerLog = nullptr; // the player_log command's

unsigned AnimationId(int32_t animation) {
    return static_cast<unsigned>(animation) & 0xFFFF;
}

// The places a man's line tells of, from his INSPECTOR_PLACE_RING and INSPECTOR_PLACE_APRON bits.
const char* PlaceName(int32_t place) {
    switch (place) {
    case INSPECTOR_PLACE_RING:
        return "in the ring";
    case INSPECTOR_PLACE_APRON:
        return "on the apron";
    case INSPECTOR_PLACE_RING | INSPECTOR_PLACE_APRON:
        return "in the ring and on the apron";
    }
    return "in neither the ring nor the apron";
}

// The table's cell: the ring, the apron, or the record's number for a place that has no name yet.
std::string WhereText(uint16_t place) {
    char number[16];

    if (place == INSPECTOR_PLACE_RING) {
        return "ring";
    }
    if (place == INSPECTOR_PLACE_APRON) {
        return "apron";
    }
    std::snprintf(number, sizeof(number), "0x%04X", place);
    return number;
}

// "man 0 NAME (0x001)", or "man 0 (0x001)" for a man whom nothing names.
std::string Who(const InspectorEvent& event, const InspectorMan (&men)[INSPECTOR_MEN]) {
    const InspectorMan& man = men[event.slot];
    const bool same = man.wrestler_id == event.wrestler_id; // not when another man has taken the place since
    std::string text = "man " + std::to_string(event.slot);
    char id[16];

    if (same && man.name[0] != '\0') {
        text += " ";
        text += man.name;
    }
    std::snprintf(id, sizeof(id), " (0x%03X)", static_cast<unsigned>(event.wrestler_id) & 0xFFFF);
    return text + id;
}

// What happened, without the man and his place.
std::string What(const InspectorEvent& event) {
    const unsigned animation = AnimationId(event.value);
    const unsigned previous = AnimationId(event.previous);
    char text[128];

    switch (event.kind) {
    case INSPECTOR_EVENT_ANIM:
        if (event.previous == INSPECTOR_ANIM_RESTARTED) {
            std::snprintf(text, sizeof(text), "anim 0x%04X restart  blend %d", animation, event.blend);
        } else {
            std::snprintf(text, sizeof(text), "anim 0x%04X <- 0x%04X  blend %d", animation, previous, event.blend);
        }
        return text;
    case INSPECTOR_EVENT_ANIM_DIRECT:
        std::snprintf(text, sizeof(text), "anim 0x%04X <- 0x%04X  set directly", animation, previous);
        return text;
    case INSPECTOR_EVENT_ANIM_ELSEWHERE:
        std::snprintf(text, sizeof(text), "anim 0x%04X <- 0x%04X  from another record", animation, previous);
        return text;
    case INSPECTOR_EVENT_PLACE:
        std::snprintf(text, sizeof(text), "now %s (was %s)", PlaceName(event.value), PlaceName(event.previous));
        return text;
    }
    return "?";
}

LineKind LineKindOf(InspectorEventKind kind) {
    switch (kind) {
    case INSPECTOR_EVENT_ANIM:
    case INSPECTOR_EVENT_ANIM_ELSEWHERE:
        return kAnimationLine;
    case INSPECTOR_EVENT_ANIM_DIRECT:
        return kSetDirectlyLine;
    case INSPECTOR_EVENT_PLACE:
        break;
    }
    return kPlaceLine;
}

void AddLine(Line line) {
    if (sPlayerLog != nullptr) {
        std::fprintf(sPlayerLog, "frame %u: %s\n", port_frame(), line.text.c_str());
    }
    sLines.push_back(std::move(line));
    if (sLines.size() > kMostLines) {
        sLines.pop_front();
    }
}

void Count(InspectorEventKind kind) {
    sCounts.animations += kind == INSPECTOR_EVENT_ANIM;
    sCounts.setDirectly += kind == INSPECTOR_EVENT_ANIM_DIRECT;
    sCounts.elsewhere += kind == INSPECTOR_EVENT_ANIM_ELSEWHERE;
}

void AddEvent(const InspectorEvent& event, const InspectorMan (&men)[INSPECTOR_MEN]) {
    const std::string who = Who(event, men);
    const std::string what = What(event);
    char text[256];

    std::snprintf(text, sizeof(text), "[%6u] %-24s %s  at (%.1f, %.1f, %.1f)", event.match_frame, who.c_str(),
                  what.c_str(), event.x, event.y, event.z);
    AddLine({ LineKindOf(event.kind), event.slot, text });
    Count(event.kind);
}

// Moves the events since the last call into the log.
void TakeEvents() {
    std::array<InspectorEvent, kEventsAtOnce> events;
    InspectorMan men[INSPECTOR_MEN];
    InspectorMatch match;
    uint32_t lost = 0;
    size_t count = sPlayers->take(events.data(), events.size(), &lost);

    if (count == 0) {
        return;
    }
    sReadMen(men, &match);
    if (lost != 0) {
        AddLine({ kLostLine, kNoMan, "(" + std::to_string(lost) + " events lost: more came than are kept)" });
    }
    while (count != 0) {
        for (size_t i = 0; i < count; i++) {
            AddEvent(events[i], men);
        }
        count = sPlayers->take(events.data(), events.size(), &lost);
    }
}

// Opens a file of the log's lines, with its first line written; null, with log_file_error's reason, when it cannot.
std::FILE* OpenLog(const std::string& path) {
    std::FILE* file = log_file_open(path.c_str(), kFirstLinePattern);

    if (file != nullptr) {
        std::fputs(kFirstLine, file);
    }
    return file;
}

// Ends a file. Returns false if something could not be written.
bool CloseLog(std::FILE* file) {
    const bool written = std::ferror(file) == 0;
    const bool closed = std::fclose(file) == 0;

    return written && closed;
}

class PlayerConsole : public Ship::GuiWindow {
  public:
    PlayerConsole(std::shared_ptr<Ship::ConsoleVariable> cvars, const std::shared_ptr<Ship::Window>& window)
        : Ship::GuiWindow(std::move(cvars), window, kPlayerConsoleShown, false, kPlayerConsoleWindow, kWindowSize,
                          ImGuiWindowFlags_None) {
    }

    void Draw() override {
        if (IsVisible()) {
            const ImVec2 corner = ImGui::GetMainViewport()->Pos;
            const ImVec2 place(corner.x + kWindowPlace.x, corner.y + kWindowPlace.y);
            ImGui::SetNextWindowPos(place, ImGuiCond_FirstUseEver);
        }
        Ship::GuiWindow::Draw();
    }

  protected:
    void UpdateElement() override {
    }

    void DrawElement() override {
        InspectorMan men[INSPECTOR_MEN];
        InspectorMatch match;
        const bool inMatch = sReadMen(men, &match) != 0;

        sCounts.picturesShown++;
        if (inMatch) {
            ImGui::Text("match frame %u", match.match_frame);
            DrawMen(men);
            DrawMemory(men);
        } else {
            ImGui::TextUnformatted("No match: the men show while a match is played.");
        }
        ImGui::Separator();
        DrawFilter();
        DrawButtons();
        DrawLines();
    }

  private:
    static void DrawMen(const InspectorMan (&men)[INSPECTOR_MEN]) {
        const ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit;
        constexpr std::array columns = { "man", "name", "id", "costume", "where", "x y z", "animation", "state" };

        if (!ImGui::BeginTable("men", static_cast<int>(columns.size()), flags)) {
            return;
        }
        for (const char* column : columns) {
            ImGui::TableSetupColumn(column);
        }
        ImGui::TableHeadersRow();
        for (int index = 0; index < INSPECTOR_MEN; index++) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::Text("%d", index);
            ImGui::TableNextColumn();
            if (men[index].wrestler_id == INSPECTOR_NO_MAN) {
                ImGui::TextDisabled("none");
            } else {
                DrawMan(men[index]);
            }
        }
        ImGui::EndTable();
    }

    // The cells of a man's row from his name on.
    static void DrawMan(const InspectorMan& man) {
        const char* state = man.state_name != nullptr ? man.state_name : "";
        const std::string where = WhereText(man.place);

        ImGui::TextUnformatted(man.name);
        ImGui::TableNextColumn();
        ImGui::Text("0x%03X", static_cast<unsigned>(man.wrestler_id));
        ImGui::TableNextColumn();
        if (man.costume == INSPECTOR_NO_COSTUME) {
            ImGui::TextDisabled("?");
        } else {
            ImGui::Text("%d", man.costume);
        }
        ImGui::TableNextColumn();
        if (man.place == INSPECTOR_PLACE_RING) {
            ImGui::TextColored(kInRingColour, "%s", where.c_str());
        } else {
            ImGui::TextUnformatted(where.c_str());
        }
        ImGui::TableNextColumn();
        ImGui::Text("%.0f %.0f %.0f", man.x, man.y, man.z);
        ImGui::TableNextColumn();
        ImGui::Text("0x%04X %d/%d", AnimationId(man.anim_id), man.anim_frame, man.anim_length);
        ImGui::TableNextColumn();
        ImGui::Text("%02X %s", static_cast<unsigned>(man.state), state);
    }

    // Where the values of the table lie, for a debugger and for an emulator.
    static void DrawMemory(const InspectorMan (&men)[INSPECTOR_MEN]) {
        if (!ImGui::TreeNode("Memory")) {
            return;
        }
        for (int index = 0; index < INSPECTOR_MEN; index++) {
            const uint32_t number = static_cast<uint32_t>(index);
            const uint32_t record = kN64Men + number * kN64ManSize;
            const uint32_t wrestlerId = record + kN64WrestlerId;
            const uint32_t costume = kN64Costumes + number * kN64CostumeSize;

            ImGui::Text("man %d  0x%08X (PC %p)  id 0x%08X  costume 0x%08X", index, record, men[index].record,
                        wrestlerId, costume);
        }
        ImGui::TreePop();
    }

    void DrawFilter() {
        ImGui::Checkbox("Animations", &mFilter.kinds[kAnimationLine]);
        ImGui::SetItemTooltip("Each animation that the game starts (func_8012F848), and the one it replaces");
        ImGui::SameLine();
        ImGui::Checkbox("Set directly", &mFilter.kinds[kSetDirectlyLine]);
        ImGui::SetItemTooltip("Animations that changed without that function, seen at the end of the frame");
        ImGui::SameLine();
        ImGui::Checkbox("Place", &mFilter.kinds[kPlaceLine]);
        ImGui::SetItemTooltip("In the ring and on the apron");
        for (int index = 0; index < INSPECTOR_MEN; index++) {
            const std::string label = "man " + std::to_string(index);

            ImGui::SameLine();
            ImGui::Checkbox(label.c_str(), &mFilter.men[index]);
        }
    }

    void DrawButtons() {
        if (ImGui::Button("Clear")) {
            sLines.clear();
            mStatus.clear();
        }
        ImGui::SameLine();
        if (ImGui::Button("Copy")) {
            ImGui::SetClipboardText(ShownLines().c_str());
            mStatus = "Copied";
        }
        ImGui::SameLine();
        if (ImGui::Button("Save")) {
            Save();
        }
        ImGui::SameLine();
        ImGui::Checkbox("Follow", &mFollow);
        ImGui::SetItemTooltip("Keeps the newest line in view while the log stands at its end");
        ImGui::SameLine();
        ImGui::TextDisabled("%zu lines  %s", sLines.size(), mStatus.c_str());
    }

    // The lines that the filter lets through, as text.
    std::string ShownLines() const {
        std::string text;

        for (const Line& line : sLines) {
            if (mFilter.Lets(line)) {
                text += line.text;
                text += '\n';
            }
        }
        return text;
    }

    void Save() {
        const std::string path = Ship::Context::GetPathRelativeToAppDirectory(kSaveName);
        std::FILE* file = OpenLog(path);

        if (file == nullptr) {
            mStatus = "Could not write " + path + ": " + log_file_error();
            return;
        }
        std::fputs(ShownLines().c_str(), file);
        mStatus = CloseLog(file) ? "Saved " + path : "Could not write all of " + path;
    }

    static void DrawLine(const Line& line) {
        if (line.kind == kPlaceLine) {
            ImGui::TextColored(kPlaceColour, "%s", line.text.c_str());
        } else if (line.kind == kSetDirectlyLine) {
            ImGui::TextColored(kSetDirectlyColour, "%s", line.text.c_str());
        } else {
            ImGui::TextUnformatted(line.text.c_str());
        }
    }

    void DrawLines() {
        ImGui::BeginChild("log", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar);
        mShown.clear();
        for (size_t i = 0; i < sLines.size(); i++) {
            if (mFilter.Lets(sLines[i])) {
                mShown.push_back(i);
            }
        }
        // Only the lines in view are drawn, so a full log costs little.
        ImGuiListClipper clipper;
        clipper.Begin(static_cast<int>(mShown.size()));
        while (clipper.Step()) {
            for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; row++) {
                DrawLine(sLines[mShown[row]]);
            }
        }
        const bool atEnd = ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 1.0f;
        if (mFollow && atEnd) {
            ImGui::SetScrollHereY(1.0f);
        }
        ImGui::EndChild();
    }

    Filter mFilter;
    bool mFollow = true;
    std::string mStatus;        // what Copy or Save did
    std::vector<size_t> mShown; // the lines that pass the filter, by their place in sLines
};

// For the tests: writes every line from now on to a file too, each behind the game's frame that it came in.
int32_t PlayerLogCommand(std::shared_ptr<Ship::Console>, std::vector<std::string> args, std::string* output) {
    std::string problem;

    if (args.size() != 2) {
        problem = "player_log: the path of a file, without spaces";
    } else {
        ClosePlayerLog();
        sPlayerLog = OpenLog(args[1]);
        if (sPlayerLog == nullptr) {
            problem = "player_log: " + args[1] + ": " + log_file_error();
        }
    }
    if (problem.empty()) {
        return 0;
    }
    if (output != nullptr) {
        *output = problem;
    }
    return 1;
}

void AddConsoleCommand(const std::shared_ptr<Fast::Fast3dWindow>& window) {
    auto console = window->GetContext()->GetChildren().GetFirst<Ship::Console>();
    const Ship::CommandArgument path = { "path", Ship::ArgumentType::TEXT, false };

    if (console == nullptr) {
        return;
    }
    console->AddCommand("player_log", { PlayerLogCommand, "Write the Player Console's lines to a file too", { path } });
}

} // namespace

void AddPlayerConsole(const std::shared_ptr<Fast::Fast3dWindow>& window, InspectorReadMen readMen,
                      const InspectorPlayers* players) {
    auto cvars = window->GetContext()->GetChildren().GetFirst<Ship::ConsoleVariable>();

    sReadMen = readMen;
    sPlayers = players;
    sPlayers->listen();
    window->GetGui()->AddGuiWindow(std::make_shared<PlayerConsole>(cvars, window));
    AddConsoleCommand(window);
}

void PlayerConsoleGameFrame() {
    if (sPlayers == nullptr) {
        return;
    }
    sPlayers->frame();
    TakeEvents();
}

PlayerConsoleCounts GetPlayerConsoleCounts() {
    return sCounts;
}

void ClosePlayerLog() {
    if (sPlayerLog == nullptr) {
        return;
    }
    if (!CloseLog(sPlayerLog)) {
        std::printf("player_log: the file could not be written\n");
    }
    sPlayerLog = nullptr;
}

} // namespace fm
