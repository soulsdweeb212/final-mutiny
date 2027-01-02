/* The Match Inspector's and the Player Console's reader of the game (src/dev/man_records.h). It only reads.
 * Adapted from the pattern of Turnbuckle Dive's src/dev/dev_records.c (MIT, Copyright (c) 2026 soulsdweeb212). */
#include "dev/man_records.h"

#include <stdio.h>
#include <string.h>

#include "dev/man_record.h"
#include "dev/man_states.h"
#include "dev/roster.h"
#include "game.h"
#include "game_sdk.h"
#include "overlay.h"

extern uint8_t D_80159990[]; /* the four men */
extern int16_t D_8016B920[]; /* whose model each man has: a wrestler's id, and his costume (func_80113E30) */
extern int16_t D_8015961C[];
extern uint32_t D_80144CAC;  /* the match's frames, one more each frame (func_800E1E60) */
extern int32_t D_801591FC;   /* the match's phase */
extern uint32_t D_80053780;  /* the seed of the game's random numbers */
extern int16_t D_80158F10;   /* how many men the match has (func_800E1E60) */
extern uint8_t D_80097EC0[]; /* the match's flags (src/dev/match_setup.c) */
extern int32_t D_80159628;   /* the area the match is in: 0 to 9 a ring, 10 and up a backstage area */
extern int16_t D_80151EDC;   /* not 0: the pause menu is there */
extern int16_t D_80151EDE;   /* the controller that has paused the match, from 1; 0: none */

/* Overlay 4, the match, is loaded into slot 1 (src/overlay.h). */
#define MATCH_SLOT 1
#define MATCH_OVERLAY 4

static int match_is_loaded(void) {
    return port_loaded_overlay(MATCH_SLOT) == MATCH_OVERLAY;
}

const char *man_state_name(int32_t state) {
    switch ((enum ManState)state) {
    case MAN_STATE_TOP_OF_CORNER:
        return "top of a corner";
    case MAN_STATE_WHIP:
        return "whips";
    case MAN_STATE_WHIPPED:
        return "whipped (inferred)";
    case MAN_STATE_GRAPPLE:
        return "grapple";
    case MAN_STATE_TURN_OVER:
        return "turns a man over";
    case MAN_STATE_PULL_UP:
        return "pulls a man";
    case MAN_STATE_HOLD_DOWN:
    case MAN_STATE_HOLD_DOWN_4A:
        return "holds or pins";
    case MAN_STATE_HOLDS:
        return "holds a man";
    case MAN_STATE_HELD:
        return "is held";
    case MAN_STATE_THROUGH_ROPES:
        return "through the ropes";
    case MAN_STATE_RUN_IN:
        return "run-in";
    case MAN_STATE_PIN_COUNT:
        return "pin count";
    }
    return NULL;
}

const char *man_phase_name(int32_t phase) {
    switch ((enum MatchPhase)phase) {
    case MATCH_PHASE_START:
    case MATCH_PHASE_START_1:
        return "the start";
    case MATCH_PHASE_MATCH:
        return "the match";
    case MATCH_PHASE_DECISION:
        return "the decision";
    case MATCH_PHASE_DECIDED:
        return "decided";
    }
    return "?";
}

_Static_assert(INSPECTOR_MEN == MAN_RECORDS, "the window shows each man's record");
_Static_assert((int)INSPECTOR_NAME_SIZE == (int)ROSTER_NAME_SIZE, "a name fits the window's man");

static const uint8_t *record_of(int index) {
    return D_80159990 + index * MAN_RECORD_SIZE;
}

static ManRecord copy_record(int index) {
    ManRecord record;

    memcpy(&record, record_of(index), sizeof(record));
    return record;
}

/* The costume of the man's model, while that model is his. A man who runs in has his id some frames before the game
 * notes his model, and in a match whose flags have a bit of 0x21000 it never does (func_8011D848). */
static int16_t costume_of(int index, int16_t wrestler_id) {
    if (D_8016B920[index] != wrestler_id) {
        return INSPECTOR_NO_COSTUME;
    }
    return D_8015961C[index];
}

static void name_man(InspectorMan *man) {
    RosterWrestler wrestler;

    if (man->wrestler_id == INSPECTOR_NO_MAN) {
        return;
    }
    roster_wrestler(man->wrestler_id, man->costume, &wrestler);
    snprintf(man->name, sizeof(man->name), "%s", roster_shown_name(&wrestler));
}

static void read_man(int index, InspectorMan *man) {
    const ManRecord record = copy_record(index);
    int i;

    man->record = record_of(index);
    man->wrestler_id = record.wrestler_id;
    man->costume = costume_of(index, record.wrestler_id);
    name_man(man);
    man->number = record.number;
    man->role = record.role;
    man->state = record.state;
    man->state_name = man_state_name(record.state);
    man->step = record.step;
    man->anim_id = record.anim_id;
    man->anim_frame = record.anim_frame;
    man->anim_frames_left = record.anim_frames_left;
    man->anim_length = record.anim_length;
    man->x = record.position.x;
    man->y = record.position.y;
    man->z = record.position.z;
    man->angle = record.angle;
    man->health = record.health;
    man->health_max = record.health_max;
    man->spirit = record.spirit;
    man->special_on = (record.meter_bits & MAN_METER_SPECIAL) != 0;
    man->special = record.special;
    man->place = record.place;
    man->opponent = record.opponent;
    man->partner = record.partner;
    man->held_by = record.held_by;
    man->second_attacker = record.second_attacker;
    man->distance = record.distance;
    for (i = 0; i < INSPECTOR_BODY_VALUES; i++) {
        man->body[i] = record.body[i];
    }
}

static void read_match(InspectorMatch *match) {
    uint32_t flags;

    memcpy(&flags, D_80097EC0, sizeof(flags));
    match->in_match = 1;
    match->match_frame = D_80144CAC;
    match->phase = D_801591FC;
    match->phase_name = man_phase_name(D_801591FC);
    match->seed = D_80053780;
    match->men = D_80158F10;
    match->match_flags = flags;
    match->area = D_80159628;
    match->pause_menu = D_80151EDC;
    match->paused_by = D_80151EDE;
}

int man_records_read(InspectorMan men[INSPECTOR_MEN], InspectorMatch *match) {
    int i;

    memset(men, 0, sizeof(InspectorMan) * INSPECTOR_MEN);
    memset(match, 0, sizeof(*match));
    match->game_frame = port_frame();
    for (i = 0; i < INSPECTOR_MEN; i++) {
        men[i].wrestler_id = INSPECTOR_NO_MAN;
        men[i].costume = INSPECTOR_NO_COSTUME;
    }
    if (!match_is_loaded()) {
        return 0;
    }
    read_match(match);
    for (i = 0; i < INSPECTOR_MEN; i++) {
        read_man(i, &men[i]);
    }
    return 1;
}

/* ---- What happens to the men ---- */

#define EVENTS 1024u
#define KNOWN_PLACES (INSPECTOR_PLACE_RING | INSPECTOR_PLACE_APRON) /* ManRecord.place's other bits are not known */

#define NO_ANIM (-1) /* ManRecord.anim_id after the game has cleared it (func_8012F83C) */

/* What was last seen of a man, to notice a change. The first look at a man is no change. */
typedef struct {
    int seen;
    int16_t anim_id; /* also the last one that on_anim has heard of; NO_ANIM while there is none */
    uint16_t place;
} SeenMan;

/* The events, a ring: the one with the number n is at n % EVENTS. Only the thread that has the game's turn is here. */
static struct {
    InspectorEvent events[EVENTS];
    uint32_t added; /* how many there have been */
    uint32_t taken; /* of them, the ones that events_take has given or lost */
    SeenMan men[INSPECTOR_MEN];
    uint32_t match_frame; /* at the last events_frame */
} g_log;

static void forget_man(int slot) {
    SeenMan *last = &g_log.men[slot];

    last->seen = 0;
    last->anim_id = NO_ANIM;
    last->place = 0;
}

static void forget_men(void) {
    int i;

    for (i = 0; i < INSPECTOR_MEN; i++) {
        forget_man(i);
    }
}

/* Adds an event of the man in the place slot, and returns it for what only its kind has. */
static InspectorEvent *add_event(InspectorEventKind kind, int slot, int32_t value, int32_t previous) {
    const ManRecord record = copy_record(slot);
    InspectorEvent *event = &g_log.events[g_log.added % EVENTS];

    memset(event, 0, sizeof(*event));
    event->match_frame = D_80144CAC;
    event->kind = kind;
    event->slot = slot;
    event->value = value;
    event->previous = previous;
    if (kind == INSPECTOR_EVENT_ANIM_ELSEWHERE) {
        event->wrestler_id = INSPECTOR_NO_MAN;
    } else {
        event->wrestler_id = record.wrestler_id;
        event->x = record.position.x;
        event->y = record.position.y;
        event->z = record.position.z;
    }
    g_log.added++;
    return event;
}

/* The animation that a start replaces. Before some starts the game clears the man's own (func_8012F980,
 * func_800E5DA0): mostly to start the same one again, but now and then for another one, and then the one he had is the
 * last one known. */
static int replaced_animation(int slot, int anim, int previous) {
    const int last = g_log.men[slot].anim_id;

    if (previous != NO_ANIM) {
        return previous;
    }
    if (last == NO_ANIM || last == anim) {
        return INSPECTOR_ANIM_RESTARTED;
    }
    return last;
}

/* game_sdk_set_anim_hook's hook. The game has just put the new animation into the record that it was called for, so a
 * man's record without it is not that record. */
static void on_anim(int slot, int anim, int previous, int blend) {
    InspectorEvent *event;
    ManRecord record;

    if (slot < 0 || slot >= INSPECTOR_MEN) {
        return;
    }
    record = copy_record(slot);
    if (record.anim_id != anim) {
        event = add_event(INSPECTOR_EVENT_ANIM_ELSEWHERE, slot, anim, previous);
        event->blend = blend;
        return;
    }
    if (record.wrestler_id == INSPECTOR_NO_MAN) {
        return; /* while a match loads, the game starts some on the empty places too */
    }
    event = add_event(INSPECTOR_EVENT_ANIM, slot, anim, replaced_animation(slot, anim, previous));
    event->blend = blend;
    g_log.men[slot].anim_id = record.anim_id;
}

static void look_at_man(int slot) {
    const ManRecord record = copy_record(slot);
    const uint16_t place = record.place & KNOWN_PLACES;
    SeenMan *last = &g_log.men[slot];

    if (record.wrestler_id == INSPECTOR_NO_MAN) {
        forget_man(slot);
        return;
    }
    if (last->seen && record.anim_id != last->anim_id) {
        add_event(INSPECTOR_EVENT_ANIM_DIRECT, slot, record.anim_id, last->anim_id);
    }
    if (last->seen && place != last->place) {
        add_event(INSPECTOR_EVENT_PLACE, slot, place, last->place);
    }
    last->seen = 1;
    last->anim_id = record.anim_id;
    last->place = place;
}

static void events_listen(void) {
    forget_men();
    game_sdk_set_anim_hook(on_anim);
}

static void events_frame(void) {
    int i;

    if (!match_is_loaded()) {
        forget_men();
        return;
    }
    /* A new match counts its frames from the start again: what was seen belongs to the one before. */
    if (D_80144CAC < g_log.match_frame) {
        forget_men();
    }
    g_log.match_frame = D_80144CAC;
    for (i = 0; i < INSPECTOR_MEN; i++) {
        look_at_man(i);
    }
}

static size_t events_take(InspectorEvent *events, size_t most, uint32_t *lost) {
    const uint32_t waiting = g_log.added - g_log.taken;
    size_t count = 0;

    *lost = 0;
    if (waiting > EVENTS) {
        *lost = waiting - EVENTS;
        g_log.taken += *lost;
    }
    while (count < most && g_log.taken != g_log.added) {
        events[count] = g_log.events[g_log.taken % EVENTS];
        count++;
        g_log.taken++;
    }
    return count;
}

const InspectorPlayers man_events = { events_listen, events_frame, events_take };
