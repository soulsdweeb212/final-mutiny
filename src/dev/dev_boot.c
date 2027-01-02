/* The developer boot: final-mutiny --dev-boot FRAMES. It starts the game as the N64 does, from its main loop
 * (func_80026888), with the game's own code for the main program and all five overlays compiled from the
 * decompilation, and stops after FRAMES frames: in a window at the N64's speed (src/dev/match_window.cpp), or with
 * --headless without one and at full speed.
 *
 * ---- What the game does from the boot ----
 * The main loop starts the graphics, the sound, the controllers and the table of the resources, then goes round: it
 * loads overlay 1 (the front end) into slot 1 and overlay 2 (the logos, the intro and the title) into slot 2, and runs
 * overlay 1's entry, which runs overlay 2's screens. On the N64 (Project64's recording of the boot, nm_boot.js, with no
 * button pressed) overlay 2 runs until hand-off 7021, about 3,500 frames; then the title's wait runs out and the main
 * loop loads overlay 3, the menus, which set up the title's demonstration match (overlay 4). Pressing Start on the
 * title loads overlay 3 too. The menus lead, with the right presses, through the versus screen (overlays 1 and 2 again)
 * into a match (overlay 4). On the Commissioner's page of the main menu, Smackdown Mall loads overlay 5, the Mall and
 * create-a-wrestler, beside overlay 1.
 *
 * ---- What this file does ----
 * 1. The main program's variables start from the ROM (game_vars_load_main); each overlay's start at its load
 *    (src/overlay.c), and each load is printed with the frame and the game's random seed D_80053780, to compare with
 *    the recording's "load ovl2" lines.
 * 2. At every frame (the last graphics task of a frame) it counts the frame, prints a line every 60 frames, and at the
 *    FRAMES-th ends the run. With a window
 *    the window draws each task; --capture writes chosen frames (src/dev/frame_capture.h) and, with a window, their
 *    pictures.
 * 3. The controllers: controller 1 is plugged in. Its reads come from a pad file (--replay-pads), else a pad script
 *    (--pad-script, its frames counted from the boot), else the window's controllers when there is a window; without
 *    any, nothing is pressed. --record-pads saves every read (src/dev/dev_pads.h). --random-pads SEED plugs in all
 *    four and presses random buttons on them, Start too, from the boot on (the soak runs); a pad script then presses
 *    on top of them.
 * 4. The error log (src/error_log.h; --error-log FILE, else dev_boot_errors.log in the --capture folder or the current
 *    folder): the overlay loads, port_fatal's messages, resources without a kind, a crash's report and why the run
 *    ended, each line with its frame.
 * 5. The save file (src/game_saves.c): --save-file FILE, else in a window final-mutiny.flash in the program's folder,
 *    as Turnbuckle Dive keeps its turnbuckle-dive.sram. A run without a window, or with its buttons from a pad file, a
 *    pad script or --random-pads, has none unless --save-file gives one: it starts with a blank flash, so that it goes
 *    the same on every run. The file is written at the end of each frame in which the game wrote to the flash, and
 *    when the run ends.
 * 6. For comparisons with Project64's recordings of the boot (nm_boot.js): --seed-log FILE writes the seed at every
 *    frame, as the recording's handoffs.txt has it at each frame's hand-off ("F" lines), and --hand-over FILE what the
 *    menus have written for each match when overlay 4 loads, as the recording's match_N.txt (src/dev/hand_over.h).
 *    --seed-at-menus SEED sets the seed when overlay 3 first loads, to the recording's seed there: before it the
 *    logos and the intro run ahead in Project64 (the PC reaches the menus 670 frames later), so the numbers drawn
 *    before the menus differ, while from the menus on both take the same frames.
 *
 * 7. The player's game (final-mutiny with no developer option, options->play) is the same run, in a window with no
 *    frame limit, without the progress lines; its error log is final-mutiny-errors.log in the program's folder, beside
 *    the save file, and when that cannot be written the game runs without one.
 * 8. The splash screen (F1, Enhancements, Boot; src/splash.h): in a window, before the game starts, Kane's masks on a
 *    turning cube take the place of the legal screen and the THQ and JAKKS logos. The game still makes those frames,
 *    every one, but unseen and as fast as it can (match_window_unseen), so it reaches the Asmik Ace logo in the state
 *    of a boot without the splash. Only the window leaves them out, until the game shows that logo whole.
 *
 * Adapted in part from Turnbuckle Dive's src/dev/dev_boot.c and src/main.c (MIT, Copyright (c) 2026 soulsdweeb212). */
#define _GNU_SOURCE /* sched_setaffinity */
#include "dev/dev_boot.h"

#ifdef __linux__
#include <sched.h>
#endif
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h> /* stay_on_one_core */
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "dev/dev_pads.h"
#include "dev/frame_capture.h"
#include "dev/hand_over.h"
#ifdef FM_WINDOW
#include "dev/man_records.h"
#include "dev/match_window.h"
#include "splash_faces.h"
#include "dev/sound_player.h"
#endif
#include "draw_switches.h"
#include "error_log.h"
#include "game.h"
#include "game_sdk.h"
#include "game_vars.h"
#include "log_file.h"
#include "overlay.h"
#include "res_log.h"
#include "restart.h"

/* ---- The game ---- */

void func_80026888(void);     /* the main loop */
void *func_80000F8C(void);    /* the queue of the graphics tasks */
uint32_t func_80036110(void); /* draws a random number */

extern uint32_t D_80053780; /* the seed of the game's random numbers */
extern int32_t D_800A10B0;  /* what the main loop leaves out: 1 overlay 2, 8 overlay 3, 2 the match */
extern int32_t D_8014B6A0;  /* overlay 2's opening: the row of its table of scenes (func_801178A0_ovl2) */
extern uint8_t D_8015C908[]; /* overlay 2's opening: the four pictures of its scene (ScenePicture) */

/* A ScenePicture's size on the PC and where its alpha is (+0xEA on the N64); the decompilation's port_decls.h. */
#define SCENE_PICTURE_BYTES 0x110
#define SCENE_PICTURE_ALPHA 0x10A
#define FULLY_SHOWN 0xFF
/* The first scene's pictures: the legal screen, THQ, JAKKS, Asmik Ace. */
#define PICTURE_JAKKS 2
#define PICTURE_ASMIK_ACE 3
/* That scene's row of the table of scenes (D_8014B6A0). */
#define OPENING_FIRST_SCENE 0

/* ---- The run ---- */

#define PROGRESS_EVERY 60   /* frames between two progress lines, one a second at the N64's speed */
#define CONTROLLER_1 0x1    /* game_sdk_set_plugged's bit for controller 1 */
#define ALL_CONTROLLERS 0xF
#define FAULT_FRAME 100     /* --fault crash and --fault fatal: the frame of the planted fault */
/* After the splash the window shows the game from this frame on at the latest, whatever the game does. Nothing is tied
 * to the number: it is only far past the frame at which the Asmik Ace logo is whole today (BOOT_LOGOS_END). */
#define UNSEEN_FRAMES_MOST 600

static struct {
    const DevBootOptions *options;
    uint32_t frames;   /* the frames the game has drawn since the boot */
    uint32_t loads;    /* the resources it has loaded */
    unsigned plugged;  /* the controllers that are plugged in, as the game was last told */
    int stopped;       /* the run ended before its frames: the window was closed */
    int failed;
    uint32_t random;   /* the state of the random buttons (--random-pads) */
    uint32_t matches;  /* the matches started so far */
    int menus_seeded;  /* --seed-at-menus has set the seed */
    FILE *seed_log;
    int seed_log_failed;
    FILE *sound_log;
    int sound_log_failed;
    uint32_t sound_ticks; /* the music player's ticks so far, for the sound log */
    int unseen;         /* the splash screen has run, and the game's frames are made unseen (unseen_should_end) */
    int pads_held_back; /* after the splash: the window's buttons stay released (window_pads_held_back) */
} g;

static void fail(const char *what) {
    printf("dev-boot: FAIL: frame %u: %s\n", g.frames, what);
    fflush(stdout);
    error_log_write("dev-boot failed: %s", what);
    g.failed = 1;
}

/* The main loop has loaded an overlay (src/overlay.h). */
static void on_overlay(int number) {
    const uint32_t seed = D_80053780;

    printf("dev-boot: frame %u: overlay %d loaded (seed %08X, loop bits 0x%X)\n", g.frames, number, seed,
           (unsigned)D_800A10B0);
    fflush(stdout);
    if (number == 3 && g.options->has_menus_seed && !g.menus_seeded) {
        D_80053780 = g.options->menus_seed;
        g.menus_seeded = 1;
        printf("dev-boot: frame %u: the seed is set to %08X (--seed-at-menus)\n", g.frames, D_80053780);
        fflush(stdout);
    }
    if (number == 4) {
        g.matches++;
        hand_over_write(g.matches, g.frames);
    }
}

/* The seed as the frame is handed over, the moment that Project64's recording writes it down. */
static void write_seed(void) {
    if (g.seed_log != NULL && (fprintf(g.seed_log, "frame %u seed %08X\n", g.frames + 1, D_80053780) < 0)) {
        g.seed_log_failed = 1;
    }
}

/* The game's calls to libmus (--sound-log), as the notes' nm_sound.js writes the original's: "a TICK FRAME NAME ARGS"
 * and, for a call that answers, "r TICK FRAME NAME VALUE", TICK the music player's ticks so far (one a retrace on the
 * PC, so not Project64's). A bank or a song is not written, only the call's name. */
static int answers(const char *name) {
    static const char *const silent[] = { "MusInitialize", "MusSetMasterVolume", "MusStop", "MusPtrBankInitialize",
                                          "MusFxBankInitialize", "MusFxBankSetSingle", "MusFxBankSetPtrBank",
                                          "func_80029CC4" };
    size_t i;

    for (i = 0; i < sizeof(silent) / sizeof(silent[0]); i++) {
        if (strcmp(name, silent[i]) == 0) {
            return 0;
        }
    }
    return 1;
}

static void on_sound_call(void *user, const char *name, int count, const int32_t *arguments, int32_t answer) {
    const uint32_t frame = port_frame();
    int i;
    int failed;

    (void)user;
    if (g.sound_log == NULL) {
        return;
    }
    failed = fprintf(g.sound_log, "a %u %u %s", g.sound_ticks, frame, name) < 0;
    for (i = 0; i < count; i++) {
        failed |= fprintf(g.sound_log, " %d", (int)arguments[i]) < 0;
    }
    failed |= fputc('\n', g.sound_log) == EOF;
    if (answers(name)) {
        failed |= fprintf(g.sound_log, "r %u %u %s %d\n", g.sound_ticks, frame, name, (int)answer) < 0;
    }
    if (failed) {
        g.sound_log_failed = 1;
    }
}

static void on_sound_tick(void *user, uint32_t retrace) {
    (void)user;
    (void)retrace;
    g.sound_ticks++;
}

static const GameSdkSoundWatch g_sound_watch = { on_sound_call, on_sound_tick, NULL };

static void on_load(void *user, uint32_t frame, uint32_t id) {
    (void)user;
    (void)frame;
    (void)id;
    g.loads++;
}

/* --fault NAME was given. */
static int fault_is(const char *name) {
    const char *fault = g.options->fault;
    return fault != NULL && strcmp(fault, name) == 0;
}

/* The alpha of one of the four pictures of the opening's scene. */
static unsigned scene_picture_alpha(int picture) {
    const uint8_t *alpha = D_8015C908 + picture * SCENE_PICTURE_BYTES + SCENE_PICTURE_ALPHA;
    uint16_t value;

    memcpy(&value, alpha, sizeof(value));
    return value;
}

/* Whether the game shows the Asmik Ace logo whole, with the JAKKS logo before it gone: what the splash screen hands
 * over to. Both are pictures of the opening's first scene, whose alphas func_801190D4_ovl2 sets before the frame is
 * drawn. Before overlay 2 has started they are 0. --fault splash-ends-on-jakks takes the JAKKS logo for it, so that the
 * splash hands over too early. */
static int opening_shows_asmik_ace(void) {
    const unsigned asmik = scene_picture_alpha(PICTURE_ASMIK_ACE);
    const unsigned jakks = scene_picture_alpha(PICTURE_JAKKS);

    if (D_8014B6A0 != OPENING_FIRST_SCENE) {
        return 0;
    }
    if (fault_is("splash-ends-on-jakks")) {
        return jakks == FULLY_SHOWN;
    }
    return asmik == FULLY_SHOWN && jakks == 0;
}

/* --logos-check: at the last task of frame, the frame before BOOT_LOGOS_END must not show the Asmik Ace logo whole yet,
 * and BOOT_LOGOS_END must (opening_shows_asmik_ace). --fault logos-end-early checks one frame early, so that the check
 * must fail. */
static void check_logos(uint32_t frame) {
    const uint32_t logos_end = fault_is("logos-end-early") ? BOOT_LOGOS_END - 1 : BOOT_LOGOS_END;
    const int shows_logo = opening_shows_asmik_ace();
    char why[160];

    if (frame + 1 != logos_end && frame != logos_end) {
        return;
    }
    printf("dev-boot: frame %u: scene row %d, the Asmik Ace logo's alpha %u, the JAKKS logo's %u\n", frame,
           (int)D_8014B6A0, scene_picture_alpha(PICTURE_ASMIK_ACE), scene_picture_alpha(PICTURE_JAKKS));
    if (frame + 1 == logos_end && shows_logo) {
        snprintf(why, sizeof(why), "the Asmik Ace logo is whole before frame %u already", logos_end);
        fail(why);
    }
    if (frame == logos_end) {
        if (!shows_logo) {
            snprintf(why, sizeof(why),
                     "frame %u is not the first with the Asmik Ace logo whole and the JAKKS logo gone", logos_end);
            fail(why);
        } else if (!g.failed) {
            printf("dev-boot: BOOT_LOGOS_END %u holds: the first frame with the Asmik Ace logo whole\n", logos_end);
        }
    }
    fflush(stdout);
}

/* A frame has been handed over and drawn. */
static void on_frame(void) {
    g.frames++;
    game_saves_flush();
    port_set_frame(g.frames + 1); /* the one that the game makes next */
    if (!g.options->play && g.frames % PROGRESS_EVERY == 0) {
        printf("dev-boot: frame %u\n", g.frames);
        fflush(stdout);
    }
    if (g.options->frames != 0 && g.frames == g.options->frames) {
        if (g.options->play) {
            printf("Stopped after %u frames (--frames)\n", g.frames);
        } else {
            printf("dev-boot: passed after %u frames\n", g.frames);
        }
        fflush(stdout);
        game_sdk_stop(); /* in a hook: the run ends when it returns */
    }
}

/* ---- The window ---- */

#ifdef FM_WINDOW
/* After each time the window had the program: ends the run if the player has closed it, or asked for a Reset. */
static void window_back(void) {
    if (!match_window_is_open() && !g.stopped) {
        if (restart_asked()) {
            printf("dev-boot: Reset after frame %u\n", g.frames);
        } else {
            printf("dev-boot: the window was closed after frame %u\n", g.frames);
        }
        g.stopped = 1;
        game_sdk_stop();
    }
}

/* The window's controllers for the next reads (src/dev/dev_pads.h). When they are the run's only source (no pad file,
 * script or random buttons), they also say which controllers are plugged in and which have a Rumble Pak. */
static void window_pads(void) {
    GamePad pads[4];
    unsigned rumble_paks;
    const unsigned plugged = match_window_pads(pads, &rumble_paks);
    int i;

    for (i = 0; i < 4; i++) {
        dev_pads_set_window(i, pads[i].buttons, pads[i].stick_x, pads[i].stick_y);
    }
    if (g.options->random_pads == 0 && dev_pads_window_owns_ports()) {
        if (plugged != g.plugged) {
            g.plugged = plugged;
            game_sdk_set_plugged(plugged);
        }
        game_sdk_set_rumble_paks(rumble_paks & plugged);
    }
}

/* Whether the splash screen takes the place of the game's first logos. Turnbuckle Dive's conditions (its src/main.c):
 * a window, no --no-splash, the Boot setting on, no pad script and no pad file replayed, and nothing saved from the
 * frames (here: no --capture). Final Mutiny's own, which keep every test's run as it was: no random buttons and no pad
 * file recorded, not at full speed, no resource, seed, sound or hand-over log, no --window-commands (whose frames the
 * splash would hide), and in the player's game no --frames, the tests' limit. --force-splash, for the tests, leaves out
 * all but the window and --no-splash. */
static int splash_wanted(const DevBootOptions *options) {
    const int scripted = options->replay_pads != NULL || options->pad_script != NULL || options->random_pads != 0 ||
                         options->record_pads != NULL;
    const int logged = options->res_log != NULL || options->seed_log != NULL || options->sound_log != NULL ||
                       options->hand_over != NULL;
    const int tests_limit = options->play && options->frames != 0;

    if (!options->window || options->no_splash) {
        return 0;
    }
    if (options->force_splash) {
        return 1;
    }
    if (scripted || logged || tests_limit || options->capture != NULL || options->full_speed ||
        options->window_commands != NULL) {
        return 0;
    }
    return match_window_boot_screen() == MATCH_WINDOW_BOOT_FINAL_MUTINY;
}

/* The splash screen, when it is wanted: then the game's frames are made unseen until it shows the Asmik Ace logo
 * (unseen_should_end). When the faces cannot be made (splash_faces_load says why), the boot is the original one.
 * Returns 0 to go on, or 1 when the player closed the window, or asked for a Reset, during the splash. */
static int show_splash(const DevBootOptions *options) {
    static uint8_t faces[SPLASH_FACES * SPLASH_FACE_BYTES];
    const char *prefix = options->play ? "" : "dev-boot: ";

    if (!splash_wanted(options) || splash_faces_load(faces) != 0) {
        return 0;
    }
    printf("%sThe splash screen (F1, Enhancements, Boot): the legal screen and the THQ and JAKKS logos run unseen\n",
           prefix);
    fflush(stdout);
    if (!match_window_splash(faces, options->splash_picture, SPLASH_PICTURE_FRAME)) {
        if (restart_asked()) {
            printf("dev-boot: Reset during the splash\n");
        } else {
            printf("dev-boot: the window was closed during the splash\n");
        }
        fflush(stdout);
        g.stopped = 1;
        return 1;
    }
    g.unseen = 1;
    g.pads_held_back = 1;
    match_window_unseen(1);
    return 0;
}

/* After the splash screen, at the first task of a frame: whether the window shows the game from this frame on. It does
 * once the game shows the Asmik Ace logo whole, at whatever frame that is. A boot that never does must not stay unseen:
 * the window then shows it from the opening's next scene, or from frame UNSEEN_FRAMES_MOST. */
static int unseen_should_end(uint32_t frame) {
    const char *prefix = g.options->play ? "" : "dev-boot: ";

    if (opening_shows_asmik_ace()) {
        if (!g.options->play) {
            printf("dev-boot: frame %u: the Asmik Ace logo is whole: the window shows the game from here\n", frame);
            fflush(stdout);
        }
        return 1;
    }
    if (D_8014B6A0 > OPENING_FIRST_SCENE || frame >= UNSEEN_FRAMES_MOST) {
        printf("%sframe %u: the splash found no Asmik Ace logo; the window shows the game from here\n", prefix, frame);
        fflush(stdout);
        return 1;
    }
    return 0;
}
#endif

#ifdef FM_WINDOW
/* One command of --window-commands at *at: its frame and its text (cut to size bytes). Moves *at past it and its ';'.
 * Returns 1, 0 at the end of the list, or -1 if it has no frame or no text. */
static int next_window_command(const char **at, uint32_t *frame, char *text, size_t size) {
    const char *start = *at;
    const char *stop;
    char *after_number;
    unsigned long number;
    size_t length;

    while (*start == ' ' || *start == ';') {
        start++;
    }
    if (*start == '\0') {
        return 0;
    }
    number = strtoul(start, &after_number, 10);
    if (after_number == start) {
        return -1;
    }
    while (*after_number == ' ') {
        after_number++;
    }
    stop = strchr(after_number, ';');
    length = stop != NULL ? (size_t)(stop - after_number) : strlen(after_number);
    while (length > 0 && after_number[length - 1] == ' ') {
        length--;
    }
    if (length == 0) {
        return -1;
    }
    if (length >= size) {
        length = size - 1;
    }
    memcpy(text, after_number, length);
    text[length] = '\0';
    *frame = (uint32_t)number;
    *at = stop != NULL ? stop + 1 : after_number + strlen(after_number);
    return 1;
}

/* --window-commands (for the tests): runs each command whose frame has just been drawn, in the order given. A start
 * that a Reset made runs none of them, so that a "reset" among them cannot repeat for ever. */
static void run_window_commands(uint32_t drawn) {
    const char *at = g.options->window_commands;
    uint32_t frame;
    char text[128];

    if (restart_count() > 0) {
        return;
    }
    while (next_window_command(&at, &frame, text, sizeof(text)) == 1) {
        if (frame == drawn && !match_window_command(text)) {
            fail("a command of --window-commands failed");
        }
    }
}
#endif

/* ---- The hooks (src/game_sdk.h) ---- */

static void on_draw(void *user, const GameSdkTask *task) {
    const uint32_t frame = g.frames + 1; /* the frame this task belongs to */

    (void)user;
#ifdef FM_WINDOW
    if (g.unseen && unseen_should_end(frame)) {
        match_window_unseen(0);
        g.unseen = 0;
    }
#endif
    if (g.options->capture != NULL && !frame_capture_task(frame, task)) {
        fail(frame_capture_error());
        game_sdk_stop();
    }
#ifdef FM_WINDOW
    if (g.options->window) {
        const char *picture = g.options->capture != NULL ? frame_capture_picture(frame) : NULL;

        if (!match_window_task(task, picture)) {
            fail("the picture could not be saved");
        }
        if (task->last && g.options->window_commands != NULL) {
            run_window_commands(frame);
        }
        window_back();
    }
#endif
    if (task->last) {
        write_seed();
        on_frame();
        if (g.options->logos_check) {
            check_logos(frame); /* after on_frame, so that a failure is reported with this frame's number */
        }
    }
}

static void on_retrace(void *user, uint32_t number) {
    (void)user;
    (void)number;
#ifdef FM_WINDOW
    if (g.options->window) {
        match_window_retrace();
        window_pads();
        window_back();
    }
#endif
}

/* --fault crash or fatal: a crash, or a stop by port_fatal, for the tests of the checks that must find them. */
static void plant_fault(const char *fault) {
    if (strcmp(fault, "crash") == 0) {
        static volatile uintptr_t nowhere = 0x10; /* volatile, so that no compiler sees the mistake */

        *(volatile int *)nowhere = 1;
    }
    port_fatal("planted by --fault fatal");
}

#ifdef FM_WINDOW
static int any_button_down(const GamePad pads[4]) {
    int i;

    for (i = 0; i < 4; i++) {
        if (pads[i].buttons != 0) {
            return 1;
        }
    }
    return 0;
}

/* After the splash screen: the game's frames that run unseen get no button of the window's controllers, and after them
 * the buttons stay released for the game until every one of them has been let go. The unseen frames take a fraction
 * of a second, so a button that ended the splash is most likely still down when the Asmik Ace logo shows. To the game
 * that would be a new press, and a new A or Start ends the opening (func_80106AB0_ovl2): Asmik Ace, AKI and the intro
 * would be left out. Turnbuckle Dive leaves the buttons out of the unseen frames only. */
static int window_pads_held_back(const GamePad pads[4]) {
    if (!g.pads_held_back) {
        return 0;
    }
    if (g.unseen || any_button_down(pads)) {
        return 1;
    }
    g.pads_held_back = 0;
    return 0;
}
#endif

/* The four controllers for one read: a replayed pad file gives all four; else the window's, then the pad script's
 * presses on the controllers it names. The read is recorded as the game gets it. */
static void read_pads(void *user, GamePad pads[4]) {
    (void)user;
    if (dev_pads_replaying()) {
        unsigned plugged = 0;
        char why[192];

        if (!g.failed && !dev_pads_replay(g.frames, pads, &plugged, why, sizeof(why))) {
            fail(why);
            game_sdk_stop();
        }
        if (plugged != 0 && plugged != g.plugged) {
            g.plugged = plugged;
            game_sdk_set_plugged(plugged);
        }
    } else {
        if (g.options->random_pads != 0) {
            dev_pads_random(&g.random, pads, 1);
        } else if (g.options->window) {
            dev_pads_window(pads);
#ifdef FM_WINDOW
            if (window_pads_held_back(pads)) {
                memset(pads, 0, 4 * sizeof(pads[0]));
            }
#endif
        }
        dev_pads_script(g.frames, pads);
    }
    if ((fault_is("crash") || fault_is("fatal")) && g.frames == FAULT_FRAME) {
        plant_fault(g.options->fault);
    }
    dev_pads_record(g.frames, g.plugged, pads);
}

/* ---- The run ---- */

/* Keeps this thread, and every thread made after it, on the processor core that it is on now: the game's threads take
 * turns (src/game_sdk.c), so they never need two, and a run without a window then takes half the time or less. A
 * program with a window must not do this: the graphics driver's threads would share the one core. As
 * src/dev/dev_match.c does. */
static void stay_on_one_core(void) {
#ifdef __linux__
    const int core = sched_getcpu();
    cpu_set_t cores;

    if (core >= 0) {
        CPU_ZERO(&cores);
        CPU_SET(core, &cores);
        sched_setaffinity(0, sizeof(cores), &cores); /* without it the run only takes longer */
    }
#elif defined(_WIN32)
    /* Windows: a thread made later does not take its maker's core, so the whole program goes on the one core, the
     * watchdog too, which wakes only ten times a second. */
    const DWORD core = GetCurrentProcessorNumber();

    SetProcessAffinityMask(GetCurrentProcess(), (DWORD_PTR)1 << core); /* without it the run only takes longer */
#endif
}

/* The player's error log: PLAY_ERROR_LOG in the program's folder. The game runs without one when it cannot be written
 * there, as in a folder the player cannot write to. */
static void open_play_error_log(void) {
    char path[1024];

#ifdef FM_WINDOW
    if (!match_window_app_path(PLAY_ERROR_LOG, path, sizeof(path))) {
        printf("The error log: the path of %s in the program's folder is too long; the game runs without it\n",
               PLAY_ERROR_LOG);
        return;
    }
#else
    snprintf(path, sizeof(path), "%s", PLAY_ERROR_LOG);
#endif
    if (!error_log_open(path)) {
        printf("The error log %s cannot be written (%s); the game runs without it\n", path, log_file_error());
        return;
    }
    printf("Error log: %s\n", path);
}

/* Opens the error log: options->error_log, else DEV_BOOT_ERROR_LOG in the capture folder or the current folder; for
 * the player's game, open_play_error_log. Returns 0 to go on, else the exit code. */
static int open_error_log(const DevBootOptions *options) {
    char path[1024];

    if (options->play && options->error_log == NULL) {
        open_play_error_log();
        return 0;
    }
    if (options->error_log != NULL) {
        snprintf(path, sizeof(path), "%s", options->error_log);
    } else if (options->capture != NULL) {
        snprintf(path, sizeof(path), "%s/%s", options->capture, DEV_BOOT_ERROR_LOG);
    } else {
        snprintf(path, sizeof(path), "%s", DEV_BOOT_ERROR_LOG);
    }
    if (!error_log_open(path)) {
        printf("dev-boot: FAIL: %s: %s\n", path, log_file_error());
        return 1;
    }
    printf("dev-boot: error log %s\n", path);
    return 0;
}

/* The save file: options->save_file, else DEV_BOOT_SAVE_FILE in the program's folder when there is a window and the
 * player's controllers play; else none. After the error log, which hears of a file that cannot be used. Returns 0 to
 * go on, else the exit code. */
static int open_save_file(const DevBootOptions *options) {
    const int scripted = options->replay_pads != NULL || options->pad_script != NULL || options->random_pads != 0;
    char path[1024];

    if (options->save_file != NULL) {
        snprintf(path, sizeof(path), "%s", options->save_file);
    } else if (!options->window || scripted) {
        return 0;
    } else {
#ifdef FM_WINDOW
        if (!match_window_app_path(DEV_BOOT_SAVE_FILE, path, sizeof(path))) {
            printf("dev-boot: FAIL: the path of %s in the program's folder is too long\n", DEV_BOOT_SAVE_FILE);
            return 1;
        }
#else
        return 0;
#endif
    }
    game_saves_use_file(path);
    fflush(stdout);
    if (fault_is("save-write")) {
        game_saves_plant_write_fault();
    }
    return 0;
}

#ifdef FM_WINDOW
/* --window-commands: each a frame and a command, in a run with a window. Says why not. */
static int window_commands_valid(const DevBootOptions *options) {
    const char *at = options->window_commands;
    uint32_t frame;
    char text[128];
    int got;

    if (!options->window) {
        printf("dev-boot: FAIL: --window-commands needs the window (no --headless)\n");
        return 0;
    }
    do {
        got = next_window_command(&at, &frame, text, sizeof(text));
    } while (got == 1);
    if (got < 0) {
        printf("dev-boot: FAIL: --window-commands \"%s\": each command is a frame and a command, such as "
               "\"700 play_song 14\", with ';' between two\n",
               options->window_commands);
        return 0;
    }
    return 1;
}
#endif

/* Opens the window, the pad files and the logs, in that order: where there is no screen, the run is skipped and leaves
 * no empty file behind. Returns 0 to go on, else the exit code. */
static int open_all(const DevBootOptions *options) {
    char why[192];

    if (options->capture != NULL && !frame_capture_open(options->capture, options->capture_frames)) {
        printf("dev-boot: FAIL: \"%s\" is no list of frames such as 30,300-302\n", options->capture_frames);
        return 1;
    }
#ifdef FM_WINDOW
    if (options->window) {
        MatchWindowOptions window = { 0 };
        window.full_speed = options->full_speed;
        window.pictures = options->capture != NULL || options->splash_picture != NULL;
        window.read_men = man_records_read;
        window.players = &man_events;
        window.draw_switches = &draw_switches_for_window;
        window.boot_menu = 1;
        window.add_windows = sound_player_add_windows;
        window.read_scene = frame_scene_read;
        window.forced_frame_rate = (int)options->frame_rate;
        const int opened = match_window_open(&window);

        if (opened == MATCH_WINDOW_NO_SCREEN) {
            printf("dev-boot: no window here; --headless runs the boot without one\n");
            return 77; /* as without the ROM: CTest then reports a test as skipped */
        }
        if (!opened) {
            printf("dev-boot: FAIL: the window could not be opened\n");
            return 1;
        }
    }
    if (options->window_commands != NULL && !window_commands_valid(options)) {
        return 1;
    }
#endif
    if (!dev_pads_open(options->replay_pads, options->record_pads, options->pad_script, 0, why, sizeof(why))) {
        printf("dev-boot: FAIL: %s\n", why);
        return 1;
    }
    if (options->res_log != NULL && !res_log_open(options->res_log)) {
        printf("dev-boot: FAIL: %s: %s\n", options->res_log, log_file_error());
        return 1;
    }
    if (options->seed_log != NULL) {
        g.seed_log = log_file_open(options->seed_log, "frame %*u seed %*x%n");
        if (g.seed_log == NULL) {
            printf("dev-boot: FAIL: %s: %s\n", options->seed_log, log_file_error());
            return 1;
        }
    }
    if (options->sound_log != NULL) {
        g.sound_log = log_file_open(options->sound_log, "a %*u %*u Mus%n");
        if (g.sound_log == NULL) {
            printf("dev-boot: FAIL: %s: %s\n", options->sound_log, log_file_error());
            return 1;
        }
        game_sdk_set_sound_watch(&g_sound_watch);
    }
    if (options->hand_over != NULL && !hand_over_open(options->hand_over)) {
        printf("dev-boot: FAIL: %s: %s\n", options->hand_over, log_file_error());
        return 1;
    }
    const int logOpened = open_error_log(options);
    if (logOpened != 0) {
        return logOpened;
    }
    return open_save_file(options);
}

static void close_all(void) {
    if (!res_log_close()) {
        fail("the resource log could not be written");
    }
    if (!dev_pads_close()) {
        fail("the pad file could not be written");
    }
    if (g.seed_log != NULL && fclose(g.seed_log) != 0) {
        g.seed_log_failed = 1;
    }
    g.seed_log = NULL;
    if (g.seed_log_failed) {
        fail("the seed log could not be written");
    }
    game_sdk_set_sound_watch(NULL);
    if (g.sound_log != NULL && fclose(g.sound_log) != 0) {
        g.sound_log_failed = 1;
    }
    g.sound_log = NULL;
    if (g.sound_log_failed) {
        fail("the sound log could not be written");
    }
    if (!hand_over_close()) {
        fail("the hand-over log could not be written");
    }
#ifdef FM_WINDOW
    match_window_close();
#endif
}

/* Ends the error log with how the run ended, after every check that may still fail the run. */
static void close_error_log(void) {
    error_log_write("the run ends (%s)", g.failed ? "failed" : "passed");
    error_log_close();
}

int dev_boot_run(const Rom *rom, const DevBootOptions *options) {
    const GameSdkHooks hooks = { NULL, on_draw, on_retrace, read_pads };
    struct timespec start;
    struct timespec end;
    int opened;
    int closed_in_splash = 0;

    memset(&g, 0, sizeof(g));
    g.options = options;
    rom_attach(rom);
    game_vars_use_functions(game_var_functions, game_var_function_count);
    game_vars_load_main();
    opened = open_all(options);
    if (opened != 0) {
        close_all();
        close_error_log();
        return opened;
    }
    if (fault_is("song-hold")) {
        game_sdk_plant_song_hold_fault();
    }
    if (fault_is("heap-exact")) {
        port_heap_set_follower(0);
    }
    /* Controller 1, unless the window's controllers say otherwise (window_pads); all four for the random buttons. */
    g.random = options->random_pads;
    g.plugged = options->random_pads != 0 ? ALL_CONTROLLERS : CONTROLLER_1;
    game_sdk_set_plugged(g.plugged);
#ifdef FM_WINDOW
    /* Before the game's hooks and the resource log's watch: the splash loads its pictures with the game's loader. */
    closed_in_splash = show_splash(options);
#endif
    dev_pads_match_start(); /* the pad files from their first read */
    res_log_watch(on_load, NULL);
    port_overlay_set_hook(on_overlay);
    game_sdk_set_hooks(&hooks);
    game_sdk_set_scene_choosing(draw_switches_choose_begin, draw_switches_choose_end);
    game_sdk_set_idle_random(options->no_idle_random ? NULL : func_80036110);
    if (!options->play) {
        printf("dev-boot: the boot, %u frames%s\n", options->frames, options->frames == 0 ? " (no limit)" : "");
        fflush(stdout);
    }
    if (!options->window) {
        stay_on_one_core();
    }

    timespec_get(&start, TIME_UTC);
    if (!closed_in_splash) {
        game_sdk_run(func_80026888, func_80000F8C());
    }
    timespec_get(&end, TIME_UTC);
    game_saves_flush(); /* the writes of a frame that the run did not finish */

    game_sdk_set_idle_random(NULL);
    game_sdk_set_scene_choosing(NULL, NULL);
    game_sdk_set_hooks(NULL);
    game_sdk_set_plugged(ALL_CONTROLLERS);
    port_overlay_set_hook(NULL);
    res_log_watch(NULL, NULL);
    close_all();
    if (!g.failed && options->capture != NULL && frame_capture_last() > g.frames) {
        fail("the run ended before the last frame that was to be captured");
    }
    frame_capture_close();
    if (!g.failed && g.stopped && !restart_asked() && options->frames != 0) {
        printf("dev-boot: FAIL: the run ended after %u of the %u frames asked for\n", g.frames, options->frames);
        error_log_write("dev-boot failed: the run ended after %u of the %u frames asked for", g.frames,
                        options->frames);
        g.failed = 1;
    }
    close_error_log();
    const double seconds = (double)(end.tv_sec - start.tv_sec) + (double)(end.tv_nsec - start.tv_nsec) / 1e9;
    printf("dev-boot: %s: %u frames, %u resources loaded, in %.1f seconds\n", g.failed ? "FAILED" : "done", g.frames,
           g.loads, seconds);
    return g.failed ? 1 : 0;
}
