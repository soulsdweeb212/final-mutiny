// The log level (src/log_level.h).
#include "log_level.h"

#include <imgui.h>
#include <spdlog/spdlog.h>

#include "libultraship/libultraship.h"
#include "ship/config/ConsoleVariable.h"

namespace fm {

namespace {

struct LevelItem {
    const char* name;
    int level;
};

constexpr LevelItem kItems[] = {
    { "As built", kLogLevelAsBuilt },
    { "Trace", spdlog::level::trace },
    { "Debug", spdlog::level::debug },
    { "Info", spdlog::level::info },
    { "Warning", spdlog::level::warn },
    { "Error", spdlog::level::err },
    { "Critical", spdlog::level::critical },
    { "Off", spdlog::level::off },
};

spdlog::level::level_enum sAsBuilt = spdlog::level::info;

// A number that is no level, as a hand-written settings file may have, counts as kLogLevelAsBuilt.
void SetLevel(int level) {
    const bool known = level >= spdlog::level::trace && level <= spdlog::level::off;
    const auto wanted = known ? static_cast<spdlog::level::level_enum>(level) : sAsBuilt;

    spdlog::default_logger()->set_level(wanted);
}

} // namespace

void RememberLogLevelAsBuilt() {
    sAsBuilt = spdlog::default_logger()->level();
}

void ApplyLogLevel(Ship::ConsoleVariable& cvars) {
    SetLevel(cvars.GetInteger(kLogLevel, kLogLevelAsBuilt));
}

void DrawLogLevel() {
    if (!ImGui::BeginMenu("Log level")) {
        return;
    }
    int chosen = CVarGetInteger(kLogLevel, kLogLevelAsBuilt);
    for (const LevelItem& item : kItems) {
        if (ImGui::RadioButton(item.name, &chosen, item.level)) {
            CVarSetInteger(kLogLevel, chosen);
            CVarSave();
            SetLevel(chosen);
        }
    }
    ImGui::TextDisabled("LibUltraShip's lines in the console and the log.\n"
                        "The game's own lines always print.\n"
                        "At once, and kept for the next start");
    ImGui::EndMenu();
}

} // namespace fm
