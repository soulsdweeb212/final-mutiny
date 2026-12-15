/* The clock of the retraces (src/dev/retrace_clock.h). */
#include "dev/retrace_clock.h"

/* The moment of retrace number count. It is worked out from the start each time, so that the part of a nanosecond that
 * a 60th of a second does not fill never adds up. */
static uint64_t due(const RetraceClock *clock) {
    return clock->start + clock->count * 1000000000u / RETRACES_PER_SECOND;
}

uint64_t retrace_clock_next(RetraceClock *clock, uint64_t now) {
    if (!clock->running) {
        clock->running = 1;
        clock->start = now;
        clock->count = 0;
    }
    clock->count++;
    if (now > due(clock) + RETRACE_CLOCK_LATE_NS) {
        clock->start = now;
        clock->count = 0; /* this one is due now */
        clock->restarts++;
    }
    return due(clock);
}
