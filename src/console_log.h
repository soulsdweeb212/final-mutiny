/* The console log: in the player's windowed launch, what the program prints (its own lines, the overlay notes and
 * LibUltraShip's lines) also goes into logs/final-mutiny.log, while the terminal or the console window still shows it
 * and a pipe that a test reads still gets it (src/console_log.c). C and C++. */
#ifndef FM_CONSOLE_LOG_H
#define FM_CONSOLE_LOG_H

#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

/* How the printed lines reach the file. */
typedef enum ConsoleLogMode {
    CONSOLE_LOG_FOR_THIS_OUTPUT, /* console_log_open's choice, from the system and where the output goes now */
    CONSOLE_LOG_TEE,             /* Linux: stdout and stderr write to where they went and to the file */
    CONSOLE_LOG_REDIRECT,        /* Windows with no output (started without a console of its own): only the file */
    CONSOLE_LOG_CONSOLE_TEE,     /* Windows with a console (the window a double-click opens, a terminal, Visual
                                  * Studio): a pipe and a thread copy to it and to the file */
    CONSOLE_LOG_FILE_ONLY        /* a Windows pipe or file (the tests): the output stays as it is; only the header and a
                                  * crash report reach the file */
} ConsoleLogMode;

/* Opens the log at path for this run: the last run's log becomes FOLDER/final-mutiny-previous.log beside it (path's
 * name with "-previous" before ".log"), the folder is made, and the file starts with a header line naming the version.
 * The lines console_log_print_line kept come right after the header, unless the mode is file only. Then the program's
 * output is copied there as the mode for this output says. Returns 1 when the file is open, else 0, with the reason in
 * console_log_error(); the program goes on without the file then. */
int console_log_open(const char *path, const char *version);

/* The same with a mode given, for tests/console_log. */
int console_log_open_mode(const char *path, const char *version, ConsoleLogMode mode);

/* Prints line and a line end to stream (stdout or stderr), as printf("%s\n") does. While no log is open, the line is
 * also kept for the next console_log_open, which writes it into the file after the header: the player's launch prints
 * the version, the folder and a note on the folder before it can open the log in that folder. Lines that no longer fit
 * in the room kept for them (KEPT_BYTES in src/console_log.c) reach the console only. */
void console_log_print_line(FILE *stream, const char *line);

/* Why the last open failed. */
const char *console_log_error(void);

/* 1 once console_log_open has been called, even if the file could not be opened: LibUltraShip's logger then writes to
 * the standard output only, and never opens the file itself (src/context.cpp, GameLogger). */
int console_log_started(void);

/* For the crash report, which may only call write(): the log's file descriptor, or -1 while none is open. */
int console_log_fd(void);

/* For the crash report, before it writes. With the Windows console tee the copying thread stops between two pieces, and
 * what is still in the pipe goes to the file and the console here, so the lines printed before the crash come before
 * the report and are not lost when the system ends the program (abort() ends it at once, with no thread let finish).
 * It waits at most a second for the thread. The other modes write each line to the file as it is printed. */
void console_log_flush_for_crash(void);

/* For the crash report: the file descriptor of the real stderr. 2, but the console's own while the Windows console tee
 * has 2 in its pipe, and -1 with the Windows redirect, where there is no stderr but the file. */
int console_log_stderr_fd(void);

/* Writes what is still waiting, gives stdout and stderr back and closes the file. Also called at exit. */
void console_log_close(void);

#ifdef __cplusplus
}
#endif

#endif
