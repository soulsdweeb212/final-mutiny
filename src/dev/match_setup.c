/* What a match is (src/dev/match_setup.h).
 *
 * The menus (overlay 3) leave a match's settings in variables of the main program, and the match (overlay 4) reads them
 * there. The developer match has no menus, so it writes the same variables itself. Where a value is not plain, its
 * reason stands beside it. The decompilation has the menus' side in func_80135EE8_ovl3 (the rules), func_801345FC_ovl3
 * and func_80136CC8_ovl3 (the men).
 *
 * Adapted in part from Turnbuckle Dive's src/dev/dev_match.c (MIT, Copyright (c) 2026 soulsdweeb212). */
#include "dev/match_setup.h"

#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "game_vars.h"

/* ---- The game's functions and variables ---- */

/* Builds, once, the table of the animations' lengths, which a match needs and only overlay 1 asks for. */
void func_800119A4(void);
/* Makes the tables of all wrestlers' moves and looks on the heap; fills them with what the ROM has; frees them. */
void func_8000B280(void);
void func_8000B9B0(void);
void func_8000B314(void);
/* Writes the record of one man, 0x114 bytes: wrestler id, costume, where to. It reads the tables above. */
void func_8000BAD8(int32_t id, int32_t costume, uint8_t *record);
/* The row of a wrestler's id in the game's table of wrestlers; 0 when it is none. */
int32_t func_8000AE78(int32_t id);

#define RECORD_SIZE 0x114

extern uint8_t D_80097EC0[]; /* the match's flags, and from +0xF8 the health that each man starts with */
extern uint8_t D_80097FE0[]; /* the entrants' records */
extern uint8_t D_800A10E4[]; /* +8: the result of a match */
extern uint16_t D_800BD4D0[]; /* the entrants' wrestler ids, in the order of the records; 0xFFFF: none */
extern uint8_t D_800A9358[]; /* their costumes; 0xFF: none */
extern int32_t D_800457AC;   /* how many entrants a match has that goes on with the next of them */
extern uint32_t D_80053780;  /* the seed of the game's random numbers (func_80036110) */

/* ---- The settings ---- */

typedef struct {
    const char *key;
    uint32_t address; /* the N64 address of the first value */
    uint8_t width;    /* its bytes */
    uint8_t count;    /* 1, 2 or 4 (one for each man) */
    int32_t least;
    int32_t most;
    int32_t usual[4];
} Setting;

/* In the order of MatchSetting. The usual values are those of the menus on a cartridge without a save, for a singles
 * match without run-ins. */
static const Setting kSettings[MATCH_SETTINGS] = {
    /* 0x1000 singles, 0x20C0 tag team, 0x8000 triple threat, 0x20040 handicap, 0x11000 cage, 0x4000 one man after the
     * other from the list, 0x100000 ladder, 0x80000 a guest referee, 0x400000 a match of the story, 0x1000000 a title
     * match; and 1, 2, 4, 8: the computer plays this man. 0x2000000 is the game's demonstration, which any button
     * ends without a decision. 0x8000000 draws nothing, so it is no match here. */
    { "flags", 0x80097EC0, 4, 1, 0, 0x07FFFFFF, { 0x1003 } },
    /* 0x1 to 0x1000: the choices of the menu; 0x200 run-ins; 0x40000 and 0x100000 who is out and who comes next in a
     * match with a list; 0x80000 the iron man match. */
    { "rules", 0x800A9950, 4, 1, 0, 0x00FFFFFF, { 0x832 } },
    /* The men in the ring; -1: nobody. 1 is The Rock and 2 Steve Austin. */
    { "wrestlers", 0x800A4038, 4, 4, -1, 0xFFF, { 1, 2, -1, -1 } },
    { "costumes", 0x800A8958, 4, 4, -1, 3, { 0, 0, -1, -1 } },
    /* 0: the computer; 1 to 4: this controller; -1: nobody. */
    { "controllers", 0x800A6028, 4, 4, -1, 4, { 0, 0, -1, -1 } },
    /* How well the computer plays: 0 Beginner, 1 Easy, 2 Normal, 3 Hard, 4 Expert. */
    { "levels", 0x8009ED10, 2, 4, 0, 8, { 1, 1, 1, 1 } },
    /* 0 to 9: the rings; 10 to 24: backstage. */
    { "arena", 0x800A10F1, 1, 1, 0, 24, { 0 } },
    { "home", 0x800BD5A0, 1, 1, 0, 9, { 0 } }, /* the ring that a fight backstage belongs to */
    { "song", 0x800A10F0, 1, 1, 0, 6, { 1 } }, /* 0: none */
    { "time-limit", 0x8009FE6C, 1, 1, 0, 8, { 0 } }, /* 0: none; 1 to 8: 5, 10, 15, 30, 60, 3, 1 and 2 minutes */
    { "count-out", 0x800A9462, 1, 1, 0, 2, { 0 } },  /* 0: none; 1: at 10; 2: at 20 */
    { "partner-time", 0x800BD929, 1, 1, 0, 7, { 0 } }, /* how long a tag team's partner may help */
    { "category", 0x800A8440, 4, 1, 0, 7, { 0 } },
    /* When the third and the fourth man of a singles match come: 0 at the start, 0x100 + seconds, 0x200 + arena. */
    { "seconds", 0x800AA078, 4, 2, 0, 0x2FF, { 0, 0 } },
    { "teams", 0x8009ED24, 1, 4, 0, MATCH_ENTRANTS, { 0, 0, 0, 0 } }, /* the sizes of the teams in the list */
    { "attitude-meter", 0x800A9469, 1, 1, 0, 1, { 0 } },
    { "replay", 0x800A946A, 1, 1, 0, 1, { 0 } }, /* 0: replays of big moves; 1: none */
    { "camera", 0x800A946B, 1, 1, 0, 4, { 0 } },
    { "music-volume", 0x800A946E, 1, 1, 0, 2, { 1 } },
    { "locked-items", 0x8009FDEA, 2, 1, 0, 0xFFFF, { 0x0FFF } }, /* a bit for each item that is still to be won */
};

void match_setup_default(MatchSetup *setup) {
    int i;

    memset(setup, 0, sizeof(*setup));
    strcpy(setup->name, "default");
    for (i = 0; i < MATCH_SETTINGS; i++) {
        memcpy(setup->settings[i], kSettings[i].usual, sizeof(setup->settings[i]));
    }
    setup->frame_cap = 90000;
}

/* ---- The text file ---- */

/* Reads a number in decimal or, with 0x, in hex, and moves *text behind it. Returns 0 if there is none. */
static int read_number(const char **text, int64_t least, int64_t most, int64_t *value) {
    char *end;
    const char *digits = *text[0] == '-' ? *text + 1 : *text;
    int hex = digits[0] == '0' && (digits[1] == 'x' || digits[1] == 'X');

    if (digits[0] < '0' || digits[0] > '9') {
        return 0;
    }
    *value = strtoll(*text, &end, hex ? 16 : 10);
    *text = end;
    return *value >= least && *value <= most;
}

/* Reads count numbers with commas between them. One number alone counts for all. */
static int read_numbers(const char *text, int64_t least, int64_t most, int32_t *values, int count) {
    int64_t value;
    int i;

    for (i = 0; i < count; i++) {
        if (i > 0 && *text++ != ',') {
            return 0;
        }
        if (!read_number(&text, least, most, &value)) {
            return 0;
        }
        values[i] = (int32_t)value;
        if (i == 0 && *text == '\0') {
            while (++i < count) {
                values[i] = values[0];
            }
        }
    }
    return *text == '\0';
}

/* Reads "ID:COSTUME:LEVEL;ID:COSTUME:LEVEL;...". */
static int read_entrants(const char *text, MatchSetup *setup) {
    int64_t id, costume, level;

    setup->entrant_count = 0;
    for (;;) {
        MatchEntrant *entrant = &setup->entrants[setup->entrant_count];

        if (setup->entrant_count == MATCH_ENTRANTS || !read_number(&text, 1, 0xFFF, &id) || *text++ != ':' ||
            !read_number(&text, 0, 3, &costume) || *text++ != ':' || !read_number(&text, 0, 8, &level)) {
            return 0;
        }
        entrant->wrestler = (int32_t)id;
        entrant->costume = (int32_t)costume;
        entrant->level = (int32_t)level;
        setup->entrant_count++;
        if (*text == '\0') {
            return 1;
        }
        if (*text++ != ';') {
            return 0;
        }
    }
}

/* One KEY=VALUE of a line. Returns 0 if the value is wrong, -1 if there is no such key. */
static int read_key(const char *key, const char *value, MatchSetup *setup) {
    uint32_t *number;
    int32_t count;
    int64_t seed = 0;
    int i;

    for (i = 0; i < MATCH_SETTINGS; i++) {
        const Setting *s = &kSettings[i];

        if (strcmp(key, s->key) == 0) {
            return read_numbers(value, s->least, s->most, setup->settings[i], s->count);
        }
    }
    if (strcmp(key, "entrants") == 0) {
        return read_entrants(value, setup);
    }
    if (strcmp(key, "health") == 0) {
        return read_numbers(value, 0, 255, &setup->health, 1);
    }
    if (strcmp(key, "seed") == 0) {
        setup->has_seed = read_number(&value, 0, UINT32_MAX, &seed) && *value == '\0';
        setup->seed = (uint32_t)seed;
        return setup->has_seed;
    }
    if (strcmp(key, "random-start") == 0) {
        return read_numbers(value, 0, 1, &setup->random_start, 1);
    }
    if (strcmp(key, "frame-cap") == 0) {
        number = &setup->frame_cap;
    } else if (strcmp(key, "leave-after") == 0) {
        number = &setup->leave_after;
    } else if (strcmp(key, "random-pads") == 0) {
        number = &setup->random_pads;
    } else {
        return -1;
    }
    if (!read_numbers(value, number == &setup->frame_cap, INT32_MAX, &count, 1)) {
        return 0;
    }
    *number = (uint32_t)count;
    return 1;
}

int match_setup_read(FILE *file, MatchSetup *setup, unsigned *line, char *why, size_t size) {
    static const char kBlanks[] = " \t\r\n";
    char text[8192];
    char *word;
    int named = 0;

    do {
        if (fgets(text, sizeof(text), file) == NULL) {
            return 0;
        }
        (*line)++;
        if (strchr(text, '\n') == NULL && !feof(file)) {
            snprintf(why, size, "line %u is longer than %zu characters", *line, sizeof(text) - 2);
            return -1;
        }
        word = text + strspn(text, kBlanks);
    } while (*word == '\0' || *word == '#');

    while (*word != '\0') {
        char *end = word + strcspn(word, kBlanks);
        char *value;

        if (*end != '\0') {
            *end++ = '\0';
        }
        value = strchr(word, '=');
        if (value == NULL && !named) {
            named = 1;
            snprintf(setup->name, sizeof(setup->name), "%s", word);
        } else {
            int ok = value != NULL;

            if (ok) {
                *value++ = '\0';
                ok = read_key(word, value, setup);
            }
            if (ok != 1) {
                snprintf(why, size, "line %u: %s \"%.40s\"", *line,
                         value == NULL ? "a word without \"=\":" : ok < 0 ? "there is no" : "a wrong value for", word);
                return -1;
            }
        }
        word = end + strspn(end, kBlanks);
    }
    return 1;
}

/* ---- The check ---- */

/* The created wrestlers (0xB01 and up) are not in the game's table but in the save, which the port does not have. */
static int wrestler_exists(int32_t id) {
    return id > 0 && (id & 0xF00) != 0xB00 && func_8000AE78(id) != 0;
}

/* How many men this kind of match needs: so many places the menus fill, and the match counts on them without looking
 * (func_800D9990). More can come later, as the third and the fourth man of a singles match do. */
static uint32_t men_needed(int32_t flags) {
    const uint32_t men = flags & 0x6000 ? 4 : flags & 0x1000 ? 2 : flags & 0x28000 ? 3 : 0;

    return men + (flags & 0x80000 ? 1 : 0); /* the guest referee */
}

int match_setup_check(const MatchSetup *setup, char *why, size_t size) {
    const int32_t *ids = setup->settings[MATCH_WRESTLERS];
    const int32_t flags = setup->settings[MATCH_FLAGS][0];
    const uint32_t men = men_needed(flags);
    uint32_t i;

    for (i = 0; i < 4 + setup->entrant_count; i++) {
        int32_t id = i < 4 ? ids[i] : setup->entrants[i - 4].wrestler;

        if (id != -1 && !wrestler_exists(id)) {
            snprintf(why, size, "%s: there is no wrestler 0x%X", setup->name, (unsigned)id);
            return 0;
        }
    }
    for (i = 0; i < 4; i++) {
        if ((ids[i] == -1) != (setup->settings[MATCH_COSTUMES][i] == -1) ||
            (ids[i] == -1) != (setup->settings[MATCH_CONTROLLERS][i] == -1)) {
            snprintf(why, size, "%s: place %u needs a wrestler, a costume and a controller, or -1 for all three",
                     setup->name, i + 1);
            return 0;
        }
    }
    if (men < 2) {
        snprintf(why, size, "%s: flags 0x%X name no kind of match", setup->name, (unsigned)flags);
        return 0;
    }
    for (i = 0; i < men; i++) {
        if (i == 4 || ids[i] == -1) {
            snprintf(why, size, "%s: flags 0x%X need %u men, and place %u is empty", setup->name, (unsigned)flags, men,
                     i + 1);
            return 0;
        }
    }
    if (flags & 0xC000) {
        /* Here every place without a controller gets one of its own, in order above the highest that is in use
         * (func_80115000), and the match reads it (func_80118368): there are only four. */
        uint32_t highest = 0;
        uint32_t others = 0;

        for (i = 0; i < 4; i++) {
            const int32_t controller = setup->settings[MATCH_CONTROLLERS][i];

            others += controller <= 0;
            highest = controller > (int32_t)highest ? (uint32_t)controller : highest;
        }
        if (highest + others > 4) {
            snprintf(why, size, "%s: with controller %u in use, the places without one would get numbers above 4",
                     setup->name, highest);
            return 0;
        }
    }
    if (setup->entrant_count != 0) {
        /* Where the match looks for the records of the men in the ring (func_80114348): the first ones of the list, or
         * with teams (func_80113E30) the first one of each team. */
        const int teams = (flags & 0x4000) && setup->settings[MATCH_TEAMS][0] != 0;
        uint32_t at = 0;

        for (i = 0; i < 4; i++) {
            if (ids[i] != -1 && (at >= setup->entrant_count || setup->entrants[at].wrestler != ids[i] ||
                                 setup->entrants[at].costume != setup->settings[MATCH_COSTUMES][i])) {
                snprintf(why, size, "%s: the man of place %u must be number %u in the list of entrants", setup->name,
                         i + 1, at + 1);
                return 0;
            }
            at += teams ? (uint32_t)setup->settings[MATCH_TEAMS][i] : 1;
        }
        if (teams && at > setup->entrant_count) {
            snprintf(why, size, "%s: the teams have %u men, the list of entrants %u", setup->name, at,
                     setup->entrant_count);
            return 0;
        }
    }
    return 1;
}

/* ---- The game's variables ---- */

static void put(uint32_t address, unsigned width, int32_t value) {
    uint8_t *at = game_vars_address(address);
    uint16_t half = (uint16_t)value;
    uint8_t byte = (uint8_t)value;

    if (at == NULL) {
        port_fatal("match_setup: no variable of the game holds the address 0x%08X", address);
    }
    memcpy(at, width == 4 ? (void *)&value : width == 2 ? (void *)&half : (void *)&byte, width);
}

/* The entrants' records and lists. Without a list of entrants they are the men in the ring. */
static void write_entrants(const MatchSetup *setup) {
    const int32_t flags = setup->settings[MATCH_FLAGS][0];
    /* For a singles match the menus write 0 for an empty place of the four, and for every other match 0xFFFF. */
    const int singles = (flags & 0x1000) && !(flags & 0x90000);
    uint32_t i;

    func_800119A4();
    func_8000B280();
    func_8000B9B0();
    memset(D_80097FE0, 0, MATCH_ENTRANTS * RECORD_SIZE);
    for (i = 0; i < MATCH_ENTRANTS; i++) {
        int32_t id = -1;
        int32_t costume = -1;
        /* The computer's level for the man who comes next; the menus write those of the longest list they make. */
        int32_t level = i < 0x28 ? setup->settings[MATCH_LEVELS][0] : 0;

        if (i < setup->entrant_count) {
            id = setup->entrants[i].wrestler;
            costume = setup->entrants[i].costume;
            level = setup->entrants[i].level;
        } else if (i < 4 && setup->entrant_count == 0) {
            id = setup->settings[MATCH_WRESTLERS][i];
            costume = setup->settings[MATCH_COSTUMES][i];
        }
        if (id != -1) {
            func_8000BAD8(id, costume, D_80097FE0 + i * RECORD_SIZE);
        } else if (i < 4 && setup->entrant_count == 0 && singles) {
            id = 0;
            costume = 0;
        }
        D_800BD4D0[i] = (uint16_t)id;
        D_800A9358[i] = (uint8_t)costume;
        put(0x800A98E0 + i, 1, level);
    }
    D_800457AC = (int32_t)setup->entrant_count;
    /* A match reads the records only when the tables are gone. */
    func_8000B314();
}

void match_setup_write(const MatchSetup *setup) {
    /* What each button of a controller does: the menus' usual choice. */
    static const uint8_t kButtons[9] = { 0, 1, 5, 3, 2, 4, 7, 6, 0xA };
    int i, k;

    write_entrants(setup);
    memset(D_800A10E4 + 8, 0, 4); /* the result of the last match */
    for (i = 0; i < MATCH_SETTINGS; i++) {
        const Setting *s = &kSettings[i];

        for (k = 0; k < s->count; k++) {
            put(s->address + (uint32_t)(k * s->width), s->width, setup->settings[i][k]);
        }
    }
    for (i = 0; i < 4; i++) {
        /* A man's health and that of five parts of his body, then two values that a match carries over to the next. A
         * match that ends writes his last ones here. */
        uint8_t body[8] = { 0xFF, 0x32, 0x32, 0x32, 0x32, 0x32, 0, 0 };

        if (setup->health != 0) {
            memset(body, setup->health, 6);
        }
        memcpy(D_80097EC0 + 0xF8 + 8 * i, body, sizeof(body));
        for (k = 0; k < 9; k++) {
            put(0x800A8760 + (uint32_t)(9 * i + k), 1, kButtons[k]);
        }
    }
    if (setup->has_seed) {
        D_80053780 = setup->seed;
    }
}
