/* What the Match Inspector (src/dev/match_inspector.h) shows of the game: the four men and the match, as plain values.
 * The window's code (fm_window) is built without the game's code, so it never reads the game itself: the programs that
 * have the game give it a reader (MatchWindowOptions.read_men, src/dev/man_records.h). C and C++. */
#ifndef FM_INSPECTOR_DATA_H
#define FM_INSPECTOR_DATA_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define INSPECTOR_MEN 4
#define INSPECTOR_BODY_VALUES 5
#define INSPECTOR_NO_MAN (-1) /* InspectorMan.wrestler_id of a place without a man */

/* InspectorMan.role */
#define INSPECTOR_ROLE_MANAGER 0x02 /* a manager or a run-in */
#define INSPECTOR_ROLE_REFEREE 0x04
#define INSPECTOR_ROLE_COMPUTER 0x08
#define INSPECTOR_ROLE_IN_MATCH 0x10
#define INSPECTOR_ROLE_OTHER_TEAM 0x20

/* InspectorMan.place */
#define INSPECTOR_PLACE_RING 0x01
#define INSPECTOR_PLACE_APRON 0x02

/* The areas of InspectorMatch.area from this one on are backstage; the ones before are rings. */
#define INSPECTOR_FIRST_BACKSTAGE_AREA 10

/* One man, from his record (src/dev/man_record.h says where each value comes from). */
typedef struct {
    int16_t wrestler_id;    /* INSPECTOR_NO_MAN for an empty place */
    int16_t number;         /* 0 to 3 */
    uint8_t role;           /* INSPECTOR_ROLE_* bits */
    int32_t state;
    const char *state_name; /* NULL for a state that is not identified */
    int32_t step;
    int16_t anim_id;
    int16_t anim_frame;
    int16_t anim_frames_left;
    float x;
    float y;
    float z;
    int32_t angle;          /* 0x1000 a full turn */
    int16_t health;
    int16_t health_max;
    int16_t spirit;
    int special_on;         /* 1: the SPECIAL is on, and special is its amount */
    int16_t special;
    uint16_t place;         /* INSPECTOR_PLACE_* bits */
    int32_t opponent;
    int32_t partner;
    int32_t held_by;        /* (inferred) */
    int32_t second_attacker; /* (inferred) */
    float distance;         /* to the opponent */
    float body[INSPECTOR_BODY_VALUES];
} InspectorMan;

/* The match around them. */
typedef struct {
    int in_match;           /* 0 outside a match: only game_frame is filled */
    uint32_t game_frame;    /* the game's frames since the program started */
    uint32_t match_frame;   /* the match's own frame count */
    int32_t phase;
    const char *phase_name;
    uint32_t seed;          /* of the game's random numbers */
    int16_t men;            /* how many men the match has */
    uint32_t match_flags;   /* the kind of match (src/dev/match_setup.c) */
    int32_t area;           /* a ring before INSPECTOR_FIRST_BACKSTAGE_AREA, else a backstage area */
    int16_t pause_menu;     /* not 0: the game's pause menu is open */
    int16_t paused_by;      /* the controller, from 1, that opened it */
} InspectorMatch;

/* Fills men and match. Returns 1 in a match, else 0. */
typedef int (*InspectorReadMen)(InspectorMan men[INSPECTOR_MEN], InspectorMatch *match);

#ifdef __cplusplus
}
#endif

#endif
