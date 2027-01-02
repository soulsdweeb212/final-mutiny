/* The names and entrance songs of the game's wrestlers (src/dev/roster.c), for the Sound Player and the other developer
 * windows. They come from the game's own data: nothing of it is in this repository. C and C++.
 *
 * It only reads: it changes nothing of the game, takes nothing from its heap and adds nothing to its resource log. Call
 * it only while the game stands still in a hook (src/game_sdk.h), as a window's drawing does: the game frees some of
 * what it reads when it goes on. */
#ifndef FM_ROSTER_H
#define FM_ROSTER_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The rows of the game's table of wrestlers (D_80047124). Rows 1 to 0x40 are the game's own wrestlers; the others are
 * for created ones. */
#define ROSTER_ROWS 0x66
#define ROSTER_FIRST_BUILT_IN 1
#define ROSTER_LAST_BUILT_IN 0x40
#define ROSTER_COSTUMES 4

/* The sizes of a costume record's three texts (func_8000B780), each with its terminating 0. */
#define ROSTER_NAME_SIZE 0x15
#define ROSTER_SHORT_NAME_SIZE 0xB
#define ROSTER_TITLE_SIZE 0x11

/* A wrestler's entrance song is song ROSTER_FIRST_ENTRANCE_SONG + his entrance number, 0 to 57 (func_8000AAF4). */
#define ROSTER_FIRST_ENTRANCE_SONG 0x16
#define ROSTER_ENTRANCES 58
#define ROSTER_NO_SONG (-1)

/* The resources with the wrestlers' texts and with create-a-wrestler's list of entrance songs. */
#define ROSTER_NAMES_RESOURCE 2
#define ROSTER_THEMES_RESOURCE 0x4A53

/* Where a wrestler was found. */
typedef enum RosterSource {
    ROSTER_FROM_NOWHERE,
    ROSTER_FROM_ROM,           /* a built-in wrestler as the ROM has him: the same on every screen */
    ROSTER_FROM_COSTUME_TABLE, /* the table that the menus keep: as the save has him, created or edited */
    ROSTER_FROM_ENTRANT        /* the record of a match's entrant */
} RosterSource;

typedef struct RosterWrestler {
    int32_t wrestler_id;
    int32_t costume;
    /* Printable ASCII; any other byte is a '?'. Empty when the game has none. */
    char name[ROSTER_NAME_SIZE];
    char short_name[ROSTER_SHORT_NAME_SIZE];
    char title[ROSTER_TITLE_SIZE]; /* empty from ROSTER_FROM_ENTRANT, which has none */
    int32_t entrance_song;         /* a song number of the game, or ROSTER_NO_SONG */
    RosterSource source;
} RosterWrestler;

/* Whether the names can be read: 0 until the game has opened its resource tables, so ask again later. The functions
 * below ask it themselves. */
int roster_ready(void);

/* The wrestler with this id in this costume (0 to 3; -1, a costume not known, is taken as 0): several ids are another
 * person in another costume. He has the names and the song that the game has for him now, so the edited ones when the
 * player has changed them in the game's editor; a built-in wrestler whom the game has loaded nowhere has the ROM's.
 * Returns 1, or 0 when nothing names him; out then has empty texts and ROSTER_FROM_NOWHERE. */
int roster_wrestler(int32_t wrestler_id, int32_t costume, RosterWrestler *out);

/* The built-in wrestler of a row, ROSTER_FIRST_BUILT_IN to ROSTER_LAST_BUILT_IN, in a costume, 0 to 3, as the ROM has
 * him. Returns as roster_wrestler does. */
int roster_built_in(int row, int costume, RosterWrestler *out);

/* The name that the port's windows show: the game's short one, or the long one when there is no short one. */
static inline const char *roster_shown_name(const RosterWrestler *wrestler) {
    if (wrestler->short_name[0] != '\0') {
        return wrestler->short_name;
    }
    return wrestler->name;
}

/* The name that create-a-wrestler's list gives an entrance song, or NULL for a song that it does not offer. */
const char *roster_theme_name(int32_t song);

#ifdef __cplusplus
}
#endif

#endif
