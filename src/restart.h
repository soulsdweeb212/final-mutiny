/* Reset (F1's Reset, Ctrl+R, the console's "reset"): the program starts again with its own command line, as switching
 * the console off and on starts the game again from its boot. The game cannot be started over inside the program: its
 * main loop never returns, and its variables, filled from the ROM, have changed since. C and C++.
 * Adapted from Turnbuckle Dive's src/dev/inspector.cpp (MIT, Copyright (c) 2026 soulsdweeb212). */
#ifndef FM_RESTART_H
#define FM_RESTART_H

#ifdef __cplusplus
extern "C" {
#endif

/* How many Resets led to this start: the environment variable through which a start tells the next one. */
#define RESTART_COUNT_VARIABLE "FM_RESET_COUNT"

/* First thing in main: keeps the command line for restart_program, and reads the count. The variable is then taken out
 * of the environment, so that no other program this one starts sees it. */
void restart_remember_command(int argc, char **argv);

/* How many Resets led to this start; 0 for a start that the player made. */
unsigned restart_count(void);

/* Asks for a Reset. The caller then ends the run as Quit does, and main calls restart_program at its end. */
void restart_ask(void);
int restart_asked(void);

/* Last thing in main, once every file is closed: starts the program again. On Linux the new start takes this one's
 * place, and the function does not return. On Windows it waits for the new start to end. Returns main's exit code: on
 * Windows the new start's, or 1 after printing why if it could not be started. result is this start's own. */
int restart_program(int result);

/* For the tests' controls: restart_program then starts nothing and returns result. */
void restart_plant_fault(void);

#ifdef __cplusplus
}
#endif

#endif
