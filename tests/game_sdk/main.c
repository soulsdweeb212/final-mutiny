/* game_sdk: the port's Nintendo and sound functions (src/game_sdk.c) without the game's code and without a ROM, so CI
 * runs it too: the order of messages in a queue, waits between threads, retraces, controllers, sound and the end of a
 * run. tests/game_sdk/frame.c tests the same functions under the game's own code.
 *
 * Usage: game_sdk [CONTROL]. Each control must fail, which shows that the test sees the fault:
 *   swap       exchanges two messages in a queue's memory: "FAIL: the messages come out in the order they went in"
 *   deadlock   waits for a message that nobody sends: the program stops and names the thread and the queue
 *   no-queue   sends to a queue that was never created: the program stops
 *   endless    a song that nobody stops: "FAIL: the song ended"
 *   dropped    a thread waits on the retraces' queue for a message that never comes: the program stops
 *   idle       two random numbers where one is due: "FAIL: a random number for every second retrace"
 *   stick      the hook gives the stick's two numbers in the wrong order: "FAIL: the hook's buttons and stick"
 * Exit code: 0 passed, 1 failed, 2 wrong arguments, 3 the port stopped the program. */
#include <stdint.h>

#include "check.h"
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
        expect(func_800399D4(&g_s, NULL, (int16_t)i) != 0, "no Rumble Pak");
        expect(func_80039890(NULL, 0) == 5, "a motor that was never set up");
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

/* ---- Sound ---- */

/* Asks until nothing plays, but not for ever. */
static int song_ends(int32_t handle) {
    int i;

    for (i = 0; i < 1000; i++) {
        if (func_8002782C(handle) == 0) {
            return 1;
        }
    }
    return 0;
}

static void test_sound(void) {
    static uint8_t song[16];
    int32_t a = func_80027214(song);
    int32_t b = func_80027214(song);
    int32_t effect = func_80027514(5, 0x80, 0x80, 1, -1);
    int32_t other = func_80027494(5);

    expect(a != 0 && b != 0 && effect != 0 && other != 0, "a song and an effect get a handle that is not 0");
    expect(a != b && effect != other && effect != a && effect != b, "every handle is new");
    expect(func_8002782C(a) == 1 && func_8002782C(b) == 1 && func_800276F8(3) == 2, "both songs play");
    expect(func_80027884(a, 0x40) == 1 && func_80027A50(a, 10) == 1, "a song that plays takes a volume and an echo");
    expect(func_8002782C(effect) == 0 && func_800276F8(2) == 0, "an effect is over at once");
    expect(func_8002782C(0) == 0 && func_80027778(0, 1) == 0, "handle 0 is nothing");
    if (!control("endless")) {
        func_80027778(a, 30);
    }
    expect(song_ends(a), "the song ended");
    expect(func_8002782C(b) == 1, "the other song plays on");
    func_8002762C(2, 0);
    expect(func_800276F8(1) >= 1, "stopping the effects leaves the songs");
    func_8002762C(3, 2);
    expect(func_800276F8(3) == 0 && song_ends(b), "stopping everything ends the other song");
}

int main(int argc, char **argv) {
    static const char *const controls[] = { "swap", "deadlock", "no-queue", "endless", "dropped", "idle", "stick" };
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
        fprintf(stderr, "usage: game_sdk [swap | deadlock | no-queue | endless | dropped | idle | stick]\n");
        return 2;
    }
    if (control("no-queue")) {
        func_80036E00(&g_s, 1, 0);
    }
    test_fifo();
    test_threads();
    test_retrace();
    test_pads();
    test_sound();
    printf("game_sdk: %s\n", g_failures == 0 ? "passed" : "FAILED");
    return g_failures == 0 ? 0 : 1;
}
