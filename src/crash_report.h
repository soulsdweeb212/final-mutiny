/* The crash report: what a program of the port prints when it crashes, or when port_fatal (src/port.c) stops it. It
 * goes to stderr and needs no window (src/crash_report.c says what is in it). final-mutiny and final-mutiny-match have
 * it with and without a window. The viewer and hello have LibUltraShip's crash handler for that (StartLibUltraShip,
 * src/context.h), which shows a message box. C and C++. */
#ifndef FM_CRASH_REPORT_H
#define FM_CRASH_REPORT_H

#ifdef __cplusplus
extern "C" {
#endif

/* Switches the report on for the rest of the run: call it first in main. From then on a crash, or any abort(), prints
 * where the game was: the frame (port_set_frame, src/game.h), the retrace, the last resource loaded, and on Linux the
 * functions that were running. The program still ends as it would without the report, with the same signal or exit
 * code, and a debugger still stops at the fault itself.
 * In a build with the sanitizers (the asan preset) their own reports stay as they are, and the line that says where the
 * game was follows them. */
void crash_report_install(void);

/* Call it first in a new thread, so that the report also works when that thread has used up its stack. It does nothing
 * before crash_report_install, in a build with the sanitizers, and on Windows. */
void crash_report_thread(void);

/* src/overlay.c calls it after each load of an overlay: the overlays now in slots 1 and 2, which the report prints
 * once an overlay has been loaded (port_loaded_overlay's numbers). It keeps two numbers, so that the report needs
 * nothing of the loader. */
void crash_report_note_slots(int slot1, int slot2);

/* For a watchdog, which runs on a thread of its own: says that the game has drawn no frame for that many seconds and
 * where it was, on Linux with the functions that every other thread is running, and ends the program with exit code 1.
 * The threads that only wait for their turn are in turn_await (src/game_sdk.c); the one that is not has hung. In a
 * debugger, set a breakpoint on this function to look at the hang itself. */
#ifdef __cplusplus
[[noreturn]]
#else
_Noreturn
#endif
void crash_report_hang(unsigned seconds);

#ifdef __cplusplus
}
#endif

#endif
