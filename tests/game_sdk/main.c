/* game_sdk: the port's Nintendo and sound functions (src/game_sdk.c) without the game's code and without a ROM, so CI
 * runs it too: the order of messages in a queue, waits between threads, retraces, controllers, sound and the end of a
 * run. tests/game_sdk/frame.c tests the same functions under the game's own code.
 *
 * Usage: game_sdk [CONTROL]. Each control must fail, which shows that the test sees the fault:
 *   swap       exchanges two messages in a queue's memory: "FAIL: the messages come out in the order they went in"
 *   deadlock   waits for a message that nobody sends: the program stops and names the thread and the queue
 *   no-queue   sends to a queue that was never created: the program stops
 *   endless    a song that nobody stops: "FAIL: the song ended"
 *   short      a song stopped with speed 2 where the test counts on 3: "FAIL: a song stopped with speed 3 plays"
 *   classes    MusStop with the effects' flag where the test stops the songs: "FAIL: stopping the songs leaves the
 *              effects"
 *   started    a retrace between a song's start and its stop: "FAIL: a song stopped before the player's next tick"
 *   dropped    a thread waits on the retraces' queue for a message that never comes: the program stops
 *   idle       two random numbers where one is due: "FAIL: a random number for every second retrace"
 *   stick      the hook gives the stick's two numbers in the wrong order: "FAIL: the hook's buttons and stick"
 *   no-pak     the program gives controller 1 no Rumble Pak: "FAIL: a controller with a Rumble Pak"
 *   kept       controller 3 is not taken out while its motor runs: "FAIL: a controller taken out stops its motor"
 *   unheld     the program lets the motors go where it should hold them: "FAIL: a hold stops the motors"
 *   songs-free the Sound Player does not take the hold on the songs: "FAIL: a screen's request waits while the songs
 *              are held"
 *   scene-choosing  the program sets no hooks around the scene's choice: "FAIL: the two hooks around the scene's choice"
 *   anim-hook  the hook hears of no animation (game_sdk_plant_anim_hook_fault): "FAIL: the hook hears of the animation"
 *   song-hold  the hold lets the game's requests go on, as Turnbuckle Dive's does (game_sdk_plant_song_hold_fault):
 *              "FAIL: a screen's request waits while the songs are held"
 * Exit code: 0 passed, 1 failed, 2 wrong arguments, 3 the port stopped the program. */
#include <stdint.h>

#include "audio/music.h"
#include "check.h"
#include "game.h"
#include "game_sdk.h"
#include "slots.h"

static const char *g_control = "";

static int control(const char *name) {
    return strcmp(g_control, name) == 0;
}

typedef struct {
    uint8_t bytes[0x18]; /* what the game has for a queue */
} TestQueue;

static TestQueue g_q, g_r, g_s;
static int32_t g_q_msgs[3], g_r_msgs[1], g_s_msgs[1];

/* ---- The order in a queue ---- */

static void test_fifo(void) {
    int32_t msg = -1;
    int32_t round;
    int32_t got[3];

    func_80036B60(&g_q, g_q_msgs, 3);
    expect(func_80036CD0(&g_q, &msg, 0) == -1 && msg == -1, "an empty queue gives nothing to who does not wait");
    for (round = 0; round < 5; round++) { /* the queue starts at another place each round */
        expect(func_80036E00(&g_q, 10 * round + 1, 0) == 0, "a queue with room takes a message");
        func_80036E00(&g_q, 10 * round + 2, 1);
        func_80036E00(&g_q, 10 * round + 3, 1);
        expect(func_80036E00(&g_q, 99, 0) == -1, "a full queue refuses a message");
        if (control("swap")) {
            int32_t hold = g_q_msgs[0];

            g_q_msgs[0] = g_q_msgs[1];
            g_q_msgs[1] = hold;
        }
        func_80036CD0(&g_q, &got[0], 1);
        func_80036CD0(&g_q, &got[1], 1);
        func_80036CD0(&g_q, &got[2], 0);
        expect(got[0] == 10 * round + 1 && got[1] == 10 * round + 2 && got[2] == 10 * round + 3,
               "the messages come out in the order they went in");
        func_80036E00(&g_q, 7, 0);
        func_80036CD0(&g_q, NULL, 1); /* takes a message without storing it */
    }
}

/* ---- Two more threads, one above and one below the main thread's priority ---- */

static char g_high_key, g_low_key;

static void high_thread(void) {
    int32_t msg;

    note("H ");
    for (;;) {
        func_80036CD0(&g_q, &msg, 1);
        note("h%d ", (int)msg);
        func_80036E00(&g_r, msg, 1);
    }
}

static void low_thread(void) {
    int32_t msg;

    note("L ");
    for (;;) {
        func_80036CD0(&g_s, &msg, 1);
        note("l%d ", (int)msg);
    }
}

static void threads_main(void) {
    int32_t msg = 0;

    func_80036B60(&g_q, g_q_msgs, 3);
    func_80036B60(&g_r, g_r_msgs, 1);
    func_80036B60(&g_s, g_s_msgs, 1);
    func_80037520(&g_high_key, 3, high_thread, 0, NULL, 0x46);
    func_80037520(&g_low_key, 4, low_thread, 0, NULL, 2);
    note("m ");
    func_800376E0(&g_high_key); /* runs at once, until it waits */
    note("m ");
    func_800376E0(&g_low_key); /* must wait until the main thread does */
    note("m ");
    func_80036E00(&g_q, 1, 1); /* wakes the high thread, which answers before this returns */
    note("m ");
    func_80036E00(&g_q, 2, 1); /* g_r still holds the first answer, so the high thread waits for room in it */
    note("m ");
    func_80036CD0(&g_r, &msg, 1);
    note("m%d ", (int)msg);
    func_80036CD0(&g_r, &msg, 1);
    note("m%d ", (int)msg);
    func_80036E00(&g_s, 3, 1); /* the low thread has not run yet */
    func_80036E00(&g_s, 4, 1); /* full: now it runs until it has taken the 3, before it can note it */
    note("m ");
    func_80036E00(&g_s, 5, 1);
    note("m");
    if (control("deadlock")) {
        func_80036CD0(&g_r, &msg, 1);
    }
}

static void test_threads(void) {
    int run;

    for (run = 0; run < 3; run++) { /* the order is the same every time */
        game_sdk_run(threads_main, NULL);
        expect_log("m H m m h1 m h2 m m1 m2 L m l3 m", "three threads");
    }
}

/* ---- Retraces, hooks and the end of a run ---- */

static TestQueue g_clients_queue;
static int32_t g_clients_msgs[2];
static uint64_t g_client_record;
static uint32_t g_stop_at;

static void on_retrace(void *user, uint32_t number) {
    expect(user == &g_stop_at, "a hook gets the program's pointer");
    note("R%u ", (unsigned)number);
    if (number == g_stop_at) {
        game_sdk_stop();
    }
}

static void retrace_main(void) {
    uint32_t msg = 0;

    func_80036B60(&g_clients_queue, g_clients_msgs, 2);
    func_80000D38(NULL, &g_client_record, &g_clients_queue);
    expect(func_80036CD0(&g_clients_queue, &msg, 0) == -1, "no retrace comes to who does not wait");
    for (;;) {
        func_80036CD0(&g_clients_queue, &msg, 1);
        expect(*(int16_t *)port_slot_to_ptr(msg) == 1, "the retrace's message is the address of a 1");
        note("m ");
        if (control("dropped")) {
            while (*(int16_t *)port_slot_to_ptr(msg) == 1) { /* waits for another message than the retraces' */
                func_80036CD0(&g_clients_queue, &msg, 1);
            }
        }
    }
}

/* The random numbers of the N64's idle thread. */
static uint32_t draw_random(void) {
    note("r ");
    if (control("idle")) {
        note("r ");
    }
    return 0;
}

static int g_returned;

/* A run that the game's side ends: game_sdk_stop, called on one of its threads, does not return. */
static void stopping_main(void) {
    game_sdk_stop();
    g_returned = 1;
}

static void test_retrace(void) {
    GameSdkHooks hooks = { &g_stop_at, NULL, on_retrace, NULL };

    if (control("dropped")) {
        hooks.retrace = NULL;
    }
    g_stop_at = 3;
    game_sdk_set_hooks(&hooks);
    game_sdk_run(retrace_main, NULL);
    expect_log("R1 m R2 m R3 ", "three retraces, then the end");
    expect(game_sdk_retraces() == 3, "three retraces were counted");
    g_stop_at = 5;
    game_sdk_set_idle_random(draw_random);
    game_sdk_run(retrace_main, NULL);
    expect_log("R1 m R2 r m R3 m R4 r m R5 ", "a random number for every second retrace");
    game_sdk_set_idle_random(NULL);
    game_sdk_set_hooks(NULL);
    game_sdk_run(stopping_main, NULL);
    expect(!g_returned, "game_sdk_stop ends the thread that calls it");
}

/* ---- The controllers ---- */

static void press_a(void *user, GamePad pads[4]) {
    (void)user;
    expect(pads[0].buttons == 0 && pads[3].stick_x == 0, "the hook gets pads with nothing pressed");
    pads[1].buttons = 0x8000;
    pads[1].stick_x = control("stick") ? 70 : -80;
    pads[1].stick_y = control("stick") ? -80 : 70;
    pads[2].buttons = 0x1000;
}

static void test_pads(void) {
    GameSdkHooks hooks = { NULL, NULL, NULL, press_a };
    uint8_t status[16];
    uint8_t pads[24];
    uint8_t pak[0x68];
    uint8_t ports[4] = { 0, 0xEE, 0xEE, 0xEE };
    uint16_t value;
    int32_t msg = 0;
    int i;

    func_80036B60(&g_s, g_s_msgs, 1);
    func_80036F30(5, &g_s, 42);
    func_80034770(&g_s, ports, status);
    expect(ports[0] == 0xF, "four controllers are plugged in");
    expect(ports[1] == 0xEE && ports[2] == 0xEE && ports[3] == 0xEE, "osContInit writes one byte of ports");
    expect(func_80036CD0(&g_s, &msg, 0) == -1, "osContInit leaves no message");
    func_80034A80(4);
    func_80034590(&g_s);
    func_80036CD0(&g_s, &msg, 1);
    expect(msg == 42, "a read's message");
    memset(pads, 0xEE, sizeof(pads));
    func_80034618(pads);
    for (i = 0; i < 4; i++) {
        memcpy(&value, &status[4 * i], 2);
        expect(value == 5 && status[4 * i + 2] == 0 && status[4 * i + 3] == 0, "a standard controller without a pak");
        memcpy(&value, &pads[6 * i], 2);
        expect(value == 0 && pads[6 * i + 2] == 0 && pads[6 * i + 3] == 0 && pads[6 * i + 4] == 0, "nothing pressed");
        memset(pak, 0, sizeof(pak));
        expect(func_80039890(pak, 0) == 5, "a motor that was never set up");
        expect(func_800399D4(&g_s, pak, (int16_t)i) == 1, "no Rumble Pak");
        expect(pak[0] == 0 && memcmp(pak, pak + 1, sizeof(pak) - 1) == 0,
               "without a pak, the game's record stays as it was");
        expect(func_80039890(pak, 1) == 5, "the motor of a controller without a pak");
    }

    game_sdk_set_hooks(&hooks);
    game_sdk_set_plugged(0x3);
    memset(pads, 0xEE, sizeof(pads));
    func_80034618(pads);
    memcpy(&value, &pads[6], 2);
    expect(value == 0x8000 && (int8_t)pads[8] == -80 && pads[9] == 70 && pads[10] == 0, "the hook's buttons and stick");
    memcpy(&value, &pads[12], 2);
    expect(value == 0xEEEE && pads[14] == 0xEE && pads[15] == 0xEE && pads[16] == 8,
           "a controller that is not plugged in gets the error 8, and the rest of its record stays");
    func_800344F0(&g_s);
    expect(func_80036CD0(&g_s, NULL, 0) == 0, "a query's message");
    func_80034570(status);
    expect(status[7] == 0 && status[11] == 8 && status[15] == 8, "the query sees two controllers");
    game_sdk_set_plugged(0xF);
    game_sdk_set_hooks(NULL);
}

/* ---- The Rumble Pak ---- */

/* 1 on the program's thread, which calls the motor function; 0 on the game's threads. */
static _Thread_local int t_program;

/* The fake motor function: notes "N+" when controller N's motor starts, "N-" when it stops. */
static void fake_rumble(int channel, int on) {
    expect(t_program, "the motors start and stop on the program's thread");
    note("%d%c", channel, on ? '+' : '-');
}

typedef struct {
    uint8_t bytes[0x68]; /* the game's record of a pak (OSPfs) */
} TestPak;

static TestPak g_paks[4];

/* The game's side: what func_80005C54 and func_80005818 do, on a game thread. */
static void rumble_main(void) {
    int32_t channel = 0x10000; /* upper bits that a 16-bit argument can leave in a register */

    expect(func_800399D4(&g_s, &g_paks[0], channel) == 0, "a controller with a Rumble Pak");
    expect(func_80039890(&g_paks[0], 1) == 0, "its motor starts");
    note("|");
    expect(func_80039890(&g_paks[0], 0) == 0, "its motor stops");
}

static void test_rumble(void) {
    int i;

    t_program = 1;
    game_sdk_set_rumble(fake_rumble);
    for (i = 0; i < 4; i++) {
        memset(&g_paks[i], 0xEE, sizeof(g_paks[i]));
        expect(func_800399D4(&g_s, &g_paks[i], i) == 1, "no Rumble Pak until the program gives one");
    }
    expect(g_log[0] == '\0', "no motor runs without a pak");

    game_sdk_set_rumble_paks(control("no-pak") ? 0x4 : 0x5);
    game_sdk_run(rumble_main, NULL);
    expect_log("0+|0-", "the game's motor calls on controller 1");

    expect(func_800399D4(&g_s, &g_paks[1], 1) == 1 && func_80039890(&g_paks[1], 1) == 5,
           "controller 2 has no Rumble Pak");
    expect(func_800399D4(&g_s, &g_paks[2], 2) == 0 && func_80039890(&g_paks[2], 1) == 0, "controller 3 has one");
    game_sdk_set_plugged(control("kept") ? 0x7 : 0x3);
    note("|");
    expect(func_80039890(&g_paks[2], 0) == 4, "a pak that was taken out does not answer");
    expect_log("2+2-|", "a controller taken out stops its motor");
    game_sdk_set_plugged(0xF);
    game_sdk_set_rumble_paks(0x5);
    expect(func_800399D4(&g_s, &g_paks[2], 2) == 0, "a pak plugged in again is found");

    func_80039890(&g_paks[0], 1);
    func_80039890(&g_paks[2], 1);
    game_sdk_hold_rumble(!control("unheld"));
    note("|");
    func_80039890(&g_paks[2], 0); /* the game stops one while the program holds it */
    game_sdk_hold_rumble(1);
    note("|");
    game_sdk_hold_rumble(0);
    expect_log("0+2+0-2-||0+", "a hold stops the motors, and they go on after it as the game left them");

    game_sdk_set_rumble_paks(0);
    expect_log("0-", "the program takes the paks away: the motor stops");
    expect(func_80039890(&g_paks[0], 0) == 4, "a pak that was taken away does not answer");
    game_sdk_set_rumble(NULL);
}

/* ---- Sound ---- */

#define EFFECTS 1 /* libmus's MUSFLAG_EFFECTS */
#define SONGS 2   /* libmus's MUSFLAG_SONGS */

static void put32(uint8_t *at, uint32_t value) {
    at[0] = (uint8_t)(value >> 24);
    at[1] = (uint8_t)(value >> 16);
    at[2] = (uint8_t)(value >> 8);
    at[3] = (uint8_t)value;
}

/* Small banks and a song in libmus's formats (big-endian, offsets from each one's start), as the game loads its own:
 * - a sample bank of one wave;
 * - a song of one line and a master track, each one note that lasts for ever (length 0x7FFF): 2 channels;
 * - an effect bank whose effect 5 is a note of 2 ticks and then the end of its stream;
 * - a jingle bank whose effect 36 is a note that lasts for ever. */
static uint8_t g_samples[0x80];
static uint8_t g_song[0x80];
static uint8_t g_effects[0x100];
static uint8_t g_jingles[0x200];

#define NOTE 0x3C
#define VELOCITY 0x7F
#define REST 0x60
#define FOR_EVER_HIGH 0xFF /* the length 0x7FFF in two bytes */
#define FOR_EVER_LOW 0xFF
#define STOP 0x80          /* Fstop */
#define SONG_CHANNELS 2    /* its line and its master track */

static void make_banks(void) {
    static const uint8_t line[] = { NOTE, VELOCITY, FOR_EVER_HIGH, FOR_EVER_LOW };
    static const uint8_t master[] = { REST, VELOCITY, FOR_EVER_HIGH, FOR_EVER_LOW };
    static const uint8_t short_effect[] = { NOTE, 2, STOP };
    static const uint8_t endless_effect[] = { NOTE, FOR_EVER_HIGH, FOR_EVER_LOW };

    put32(g_samples + 0x20, 1);    /* waves */
    put32(g_samples + 0x24, 0x40); /* their detune bytes */
    put32(g_samples + 0x28, 0x44); /* their fine tunes */
    put32(g_samples + 0x2C, 0x48); /* their ALWaveTables' offsets */
    g_samples[0x40] = 0x30;        /* no detune */
    put32(g_samples + 0x48, 0x50);

    put32(g_song + 0x04, 1);    /* lines */
    put32(g_song + 0x0C, 0x40); /* the lines' streams */
    put32(g_song + 0x10, 0x44); /* their volume streams: none */
    put32(g_song + 0x14, 0x48); /* their bend streams: none */
    put32(g_song + 0x20, 0x4C); /* the wave table: wave 0 is the bank's 0 */
    put32(g_song + 0x24, 0x60); /* the master track */
    put32(g_song + 0x40, 0x50);
    memcpy(g_song + 0x50, line, sizeof(line));
    memcpy(g_song + 0x60, master, sizeof(master));

    put32(g_effects + 0x00, 6);            /* effects */
    put32(g_effects + 0x14, 0x80);         /* the wave table */
    put32(g_effects + 0x18 + 8 * 5, 0x90); /* effect 5's stream, priority 0 */
    memcpy(g_effects + 0x90, short_effect, sizeof(short_effect));

    put32(g_jingles + 0x00, 37);
    put32(g_jingles + 0x14, 0x180);
    put32(g_jingles + 0x18 + 8 * 36, 0x190);
    memcpy(g_jingles + 0x190, endless_effect, sizeof(endless_effect));
}

/* libmus's musConfig as src/main/func_80003420.c fills it on the PC. */
typedef struct {
    int32_t control_flag;
    int32_t channels;
    void *sched;
    int32_t thread_priority;
    void *heap;
    int32_t heap_length;
    void *ptr;
    void *wbk;
    void *default_fxbank;
    int32_t fifo_length;
    int32_t syn_words[8];
} TestMusConfig;

/* The set-up as the game's func_80003420 does it. */
static void sound_setup(void) {
    TestMusConfig config;

    make_banks();
    memset(&config, 0, sizeof(config));
    config.channels = 0x18;
    config.ptr = g_samples;
    config.wbk = (void *)(uintptr_t)0x1000;
    config.default_fxbank = g_effects;
    func_80026F60(&config);
    func_80027D50(g_effects, g_samples);
    func_80027CA0(g_jingles);
    func_80027D50(g_jingles, g_samples);
}

/* Waits on the retraces' queue until the next retrace has come (the queue may still hold an older message). */
static void next_retrace(void) {
    uint32_t before = game_sdk_retraces();
    int32_t msg;

    while (game_sdk_retraces() == before) {
        func_80036CD0(&g_clients_queue, &msg, 1);
    }
}

/* Whether handle still plays after each of the next count retraces. */
static int plays_for(int32_t handle, int count) {
    int i;

    for (i = 0; i < count; i++) {
        next_retrace();
        if (func_8002782C(handle) == 0) {
            return 0;
        }
    }
    return 1;
}

/* The Sound Player's hold on the songs (game_sdk_hold_songs): the game's song requests wait, and its own libmus calls
 * neither start a song, nor stop the songs, nor stop a held one; the player's calls go through. Song 14 stands for a
 * screen's song, 15 for the next screen's and 40 for the player's. */
#define SCREEN_SONG 14
#define NEXT_SCREEN_SONG 15
#define PLAYER_SONG 40
#define JINGLE 36 /* the jingle bank's effect that lasts for ever */

static void test_song_hold(void) {
    int32_t game_song;
    int32_t player_song;
    int32_t jingle;
    int32_t other;
    int32_t held[GAME_SDK_HELD_SONGS];
    int32_t handles[GAME_SDK_HELD_SONGS];
    int count;

    expect(port_song_asked(SCREEN_SONG) == 0 && game_sdk_song_asked() == SCREEN_SONG,
           "without the hold a screen's request goes on, and is noted");
    game_song = func_80027214(g_song);
    expect(game_song != 0 && game_sdk_scene_changed() == 0, "without the hold the game starts its songs");
    func_8002762C(SONGS, 0);
    next_retrace();

    if (control("song-hold")) {
        game_sdk_plant_song_hold_fault();
    }
    if (!control("songs-free")) {
        game_sdk_hold_songs(1);
    }
    game_sdk_player_calls(1);
    expect(port_song_asked(PLAYER_SONG) == 0, "the player's request goes on while the songs are held");
    player_song = func_80027214(g_song);
    func_80027D38(g_jingles);
    jingle = func_80027494(JINGLE);
    game_sdk_player_calls(0);
    held[0] = player_song;
    held[1] = jingle;
    game_sdk_set_held_songs(held, 2);
    count = game_sdk_held_songs(handles);
    expect(player_song != 0 && jingle != 0 && count == 2 && handles[0] == player_song && handles[1] == jingle,
           "the player's song and jingle start, and are held");
    expect(game_sdk_song_asked() == SCREEN_SONG, "the player's request is not taken for a screen's");

    expect(port_song_asked(SCREEN_SONG) == 1, "a screen's request waits while the songs are held");
    expect(port_song_asked(SCREEN_SONG) == 1 && game_sdk_scene_changed() == 0,
           "the screen asking for its song again is no new screen");
    expect(func_80027214(g_song) == 0, "the game's MusStartSong gives 0 while the songs are held");
    expect(func_80027778(player_song, 0) == 0, "the game's MusHandleStop leaves a held song");
    other = func_80027494(5);
    func_8002762C(SONGS, 0);
    next_retrace();
    expect(func_8002782C(player_song) == SONG_CHANNELS && func_8002782C(jingle) == 1,
           "the game's MusStop leaves the held songs and the jingle");
    expect(func_8002782C(other) == 1 && func_80027778(other, 0) == 1, "the game still stops an effect it started");

    expect(port_song_asked(NEXT_SCREEN_SONG) == 1 && game_sdk_scene_changed() == 1,
           "a screen asking for another song is a new screen");
    expect(game_sdk_song_asked() == NEXT_SCREEN_SONG, "the new screen's song is noted");

    game_sdk_hold_songs(0);
    count = game_sdk_held_songs(handles);
    expect(count == 0 && game_sdk_scene_changed() == 0, "given back, nothing is held");
    expect(port_song_asked(NEXT_SCREEN_SONG) == 0, "given back, a screen's request goes on");
    func_8002762C(SONGS | EFFECTS, 0);
    next_retrace();
    expect(func_8002782C(player_song) == 0 && func_8002782C(jingle) == 0, "given back, the game's MusStop stops them");
    game_song = func_80027214(g_song);
    expect(game_song != 0, "given back, the game starts its songs again");
    func_8002762C(SONGS, 0);
    next_retrace();
}

static void sound_main(void) {
    int32_t a;
    int32_t b;
    int32_t c;
    int32_t d;
    int32_t jingle;
    int32_t effect;
    int32_t other;
    uint32_t before;
    MusicEffectInfo effect_info;
    int i;

    sound_setup();
    a = func_80027214(g_song);
    b = func_80027214(g_song);
    effect = func_80027514(5, 0x80, 0x80, 1, -1);
    other = func_80027494(5);
    func_80036B60(&g_clients_queue, g_clients_msgs, 2);
    func_80000D38(NULL, &g_client_record, &g_clients_queue);
    expect(a != 0 && b != 0 && effect != 0 && other != 0, "a song and an effect get a handle that is not 0");
    expect(a != b && effect != other && effect != a && effect != b, "every handle is new");
    expect(func_8002782C(a) == SONG_CHANNELS && func_8002782C(b) == SONG_CHANNELS &&
               func_800276F8(SONGS) == 2 * SONG_CHANNELS,
           "both songs play, each on a channel for its line and one for its master track");
    expect(func_80027884(a, 0x40) == SONG_CHANNELS && func_80027A50(a, 10) == SONG_CHANNELS,
           "a song that plays takes a volume and an echo on each of its channels");
    expect(func_8002782C(effect) == 1 && func_800276F8(EFFECTS) == 2, "the effects play");
    expect(func_8002782C(0) == 0 && func_80027778(0, 1) == 0, "handle 0 is nothing");

    next_retrace(); /* the player's tick that lets the new songs go on and starts the effects' notes */
    if (!control("endless")) {
        expect(func_80027778(a, control("short") ? 2 : 3) == SONG_CHANNELS,
               "a stop starts the fade of a song that plays");
    }
    expect(func_8002782C(a) == SONG_CHANNELS, "a song that fades still plays");
    expect(func_8002782C(effect) == 1, "an effect of 2 ticks plays after the first");
    expect(plays_for(a, 3), "a song stopped with speed 3 plays for 3 more retraces");
    expect(func_8002782C(effect) == 0 && func_800276F8(EFFECTS) == 0, "and is over when its stream stops");
    next_retrace();
    expect(func_8002782C(a) == 0 && func_800276F8(SONGS) == SONG_CHANNELS, "the song ended");

    func_80027778(b, 4);
    next_retrace();
    expect(func_80027778(b, 30) == 0, "a second stop does not start the fade again");
    func_8002762C(EFFECTS, 0);
    effect = func_80027494(5);
    func_8002762C(EFFECTS, 0);
    expect(func_8002782C(b) == SONG_CHANNELS && func_8002782C(effect) == 1, "stopping the effects leaves the songs");
    next_retrace();
    expect(func_8002782C(effect) == 0, "an effect stopped with speed 0 ends at the player's next tick");
    expect(plays_for(b, 2), "the first stop's fade goes on");
    next_retrace();
    expect(func_8002782C(b) == 0, "and ends after its speed and one more retraces");

    d = func_80027214(g_song);
    if (control("started")) {
        next_retrace();
    }
    func_80027778(d, 30);
    next_retrace();
    expect(func_8002782C(d) == 0, "a song stopped before the player's next tick ends at that tick, whatever the speed");

    c = func_80027214(g_song);
    next_retrace();
    func_8002762C(SONGS | EFFECTS, 2);
    before = game_sdk_retraces();
    for (i = 0; i < 100 && func_800276F8(SONGS | EFFECTS) != 0; i++) { /* func_800036DC's loop, without a wait */
    }
    expect(func_8002782C(c) == 0 && game_sdk_retraces() - before == 3,
           "asking in a loop lets the 3 retraces come that end a fade of speed 2");

    func_80027D38(g_jingles); /* the single bank, as func_800037EC sets it for a jingle */
    jingle = func_80027494(36);
    other = func_80027494(5);
    expect(func_8002782C(jingle) == 1 && func_8002782C(other) == 1,
           "an effect of the single bank plays, and the next one is the default bank's");
    next_retrace();
    func_8002762C(control("classes") ? EFFECTS : SONGS, 0);
    next_retrace();
    expect(func_8002782C(jingle) == 1 && func_800276F8(EFFECTS) == 1, "stopping the songs leaves the effects");
    func_8002762C(EFFECTS, 0);
    next_retrace();
    expect(func_8002782C(jingle) == 0, "stopping the effects with speed 0 ends the jingle at the next tick");
    expect(music_effect_info(game_sdk_music(), 5, &effect_info) && effect_info.stream_offset == 0x90 &&
               effect_info.priority == 0,
           "the default bank's effect 5: its stream's offset and its priority");
    expect(!music_effect_info(game_sdk_music(), 6, &effect_info), "the default bank has 6 effects, 0 to 5");
    test_song_hold();
}

static void test_sound(void) {
    game_sdk_set_hooks(NULL);
    game_sdk_run(sound_main, NULL);
}

/* ---- The animations that the game starts ---- */

static void fake_anim(int slot, int anim, int previous, int blend) {
    note("man %d: %d after %d, blend %d|", slot, anim, previous, blend);
}

static void test_anim_hook(void) {
    port_anim_started(1, 0x2E70, 0x2E71, 2);
    game_sdk_set_anim_hook(fake_anim);
    if (control("anim-hook")) {
        game_sdk_plant_anim_hook_fault();
    }
    port_anim_started(3, 7, -1, 6);
    game_sdk_set_anim_hook(NULL);
    port_anim_started(1, 0x2E70, 0x2E71, 2);
    expect_log("man 3: 7 after -1, blend 6|", "the hook hears of the animation that starts while it is set");
}

/* ---- The hooks around the scene's choice ---- */

static void fake_choose_begin(void) {
    note("begin|");
}

static void fake_choose_end(void) {
    note("end|");
}

static void test_scene_choosing(void) {
    port_scene_choose_begin();
    port_scene_choose_end();
    if (!control("scene-choosing")) {
        game_sdk_set_scene_choosing(fake_choose_begin, fake_choose_end);
    }
    port_scene_choose_begin();
    port_scene_choose_end();
    game_sdk_set_scene_choosing(NULL, NULL);
    port_scene_choose_begin();
    port_scene_choose_end();
    expect_log("begin|end|", "the two hooks around the scene's choice run while they are set");
}

int main(int argc, char **argv) {
    static const char *const controls[] = { "swap",  "deadlock", "no-queue", "endless", "short",
                                            "classes", "started", "dropped", "idle", "stick", "no-pak",
                                            "kept",    "unheld", "songs-free", "song-hold", "anim-hook",
                                            "scene-choosing" };
    size_t i;

    exit_on_abort();
    if (argc == 2) {
        for (i = 0; i < sizeof(controls) / sizeof(controls[0]); i++) {
            if (strcmp(argv[1], controls[i]) == 0) {
                g_control = argv[1];
            }
        }
    }
    if (argc > 2 || (argc == 2 && g_control[0] == '\0')) {
        fprintf(stderr,
                "usage: game_sdk [swap | deadlock | no-queue | endless | short | classes | started | dropped | idle | "
                "stick | no-pak | kept | unheld | songs-free | song-hold | "
                "anim-hook | scene-choosing]\n");
        return 2;
    }
    if (control("no-queue")) {
        func_80036E00(&g_s, 1, 0);
    }
    test_fifo();
    test_threads();
    test_retrace();
    test_pads();
    test_rumble();
    test_sound();
    test_anim_hook();
    test_scene_choosing();
    printf("game_sdk: %s\n", g_failures == 0 ? "passed" : "FAILED");
    return g_failures == 0 ? 0 : 1;
}
