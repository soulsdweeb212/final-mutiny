/* draw_switches: the draw switches (src/draw_switches.c) on a small scene of the test's own. It is compiled with the
 * game's headers and settings, as src/draw_switches.c is, and gives it the game's variables itself, so it needs no ROM
 * and CI runs it.
 *
 * The scene has a node for each case: the groups of a match, a node that the game hides, the HUD, the pause menu, the
 * fade and a piece of the arena in the HUD's group. choose() stands for func_80002730: it takes every node without the
 * hidden bit. The test checks which nodes it takes, and that every node has its own group back afterwards.
 *
 * Usage: draw_switches [CONTROL]. Each control must fail, which shows that the test sees the fault:
 *   fault       something writes a node between the two hooks: "FAIL: a node changed while hidden"
 *   other       the switches hide the group after the one asked for: "FAIL: group 0 hides its own nodes only"
 *   keep        the switches put nothing back: "FAIL: every node has its group back"
 *   no-empty    a scene with everything hidden gets no empty chain: "FAIL: with nothing left to draw"
 * Exit code: 0 passed, 1 failed, 2 wrong arguments. */
#include <stdio.h> /* system headers come before common.h, whose port.h renames some C library functions */
#include <string.h>

#include "common.h"

#include "draw_switches.h"

/* ---- The game's variables and the port's answer, which the switches read ---- */

WorkBlock *D_80060BA0[900];
WorkBlock *D_80061D40[900];
s16 D_800619B2;
s16 D_800619B4;
SceneNode D_80151F00; /* the pause menu */
SceneNode D_80158F18; /* the fade */

static int g_overlay = 4;

s32 port_loaded_overlay(s32 slot) {
    return slot == PORT_SLOT_1 ? g_overlay : 0;
}

/* ---- The scene ---- */

#define HIDDEN 0x80
#define LIST 0
#define MESH 1
#define NEVER_DRAWN 0x80 /* a key that no pass draws */

typedef enum {
    ARENA,
    ARENA_HIDDEN_BY_GAME,
    MAT,
    POST,
    MAN,
    ROPE,
    HUD_METER,
    HUD_HIDDEN_BY_GAME,
    PAUSE_MENU,
    FADE,
    ARENA_IN_HUD_GROUP,
    GROUP_1_LIST, /* no pass draws the lists of group 1 */
    NODES
} NodeName;

typedef struct {
    u8 group;
    u8 flat;
    s32 key;
} NodeKind;

static const NodeKind kKinds[NODES] = {
    [ARENA] = { 0, 0, MESH },
    [ARENA_HIDDEN_BY_GAME] = { 0 | HIDDEN, 0, LIST },
    [MAT] = { 6, 0, LIST },
    [POST] = { 3, 0, LIST },
    [MAN] = { 4, 0, LIST },
    [ROPE] = { 4, 0, MESH },
    [HUD_METER] = { 5, 1, LIST },
    [HUD_HIDDEN_BY_GAME] = { 5 | HIDDEN, 1, LIST },
    [PAUSE_MENU] = { 5, 1, LIST },
    [FADE] = { 5, 1, LIST },
    [ARENA_IN_HUD_GROUP] = { 5, 0, LIST },
    [GROUP_1_LIST] = { 1, 0, LIST },
};

#define BIT(name) (1u << (name))
#define ALL_NODES (BIT(NODES) - 1)
#define HIDDEN_BY_GAME (BIT(ARENA_HIDDEN_BY_GAME) | BIT(HUD_HIDDEN_BY_GAME))
#define SHOWN_BY_GAME (ALL_NODES & ~HIDDEN_BY_GAME)
#define WHOLE_HUD_GROUP (BIT(HUD_METER) | BIT(PAUSE_MENU) | BIT(FADE) | BIT(ARENA_IN_HUD_GROUP))

static SceneNode g_own_nodes[NODES];
static WorkBlock g_blocks[NODES];

static int g_failures;

static void expect(int ok, const char *what) {
    if (!ok) {
        printf("FAIL: %s\n", what);
        g_failures++;
    }
}

static SceneNode *node_of(int name) {
    if (name == PAUSE_MENU) {
        return &D_80151F00;
    }
    if (name == FADE) {
        return &D_80158F18;
    }
    return &g_own_nodes[name];
}

static void make_scene(void) {
    int name;

    for (name = 0; name < NODES; name++) {
        SceneNode *node = node_of(name);
        WorkBlock *block = &g_blocks[name];

        memset(node, 0, sizeof(*node));
        memset(block, 0, sizeof(*block));
        node->unk18 = kKinds[name].group;
        node->unk19 = kKinds[name].flat;
        node->work = block;
        block->key = kKinds[name].key;
        block->node = node;
        block->unk28 = (f32)(NODES - name);
        block->unkC[5] = (f32)(10 * name);
        D_80060BA0[name] = block;
    }
    D_800619B2 = NODES;
    D_800619B4 = 0;
}

/* A bit for each node that the frame would draw. */
static u32 nodes_chosen(void) {
    u32 chosen = 0;
    int name;

    for (name = 0; name < NODES; name++) {
        if ((node_of(name)->unk18 & HIDDEN) == 0) {
            chosen |= BIT(name);
        }
    }
    return chosen;
}

static int groups_are_back(void) {
    int name;

    for (name = 0; name < NODES; name++) {
        if (node_of(name)->unk18 != kKinds[name].group) {
            return 0;
        }
    }
    return 1;
}

/* One frame: the first hook, the game's choice, the second hook. Returns the nodes the game chose. */
static u32 choose(void) {
    u32 chosen;

    draw_switches_choose_begin();
    chosen = nodes_chosen();
    draw_switches_choose_end();
    return chosen;
}

static u32 choose_without_group(int group) {
    u32 chosen;

    draw_switches_set_groups(1u << group);
    chosen = choose();
    draw_switches_set_groups(0);
    return chosen;
}

/* ---- The checks ---- */

static void test_off(void) {
    make_scene();
    expect(choose() == SHOWN_BY_GAME, "with no switch on, every node that the game shows is drawn");
    expect(D_800619B4 == 0, "with no switch on, the choice stays as the game made it");
    expect(draw_switches_counts().frames == 0, "with no switch on, nothing counts as hidden");
}

static void test_groups(void) {
    make_scene();
    expect(choose_without_group(0) == (SHOWN_BY_GAME & ~BIT(ARENA)), "group 0 hides its own nodes only");
    expect(choose_without_group(3) == (SHOWN_BY_GAME & ~BIT(POST)), "group 3 hides its own nodes only");
    expect(choose_without_group(4) == (SHOWN_BY_GAME & ~(BIT(MAN) | BIT(ROPE))), "group 4 hides its own nodes only");
    expect(choose_without_group(5) == (SHOWN_BY_GAME & ~WHOLE_HUD_GROUP), "group 5 hides its own nodes only");
    expect(choose_without_group(6) == (SHOWN_BY_GAME & ~BIT(MAT)), "group 6 hides its own nodes only");
    expect(groups_are_back(), "every node has its group back");
    expect(draw_switches_left_hidden() == 0, "no node is left hidden");
}

static void test_hud(void) {
    const u32 without_hud = SHOWN_BY_GAME & ~BIT(HUD_METER);

    make_scene();
    draw_switches_set_hud_option(1);
    expect(choose() == without_hud, "--hide-hud hides the HUD, not the pause menu, the fade or the arena");
    draw_switches_set_hud_setting(0);
    draw_switches_set_hud_inspector(0);
    expect(choose() == without_hud, "the setting and the inspector, both off, leave --hide-hud on");
    draw_switches_set_hud_option(0);
    draw_switches_set_hud_setting(1);
    expect(choose() == without_hud, "the setting hides the HUD");
    draw_switches_set_hud_setting(0);
    draw_switches_set_hud_inspector(1);
    expect(choose() == without_hud, "the inspector hides the HUD");
    draw_switches_set_hud_inspector(0);
    expect(choose() == SHOWN_BY_GAME, "with all three off, the HUD shows");
    expect(groups_are_back(), "the HUD's nodes have their group back");
}

static void test_outside_match(void) {
    make_scene();
    draw_switches_set_groups(0xFF);
    draw_switches_set_hud_option(1);
    g_overlay = 1;
    expect(choose() == SHOWN_BY_GAME, "outside a match nothing is hidden");
    expect(D_800619B4 == 0, "outside a match the choice stays as the game made it");
    g_overlay = 4;
    draw_switches_set_hud_option(0);
    draw_switches_set_groups(0);
}

static void test_nothing_left(void) {
    DrawnChains drawn;
    u32 chains = 0;
    int group;

    make_scene();
    draw_switches_set_groups(0xFF);
    expect(choose() == BIT(GROUP_1_LIST), "with every group off, only what no pass draws is left alone");
    expect(D_800619B4 == 1, "with nothing left to draw, the frame draws one empty chain");
    if (D_800619B4 == 1) {
        const WorkBlock *chain = D_80061D40[0];
        const int empty = chain->key == LIST && chain->node == NULL && chain->next == NULL && chain->vtx == NULL &&
                          chain->dl == NULL;

        expect(empty, "the empty chain draws nothing");
    }
    draw_switches_count_drawn(&drawn);
    for (group = 0; group < DRAW_GROUPS; group++) {
        chains += drawn.groups[group];
    }
    expect(chains == 0, "the empty chain does not count as drawn");

    /* Where the game itself would have drawn nothing, neither do the switches. */
    make_scene();
    D_80060BA0[0] = &g_blocks[GROUP_1_LIST];
    D_80060BA0[1] = &g_blocks[MAT];
    g_blocks[MAT].key = NEVER_DRAWN;
    D_800619B2 = 2;
    choose();
    expect(D_800619B4 == 0, "a scene without anything to draw gets no empty chain");
    draw_switches_set_groups(0);
}

static void test_counts(void) {
    DrawnChains drawn;
    int name;

    make_scene();
    for (name = 0; name < NODES; name++) {
        D_80061D40[name] = &g_blocks[name];
    }
    D_800619B4 = NODES;
    draw_switches_count_drawn(&drawn);
    expect(drawn.groups[4] == 2 && drawn.groups[6] == 1, "the chains drawn are counted by group");
    expect(drawn.hud == 2 && drawn.pause_menu == 1 && drawn.fade == 1, "the HUD, the pause menu and the fade count apart");
}

static void test_blocks(void) {
    InspectorDrawBlock blocks[NODES];

    make_scene();
    draw_switches_set_groups(1u << 4);
    expect(draw_switches_read_blocks(blocks, NODES) == NODES, "the draw order has every chain");
    draw_switches_set_groups(0);
    expect(blocks[MAN].switched_off && blocks[ROPE].switched_off, "the draw order names what is switched off");
    expect(!blocks[POST].switched_off && !blocks[POST].hidden_by_game, "the draw order names what is drawn");
    expect(blocks[ARENA_HIDDEN_BY_GAME].hidden_by_game && blocks[GROUP_1_LIST].hidden_by_game,
           "the draw order names what the game does not draw");
    expect(blocks[ROPE].mesh && !blocks[MAN].mesh && blocks[HUD_METER].flat && !blocks[MAN].flat,
           "the draw order names the kind");
    expect(blocks[MAN].depth == (float)(NODES - MAN) && blocks[MAN].z == (float)(10 * MAN),
           "the draw order has the depth and z");
    expect(draw_switches_read_blocks(blocks, 1) == NODES, "a short table still hears of every chain");
}

static void test_change_meanwhile(int fault) {
    make_scene();
    draw_switches_set_groups(1u << 3);
    draw_switches_choose_begin();
    if (fault) {
        node_of(POST)->unk18 = 4;
    }
    draw_switches_choose_end();
    draw_switches_set_groups(0);
    expect(draw_switches_counts().changed == 0, "a node changed while hidden");
}

int main(int argc, char **argv) {
    const char *control = argc == 2 ? argv[1] : "";
    const int fault = strcmp(control, "fault") == 0;

    if (strcmp(control, "other") == 0) {
        draw_switches_plant_fault(DRAW_SWITCH_HIDE_OTHER_GROUP);
    } else if (strcmp(control, "keep") == 0) {
        draw_switches_plant_fault(DRAW_SWITCH_KEEP_HIDDEN);
    } else if (strcmp(control, "no-empty") == 0) {
        draw_switches_plant_fault(DRAW_SWITCH_NO_EMPTY_PICTURE);
    } else if (argc != 1 && !fault) {
        fprintf(stderr, "usage: draw_switches [fault | other | keep | no-empty]\n");
        return 2;
    }
    test_off();
    test_groups();
    test_hud();
    test_outside_match();
    test_nothing_left();
    test_counts();
    test_blocks();
    test_change_meanwhile(fault);
    printf("draw_switches: %s\n", g_failures == 0 ? "passed" : "FAILED");
    return g_failures == 0 ? 0 : 1;
}
