/* The developer boot: final-mutiny --dev-boot FRAMES starts the game as the N64 does, from its main loop, and
 * stops after FRAMES frames (src/dev/dev_boot.c). The player's game, final-mutiny with no developer option, is the same
 * run with options->play set. C only.
 * Adapted in part from Turnbuckle Dive's src/dev/dev_boot.h (MIT, Copyright (c) 2026 soulsdweeb212). */
#ifndef FM_DEV_BOOT_H
#define FM_DEV_BOOT_H

#include <stdint.h>

#include "rom.h"

/* What the command line can choose. All zeros except frames: a run without a window, controller 1 released. */
typedef struct {
    uint32_t frames;  /* stop after this many frames; 0: for as long as the game runs (in a window, until it is
                       * closed) */
    int window;       /* 1: in a window, at the N64's speed; 0: without one, at full speed */
    int full_speed;   /* 1: at full speed in the window too, for tests */
    int no_idle_random; /* 1: without the random number of each frame (game_sdk_set_idle_random), as Project64's
                         * recordings of the boot are made */
    const char *res_log;        /* write the resource log (src/res_log.h) to this file, or NULL */
    const char *record_pads;    /* write every read of the controllers to this pad file, or NULL */
    const char *replay_pads;    /* give the game the reads of this pad file instead, or NULL */
    const char *pad_script;     /* a pad script that presses the buttons, or NULL (frames counted from the boot) */
    const char *capture;        /* a folder for single frames (src/dev/frame_capture.h), or NULL */
    const char *capture_frames; /* which frames, such as "30,300-302" */
    const char *error_log;      /* the error log (src/error_log.h): this file; NULL for the default, DEV_BOOT_ERROR_LOG
                                 * in the capture folder, else in the current folder */
    uint32_t random_pads;       /* press random buttons on all four controllers, from this seed (src/dev/dev_pads.h),
                                 * Start too; 0: none */
    const char *seed_log;       /* write the game's seed at every frame to this file, or NULL */
    const char *hand_over;      /* write what the menus hand over at each match's start to this file
                                 * (src/dev/hand_over.h), or NULL */
    const char *sound_log;      /* write the game's calls to libmus and their answers to this file, each with its frame
                                 * (the lines of the notes' nm_sound.js: tools/sound_compare.py --game), or NULL */
    int has_menus_seed;         /* 1: the seed is set to menus_seed when overlay 3 (the menus) first loads */
    uint32_t menus_seed;        /* for comparisons with a recording from there on: the frames before the menus take
                                 * other times in Project64 (the logos and the intro run ahead there), and with them
                                 * the numbers drawn */
    const char *fault;          /* for the tests: at frame 100, "crash" crashes on purpose, as the developer match does,
                                 * and "fatal" stops the program with port_fatal; "save-write" stops it in the middle
                                 * of the first write of the save file (game_saves_plant_write_fault); "song-hold" lets
                                 * the game's song requests go on while the Sound Player holds the songs
                                 * (game_sdk_plant_song_hold_fault); "reset-no-restart" (src/main.c) makes a Reset
                                 * start nothing; "splash-ends-on-jakks" ends the splash's unseen frames at the JAKKS
                                 * logo; "heap-exact" leaves out the bytes that follow each block of the game's heap
                                 * (port_heap_set_follower); NULL: none */
    const char *save_file;      /* the save file (src/game_saves.c): this file; NULL for the default, DEV_BOOT_SAVE_FILE
                                 * in the program's folder in a window, and none in a run without a window or one whose
                                 * buttons come from a pad file, a pad script or --random-pads */
    int play;                   /* 1: the player's game rather than the developer boot: no progress lines, and the
                                 * error log is PLAY_ERROR_LOG in the program's folder, or none when it cannot be
                                 * written there */
    int no_splash;              /* 1: the original boot, whatever F1's Boot setting says (--no-splash) */
    int force_splash;           /* for the tests: the splash screen in a window even in a run that leaves it out (at
                                 * full speed, with logs or scripted buttons), whatever the Boot setting says */
    const char *splash_picture; /* for the tests: save the splash's frame SPLASH_PICTURE_FRAME to this PNG file */
    int logos_check;            /* for the tests: check that BOOT_LOGOS_END is the first frame with the Asmik Ace logo
                                 * fully shown (--logos-check) */
    const char *window_commands; /* for the tests: commands of the window's console, each run after its frame has been
                                  * drawn, as "FRAME COMMAND; FRAME COMMAND", such as "700 play_song 14; 900 stop_song";
                                  * a start that a Reset made (src/restart.h) runs none of them; NULL: none */
    uint32_t frame_rate;        /* for the tests: 60 pictures a second in the window whatever F1's Frame rate says,
                                 * also at full speed (MatchWindowOptions.forced_frame_rate); 0: the setting */
} DevBootOptions;

/* The first frame of the boot after the legal screen and the THQ and JAKKS logos: the Asmik Ace logo fully shown. The
 * splash screen takes the place of the frames before it, which the game still makes, unseen. The splash does not count
 * frames: it hands over when the game shows that logo whole (src/dev/dev_boot.c, opening_shows_asmik_ace), and this is
 * the frame at which the PC's timing of today reaches that. They are all one scene of overlay 2's opening (row 0 of
 * D_8013046C), whose four pictures cross-fade (func_801190D4_ovl2, case 2):
 *     frames   1-94  the legal screen
 *             95-126 the legal screen out, THQ in
 *            127-190 THQ
 *            191-222 THQ out, JAKKS in
 *            223-286 JAKKS
 *            287-318 JAKKS out, Asmik Ace in
 *            319-382 Asmik Ace, then from 394 the next scene, Asmik Ace into AKI
 * No sound plays before frame 574, where the intro's song starts. These are the PC's frames: the PC runs some 32
 * frames behind the N64 by then (an open timing gap), so a fix of that gap would move this. The splash would follow by
 * itself, and the test dev_boot_logos_end (--logos-check) fails, so that this number and its table are put right. */
#define BOOT_LOGOS_END 319

/* For the tests: the splash's frame that --splash-picture saves. The cube has turned about 225 degrees by then, with
 * two sides and the top in view, and "PRESS START" shows. */
#define SPLASH_PICTURE_FRAME 147

#define DEV_BOOT_ERROR_LOG "dev_boot_errors.log"
#define PLAY_ERROR_LOG "final-mutiny-errors.log"
#define DEV_BOOT_SAVE_FILE "final-mutiny.flash" /* the flash chip's 128 KiB in the N64's byte order */

/* Runs the game from its main loop (func_80026888) until it has drawn options->frames frames, or until it loads an
 * overlay that this program does not have (overlay 5, create-a-wrestler). Returns the program's exit code: 0 when it drew the frames asked for (or ran with frames 0 until it
 * stopped); 1 when it stopped before them or something failed, with the reason on a line that starts with "dev-boot:";
 * 77 when the window cannot open because there is no screen or no OpenGL, which CTest reports as a skipped test. */
int dev_boot_run(const Rom *rom, const DevBootOptions *options);

#endif
