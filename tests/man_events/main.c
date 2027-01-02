/* man_events: what the Player Console hears of the men (man_events in src/dev/man_records.c), on a game of the test's
 * own (tests/man_records/fake_game.h), whose start_animation does what the game's func_8012F848 does. It checks:
 *
 * - a start of an animation gives one event with the man, the new animation, the one before, the blend, his place and
 *   the match's frame, and a restart of the same one says so, but not the start of another one after the game has cleared
 *   his own; a start on an empty place gives none;
 * - an animation that changed without such a start is found at the frame's end, once, and so is a man's way from the ring
 *   to the apron; the other bits of his place are no event;
 * - the first look at a man gives nothing, nor does the one after a new match has begun or after a time outside matches;
 * - a start with a man's number on a record that is not his is told apart, and a number that no man has is no event;
 * - of more events than are kept the oldest are lost, and counted.
 *
 * man_events FAULT plants a fault, which the test must report:
 *     previous  the game tells of a start only after it has noted the new animation as the man's
 *     stale     the overlay that the test says is not the match is the match after all */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "dev/man_records.h"
#include "fake_game.h"

#define EVENTS_KEPT 1024
#define TOO_MANY 1100

#define RING 1
#define APRON 2
#define UNKNOWN_PLACE 4

static int16_t g_last_anim[INSPECTOR_MEN]; /* the game's D_801593A0 */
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

/* ---- The game ---- */

static void set_animation(int man, int16_t anim) {
    put16(man, 0xA6, anim);
}

static int16_t animation_of(int man) {
    int16_t anim;

    memcpy(&anim, D_80159990 + man * MAN_SIZE + 0xA6, sizeof(anim));
    return anim;
}

static void start_animation(int man, int16_t anim, int32_t blend) {
    g_last_anim[man] = animation_of(man);
    set_animation(man, anim);
    if (anim == g_last_anim[man]) {
        return;
    }
    if (fault("previous")) {
        g_last_anim[man] = anim;
    }
    fake_anim_hook(man, anim, g_last_anim[man], blend);
    g_last_anim[man] = anim;
}

/* As func_8012F980: an animation from its start, also when it is the man's already. */
static void restart_animation(int man, int16_t anim, int32_t blend) {
    set_animation(man, -1);
    start_animation(man, anim, blend);
}

/* Two men in the ring and two empty places, at the match's first frame. */
static void begin_match(void) {
    int i;

    for (i = 0; i < INSPECTOR_MEN; i++) {
        put16(i, 0xA0, (int16_t)(i < 2 ? 100 + i : INSPECTOR_NO_MAN));
        set_animation(i, 0);
        put16(i, 0x82, RING);
        put_float(i, 0xFC, 1.5f + i);
        put_float(i, 0x100, 90.0f);
        put_float(i, 0x104, -2.5f);
    }
    fake_overlay = MATCH_OVERLAY;
    D_80144CAC = 1;
}

/* ---- The events ---- */

static InspectorEvent g_events[EVENTS_KEPT + 1];
static size_t g_count;
static uint32_t g_lost;

static void take(void) {
    g_count = man_events.take(g_events, sizeof(g_events) / sizeof(g_events[0]), &g_lost);
}

static void end_frame(void) {
    man_events.frame();
    take();
    D_80144CAC++;
}

static int is_change(const InspectorEvent *event, InspectorEventKind kind, int man, int32_t value, int32_t previous) {
    return event->kind == kind && event->slot == man && event->value == value && event->previous == previous;
}

static int is_of_man(const InspectorEvent *event, int man) {
    return event->wrestler_id == 100 + man && event->x == 1.5f + man && event->y == 90.0f && event->z == -2.5f;
}

static void check_starts(void) {
    begin_match();
    end_frame();
    check(g_count == 0, "the first look at the men is no change");

    start_animation(1, 0x2E70, 6);
    end_frame();
    check(g_count == 1 && is_change(&g_events[0], INSPECTOR_EVENT_ANIM, 1, 0x2E70, 0) && g_events[0].blend == 6,
          "man 1's animation start");
    check(is_of_man(&g_events[0], 1) && g_events[0].match_frame == 2, "man 1, his place and the match's frame");

    restart_animation(1, 0x2E70, 0);
    end_frame();
    check(g_count == 1 && is_change(&g_events[0], INSPECTOR_EVENT_ANIM, 1, 0x2E70, INSPECTOR_ANIM_RESTARTED),
          "a restart of man 1's animation");
    restart_animation(1, 0x2E71, 0);
    end_frame();
    check(g_count == 1 && is_change(&g_events[0], INSPECTOR_EVENT_ANIM, 1, 0x2E71, 0x2E70),
          "another animation, started after man 1's was cleared, replaces his");

    start_animation(2, 0x2E90, 0);
    end_frame();
    check(g_count == 0, "a start on an empty place is no event");

    start_animation(0, 0x2E80, 2);
    start_animation(0, 0x2E81, 3);
    end_frame();
    check(g_count == 2 && is_change(&g_events[0], INSPECTOR_EVENT_ANIM, 0, 0x2E80, 0) &&
              is_change(&g_events[1], INSPECTOR_EVENT_ANIM, 0, 0x2E81, 0x2E80),
          "two starts in a frame, in their order");

    start_animation(0, 0x2E81, 3);
    end_frame();
    check(g_count == 0 && g_lost == 0, "the animation that a man has already is no start");
}

static void check_silent_changes(void) {
    set_animation(0, 0x2F00);
    end_frame();
    check(g_count == 1 && is_change(&g_events[0], INSPECTOR_EVENT_ANIM_DIRECT, 0, 0x2F00, 0x2E81) &&
              is_of_man(&g_events[0], 0),
          "an animation that was set directly");
    end_frame();
    check(g_count == 0, "it is told once");

    put16(1, 0x82, APRON);
    end_frame();
    check(g_count == 1 && is_change(&g_events[0], INSPECTOR_EVENT_PLACE, 1, APRON, RING), "man 1 goes onto the apron");
    put16(1, 0x82, APRON | UNKNOWN_PLACE);
    end_frame();
    check(g_count == 0, "a bit of the place that is not known is no event");
}

static void check_other_records(void) {
    fake_anim_hook(1, 0x3000, 0x2E71, 0); /* man 1's record still has 0x2E71 */
    fake_anim_hook(-1, 0x3000, 0x2E71, 0);
    fake_anim_hook(INSPECTOR_MEN, 0x3000, 0x2E71, 0);
    end_frame();
    check(g_count == 1 && is_change(&g_events[0], INSPECTOR_EVENT_ANIM_ELSEWHERE, 1, 0x3000, 0x2E71) &&
              g_events[0].wrestler_id == INSPECTOR_NO_MAN,
          "a start on a record that is not man 1's");
}

static void check_new_match(void) {
    begin_match();
    end_frame();
    check(g_count == 0, "a new match's first look at the men is no change");

    fake_overlay = fault("stale") ? MATCH_OVERLAY : MENUS_OVERLAY;
    set_animation(0, 0x1111);
    end_frame();
    check(g_count == 0, "outside a match nothing is logged");

    fake_overlay = MATCH_OVERLAY;
    set_animation(0, 0x2222);
    end_frame();
    check(g_count == 0, "nor at the first look after it");
}

static void check_lost(void) {
    int i;

    for (i = 0; i < TOO_MANY; i++) {
        start_animation(0, (int16_t)(0x1000 + i), 0);
    }
    end_frame();
    check(g_count == EVENTS_KEPT && g_lost == TOO_MANY - EVENTS_KEPT, "of 1100 events 76 are lost");
    check(g_events[0].value == 0x1000 + TOO_MANY - EVENTS_KEPT, "the oldest ones");
    take();
    check(g_count == 0 && g_lost == 0, "they are lost once");
}

int main(int argc, char **argv) {
    g_fault = argc > 1 ? argv[1] : "";
    man_events.listen();
    check_starts();
    check_silent_changes();
    check_other_records();
    check_new_match();
    check_lost();
    printf("%s\n", g_failed ? "man_events: FAILED" : "man_events: passed");
    return g_failed;
}
