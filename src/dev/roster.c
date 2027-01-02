/* The names and entrance songs of the game's wrestlers (src/dev/roster.h).
 *
 * The game keeps them in three places. roster_wrestler looks at them in this order, as the game's own func_8000A830
 * does with the first two:
 * - the costume table, which the menus keep on the game's heap: every wrestler's records as the save has them, the
 *   created and the edited ones' too (func_8000B4B8 says where a record is). The menus fill rows 1 to 0x53 from the ROM
 *   (func_8000B9B0) and then from the save (func_800E347C_ovl1) before their first picture. Until then the table's names
 *   are empty on the PC, whose heap hands out cleared blocks (src/game_heap.c);
 * - the entrants' records, which the menus copy from it for a match (func_8000BAD8) and which are there when the costume
 *   table is not;
 * - the ROM, for the built-in wrestlers: each row of D_80047124 has a record for each of the wrestler's costumes, with
 *   the number of his entrance song and the number of his texts in resource 2. roster_built_in reads only this. */
#include "dev/roster.h"

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "resources.h"

/* ---- The game's functions and variables ---- */

/* The row of a wrestler's id in D_80047124; 0 when it is none. It changes nothing. */
int32_t func_8000AE78(int32_t id);

/* A costume's record in the ROM's data (func_8000B834 reads it). */
typedef struct {
    uint16_t wrestler_id;
    uint16_t field02;
    uint8_t entrance;
    uint8_t field05;
    uint8_t field06;
    uint8_t field07;
    uint16_t field08;
    uint16_t field0A;
    uint16_t field0C;
    uint16_t looks_row;
    uint16_t names_index;
    uint16_t field12;
} RosterCostumeSource;

_Static_assert(sizeof(RosterCostumeSource) == 0x14, "a costume's record has 0x14 bytes");
_Static_assert(offsetof(RosterCostumeSource, entrance) == 0x04, "func_8000B834 reads the entrance at +4");
_Static_assert(offsetof(RosterCostumeSource, looks_row) == 0x0E, "func_8000B834 reads the looks at +0xE");
_Static_assert(offsetof(RosterCostumeSource, names_index) == 0x10, "func_8000B834 reads the texts at +0x10");

typedef struct {
    const RosterCostumeSource *costume[ROSTER_COSTUMES];
} RosterRow;

_Static_assert(sizeof(RosterRow) == ROSTER_COSTUMES * sizeof(void *), "a row of D_80047124 is four addresses");

extern RosterRow D_80047124[ROSTER_ROWS];

/* The costume table: the rows up to LAST_MENU_ROW, and the ones that create-a-wrestler works on. NULL while the
 * game does not have them. */
extern uint8_t *D_80047E90;
extern uint8_t *D_80047E98;
#define LAST_MENU_ROW 0x53 /* D_80047E90 has 0x6660 bytes, rows 0 to 0x53 (func_8000B280) */
#define FIRST_EDITOR_ROW 0x54

/* A record of the costume table. */
#define COSTUME_RECORD_SIZE 0x4E
#define COSTUME_RECORD_NAME 0x00
#define COSTUME_RECORD_SHORT_NAME 0x15
#define COSTUME_RECORD_TITLE 0x20
#define COSTUME_RECORD_ENTRANCE 0x4B

/* The entrants: their records, wrestler ids and costumes, in the same order. */
extern uint8_t D_80097FE0[];
extern uint16_t D_800BD4D0[];
extern uint8_t D_800A9358[];
#define ENTRANTS 0x65
#define ENTRANT_RECORD_SIZE 0x114
#define ENTRANT_SONG 0x00
#define ENTRANT_NAME 0xDC
#define ENTRANT_SHORT_NAME 0xF1

/* ---- The resources ---- */

/* Resource 2 starts with this many 16-bit offsets of texts, from its own start; 0 is no text (src/res_convert.c). */
#define TEXT_OFFSETS 0x200

/* The longest name of an entrance song that is kept, with its terminating 0. */
#define THEME_NAME_SIZE 0x20

static struct {
    uint8_t *names; /* resource 2 */
    uint32_t names_size;
    int has_theme[ROSTER_ENTRANCES];
    char theme[ROSTER_ENTRANCES][THEME_NAME_SIZE];
} g_roster;

/* Copies a text of the game's, which ends at its first 0 or after from_size bytes, into to. */
static void copy_text(char *to, size_t to_size, const uint8_t *from, size_t from_size) {
    size_t length = 0;

    while (length < from_size && length < to_size - 1 && from[length] != 0) {
        const uint8_t letter = from[length];
        const int printable = letter >= 0x20 && letter <= 0x7E;

        to[length] = printable ? (char)letter : '?';
        length++;
    }
    to[length] = '\0';
}

/* Resource 0x4A53: the number of songs, then for each its entrance number, one byte, and its name with a 0 at its end
 * (func_8011B760_ovl5). */
static void read_themes(const uint8_t *bytes, uint32_t size) {
    const uint32_t count = bytes[0];
    uint32_t at = 1;
    uint32_t i;

    for (i = 0; i < count && at < size; i++) {
        const uint8_t entrance = bytes[at];
        const uint8_t *name = bytes + at + 1;
        const size_t left = size - at - 1;
        size_t length = 0;

        while (length < left && name[length] != 0) {
            length++;
        }
        if (entrance < ROSTER_ENTRANCES) {
            g_roster.has_theme[entrance] = 1;
            copy_text(g_roster.theme[entrance], THEME_NAME_SIZE, name, length);
        }
        at += 1 + (uint32_t)length + 1;
    }
}

int roster_ready(void) {
    uint8_t *names;
    uint8_t *themes;
    uint32_t names_size;
    uint32_t themes_size;

    if (g_roster.names != NULL) {
        return 1;
    }
    names = res_copy(ROSTER_NAMES_RESOURCE, &names_size);
    themes = res_copy(ROSTER_THEMES_RESOURCE, &themes_size);
    if (names == NULL || themes == NULL) {
        free(names);
        free(themes);
        return 0;
    }
    read_themes(themes, themes_size);
    free(themes);
    g_roster.names = names;
    g_roster.names_size = names_size;
    return 1;
}

const char *roster_theme_name(int32_t song) {
    const int32_t entrance = song - ROSTER_FIRST_ENTRANCE_SONG;

    if (!roster_ready() || entrance < 0 || entrance >= ROSTER_ENTRANCES) {
        return NULL;
    }
    return g_roster.has_theme[entrance] ? g_roster.theme[entrance] : NULL;
}

/* Text number `number` of resource 2. */
static void copy_resource_text(char *to, size_t to_size, uint32_t number) {
    uint16_t offset = 0;

    to[0] = '\0';
    if (number < TEXT_OFFSETS) {
        memcpy(&offset, g_roster.names + number * sizeof(offset), sizeof(offset));
    }
    if (offset == 0 || offset >= g_roster.names_size) {
        return;
    }
    copy_text(to, to_size, g_roster.names + offset, g_roster.names_size - offset);
}

/* ---- The wrestlers ---- */

static int32_t entrance_song(int32_t entrance) {
    if (entrance < 0 || entrance >= ROSTER_ENTRANCES) {
        return ROSTER_NO_SONG;
    }
    return ROSTER_FIRST_ENTRANCE_SONG + entrance;
}

static void name_nobody(RosterWrestler *out, int32_t wrestler_id, int32_t costume) {
    memset(out, 0, sizeof(*out));
    out->wrestler_id = wrestler_id;
    out->costume = costume;
    out->entrance_song = ROSTER_NO_SONG;
    out->source = ROSTER_FROM_NOWHERE;
}

/* The record of a row and a costume in the ROM's data, or NULL. */
static const RosterCostumeSource *costume_source(int32_t row, int32_t costume) {
    if (row < 0 || row >= ROSTER_ROWS || costume < 0 || costume >= ROSTER_COSTUMES) {
        return NULL;
    }
    return D_80047124[row].costume[costume];
}

/* The row of a wrestler's id, or 0 for none. func_8000AE78 works some rows out from the id alone, without a limit, so
 * the row's own id must agree. */
static int32_t row_of(int32_t wrestler_id) {
    const int32_t row = func_8000AE78(wrestler_id);
    const RosterCostumeSource *source = costume_source(row, 0);

    if (source == NULL || source->wrestler_id != wrestler_id) {
        return 0;
    }
    return row;
}

int roster_built_in(int row, int costume, RosterWrestler *out) {
    const RosterCostumeSource *source = costume_source(row, costume);

    name_nobody(out, 0, costume);
    if (row < ROSTER_FIRST_BUILT_IN || row > ROSTER_LAST_BUILT_IN || source == NULL || !roster_ready()) {
        return 0;
    }
    out->wrestler_id = source->wrestler_id;
    copy_resource_text(out->name, sizeof(out->name), source->names_index);
    copy_resource_text(out->short_name, sizeof(out->short_name), source->names_index + 1u);
    copy_resource_text(out->title, sizeof(out->title), source->names_index + 2u);
    out->entrance_song = entrance_song(source->entrance);
    out->source = ROSTER_FROM_ROM;
    return 1;
}

/* The costume table's record of a row and a costume, or NULL. func_8000B4B8 finds it the same way, but answers with a
 * spare record when there is none, and looks for row 0x54 behind the end of D_80047E90. */
static const uint8_t *costume_record(int32_t row, int32_t costume) {
    const uint8_t *table = D_80047E90;
    int32_t first_row = 0;

    if (row < 1 || row >= ROSTER_ROWS) {
        return NULL;
    }
    if (row > LAST_MENU_ROW) {
        table = D_80047E98;
        first_row = FIRST_EDITOR_ROW;
    }
    if (table == NULL) {
        return NULL;
    }
    return table + ((row - first_row) * ROSTER_COSTUMES + costume) * COSTUME_RECORD_SIZE;
}

/* The next two return 0 when the record has neither a name nor a short one. */

static int read_costume_table(int32_t row, RosterWrestler *out) {
    const uint8_t *record = costume_record(row, out->costume);

    if (record == NULL || (record[COSTUME_RECORD_NAME] == 0 && record[COSTUME_RECORD_SHORT_NAME] == 0)) {
        return 0;
    }
    copy_text(out->name, sizeof(out->name), record + COSTUME_RECORD_NAME, ROSTER_NAME_SIZE);
    copy_text(out->short_name, sizeof(out->short_name), record + COSTUME_RECORD_SHORT_NAME, ROSTER_SHORT_NAME_SIZE);
    copy_text(out->title, sizeof(out->title), record + COSTUME_RECORD_TITLE, ROSTER_TITLE_SIZE);
    out->entrance_song = entrance_song(record[COSTUME_RECORD_ENTRANCE]);
    out->source = ROSTER_FROM_COSTUME_TABLE;
    return 1;
}

/* A search of its own: the game's func_8000A690 answers 0, the first entrant, for a wrestler who is none. */
static int read_entrant(RosterWrestler *out) {
    const uint8_t *record;
    int i = 0;

    while (i < ENTRANTS && (D_800BD4D0[i] != out->wrestler_id || D_800A9358[i] != out->costume)) {
        i++;
    }
    if (i == ENTRANTS) {
        return 0;
    }
    record = D_80097FE0 + i * ENTRANT_RECORD_SIZE;
    if (record[ENTRANT_NAME] == 0 && record[ENTRANT_SHORT_NAME] == 0) {
        return 0;
    }
    copy_text(out->name, sizeof(out->name), record + ENTRANT_NAME, ROSTER_NAME_SIZE);
    copy_text(out->short_name, sizeof(out->short_name), record + ENTRANT_SHORT_NAME, ROSTER_SHORT_NAME_SIZE);
    out->entrance_song = entrance_song(record[ENTRANT_SONG] - ROSTER_FIRST_ENTRANCE_SONG);
    out->source = ROSTER_FROM_ENTRANT;
    return 1;
}

int roster_wrestler(int32_t wrestler_id, int32_t costume, RosterWrestler *out) {
    const int32_t known_costume = costume == -1 ? 0 : costume;
    int32_t row;

    name_nobody(out, wrestler_id, known_costume);
    if (!roster_ready() || known_costume < 0 || known_costume >= ROSTER_COSTUMES) {
        return 0;
    }
    row = row_of(wrestler_id);
    if (row == 0) {
        return 0;
    }
    if (read_costume_table(row, out) || read_entrant(out)) {
        return 1;
    }
    if (row > ROSTER_LAST_BUILT_IN) {
        return 0;
    }
    return roster_built_in(row, known_costume, out);
}
