/* What the Match Inspector (src/dev/match_inspector.h) and the Player Console (src/dev/player_console.h) show of the
 * game: the four men and the match, as plain values, and what happens to the men.
 * The window's code (fm_window) is built without the game's code, so it never reads the game itself: the programs that
 * have the game give it a reader (MatchWindowOptions.read_men and .players, src/dev/man_records.h), and the draw switches
 * (MatchWindowOptions.draw_switches, src/draw_switches.h). C and C++. */
#ifndef FM_INSPECTOR_DATA_H
#define FM_INSPECTOR_DATA_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define INSPECTOR_MEN 4
#define INSPECTOR_BODY_VALUES 5
#define INSPECTOR_NO_MAN (-1) /* InspectorMan.wrestler_id of a place without a man */
#define INSPECTOR_NO_COSTUME (-1) /* InspectorMan.costume while it is not known */
#define INSPECTOR_NAME_SIZE 0x15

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
    int16_t costume;        /* 0 to 3, or INSPECTOR_NO_COSTUME */
    /* The game's short name for him, or the long one when he has no short one; "" when nothing names him. */
    char name[INSPECTOR_NAME_SIZE];
    int16_t number;         /* 0 to 3 */
    uint8_t role;           /* INSPECTOR_ROLE_* bits */
    int32_t state;
    const char *state_name; /* NULL for a state that is not identified */
    int32_t step;
    int16_t anim_id;
    int16_t anim_frame;
    int16_t anim_frames_left;
    uint8_t anim_length;    /* the animation's frames */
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
    const void *record;     /* his record in the PC's memory, for a debugger; never read through this */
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

/* What can happen to a man, for the Player Console's log. */
typedef enum InspectorEventKind {
    INSPECTOR_EVENT_ANIM,           /* the game started an animation on him (func_8012F848) */
    INSPECTOR_EVENT_ANIM_DIRECT,    /* his animation is another one at a frame's end, without such a start */
    INSPECTOR_EVENT_ANIM_ELSEWHERE, /* a start with his number, on a record that is not his */
    INSPECTOR_EVENT_PLACE           /* he came into the ring or onto the apron, or left them */
} InspectorEventKind;

/* InspectorEvent.previous of an animation that the game starts again while it is the man's already, or of one before
 * which none was known. */
#define INSPECTOR_ANIM_RESTARTED (-1)

typedef struct {
    uint32_t match_frame;   /* InspectorMatch.match_frame when it happened */
    InspectorEventKind kind;
    int slot;               /* the man's number, 0 to 3 */
    int16_t wrestler_id;    /* INSPECTOR_NO_MAN for INSPECTOR_EVENT_ANIM_ELSEWHERE, as his place is 0 then */
    int32_t value;          /* the new animation, or the new INSPECTOR_PLACE_RING and _APRON bits */
    int32_t previous;       /* the one before */
    int32_t blend;          /* of an animation's start: how the game blends it in (inferred) */
    float x;
    float y;
    float z;
} InspectorEvent;

/* The Player Console's way to what happens to the men. */
typedef struct {
    /* Starts listening to the game. */
    void (*listen)(void);
    /* Call it once at each frame's end, while the game stands still: notes what no one tells of, the changes of a
     * man's place and of an animation that the game did not start with its own function. */
    void (*frame)(void);
    /* Moves the events since the last call, at most most of them, into events, the oldest first, and returns how many.
     * *lost is how many were lost before them, because more came than are kept. */
    size_t (*take)(InspectorEvent *events, size_t most, uint32_t *lost);
} InspectorPlayers;

/* One chain of the scene, for the Match Inspector's table of the order in which the game draws them. */
typedef struct {
    uint8_t group;      /* its draw group */
    int hidden_by_game; /* the game itself does not draw it */
    int switched_off;   /* a draw switch hides it */
    int flat;           /* it is placed straight in the picture, without perspective */
    int mesh;           /* 1: a mesh, 0: a display list */
    float depth;        /* what the game sorts by */
    float z;            /* its centre's distance in front of the camera */
} InspectorDrawBlock;

/* The window's way to the draw switches. */
typedef struct {
    void (*set_groups)(uint32_t groups); /* bit n hides draw group n */
    uint32_t (*groups)(void);
    /* "Hide the HUD", of the Match Inspector and of F1's Enhancements menu; either of them hides it. */
    void (*set_hud_inspector)(int hide);
    int (*hud_inspector)(void);
    void (*set_hud_setting)(int hide);
    int (*hud_elsewhere)(void); /* 1: something other than the inspector hides the HUD */
    /* Fills blocks with at most most of the scene's chains, the farthest first; returns how many the scene has. */
    size_t (*read_blocks)(InspectorDrawBlock *blocks, size_t most);
} InspectorDrawSwitches;

#ifdef __cplusplus
}
#endif

#endif
