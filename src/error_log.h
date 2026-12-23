/* The error log: one plain text file where a developer run writes what went wrong or was skipped, as it happens, each
 * line with the frame the game was making (src/error_log.c). The developer boot opens it (--error-log FILE). What goes
 * in:
 * - each overlay load (src/overlay.c);
 * - each call of a stand-in, a function the program does not have yet, with its name (src/stand_ins_boot.c);
 * - each port_fatal message (src/port.c);
 * - each resource the game loads that res_convert has no kind for (src/port.c);
 * - a crash: the signal, the frame, the overlays in the slots and the functions that were running
 *   (src/crash_report.c writes the same text here as to stderr).
 * Every line is written to the file at once (no buffer), so the file is whole up to the moment the program ended.
 * While no log is open, every function here does nothing. C and C++. It includes nothing of the port, so that game
 * code (src/stand_ins_boot.c, compiled with the decompilation's headers) can include it too. */
#ifndef FM_ERROR_LOG_H
#define FM_ERROR_LOG_H

#if defined(__GNUC__)
#define FM_ERROR_LOG_FORMAT __attribute__((format(printf, 1, 2)))
#else
#define FM_ERROR_LOG_FORMAT
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* Opens the log at path, emptying an older error log there. Returns 0 if it cannot (log_file_error() says why). */
int error_log_open(const char *path);

/* Closes the log; nothing is written after this. */
void error_log_close(void);

/* Writes one line: "frame N: " and the text. */
void error_log_write(const char *format, ...) FM_ERROR_LOG_FORMAT;

/* The log's file descriptor, for the crash handler, which may only call write(); -1 while no log is open. */
int error_log_fd(void);

#ifdef __cplusplus
}
#endif

#endif
