/* The developer match: final-mutiny --dev-match. It runs the game's own main loop (func_80026888) and its match
 * (overlay 4), both compiled from the decompilation, without the menus: in a window at the N64's speed
 * (src/dev/match_window.cpp), or with --headless without a window and at full speed. The match is the same in both.
 *
 * ---- How a match starts ----
 * The main loop boots the game and then goes round for ever: in each pass it runs the title and the entrances (overlay
 * 2), the menus (overlay 3) and the match (overlay 4), unless a bit of D_800A10B0 says not to. At the start of every
 * pass it loads overlay 1, the menus' common part, and port_overlay_load tells this file so (port_overlay_set_hook).
 * There, where the menus have not run and will not run, on_pass sets the bits and writes the next match into the
 * variables that the menus would leave it in (src/dev/match_setup.c). The main loop then starts the match by itself.
 *
 * ---- How a match ends ----
 * After the decision the match shows the winner until a player presses A, B, Start or a C button, from 91 frames on
 * (func_80114514, phase 4). Without a button:
 * - after a pin or a submission it waits for ever;
 * - after any other decision it goes on by itself after 271 frames.
 * The first button after a pin or a submission starts the decision's replay, which repeats for ever, and the next one
 * ends it. So read_pads presses A for one frame, and two seconds later again, as a player would who has seen enough.
 * The match then fades out, gives its memory back and returns to the main loop, whose next pass begins.
 *
 * ---- What is checked ----
 * - A match ends with a decision before its frame cap.
 * - The game draws a frame at least every STEPS_WITHOUT_FRAME steps, and takes a step every WATCHDOG_SECONDS.
 * - Each match gives back all the memory it took. In a window only the game's own heap is checked: the graphics driver
 *   and the renderer, which keeps the textures it has decoded, take memory as they need it.
 * - The first resources of a match are loaded in the N64's order.
 *
 * Adapted in part from Turnbuckle Dive's src/dev/dev_match.c (MIT, Copyright (c) 2026 soulsdweeb212). */
#define _GNU_SOURCE /* nanosleep, sched_setaffinity */
#include "dev/dev_match.h"

#include <errno.h>
#include <pthread.h>
#ifdef __linux__
#include <sched.h>
#endif
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "crash_report.h"
#include "dev/dev_memory.h"
#include "dev/frame_capture.h"
#include "dev/match_log.h"
#include "dev/match_setup.h"
#ifdef FM_WINDOW
#include "dev/match_window.h"
#endif
#include "dev/men_log.h"
#include "game.h"
#include "game_sdk.h"
#include "game_vars.h"
#include "log_file.h"
#include "overlay.h"
#include "res_log.h"
#include "slots.h"

/* ---- The game ---- */

void func_80026888(void);      /* the main loop */
void *func_80000F8C(void);     /* the queue of the graphics tasks */
uint32_t func_80036110(void);  /* draws a random number */
void *func_800007D4(int32_t);  /* takes a block of the game's heap */
void func_80005818(int16_t);   /* reads the controllers */
void func_800030F4(void);      /* waits for the frame before, and draws none */

extern int32_t D_800A10B0;   /* what the main loop leaves out: 1 overlay 2, 8 overlay 3 */
extern uint8_t D_800A10E4[]; /* +8: the decision's bits */
extern int32_t D_801591FC;   /* the match's phase: 2 the match, 4 after the decision */
extern int32_t D_801591E4;   /* in phase 4: the frames since the decision */
extern int16_t D_80151EDC;   /* not 0: the pause menu is there */
extern int16_t D_80151EDE;   /* the controller that has paused the match, from 1; 0: none */
extern int16_t D_80151EE2;   /* not 0: so many frames until the match is left, and then 1 until it is over */
extern uint8_t D_8016B599;   /* bit 0x80: the match fades out */

#define PHASE_DECIDED 4
#define DECISION_SHOWN 91 /* the frames before the game looks at the buttons */

#define PAD_A 0x8000
#define PAD_START 0x1000

/* ---- The run ---- */

#define PRESS_EVERY 60 /* frames from one press of A to the next, after the decision */
#define WATCHDOG_SECONDS 10
/* Loads, retraces, reads of the controllers and drawings since the last whole frame. The start of a match, the longest
 * wait for a frame, takes up to 1,700. */
#define STEPS_WITHOUT_FRAME 20000

/* What the program may hold in memory at a match's end that it did not at the first one's start, without the table of
 * handles, which only grows (src/slots.c). The C library counts some blocks that were given back as still in use, about
 * 230 KiB at most on Linux (its cache of small blocks), so the limit is above that. */
#define MEMORY_LIMIT (320u * 1024u)

/* The first resources that a match loads, whatever the match, as the N64 does: seen in Project64 in the match of the
 * game's own demonstration. */
static const uint16_t kFirstLoads[] = { 0x1EE, 0x1F0, 0x1F2, 0x1F3, 0x1F4, 0x1F5, 0x1F6, 0x1F7, 0x1EF, 0x1F1 };
#define FIRST_LOADS (sizeof(kFirstLoads) / sizeof(kFirstLoads[0]))

#define HOLD_FRAME 30 /* where DevMatchOptions.hold holds the window */

static struct {
    const DevMatchOptions *options;
    MatchSetup *list;  /* the matches of the file, or the default one */
    uint32_t count;    /* how many matches to play */
    MatchSetup match;  /* the one that plays */
    uint32_t number;   /* its number, from 1; 0 before the first */
    int playing;       /* between its start and its return to the main loop */
    uint32_t frames;   /* its frames so far */
    uint32_t steps;    /* since the last one (STEPS_WITHOUT_FRAME) */
    uint32_t decided;  /* the frame of the decision; 0 before */
    int left;          /* it was told to end early (leave_after) */
    unsigned loads;    /* how many resources it has loaded */
    int32_t blocks;    /* the game's count of its heap's blocks at its start */
    uint64_t memory;   /* what the program held at the first match's start */
    uint32_t random;   /* the state of the random controllers */
    uint32_t all_frames;
    uint32_t first_frames; /* the frames of the first match */
    int stopped;       /* the player closed the window, or the run has reached DevMatchOptions.stop_after */
    int failed;
} g;

/* The mistakes that the tests can ask for. Each must make one of the checks fail. */
static const char *const kFaults[] = {
    "leak",     /* a block of memory is lost in each frame */
    "block",    /* one block of the game's heap is never given back */
    "hang",     /* the game never comes back from the start of a match */
    "no-frame", /* nor here, but it goes on reading the controllers and waiting for the next frame */
    "stop",     /* the game ends before its match is over */
    "order",    /* the match loads a resource out of order */
    "no-loads", /* no resource is reported */
    "quit",     /* the match ends without a decision, and nobody asked for that */
    "crash",    /* the game writes where the program has no memory */
    "one-core", /* a program with a window keeps to one processor core, as one without */
    "hold",     /* DevMatchOptions.hold holds the game outside the window's code */
};

/* Whether the run makes this mistake. */
static int fault(const char *name) {
    return g.options->fault != NULL && strcmp(g.options->fault, name) == 0;
}

static void fail(const char *what) {
    printf("dev-match: FAIL: match %u (%s), frame %u: %s\n", g.number, g.match.name, g.frames, what);
    fflush(stdout);
    g.failed = 1;
}

/* ---- A game that does not go on ----
 * There are two ways. A game that never comes back takes no step at all: a thread, the watchdog, looks every second
 * for a new one. It counts its own seconds, so a debugger that stops the whole program for longer does not set it off.
 * Nor does a window that keeps the program for longer: while the player drags it, or the Gfx Debugger holds a frame.
 * Or the game waits for ever for something, but goes on reading the controllers, or loading. Its steps without a frame
 * are counted, so that this does not depend on how fast the computer is. */
static atomic_uint g_alive;
static atomic_int g_in_window; /* 1 while the window has the program, which may take as long as the player likes */
static atomic_int g_watch_ends;
static pthread_t g_watchdog;

/* The game has loaded or drawn something, waited for a retrace or read the controllers. */
static void step(void) {
    atomic_fetch_add_explicit(&g_alive, 1, memory_order_relaxed);
    if (++g.steps == STEPS_WITHOUT_FRAME) {
        fail("the game goes on without drawing a frame");
        game_sdk_stop();
    }
}

static void *watch(void *unused) {
    unsigned last = atomic_load(&g_alive);
    unsigned still = 0;
    unsigned tick;

    (void)unused;
    for (tick = 1; !atomic_load(&g_watch_ends); tick++) {
        const struct timespec pause = { 0, 100000000 }; /* a tenth, so that a run ends without a wait */
        unsigned now;

        nanosleep(&pause, NULL);
        if (tick % 10 != 0) {
            continue;
        }
        now = atomic_load(&g_alive);
        still = now == last && !atomic_load(&g_in_window) ? still + 1 : 0;
        last = now;
        if (still == WATCHDOG_SECONDS) {
            crash_report_hang(WATCHDOG_SECONDS);
        }
    }
    return NULL;
}

/* ---- The matches ---- */

/* What the program holds in memory, without the table of handles. */
static uint64_t memory_in_use(void) {
    const uint64_t all = dev_memory_in_use();
    const uint64_t handles = port_slot_memory();

    return all > handles ? all - handles : 0;
}

/* Makes the list of matches. The whole file is read before the first match starts, so that a mistake in it shows at
 * once. Returns 0 for a mistake. */
static int list_make(void) {
    const DevMatchOptions *o = g.options;
    FILE *file = NULL;
    char why[160];
    unsigned line = 0;
    uint32_t size = 0;
    int got;

    if (o->match_file != NULL) {
        file = fopen(o->match_file, "r");
        if (file == NULL) {
            printf("dev-match: FAIL: %s: %s\n", o->match_file, strerror(errno));
            return 0;
        }
    }
    for (;; g.count++) {
        MatchSetup *match;

        if (g.count == size) {
            size += 64;
            g.list = realloc(g.list, size * sizeof(*g.list));
            if (g.list == NULL) {
                port_fatal("dev-match: no memory for %u matches", size);
            }
        }
        match = &g.list[g.count];
        match_setup_default(match);
        match->random_pads = o->random_pads;
        if (file == NULL) {
            g.count = o->matches != 0 ? o->matches : 1; /* the default one each time */
            return 1;
        }
        got = match_setup_read(file, match, &line, why, sizeof(why));
        if (got != 1 || !match_setup_check(match, why, sizeof(why))) {
            break;
        }
    }
    fclose(file);
    if (got == 1) {
        printf("dev-match: FAIL: %s: line %u: %s\n", o->match_file, line, why);
        return 0;
    }
    if (got == 0 && g.count != 0 && g.count >= o->matches) {
        g.count = o->matches != 0 ? o->matches : g.count;
        return 1;
    }
    if (got == 0) {
        snprintf(why, sizeof(why), "only %u matches are in it", g.count);
    }
    printf("dev-match: FAIL: %s: %s\n", o->match_file, why);
    return 0;
}

/* Takes the next match from the list. Returns 0 when there is none. */
static int match_next(void) {
    const DevMatchOptions *o = g.options;

    if (g.number == g.count) {
        return 0;
    }
    g.match = g.list[o->match_file != NULL ? g.number : 0];
    if (g.number == 0 && o->has_seed) {
        g.match.has_seed = 1;
        g.match.seed = o->seed;
    }
    if (o->frame_cap != 0) {
        g.match.frame_cap = o->frame_cap;
    }
    g.number++;
    return 1;
}

/* A match has returned to the main loop. */
static void match_over(void) {
    const uint64_t memory = memory_in_use();
    uint32_t bits;
    char what[128];

    memcpy(&bits, D_800A10E4 + 8, 4);
    /* A match that was left, by leave() or in the pause menu, can pass through the decision's phase while its picture
     * fades out. */
    if (g.decided != 0 && D_80151EE2 == 0) {
        printf("dev-match: match %u (%s): decided at frame %u with result 0x%08X, over after %u frames\n", g.number,
               g.match.name, g.decided, bits, g.frames);
    } else {
        printf("dev-match: match %u (%s): left after %u frames\n", g.number, g.match.name, g.frames);
        /* Only when it was left: by leave(), or in the pause menu, which random buttons can reach with Start. */
        if (g.decided == 0 && (D_80151EE2 == 0 || !(g.left || g.match.random_start))) {
            fail("the match returned without a decision");
        }
    }
    fflush(stdout);
    if (g.loads < FIRST_LOADS) {
        fail("the match loaded too few resources");
    }
    if (D_800A945C != g.blocks) {
        snprintf(what, sizeof(what), "the game's heap has %d blocks in use, and had %d at the match's start",
                 (int)D_800A945C, (int)g.blocks);
        fail(what);
    }
    if (!g.options->window && memory > g.memory + MEMORY_LIMIT) {
        snprintf(what, sizeof(what), "the program holds %llu KiB more memory than at the first match's start",
                 (unsigned long long)((memory - g.memory) / 1024));
        fail(what);
    }
}

/* The start of a pass of the main loop: the boot or the last match is over, and the next match is to be written. */
static void on_pass(void) {
    if (g.playing) {
        match_over();
        g.playing = 0;
    }
    port_set_frame(0);
    if (!match_next()) {
        game_sdk_stop(); /* does not return */
    }
    D_800A10B0 = 1 | 8; /* only the match */
    match_setup_write(&g.match);
    g.playing = 1;
    g.frames = 0;
    g.decided = 0;
    g.left = 0;
    g.loads = 0;
    g.random = g.match.random_pads;
    match_log_start(g.number, g.match.name);
}

static void on_overlay(int number) {
    step();
    if (number == 1) {
        on_pass();
        return;
    }
    if (g.number == 1) {
        g.memory = memory_in_use();
    }
    g.blocks = D_800A945C;
    if (fault("block")) {
        func_800007D4(16);
    }
    if (fault("hang")) {
        volatile int forever = 1;

        while (forever) {
        }
    }
    while (fault("no-frame")) {
        func_80005818(0);
        func_800030F4();
    }
    if (fault("stop")) {
        game_sdk_stop();
    }
}

/* ---- What the match does ---- */

static void on_load(void *user, uint32_t frame, uint32_t id) {
    (void)user;
    (void)frame;
    step();
    if (!g.playing || fault("no-loads")) {
        return;
    }
    if (fault("order") && id == 0x1F3) {
        id = 0x1F4; /* as if the game had skipped one */
    }
    if (g.loads < FIRST_LOADS && id != kFirstLoads[g.loads]) {
        char what[128];

        snprintf(what, sizeof(what), "load %u is resource 0x%X, where the N64 loads 0x%X", g.loads + 1, id,
                 kFirstLoads[g.loads]);
        fail(what);
        g.loads = FIRST_LOADS; /* one message is enough */
    }
    g.loads++;
}

static void *volatile g_lost; /* the last block of the fault "leak": no one knows the others any more */

/* ---- The window ---- */

#ifdef FM_WINDOW
/* After each time the window had the program: ends the run if the player has closed it. */
static void window_back(void) {
    atomic_store(&g_in_window, 0);
    step();
    if (!match_window_is_open() && !g.stopped) {
        printf("dev-match: the window was closed in match %u, after frame %u\n", g.number, g.frames);
        g.stopped = 1;
        game_sdk_stop();
    }
}

static void window_task(const GameSdkTask *task, const char *picture) {
    atomic_store(&g_in_window, 1);
    if (!match_window_task(task, picture)) {
        fail("the picture could not be saved");
    }
    if (g.options->hold != 0 && task->last && g.all_frames + 1 == HOLD_FRAME) {
        atomic_store(&g_in_window, !fault("hold"));
        match_window_hold(g.options->hold);
    }
    window_back();
}
#endif

/* A frame has been handed over and drawn; the game stands still where it has handed it over. */
static void on_frame(void) {
    g.steps = 0;
    g.frames++;
    g.all_frames++;
    g.first_frames += g.number == 1;
    match_log_frame(g.frames);
    men_log_frame(g.number, g.frames);
    port_set_frame(g.frames + 1); /* the one that the game makes next */
    if (D_801591FC != PHASE_DECIDED) {
        g.decided = 0; /* the pause menu can start a match again whose decision has just come */
    } else if (g.decided == 0) {
        g.decided = g.frames;
    }
    if (fault("leak")) {
        g_lost = malloc(1024);
    }
    if (g.number == 1 && g.frames == g.options->stop_after && !g.stopped) {
        printf("dev-match: match 1 (%s): stopped after %u frames, as asked\n", g.match.name, g.frames);
        g.stopped = 1;
        game_sdk_stop();
    } else if (g.frames >= g.match.frame_cap) {
        char what[96];

        snprintf(what, sizeof(what), "the match is not over at its frame cap (phase %d)", (int)D_801591FC);
        fail(what);
        game_sdk_stop();
    }
}

static void on_draw(void *user, const GameSdkTask *task) {
    (void)user;
    step();
    match_log_draw(task->commands, task->count);
    if (g.options->capture != NULL && g.number == 1 && !frame_capture_task(g.frames + 1, task)) {
        fail(frame_capture_error());
        game_sdk_stop();
    }
#ifdef FM_WINDOW
    if (g.options->window) {
        window_task(task, g.options->capture != NULL && g.number == 1 ? frame_capture_picture(g.frames + 1) : NULL);
    }
#endif
    if (task->last) {
        on_frame();
    }
}

static void on_retrace(void *user, uint32_t number) {
    (void)user;
    (void)number;
    step();
#ifdef FM_WINDOW
    if (g.options->window) {
        atomic_store(&g_in_window, 1);
        match_window_retrace();
        window_back();
    }
#endif
}

/* ---- The controllers ---- */

/* The next random number of the controllers', which are not the game's: they must not change its course. */
static uint32_t pad_random(void) {
    g.random = g.random * 1103515245u + 12345u;
    return g.random >> 8;
}

static void random_pads(GamePad pads[4]) {
    int i;

    for (i = 0; i < 4; i++) {
        pads[i].buttons = pad_random() % 3 != 0 ? 0 : (uint16_t)(1u << (pad_random() % 16));
        if (!g.match.random_start) {
            pads[i].buttons &= (uint16_t)~PAD_START;
        }
        pads[i].stick_x = (int8_t)(pad_random() % 3 != 0 ? 0 : (int)(pad_random() % 160) - 80);
        pads[i].stick_y = (int8_t)(pad_random() % 3 != 0 ? 0 : (int)(pad_random() % 160) - 80);
    }
}

/* Ends the match early, with what the pause menu's Exit does: a short wait, then the match fades out without a
 * decision. A match that a player has paused goes on first, with his Start button. */
static void leave(GamePad pads[4]) {
    if (D_80151EDE > 0) {
        pads[D_80151EDE - 1].buttons = g.all_frames % 2 != 0 ? PAD_START : 0;
    } else if (D_80151EDC == 0 && D_80151EE2 == 0) {
        memcpy(D_800A10E4 + 8, &(int32_t){ 0 }, 4);
        D_80151EE2 = 60;
        g.left = 1;
    }
}

static void read_pads(void *user, GamePad pads[4]) {
    (void)user;
    step();
    if (!g.playing) {
        return;
    }
    if (g.decided == 0 && g.match.leave_after != 0 && g.frames >= g.match.leave_after) {
        if (!g.left) {
            leave(pads);
        }
        return;
    }
    if (fault("crash") && g.frames == 100) {
        static volatile uintptr_t nowhere = 0x10; /* volatile, so that no compiler sees the mistake */

        *(volatile int *)nowhere = 1;
    }
    if (fault("quit") && g.frames == 100) {
        D_8016B599 |= 0x80; /* as after a decision, but there was none, and nobody has left the match */
    }
    if (g.random != 0) {
        random_pads(pads);
    }
    if (g.decided != 0 && D_801591E4 >= DECISION_SHOWN && (g.frames - g.decided) % PRESS_EVERY == 0) {
        pads[0].buttons |= PAD_A;
    }
}

/* ---- The run ---- */

/* Keeps this thread, and every thread made after it, on the processor core that it is on now. The game's threads take
 * turns (src/game_sdk.c), so they never need two, and to wake a thread on the same core costs far less: a match then
 * takes half the time or less. The watchdog is made before and stays free. A program with a window must not do this:
 * the threads of the graphics driver and of the sound would share the one core. */
static void stay_on_one_core(void) {
#ifdef __linux__
    const int core = sched_getcpu();
    cpu_set_t cores;

    if (core >= 0) {
        CPU_ZERO(&cores);
        CPU_SET(core, &cores);
        sched_setaffinity(0, sizeof(cores), &cores); /* without it the match only takes longer */
    }
#endif
}

/* Closes the window, if one is open, for a run that fails before its first frame. Returns the exit code. */
static int fail_before_run(void) {
#ifdef FM_WINDOW
    match_window_close();
#endif
    return 1;
}

int dev_match_run(const Rom *rom, const DevMatchOptions *options) {
    const GameSdkHooks hooks = { NULL, on_draw, on_retrace, read_pads };
    struct timespec start, end;
    double seconds;
    size_t i;

    memset(&g, 0, sizeof(g));
    g.options = options;
    for (i = 0; options->fault != NULL && !fault(kFaults[i]); i++) {
        if (i + 1 == sizeof(kFaults) / sizeof(kFaults[0])) {
            printf("dev-match: FAIL: there is no fault \"%s\"\n", options->fault);
            return 1;
        }
    }
    rom_attach(rom);
    game_vars_use_functions(game_var_functions, game_var_function_count);
    game_vars_load_main();
    if (!list_make()) {
        return 1;
    }
    if (options->capture != NULL && !frame_capture_open(options->capture, options->capture_frames)) {
        printf("dev-match: FAIL: \"%s\" is no list of frames such as 30,300-302\n", options->capture_frames);
        return 1;
    }
    /* The window opens before the logs do: where there is no screen for it, the run is skipped and leaves no empty log
     * behind, which a test would then compare. */
#ifdef FM_WINDOW
    if (options->window) {
        const MatchWindowOptions window = { options->full_speed, options->capture != NULL };
        const int opened = match_window_open(&window);

        if (opened == MATCH_WINDOW_NO_SCREEN) {
            /* As without the ROM: CTest then reports a test as skipped. */
            printf("dev-match: no window here; --headless plays the match without one\n");
            return 77;
        }
        if (!opened) {
            printf("dev-match: FAIL: the window could not be opened\n");
            return 1;
        }
    }
#endif
    if (options->match_log != NULL && !match_log_open(options->match_log)) {
        printf("dev-match: FAIL: %s: %s\n", options->match_log, log_file_error());
        return fail_before_run();
    }
    if (options->men_log != NULL && !men_log_open(options->men_log)) {
        printf("dev-match: FAIL: %s: %s\n", options->men_log, log_file_error());
        return fail_before_run();
    }
    if (options->res_log != NULL && !res_log_open(options->res_log)) {
        printf("dev-match: FAIL: %s: %s\n", options->res_log, log_file_error());
        return fail_before_run();
    }
    if (dev_memory_in_use() == 0) {
        printf("dev-match: this system does not say how much memory a program holds, so that is not checked\n");
    }
    res_log_watch(on_load, NULL);
    port_overlay_set_hook(on_overlay);
    game_sdk_set_hooks(&hooks);
    game_sdk_set_idle_random(options->no_idle_random ? NULL : func_80036110);
    if (pthread_create(&g_watchdog, NULL, watch, NULL) != 0) {
        port_fatal("dev-match: the system gives no thread for the watchdog");
    }

    fflush(stdout);
    if (!options->window || fault("one-core")) {
        stay_on_one_core();
    }
    timespec_get(&start, TIME_UTC);
    game_sdk_run(func_80026888, func_80000F8C());
    timespec_get(&end, TIME_UTC);

    atomic_store(&g_watch_ends, 1);
    pthread_join(g_watchdog, NULL);
    game_sdk_set_idle_random(NULL);
    game_sdk_set_hooks(NULL);
    port_overlay_set_hook(NULL);
    res_log_watch(NULL, NULL);
    if (!res_log_close()) {
        fail("the resource log could not be written");
    }
    if (!match_log_close()) {
        fail("the match log could not be written");
    }
    if (!men_log_close()) {
        fail("the men's log could not be written");
    }
#ifdef FM_WINDOW
    match_window_close();
#endif
    if (!g.stopped && !g.failed && (g.playing || g.number != g.count)) {
        fail("the game ended before its last match was over");
    }
    if (!g.failed && frame_capture_last() > g.first_frames) {
        fail("the first match ended before the last frame that was to be captured");
    }
    frame_capture_close();
    free(g.list);
    seconds = (double)(end.tv_sec - start.tv_sec) + (double)(end.tv_nsec - start.tv_nsec) / 1e9;
    printf("dev-match: %s: %u matches, %u frames in %.1f seconds, %u handles in use\n",
           g.failed ? "FAILED" : "passed", g.number, g.all_frames, seconds, port_slot_count());
    return g.failed ? 1 : 0;
}
