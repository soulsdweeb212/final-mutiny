/* The clock of the retraces (src/dev/retrace_clock.h). */
#include "dev/retrace_clock.h"

#define NANOSECONDS_PER_SECOND 1000000000u

/* The slow motion as a factor: 0 is the normal speed, as 1. */
static uint32_t slow_factor(const RetraceClock *clock) {
    return clock->slow > 1 ? clock->slow : 1;
}

/* The moment of retrace number count. It is worked out from the start each time, so that the part of a nanosecond that
 * a 60th of a second does not fill never adds up. */
static uint64_t due(const RetraceClock *clock) {
    return clock->start + clock->count * clock->counted_slow * NANOSECONDS_PER_SECOND / RETRACES_PER_SECOND;
}

uint64_t retrace_clock_next(RetraceClock *clock, uint64_t now) {
    const uint32_t slow = slow_factor(clock);

    if (!clock->running) {
        clock->running = 1;
        clock->start = now;
        clock->count = 0;
        clock->counted_slow = slow;
    } else if (slow != clock->counted_slow) {
        clock->start = due(clock); /* the last retrace's moment, at the old speed */
        clock->count = 0;
        clock->counted_slow = slow;
    }
    clock->count++;
    if (now > due(clock) + RETRACE_CLOCK_LATE_NS) {
        clock->start = now;
        clock->count = 0; /* this one is due now */
        clock->restarts++;
    }
    return due(clock);
}
