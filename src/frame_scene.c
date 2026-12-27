/* Reads where everything 3D is in a frame (src/frame_scene.h). It is compiled with the game's settings and includes the
 * game's headers, so it reads the records by their types (port.h's SceneNode and WorkBlock). It only reads.
 * Adapted from Turnbuckle Dive's src/frame_scene.c (MIT, Copyright (c) 2026 soulsdweeb212). */
#include <stdint.h> /* system headers come before common.h, whose port.h renames some C library functions */
#include <string.h>

#include "common.h"

#include "frame_scene.h"

extern f32 D_80062BA8[4][4]; /* the camera's matrix, view times perspective (func_80001580); func_800022D8 puts every
                              * 3D node through it */
extern s16 D_800619B2;       /* how many chains of work blocks D_80060BA0 holds: the whole scene's */

/* The keys of the work blocks the game draws (func_80002730, func_800025B0): a list only, or a mesh. */
#define KEY_LIST 0
#define KEY_MESH 1

/* SceneNode.unk18's bit of a hidden node, and the slots of src/overlay.h. */
#define NODE_HIDDEN 0x80
#define OVERLAY_SLOT_1 1
#define OVERLAY_SLOT_2 2

/* Where each object is in the list: 1 more than its place, found by its address. Twice as many entries as objects, so
 * a search ends soon. */
#define PLACES (2 * FRAME_SCENE_OBJECTS)
static int g_places[PLACES];

static uint32_t first_place(const SceneNode *node) {
    const uintptr_t address = (uintptr_t)node;
    const uint32_t mixed = (uint32_t)(address >> 3) * 0x9E3779B1u;

    return mixed % PLACES;
}

static uint32_t next_place(uint32_t at) {
    return (at + 1) % PLACES;
}

/* The place in the list of node, which is added, after the nodes it hangs from, when it is not there yet; -1 for
 * none, or when the list is full. */
static int add_object(FrameScene *out, const SceneNode *node) {
    uint32_t at;
    int parent;
    FrameObject *object;

    if (node == NULL) {
        return -1;
    }
    at = first_place(node);
    while (g_places[at] != 0) {
        const int listed = g_places[at] - 1;

        if (out->objects[listed].object == node) {
            return listed;
        }
        at = next_place(at);
    }
    parent = add_object(out, node->parent);
    if (out->object_count == FRAME_SCENE_OBJECTS) {
        return -1;
    }
    /* The nodes it hangs from may have taken the free place found above. */
    while (g_places[at] != 0) {
        at = next_place(at);
    }
    object = &out->objects[out->object_count];
    out->object_count++;
    g_places[at] = out->object_count;
    object->object = node;
    object->parent = parent;
    memcpy(object->world, node->world, sizeof(object->world));
    return out->object_count - 1;
}

static int is_drawn_chain(const WorkBlock *chain) {
    const int drawn_key = chain->key == KEY_LIST || chain->key == KEY_MESH;
    const int hidden = (chain->node->unk18 & NODE_HIDDEN) != 0;

    return drawn_key && !hidden;
}

void frame_scene_read(FrameScene *out) {
    int chain_index;

    memcpy(out->camera, D_80062BA8, sizeof(out->camera));
    out->overlays[0] = port_loaded_overlay(OVERLAY_SLOT_1);
    out->overlays[1] = port_loaded_overlay(OVERLAY_SLOT_2);
    out->object_count = 0;
    out->block_count = 0;
    memset(g_places, 0, sizeof(g_places));
    for (chain_index = 0; chain_index < D_800619B2; chain_index++) {
        WorkBlock *chain = D_80060BA0[chain_index];
        WorkBlock *block;

        if (!is_drawn_chain(chain)) {
            continue;
        }
        for (block = chain; block != NULL; block = block->next) {
            FrameBlock *kept;
            int object;

            if (block->node->unk19 != 0) {
                continue; /* flat */
            }
            object = add_object(out, block->node);
            if (object < 0 || out->block_count == FRAME_SCENE_BLOCKS) {
                return;
            }
            kept = &out->blocks[out->block_count];
            out->block_count++;
            kept->matrix[0] = block->mtx[0];
            kept->matrix[1] = block->mtx[1];
            kept->mesh = chain;
            kept->object = object;
        }
    }
}
