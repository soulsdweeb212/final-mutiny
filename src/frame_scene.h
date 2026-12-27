/* Where everything 3D is in a frame of the game: for the pictures the window draws between two of the game's frames
 * (src/frame_blend.h). The game places every 3D thing with one matrix (gSPForceMatrix) of a work block; a block belongs
 * to a scene node, and a node may hang from another (the parts of a wrestler from its body). This reads them for the
 * frame the game handed over last, by their types; the rest of the port sees only these plain values. C and C++.
 * Adapted from Turnbuckle Dive's src/frame_scene.h (MIT, Copyright (c) 2026 soulsdweeb212). */
#ifndef FM_FRAME_SCENE_H
#define FM_FRAME_SCENE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The game's scene list D_80060BA0 has room for 900 chains of work blocks (port_decls.h). A node is listed once, and
 * after the nodes it hangs from. */
#define FRAME_SCENE_BLOCKS 1024
#define FRAME_SCENE_OBJECTS 1024

/* A work block has a matrix for each of the game's two frame buffers (WorkBlock.mtx), and the render thread chooses
 * which one a frame's display list uses (func_80003138's local field), so both are kept. */
#define FRAME_SCENE_BANKS 2

typedef struct {
    const void *object; /* the scene node, the same address from one frame to the next */
    int parent;         /* which object of the list it hangs from, or -1 */
    float world[4][4];  /* its place, turn and size in the world: a point times the matrix */
} FrameObject;

typedef struct {
    const void *matrix[FRAME_SCENE_BANKS]; /* the block's two matrices; the frame's display list uses one of them */
    const void *mesh;  /* the first block of its chain: the blocks of a chain are parts of one mesh, whose triangles
                        * may join vertices of several parts */
    int object;        /* which object of the list it belongs to */
} FrameBlock;

typedef struct {
    float camera[4][4];    /* from the world to the picture: the camera's place and turn, then its perspective */
    int32_t overlays[2];   /* the overlays loaded in slots 1 and 2 (src/overlay.h): after another one has loaded, the
                            * same address may hold another node */
    int object_count;
    int block_count;
    FrameObject objects[FRAME_SCENE_OBJECTS];
    FrameBlock blocks[FRAME_SCENE_BLOCKS];
} FrameScene;

/* Reads the frame the game handed over last. Call it at the frame's last graphics task (src/game_sdk.h), while the
 * game stands still. The blocks that the game left out of the draw list because they are outside the picture are read
 * too: their place is known, and the next frame may draw them. Left out are hidden nodes, whose place may be an old
 * one, and flat ones (the HUD, the fades), which are placed straight in the picture; func_800022D8 leaves out the
 * same ones. */
void frame_scene_read(FrameScene *out);

/* A function that reads the scene, as MatchWindowOptions.read_scene takes it (src/dev/match_window.h). */
typedef void (*FrameSceneRead)(FrameScene *out);

#ifdef __cplusplus
}
#endif

#endif
