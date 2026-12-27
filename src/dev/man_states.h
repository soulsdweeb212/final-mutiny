/* Names for a man's state (ManRecord.state, src/dev/man_record.h), the index into the game's state handlers D_80144CF0,
 * from what the decompilation's notes say of each handler (source/notes/facts_ovl4). Most states are not identified and
 * have no name: they show as numbers. src/dev/man_records.c uses the enum, so a debugger knows it: in Visual Studio's
 * Watch window, (enum ManState)((ManRecord *)D_80159990)[1].state shows man 1's. C only.
 * Adapted from the pattern of Turnbuckle Dive's src/dev/wr_states.h (MIT, Copyright (c) 2026 soulsdweeb212). */
#ifndef FM_MAN_STATES_H
#define FM_MAN_STATES_H

enum ManState {
    MAN_STATE_TOP_OF_CORNER = 0x0A,  /* on the top of a corner post (func_8013A9D4, facts_ovl4/c7.md) */
    MAN_STATE_WHIP = 0x0B,           /* the Irish whip, the one who whips (func_8011A580, facts_ovl4/c4.md) */
    MAN_STATE_WHIPPED = 0x0C,        /* the one whipped (inferred: func_8011AC94, the other side of 0x0B) */
    MAN_STATE_GRAPPLE = 0x1B,        /* the grapple attempt (func_800E67F0, facts_ovl4/b1.md) */
    MAN_STATE_TURN_OVER = 0x42,      /* turns a lying man over (func_80112FE0, facts_ovl4/b3.md) */
    MAN_STATE_PULL_UP = 0x43,        /* pulls a lying man (func_80113308, facts_ovl4/b3.md) */
    MAN_STATE_HOLD_DOWN = 0x44,      /* holds or pins a man (func_80113474, facts_ovl4/b3.md) */
    MAN_STATE_HOLD_DOWN_4A = 0x4A,   /* the same handler as 0x44 */
    MAN_STATE_HOLDS = 0x51,          /* holds a man (func_80127390, facts_ovl4/c5.md) */
    MAN_STATE_HELD = 0x52,           /* is held (func_801278C4, facts_ovl4/c5.md) */
    MAN_STATE_THROUGH_ROPES = 0x6F,  /* back through the ropes (func_8011EBC0, facts_ovl4/c5.md) */
    MAN_STATE_RUN_IN = 0xA3,         /* a run-in: loads a man and walks him in (func_8011D848, facts_ovl4/c5.md) */
    MAN_STATE_PIN_COUNT = 0xA6,      /* the referee counts a pin (func_80135720, facts_ovl4/b7.md) */
};

/* The match's phase, D_801591FC (src/dev/match_log.c). */
enum MatchPhase {
    MATCH_PHASE_START = 0,
    MATCH_PHASE_START_1 = 1,
    MATCH_PHASE_MATCH = 2,
    MATCH_PHASE_DECISION = 3,
    MATCH_PHASE_DECIDED = 4, /* after the decision */
};

#endif
