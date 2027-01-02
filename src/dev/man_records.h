/* The Match Inspector's and the Player Console's reader of the game (src/dev/inspector_data.h): the programs that have
 * the game's code give it to their window (MatchWindowOptions.read_men and .players). C only.
 * Adapted from the pattern of Turnbuckle Dive's src/dev/dev_records.h (MIT, Copyright (c) 2026 soulsdweeb212). */
#ifndef FM_MAN_RECORDS_H
#define FM_MAN_RECORDS_H

#include "dev/inspector_data.h"

/* Reads the four men's records (D_80159990) and the match. Outside a match, that is while overlay 4 is not loaded,
 * the records still hold the last match's values, so it then fills only match->game_frame, leaves every place empty
 * and returns 0. Call it while the game stands still in a hook (src/game_sdk.h). */
int man_records_read(InspectorMan men[INSPECTOR_MEN], InspectorMatch *match);

/* What happens to the four men, for the Player Console: the animations that the game starts
 * (game_sdk_set_anim_hook), and what it changes without saying so. It keeps the last 1024 events. */
extern const InspectorPlayers man_events;

/* The name of a man's state, or NULL for a state that is not identified (src/dev/man_states.h). */
const char *man_state_name(int32_t state);

/* The name of the match's phase (D_801591FC). */
const char *man_phase_name(int32_t phase);

#endif
