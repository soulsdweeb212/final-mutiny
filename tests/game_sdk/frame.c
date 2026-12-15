/* game_sdk_frame: the port's Nintendo and sound functions (src/game_sdk.c) under the game's own code, compiled from the
 * decompilation, on the user's ROM:
 * 1. frames: func_80001340 sets the renderer up and starts the render thread func_80003138; then the main thread hands
 *    it frames with nothing to draw and with three graphics tasks, and waits for it (func_80003050, func_800030F4).
 *    The order of every retrace, random number, task and return is compared with the order that the game's code asks
 *    for: there is one random number for each frame, and one for a wait of the same length without a frame.
 * 2. stream: func_80011340 reads an animation piece by piece; each piece is compared with the ROM.
 * 3. songs: func_80017C64 changes from song to song, which waits for the old one to end, and func_800036DC waits until
 *    nothing sounds.
 * 4. pads: func_800056C0 and func_80005818 read the controllers.
 * 5. rumble: with a Rumble Pak on controller 1, func_80005818 starts and stops its motor as func_80005D34,
 *    func_80005D64 and func_80005DA4 ask; the order of the motor's starts and stops is compared with what the game's
 *    code does (frame_game.c's rumble_main says what that is).
 * The game's side of it is frame_game.c.
 *
 * Usage: game_sdk_frame [CONTROL]. Each control must fail, which shows that the test sees the fault:
 *   lost-done      a task's done message goes to another queue: the program stops
 *   no-task-queue  the port is not told the queue of the graphics tasks: the program stops
 *   flip           one bit of the stream is changed: "FAIL: each piece of the stream"
 *   song-plays-on  a song starts whenever one is stopped: "FAIL: the second song starts"
 *   no-rumble-pak  the program gives no Rumble Pak: "FAIL: the game finds the Rumble Pak"
 * Exit code: 0 passed, 1 failed, 2 wrong arguments, 3 the port stopped the program, 77 skipped (no ROM). */
#include "frame.h"

#include "check.h"
#include "game_sdk.h"
#include "resources.h"
#include "rom.h"

#define EXIT_SKIP 77

int32_t *func_80000F8C(void); /* the queue that the game sends its graphics tasks to */

static const Rom *g_rom;

void frame_expect(int ok, const char *what) {
    expect(ok, what);
}

void frame_note(const char *text) {
    note("%s", text);
}

int frame_same_as_rom(const void *loaded, uint32_t rom, uint32_t size) {
    return rom + size <= g_rom->size && memcmp(loaded, g_rom->data + rom, size) == 0;
}

typedef struct {
    const void *framebuffers[2]; /* of the last two last tasks */
    uint32_t reads;              /* of the controllers */
} Seen;

static void on_draw(void *user, const GameSdkTask *task) {
    Seen *seen = user;

    note(task->last ? "D!" : "D");
    expect(task->count > 10 && task->framebuffer != NULL, "a task has commands and a frame buffer");
    if (task->last) {
        expect(task->framebuffer != seen->framebuffers[1], "two frames in turn have different frame buffers");
        seen->framebuffers[0] = seen->framebuffers[1];
        seen->framebuffers[1] = task->framebuffer;
    }
}

static void on_retrace(void *user, uint32_t number) {
    (void)user;
    (void)number;
    note("R");
}

static uint32_t on_random(void) {
    note("i"); /* for "idle": on the N64 the idle thread draws them */
    return 0;
}

/* The motor of a Rumble Pak (game_sdk_set_rumble). */
static void on_rumble(int channel, int on) {
    note("%d%c", channel, on ? '+' : '-');
}

static void on_read_pads(void *user, GamePad pads[4]) {
    Seen *seen = user;

    seen->reads++;
    if (seen->reads == 3 || seen->reads == 4) {
        pads[1].buttons = 0x8000;
    }
}

int main(int argc, char **argv) {
    static const char *const controls[] = { "lost-done", "no-task-queue", "flip", "song-plays-on", "no-rumble-pak" };
    Seen seen = { { NULL, NULL }, 0 };
    const GameSdkHooks hooks = { &seen, on_draw, on_retrace, on_read_pads };
    const char *path;
    RomStatus status;
    Rom rom;
    size_t i;

    exit_on_abort();
    if (argc == 2) {
        for (i = 0; i < sizeof(controls) / sizeof(controls[0]); i++) {
            if (strcmp(argv[1], controls[i]) == 0) {
                g_fault = argv[1];
            }
        }
    }
    if (argc > 2 || (argc == 2 && g_fault[0] == '\0')) {
        fprintf(stderr, "usage: game_sdk_frame [lost-done | no-task-queue | flip | song-plays-on | no-rumble-pak]\n");
        return 2;
    }
    path = rom_find(NULL);
    status = rom_load(path, &rom);
    if (status == ROM_NOT_FOUND) {
        printf("game_sdk_frame: skipped, no ROM at %s (set FM_ROM to its path)\n", path);
        return EXIT_SKIP;
    }
    if (status != ROM_OK) {
        printf("FAIL: %s: %s\n", path, rom_status_text(status));
        return 1;
    }
    g_rom = &rom;
    rom_attach(&rom);
    res_init();
    game_sdk_set_hooks(&hooks);
    game_sdk_set_idle_random(on_random);

    /* Frame 1 (nothing to draw): the thread starts with two retraces counted, so it goes to work at once; with no task
     * to send it takes one message, a retrace. Frame 2 needs one more retrace before its three tasks, frame 3 both. The
     * call to func_800030F4 takes two, so frame 4 finds them counted. After it func_80003094 takes two and the last
     * func_800030F4 none. Each call returns when the render thread waits for the next frame. */
    game_sdk_run(frame_main, strcmp(g_fault, "no-task-queue") == 0 ? NULL : func_80000F8C());
    expect_log("ready (R) (RiDDD!) (RRiDDD!) [RRi] (D!) RRiend", "the frames");
    game_sdk_set_idle_random(NULL);

    game_sdk_run(stream_main, NULL);
    game_sdk_run(song_main, NULL);
    game_sdk_run(pads_main, NULL);
    expect(seen.reads == 20, "the game reads the controllers once a frame");

    /* The boot stops the motor it finds; a motor that is asked for is first stopped three times more, as after a
     * pause, and then started; one that is let go is stopped three times; and so is each one, after a new look for its
     * pak, when all four are let go. */
    g_log[0] = '\0';
    game_sdk_set_rumble(on_rumble);
    game_sdk_set_rumble_paks(strcmp(g_fault, "no-rumble-pak") == 0 ? 0 : 0x1);
    game_sdk_run(rumble_main, NULL);
    expect_log("0-boot 0-|0-|0-|0+|| 0-|0-|0-||| 0+||0-|0-|0-|||", "the game's motor calls");
    game_sdk_set_rumble_paks(0);
    game_sdk_set_rumble(NULL);

    game_sdk_set_hooks(NULL);
    res_shutdown();
    rom_free(&rom);
    printf("game_sdk_frame: %s\n", g_failures == 0 ? "passed" : "FAILED");
    return g_failures == 0 ? 0 : 1;
}
