// The log level: which of LibUltraShip's lines reach the console and the log. The game's own lines do not go through
// LibUltraShip's log, so they always print. Chosen in F1's Debug menu, as Ship of Harkinian has it among its developer
// tools. C++ only.
#ifndef FM_LOG_LEVEL_H
#define FM_LOG_LEVEL_H

namespace Ship {
class ConsoleVariable;
} // namespace Ship

namespace fm {

// The settings file's name for it: one of spdlog's levels, 0 (trace) to 6 (off), or kLogLevelAsBuilt for the level
// that the build chose (src/context.cpp, GameLogger).
constexpr const char* kLogLevel = "gLogLevel";
constexpr int kLogLevelAsBuilt = -1;

// Keeps the level that LibUltraShip's log started with. Call it once the log has started.
void RememberLogLevelAsBuilt();

// Gives LibUltraShip's log the level that the settings name.
void ApplyLogLevel(Ship::ConsoleVariable& cvars);

// The Debug menu's item (ImGui calls). A choice takes effect at once and is saved.
void DrawLogLevel();

} // namespace fm

#endif
