/* The clock of the retraces for a program that shows the game (src/game_sdk.h): the N64 has 60 a second, and the game
 * measures its time by them, so a match runs at the N64's speed when each one comes at its moment, whatever the
 * monitor's refresh rate is. This file only works the moments out; the caller reads the time and waits
 * (src/dev/match_window.cpp), so a test can give it any time. C and C++. */
#ifndef FM_RETRACE_CLOCK_H
#define FM_RETRACE_CLOCK_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define RETRACES_PER_SECOND 60u

/* How far behind the clock a retrace may come, in nanoseconds, and still be made up for: 100 milliseconds, six
 * retraces. A frame that takes a little too long, because the system was busy or the graphics driver compiled a shader,
 * then leaves no trace in the speed. After anything longer, such as a window that was held, a laptop that slept or a
 * stop in a debugger, the clock starts again from that moment, so the game never runs fast for more than three of its
 * frames. */
#define RETRACE_CLOCK_LATE_NS 100000000u

/* All zeros: a clock that has not started. */
typedef struct {
    uint64_t start;    /* the moment that the retraces are counted from */
    uint64_t count;    /* how many have come since then */
    int running;
    uint32_t restarts; /* how often it started again because the game was too far behind */
    /* The slow motion, which the caller sets (the Match Inspector, src/dev/match_inspector.h): each retrace takes this
     * many times as long. 0 and 1 are the normal speed. */
    uint32_t slow;
    uint32_t counted_slow; /* the slow motion that count was counted at */
} RetraceClock;

/* Takes the next retrace. now is the time in nanoseconds, from any moment on, and never goes back. Returns the moment
 * the retrace is due: the caller waits until then, and not at all when it has passed. The first one is due a 60th of a
 * second after the call (times clock->slow). When clock->slow has changed, the counting starts again from the moment
 * the last retrace was due, without counting it as a restart. */
uint64_t retrace_clock_next(RetraceClock *clock, uint64_t now);

#ifdef __cplusplus
}
#endif

#endif
