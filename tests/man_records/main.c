/* man_records: the Match Inspector's reader of the game's men (src/dev/man_records.c), on records of the test's own.
 * The game's variables that the reader reads and the functions it calls are the test's (tests/man_records/fake_game.h).
 * The test writes each value at its N64 offset byte by byte, without src/dev/man_record.h, so that a field the record
 * type puts in the wrong place shows here. It checks:
 *
 * - in a match (overlay 4 loaded), every field of each of the four men and the match's values;
 * - a man's costume is the one that his model has, and not known while the model is another wrestler's; his name is the
 *   short one that the roster has for him in that costume, or the long one when there is no short one;
 * - outside a match, where the records still hold the last match's values, every place is empty and only the game's
 *   frame is given;
 * - the names of a known state and of one that is not identified.
 *
 * man_records FAULT plants a fault in the test's records, which the test must report:
 *     shifted        man 2's health is written two bytes too far on
 *     wrong-costume  man 0's model is in costume 1, where the test expects 0
 *     stale          the overlay that the test says is not the match is the match after all */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "dev/man_records.h"
#include "fake_game.h"

static const char *g_fault = "";
static int g_failed;

static int fault(const char *name) {
    return strcmp(g_fault, name) == 0;
}

static void check(int ok, const char *what) {
    if (!ok) {
        printf("FAIL: %s\n", what);
    }
    g_failed |= !ok;
}

static void check_man(int ok, int man, const char *field) {
    char what[96];

    snprintf(what, sizeof(what), "man %d's %s", man, field);
    check(ok, what);
}

/* Man i's values: each one differs from man to man and from field to field. */
static void fill_man(int i) {
    const uint32_t health = fault("shifted") && i == 2 ? 0xAC : 0xAA;
    int part;

    put32(i, 0x00, 10 + i);
    put32(i, 0x04, 20 + i);
    put32(i, 0x08, 30 + i);
    put32(i, 0x0C, 40 + i);
    put32(i, 0x14, 0x51 + i);
    put32(i, 0x18, 50 + i);
    put16(i, 0x82, (int16_t)(1 + i));
    put16(i, 0x9E, (int16_t)i);
    put16(i, 0xA0, (int16_t)(100 + i));
    put16(i, 0xA2, (int16_t)(60 + i));
    put16(i, 0xA4, (int16_t)(70 + i));
    put16(i, 0xA6, (int16_t)(0x2E70 + i));
    put16(i, 0xAC, (int16_t)(250 + i));
    put16(i, health, (int16_t)(200 + i)); /* after the upper limit, so that the shifted one overwrites it */
    put16(i, 0xAE, (int16_t)(80 + i));
    put16(i, 0xB0, (int16_t)(90 + i));
    put8(i, 0xE9, (uint8_t)(0x10 | (i == 1 ? 0x08 : 0)));
    put8(i, 0xEE, (uint8_t)(i == 3 ? 0x04 : 0));
    put8(i, 0x2EC, (uint8_t)(200 + i));
    put_float(i, 0xFC, 1.5f + i);
    put_float(i, 0x100, 90.0f);
    put_float(i, 0x104, -2.5f - i);
    put32(i, 0x10C, 0x400 * i);
    put_float(i, 0x2B8, 120.0f + i);
    for (part = 0; part < INSPECTOR_BODY_VALUES; part++) {
        put_float(i, 0x2C4 + 4 * part, 50.0f - part - i);
    }
    D_8016B920[i] = (int16_t)(100 + i);
    D_8015961C[i] = (int16_t)i;
}

/* The costume, and the name that the roster makes up for it. */
static void check_man_name(const InspectorMan *man, int i, int costume, char kind) {
    char name[INSPECTOR_NAME_SIZE];

    fake_name(name, kind, man->wrestler_id, costume);
    check_man(man->costume == costume, i, "costume");
    check_man(strcmp(man->name, name) == 0, i, "name");
}

static void check_man_values(const InspectorMan *man, int i) {
    int part;
    int body = 1;

    check_man(man->held_by == 10 + i, i, "held by");
    check_man(man->second_attacker == 20 + i, i, "second attacker");
    check_man(man->opponent == 30 + i, i, "opponent");
    check_man(man->partner == 40 + i, i, "partner");
    check_man(man->state == 0x51 + i, i, "state");
    check_man(man->step == 50 + i, i, "step");
    check_man(man->place == 1 + i, i, "place");
    check_man(man->number == i, i, "number");
    check_man(man->wrestler_id == 100 + i, i, "wrestler");
    check_man(man->anim_frames_left == 60 + i, i, "animation's frames left");
    check_man(man->anim_frame == 70 + i, i, "animation's frame");
    check_man(man->anim_id == 0x2E70 + i, i, "animation");
    check_man(man->anim_length == 200 + i, i, "animation's length");
    check_man(man->record == D_80159990 + i * MAN_SIZE, i, "record's address");
    check_man_name(man, i, i, 'S');
    check_man(man->health == 200 + i, i, "health");
    check_man(man->health_max == 250 + i, i, "health's upper limit");
    check_man(man->spirit == 80 + i, i, "spirit");
    check_man(man->special == 90 + i, i, "SPECIAL's amount");
    check_man(man->special_on == (i == 3), i, "SPECIAL");
    check_man(man->role == (0x10 | (i == 1 ? 0x08 : 0)), i, "role");
    check_man(man->x == 1.5f + i && man->y == 90.0f && man->z == -2.5f - i, i, "place in the ring");
    check_man(man->angle == 0x400 * i, i, "angle");
    check_man(man->distance == 120.0f + i, i, "distance");
    for (part = 0; part < INSPECTOR_BODY_VALUES; part++) {
        body &= man->body[part] == 50.0f - part - i;
    }
    check_man(body, i, "body values");
}

static void fill_match(void) {
    const uint32_t flags = 0x1000;

    D_80144CAC = 1234;
    D_801591FC = 2;
    D_80053780 = 0xCAFE1234u;
    D_80158F10 = 2;
    memcpy(D_80097EC0, &flags, sizeof(flags));
    D_80159628 = 11;
    D_80151EDC = 1;
    D_80151EDE = 2;
}

static void check_in_match(void) {
    InspectorMan men[INSPECTOR_MEN];
    InspectorMatch match;
    int i;
    int read;

    fake_overlay = MATCH_OVERLAY;
    fake_frame = 777;
    read = man_records_read(men, &match);
    check(read == 1 && match.in_match == 1, "in a match the reader says so");
    check(match.game_frame == 777 && match.match_frame == 1234, "the frames");
    check(match.phase == 2 && strcmp(match.phase_name, "the match") == 0, "the phase");
    check(match.seed == 0xCAFE1234u && match.men == 2 && match.match_flags == 0x1000, "the seed, men and flags");
    check(match.area == 11 && match.pause_menu == 1 && match.paused_by == 2, "the area and the pause menu");
    for (i = 0; i < INSPECTOR_MEN; i++) {
        check_man_values(&men[i], i);
    }
    check(men[0].state_name != NULL && strcmp(men[0].state_name, "holds a man") == 0, "state 0x51's name");
    check(men[3].state_name == NULL, "state 0x54 has no name");
}

/* Men with a name or a costume that is not as usual. */
static void check_odd_men(void) {
    InspectorMan men[INSPECTOR_MEN];
    InspectorMatch match;

    put16(0, 0xA0, NO_SHORT_NAME_ID);
    D_8016B920[0] = NO_SHORT_NAME_ID;
    put16(1, 0xA0, NAMELESS_ID);
    D_8016B920[1] = NAMELESS_ID;
    D_8016B920[2] = 50; /* the model of the man whom man 2 takes the place of */
    put16(3, 0xA0, INSPECTOR_NO_MAN);
    D_8016B920[3] = INSPECTOR_NO_MAN;
    fake_overlay = MATCH_OVERLAY;
    man_records_read(men, &match);
    check_man_name(&men[0], 0, 0, 'L');
    check(men[1].name[0] == '\0' && men[1].costume == 1, "a man whom the roster does not know has no name");
    check_man_name(&men[2], 2, INSPECTOR_NO_COSTUME, 'S');
    check(men[3].name[0] == '\0', "an empty place has no name");
}

static void check_outside_match(void) {
    InspectorMan men[INSPECTOR_MEN];
    InspectorMatch match;
    int empty = 1;
    int i;
    int read;

    fake_overlay = fault("stale") ? MATCH_OVERLAY : MENUS_OVERLAY;
    fake_frame = 888;
    read = man_records_read(men, &match);
    for (i = 0; i < INSPECTOR_MEN; i++) {
        empty &= men[i].wrestler_id == INSPECTOR_NO_MAN && men[i].health == 0 && men[i].name[0] == '\0' &&
                 men[i].costume == INSPECTOR_NO_COSTUME;
    }
    check(read == 0 && match.in_match == 0 && empty, "outside a match every place is empty");
    check(match.game_frame == 888 && match.match_frame == 0 && match.seed == 0, "outside a match only the frame");
}

int main(int argc, char **argv) {
    int i;

    g_fault = argc > 1 ? argv[1] : "";
    for (i = 0; i < INSPECTOR_MEN; i++) {
        fill_man(i);
    }
    if (fault("wrong-costume")) {
        D_8015961C[0] = 1;
    }
    fill_match();
    check_in_match();
    check_outside_match();
    check_odd_men();
    printf("%s\n", g_failed ? "man_records: FAILED" : "man_records: passed");
    return g_failed;
}
