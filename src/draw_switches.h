/* The draw switches: they hide a draw group of the match's scene, or its HUD, from the picture, and leave the game as it
 * is. F1's Match Inspector and Enhancements menus and the developer match's --hide-group and --hide-hud set them;
 * docs/GAME_CODE.md, "Draw groups", says what each group holds. They act in a match only. C only.
 * Adapted from Turnbuckle Dive's src/dev/dev_records.h (MIT, Copyright (c) 2026 soulsdweeb212). */
#ifndef FM_DRAW_SWITCHES_H
#define FM_DRAW_SWITCHES_H

#include <stddef.h>
#include <stdint.h>

#include "dev/inspector_data.h"

/* The scene's draw groups are numbered from 0 to 7; a match uses 0 to 6. */
#define DRAW_GROUPS 8

/* The two hooks of game_sdk_set_scene_choosing (src/game_sdk.h): the first hides what is switched off just before the
 * render thread chooses what the frame draws, and the second puts every node back right after. */
void draw_switches_choose_begin(void);
void draw_switches_choose_end(void);

/* Bit n hides draw group n. */
void draw_switches_set_groups(uint32_t groups);
uint32_t draw_switches_groups(void);

/* Hides the HUD (its meters, portraits, names, timer and messages, but not the pause menu or the fades). Three places
 * ask for it, each on its own: --hide-hud, F1's saved setting, and the Match Inspector's box. Any of them hides it. */
void draw_switches_set_hud_option(int hide);
void draw_switches_set_hud_setting(int hide);
void draw_switches_set_hud_inspector(int hide);
int draw_switches_hud_inspector(void);
/* 1 when --hide-hud or the setting hides the HUD, whatever the inspector's box says. */
int draw_switches_hud_elsewhere(void);

/* The scene's chains in the order that the game has sorted them in, the farthest first: fills blocks with at most most of
 * them and returns how many the scene has. Call it while the game stands still. */
size_t draw_switches_read_blocks(InspectorDrawBlock *blocks, size_t most);

/* All of this for the window, which is built without the game's code (MatchWindowOptions.draw_switches). */
extern const InspectorDrawSwitches draw_switches_for_window;

/* ---- For the developer match's checks and the tests ---- */

typedef struct {
    uint32_t frames;     /* in which something was hidden */
    uint32_t nodes;      /* hidden in all of them together */
    uint32_t hud_frames; /* in which "hide the HUD" hid something */
    uint32_t changed;    /* nodes whose group somebody else wrote while they were hidden: always 0 */
} DrawSwitchCounts;
DrawSwitchCounts draw_switches_counts(void);

/* How many of the nodes hidden for the last frame do not have their own group back: always 0. Call it at the frame's
 * last graphics task. */
uint32_t draw_switches_left_hidden(void);

/* What the last frame drew: its chains, by their nodes' groups, and three parts of group 5. */
typedef struct {
    uint32_t groups[DRAW_GROUPS];
    uint32_t hud;
    uint32_t pause_menu;
    uint32_t fade;
} DrawnChains;
void draw_switches_count_drawn(DrawnChains *drawn);

typedef enum {
    DRAW_SWITCH_NO_FAULT,
    DRAW_SWITCH_HIDE_OTHER_GROUP, /* the group after the one asked for is hidden */
    DRAW_SWITCH_KEEP_HIDDEN,      /* the nodes are not put back */
    DRAW_SWITCH_IGNORE,           /* nothing is hidden */
    DRAW_SWITCH_NO_EMPTY_PICTURE  /* a frame with everything hidden sends no graphics task */
} DrawSwitchFault;
void draw_switches_plant_fault(DrawSwitchFault fault);

#endif
