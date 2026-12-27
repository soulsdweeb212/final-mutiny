// The Sound Player (src/dev/sound_player.h).
//
// Three tabs list what the game can play: its songs (by song number, with what the song table makes of each), its sound
// effects (by effect number, in the order their streams are stored in the ROM) and the menus' sounds (by the ids the
// menus use, with the effect each plays). Each row has a play button and, while it plays, a stop button. A filter
// shows one kind of song or one category of effect.
//
// A song is started as the game starts one, with the game's song requester func_80017C64 (sp_request_song): it fades
// out what plays, waits 15 frames once that is quiet, loads the new song and starts it (a layered song then crossfades
// to its part), so the window asks again at every game frame until the song plays, for at most kRequestFrames frames.
// The game's screens ask for their own song at every frame and would take the player's away at once, so while the
// player has a song their requests wait (sp_take_songs). When the player's song is stopped or ends, or the game goes on
// to another screen (another overlay, another screen of the menus or around a match, or a screen that asks for another
// song: sp_scene_changed), the songs go back to the game (sp_give_songs) and the screen starts its own again.
//
// The window acts once a game frame (port_frame), never more: the Gfx Debugger and the Match Inspector's pause draw the
// same frame again and again while the game stands still, and the requester counts its waits in its own calls.
//
// Adapted from Turnbuckle Dive's src/dev/sound_player.cpp (MIT, Copyright (c) 2026 soulsdweeb212).
#include "dev/sound_player.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include <imgui.h>

#include "fast/Fast3dWindow.h"
#include "ship/config/ConsoleVariable.h"
#include "ship/core/Context.h"
#include "ship/debug/Console.h"
#include "ship/window/gui/Gui.h"
#include "ship/window/gui/GuiWindow.h"

extern "C" {
#include "audio/music.h"
#include "audio/sound.h"
#include "dev/sound_player_game.h"
#include "game.h"
#include "game_sdk.h"
}

namespace {

constexpr const char* kSoundPlayerWindow = "Sound Player";
constexpr const char* kSoundPlayerShown = "gSoundPlayerShown";
const ImVec2 kWindowSize(600.0f, 460.0f);

// How long the window keeps asking for a song: ten seconds of the game's frames. A fade is at most 255 frames, the
// requester's wait 15 and a layered song's crossfade 16 more.
constexpr int kRequestFrames = 600;

// The fade the player's songs start with, the most the slider gives, and the fade when a song has ended or did not
// start (nothing left to fade).
constexpr int kStartingFade = 16;
constexpr int kMostFade = 255;
constexpr int kQuickFade = 1;

// An effect's volume as written, and the most the slider gives.
constexpr int kEffectVolumeAsWritten = 0x80;
constexpr int kMostEffectVolume = 255;
constexpr int kMostGameVolume = 127;

const ImVec4 kPlayingColour(0.4f, 0.9f, 0.4f, 1.0f);

// The song table's kinds, and the filter's choices: all, then each kind.
constexpr const char* kSongFilters[] = { "All", "Songs", "Layered parts", "Jingles" };
constexpr int kAllSongs = 0;

const char* KindName(SpSongKind kind) {
    switch (kind) {
    case SP_SONG_SINGLE:
        return "Song";
    case SP_SONG_LAYERED:
        return "Layered part";
    case SP_SONG_JINGLE:
        return "Jingle";
    case SP_SONG_NONE:
        break;
    }
    return "none";
}

int SongFilterOf(SpSongKind kind) {
    switch (kind) {
    case SP_SONG_SINGLE:
        return 1;
    case SP_SONG_LAYERED:
        return 2;
    case SP_SONG_JINGLE:
        return 3;
    case SP_SONG_NONE:
        break;
    }
    return kAllSongs;
}

// The entrance songs start at song 22 (func_80108CA8_ovl2: 0x16 + byte 0x4B of the wrestler's costume record,
// func_8000AAF4), song 65 also plays on four screens around a match, and these are the menus' songs
// (func_8010F3FC_ovl3) and the songs whose volume follows the options (func_800181F4).
constexpr int kFirstEntrance = 22;
constexpr int kAroundMatchSong = 65;
constexpr int kLastOptionsVolumeSong = 6;
constexpr int kMenusFirstScreensSong = 14;
constexpr int kLastMenusModeSong = 17;
constexpr int kMenusSong = 18;
constexpr int kSpecialScreenSong1 = 8;
constexpr int kSpecialScreenSong2 = 10;

// Where the game asks for song `song`, as far as its code shows: not yet heard on those screens in a run.
std::string WhereAsked(int song) {
    if (song == kAroundMatchSong) {
        return "Entrance 43 (inferred); also four screens around a match (overlay 2)";
    }
    if (song >= kFirstEntrance) {
        return "Entrance " + std::to_string(song - kFirstEntrance) + " (inferred: a wrestler's costume record)";
    }
    if (song <= kLastOptionsVolumeSong) {
        return "A match (inferred: its volume follows the options)";
    }
    if (song == kMenusFirstScreensSong) {
        return "Menus: the first four screens";
    }
    if (song > kMenusFirstScreensSong && song <= kLastMenusModeSong) {
        return "Menus, by game mode";
    }
    if (song == kMenusSong) {
        return "Menus";
    }
    if (song == kSpecialScreenSong1 || song == kSpecialScreenSong2) {
        return "Menus: special screens";
    }
    return "Not placed yet";
}

// The effects' categories, and the filter's choices.
enum class EffectCategory { Menu, Match, Other };
constexpr const char* kEffectFilters[] = { "All", "Menu sound", "Match sound", "Other" };
constexpr int kAllEffects = 0;

const char* CategoryName(EffectCategory category) {
    switch (category) {
    case EffectCategory::Menu:
        return "Menu sound";
    case EffectCategory::Match:
        return "Match sound";
    case EffectCategory::Other:
        break;
    }
    return "Other";
}

EffectCategory CategoryOf(int effect) {
    for (int i = 0; i < SP_MENU_COUNT; i++) {
        if (sp_menu_sound_effect(SP_MENU_FIRST + i) == effect) {
            return EffectCategory::Menu;
        }
    }
    for (int id = 0; id < SP_MATCH_SOUNDS; id++) {
        if (sp_match_sound_effect(id) == effect) {
            return EffectCategory::Match;
        }
    }
    return EffectCategory::Other;
}

void Say(const char* text) {
    std::printf("Sound Player: frame %u: %s\n", port_frame(), text);
    std::fflush(stdout);
}

class SoundPlayer : public Ship::GuiWindow {
  public:
    SoundPlayer(std::shared_ptr<Ship::ConsoleVariable> cvars, const std::shared_ptr<Ship::Window>& window)
        : Ship::GuiWindow(std::move(cvars), window, kSoundPlayerShown, false, kSoundPlayerWindow, kWindowSize,
                          ImGuiWindowFlags_None) {
    }

    // Starts song `song` as the Play button does.
    void PlaySong(int song) {
        char text[64];

        std::snprintf(text, sizeof(text), "song %d asked for", song);
        Say(text);
        sp_take_songs(mFade);
        mWanted = song;
        mPlaying = 0;
        mRequestLeft = kRequestFrames;
    }

    // Stops the player's song as the Stop button does; the game then plays its own again.
    void StopSong() {
        if (mWanted == 0 && mPlaying == 0) {
            return;
        }
        GiveBack(mFade, "the song was stopped");
    }

  protected:
    // At every picture, open or not, but only once a game frame: a song asked for is asked for again until it plays,
    // and the songs go back to the game when the player's has ended or the game has gone on to another screen.
    void UpdateElement() override {
        if (!sound_started()) {
            return;
        }
        const uint32_t frame = port_frame();
        if (frame == mLastFrame) {
            return;
        }
        mLastFrame = frame;
        if (mWanted == 0 && mPlaying == 0) {
            return;
        }
        if (sp_scene_changed()) {
            GiveBack(mFade, "the screen changed");
            return;
        }
        if (mWanted > 0) {
            KeepAsking();
            return;
        }
        if (!sp_held_song_playing()) {
            GiveBack(kQuickFade, "the song ended");
        }
    }

    void DrawElement() override {
        if (!sound_started()) {
            ImGui::TextWrapped("Sound is off in this run: there is no ROM to take the game's sounds from.");
            return;
        }
        DrawTop();
        if (ImGui::BeginTabBar("##sounds")) {
            if (ImGui::BeginTabItem("Songs")) {
                DrawSongs();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Sound effects")) {
                DrawEffects();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Menu sounds")) {
                DrawMenuSounds();
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
    }

  private:
    void KeepAsking() {
        const int song = mWanted;

        if (sp_request_song(song, mFade)) {
            mPlaying = song;
            mWanted = 0;
            SayStarted(song);
            return;
        }
        mRequestLeft--;
        if (mRequestLeft <= 0) {
            char text[64];

            std::snprintf(text, sizeof(text), "song %d did not start in %d frames", song, kRequestFrames);
            GiveBack(kQuickFade, text);
        }
    }

    void SayStarted(int song) {
        int32_t handles[GAME_SDK_HELD_SONGS];
        const int count = sp_held_handles(handles);
        std::string text = "song " + std::to_string(song) + " plays (handles";

        for (int i = 0; i < count; i++) {
            text += " " + std::to_string(handles[i]);
        }
        text += ")";
        Say(text.c_str());
    }

    void GiveBack(int fade, const char* why) {
        std::string text = "the songs go back to the game (";

        sp_give_songs(fade);
        mWanted = 0;
        mPlaying = 0;
        text += why;
        text += ")";
        Say(text.c_str());
    }

    void DrawTop() {
        const int current = sp_current_song();
        const bool songPlays = sp_song_playing();

        if (mPlaying > 0) {
            ImGui::Text("Song %d is playing", mPlaying);
            ImGui::SetItemTooltip("The game's own songs wait until it is stopped, ends, or the game goes on to another "
                                  "screen");
        } else if (mWanted > 0) {
            ImGui::Text("Starting song %d", mWanted);
        } else if (songPlays && current > 0) {
            ImGui::Text("The game plays song %d", current);
        } else if (songPlays) {
            ImGui::TextDisabled("A song is fading out or starting");
        } else {
            ImGui::TextDisabled("No song is playing");
        }
        ImGui::BeginDisabled(mPlaying == 0 && mWanted == 0);
        if (ImGui::Button("Stop the song")) {
            StopSong();
        }
        ImGui::EndDisabled();
        ImGui::SetItemTooltip("Stops the song played here; the game then plays its own again");
        ImGui::SameLine();
        if (ImGui::Button("Stop the effects")) {
            sp_stop_effects();
        }
        ImGui::SetItemTooltip("Stops every sound effect and jingle, as the game does between screens");
        ImGui::SetNextItemWidth(160);
        ImGui::SliderInt("Fade", &mFade, 1, kMostFade, "%d frames");
        ImGui::SetItemTooltip("How long the song playing fades out before the next starts (the game's screens use 4 "
                              "and 32)");
        int musicVolume = sp_music_volume();
        ImGui::SetNextItemWidth(160);
        if (ImGui::SliderInt("Music volume", &musicVolume, 0, kMostGameVolume)) {
            sp_set_music_volume(musicVolume);
        }
        ImGui::SetItemTooltip("The game's own music volume (127 from the boot), until the game sets it again");
        int effectsVolume = sp_effects_volume();
        ImGui::SetNextItemWidth(160);
        if (ImGui::SliderInt("Effects volume", &effectsVolume, 0, kMostGameVolume)) {
            sp_set_effects_volume(effectsVolume);
        }
        ImGui::SetItemTooltip("The game's own sound-effects volume (127 from the boot), until the game sets it again");
        ImGui::Separator();
    }

    void DrawSongs() {
        ImGui::SetNextItemWidth(160);
        ImGui::Combo("Kind", &mSongFilter, kSongFilters, IM_ARRAYSIZE(kSongFilters));
        const ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Resizable;
        if (!ImGui::BeginTable("##songs", 6, flags)) {
            return;
        }
        ImGui::TableSetupColumn("##play", ImGuiTableColumnFlags_WidthFixed, 50);
        ImGui::TableSetupColumn("Song", ImGuiTableColumnFlags_WidthFixed, 40);
        ImGui::TableSetupColumn("Kind", ImGuiTableColumnFlags_WidthFixed, 90);
        ImGui::TableSetupColumn("What", ImGuiTableColumnFlags_WidthFixed, 110);
        ImGui::TableSetupColumn("Volume", ImGuiTableColumnFlags_WidthFixed, 60);
        ImGui::TableSetupColumn("Where it plays");
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableHeadersRow();
        for (int number = 1; number < SP_SONGS; number++) {
            const SpSong song = sp_song(number);

            if (song.kind == SP_SONG_NONE) {
                continue;
            }
            if (mSongFilter != kAllSongs && SongFilterOf(song.kind) != mSongFilter) {
                continue;
            }
            DrawSongRow(number, song);
        }
        ImGui::EndTable();
    }

    void DrawSongRow(int number, const SpSong& song) {
        const bool on = number == mPlaying || number == mWanted;

        ImGui::PushID(number);
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        const bool pressed = on ? ImGui::SmallButton("Stop") : ImGui::SmallButton("Play");
        if (pressed && on) {
            StopSong();
        } else if (pressed) {
            PlaySong(number);
        }
        ImGui::TableNextColumn();
        if (on) {
            ImGui::TextColored(kPlayingColour, "%d", number);
        } else {
            ImGui::Text("%d", number);
        }
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(KindName(song.kind));
        ImGui::TableNextColumn();
        if (song.kind == SP_SONG_JINGLE) {
            ImGui::Text("jingle %d", song.jingle);
        } else if (song.kind == SP_SONG_LAYERED) {
            ImGui::Text("0x%03X (%d.%d)", song.resource, song.bank, song.part);
            ImGui::SetItemTooltip("Layered song %d, part %d: its resource", song.bank, song.part);
        } else {
            ImGui::Text("0x%03X", song.resource);
        }
        ImGui::TableNextColumn();
        if (song.volume < 0) {
            ImGui::TextUnformatted("options");
            ImGui::SetItemTooltip("Its volume follows the options' setting (func_800181F4)");
        } else {
            ImGui::Text("%d", song.volume);
        }
        ImGui::TableNextColumn();
        const std::string where = WhereAsked(number);
        ImGui::TextUnformatted(where.c_str());
        ImGui::SetItemTooltip("%s\n(read from the game's code; not yet heard on that screen in a run)", where.c_str());
        ImGui::PopID();
    }

    void DrawEffects() {
        ImGui::SetNextItemWidth(160);
        ImGui::SliderInt("Volume", &mEffectVolume, 0, kMostEffectVolume);
        ImGui::SetItemTooltip("128 plays the effect as written; a match scales some by distance");
        ImGui::SetNextItemWidth(160);
        ImGui::Combo("Category", &mEffectFilter, kEffectFilters, IM_ARRAYSIZE(kEffectFilters));
        if (!ImGui::BeginTable("##effects", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY)) {
            return;
        }
        ImGui::TableSetupColumn("##play", ImGuiTableColumnFlags_WidthFixed, 50);
        ImGui::TableSetupColumn("Effect", ImGuiTableColumnFlags_WidthFixed, 50);
        ImGui::TableSetupColumn("Category", ImGuiTableColumnFlags_WidthFixed, 100);
        ImGui::TableSetupColumn("Priority");
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableHeadersRow();
        FillEffectList();
        for (const EffectRow& row : mEffects) {
            if (mEffectFilter != kAllEffects && static_cast<int>(row.category) != mEffectFilter - 1) {
                continue;
            }
            DrawEffectRow(row);
        }
        ImGui::EndTable();
    }

    struct EffectRow {
        int number;
        EffectCategory category;
        MusicEffectInfo info;
    };

    // The effects the bank has, in the order their streams are stored in the ROM, which is not quite the order of
    // their numbers. Made once: the bank stays as the boot loaded it.
    void FillEffectList() {
        if (!mEffects.empty()) {
            return;
        }
        const Music* music = game_sdk_music();
        for (int number = 0; number < SP_EFFECTS; number++) {
            EffectRow row = {};

            row.number = number;
            if (!music_effect_info(music, number, &row.info)) {
                continue;
            }
            row.category = CategoryOf(number);
            mEffects.push_back(row);
        }
        std::stable_sort(mEffects.begin(), mEffects.end(), [](const EffectRow& a, const EffectRow& b) {
            return a.info.stream_offset < b.info.stream_offset;
        });
    }

    void DrawEffectRow(const EffectRow& row) {
        const int number = row.number;

        ImGui::PushID(number);
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        if (sp_effect_playing(mEffectHandle[number])) {
            if (ImGui::SmallButton("Stop")) {
                sp_stop_effect(mEffectHandle[number]);
            }
        } else if (ImGui::SmallButton("Play")) {
            mEffectHandle[number] = sp_play_effect(number, mEffectVolume);
        }
        ImGui::TableNextColumn();
        ImGui::Text("%d", number);
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(CategoryName(row.category));
        ImGui::TableNextColumn();
        ImGui::Text("%d", static_cast<int>(row.info.priority));
        ImGui::PopID();
    }

    void DrawMenuSounds() {
        if (!ImGui::BeginTable("##menu", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY)) {
            return;
        }
        ImGui::TableSetupColumn("##play", ImGuiTableColumnFlags_WidthFixed, 50);
        ImGui::TableSetupColumn("Menu id", ImGuiTableColumnFlags_WidthFixed, 70);
        ImGui::TableSetupColumn("Effect");
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableHeadersRow();
        for (int i = 0; i < SP_MENU_COUNT; i++) {
            DrawMenuSoundRow(i);
        }
        ImGui::EndTable();
    }

    void DrawMenuSoundRow(int index) {
        const int id = SP_MENU_FIRST + index;
        const int effect = sp_menu_sound_effect(id);
        // func_800173C0 plays effects 0 to SP_EFFECTS - 1 only.
        const bool plays = effect >= 0 && effect < SP_EFFECTS;

        ImGui::PushID(id);
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::BeginDisabled(!plays);
        if (sp_effect_playing(mMenuHandle[index])) {
            if (ImGui::SmallButton("Stop")) {
                sp_stop_effect(mMenuHandle[index]);
            }
        } else if (ImGui::SmallButton("Play")) {
            mMenuHandle[index] = sp_play_menu_sound(id);
        }
        ImGui::EndDisabled();
        ImGui::TableNextColumn();
        ImGui::Text("0x%03X", id);
        ImGui::TableNextColumn();
        if (plays) {
            ImGui::Text("%d", effect);
        } else {
            ImGui::TextDisabled("none");
        }
        ImGui::PopID();
    }

    int mWanted = 0;  // the song being started (0: none)
    int mPlaying = 0; // the song the player plays (0: none; the game's own then)
    int mRequestLeft = 0;
    int mFade = kStartingFade;
    uint32_t mLastFrame = 0;
    int mEffectVolume = kEffectVolumeAsWritten;
    int mSongFilter = kAllSongs;
    int mEffectFilter = kAllEffects;
    std::vector<EffectRow> mEffects;
    std::array<uint32_t, SP_EFFECTS> mEffectHandle = {};
    std::array<uint32_t, SP_MENU_COUNT> mMenuHandle = {};
};

// The window, for the console commands. The GUI owns it.
std::weak_ptr<SoundPlayer> sPlayer;

// play_song N: as the Play button of song N.
int32_t PlaySongCommand(std::shared_ptr<Ship::Console>, std::vector<std::string> args, std::string* output) {
    long song = 0;
    char* end = nullptr;

    if (args.size() == 2) {
        song = std::strtol(args[1].c_str(), &end, 10);
    }
    const bool number = end != nullptr && end != args[1].c_str() && *end == '\0';
    if (!number || song <= 0 || song >= SP_SONGS || sp_song(static_cast<int>(song)).kind == SP_SONG_NONE) {
        if (output != nullptr) {
            *output = "play_song: a song number that the Sound Player lists, 1 to 79";
        }
        return 1;
    }
    if (!sound_started()) {
        if (output != nullptr) {
            *output = "play_song: sound is off in this run";
        }
        return 1;
    }
    auto player = sPlayer.lock();
    if (player == nullptr) {
        return 1;
    }
    player->PlaySong(static_cast<int>(song));
    return 0;
}

// stop_song: as the Stop the song button.
int32_t StopSongCommand(std::shared_ptr<Ship::Console>, std::vector<std::string>, std::string*) {
    auto player = sPlayer.lock();
    if (player == nullptr) {
        return 1;
    }
    player->StopSong();
    return 0;
}

void AddConsoleCommands(const std::shared_ptr<Fast::Fast3dWindow>& window) {
    auto console = window->GetContext()->GetChildren().GetFirst<Ship::Console>();
    const Ship::CommandArgument song = { "song", Ship::ArgumentType::NUMBER, false };

    if (console == nullptr) {
        return;
    }
    console->AddCommand("play_song", { PlaySongCommand, "Play a song of the Sound Player (1 to 79)", { song } });
    console->AddCommand("stop_song", { StopSongCommand, "Stop the Sound Player's song", {} });
}

} // namespace

extern "C" void sound_player_add_windows(MatchWindowEnhancements* enhancements) {
    auto window = enhancements->window;
    auto cvars = window->GetContext()->GetChildren().GetFirst<Ship::ConsoleVariable>();

    auto player = std::make_shared<SoundPlayer>(cvars, window);
    window->GetGui()->AddGuiWindow(player);
    sPlayer = player;
    AddConsoleCommands(window);
    enhancements->names.push_back(kSoundPlayerWindow);
}
