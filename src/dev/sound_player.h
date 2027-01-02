/* The Sound Player (src/dev/sound_player.cpp): a window of F1's Enhancements menu in final-mutiny that lists every song,
 * sound effect and menu sound of the game, each with a play button, and plays them with the game's own sound
 * functions (src/dev/sound_player_game.h), as the game's screens and matches play them. Keyboard and mouse only: no
 * game pad button opens it. The Console (F1, Debug, Console) also takes play_song N, play_jingle N and stop_song. Only
 * whether the window shows is saved, in gSoundPlayerShown; the volumes it sets are the game's own, which the next start
 * sets again.
 * C and C++: dev_boot.c gives sound_player_add_windows to the window (MatchWindowOptions.add_windows).
 * Adapted from Turnbuckle Dive's src/dev/sound_player.h (MIT, Copyright (c) 2026 soulsdweeb212). */
#ifndef FM_SOUND_PLAYER_H
#define FM_SOUND_PLAYER_H

#include "dev/match_window.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Adds the window, hidden unless the settings file says otherwise, and its console commands, and lists it in F1's
 * Enhancements menu. The game must run in the window (the player's game or --dev-boot). */
void sound_player_add_windows(struct MatchWindowEnhancements *enhancements);

#ifdef __cplusplus
}
#endif

#endif
