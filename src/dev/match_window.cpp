// The window of the developer match (src/dev/match_window.h).
//
// ---- One picture for each frame ----
// The game hands a frame over in several graphics tasks. Their display lists are chained into one (src/frame_chain.h),
// which Fast3D draws when the last one has come. Only the commands are copied. What they point at, vertices, matrices,
// textures, palettes and the lists that they call, stays in the game's memory, and is the same at the last task as it
// was at each one's own: the game's main thread stands still from the moment the render thread takes a frame until it
// has sent the frame's last task, and between two tasks the render thread only writes display-list commands into the
// two buffers that the copy is made from (func_80003138, func_80002FA4). When the last task's hook returns, the game
// goes on and changes all of it, so nothing is kept for later.
//
// The first task sets the N64's frame buffer as the colour image and clears it with 80 strips. Fast3D draws the strips
// like any other rectangle, under everything else. It never writes to the N64's frame buffer itself. The game clears
// nothing after the last thing it draws, so the picture is whole when the list ends.
//
// ---- The speed ----
// The game takes two retraces for each frame, so it runs at the speed that match_window_retrace lets them come at: 60 a
// second by the computer's clock, whatever the display does. A picture waits for the display's next refresh (VSync),
// which leaves the game its time as long as the display refreshes more often than the game draws, 30 times a second. On
// a display that is slower or hardly faster, VSync is off, as it is when the player turns it off (F1, Settings,
// Graphics) and in the tests' full-speed runs.
//
// ---- The settings ----
// F1's Settings menu has the Input Editor and the graphics settings (src/graphics_settings.h). Only the keyboard's F1
// opens the menu bar: LibUltraShip's controller navigation stays off, as in Turnbuckle Dive, because View plays the
// N64's Z. The tests' runs, at full speed or saving pictures, start with the graphics settings' starting values and
// leave the settings file as it was, so that a player's choices never reach a test's pictures.
//
// ---- The Match Inspector ----
// A program that has the game's code gives the window a reader of it (MatchWindowOptions.read_men), and F1's Debug menu
// then has the Match Inspector (src/dev/match_inspector.h). Its pause holds the frame in match_window_task as the Gfx
// Debugger does, and its slow motion makes the retraces come slower (src/dev/retrace_clock.h).
//
// ---- The Player Console ----
// So does the Player Console (src/dev/player_console.h, MatchWindowOptions.players). It takes what has happened to the
// men once a frame, at the frame's last task, before the frame is drawn.
//
// ---- The Sound Test ----
// F1's Debug menu also has the Sound Test (src/dev/sound_test.h), which plays the sound banks' samples on the port's
// synthesizer.
//
// ---- 60 pictures a second ----
// With F1's Settings, Graphics, Frame rate at 60 (src/frame_blend.h), each of the game's frames is drawn twice at its
// last task, while the game still stands still: first halfway from the frame before, then as the game made it. Both
// must be drawn there: once the hook returns, the game changes the vertices and lists the frame points at.
// LibUltraShip's own pacing (kPictures) holds the frame's own picture until a 60th of a second after the halfway one,
// so it shows that much later than at 30; the retraces' clock is not moved, so the game keeps its speed, and a frame
// that came behind the clock is drawn once (kMostLateForHalfway). Only the frame's own picture is saved, held by the
// Gfx Debugger or the Match Inspector's pause, or drawn in slow motion. The tests' runs at full speed or saving
// pictures draw once, unless a test asks for 60 (MatchWindowOptions.forced_frame_rate).
//
// ---- The splash screen ----
// In the program that boots the game, F1's Enhancements menu has the Boot setting (MatchWindowOptions.boot_menu): the
// original's logos or the splash screen in their place (src/splash.h), from the next start. The developer boot shows
// the splash before the game starts (match_window_splash) and then has the game's first frames made unseen
// (match_window_unseen), as Turnbuckle Dive's inspector leaves out the frames it skips.
//
// ---- Hide the HUD ----
// F1's Enhancements menu also has "Hide the HUD", which the draw switches do (src/draw_switches.h,
// MatchWindowOptions.draw_switches). It is saved as gHideHud and takes effect with the next frame. The tests' runs start
// without it, whatever the settings file says.
//
// ---- The Enhancements ----
// A program gives the window a function that adds its own windows (MatchWindowOptions.add_windows), which F1's
// Enhancements menu then lists: final-mutiny's Sound Player (src/dev/sound_player.h).
//
// ---- Reset ----
// F1's Reset, Ctrl+R and the console's "reset" ask for a Reset (src/restart.h) and close the window, as Quit does. The
// run then ends as after Quit, with the save, the settings and the logs written, and main starts the program again.
//
// ---- The controllers ----
// LibUltraShip's control deck reads the keyboard and the game pads, each pad on a port of its own (src/pad_ports.h).
// The game's Rumble Pak motors (src/game_sdk.c) start and stop the rumble of the pad on the controller's port. While
// the program holds the game still, as when the Gfx Debugger shows a frame, the pads do not rumble; when the window
// closes, they stop.
//
// Adapted in part from Turnbuckle Dive's src/dev/inspector.cpp (MIT, Copyright (c) 2026 soulsdweeb212).
#include "dev/match_window.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h> // AllowSetForegroundWindow
#endif

#include <SDL3/SDL.h>
#include <imgui.h>

#include "audio/sound_output.h"
#include "context.h"
#include "debug.h"
#include "dev/match_inspector.h"
#include "dev/player_console.h"
#include "dev/retrace_clock.h"
#include "dev/sound_test.h"
#include "fast/Fast3dWindow.h"
#include "fast/debug/GfxDebugger.h"
#include "fast/interpreter.h"
#include "frame.h"
#include "frame_blend.h"
#include "frame_chain.h"
#include "graphics_settings.h"
#include "libultraship/controller/controldeck/ControlDeck.h"
#include "libultraship/libultraship.h"
#include "libultraship/window/gui/InputEditorWindow.h"
#include "log_level.h"
#include "pad_ports.h"
#include "restart.h"
#include "ship/core/Context.h"
#include "ship/debug/Console.h"
#include "splash.h"

extern "C" {
#include "game.h"
}

namespace {

// The window's size the first time it opens: twice the game's 240 lines, at 4:3.
constexpr int kWindowWidth = 640;
constexpr int kWindowHeight = 480;

// How many pictures a second LibUltraShip's own pacing lets through. It only holds while the Gfx Debugger or the
// Match Inspector's pause draws one frame again and again, and at 60 pictures a second between a frame's halfway
// picture and its own; the retraces pace the game.
constexpr int kPictures = 60;
constexpr int kPicturesFullSpeed = 10000;

// The game takes two retraces for each frame it draws; a frame that comes after more waited without drawing in between.
constexpr uint32_t kRetracesPerFrame = 2;

// The halfway picture's place between the frame before and the frame now.
constexpr float kHalfway = 0.5f;

// A frame whose last retrace came later than this behind the retraces' clock is drawn once, so that the game catches up:
// half a retrace, in nanoseconds. Drawing twice takes a 60th of a second of the game's 30th, so a frame of heavy work
// (as the menus' loads) would otherwise leave the game further behind with each frame, until the clock started again.
constexpr uint64_t kMostLateForHalfway = 1000000000u / RETRACES_PER_SECOND / 2;

constexpr double kNanosecondsPerMillisecond = 1e6;

// The frame's own matrices: no replacement.
const fm::Matrices kOwnMatrices;

// The settings file's name for the Boot setting (match_window_boot_screen), Turnbuckle Dive's name.
constexpr const char* kBootScreen = "gBootScreen";

// The settings file's name for "Hide the HUD".
constexpr const char* kHideHud = "gHideHud";

// The time spent in one part of the program's work, in nanoseconds.
struct Part {
    uint64_t sum = 0;
    uint64_t longest = 0;

    void Add(uint64_t time) {
        sum += time;
        longest = std::max(longest, time);
    }
};

struct MatchWindow {
    fm::LibUltraShip lus;
    MatchWindowOptions options = {};
    bool testRun = false; // at full speed or saving pictures: the graphics settings' starting values
    fm::FrameChain frame;
    RetraceClock clock = {};
    bool unseen = false; // match_window_unseen
    // What match_window_close prints.
    uint32_t pictures = 0;
    uint32_t retraces = 0;
    uint64_t firstRetrace = 0;
    uint64_t lastRetrace = 0;
    Part game;    // from one picture to the next, without the waits for the retraces
    Part drawing; // of a picture, without the wait for the display
    // 60 pictures a second (src/frame_blend.h).
    fm::FrameBlender blender;
    fm::FrameRate frameRate;
    uint32_t retracesAtLastFrame = 0;
    uint64_t lastRetraceLate = 0; // how far behind the clock the latest retrace came, in nanoseconds; 0 in time
    uint32_t framesDrawnOnceLate = 0; // frames at 60 drawn once, because they came behind the clock
    uint32_t halfwayPictures = 0;
    uint32_t blendedPictures = 0; // of the halfway pictures, those that moved something; the others are the frame's own
    Part halfwayDrawing;
    uint64_t left = 0;     // when the game went on last
    uint64_t gameTime = 0; // the game's work since the last picture
};

MatchWindow* sWindow;

uint64_t Now() {
    return (uint64_t)std::chrono::duration_cast<std::chrono::nanoseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

// Notes the game's work up to now, when it calls a hook, and from the hook's end on.
class InHook {
  public:
    InHook() {
        if (sWindow->left != 0) {
            sWindow->gameTime += Now() - sWindow->left;
        }
    }
    ~InHook() {
        sWindow->left = Now();
    }
    InHook(const InHook&) = delete;
    InHook& operator=(const InHook&) = delete;
};

bool VsyncWanted() {
    if (sWindow->testRun) {
        return fm::kDefaultVsyncWanted != 0;
    }
    return CVarGetInteger(fm::kVsyncWanted, fm::kDefaultVsyncWanted) != 0;
}

// Not saved in the settings file: the window may open on another display the next time.
void ChooseVsync() {
    const uint32_t refreshRate = sWindow->lus.window->GetCurrentRefreshRate();
    const bool fastScreen = refreshRate >= fm::kLeastRefreshRateForVsync;
    const bool vsync = VsyncWanted() && fastScreen && !sWindow->options.full_speed;

    CVarSetInteger(fm::kVsync, vsync ? 1 : 0);
}

// The F1 menu's Settings menu, after the Input Editor: the graphics settings, in a submenu of their own.
void DrawSettings() {
    if (ImGui::BeginMenu("Graphics")) {
        fm::DrawGraphicsSettings(sWindow->lus.window);
        ChooseVsync(); // a change of the VSync item takes effect at once
        ImGui::EndMenu();
    }
}

// The Boot submenu: how the game boots, read when the program starts.
void DrawBootMenu() {
    if (!ImGui::BeginMenu("Boot")) {
        return;
    }
    int boot = CVarGetInteger(kBootScreen, MATCH_WINDOW_BOOT_FINAL_MUTINY);
    const char* original = "Original: the legal screen and the THQ and JAKKS logos";
    const char* cube = "Final Mutiny: the spinning cube";
    const bool originalChosen = ImGui::RadioButton(original, &boot, MATCH_WINDOW_BOOT_ORIGINAL);
    const bool cubeChosen = ImGui::RadioButton(cube, &boot, MATCH_WINDOW_BOOT_FINAL_MUTINY);
    if (originalChosen || cubeChosen) {
        CVarSetInteger(kBootScreen, boot);
        CVarSave();
    }
    ImGui::TextDisabled("From the next start");
    ImGui::EndMenu();
}

bool HideHudWanted() {
    return CVarGetInteger(kHideHud, 0) != 0;
}

// Hides the HUD of a match from the picture (src/draw_switches.h), from the next frame on.
void DrawHideHud() {
    const InspectorDrawSwitches* switches = sWindow->options.draw_switches;

    if (switches == nullptr) {
        return;
    }
    bool hide = HideHudWanted();
    if (ImGui::MenuItem("Hide the HUD", nullptr, &hide)) {
        CVarSetInteger(kHideHud, hide ? 1 : 0);
        CVarSave();
        switches->set_hud_setting(hide);
    }
    ImGui::SetItemTooltip("In a match: the meters, portraits, names, timer and messages.\n"
                          "The pause menu and the fades stay.");
}

// The F1 menu's Enhancements menu, in the program that boots the game.
void DrawEnhancements() {
    DrawBootMenu();
    DrawHideHud();
}

void RequestReset() {
    restart_ask();
#ifdef _WIN32
    // Windows lets a new program's window come to the front only when the program in front allows it.
    AllowSetForegroundWindow(ASFW_ANY);
#endif
    sWindow->lus.window->Close();
}

int32_t ResetCommand(std::shared_ptr<Ship::Console>, std::vector<std::string>, std::string*) {
    RequestReset();
    return 0;
}

// LibUltraShip sends Ctrl+R to the console as "reset" (Gui::DrawMenu), so Ctrl+R resets too.
void AddResetCommand(const fm::LibUltraShip& lus) {
    auto console = lus.ctx->GetChildren().GetFirst<Ship::Console>();

    if (console == nullptr) {
        return;
    }
    console->AddCommand("reset",
                        { ResetCommand, "Start the game again from its boot, as the F1 menu's Reset does", {} });
}

// Whether a button of the window's controllers is down, for the splash.
bool AnyButtonDown() {
    GamePad pads[4];
    unsigned rumblePaks = 0;

    match_window_pads(pads, &rumblePaks);
    for (const GamePad& pad : pads) {
        if (pad.buttons != 0) {
            return true;
        }
    }
    return false;
}

// Draws the frame's list, with matrices in place of the list's own, and shows the picture. The same steps as
// Fast3dWindow::DrawAndRunGraphicsCommands, with a look at the clock before the one that waits for the display, whose
// time goes to drawingTime.
void Draw(Gfx* list, const fm::Matrices& matrices, Part* drawingTime) {
    auto window = sWindow->lus.window;
    const uint64_t start = Now();

    window->GetMouseStateManager()->StartFrame();
    window->GetGui()->StartDraw();
    window->StartFrame();
    // Only around the list: F1's windows, which StartDraw draws, read the game's memory too, but never past a block.
    port_heap_set_drawing(1);
    window->GetInterpreterWeak().lock()->Run(list, matrices);
    port_heap_set_drawing(0);
    window->GetGui()->EndDraw();
    drawingTime->Add(Now() - start);
    window->EndFrame();
}

// Whether the frame now is to be drawn twice: F1's Frame rate setting, or a test's. The tests' other runs, at full
// speed or saving pictures, draw once, as with the graphics settings' starting values; so do the Match Inspector's slow
// motion and a program without a reader of the scene.
bool SixtyWanted() {
    if (sWindow->options.read_scene == nullptr) {
        return false;
    }
    if (fm::MatchInspectorSlowMotion() > 1) {
        return false;
    }
    if (sWindow->options.forced_frame_rate != 0) {
        return sWindow->options.forced_frame_rate == fm::kSixtyFrameRate;
    }
    if (sWindow->testRun) {
        return false;
    }
    const int setting = CVarGetInteger(fm::kFrameRate, fm::kDefaultFrameRate);

    return fm::ValidFrameRate(setting) == fm::kSixtyFrameRate;
}

// Keeps the frame the game handed over, to blend the next one with, and says whether this one is drawn twice. A frame
// that comes more than two retraces after the one kept has nothing to be blended with: the game waited without drawing
// in between, as while it loads, and a node's address may then hold another node. A frame that came behind the clock is
// kept, and drawn once.
bool ReadFrameForBlending() {
    const uint32_t retraces = sWindow->retraces;
    const bool follows = retraces - sWindow->retracesAtLastFrame == kRetracesPerFrame;
    sWindow->retracesAtLastFrame = retraces;

    const bool wanted = SixtyWanted();
    const bool forced = sWindow->options.forced_frame_rate != 0;
    const bool askScreen = wanted && !forced;
    const uint32_t screenRate = askScreen ? sWindow->lus.window->GetCurrentRefreshRate() : 0;
    const bool sixty = sWindow->frameRate.Sixty(wanted, screenRate);
    if (!sixty) {
        sWindow->blender.Forget();
        return false;
    }
    if (!follows) {
        sWindow->blender.Forget();
    }
    sWindow->options.read_scene(&sWindow->blender.Scene());
    sWindow->blender.Next();
    if (sWindow->lastRetraceLate > kMostLateForHalfway) {
        sWindow->framesDrawnOnceLate++;
        return false;
    }
    return true;
}

// How many pictures a second LibUltraShip's own pacing lets through in this run.
int PicturesPerSecond() {
    return sWindow->options.full_speed ? kPicturesFullSpeed : kPictures;
}

// The picture halfway from the frame before to the frame now. Where nothing can be blended it is the frame's own, so
// that each of the game's frames still shows for two pictures. It shows as soon as it is drawn; LibUltraShip's pacing
// then holds the frame's own picture until a 60th of a second after it. That pacing counts from the picture before,
// the frame before's own, so left on it would hold the halfway one back as well, by as much as the game's work left
// over, and the frame's own picture with it.
void DrawHalfway(Gfx* list) {
    const fm::Matrices halfway = sWindow->blender.Blend(kHalfway);
    auto window = sWindow->lus.window;

    if (!halfway.empty()) {
        sWindow->blendedPictures++;
    }
    window->SetTargetFps(kPicturesFullSpeed);
    Draw(list, halfway, &sWindow->halfwayDrawing);
    window->SetTargetFps(PicturesPerSecond());
    sWindow->halfwayPictures++;
}

// The control deck, or null when the window is gone.
std::shared_ptr<LUS::ControlDeck> Deck() {
    if (sWindow == nullptr || sWindow->lus.ctx == nullptr) {
        return nullptr;
    }
    return sWindow->lus.ctx->GetChildren().GetFirst<LUS::ControlDeck>();
}

// game_sdk's motor function (game_sdk_set_rumble).
void RumblePad(int channel, int on) {
    if (auto deck = Deck()) {
        fm::Rumble(*deck, channel, on != 0);
    }
}

// Saves the picture that was drawn last, read back from Fast3D's own framebuffer, so without the menu bar and the
// windows over it.
bool SavePicture(const char* path) {
    fm::Picture picture;

    if (!fm::ReadPicture(sWindow->lus.window, &picture, false)) {
        return false;
    }
    // Fast3D keeps its framebuffer with the picture's top row first, with OpenGL too (GfxRenderingAPIOGL's invertY).
    picture.topDown = true;
    return fm::SavePicturePng(picture, path);
}

} // namespace

extern "C" int match_window_open(const MatchWindowOptions* options) {
    fm::PreferWslGpu();
    std::fflush(stdout);
    const bool testRun = options->full_speed != 0 || options->pictures != 0;
    const fm::StartGraphics graphics = testRun ? fm::StartGraphics::Defaults : fm::StartGraphics::FromSettingsFile;
    // Without LibUltraShip's crash handler: the program has its own report (src/crash_report.h).
    fm::LibUltraShip lus = fm::StartLibUltraShip("final-mutiny", false, kWindowWidth, kWindowHeight, graphics);
    if (lus.window == nullptr) {
        return lus.noScreen ? MATCH_WINDOW_NO_SCREEN : 0;
    }
    sWindow = new MatchWindow;
    sWindow->lus = lus;
    sWindow->options = *options;
    sWindow->testRun = testRun;
    fm::ShowGamePicture(lus.window, options->pictures != 0);
    lus.window->SetTargetFps(PicturesPerSecond());
    // The Input Editor, in F1's Settings menu: which keys and pad buttons play each controller, and its rumble.
    const char* inputEditor = "Input Editor";
    lus.window->GetGui()->AddGuiWindow(std::make_shared<LUS::InputEditorWindow>(
        "gInputEditorShown", inputEditor, lus.ctx->GetChildren().GetFirst<LUS::ControlDeck>(), lus.window));
    std::vector<std::string> debugWindows;
    if (options->read_men != nullptr) {
        fm::AddMatchInspector(lus.window, options->read_men, options->draw_switches);
        debugWindows.push_back(fm::kMatchInspectorWindow);
    }
    if (options->read_men != nullptr && options->players != nullptr) {
        fm::AddPlayerConsole(lus.window, options->read_men, options->players);
        debugWindows.push_back(fm::kPlayerConsoleWindow);
    }
    fm::AddSoundTest(lus.window);
    debugWindows.push_back(fm::kSoundTestWindow);
    // A test's run does not read it, like the graphics settings.
    if (options->draw_switches != nullptr && !testRun) {
        options->draw_switches->set_hud_setting(HideHudWanted());
    }
    std::function<void()> drawEnhancements;
    if (options->boot_menu) {
        drawEnhancements = DrawEnhancements;
    }
    MatchWindowEnhancements enhancements;
    enhancements.window = lus.window;
    if (options->add_windows != nullptr) {
        options->add_windows(&enhancements);
    }
    AddResetCommand(lus);
    fm::AddDebugMenu(lus.window, debugWindows, { inputEditor }, RequestReset, DrawSettings, enhancements.names,
                     drawEnhancements, fm::DrawLogLevel);
    game_sdk_set_rumble(RumblePad);
    ChooseVsync();
    return 1;
}

extern "C" int match_window_task(const GameSdkTask* task, const char* picture) {
    InHook hook;
    bool ok = true;

    sWindow->frame.Add(task->commands, task->count);
    if (!task->last) {
        return 1;
    }
    sWindow->lus.window->HandleEvents();
    if (sWindow->unseen) {
        sWindow->blender.Forget();
        sWindow->frame.Clear();
        return 1;
    }
    fm::PlayerConsoleGameFrame();
    if (WindowIsRunning()) {
        Gfx* list = sWindow->frame.List();

        if (sWindow->pictures % kPictures == 0) {
            ChooseVsync(); // the window may have gone to another display
        }
        const uint64_t start = Now();
        const bool sixty = ReadFrameForBlending();
        if (sixty) {
            DrawHalfway(list);
        }
        Draw(list, kOwnMatrices, &sWindow->drawing);
        if (sixty && !sWindow->options.full_speed) {
            const double took = (double)(Now() - start) / kNanosecondsPerMillisecond;
            sWindow->frameRate.FrameTook(took);
        }
        sWindow->pictures++;
        sWindow->game.Add(sWindow->gameTime);
        sWindow->gameTime = 0;
        if (picture != nullptr) {
            ok = SavePicture(picture);
        }
        auto debugger = sWindow->lus.window->GetGfxDebugger();
        const bool debugging = debugger != nullptr && debugger->IsDebuggingRequested();
        game_sdk_hold_rumble(debugging);
        port_heap_set_drawing(1); // both draw this frame's list again and again
        fm::HoldForGfxDebugger(sWindow->lus.window, list);
        game_sdk_hold_rumble(fm::MatchInspectorHolds());
        fm::HoldWhilePaused(sWindow->lus.window, list);
        port_heap_set_drawing(0);
        game_sdk_hold_rumble(0);
    }
    sWindow->frame.Clear();
    return ok;
}

extern "C" void match_window_hold(uint32_t milliseconds) {
    InHook hook;
    const uint64_t end = Now() + (uint64_t)milliseconds * 1000000u;

    game_sdk_hold_rumble(1);
    while (Now() < end && WindowIsRunning()) {
        sWindow->lus.window->HandleEvents();
        SDL_Delay(1000 / kPictures);
    }
    game_sdk_hold_rumble(0);
}

extern "C" unsigned match_window_pads(GamePad pads[4], unsigned* rumble_paks) {
    auto deck = Deck();

    *rumble_paks = 0;
    if (deck == nullptr) {
        for (int i = 0; i < 4; i++) {
            pads[i] = {};
        }
        return 1;
    }
    auto devices = deck->GetConnectedPhysicalDeviceManager();
    const unsigned plugged = fm::RoutePads(*devices);
    *rumble_paks = fm::RumblePorts(*devices) & plugged;
    fm::ReadPads(*deck, pads);
    return plugged;
}

extern "C" void match_window_retrace(void) {
    InHook hook;

    sWindow->lus.window->HandleEvents();
    if (sWindow->unseen) {
        return;
    }
    if (!sWindow->options.full_speed) {
        sWindow->clock.slow = fm::MatchInspectorSlowMotion();
        const uint64_t now = Now();
        const uint64_t due = retrace_clock_next(&sWindow->clock, now);

        if (due > now) {
            SDL_DelayPrecise(due - now);
        }
        sWindow->lastRetraceLate = now > due ? now - due : 0;
    }
    sWindow->lastRetrace = Now();
    if (sWindow->retraces++ == 0) {
        sWindow->firstRetrace = sWindow->lastRetrace;
    }
}

extern "C" int match_window_app_path(const char* name, char* path, size_t size) {
    const std::string found = Ship::Context::GetPathRelativeToAppDirectory(name);

    if (found.size() + 1 > size) {
        return 0;
    }
    std::memcpy(path, found.c_str(), found.size() + 1);
    return 1;
}

extern "C" int match_window_command(const char* command) {
    auto console = sWindow->lus.ctx->GetChildren().GetFirst<Ship::Console>();
    const std::string text = command;
    const std::string name = text.substr(0, text.find(' '));

    if (console == nullptr || !console->HasCommand(name)) {
        std::printf("dev-match: the window's console has no command \"%s\"\n", name.c_str());
        return 0;
    }
    std::string output;
    const int32_t result = console->Run(text, &output);
    if (result != 0) {
        std::printf("dev-match: the window's command \"%s\" failed: %s\n", command, output.c_str());
        return 0;
    }
    return 1;
}

extern "C" int match_window_boot_screen(void) {
    return CVarGetInteger(kBootScreen, MATCH_WINDOW_BOOT_FINAL_MUTINY);
}

extern "C" int match_window_splash(const uint8_t* faces, const char* picture, int picture_frame) {
    bool saved = true;
    auto savePicture = [&](int frame) {
        if (picture != nullptr && frame == picture_frame) {
            saved = SavePicture(picture);
        }
    };
    const bool open = fm::RunSplash(sWindow->lus.window, faces, AnyButtonDown, savePicture);

    if (!saved) {
        std::printf("dev-boot: the splash's picture %s could not be saved\n", picture);
    }
    return open ? 1 : 0;
}

extern "C" void match_window_unseen(int unseen) {
    // F8 during the splash may have turned the Match Inspector's slow motion on, which keeps the sound muted after.
    const bool slowMotion = fm::MatchInspectorSlowMotion() > 1;

    sWindow->unseen = unseen != 0;
    fm::MuteSoundOutput(sWindow->unseen || slowMotion);
    if (!sWindow->unseen) {
        sWindow->clock.running = 0; // the next retrace is due a 60th of a second from then
        sWindow->gameTime = 0;      // the unseen frames' work is not the next picture's
    }
}

extern "C" int match_window_is_open(void) {
    return WindowIsRunning();
}

extern "C" void match_window_close(void) {
    if (sWindow == nullptr) {
        return;
    }
    const double seconds = (double)(sWindow->lastRetrace - sWindow->firstRetrace) / 1e9;
    const double pictures = std::max(1u, sWindow->pictures);
    const double ms = 1e6;

    if (seconds > 0.0) {
        std::printf("dev-match: window: %u pictures; %u retraces in %.2f seconds, %.2f a second; the clock started "
                    "again %u times\n",
                    sWindow->pictures, sWindow->retraces, seconds, (sWindow->retraces - 1) / seconds,
                    sWindow->clock.restarts);
        std::printf("dev-match: window: for each picture %.2f ms of the game's work (at most %.1f) and %.2f ms of "
                    "drawing (at most %.1f)\n",
                    (double)sWindow->game.sum / pictures / ms, (double)sWindow->game.longest / ms,
                    (double)sWindow->drawing.sum / pictures / ms, (double)sWindow->drawing.longest / ms);
    }
    if (sWindow->halfwayPictures != 0) {
        const double halfwayDrawing = (double)sWindow->halfwayDrawing.sum / sWindow->halfwayPictures / ms;
        std::printf("dev-match: window: %u pictures halfway between frames, %u of them blended; %.2f ms of drawing "
                    "each; %u frames drawn once, behind the clock\n",
                    sWindow->halfwayPictures, sWindow->blendedPictures, halfwayDrawing, sWindow->framesDrawnOnceLate);
    }
    const uint32_t inspectorPictures = fm::MatchInspectorPicturesShown();
    if (inspectorPictures != 0) {
        const uint32_t inMatch = fm::MatchInspectorPicturesInMatch();
        std::printf("dev-match: window: the Match Inspector showed in %u pictures, %u of them in a match\n",
                    inspectorPictures, inMatch);
    }
    const fm::PlayerConsoleCounts console = fm::GetPlayerConsoleCounts();
    if (console.picturesShown != 0) {
        std::printf("dev-match: window: the Player Console showed in %u pictures; it heard %u animation starts, %u set "
                    "directly, %u from another record\n",
                    console.picturesShown, console.animations, console.setDirectly, console.elsewhere);
    }
    fm::ClosePlayerLog();
    // The game's motors are let go first, so that none is started again; StopLibUltraShip stops the pads.
    game_sdk_set_rumble_paks(0);
    game_sdk_set_rumble(nullptr);
    game_sdk_hold_rumble(0);
    fm::StopLibUltraShip(&sWindow->lus);
    delete sWindow;
    sWindow = nullptr;
#ifdef _WIN32
    // The program then waits for its new start (src/restart.c), and a window left open would stand beside the new one.
    if (restart_asked()) {
        fm::CloseWindowLeftOpen();
    }
#endif
}
