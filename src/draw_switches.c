/* The draw switches (src/draw_switches.h). Compiled with the game's settings and headers, so it uses the scene's records
 * by their types (port.h's SceneNode and WorkBlock).
 *
 * ---- How a node is hidden ----
 * The scene is the list D_80060BA0 of chains of work blocks, one chain for each node. The render thread (func_80003138)
 * lets func_80002730 choose from it, once a frame, the chains to draw (D_80061D40), pass by pass by the nodes' draw
 * groups (SceneNode.unk18). A node with bit 0x80 there is left out: the game hides its own nodes that way. So the
 * switches set that bit just before the choice and put the node's byte back right after it. In between no other thread
 * of the game runs, because func_80002730 waits for no message, and what it writes only the render thread reads. The
 * game therefore never sees the bit, and plays the same match whatever is hidden.
 *
 * ---- A picture with nothing in it ----
 * When the switches leave nothing to draw, the render thread would send no graphics task, so the port would draw no
 * frame, and F1's menu with the switches in it would stand still for good. The choice then gets one empty chain, whose
 * task only clears the screen.
 *
 * Adapted from Turnbuckle Dive's src/dev/dev_records.c (MIT, Copyright (c) 2026 soulsdweeb212). */
#include <stdint.h> /* system headers come before common.h, whose port.h renames some C library functions */
#include <string.h>

#include "common.h"

#include "draw_switches.h"

extern s16 D_800619B2; /* how many chains D_80060BA0 holds */
extern s16 D_800619B4; /* how many of them func_80002730 has chosen, in D_80061D40 */

/* The keys of the work blocks the game draws (func_80002730, func_800025B0): a list only, or a mesh. */
#define KEY_LIST 0
#define KEY_MESH 1

/* SceneNode.unk18: the draw group, and the bit of a hidden node. */
#define NODE_GROUP 0x7F
#define NODE_HIDDEN 0x80

#define GROUP_HUD 5
#define OVERLAY_MATCH 4

/* The names of the two flat nodes of group 5 that are not the HUD. */
#define PAUSE_MENU_NODE (&D_80151F00)
#define FADE_NODE (&D_80158F18)

/* As many as the scene's list holds, so there is always room. */
#define MOST_NODES 900
_Static_assert(sizeof(D_80060BA0) / sizeof(D_80060BA0[0]) == MOST_NODES, "the scene's list has another size");

typedef struct {
    SceneNode *node;
    u8 group_before;
} HiddenNode;

/* The nodes hidden for the last frame. */
static HiddenNode g_hidden[MOST_NODES];
static u32 g_hidden_count;
static int g_hid_hud; /* one of them was hidden by "hide the HUD" */

static u32 g_hidden_groups; /* bit n: group n is switched off */
static int g_hud_from_option;
static int g_hud_from_setting;
static int g_hud_from_inspector;

static DrawSwitchCounts g_counts;
static DrawSwitchFault g_fault;

static int in_match(void) {
    return port_loaded_overlay(PORT_SLOT_1) == OVERLAY_MATCH;
}

static int group_of(const SceneNode *node) {
    return node->unk18 & NODE_GROUP;
}

static int is_hidden(const SceneNode *node) {
    return (node->unk18 & NODE_HIDDEN) != 0;
}

/* The HUD's nodes are flat; group 5 also has pieces of the arena that are not. */
static int is_hud_node(const SceneNode *node) {
    const int flat_in_hud_group = group_of(node) == GROUP_HUD && node->unk19 != 0;

    return flat_in_hud_group && node != PAUSE_MENU_NODE && node != FADE_NODE;
}

static int hud_is_switched_off(void) {
    return g_hud_from_option || g_hud_from_setting || g_hud_from_inspector;
}

static int is_hidden_as_hud(const SceneNode *node) {
    return hud_is_switched_off() && is_hud_node(node);
}

static int is_switched_off(const SceneNode *node) {
    const int group = group_of(node);
    u32 groups = g_hidden_groups;

    if (g_fault == DRAW_SWITCH_HIDE_OTHER_GROUP) {
        groups <<= 1;
    }
    if (group < DRAW_GROUPS && (groups & (1u << group)) != 0) {
        return 1;
    }
    return is_hidden_as_hud(node);
}

/* Whether one of func_80002730's passes draws such a chain: every mesh, and the lists of five groups. */
static int is_drawn_kind(const WorkBlock *chain) {
    const int group = group_of(chain->node);

    if (chain->key == KEY_MESH) {
        return 1;
    }
    if (chain->key != KEY_LIST) {
        return 0;
    }
    return group == 0 || group == 3 || group == 4 || group == 5 || group == 6;
}

static void hide(SceneNode *node) {
    HiddenNode *hidden = &g_hidden[g_hidden_count];

    g_hid_hud |= is_hidden_as_hud(node);
    hidden->node = node;
    hidden->group_before = node->unk18;
    g_hidden_count++;
    node->unk18 |= NODE_HIDDEN;
}

void draw_switches_choose_begin(void) {
    const int anything_off = g_hidden_groups != 0 || hud_is_switched_off();
    s32 i;

    g_hidden_count = 0;
    g_hid_hud = 0;
    if (!anything_off || !in_match() || g_fault == DRAW_SWITCH_IGNORE) {
        return;
    }
    for (i = 0; i < D_800619B2; i++) {
        const WorkBlock *chain = D_80060BA0[i];

        if (!is_hidden(chain->node) && is_drawn_kind(chain) && is_switched_off(chain->node)) {
            hide(chain->node);
        }
    }
}

static void put_nodes_back(void) {
    u32 i;

    for (i = 0; i < g_hidden_count; i++) {
        const HiddenNode *hidden = &g_hidden[i];

        if (hidden->node->unk18 != (hidden->group_before | NODE_HIDDEN)) {
            g_counts.changed++;
        }
        if (g_fault != DRAW_SWITCH_KEEP_HIDDEN) {
            hidden->node->unk18 = hidden->group_before;
        }
    }
}

/* A chain of one block without a node, vertices or a list. */
static WorkBlock g_empty_chain;

static void choose_empty_chain(void) {
    D_80061D40[0] = &g_empty_chain;
    D_800619B4 = 1;
}

void draw_switches_choose_end(void) {
    if (g_hidden_count == 0) {
        return;
    }
    g_counts.frames++;
    g_counts.nodes += g_hidden_count;
    g_counts.hud_frames += g_hid_hud != 0;
    put_nodes_back();
    if (D_800619B4 == 0 && g_fault != DRAW_SWITCH_NO_EMPTY_PICTURE) {
        choose_empty_chain();
    }
}

void draw_switches_set_groups(uint32_t groups) {
    g_hidden_groups = groups;
}

uint32_t draw_switches_groups(void) {
    return g_hidden_groups;
}

void draw_switches_set_hud_option(int hide_hud) {
    g_hud_from_option = hide_hud;
}

void draw_switches_set_hud_setting(int hide_hud) {
    g_hud_from_setting = hide_hud;
}

void draw_switches_set_hud_inspector(int hide_hud) {
    g_hud_from_inspector = hide_hud;
}

int draw_switches_hud_inspector(void) {
    return g_hud_from_inspector;
}

int draw_switches_hud_elsewhere(void) {
    return g_hud_from_option || g_hud_from_setting;
}

size_t draw_switches_read_blocks(InspectorDrawBlock *blocks, size_t most) {
    const size_t count = (size_t)D_800619B2;
    const int switches_act = in_match();
    size_t i;

    for (i = 0; i < count && i < most; i++) {
        const WorkBlock *chain = D_80060BA0[i];
        const SceneNode *node = chain->node;
        InspectorDrawBlock *block = &blocks[i];

        block->group = (uint8_t)group_of(node);
        block->hidden_by_game = is_hidden(node) || !is_drawn_kind(chain);
        block->switched_off = switches_act && is_switched_off(node);
        block->flat = node->unk19 != 0;
        block->mesh = chain->key == KEY_MESH;
        block->depth = chain->unk28;
        block->z = chain->unkC[5];
    }
    return count;
}

const InspectorDrawSwitches draw_switches_for_window = {
    .set_groups = draw_switches_set_groups,
    .groups = draw_switches_groups,
    .set_hud_inspector = draw_switches_set_hud_inspector,
    .hud_inspector = draw_switches_hud_inspector,
    .set_hud_setting = draw_switches_set_hud_setting,
    .hud_elsewhere = draw_switches_hud_elsewhere,
    .read_blocks = draw_switches_read_blocks,
};

/* ---- For the developer match's checks and the tests ---- */

DrawSwitchCounts draw_switches_counts(void) {
    return g_counts;
}

uint32_t draw_switches_left_hidden(void) {
    u32 left = 0;
    u32 i;

    for (i = 0; i < g_hidden_count; i++) {
        left += g_hidden[i].node->unk18 != g_hidden[i].group_before;
    }
    return left;
}

void draw_switches_count_drawn(DrawnChains *drawn) {
    s32 i;

    memset(drawn, 0, sizeof(*drawn));
    for (i = 0; i < D_800619B4; i++) {
        const SceneNode *node = D_80061D40[i]->node;
        int group;

        if (node == NULL) {
            continue; /* the empty chain */
        }
        group = group_of(node);
        if (group < DRAW_GROUPS) {
            drawn->groups[group]++;
        }
        drawn->hud += is_hud_node(node);
        drawn->pause_menu += node == PAUSE_MENU_NODE;
        drawn->fade += node == FADE_NODE;
    }
}

void draw_switches_plant_fault(DrawSwitchFault fault) {
    g_fault = fault;
}
