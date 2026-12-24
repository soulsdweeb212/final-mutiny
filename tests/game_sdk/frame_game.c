/* The game's side of the game_sdk_frame test (frame.c). It is compiled with the game's headers and settings, like a
 * game file, and calls the game's functions from the game's main thread, as func_80026888 and overlay 4 do.
 *
 * It also checks, while it compiles, that src/game_sdk.h declares the Nintendo functions as port_decls.h does (the
 * compiler rejects two declarations of one name with different types), and that the records that src/game_sdk.c reads
 * are where port.h and port_decls.h put them. */
#include "common.h"

#include <string.h>

#include "game_sdk.h"

#include "frame.h"

/* src/game_sdk.c's Task and ReadRequest. */
_Static_assert(offsetof(GfxTask, flags) == 0xC && offsetof(GfxTask, framebuffer) == 0x10 &&
               offsetof(GfxTask, task.type) == 0x18 && offsetof(GfxTask, task.data_ptr) == 0x70 &&
               offsetof(GfxTask, task.data_size) == 0x78 && offsetof(GfxTask, doneQueue) == 0x90 &&
               offsetof(GfxTask, doneMsg) == 0x98 && sizeof(GfxTask) == 0xA0,
               "port.h's GfxTask has changed: src/game_sdk.c's Task must follow it");
#define REQUEST(field) (offsetof(AnimChannel, mb[0].field) - offsetof(AnimChannel, mb[0]))
_Static_assert(REQUEST(retQueue) == 0x8 && REQUEST(dramAddr) == 0x10 && REQUEST(devAddr) == 0x18 &&
               REQUEST(size) == 0x1C && REQUEST(piHandle) == 0x20,
               "port_decls.h's AnimChannel has changed: src/game_sdk.c's ReadRequest must follow it");
_Static_assert(sizeof(((AnimChannel *)0)->mq[0]) >= 0x18, "a queue has the N64's 0x18 bytes");

const char *g_fault = "";

static int fault(const char *name) {
    return strcmp(g_fault, name) == 0;
}

/* ---- Frames: the render thread func_80003138 ---- */

void func_80001340(void);
void func_80003094(void);
void func_800030F4(void);
WorkBlock *work_block_alloc(void);
extern u8 D_80043614;
extern u8 D_80043618[];
extern f64 D_80055828;
extern s16 D_800619B0;
extern s16 D_800619B2;

static SceneNode g_nodes[3];
static Gfx g_mesh_list[1] = { { 0xDF000000, 0 } };
static FrameRecord g_frames[2];
static u8 g_lost_queue[0x18];
static s32 g_lost_msgs[2];

/* Gives the render thread count meshes to draw, at most 3, each with another key than the one before, so that each
 * needs a graphics task of its own (func_800028B4). The nodes' bytes unk18 and the keys are the ones that
 * func_80002730 looks for first. */
static void set_meshes(s32 count) {
    static const u8 order[3] = { 0, 0, 6 };
    static const s32 key[3] = { 0, 1, 0 };
    s32 i;

    D_800619B0 = 0;
    for (i = 0; i < count; i++) {
        WorkBlock *block = work_block_alloc();

        g_nodes[i].unk18 = order[i];
        g_nodes[i].unk19 = 1; /* no colours */
        g_nodes[i].dl = g_mesh_list;
        block->key = key[i];
        block->node = &g_nodes[i];
        block->dl = g_mesh_list;
        D_80060BA0[i] = block;
    }
    D_800619B2 = count;
}

/* Hands a frame over as func_800E1E60 does. The brackets in the log are the call and its return. */
static void hand_over(s32 count) {
    static s32 index;

    set_meshes(count);
    frame_note("(");
    func_80003050(&g_frames[index]);
    frame_note(") ");
    index ^= 1;
}

void frame_main(void) {
    D_80043614 = 1; /* not set up yet */
    D_80055828 = 1.0;  /* func_800024F8 finds every mesh in sight */
    D_80043618[0] = 0; /* and the mesh with key 1 is looked for first */
    func_80001340();
    frame_note("ready ");
    if (fault("lost-done")) {
        /* The first task's done message goes where the render thread does not look. */
        func_80036B60(g_lost_queue, g_lost_msgs, 2);
        D_8005D8E0[0]->task.doneQueue = g_lost_queue;
    }
    hand_over(0); /* an empty list */
    hand_over(3);
    hand_over(3);
    frame_note("[");
    func_800030F4(); /* waits until the render thread has nothing to do */
    frame_note("] ");
    hand_over(1);
    func_80003094();
    func_800030F4();
    frame_note("end");
}

/* ---- An animation's stream from the ROM: func_80011340 ---- */

void func_80011D64(void);
void func_80011EE0(void);
void func_80012B24(s16);

#define FIRST_ANIMATION 0x2DD9 /* animations are the resources from here on (func_80011A54) */
#define CHUNK 0x62             /* what func_80011340 reads at a time */

/* The first animation that the ROM holds uncompressed, in at least chunks whole pieces. */
static s32 find_animation(u32 chunks) {
    ResDesc desc;
    s32 id;

    for (id = FIRST_ANIMATION; id <= (s32)RES_COUNT; id++) {
        func_80003BD0(&desc, id);
        if (desc.packed == 0 && desc.size >= (s32)(4 + chunks * CHUNK) && (desc.size - 4) % CHUNK == 0) {
            return id;
        }
    }
    return 0;
}

void stream_main(void) {
    AnimChannel *c = &D_80069F20[2];
    ResDesc desc;
    s32 id = find_animation(9);
    u32 chunks;
    u32 i;

    frame_expect(id != 0, "the ROM has an animation to test with");
    func_80003BD0(&desc, id);
    chunks = (desc.size - 4) / CHUNK;
    func_80011D64();
    func_80012A8C(2, id); /* starts the stream, as func_80012130 does */
    for (i = 0; i < chunks; i++) {
        if (i != 0) {
            func_80012B24(2); /* the next piece */
        }
        if (fault("flip") && i == 3) {
            c->buf[c->cur][7] ^= 1;
        }
        frame_expect(frame_same_as_rom(c->buf[c->cur], desc.start + 4 + i * CHUNK, CHUNK),
                     "each piece of the stream is in the buffer that the game reads, as the ROM has it");
    }
    frame_expect(c->remain == 0 && c->busy == 0, "the stream has ended");
    func_80012B24(2); /* one too many: it neither reads nor waits */
    func_80012A8C(1, id);
    func_80012A8C(1, id); /* started again in the middle */
    frame_expect(D_80069F20[1].busy == 1, "a stream that has not ended");
    func_80011EE0(); /* waits for its last read, then frees the buffers */
    frame_expect(c->buf[0] == NULL && D_80069F20[1].buf[1] == NULL, "the buffers are freed");
}

/* ---- The waits for songs ---- */

void func_80003420(void);
void func_800036DC(void);
void func_80017C64(s32 song, s16 vol, s8 flag);
s16 func_8000390C(void);
extern s16 D_800480D8[];
extern s16 D_80048180[];
extern s16 *D_80048230[];
extern s32 D_800484E8;
extern u8 *D_80048500;
extern s16 D_80048504;
extern s16 D_80048506;
extern s16 D_80048508;
extern s8 D_8004850A;
extern s32 D_8004850C[4];
extern s32 D_80043620;
extern s16 D_80043626;

static s16 g_parts[4];

static u32 song_word(const u8 *song, u32 at) {
    return (u32)song[at] << 24 | (u32)song[at + 1] << 16 | (u32)song[at + 2] << 8 | song[at + 3];
}

/* How many channels libmus plays a song on, as MusAsk counts them: one for each line that has a stream (the song's
 * header: the number of lines at +4, the offset of their streams' table at +0xC), and one for its master track (+0x24)
 * if it has one. */
static s32 song_channels(const u8 *song) {
    u32 lines = song_word(song, 4);
    u32 streams = song_word(song, 0xC);
    s32 count = song_word(song, 0x24) != 0;
    u32 line;

    for (line = 0; line < lines; line++) {
        count += song_word(song, streams + 4 * line) != 0;
    }
    return count;
}

#define SONG_PARTS_FIRST 0x2C1

/* song_channels of the song resource id. */
static s32 resource_song_channels(s32 id) {
    static u8 song[0x4000];
    ResDesc desc;

    func_80003BD0(&desc, id);
    frame_expect(desc.size > 0 && desc.size <= (s32)sizeof(song), "a song of the four parts fits the test's buffer");
    if (desc.size <= 0 || desc.size > (s32)sizeof(song)) {
        return -1;
    }
    func_80003C94(id, song);
    return song_channels(song);
}

/* The retraces' queue of the songs' frames. */
static u8 g_song_queue[0x18];
static s32 g_song_msgs[2];
static u64 g_song_client;

/* Waits until the next retrace has come (the queue may still hold an older message). */
static void next_retrace(void) {
    u32 before = game_sdk_retraces();
    s32 msg;

    while (game_sdk_retraces() == before) {
        func_80036CD0(g_song_queue, &msg, 1);
    }
}

/* Asks for song every frame, as overlay 4's loop does, until it is the current one; a frame takes two retraces, as the
 * game's frames on the PC. Returns how many frames it took, or -1 when it never came. The frame that the song came in
 * ends before it returns, so the next question comes a frame later, as in the game (a song stopped before the player's
 * next tick would end at that tick, src/game_sdk.c "Sound"). */
static s32 play(s32 song) {
    s32 frames;

    for (frames = 1; frames <= 60; frames++) {
        func_80017C64(song, 0x1E, 1);
        if (D_80048504 == song) {
            next_retrace();
            next_retrace();
            return frames;
        }
        if (fault("song-plays-on") && D_80043620 != 0) {
            static u8 other[0x2C]; /* a song's header with no line and no master track */

            D_80043620 = func_80027214(other);
        }
        next_retrace();
        next_retrace();
    }
    return -1;
}

void song_main(void) {
    s32 id;
    s32 first;
    s32 part_channels[4];

    /* Two songs of one part each, the song resource 0x2C1, and one of four: the game's own song of four parts, 0x2C1
     * to 0x2C4 (route 2's), whose 24 channels fit in libmus's 28. */
    for (id = 0; id < 4; id++) {
        g_parts[id] = (s16)(SONG_PARTS_FIRST + id);
        part_channels[id] = resource_song_channels(g_parts[id]);
    }
    D_800480D8[0] = -1;
    D_800480D8[1] = SONG_PARTS_FIRST;
    D_800480D8[2] = SONG_PARTS_FIRST;
    D_800480D8[3] = 0x4000 | 0x100 | 1;
    D_80048230[1] = g_parts;
    D_80048180[1] = D_80048180[2] = D_80048180[3] = 0x80;
    D_80043620 = 0;
    D_80043626 = 0;
    D_80048500 = NULL;
    memset(D_8004850C, 0, sizeof(D_8004850C));
    D_800484E8 = -1;
    D_80048504 = -1;
    D_80048506 = -1;
    D_80048508 = -1;
    D_8004850A = -1;

    func_80003420();
    func_80036B60(g_song_queue, g_song_msgs, 2);
    func_80000D38(NULL, &g_song_client, g_song_queue);
    /* func_80017C64 stops the old song with speed 0x1E, so it fades out over 31 retraces: it still plays at the 16th
     * frame's call and has ended at the 17th; 15 frames later (D_80048508) the next song starts, at the 32nd. */
    first = play(1);
    frame_expect(first == 1, "the first song starts at once");
    frame_expect(func_8000390C() == 1 && func_800276F8(2) == part_channels[0], "the first song plays");
    first = play(2);
    frame_expect(first == 32, "the second song starts 15 frames after the first has faded out");
    frame_expect(func_800276F8(2) == part_channels[0], "one song plays");
    /* The song of four parts loads at the 32nd frame as well, and is the current one after 16 frames of cross-fade
     * (D_8004850A). */
    first = play(3);
    frame_expect(first == 49, "the song of four parts starts 15 frames after the second has faded out");
    frame_expect(func_800276F8(2) == part_channels[0] + part_channels[1] + part_channels[2] + part_channels[3] &&
                     func_8002782C(D_8004850C[3]) == part_channels[3],
                 "its four parts play");
    /* The parts are asked about at the 17th frame, which sets D_80048508 again. */
    first = play(1);
    frame_expect(first == 33, "the first song starts again once the four parts have faded out");
    func_800036DC(); /* stops everything and asks in a loop until nothing plays */
    frame_expect(func_800276F8(3) == 0 && D_80043626 == 1, "all sound has ended");
}

/* ---- The controllers ---- */

s32 func_800056C0(void);
void func_80005818(s16);
void func_80005BD8(s8);
void func_80005DA4(s8);

typedef struct {
    u8 pad0[4];
    u16 button;
    u16 press;
    u16 release;
    s8 x;
    s8 y;
} PadState;
extern PadState D_8009EDA0[4];
extern u8 D_80063538;
extern u8 D_80063539;

void pads_main(void) {
    s32 i;

    frame_expect(func_800056C0() == 0 && D_80063538 == 0xF, "four controllers are found");
    func_80005DA4(0);
    func_80005BD8(0xF);
    for (i = 1; i <= 12; i++) { /* the game looks for another controller's pak every frame, and then for new ones */
        func_80005818(0);
        if (i == 1) {
            func_80005818(0); /* the second read of this round: the hook presses A for reads 3 and 4 */
        }
        frame_expect(D_8009EDA0[0].button == 0 && D_8009EDA0[3].button == 0, "nothing pressed on controllers 1 and 4");
        frame_expect(D_8009EDA0[1].press == (i == 2 ? 0x8000 : 0), "A is pressed once");
        frame_expect(D_8009EDA0[1].button == (i == 2 || i == 3 ? 0x8000 : 0), "A is held for two reads");
        frame_expect(D_8009EDA0[1].release == (i == 4 ? 0x8000 : 0), "A is released once");
    }
    func_80005818(1); /* as a caller that is about to load something does */
    func_80005DA4(1); /* stops the motors, over the next frames */
    for (i = 0; i < 6; i++) {
        func_80005818(0);
    }
    frame_expect(D_80063539 == 0xF, "the controllers stay");
}

/* ---- The Rumble Pak: the game's own motor code ----
 * frame.c gives controller 1 a Rumble Pak and notes each start ("0+") and stop ("0-") of its motor; this notes "|"
 * after each read of the controllers. func_80005D34 asks for the motor, func_80005D64 lets it go, func_80005DA4 lets
 * all four go, as the match does when it is paused or ends; func_80005818 does what they ask. */

void func_80005D34(s16);
void func_80005D64(s16);
extern s8 D_8006353C[4]; /* 1: the motor is wanted */
extern s8 D_80063544[4]; /* from 0: the frames it has run; below 0: it is being stopped */
extern u8 D_8006353B;    /* bit n: controller n + 1 has a Rumble Pak (the last look found one) */

/* Reads the controllers this many times, a "|" after each. */
static void reads(s32 count) {
    s32 i;

    for (i = 0; i < count; i++) {
        func_80005818(0);
        frame_note("|");
    }
}

void rumble_main(void) {
    func_800056C0(); /* the boot: finds the pak and stops its motor */
    frame_note("boot ");
    frame_expect(D_8006353B == 0x1, "the game finds the Rumble Pak of controller 1 only");
    func_80005DA4(0);
    func_80005BD8(0xF);
    func_80005D34(0);
    reads(5);
    frame_note(" ");
    frame_expect(D_8006353C[0] == 1 && D_80063544[0] > 0, "the motor runs, and the game counts its frames");
    func_80005D64(0);
    reads(5);
    frame_note(" ");
    func_80005D34(0);
    reads(2);
    func_80005DA4(1); /* as a pause */
    reads(5);
}
