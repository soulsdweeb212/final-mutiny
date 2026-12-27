/* The Match Inspector's reader of the game (src/dev/man_records.h). It only reads.
 * Adapted from the pattern of Turnbuckle Dive's src/dev/dev_records.c (MIT, Copyright (c) 2026 soulsdweeb212). */
#include "dev/man_records.h"

#include <string.h>

#include "dev/man_record.h"
#include "dev/man_states.h"
#include "game.h"
#include "overlay.h"

extern uint8_t D_80159990[]; /* the four men */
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

static void read_man(int index, InspectorMan *man) {
    ManRecord record;
    int i;

    memcpy(&record, D_80159990 + index * MAN_RECORD_SIZE, sizeof(record));
    man->wrestler_id = record.wrestler_id;
    man->number = record.number;
    man->role = record.role;
    man->state = record.state;
    man->state_name = man_state_name(record.state);
    man->step = record.step;
    man->anim_id = record.anim_id;
    man->anim_frame = record.anim_frame;
    man->anim_frames_left = record.anim_frames_left;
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
    }
    if (port_loaded_overlay(MATCH_SLOT) != MATCH_OVERLAY) {
        return 0;
    }
    read_match(match);
    for (i = 0; i < INSPECTOR_MEN; i++) {
        read_man(i, &men[i]);
    }
    return 1;
}
