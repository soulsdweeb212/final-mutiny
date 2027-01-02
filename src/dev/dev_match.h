/* The developer match: whole matches of the game's own code, started without its menus (src/dev/dev_match.c).
 * C only. */
#ifndef FM_DEV_MATCH_H
#define FM_DEV_MATCH_H

#include <stdint.h>

#include "rom.h"

/* What the command line can choose. All zeros: one default match. */
typedef struct {
    const char *match_file; /* a file of matches (docs/GAME_CODE.md) to play instead of the default one, or NULL */
    uint32_t matches;       /* how many matches; 0: all of the file, or one. Without a file each of them is the
                             * default match from the first one's seed, and gets the same pads */
    int has_seed;
    uint32_t seed;        /* where the random numbers start in the first match */
    uint32_t random_pads; /* press random buttons, from this seed, in every match that does not say it itself */
    uint32_t frame_cap;   /* instead of each match's own; 0: none given */
    int no_idle_random;   /* 1: without the random number of each frame (game_sdk_set_idle_random) */
    const char *match_log; /* write the match log to this file, or NULL */
    const char *men_log;   /* write the men's log (src/dev/men_log.h) to this file, or NULL */
    const char *draw_log;  /* for the tests: write the draw log (src/dev/draw_log.h) to this file, or NULL */
    const char *res_log;   /* write the resource log (src/res_log.h) to this file, or NULL */
    int window;            /* 1: play them in a window, at the N64's speed; 0: without one, at full speed */
    int full_speed;        /* 1: at full speed in the window too, for tests */
    uint32_t stop_after;   /* end the run after this many frames of the first match; 0: play all of it */
    const char *capture;        /* a folder for single frames of the first match (src/dev/frame_capture.h), or NULL */
    const char *capture_frames; /* which frames, such as "30,300-302" */
    /* The players (src/dev/dev_pads.h says where their controllers come from): places 1 to players are played on
     * controllers 1 to players, the others by the computer. main makes it 1 with a window, 0 without. */
    uint32_t players;
    const char *record_pads; /* write every read of the controllers to this pad file, or NULL */
    const char *replay_pads; /* give the game the reads of this pad file instead, or NULL */
    const char *pad_script;  /* a pad script that presses the buttons, or NULL */
    uint32_t pad_bot;        /* the pad bot plays the players' controllers, from this seed; 0: no bot */
    /* The draw switches (src/draw_switches.h): */
    uint32_t hide_groups;  /* bit n hides draw group n from the picture */
    int hide_hud;          /* 1: hides the HUD from the picture, but not the pause menu or the fades */
    uint32_t hold;         /* for the tests: hold the window for so many milliseconds at frame HOLD_FRAME */
    const char *fault;     /* for the tests: make this mistake on purpose (kFaults in dev_match.c), or NULL */
    /* for the tests: run this command of the window's console when the window opens, such as the Match Inspector's
     * "slowmo 2" (match_window_command), or NULL; a start that a Reset made (src/restart.h) leaves it out */
    const char *window_command;
    /* for the tests: 60 draws a picture between every two of the game's frames in the window, also at full speed,
     * whatever F1's Frame rate setting says (MatchWindowOptions.forced_frame_rate); 0: the setting */
    uint32_t frame_rate;
} DevMatchOptions;

/* Plays the matches and checks them. Returns the program's exit code: 0 when every check passed, else 1; each reason
 * is on a line of its own that starts with "dev-match: FAIL". 77 when the window cannot open because there is no screen
 * or no OpenGL for it, which CTest reports as a skipped test. */
int dev_match_run(const Rom *rom, const DevMatchOptions *options);

#endif
