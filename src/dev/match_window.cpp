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
// a display that is slower or hardly faster, VSync is off.
//
// Adapted in part from Turnbuckle Dive's src/dev/inspector.cpp (MIT, Copyright (c) 2026 soulsdweeb212).
#include "dev/match_window.h"

#include <algorithm>
#include <chrono>
#include <cstdio>

#include <SDL3/SDL.h>

#include "context.h"
#include "debug.h"
#include "dev/retrace_clock.h"
#include "fast/Fast3dWindow.h"
#include "fast/interpreter.h"
#include "frame.h"
#include "frame_chain.h"
#include "libultraship/libultraship.h"

namespace {

// The window's size the first time it opens: twice the game's 240 lines, at 4:3.
constexpr int kWindowWidth = 640;
constexpr int kWindowHeight = 480;

// VSync is on from this many refreshes a second on.
constexpr uint32_t kVsyncRefreshRate = 40;

// How many pictures a second LibUltraShip's own pacing lets through. It only holds while the Gfx Debugger draws one
// frame again and again; the retraces pace the game.
constexpr int kPictures = 60;
constexpr int kPicturesFullSpeed = 10000;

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
    fm::FrameChain frame;
    RetraceClock clock = {};
    // What match_window_close prints.
    uint32_t pictures = 0;
    uint32_t retraces = 0;
    uint64_t firstRetrace = 0;
    uint64_t lastRetrace = 0;
    Part game;    // from one picture to the next, without the waits for the retraces
    Part drawing; // of a picture, without the wait for the display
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

// Not saved in the settings file: the window may open on another display the next time.
void ChooseVsync() {
    const bool fast = sWindow->lus.window->GetCurrentRefreshRate() >= kVsyncRefreshRate;
    const bool vsync = fast && !sWindow->options.full_speed;

    CVarSetInteger("gVsyncEnabled", vsync ? 1 : 0);
}

// Draws the frame's list and shows the picture. The same steps as Fast3dWindow::DrawAndRunGraphicsCommands, with a
// look at the clock before the one that waits for the display.
void Draw(Gfx* list) {
    auto window = sWindow->lus.window;
    const uint64_t start = Now();

    window->GetMouseStateManager()->StartFrame();
    window->GetGui()->StartDraw();
    window->StartFrame();
    window->GetInterpreterWeak().lock()->Run(list, {});
    window->GetGui()->EndDraw();
    sWindow->drawing.Add(Now() - start);
    window->EndFrame();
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
    // Without LibUltraShip's crash handler: the program has its own report (src/crash_report.h).
    fm::LibUltraShip lus = fm::StartLibUltraShip("final-mutiny", false, kWindowWidth, kWindowHeight);
    if (lus.window == nullptr) {
        return lus.noScreen ? MATCH_WINDOW_NO_SCREEN : 0;
    }
    sWindow = new MatchWindow;
    sWindow->lus = lus;
    sWindow->options = *options;
    fm::ShowGamePicture(lus.window, options->pictures != 0);
    lus.window->SetTargetFps(options->full_speed ? kPicturesFullSpeed : kPictures);
    fm::AddDebugMenu(lus.window);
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
    if (WindowIsRunning()) {
        Gfx* list = sWindow->frame.List();

        if (sWindow->pictures % kPictures == 0) {
            ChooseVsync(); // the window may have gone to another display
        }
        Draw(list);
        sWindow->pictures++;
        sWindow->game.Add(sWindow->gameTime);
        sWindow->gameTime = 0;
        if (picture != nullptr) {
            ok = SavePicture(picture);
        }
        fm::HoldForGfxDebugger(sWindow->lus.window, list);
    }
    sWindow->frame.Clear();
    return ok;
}

extern "C" void match_window_hold(uint32_t milliseconds) {
    InHook hook;
    const uint64_t end = Now() + (uint64_t)milliseconds * 1000000u;

    while (Now() < end && WindowIsRunning()) {
        sWindow->lus.window->HandleEvents();
        SDL_Delay(1000 / kPictures);
    }
}

extern "C" void match_window_retrace(void) {
    InHook hook;

    sWindow->lus.window->HandleEvents();
    if (!sWindow->options.full_speed) {
        const uint64_t now = Now();
        const uint64_t due = retrace_clock_next(&sWindow->clock, now);

        if (due > now) {
            SDL_DelayPrecise(due - now);
        }
    }
    sWindow->lastRetrace = Now();
    if (sWindow->retraces++ == 0) {
        sWindow->firstRetrace = sWindow->lastRetrace;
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
    fm::StopLibUltraShip(&sWindow->lus);
    delete sWindow;
    sWindow = nullptr;
}
