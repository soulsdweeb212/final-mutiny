/* retrace_clock: the clock that paces the match in its window (src/dev/retrace_clock.c), with a time of the test's own,
 * so that it takes no time and needs no window. The test plays a game that takes two retraces for each frame and then
 * draws it, as src/dev/match_window.cpp does, on displays of several refresh rates, and checks:
 *
 * - the game gets 60 retraces a second, whatever the display's refresh rate is, also when a frame takes up to 30
 *   milliseconds of work, and after three hours;
 * - a frame that is late by less than 100 milliseconds is made up for;
 * - after a stop of ten seconds the game goes on at its speed and does not run fast to catch up;
 * - in the Match Inspector's slow motion (RetraceClock.slow) the retraces come that many times slower, from the moment
 *   it changes on, without a restart or a rush, and the normal speed is back after it; slow 0 and 1 give the same
 *   moments.
 *
 * retrace_clock FAULT plants a fault, which the test must report:
 *     no-wait  the program does not wait for the retraces
 *     drift    each retrace is counted from the one before, when it came, and not from the clock's start
 *     catch-up the clock does not start again after a long stop
 *     not-slow the program does not give the clock the slow motion */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "dev/retrace_clock.h"

#define MS 1000000u
#define SECOND 1000000000u

static const char *g_fault = "";
static int g_failed;

static int fault(const char *name) {
    return strcmp(g_fault, name) == 0;
}

static void check(int ok, const char *what) {
    printf("%s: %s\n", ok ? "ok" : "FAIL", what);
    g_failed |= !ok;
}

/* The time of the test, and the game that runs in it. */
typedef struct {
    uint64_t now;
    RetraceClock clock;
    uint64_t shown;   /* when the display showed the last picture */
    uint32_t refresh; /* the display's refreshes a second; 0: it never makes the program wait */
} Run;

static void retrace(Run *r) {
    uint64_t due;

    if (fault("drift")) {
        r->clock.start = r->now;
        r->clock.count = 0;
    }
    due = retrace_clock_next(&r->clock, r->now);
    if (fault("catch-up") && r->clock.restarts != 0) {
        r->clock.start = 0; /* as if it had gone on from its first start, which was at 0 */
        r->clock.count = r->clock.restarts;
        due = r->now;
    }
    if (due > r->now && !fault("no-wait")) {
        r->now = due + 60000; /* a system wakes a program a little late */
    }
}

/* One frame: the game and the drawing work, the display takes the picture at its next refresh, and two retraces. */
static void frame(Run *r, uint64_t work) {
    r->now += work;
    if (r->refresh != 0) {
        const uint64_t refresh = r->shown * r->refresh / SECOND + 1; /* one picture for each refresh at most */
        const uint64_t next = r->now * r->refresh / SECOND + 1;
        const uint64_t at = (next > refresh ? next : refresh) * SECOND / r->refresh + 1;

        r->now = r->shown = at;
    }
    retrace(r);
    retrace(r);
}

/* How many retraces a second the game gets in this many frames. */
static double speed(Run *r, uint32_t frames, uint64_t work, uint64_t work_of_every_fifth) {
    const uint64_t start = r->now;
    uint32_t i;

    for (i = 0; i < frames; i++) {
        frame(r, i % 5 == 4 ? work_of_every_fifth : work);
    }
    return 2.0 * frames * SECOND / (double)(r->now - start);
}

static int near(double value, double wanted) {
    return value > wanted * 0.999 && value < wanted * 1.001;
}

/* The Match Inspector's slow motion, switched on and off while the game runs. */
static void check_slow_motion(void) {
    RetraceClock normal;
    RetraceClock zero;
    int same = 1;
    double got;
    char what[128];
    uint64_t now;
    Run r;

    memset(&r, 0, sizeof(r));
    speed(&r, 300, 5 * MS, 5 * MS);
    r.clock.slow = fault("not-slow") ? 1 : 2;
    got = speed(&r, 300, 5 * MS, 5 * MS);
    snprintf(what, sizeof(what), "30 retraces a second in slow motion 2: %.3f", got);
    check(near(got, 30.0) && r.clock.restarts == 0, what);
    r.clock.slow = fault("not-slow") ? 1 : 8;
    got = speed(&r, 100, 5 * MS, 30 * MS);
    snprintf(what, sizeof(what), "7.5 retraces a second in slow motion 8: %.3f", got);
    check(near(got, 7.5) && r.clock.restarts == 0, what);
    r.clock.slow = 1;
    got = speed(&r, 300, 5 * MS, 5 * MS);
    snprintf(what, sizeof(what), "60 a second again after the slow motion: %.3f, %u restarts", got, r.clock.restarts);
    check(near(got, 60.0) && r.clock.restarts == 0, what);

    /* slow 0, a clock that was never given one, and slow 1 give the same moments. */
    memset(&normal, 0, sizeof(normal));
    memset(&zero, 0, sizeof(zero));
    normal.slow = 1;
    for (now = 0; now < 100 * (uint64_t)SECOND; now += SECOND / 61) {
        same &= retrace_clock_next(&normal, now) == retrace_clock_next(&zero, now);
    }
    check(same, "slow motion 0 and 1 give the same moments for 100 seconds");
}

int main(int argc, char **argv) {
    static const uint32_t rates[] = { 0, 50, 60, 75, 120, 144, 165 };
    Run r;
    double got;
    char what[128];
    unsigned i;

    g_fault = argc > 1 ? argv[1] : "";
    for (i = 0; i < sizeof(rates) / sizeof(rates[0]); i++) {
        memset(&r, 0, sizeof(r));
        r.refresh = rates[i];
        got = speed(&r, 2000, 5 * MS, 5 * MS);
        snprintf(what, sizeof(what), "60 retraces a second on a display of %u Hz: %.3f", rates[i], got);
        check(near(got, 60.0), what);
    }

    memset(&r, 0, sizeof(r));
    got = speed(&r, 2000, 5 * MS, 30 * MS);
    snprintf(what, sizeof(what), "60 a second with frames of 5 and 30 milliseconds: %.3f", got);
    check(near(got, 60.0), what);
    got = speed(&r, 3 * 3600 * 30, 5 * MS, 5 * MS);
    snprintf(what, sizeof(what), "60 a second after three hours: %.3f", got);
    check(near(got, 60.0) && r.clock.restarts == 0, what);

    /* One frame that takes 90 milliseconds: after a second of frames the game is where it would have been. */
    memset(&r, 0, sizeof(r));
    speed(&r, 30, 5 * MS, 5 * MS);
    frame(&r, 90 * MS);
    speed(&r, 29, 5 * MS, 5 * MS);
    snprintf(what, sizeof(what), "a late frame is made up for: 120 retraces in %.3f seconds", (double)r.now / SECOND);
    check(r.now > 1990 * (uint64_t)MS && r.now < 2010 * (uint64_t)MS && r.clock.restarts == 0, what);

    /* A stop of ten seconds: the second after it has 60 retraces, and not all those of the ten seconds. */
    r.now += 10 * (uint64_t)SECOND;
    got = speed(&r, 30, 5 * MS, 5 * MS);
    snprintf(what, sizeof(what), "no rush after a stop of ten seconds: %.1f retraces a second", got);
    check(got < 64.0 && got > 56.0, what);

    /* A computer that is too slow, with time for 40 retraces a second: the game runs nearly that fast. */
    memset(&r, 0, sizeof(r));
    got = speed(&r, 300, 50 * MS, 50 * MS);
    snprintf(what, sizeof(what), "frames that all take 50 milliseconds: %.1f retraces a second", got);
    check(got > 37.0 && got < 41.0, what);

    check_slow_motion();
    return g_failed;
}
