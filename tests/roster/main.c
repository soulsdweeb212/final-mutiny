/* roster: the names and entrance songs of the game's wrestlers (src/dev/roster.c) and the quiet copy of a resource that
 * they come from (res_copy in src/resources.c), on the user's ROM. It checks:
 *
 * - copy: res_copy gives nothing before the resource tables are open. Then it gives the bytes that the game's loader
 *   gives (res_load), and leaves the count of loaded resources, the resource log and the game's heap as they were; so
 *   does reading the names;
 * - wrestlers: the 64 built-in rows have a name in each of their 4 costumes; the other rows have none in the ROM;
 * - themes: 50 entrance songs have a name, and the 8 that create-a-wrestler does not offer have none;
 * - checksums of all the names and of who enters to which song, against the ones that a separate reader, written in
 *   Python from the format, gave (this file holds none of the game's texts);
 * - lookups: a built-in wrestler comes from the ROM while the game has him nowhere else; a costume that is not known is
 *   taken as the first; a created one is nobody until the costume table or a match's entrants have him, and then has the
 *   name planted there; an id that the game does not have, or one past the end of its table, is nobody;
 * - renamed: a built-in wrestler has the name that the costume table has for him, or else a match's entrant; an empty
 *   record there, as in a table that the game has not filled yet, leaves him the ROM's;
 * - the shown name is the short one, or the long one when there is no short one;
 * - texts: a text's number or place outside the resource gives an empty text, a full field ends where it must, and a
 *   byte that is no printable ASCII is a '?'.
 *
 * Usage: roster [shifted | entrant-zero | rom-first]. They are the test's controls:
 *   shifted       each record's number of its texts is taken two bytes too early: "FAIL: the names' checksum"
 *   entrant-zero  a wrestler is looked up among the entrants as the game's func_8000A690 does, which answers the first
 *                 entrant for one who is none: "FAIL: a wrestler who is not an entrant took entrant 0's name"
 *   rom-first     a built-in wrestler is read from the ROM alone: "FAIL: a renamed wrestler has his new name"
 * Exit code: 0 passed, 1 failed, 2 wrong arguments, 77 skipped (no ROM). */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "dev/roster.h"
#include "game.h"
#include "res_log.h"
#include "resources.h"
#include "rom.h"

#define EXIT_SKIP 77

/* FNV-1a, 64 bits, of what the test reads. */
#define NAMES_CHECKSUM 0x83B751D2B698D0ABu
#define THEMES_CHECKSUM 0x717C51AE3A65734Cu
#define SONGS_CHECKSUM 0x22A99646059D51C1u

#define FNV_START 0xCBF29CE484222325u
#define FNV_PRIME 0x100000001B3u

/* ---- The game's variables and function that the test plants values in or compares with ---- */

/* The fields of a costume's record in the ROM's data that the test changes, as 16-bit numbers. */
#define SOURCE_LOOKS 7  /* +0xE */
#define SOURCE_NAMES 8  /* +0x10 */
extern uint16_t *D_80047124[ROSTER_ROWS][ROSTER_COSTUMES];

extern uint8_t *D_80047E90; /* the costume table */
#define COSTUME_TABLE_SIZE 0x6660
#define COSTUME_RECORD_SIZE 0x4E
extern uint8_t *D_80047E98; /* create-a-wrestler's */
#define EDITOR_TABLE_SIZE 0x15F0
#define FIRST_EDITOR_ROW 0x54

extern uint8_t D_80097FE0[]; /* the entrants' records, wrestler ids and costumes */
extern uint16_t D_800BD4D0[];
extern uint8_t D_800A9358[];
#define ENTRANTS 0x65
#define ENTRANT_RECORD_SIZE 0x114
#define ENTRANT_NAME 0xDC
#define ENTRANT_SHORT_NAME 0xF1
#define NO_ENTRANT 0xFFFF
#define NO_COSTUME 0xFF

/* The entrant with a wrestler id and a costume; 0 when there is none, as for the first. */
int32_t func_8000A690(int32_t id, int32_t costume);

/* Ids: a built-in wrestler's row 1, a created one of the menus' table (row 0x42) and one that create-a-wrestler works
 * on (row 0x56), and ids that are no wrestler's. */
#define FIRST_ROW_ID 0x0001
#define MENU_CREATED_ID 0x0A02
#define MENU_CREATED_ROW 0x42
#define EDITOR_CREATED_ID 0x0B03
#define EDITOR_CREATED_ROW 0x56
#define UNKNOWN_ID 0x0777
#define PAST_THE_TABLE_ID 0x0BFF
#define ROW_BEFORE_THE_CREATED_ID 0x0B00

static int g_failed;
static const char *g_control = "";

static int is_control(const char *name) {
    return strcmp(g_control, name) == 0;
}

static void check(int ok, const char *what) {
    if (!ok) {
        printf("FAIL: %s\n", what);
        g_failed = 1;
    }
}

/* ---- Checksums ---- */

static uint64_t fnv_bytes(uint64_t sum, const void *bytes, size_t size) {
    const uint8_t *at = bytes;
    size_t i;

    for (i = 0; i < size; i++) {
        sum = (sum ^ at[i]) * FNV_PRIME;
    }
    return sum;
}

/* A text with its terminating 0, so that "AB", "C" and "A", "BC" differ. */
static uint64_t fnv_text(uint64_t sum, const char *text) {
    return fnv_bytes(sum, text, strlen(text) + 1);
}

static void check_checksum(uint64_t sum, uint64_t expected, const char *what) {
    if (sum != expected) {
        printf("FAIL: %s checksum is %016llx, expected %016llx\n", what, (unsigned long long)sum,
               (unsigned long long)expected);
        g_failed = 1;
    }
}

/* ---- The quiet copy ---- */

static int g_logged;

static void count_logged(void *user, uint32_t frame, uint32_t id) {
    (void)user;
    (void)frame;
    (void)id;
    g_logged++;
}

/* What a load with the game's loader changes. */
typedef struct {
    uint32_t loaded;
    int logged;
    int32_t heap_blocks;
} LoaderState;

static LoaderState loader_state(void) {
    LoaderState state;

    state.loaded = port_res_loaded_count();
    state.logged = g_logged;
    state.heap_blocks = D_800A945C;
    return state;
}

static int same_state(const LoaderState *a, const LoaderState *b) {
    return a->loaded == b->loaded && a->logged == b->logged && a->heap_blocks == b->heap_blocks;
}

static void check_copy(uint32_t id) {
    const LoaderState before = loader_state();
    uint32_t size = 0;
    uint8_t *copy = res_copy(id, &size);
    const LoaderState after = loader_state();
    GameResDesc desc;
    uint8_t *loaded;

    check(same_state(&before, &after), "res_copy leaves the loaded count, the resource log and the heap as they were");
    loaded = res_load(id, &desc);
    check(g_logged == after.logged + 1, "the test sees what the game's loader logs");
    if (copy == NULL || size != (uint32_t)desc.size) {
        check(0, "res_copy gives the whole resource");
    } else {
        printf("copy: resource 0x%04X, %u bytes\n", (unsigned)id, (unsigned)size);
        check(memcmp(copy, loaded, size) == 0, "res_copy gives the bytes that the game's loader gives");
    }
    free(copy);
    free(loaded);
}

/* ---- The built-in wrestlers and the themes ---- */

/* The control: the records' numbers of their texts are the ones two bytes before them. */
static void plant_shifted_names(void) {
    int row;
    int costume;

    for (row = ROSTER_FIRST_BUILT_IN; row <= ROSTER_LAST_BUILT_IN; row++) {
        for (costume = 0; costume < ROSTER_COSTUMES; costume++) {
            uint16_t *source = D_80047124[row][costume];

            source[SOURCE_NAMES] = source[SOURCE_LOOKS];
        }
    }
}

static void check_built_in(void) {
    uint64_t names = FNV_START;
    uint64_t songs = FNV_START;
    int nameless = 0;
    int without_short_name = 0;
    int songless = 0;
    int row;
    int costume;

    for (row = ROSTER_FIRST_BUILT_IN; row <= ROSTER_LAST_BUILT_IN; row++) {
        for (costume = 0; costume < ROSTER_COSTUMES; costume++) {
            RosterWrestler wrestler;
            uint8_t entrance[3];

            check(roster_built_in(row, costume, &wrestler), "every built-in row is a wrestler");
            nameless += wrestler.name[0] == '\0';
            without_short_name += wrestler.short_name[0] == '\0';
            songless += wrestler.entrance_song == ROSTER_NO_SONG;
            names = fnv_text(names, wrestler.name);
            names = fnv_text(names, wrestler.short_name);
            names = fnv_text(names, wrestler.title);
            entrance[0] = (uint8_t)row;
            entrance[1] = (uint8_t)costume;
            entrance[2] = (uint8_t)wrestler.entrance_song;
            songs = fnv_bytes(songs, entrance, sizeof(entrance));
        }
    }
    printf("wrestlers: %d rows, %d costumes without a name, %d without a short one\n", ROSTER_LAST_BUILT_IN, nameless,
           without_short_name);
    check(nameless == 0, "every built-in wrestler has a name in every costume");
    check(songless == 0, "every built-in wrestler has an entrance song in every costume");
    check_checksum(names, NAMES_CHECKSUM, "the names'");
    check_checksum(songs, SONGS_CHECKSUM, "the entrance songs'");
}

/* The rows of the created wrestlers have no name in the ROM, and roster_built_in does not take them. */
static void check_other_rows(void) {
    int row;

    for (row = ROSTER_LAST_BUILT_IN + 1; row < ROSTER_ROWS; row++) {
        const int32_t id = D_80047124[row][0][0];
        RosterWrestler wrestler;

        check(!roster_built_in(row, 0, &wrestler), "a created wrestler's row is not a built-in one");
        check(!roster_wrestler(id, 0, &wrestler) && wrestler.source == ROSTER_FROM_NOWHERE && wrestler.name[0] == '\0',
              "a created wrestler is nobody while no table has him");
    }
}

static void check_themes(void) {
    static const int32_t not_offered[] = { 2, 7, 11, 23, 29, 31, 43, 46 };
    uint64_t sum = FNV_START;
    size_t next = 0;
    int offered = 0;
    int32_t entrance;

    for (entrance = 0; entrance < ROSTER_ENTRANCES; entrance++) {
        const char *name = roster_theme_name(ROSTER_FIRST_ENTRANCE_SONG + entrance);

        if (name != NULL) {
            offered++;
            sum = fnv_text(sum, name);
        } else if (next < sizeof(not_offered) / sizeof(not_offered[0]) && not_offered[next] == entrance) {
            next++;
        } else {
            check(0, "only the entrance songs that the list leaves out have no name");
        }
    }
    printf("themes: %d names\n", offered);
    check(offered == 50, "create-a-wrestler's list has 50 entrance songs");
    check(next == sizeof(not_offered) / sizeof(not_offered[0]), "it leaves out 8 of the 58");
    check(roster_theme_name(ROSTER_FIRST_ENTRANCE_SONG - 1) == NULL, "the song before the first has no name");
    check(roster_theme_name(ROSTER_FIRST_ENTRANCE_SONG + ROSTER_ENTRANCES) == NULL, "nor has the one after the last");
    check_checksum(sum, THEMES_CHECKSUM, "the themes'");
}

/* ---- Lookups ---- */

/* roster_wrestler, or what a control has in its place: the way the game itself would look a wrestler up among the
 * entrants, and the ROM alone for the built-in ones (FIRST_ROW_ID stands for them). */
static int look_up(int32_t id, int32_t costume, RosterWrestler *out) {
    if (is_control("rom-first") && id == FIRST_ROW_ID) {
        return roster_built_in(ROSTER_FIRST_BUILT_IN, costume, out);
    }
    if (is_control("entrant-zero")) {
        const int32_t entrant = func_8000A690(id, costume);

        return roster_wrestler(D_800BD4D0[entrant], D_800A9358[entrant], out);
    }
    return roster_wrestler(id, costume, out);
}

static void no_entrants(void) {
    int i;

    for (i = 0; i < ENTRANTS; i++) {
        D_800BD4D0[i] = NO_ENTRANT;
        D_800A9358[i] = NO_COSTUME;
    }
}

static void plant_entrant(int place, uint16_t id, uint8_t costume, const char *name, uint8_t song) {
    uint8_t *record = D_80097FE0 + place * ENTRANT_RECORD_SIZE;

    D_800BD4D0[place] = id;
    D_800A9358[place] = costume;
    memset(record, 0, ENTRANT_RECORD_SIZE);
    record[0] = song;
    memcpy(record + ENTRANT_NAME, name, strlen(name) + 1);
    memcpy(record + ENTRANT_SHORT_NAME, "SHORT", sizeof("SHORT"));
}

static void check_nobody(int32_t id, int32_t costume, const char *what) {
    RosterWrestler wrestler;
    const int found = roster_wrestler(id, costume, &wrestler);

    check(!found && wrestler.source == ROSTER_FROM_NOWHERE && wrestler.name[0] == '\0' &&
              wrestler.entrance_song == ROSTER_NO_SONG && wrestler.wrestler_id == id,
          what);
}

static void check_lookups(void) {
    RosterWrestler by_row;
    RosterWrestler by_id;

    no_entrants();
    roster_built_in(ROSTER_FIRST_BUILT_IN, 0, &by_row);
    check(roster_wrestler(FIRST_ROW_ID, 0, &by_id) && by_id.source == ROSTER_FROM_ROM,
          "a built-in wrestler comes from the ROM");
    check(memcmp(&by_row, &by_id, sizeof(by_id)) == 0, "the same by his id as by his row");
    check(roster_wrestler(FIRST_ROW_ID, -1, &by_id) && memcmp(&by_row, &by_id, sizeof(by_id)) == 0,
          "a costume that is not known is taken as the first");
    check_nobody(FIRST_ROW_ID, ROSTER_COSTUMES, "there is no fifth costume");
    check_nobody(0, 0, "id 0 is nobody");
    check_nobody(-1, 0, "an empty place is nobody");
    check_nobody(UNKNOWN_ID, 0, "an id that the game does not have is nobody");
    check_nobody(PAST_THE_TABLE_ID, 0, "an id past the end of the table is nobody");
    check_nobody(ROW_BEFORE_THE_CREATED_ID, 0, "an id whose row is another wrestler's is nobody");
}

static void check_entrants(void) {
    RosterWrestler wrestler;

    plant_entrant(0, MENU_CREATED_ID, 0, "FIRST ENTRANT", ROSTER_FIRST_ENTRANCE_SONG);
    plant_entrant(5, EDITOR_CREATED_ID, 2, "TEST NAME", ROSTER_FIRST_ENTRANCE_SONG + 51);
    check(look_up(EDITOR_CREATED_ID, 2, &wrestler) && wrestler.source == ROSTER_FROM_ENTRANT,
          "an entrant is found by his id and costume");
    check(strcmp(wrestler.name, "TEST NAME") == 0 && strcmp(wrestler.short_name, "SHORT") == 0 &&
              wrestler.entrance_song == ROSTER_FIRST_ENTRANCE_SONG + 51,
          "with his names and his song");
    look_up(EDITOR_CREATED_ID, 1, &wrestler);
    check(strcmp(wrestler.name, "FIRST ENTRANT") != 0, "a wrestler who is not an entrant took entrant 0's name");
    no_entrants();
}

static uint8_t *costume_record(uint8_t *table, int row, int costume) {
    return table + (row * ROSTER_COSTUMES + costume) * COSTUME_RECORD_SIZE;
}

/* The tables have the game's sizes, in blocks of their own, so that the asan preset reports a read outside them. */
static void check_costume_table(void) {
    uint8_t *table = calloc(1, COSTUME_TABLE_SIZE);
    uint8_t *editor_table = calloc(1, EDITOR_TABLE_SIZE);
    uint8_t *record;
    RosterWrestler wrestler;

    if (table == NULL || editor_table == NULL) {
        printf("FAIL: no memory\n");
        exit(1);
    }
    plant_entrant(3, MENU_CREATED_ID, 1, "THE ENTRANT", ROSTER_FIRST_ENTRANCE_SONG);
    record = costume_record(table, MENU_CREATED_ROW, 1);
    memcpy(record, "TABLE NAME", sizeof("TABLE NAME"));
    memcpy(record + 0x15, "TABLE", sizeof("TABLE"));
    memcpy(record + 0x20, "THE TITLE", sizeof("THE TITLE"));
    record[0x4B] = 51;
    D_80047E90 = table;
    check(roster_wrestler(MENU_CREATED_ID, 1, &wrestler) && wrestler.source == ROSTER_FROM_COSTUME_TABLE,
          "the costume table comes before the entrants");
    check(strcmp(wrestler.name, "TABLE NAME") == 0 && strcmp(wrestler.short_name, "TABLE") == 0 &&
              strcmp(wrestler.title, "THE TITLE") == 0 &&
              wrestler.entrance_song == ROSTER_FIRST_ENTRANCE_SONG + 51,
          "a costume record's names and song");
    check_nobody(EDITOR_CREATED_ID, 0, "create-a-wrestler's rows are not in the menus' table");

    record = costume_record(editor_table, EDITOR_CREATED_ROW - FIRST_EDITOR_ROW, 3);
    memcpy(record, "EDITED", sizeof("EDITED"));
    D_80047E98 = editor_table;
    check(roster_wrestler(EDITOR_CREATED_ID, 3, &wrestler) && strcmp(wrestler.name, "EDITED") == 0,
          "create-a-wrestler's rows come from its own table");

    D_80047E90 = NULL;
    D_80047E98 = NULL;
    free(table);
    free(editor_table);
    check(roster_wrestler(MENU_CREATED_ID, 1, &wrestler) && wrestler.source == ROSTER_FROM_ENTRANT,
          "without the tables the entrant is found");
    no_entrants();
}

/* The player has given the built-in wrestler FIRST_ROW_ID another name in the game's editor. */
static void check_renamed(void) {
    uint8_t *table = calloc(1, COSTUME_TABLE_SIZE);
    uint8_t *record;
    RosterWrestler original;
    RosterWrestler wrestler;

    if (table == NULL) {
        printf("FAIL: no memory\n");
        exit(1);
    }
    roster_built_in(ROSTER_FIRST_BUILT_IN, 0, &original);
    plant_entrant(2, FIRST_ROW_ID, 0, "NEW NAME", ROSTER_FIRST_ENTRANCE_SONG + 51);
    check(look_up(FIRST_ROW_ID, 0, &wrestler) && strcmp(wrestler.name, "NEW NAME") == 0 &&
              wrestler.source == ROSTER_FROM_ENTRANT,
          "a renamed wrestler has his new name in a match");
    check(roster_wrestler(FIRST_ROW_ID, 1, &wrestler) && wrestler.source == ROSTER_FROM_ROM,
          "his other costumes, which are no entrants, have the ROM's");

    D_80047E90 = table;
    check(roster_wrestler(FIRST_ROW_ID, 0, &wrestler) && wrestler.source == ROSTER_FROM_ENTRANT,
          "an empty record of the costume table leaves him the entrant's name");
    no_entrants();
    check(roster_wrestler(FIRST_ROW_ID, 0, &wrestler) && memcmp(&wrestler, &original, sizeof(original)) == 0,
          "without an entrant it leaves him the ROM's");

    record = costume_record(table, ROSTER_FIRST_BUILT_IN, 0);
    memcpy(record, "EDITED NAME", sizeof("EDITED NAME"));
    check(look_up(FIRST_ROW_ID, 0, &wrestler) && strcmp(wrestler.name, "EDITED NAME") == 0 &&
              wrestler.source == ROSTER_FROM_COSTUME_TABLE,
          "a renamed wrestler has his new name in the menus");
    check(strcmp(roster_shown_name(&wrestler), "EDITED NAME") == 0, "without a short name the long one is shown");
    memcpy(record + 0x15, "EDITED", sizeof("EDITED"));
    roster_wrestler(FIRST_ROW_ID, 0, &wrestler);
    check(strcmp(roster_shown_name(&wrestler), "EDITED") == 0, "the short name is shown");
    record[0] = '\0';
    roster_wrestler(FIRST_ROW_ID, 0, &wrestler);
    check(strcmp(roster_shown_name(&wrestler), "EDITED") == 0, "the short name is shown without a long one too");
    check(roster_built_in(ROSTER_FIRST_BUILT_IN, 0, &wrestler) && memcmp(&wrestler, &original, sizeof(original)) == 0,
          "roster_built_in still gives the ROM's");
    D_80047E90 = NULL;
    free(table);
}

/* ---- Texts ---- */

static void check_texts(void) {
    uint16_t *source = D_80047124[ROSTER_FIRST_BUILT_IN][0];
    const uint16_t names_index = source[SOURCE_NAMES];
    RosterWrestler wrestler;
    uint8_t *record = D_80097FE0;

    source[SOURCE_NAMES] = 0xFFFF;
    check(roster_built_in(ROSTER_FIRST_BUILT_IN, 0, &wrestler) && wrestler.name[0] == '\0' &&
              wrestler.short_name[0] == '\0' && wrestler.title[0] == '\0',
          "a text's number outside the resource gives an empty text");
    source[SOURCE_NAMES] = names_index;

    plant_entrant(0, EDITOR_CREATED_ID, 0, "A", ROSTER_FIRST_ENTRANCE_SONG);
    memset(record + ENTRANT_NAME, 'X', ROSTER_NAME_SIZE);
    record[ENTRANT_NAME + 1] = 0xE9;
    record[ENTRANT_NAME + 2] = '\n';
    roster_wrestler(EDITOR_CREATED_ID, 0, &wrestler);
    check(strlen(wrestler.name) == ROSTER_NAME_SIZE - 1, "a full field ends where it must");
    check(strncmp(wrestler.name, "X??X", 4) == 0, "a byte that is no printable ASCII is a '?'");
    no_entrants();
}

/* ---- The test ---- */

static void check_roster(void) {
    LoaderState before;
    LoaderState after;
    uint32_t size;

    check(res_copy(ROSTER_NAMES_RESOURCE, &size) == NULL && !roster_ready(),
          "nothing can be read before the resource tables are open");
    res_init();
    res_log_watch(count_logged, NULL);
    check_copy(ROSTER_NAMES_RESOURCE);
    check_copy(ROSTER_THEMES_RESOURCE);
    if (is_control("shifted")) {
        plant_shifted_names();
    }
    no_entrants();
    before = loader_state();
    check(roster_ready(), "the names can be read once the resource tables are open");
    check_built_in();
    check_other_rows();
    check_themes();
    check_lookups();
    check_entrants();
    check_costume_table();
    check_renamed();
    check_texts();
    after = loader_state();
    check(same_state(&before, &after),
          "reading the names leaves the loaded count, the resource log and the heap as they were");
    res_log_watch(NULL, NULL);
    res_shutdown();
}

int main(int argc, char **argv) {
    Rom rom;
    const char *path = rom_find(NULL);
    RomStatus status;

    if (argc > 1) {
        g_control = argv[1];
        if (!is_control("shifted") && !is_control("entrant-zero") && !is_control("rom-first")) {
            printf("usage: roster [shifted | entrant-zero | rom-first]\n");
            return 2;
        }
    }
    status = rom_load(path, &rom);
    if (status == ROM_NOT_FOUND) {
        printf("SKIP: no ROM found (set FM_ROM to your ROM, or put it in the decompilation's folder as "
               "baserom.z64)\n");
        return EXIT_SKIP;
    }
    if (status != ROM_OK) {
        printf("FAIL: ROM %s: %s\n", path, rom_status_text(status));
        rom_free(&rom);
        return 1;
    }
    rom_attach(&rom);
    check_roster();
    rom_attach(NULL);
    rom_free(&rom);
    printf("roster: %s\n", g_failed ? "FAILED" : "passed");
    return g_failed;
}
