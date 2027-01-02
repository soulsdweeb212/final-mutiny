/* The port's versions of the Nintendo and sound functions that the match program calls: libultra's message queues,
 * threads, cartridge, caches, controllers and video, the scheduler's client list, and the music library libmus. The
 * game's files call them by the addresses that the decompilation names them by; its docs/sdk_functions.md says which
 * function each is.
 *
 * ---- How the game's threads run ----
 * Two of the N64's threads are game code that the port compiles: the game's main thread (func_80026888, priority 8) and
 * its render thread (func_80003138, priority 0x46), which func_80001340 creates. The main thread hands the render
 * thread a frame (func_80003050, or "no frame" with func_80003094 and func_800030F4) and waits until it has taken it.
 * Both wait for each other, and for the hardware, only by the message queues here. So each is a thread of the PC too,
 * which keeps its place in the game's code while it waits, but only one of them ever runs: the one that has the turn.
 * The turn changes hands only inside a function of this file, by the N64's own rule: the ready thread with the
 * highest priority runs. Nothing here looks at a clock, so the same input gives the same order of events on every run.
 *
 * The hardware and the N64's other threads (the scheduler, the graphics task thread, the cartridge's and the sound's)
 * are not threads here. What they do is done at once, inside the call that asks for it or waits for it:
 * - A graphics task (func_800005E0) is drawn by the program's draw hook and then answered with its done message,
 *   before the call that sent it returns.
 * - A retrace happens when a thread waits on the queue that gets the retrace messages and finds it empty, before any
 *   other thread runs.
 * - A cartridge read and a controller command post their message before they return.
 * So the render thread finishes a frame before the main thread goes on, as on an N64 whose main thread is slow, and
 * draws the game's records exactly as the main thread handed them over. When every thread waits for a message that
 * nothing will send, or a thread takes retraces without end, the program stops and says so, instead of hanging.
 *
 * The hooks run on the thread that called game_sdk_run, because a window belongs to the thread that opened it.
 *
 * Turnbuckle Dive runs the same kind of game on one thread: the decompilation of WCW/nWo Revenge calls the port at each
 * frame and the port calls the game's render code. No Mercy's files hand frames over by messages only, so this file
 * gives the render thread a stack of its own, and the game's code stays as it is.
 *
 * ---- Why not LibUltraShip's functions ----
 * LibUltraShip defines 19 of the 26 Nintendo functions here, and none of libmus (its src/libultraship/libultra):
 * - Its message queues do not fit: a message has 8 bytes there and 4 in the game's queues, a queue is bigger than the
 *   0x18 bytes the game has for it, and a receive from an empty queue returns at once where the game must wait.
 * - Its controllers do not fit: a pad record is bigger than the game's 6 bytes, osContInit needs a window's context,
 *   and no controller command posts the message that the game waits for. osMotorInit finds a Rumble Pak on every port.
 * - Its osEPiStartDma copies nothing and posts nothing.
 * - Its cache and video functions and its osCartRomInit do nothing, and so do these: they would fit. But the game calls
 *   them by other names, and a program without a window does not link LibUltraShip for empty functions.
 * A program with a window links both. Only two names here are Nintendo's own, osCartRomInit and osInvalDCache; they
 * are port_osCartRomInit and port_osInvalDCache here, so that they never meet LibUltraShip's.
 *
 * Adapted in part from Turnbuckle Dive's src/game_sdk.c and src/slots.c (MIT, Copyright (c) 2026 soulsdweeb212). */
#include "game_sdk.h"

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "crash_report.h"
#include "game.h"
#include "slots.h" /* the 32-bit handles that stand for addresses in the game's messages */
#include "audio/music.h"
#include "audio/sound.h"
#include "rom.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <process.h>
#else
#include <pthread.h>
#endif

/* ---- The threads and the turn ---- */

#define MAIN_PRIORITY 8 /* what func_80026830 creates the game's main thread with */
#define MAX_THREADS 4   /* the main thread, the render thread and room for two more */
/* The PC's code needs more stack than the N64's 8 KiB. Pages that are never used cost nothing. */
#define STACK_SIZE ((size_t)8 << 20)

typedef enum { WAIT_NONE, WAIT_RECEIVE, WAIT_SEND } Wait;

typedef struct {
    const void *key; /* the game's thread record (OSThread), only used as a name; NULL: the main thread */
    int32_t id;
    int32_t priority;
    void (*entry)(void);
    int started;
    int finished;
    Wait wait;         /* what the thread waits for, and on which queue */
    const void *queue;
#ifdef _WIN32
    HANDLE handle;
    CONDITION_VARIABLE turn;
#else
    pthread_t handle;
    pthread_cond_t turn;
#endif
} Thread;

/* Everything below belongs to whoever has the turn. g_turn itself, and g_ending, are written under the lock; taking
 * the lock to pass the turn also makes everything one thread wrote visible to the next. */
static Thread g_threads[MAX_THREADS];
static int g_thread_count;
static Thread *g_turn; /* the game thread that has the turn; NULL: the program's thread */
static int g_running;  /* game_sdk_run is under way */
static int g_ending;   /* the game's threads must end */
static int g_stop;     /* game_sdk_stop was called */
/* How many retraces came since a task was drawn or the turn went from one game thread to another. */
static uint32_t g_only_retraces;

/* What a game thread asks the program's thread to do: one hook call. */
static struct {
    Thread *asker; /* NULL: nothing is asked */
    void (*call)(void *argument);
    void *argument;
} g_request;

#ifdef _WIN32
static SRWLOCK g_lock = SRWLOCK_INIT;
static CONDITION_VARIABLE g_program_turn = CONDITION_VARIABLE_INIT;
static void turn_lock(void) {
    AcquireSRWLockExclusive(&g_lock);
}
static void turn_unlock(void) {
    ReleaseSRWLockExclusive(&g_lock);
}
static void turn_signal(Thread *t) {
    WakeConditionVariable(t != NULL ? &t->turn : &g_program_turn);
}
static void turn_wait(Thread *t) {
    SleepConditionVariableSRW(t != NULL ? &t->turn : &g_program_turn, &g_lock, INFINITE, 0);
}
static _Noreturn void thread_exit(void) {
    _endthreadex(0);
    abort(); /* not reached: the compiler does not know that _endthreadex never returns */
}
#else
static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_program_turn = PTHREAD_COND_INITIALIZER;
static void turn_lock(void) {
    pthread_mutex_lock(&g_lock);
}
static void turn_unlock(void) {
    pthread_mutex_unlock(&g_lock);
}
static void turn_signal(Thread *t) {
    pthread_cond_signal(t != NULL ? &t->turn : &g_program_turn);
}
static void turn_wait(Thread *t) {
    pthread_cond_wait(t != NULL ? &t->turn : &g_program_turn, &g_lock);
}
static _Noreturn void thread_exit(void) {
    pthread_exit(NULL);
}
#endif

/* Waits until me (NULL: the program's thread) has the turn. A game thread ends here when the run ends. */
static void turn_await(Thread *me) {
    int ending;

    turn_lock();
    while (g_turn != me && !(me != NULL && g_ending)) {
        turn_wait(me);
    }
    ending = me != NULL && g_ending;
    turn_unlock();
    if (ending) {
        thread_exit();
    }
}

static void turn_give(Thread *to) {
    turn_lock();
    g_turn = to;
    turn_signal(to);
    turn_unlock();
}

/* Gives the turn away and waits until it comes back. */
static void turn_pass(Thread *me, Thread *to) {
    if (me != NULL && to != NULL) {
        g_only_retraces = 0;
    }
    turn_give(to);
    turn_await(me);
}

/* ---- Message queues ----
 * The game has the N64's 0x18 bytes for each queue, and only the functions here look inside one. A queue is 8 bytes of
 * address, which the N64 uses for its two lists of waiting threads (4 bytes each), the N64's three counts, and a mark
 * that says that the queue was created. It is copied in and out, because the game's storage may lie at any address. */
#define QUEUE_MARK 0x51554555u

typedef struct {
    uint8_t *msgs; /* room for count messages of 4 bytes */
    int32_t valid; /* how many it holds */
    int32_t first; /* the index of the oldest */
    int32_t count; /* how many it has room for */
    uint32_t mark; /* QUEUE_MARK */
} Queue;
_Static_assert(sizeof(Queue) == 0x18, "a message queue has the N64's 0x18 bytes");

static Queue queue_get(const void *mq, const char *function) {
    Queue q;

    memcpy(&q, mq, sizeof(q));
    if (q.mark != QUEUE_MARK) {
        port_fatal("%s: queue %p was never created", function, mq);
    }
    return q;
}

static void queue_put(void *mq, const Queue *q) {
    memcpy(mq, q, sizeof(*q));
}

/* Whether a thread can run: it waits for nothing, or what it waits for has come. */
static int thread_ready(const Thread *t) {
    Queue q;

    if (!t->started || t->finished) {
        return 0;
    }
    if (t->wait == WAIT_NONE) {
        return 1;
    }
    q = queue_get(t->queue, "a waiting thread");
    return t->wait == WAIT_RECEIVE ? q.valid > 0 : q.valid < q.count;
}

/* The thread that runs next: the ready one with the highest priority; among equals the one that has the turn, then the
 * one created first. NULL: every thread waits. */
static Thread *thread_next(void) {
    Thread *best = g_turn != NULL && thread_ready(g_turn) ? g_turn : NULL;
    int i;

    for (i = 0; i < g_thread_count; i++) {
        if (thread_ready(&g_threads[i]) && (best == NULL || g_threads[i].priority > best->priority)) {
            best = &g_threads[i];
        }
    }
    return best;
}

/* Every thread waits, and nothing else sends messages: the N64 would hang here. */
static _Noreturn void all_wait(void) {
    char text[MAX_THREADS * 96];
    size_t used = 0;
    int i;

    text[0] = '\0';
    for (i = 0; i < g_thread_count; i++) {
        const Thread *t = &g_threads[i];

        if (t->started && !t->finished) {
            used += (size_t)snprintf(text + used, sizeof(text) - used, "; %s thread (id %d) waits to %s queue %p",
                                     t->key == NULL ? "the main" : "a", (int)t->id,
                                     t->wait == WAIT_SEND ? "send to the full" : "receive from the empty", t->queue);
        }
    }
    port_fatal("every game thread waits for a message that nothing will send%s", text);
}

/* Makes the running thread wait until it can receive from or send to mq, and lets the others run. */
static void thread_wait(Wait wait, const void *mq, const char *function) {
    Thread *me = g_turn;
    Thread *next;

    if (me == NULL) {
        port_fatal("%s: a wait on the %s queue %p outside the game's threads (game_sdk_run)", function,
                   wait == WAIT_SEND ? "full" : "empty", mq);
    }
    me->wait = wait;
    me->queue = mq;
    next = thread_next();
    if (next == NULL) {
        all_wait();
    }
    if (next != me) {
        turn_pass(me, next);
    }
    me->wait = WAIT_NONE;
}

/* After a message has come or gone, or a thread has started: lets a thread run that has a higher priority than the
 * running one and has become ready, as the N64 does. */
static void thread_yield(void) {
    Thread *me = g_turn;
    Thread *next;

    if (me == NULL) {
        return;
    }
    next = thread_next();
    if (next != NULL && next != me) {
        turn_pass(me, next);
    }
}

/* ---- The program: hooks, the run and the retraces ---- */

static GameSdkHooks g_hooks;
static unsigned g_plugged = 0xF;
static unsigned g_rumble_paks;         /* bit n: controller n + 1 has a Rumble Pak (only plugged-in controllers) */
static unsigned g_rumbling;            /* bit n: the game has controller n + 1's motor running */
static int g_rumble_held;              /* game_sdk_hold_rumble: the motors are stopped for now */
static void (*g_rumble)(int channel, int on);
static uint32_t g_retraces;
static uint32_t (*g_idle_random)(void);
static const void *g_task_queue;

/* The queues that get a message at each retrace (func_80000D38). */
#define MAX_CLIENTS 4
static void *g_clients[MAX_CLIENTS];
static int g_client_count;

/* The queue and message of the controllers' event (func_80036F30). */
static void *g_si_queue;
static int32_t g_si_msg;

/* libmus's player (src/audio/music.c), which the libmus functions below drive. */
static Music g_music;

static void music_tick(void);

void game_sdk_set_hooks(const GameSdkHooks *hooks) {
    if (hooks != NULL) {
        g_hooks = *hooks;
    } else {
        memset(&g_hooks, 0, sizeof(g_hooks));
    }
}

void game_sdk_set_plugged(unsigned ports) {
    g_plugged = ports & 0xF;
    game_sdk_set_rumble_paks(g_rumble_paks);
}

/* Starts or stops a motor (see game_sdk_set_rumble). */
static void motor(int channel, int on) {
    if (g_rumble != NULL) {
        g_rumble(channel, on);
    }
}

void game_sdk_set_rumble_paks(unsigned paks) {
    unsigned gone;
    int i;

    paks &= g_plugged;
    gone = g_rumbling & ~paks;
    for (i = 0; i < 4; i++) {
        if ((gone >> i) & 1) {
            g_rumbling &= ~(1u << i);
            if (!g_rumble_held) {
                motor(i, 0); /* a pak taken out stops: the game cannot reach it any more */
            }
        }
    }
    g_rumble_paks = paks;
}

void game_sdk_set_rumble(void (*rumble)(int channel, int on)) {
    g_rumble = rumble;
}

void game_sdk_hold_rumble(int hold) {
    int i;

    if (g_rumble_held == (hold != 0)) {
        return;
    }
    g_rumble_held = hold != 0;
    for (i = 0; i < 4; i++) {
        if ((g_rumbling >> i) & 1) {
            motor(i, !hold);
        }
    }
}

void game_sdk_set_idle_random(uint32_t (*draw)(void)) {
    g_idle_random = draw;
}

void game_sdk_stop(void) {
    g_stop = 1;
    if (g_turn != NULL) {
        turn_pass(g_turn, NULL); /* to the program, which asks no more and ends every game thread where it waits */
    }
}

uint32_t game_sdk_retraces(void) {
    return g_retraces;
}

/* Calls a hook on the program's thread, while every game thread stands still. */
static void on_program_thread(void (*call)(void *argument), void *argument) {
    Thread *me = g_turn;

    if (me == NULL) {
        call(argument); /* the program itself called the function that needs the hook */
        return;
    }
    g_request.asker = me;
    g_request.call = call;
    g_request.argument = argument;
    turn_pass(me, NULL);
}

/* The first function of every game thread on the PC. */
static void thread_main(Thread *me) {
    Thread *next = NULL;

    turn_await(me);
    me->entry();
    me->finished = 1;
    if (me != &g_threads[0]) {
        next = thread_next();
        if (next == NULL) {
            all_wait();
        }
    }
    turn_give(next); /* when the main thread has returned, to the program: the run is over */
}

#ifdef _WIN32
static unsigned __stdcall thread_start(void *me) {
    thread_main(me);
    return 0;
}
static int thread_create(Thread *t) {
    InitializeConditionVariable(&t->turn);
    t->handle = (HANDLE)_beginthreadex(NULL, (unsigned)STACK_SIZE, thread_start, t, STACK_SIZE_PARAM_IS_A_RESERVATION,
                                       NULL);
    return t->handle != NULL;
}
static void thread_join(Thread *t) {
    WaitForSingleObject(t->handle, INFINITE);
    CloseHandle(t->handle);
}
#else
static void *thread_start(void *me) {
    crash_report_thread();
    thread_main(me);
    return NULL;
}
static int thread_create(Thread *t) {
    pthread_attr_t attributes;
    int ok;

    if (pthread_cond_init(&t->turn, NULL) != 0 || pthread_attr_init(&attributes) != 0) {
        return 0;
    }
    ok = pthread_attr_setstacksize(&attributes, STACK_SIZE) == 0 &&
         pthread_create(&t->handle, &attributes, thread_start, t) == 0;
    pthread_attr_destroy(&attributes);
    return ok;
}
static void thread_join(Thread *t) {
    pthread_join(t->handle, NULL);
    pthread_cond_destroy(&t->turn);
}
#endif

static Thread *thread_find(const void *key) {
    int i;

    for (i = 0; i < g_thread_count; i++) {
        if (g_threads[i].key == key) {
            return &g_threads[i];
        }
    }
    return NULL;
}

static Thread *thread_add(const void *key, int32_t id, int32_t priority, void (*entry)(void)) {
    Thread *t;

    if (g_thread_count == MAX_THREADS) {
        port_fatal("func_80037520 (osCreateThread): the port has room for %d threads", MAX_THREADS);
    }
    t = &g_threads[g_thread_count++];
    memset(t, 0, sizeof(*t));
    t->key = key;
    t->id = id;
    t->priority = priority;
    t->entry = entry;
    return t;
}

static void thread_begin(Thread *t) {
    if (!thread_create(t)) {
        port_fatal("func_800376E0 (osStartThread): the system gives no thread for the game's thread %d", (int)t->id);
    }
    t->started = 1;
}

void game_sdk_run(void (*entry)(void), const void *task_queue) {
    Thread *next;
    int i;

    if (g_running) {
        port_fatal("game_sdk_run: the game is already running");
    }
    g_running = 1;
    g_stop = 0;
    g_retraces = 0;
    g_only_retraces = 0;
    g_task_queue = task_queue;
    g_client_count = 0;
    g_si_queue = NULL;
    music_forget(&g_music);
    g_thread_count = 0;
    g_request.asker = NULL;

    next = thread_add(NULL, 6, MAIN_PRIORITY, entry); /* 6: the id that func_80026830 gives it */
    thread_begin(next);
    while (next != NULL) {
        turn_pass(NULL, next);
        /* The turn is back: for a hook, or because entry has returned. */
        next = g_request.asker;
        if (next != NULL) {
            g_request.asker = NULL;
            g_request.call(g_request.argument);
            if (g_stop) {
                break;
            }
        }
    }

    /* Every game thread now waits for its turn; g_ending ends each one there. */
    turn_lock();
    g_ending = 1;
    for (i = 0; i < g_thread_count; i++) {
        if (g_threads[i].started) {
            turn_signal(&g_threads[i]);
        }
    }
    turn_unlock();
    for (i = 0; i < g_thread_count; i++) {
        if (g_threads[i].started) {
            thread_join(&g_threads[i]);
        }
    }
    g_ending = 0;
    g_thread_count = 0;
    g_running = 0;
}

static void call_retrace(void *unused) {
    (void)unused;
    if (g_hooks.retrace != NULL) {
        g_hooks.retrace(g_hooks.user, g_retraces);
    }
}

/* The render thread counts retraces until it has two, and takes them while it waits for a task's done message. It never
 * needs more than two in a row, so this many mean that it would wait for ever. */
#define MAX_ONLY_RETRACES 600

/* One retrace: the hook waits for it, then each client's queue gets the message that the N64's scheduler sends, the
 * address of a 16-bit 1. A full queue misses it, as on the N64. Every second one also draws a random number
 * (game_sdk_set_idle_random): on the N64 the idle thread (func_800004D0) calls func_80036110 in a loop whenever no
 * other thread can run, so that how many it draws differs from run to run. */
static void retrace(void) {
    static int16_t message = 1;
    int i;

    if (++g_only_retraces > MAX_ONLY_RETRACES) {
        port_fatal("a game thread has waited for %d retraces in a row; the message it waits for does not come",
                   MAX_ONLY_RETRACES);
    }
    g_retraces++;
    music_tick();
    on_program_thread(call_retrace, NULL);
    if (g_idle_random != NULL && g_retraces % 2 == 0) {
        g_idle_random();
    }
    for (i = 0; i < g_client_count; i++) {
        func_80036E00(g_clients[i], (int32_t)port_ptr_to_slot(&message), 0);
    }
}

static int is_client(const void *mq) {
    int i;

    for (i = 0; i < g_client_count; i++) {
        if (g_clients[i] == mq) {
            return 1;
        }
    }
    return 0;
}

/* ---- Graphics tasks ----
 * port.h's GfxTask: Nintendo's OSScTask, as func_80002DE4 fills it. tests/game_sdk/frame_game.c checks that the two
 * stay the same. */
typedef struct {
    void *next;
    int32_t state;
    int32_t flags;     /* 0x40: the frame's last task, after which the frame buffer is shown */
    void *framebuffer;
    uint32_t type;     /* 1: graphics */
    uint32_t task_flags;
    void *microcode[10]; /* the RSP's code, data, stack and output, with their sizes: the PC has no RSP */
    void *commands;
    uint32_t commands_size;
    void *yield;
    uint32_t yield_size;
    void *done_queue;
    int16_t *done_msg;
} Task;
_Static_assert(offsetof(Task, commands) == 0x70 && offsetof(Task, done_queue) == 0x90 && sizeof(Task) == 0xA0,
               "Task is port.h's GfxTask");

/* A display-list command, port.h's Gfx. */
typedef struct {
    uintptr_t w0;
    uintptr_t w1;
} Command;

static void call_draw(void *task) {
    if (g_hooks.draw != NULL) {
        g_hooks.draw(g_hooks.user, task);
    }
}

/* What the N64's graphics task thread (func_800010F4) does with a task that func_800005E0 sends it: it runs the task on
 * the RSP, waits until the RDP has drawn it, shows the frame buffer if it was the last, and sends the done message.
 * Here the draw hook does the first three. */
static void run_task(uint32_t msg) {
    const Task *t = port_slot_to_ptr(msg);
    const Command *commands;
    GameSdkTask task;

    if (t == NULL || t->type != 1) {
        port_fatal("func_800005E0: message 0x%X is no graphics task", msg);
    }
    commands = t->commands;
    task.commands = commands;
    task.count = t->commands_size / (uint32_t)sizeof(Command);
    task.framebuffer = t->framebuffer;
    task.last = (t->flags & 0x40) != 0;
    if (task.count == 0 || (commands[task.count - 1].w0 >> 24) != 0xDF) {
        port_fatal("func_800005E0: a display list of %u commands does not end with G_ENDDL", task.count);
    }
    g_only_retraces = 0;
    on_program_thread(call_draw, &task);
    func_80036E00(t->done_queue, (int32_t)port_ptr_to_slot(t->done_msg), 1);
}

/* ---- Message queues, as the game calls them ---- */

/* osCreateMesgQueue: makes mq an empty queue with room for count messages at msgs. The same here. */
void func_80036B60(void *mq, void *msgs, int32_t count) {
    Queue q = { msgs, 0, 0, count, QUEUE_MARK };

    if (mq == NULL || msgs == NULL || count <= 0) {
        port_fatal("func_80036B60 (osCreateMesgQueue): queue %p, messages %p, count %d", mq, msgs, (int)count);
    }
    queue_put(mq, &q);
}

/* osSendMesg: puts msg at the end of mq. When mq is full it waits for room if wait is 1, else gives up with -1. Here
 * a message to the graphics task thread's queue is the task itself, which is drawn at once. */
int32_t func_80036E00(void *mq, int32_t msg, int32_t wait) {
    Queue q;

    if (mq == g_task_queue && mq != NULL) {
        run_task((uint32_t)msg);
        return 0;
    }
    q = queue_get(mq, "func_80036E00 (osSendMesg)");
    while (q.valid >= q.count) {
        if (wait != 1) {
            return -1;
        }
        thread_wait(WAIT_SEND, mq, "func_80036E00 (osSendMesg)");
        q = queue_get(mq, "func_80036E00 (osSendMesg)");
    }
    memcpy(q.msgs + 4 * (size_t)((q.first + q.valid) % q.count), &msg, 4);
    q.valid++;
    queue_put(mq, &q);
    thread_yield();
    return 0;
}

/* osRecvMesg: takes the oldest message of mq, into *msg unless msg is NULL. When mq is empty it waits for one if wait
 * is not 0, else gives up with -1. Here a wait for the next retrace makes it happen. */
int32_t func_80036CD0(void *mq, void *msg, int32_t wait) {
    Queue q = queue_get(mq, "func_80036CD0 (osRecvMesg)");

    while (q.valid == 0) {
        if (wait == 0) {
            return -1;
        }
        if (is_client(mq)) {
            retrace();
        } else {
            thread_wait(WAIT_RECEIVE, mq, "func_80036CD0 (osRecvMesg)");
        }
        q = queue_get(mq, "func_80036CD0 (osRecvMesg)");
    }
    if (msg != NULL) {
        memcpy(msg, q.msgs + 4 * (size_t)q.first, 4);
    }
    q.first = (q.first + 1) % q.count;
    q.valid--;
    queue_put(mq, &q);
    thread_yield();
    return 0;
}

/* osSetEventMesg: says which queue gets which message when an event happens. The match program only asks for event 5,
 * the end of a command to the controllers. */
void func_80036F30(int32_t event, void *mq, int32_t msg) {
    if (event != 5) {
        port_fatal("func_80036F30 (osSetEventMesg): event %d; the port only has the controllers' (5)", (int)event);
    }
    g_si_queue = mq;
    g_si_msg = msg;
}

/* osCreateThread: sets a thread up, with the top of its stack and its priority, and leaves it stopped. The port gives
 * the thread a stack of its own size. arg is entry's argument, which the one thread the game creates does not take. */
void func_80037520(void *thread, int32_t id, void (*entry)(void), int32_t arg, void *stack, int32_t priority) {
    (void)stack;
    if (!g_running || thread == NULL || thread_find(thread) != NULL || arg != 0) {
        port_fatal("func_80037520 (osCreateThread): thread %d at %p, argument %d%s", (int)id, thread, (int)arg,
                   g_running ? "" : ", outside game_sdk_run");
    }
    thread_add(thread, id, priority, entry);
}

/* osStartThread: lets a thread run; with a higher priority than the caller's it runs at once. The same here. */
void func_800376E0(void *thread) {
    Thread *t = thread != NULL ? thread_find(thread) : NULL;

    if (t == NULL || t->started) {
        port_fatal("func_800376E0 (osStartThread): the thread at %p was %s", thread,
                   t == NULL ? "never created" : "started before");
    }
    thread_begin(t);
    thread_yield();
}

/* osScAddClient: puts client into the scheduler's list, so that its queue mq gets a message at each retrace (and one
 * when the player presses the reset button, which a PC does not have). The port keeps the list itself, and writes
 * neither the scheduler's record nor the client's. */
void func_80000D38(void *sc, void *client, void *mq) {
    (void)sc;
    (void)client;
    if (g_client_count == MAX_CLIENTS) {
        port_fatal("func_80000D38 (osScAddClient): the port has room for %d clients", MAX_CLIENTS);
    }
    g_clients[g_client_count++] = mq;
}

/* osSetIntMask: says which interrupts may stop the program, and returns what was set before. The PC has none; the game
 * only hands the old mask back. */
int32_t func_8002E980(int32_t mask) {
    static int32_t current = 0x3FFF01; /* libultra's OS_IM_ALL */
    int32_t old = current;

    current = mask;
    return old;
}

/* ---- The cartridge and the caches ---- */

/* osCartRomInit: sets the cartridge's bus timing up once and returns its handle, which the game only passes on to
 * osEPiStartDma. Here the handle is an address that stands for the cartridge. */
static uint8_t g_cartridge;

void *port_osCartRomInit(void) {
    return &g_cartridge;
}

/* The record of a cartridge read (Nintendo's OSIoMesg, as port_decls.h's AnimChannel has it). */
typedef struct {
    uint16_t type;
    uint8_t priority;
    uint8_t status;
    void *queue; /* gets the record's address as a message when the read has ended */
    void *destination;
    uint32_t rom;
    uint32_t size;
    void *handle;
} ReadRequest;

/* osEPiStartDma: hands a read to the cartridge's thread and returns 0 (-1 before that thread exists); the thread copies
 * the bytes while the game goes on, then sends the message. Here the bytes are copied, from the ROM in memory, and the
 * message sent before it returns. */
int32_t func_8002EDA0(void *handle, void *request, int32_t direction) {
    const ReadRequest *read = request;

    if (handle != &g_cartridge || direction != 0) {
        port_fatal("func_8002EDA0 (osEPiStartDma): handle %p, direction %d; the port only reads the cartridge", handle,
                   (int)direction);
    }
    port_rom_read(read->destination, read->rom, read->size);
    func_80036E00(read->queue, (int32_t)port_ptr_to_slot(request), 0);
    return 0;
}

/* osInvalDCache, osInvalICache, osWritebackDCache, osWritebackDCacheAll: keep the N64's caches and its memory the same
 * where the hardware reads or writes memory. A PC does that by itself. */
void port_osInvalDCache(void *address, int32_t size) {
    (void)address;
    (void)size;
}

void func_800343C0(void *address, int32_t size) {
    (void)address;
    (void)size;
}

void func_80034440(void *address, int32_t size) {
    (void)address;
    (void)size;
}

void func_800344C0(void) {
}

/* ---- The controllers and the Rumble Pak ----
 * The game's records keep the N64's layout: a controller's status is 4 bytes (u16 type, u8 status, u8 error), its state
 * 6 bytes (u16 buttons, s8 stick x, s8 stick y, u8 error and one unused byte). A controller that is not plugged in has
 * the error 8, and the rest of its record is left as it was, as on the N64. */
#define PAD_TYPE 0x0005 /* a standard controller */
#define PAD_MISSING 8

static void call_read_pads(void *pads) {
    if (g_hooks.read_pads != NULL) {
        g_hooks.read_pads(g_hooks.user, pads);
    }
}

/* A command to the controllers has ended: its message goes to the queue that func_80036F30 was given. */
static void si_done(const char *function) {
    if (g_si_queue == NULL) {
        port_fatal("%s: no queue waits for the controllers (osSetEventMesg)", function);
    }
    func_80036E00(g_si_queue, g_si_msg, 0);
}

/* osContInit: waits until the controllers have power, asks them what they are, and writes which ports have one (a bit
 * each) and the four status records. It takes the messages of its own commands, so none is left. Here nothing has to
 * be asked. */
int32_t func_80034770(void *mq, void *plugged, void *status) {
    uint8_t ports = (uint8_t)g_plugged;

    (void)mq;
    memcpy(plugged, &ports, 1);
    func_80034570(status);
    return 0;
}

/* osContSetCh: how many ports the commands below ask. The game asks all four, always. */
int32_t func_80034A80(int32_t count) {
    if (count != 4) {
        port_fatal("func_80034A80 (osContSetCh): %d controllers, where the game always reads 4", (int)count);
    }
    return 0;
}

/* osContStartQuery: asks the controllers what they are; the message comes when the answers are there, at once here. */
int32_t func_800344F0(void *mq) {
    (void)mq;
    si_done("func_800344F0 (osContStartQuery)");
    return 0;
}

/* osContGetQuery: writes the answers, the four status records. The status byte 0 says that no pak is plugged into the
 * controller. */
void func_80034570(void *status) {
    uint8_t *record = status;
    const uint16_t type = PAD_TYPE;
    int i;

    for (i = 0; i < 4; i++, record += 4) {
        if ((g_plugged >> i) & 1) {
            memcpy(record, &type, 2);
            record[2] = 0;
            record[3] = 0;
        } else {
            record[3] = PAD_MISSING;
        }
    }
}

/* osContStartReadData: asks the controllers for their buttons and sticks; the message comes when they have answered, at
 * once here. */
int32_t func_80034590(void *mq) {
    (void)mq;
    si_done("func_80034590 (osContStartReadData)");
    return 0;
}

/* osContGetReadData: writes the answers, the four states. The hook is asked here and not when the read starts, because
 * the game starts each read at the end of the frame before: so a button reaches the game a frame earlier. */
void func_80034618(void *pads) {
    GamePad state[4];
    uint8_t *record = pads;
    int i;

    memset(state, 0, sizeof(state));
    on_program_thread(call_read_pads, state);
    for (i = 0; i < 4; i++, record += 6) {
        if ((g_plugged >> i) & 1) {
            memcpy(record, &state[i].buttons, 2);
            record[2] = (uint8_t)state[i].stick_x;
            record[3] = (uint8_t)state[i].stick_y;
            record[4] = 0;
        } else {
            record[4] = PAD_MISSING;
        }
    }
}

/* The Rumble Pak. A controller has one when the program says so (game_sdk_set_rumble_paks: in a window, a game pad that
 * can rumble). The game's record of a pak has the N64's 0x68 bytes (OSPfs), of which only these functions read
 * anything: at offset 0 the N64's status word, whose bit 0x8 (PFS_MOTOR_INITIALIZED) osMotorInit sets when it has
 * found a Rumble Pak and clears when not, and at offset 8 the controller's number. They are kept in the PC's byte
 * order.
 * The game (func_80005C54, func_80005818, func_800056C0) only asks whether osMotorInit answered 0, and whether
 * __osMotorAccess answered 4 (PFS_ERR_CONTRFAIL), on which it tries to stop the motor again in the next frame. */
#define PAK_STATUS 0
#define PAK_CHANNEL 8
#define PFS_MOTOR_INITIALIZED 0x8
#define PFS_ERR_NOPACK 1
#define PFS_ERR_CONTRFAIL 4
#define PFS_ERR_INVALID 5

typedef struct {
    int channel;
    int on;
} MotorCall;

static void call_motor(void *argument) {
    const MotorCall *call = argument;

    motor(call->channel, call->on);
}

/* osMotorInit: looks for a Rumble Pak in controller `channel` and sets its record up. Answers 0 when there is one, and
 * 1 (PFS_ERR_NOPACK) when not, as the N64 does for a controller without a pak or without a controller. Without a pak
 * the N64 also writes the record (status 0, the channel and the queue), which nothing in the game reads; here a record
 * is only written when it has to change, so that a run without paks leaves the game's variables as they were before
 * the port had paks (the match log's digest of them stays the same). The channel is taken as 16 bits: one of the
 * game's files declares it so (func_80005C54), and on 64-bit Windows a caller may then leave the upper bits of the
 * register unset. */
int32_t func_800399D4(void *mq, void *pak, int32_t channel) {
    const int32_t number = (int16_t)channel;
    int32_t status;

    (void)mq;
    memcpy(&status, (const uint8_t *)pak + PAK_STATUS, 4);
    if (number >= 0 && number < 4 && ((g_rumble_paks >> number) & 1)) {
        status = PFS_MOTOR_INITIALIZED;
        memcpy((uint8_t *)pak + PAK_CHANNEL, &number, 4);
        memcpy((uint8_t *)pak + PAK_STATUS, &status, 4);
        return 0;
    }
    if (status & PFS_MOTOR_INITIALIZED) { /* a pak that was there before: its record is set up no more */
        status = 0;
        memcpy((uint8_t *)pak + PAK_STATUS, &status, 4);
    }
    return PFS_ERR_NOPACK;
}

/* __osMotorAccess: starts (1) or stops (0) the motor of a Rumble Pak. For a record that osMotorInit has not set up the
 * N64 answers 5 (PFS_ERR_INVALID), as for a controller without a pak, which the game also calls it for. A pak that has
 * been taken out since does not answer: 4 (PFS_ERR_CONTRFAIL); its motor was stopped when it went. */
int32_t func_80039890(void *pak, int32_t on) {
    int32_t status, channel;
    MotorCall call;

    memcpy(&status, (const uint8_t *)pak + PAK_STATUS, 4);
    memcpy(&channel, (const uint8_t *)pak + PAK_CHANNEL, 4);
    if (!(status & PFS_MOTOR_INITIALIZED) || channel < 0 || channel > 3) {
        return PFS_ERR_INVALID;
    }
    if (!((g_rumble_paks >> channel) & 1)) {
        return PFS_ERR_CONTRFAIL;
    }
    if (on) {
        g_rumbling |= 1u << channel;
    } else {
        g_rumbling &= ~(1u << channel);
    }
    if (!g_rumble_held) {
        call.channel = channel;
        call.on = on != 0;
        on_program_thread(call_motor, &call);
    }
    return 0;
}

/* ---- The clock ---- */

/* The CPU's count register runs at half the CPU's 93.75 MHz: this many counts pass between two retraces at 60 a
 * second. */
#define COUNTS_PER_RETRACE (46875000u / 60u)

/* osGetTime: the time since the console was switched on, in counts of the CPU's count register. Here it is worked out
 * from the retraces the game has waited for, so that it is the same on every run. Overlay 1 reads it once when the
 * front end starts (func_800DA494_ovl1, which turns it into microseconds). */
uint64_t func_80037890(void) {
    uint64_t time = (uint64_t)g_retraces * COUNTS_PER_RETRACE;
    return time;
}

/* ---- Video ----
 * osViSetMode, osViSetSpecialFeatures, osViSetYScale, osViBlack: set the N64's video output up. The window's picture is
 * drawn by the draw hook, so nothing is left to do. */
void func_80038250(void *mode) {
    (void)mode;
}

void func_800382A0(int32_t features) {
    (void)features;
}

void func_80038410(float scale) {
    (void)scale;
}

void func_800387C0(int32_t black) {
    (void)black;
}

/* ---- Sound (libmus) ----
 * The libmus functions that the game calls, on the port's player (src/audio/music.c). What the game sees of it:
 * - The player ticks once a retrace (music_tick, from retrace()). MusInitialize makes its period D_8008D298
 *   1000000 / 60 microseconds of sound (1000000 / 50 on a PAL console), and the audio thread makes a retrace's worth of
 *   sound at each retrace; it has a higher priority (0x50) than the game's threads, so the tick comes before they go
 *   on. (Project64 ticks about 9% more often than it retraces, as its clock runs fast: 12,802 ticks in 11,774 of its
 *   audio frames.)
 * - A song starts paused: MusStartSong leaves the player the command that unpauses it at the next tick. A stop that
 *   finds a channel still paused ends it at the next tick, whatever the speed.
 * - A stop (MusHandleStop, MusStop) with speed s ends a channel after s + 1 ticks; a channel that fades still plays,
 *   for the questions too, and a second stop does not start the fade again.
 * - The game's waits are on this: func_80017C64 stops the old songs or jingle, and starts the next one 15 frames after
 *   they have ended; func_800036DC stops everything and asks in a loop, without a wait for a message, until nothing
 *   plays. On the N64 the player's ticks end the fades while it spins; here a question while a channel fades lets the
 *   next retrace come, with its tick (MusAsk).
 * The answers count channels, as libmus's do: a song has one for each of its lines and one for its master track. */

/* MusInitialize's configuration (libmus's musConfig): as src/main/func_80003420.c fills it on the PC. */
typedef struct {
    int32_t control_flag;
    int32_t channels;
    void *sched;
    int32_t thread_priority;
    void *heap;
    int32_t heap_length;
    void *ptr;            /* the songs' sample bank */
    void *wbk;            /* the ROM address of its samples, as a pointer's value */
    void *default_fxbank; /* the effect bank */
    int32_t fifo_length;
    int32_t syn_words[8]; /* the synthesizer's settings: updates, output rate (0x7080), ... */
} MusConfig;

/* osTvType 1 (NTSC), the only region of the supported ROM: 60 retraces a second (src/game_vars_fill.c). */
#define MUSIC_RETRACE_RATE 60

static const GameSdkSoundWatch *g_sound_watch;

void game_sdk_set_sound_watch(const GameSdkSoundWatch *watch) {
    g_sound_watch = watch;
}

void game_sdk_set_sound_voices(const struct MusicVoices *voices) {
    music_set_voices(&g_music, voices);
}

struct Music *game_sdk_music(void) {
    return &g_music;
}

/* ---- The Sound Player's hold on the songs ----
 * Adapted from Turnbuckle Dive's src/game_sdk.c (MIT, Copyright (c) 2026 soulsdweeb212), whose hold lets the game's
 * song requests run and only blocks their libmus calls. No Mercy's requester, func_80017C64, keeps more state of its
 * own (the loaded layer bank, the crossfade, the 15-frame wait), which the game's requests would rewrite under the
 * player's song, so here they return early instead (port_song_asked). The libmus guards stay for the game's direct
 * song calls: MusStop(3, ...) in the main loop and the match, and any other start or stop of a held song. */

/* game_sdk_song_asked before the game has asked for a song. */
#define NO_SONG_ASKED (-1)

static struct {
    int hold;                  /* game_sdk_hold_songs */
    int player_calls;          /* game_sdk_player_calls */
    int held_count;            /* game_sdk_set_held_songs */
    int32_t held[GAME_SDK_HELD_SONGS];
    int32_t song_asked;        /* the song the game's screens last asked for, NO_SONG_ASKED before the first */
    int32_t first_song_asked;  /* since the hold started; NO_SONG_ASKED until the game asks */
    int song_asked_changed;    /* since the hold started, the game has asked for another song than its first */
    int planted_fault;         /* game_sdk_plant_song_hold_fault */
} g_songs = { 0, 0, 0, { 0 }, NO_SONG_ASKED, NO_SONG_ASKED, 0, 0 };

void game_sdk_hold_songs(int hold) {
    g_songs.hold = hold;
    g_songs.held_count = 0;
    g_songs.first_song_asked = NO_SONG_ASKED;
    g_songs.song_asked_changed = 0;
}

void game_sdk_player_calls(int on) {
    g_songs.player_calls = on;
}

void game_sdk_set_held_songs(const int32_t *handles, int count) {
    int i;

    if (count > GAME_SDK_HELD_SONGS) {
        count = GAME_SDK_HELD_SONGS;
    }
    for (i = 0; i < count; i++) {
        g_songs.held[i] = handles[i];
    }
    g_songs.held_count = count;
}

int game_sdk_held_songs(int32_t handles[GAME_SDK_HELD_SONGS]) {
    int i;

    for (i = 0; i < g_songs.held_count; i++) {
        handles[i] = g_songs.held[i];
    }
    return g_songs.held_count;
}

int game_sdk_scene_changed(void) {
    return g_songs.hold && g_songs.song_asked_changed;
}

int32_t game_sdk_song_asked(void) {
    return g_songs.song_asked;
}

void game_sdk_plant_song_hold_fault(void) {
    g_songs.planted_fault = 1;
}

/* func_80017C64 calls it with each song a screen asks for (port.h). Only the game's own requests count: the Sound
 * Player's go through func_80017C64 too. */
int32_t port_song_asked(int32_t song) {
    if (g_songs.player_calls) {
        return 0;
    }
    g_songs.song_asked = song;
    if (!g_songs.hold) {
        return 0;
    }
    if (g_songs.first_song_asked == NO_SONG_ASKED) {
        g_songs.first_song_asked = song;
    } else if (song != g_songs.first_song_asked) {
        g_songs.song_asked_changed = 1;
    }
    if (g_songs.planted_fault) {
        return 0; /* Turnbuckle Dive's way: the game's request goes on */
    }
    return 1;
}

static void (*g_anim_hook)(int slot, int anim, int previous, int blend);
static int g_anim_hook_fault; /* game_sdk_plant_anim_hook_fault */

void game_sdk_set_anim_hook(void (*hook)(int slot, int anim, int previous, int blend)) {
    g_anim_hook = hook;
}

void game_sdk_plant_anim_hook_fault(void) {
    g_anim_hook_fault = 1;
}

void port_anim_started(int32_t slot, int16_t anim, int16_t previous, int32_t blend) {
    if (g_anim_hook == NULL || g_anim_hook_fault) {
        return;
    }
    g_anim_hook(slot, anim, previous, blend);
}

static void (*g_scene_choose_begin)(void);
static void (*g_scene_choose_end)(void);

void game_sdk_set_scene_choosing(void (*begin)(void), void (*end)(void)) {
    g_scene_choose_begin = begin;
    g_scene_choose_end = end;
}

void port_scene_choose_begin(void) {
    if (g_scene_choose_begin != NULL) {
        g_scene_choose_begin();
    }
}

void port_scene_choose_end(void) {
    if (g_scene_choose_end != NULL) {
        g_scene_choose_end();
    }
}

/* Whether a libmus call of the game's own is held back. */
static int held_back(void) {
    return g_songs.hold && !g_songs.player_calls;
}

static int is_held_song(int32_t handle) {
    int i;

    for (i = 0; i < g_songs.held_count; i++) {
        if (g_songs.held[i] == handle) {
            return 1;
        }
    }
    return 0;
}

/* Tells the watcher about a call that the game made and what it answered. */
static void sound_watched(const char *name, int count, int32_t a, int32_t b, int32_t c, int32_t d, int32_t e,
                          int32_t answer) {
    int32_t arguments[5];

    if (g_sound_watch == NULL || g_sound_watch->call == NULL) {
        return;
    }
    arguments[0] = a;
    arguments[1] = b;
    arguments[2] = c;
    arguments[3] = d;
    arguments[4] = e;
    g_sound_watch->call(g_sound_watch->user, name, count, arguments, answer);
}

static uint32_t rom_address_of(const void *pointer) {
    return (uint32_t)(uintptr_t)pointer;
}

/* The player's six synthesizer calls, on the port's synthesizer (src/audio/sound.h). */
static void synth_start(void *context, int voice, const MusicWave *wave) {
    (void)context;
    sound_voice_start(voice, wave->samples_rom, wave->index);
}

static void synth_stop(void *context, int voice) {
    (void)context;
    sound_voice_stop(voice);
}

static void synth_set_volume(void *context, int voice, int16_t volume, int32_t time_us) {
    (void)context;
    sound_voice_set_volume(voice, volume, time_us);
}

static void synth_set_pan(void *context, int voice, uint8_t pan) {
    (void)context;
    sound_voice_set_pan(voice, pan);
}

static void synth_set_pitch(void *context, int voice, float ratio) {
    (void)context;
    sound_voice_set_pitch(voice, ratio);
}

static void synth_set_fxmix(void *context, int voice, uint8_t fxmix) {
    (void)context;
    sound_voice_set_fxmix(voice, fxmix);
}

static const MusicVoices g_synth_voices = { NULL,          synth_start,     synth_stop,     synth_set_volume,
                                            synth_set_pan, synth_set_pitch, synth_set_fxmix };

static int32_t music_tick_player(void *music) {
    return music_frame(music);
}

/* One tick of the player, inside one of the synthesizer's (sound_tick), which makes the sound of the retrace. */
static void music_tick(void) {
    if (!g_music.started) {
        return;
    }
    if (g_sound_watch != NULL && g_sound_watch->tick != NULL) {
        g_sound_watch->tick(g_sound_watch->user, g_retraces);
    }
    sound_tick(music_tick_player, &g_music);
}

/* MusInitialize: the player, its first sample bank and its default effect bank, all songs and effects at full
 * volume. The voices, the heap and the audio thread are the synthesizer's (src/audio). */
void func_80026F60(void *config) {
    const MusConfig *c = config;
    MusicVoices voices = g_music.voices;
    size_t rom_size;
    const uint8_t *rom = rom_attached(&rom_size);

    if (rom != NULL && !sound_started()) {
        sound_start(rom, rom_size);
    }
    if (voices.start == NULL) {
        voices = g_synth_voices;
    }
    music_initialize(&g_music, MUSIC_RETRACE_RATE);
    music_set_voices(&g_music, &voices);
    if (c->ptr != NULL && c->wbk != NULL) {
        music_ptr_bank_initialize(&g_music, c->ptr, rom_address_of(c->wbk));
    }
    if (c->default_fxbank != NULL) {
        music_fx_bank_initialize(&g_music, c->default_fxbank);
    }
    sound_watched("MusInitialize", 0, 0, 0, 0, 0, 0, 0);
}

/* MusPtrBankInitialize: a sample bank, whose samples start at the ROM address that waves holds. */
void func_80027AD8(void *bank, void *waves) {
    music_ptr_bank_initialize(&g_music, bank, rom_address_of(waves));
    sound_watched("MusPtrBankInitialize", 1, (int32_t)rom_address_of(waves), 0, 0, 0, 0, 0);
}

/* MusFxBankInitialize. */
void func_80027CA0(void *bank) {
    music_fx_bank_initialize(&g_music, bank);
    sound_watched("MusFxBankInitialize", 0, 0, 0, 0, 0, 0, 0);
}

/* MusFxBankSetSingle: the bank of the next effect only. */
void func_80027D38(void *bank) {
    music_fx_bank_set_single(&g_music, bank);
    sound_watched("MusFxBankSetSingle", 0, 0, 0, 0, 0, 0, 0);
}

/* MusFxBankSetPtrBank: the sample bank of an effect bank. */
void func_80027D50(void *bank, void *pointers) {
    music_fx_bank_set_ptr_bank(&g_music, bank, pointers);
    sound_watched("MusFxBankSetPtrBank", 0, 0, 0, 0, 0, 0, 0);
}

/* MusSetMasterVolume: the volume of all songs or effects, 0 to 0x7FFF. */
void func_800271E8(int32_t classes, int16_t volume) {
    music_set_master_volume(&g_music, classes, (uint16_t)volume);
    sound_watched("MusSetMasterVolume", 2, classes, volume, 0, 0, 0, 0);
}

/* MusStartSong: starts the song at song and gives its handle; 0 for the game's own call while the Sound Player holds
 * the songs. */
int32_t func_80027214(void *song) {
    int32_t handle;

    if (song == NULL) {
        port_fatal("func_80027214 (MusStartSong): no song");
    }
    if (held_back()) {
        handle = 0; /* the Sound Player holds the songs */
    } else {
        handle = music_start_song(&g_music, song);
    }
    sound_watched("MusStartSong", 0, 0, 0, 0, 0, 0, handle);
    return handle;
}

/* MusStartEffect: starts an effect at the middle volume and place. MusStartEffect2: with the volume, place (pan) and
 * priority given; restart starts an effect that already sounds over. Each gives the effect's handle, 0 for none. */
int32_t func_80027494(int16_t number) {
    int32_t handle = music_start_effect(&g_music, number);

    sound_watched("MusStartEffect", 1, number, 0, 0, 0, 0, handle);
    return handle;
}

int32_t func_80027514(int16_t number, int16_t volume, int16_t pan, int16_t restart, int16_t priority) {
    int32_t handle = music_start_effect2(&g_music, number, volume, pan, restart, priority);

    sound_watched("MusStartEffect2", 5, number, volume, pan, restart, priority, handle);
    return handle;
}

/* MusStop: fades all songs or effects out, in speed + 1 ticks; the game's own call leaves the songs alone while the
 * Sound Player holds them. */
void func_8002762C(int32_t classes, int32_t speed) {
    int32_t stopped = classes;

    if (held_back()) {
        stopped &= ~MUSIC_SONGS_CLASS; /* the Sound Player holds the songs */
    }
    music_stop(&g_music, stopped, speed);
    sound_watched("MusStop", 2, classes, speed, 0, 0, 0, 0);
}

/* MusAsk: how many channels play songs or effects. Its only caller, func_800036DC, asks in a loop until nothing plays
 * (see "Sound"). */
int32_t func_800276F8(int32_t classes) {
    int32_t playing;

    if (music_fading(&g_music, classes)) {
        retrace();
    }
    playing = music_ask(&g_music, classes);
    sound_watched("MusAsk", 1, classes, 0, 0, 0, 0, playing);
    return playing;
}

/* MusHandleAsk: how many channels play handle; 0 when it has ended. */
int32_t func_8002782C(int32_t handle) {
    int32_t playing = music_handle_ask(&g_music, handle);

    sound_watched("MusHandleAsk", 1, handle, 0, 0, 0, 0, playing);
    return playing;
}

/* MusHandleStop: fades one song or effect out, in speed + 1 ticks. Gives how many channels it started to fade. The
 * game's own call does not stop a song that the Sound Player holds. */
int32_t func_80027778(int32_t handle, int16_t speed) {
    int32_t stopped = 0;

    if (!held_back() || !is_held_song(handle)) {
        stopped = music_handle_stop(&g_music, handle, speed);
    }
    sound_watched("MusHandleStop", 2, handle, speed, 0, 0, 0, stopped);
    return stopped;
}

/* MusHandleSetVolume, MusHandleSetReverb: the volume (0x80 is the song's own) and the echo of one song or effect. */
int32_t func_80027884(int32_t handle, int16_t volume) {
    int32_t changed = music_handle_set_volume(&g_music, handle, volume);

    sound_watched("MusHandleSetVolume", 2, handle, volume, 0, 0, 0, changed);
    return changed;
}

int32_t func_80027A50(int32_t handle, int16_t reverb) {
    int32_t changed = music_handle_set_reverb(&g_music, handle, reverb);

    sound_watched("MusHandleSetReverb", 2, handle, reverb, 0, 0, 0, changed);
    return changed;
}

/* MusHandleSetPan: where one song or effect sounds, from left to right (0x80 the middle); overlay 5's
 * func_80108548_ovl5 calls it. */
int32_t func_800278E4(int32_t handle, int32_t pan) {
    int32_t changed = music_handle_set_pan(&g_music, handle, (int16_t)pan);

    sound_watched("MusHandleSetPan", 2, handle, pan, 0, 0, 0, changed);
    return changed;
}

/* func_80029CC4: AKI's setter in libmus's player (docs/sdk_functions.md: no SDK name). It keeps the word D_80052E70,
 * which __MusIntSetVolumeAndPan (func_80028888) reads to put every sound in the middle; the game's func_80003714 sets
 * it from the menus' sound option (1 for mono, inferred). */
void func_80029CC4(int32_t pan_to_middle) {
    music_set_pan_to_middle(&g_music, pan_to_middle);
    sound_watched("func_80029CC4", 1, pan_to_middle, 0, 0, 0, 0, 0);
}

/* ---- The RSP's boot code ----
 * On the N64 func_80040380 is 0xD0 bytes of RSP code and func_80040450 what follows it. func_80002DE4 writes the
 * address and the distance into each graphics task, and nothing on the PC reads them. They are two variables here, so
 * the distance is not 0xD0. */
char func_80040380[0xD0];
char func_80040450[1];
