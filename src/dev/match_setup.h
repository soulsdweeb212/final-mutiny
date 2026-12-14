/* What a match is: who wrestles, where and by which rules (src/dev/match_setup.c). The developer match
 * (src/dev/dev_match.c) writes it into the game's variables, as the menus do before a match. C only. */
#ifndef FM_MATCH_SETUP_H
#define FM_MATCH_SETUP_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

/* The settings that are plain numbers in the game's variables. match_setup.c has a table of them, in this order. */
typedef enum {
    MATCH_FLAGS,
    MATCH_RULES,
    MATCH_WRESTLERS,
    MATCH_COSTUMES,
    MATCH_CONTROLLERS,
    MATCH_LEVELS,
    MATCH_ARENA,
    MATCH_HOME,
    MATCH_SONG,
    MATCH_TIME_LIMIT,
    MATCH_COUNT_OUT,
    MATCH_PARTNER_TIME,
    MATCH_CATEGORY,
    MATCH_SECONDS,
    MATCH_TEAMS,
    MATCH_ATTITUDE_METER,
    MATCH_REPLAY,
    MATCH_CAMERA,
    MATCH_MUSIC_VOLUME,
    MATCH_LOCKED_ITEMS,
    MATCH_SETTINGS
} MatchSetting;

/* The game's lists of entrants have room for this many. */
#define MATCH_ENTRANTS 0x65

typedef struct {
    int32_t wrestler; /* his id */
    int32_t costume;
    int32_t level; /* how well the computer plays him */
} MatchEntrant;

typedef struct {
    char name[64];
    int32_t settings[MATCH_SETTINGS][4];
    /* The entrants of a match with more men than the four in the ring, in their order. None: the four are all. */
    MatchEntrant entrants[MATCH_ENTRANTS];
    uint32_t entrant_count;
    int32_t health; /* what every man starts with, body parts included; 0: full, as the menus have it */
    int has_seed;
    uint32_t seed; /* where the random numbers start */

    /* Not the game's, but the test's: */
    uint32_t frame_cap;    /* a match that is not over after this many frames has failed */
    uint32_t leave_after;  /* leave the match after this many frames, as the pause menu does; 0: play it to its end */
    uint32_t random_pads;  /* press random buttons on all four controllers, from this seed; 0: nobody plays */
    int random_start;      /* with random_pads: also press Start, which opens the pause menu */
} MatchSetup;

/* The default match: The Rock against Steve Austin, both played by the computer. */
void match_setup_default(MatchSetup *setup);

/* Reads the next match from a text file (docs/GAME_CODE.md describes it): one match a line, "NAME KEY=VALUE ...". What
 * a line does not name stays as it is in *setup. *line counts the file's lines. Returns 1 for a match, 0 at the end of
 * the file, and -1 for a line with a mistake, with the reason in why. */
int match_setup_read(FILE *file, MatchSetup *setup, unsigned *line, char *why, size_t size);

/* Says in why what is wrong with the match, and returns 0, or returns 1. The main program's variables must be filled
 * (game_vars_load_main). */
int match_setup_check(const MatchSetup *setup, char *why, size_t size);

/* Writes the match into the game's variables, all that the menus would leave there, so that nothing of an earlier match
 * stays. On the game's main thread, while the main loop runs neither a menu nor a match. */
void match_setup_write(const MatchSetup *setup);

#endif
