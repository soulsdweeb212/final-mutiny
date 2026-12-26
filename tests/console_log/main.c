/* console_log: the console log's ways of copying the output into its file (src/console_log.h), without a ROM or a
 * window, so CI checks them on Linux and Windows alike. Each mode runs with fd 1 and 2 on a pipe of the test's, which
 * stands for the terminal, the console or ctest's pipe, and the test then reads the file and the pipe:
 * - Linux, the tee: the lines in the file and in the pipe;
 * - Windows, the redirect (a program with no console): the lines in the file;
 * - Windows, the console tee: the lines in the file and in the pipe;
 * - both, file only (a pipe or a file on Windows): the lines in the pipe, only the header in the file.
 * Before each open the test prints two lines with console_log_print_line, as the player's launch prints its version and
 * folder: they are in the pipe once, and in each copying mode in the file once, right after the header.
 * And a second run keeps the first run's log as final-mutiny-previous.log beside the new one; while another copy of
 * the game writes the log, the open refuses it and leaves both logs as they are; and a crash report, which writes
 * straight to the file and the console, comes after every line printed before it (console_log_flush_for_crash: on
 * Windows the copying thread may still hold some of them).
 * Usage: test_console_log FOLDER [no-copy]. The control no-copy opens each copying mode as file only: the check that
 * the file has the lines must fail. */
#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L /* fileno, pipe, dup */
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "console_log.h"
#include "log_file.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <direct.h>
#include <fcntl.h>
#include <io.h>
#define dup _dup
#define dup2 _dup2
#define close _close
#define read _read
#define write _write
#define FILE_LINE_END "\r\n" /* the log's own line end on Windows (src/console_log.c) */
#else
#include <sys/stat.h>
#include <unistd.h>
#define FILE_LINE_END "\n"
#endif

#define VERSION "test"
#define HEADER "Final Mutiny log: version test, started "
#define STDOUT_LINE "console_log: a line on stdout"
#define STDERR_LINE "console_log: a line on stderr"
#define EARLY_STDOUT_LINE "console_log: printed before the log opens, on stdout"
#define EARLY_STDERR_LINE "console_log: printed before the log opens, on stderr"
#define PIPE_BYTES 65536
#define TEXT_BYTES 65536
#define PATH_BYTES 1024
#define CRASH_LINES 1000 /* more than the console tee's pipe holds, so that some are still in it at the report */
#define CRASH_LINE "console_log: line %04d"
#define CRASH_REPORT "console_log: the crash report"
#define OLDER_LOG "Final Mutiny log: version test, the run before\n"
#define HELD_LOG "Final Mutiny log: version test, another copy of the game\n"

typedef struct Captured {
    char file[TEXT_BYTES];
    char pipe[TEXT_BYTES];
} Captured;

typedef struct Expected {
    int lines_in_file;
    int lines_in_pipe;
} Expected;

static int g_failed;
static int g_no_copy;
static int g_runs;

static void check(const char *what, int ok) {
    printf("%s: %s\n", ok ? "ok" : "FAIL", what);
    if (!ok) {
        g_failed = 1;
    }
}

static void read_file(const char *path, char *text, size_t size) {
    FILE *file = fopen(path, "rb");
    size_t got = 0;

    if (file != NULL) {
        got = fread(text, 1, size - 1, file);
        fclose(file);
    }
    text[got] = '\0';
}

static void read_pipe(int fd, char *text, size_t size) {
    size_t got = 0;

    for (;;) {
        const int n = (int)read(fd, text + got, (unsigned)(size - 1 - got));

        if (n <= 0) {
            break;
        }
        got += (size_t)n;
    }
    text[got] = '\0';
}

static int make_pipe(int ends[2]) {
#ifdef _WIN32
    return _pipe(ends, PIPE_BYTES, _O_BINARY);
#else
    return pipe(ends);
#endif
}

/* What a run prints while its log is open. */
typedef void (*PrintLines)(void);

static void print_two_lines(void) {
    printf("console_log: run %d\n", g_runs);
    printf("%s\n", STDOUT_LINE);
    fprintf(stderr, "%s\n", STDERR_LINE);
}

static void write_to_fd(int fd, const char *text) {
    const size_t size = strlen(text);
    size_t done = 0;

    while (fd >= 0 && done < size) {
        const int written = (int)write(fd, text + done, (unsigned)(size - done));

        if (written <= 0) {
            return;
        }
        done += (size_t)written;
    }
}

/* As src/crash_report.c does it: the console log catches up, then the report goes straight to the real stderr and to
 * the file. */
static void print_lines_then_crash_report(void) {
    int line;

    for (line = 0; line < CRASH_LINES; line++) {
        printf(CRASH_LINE "\n", line);
    }
    console_log_flush_for_crash();
    write_to_fd(console_log_stderr_fd(), CRASH_REPORT "\n");
    write_to_fd(console_log_fd(), CRASH_REPORT "\n");
}

/* Runs one mode with fd 1 and 2 (and on Windows the standard handles) on a pipe; what reached the file and the pipe
 * goes into captured. */
static void run_mode(const char *path, ConsoleLogMode mode, PrintLines print_lines, Captured *captured) {
    int opened;
    int ends[2];
    int saved_stdout_fd;
    int saved_stderr_fd;
#ifdef _WIN32
    const HANDLE saved_stdout_handle = GetStdHandle(STD_OUTPUT_HANDLE);
    const HANDLE saved_stderr_handle = GetStdHandle(STD_ERROR_HANDLE);
#endif

    fflush(stdout);
    fflush(stderr);
    if (make_pipe(ends) != 0) {
        check("a pipe for the test", 0);
        return;
    }
    saved_stdout_fd = dup(1);
    saved_stderr_fd = dup(2);
    dup2(ends[1], 1);
    dup2(ends[1], 2);
    close(ends[1]);
#ifdef _WIN32
    SetStdHandle(STD_OUTPUT_HANDLE, (HANDLE)_get_osfhandle(1));
    SetStdHandle(STD_ERROR_HANDLE, (HANDLE)_get_osfhandle(2));
#endif

    g_runs++;
    console_log_print_line(stdout, EARLY_STDOUT_LINE);
    console_log_print_line(stderr, EARLY_STDERR_LINE);
    opened = console_log_open_mode(path, VERSION, mode);
    if (opened) {
        print_lines();
        console_log_close();
    }

    fflush(stdout);
    fflush(stderr);
    dup2(saved_stdout_fd, 1);
    dup2(saved_stderr_fd, 2);
    close(saved_stdout_fd);
    close(saved_stderr_fd);
#ifdef _WIN32
    SetStdHandle(STD_OUTPUT_HANDLE, saved_stdout_handle);
    SetStdHandle(STD_ERROR_HANDLE, saved_stderr_handle);
#endif
    if (!opened) {
        printf("console_log_open_mode: %s\n", console_log_error());
    }
    check("the log opens", opened);
    read_pipe(ends[0], captured->pipe, sizeof(captured->pipe));
    close(ends[0]);
    read_file(path, captured->file, sizeof(captured->file));
}

static int has_both_lines(const char *text) {
    return strstr(text, STDOUT_LINE) != NULL && strstr(text, STDERR_LINE) != NULL;
}

static int has_neither_line(const char *text) {
    return strstr(text, STDOUT_LINE) == NULL && strstr(text, STDERR_LINE) == NULL;
}

static int count_of(const char *text, const char *wanted) {
    const char *at = strstr(text, wanted);
    int count = 0;

    while (at != NULL) {
        count++;
        at = strstr(at + strlen(wanted), wanted);
    }
    return count;
}

/* The two lines printed before the open, as the second and third lines of the file, and nowhere else in it. */
static int has_early_lines_after_header(const char *text) {
    const char *early = EARLY_STDOUT_LINE FILE_LINE_END EARLY_STDERR_LINE FILE_LINE_END;
    const char *header_end = strstr(text, FILE_LINE_END);

    if (header_end == NULL) {
        return 0;
    }
    return strncmp(header_end + strlen(FILE_LINE_END), early, strlen(early)) == 0 &&
           count_of(text, EARLY_STDOUT_LINE) == 1 && count_of(text, EARLY_STDERR_LINE) == 1;
}

static int has_no_early_line(const char *text) {
    return count_of(text, EARLY_STDOUT_LINE) == 0 && count_of(text, EARLY_STDERR_LINE) == 0;
}

static void check_mode(const char *folder, const char *name, ConsoleLogMode mode, Expected expected) {
    static Captured captured;
    char path[PATH_BYTES];
    char what[256];
    const ConsoleLogMode opened = g_no_copy ? CONSOLE_LOG_FILE_ONLY : mode;

    snprintf(path, sizeof(path), "%s/%s/final-mutiny.log", folder, name);
    run_mode(path, opened, print_two_lines, &captured);
    snprintf(what, sizeof(what), "%s: the file starts with the header", name);
    check(what, strncmp(captured.file, HEADER, strlen(HEADER)) == 0);
    snprintf(what, sizeof(what), "%s: the file %s the printed lines", name,
             expected.lines_in_file ? "has" : "has not");
    check(what, expected.lines_in_file ? has_both_lines(captured.file) : has_neither_line(captured.file));
    snprintf(what, sizeof(what), "%s: the pipe %s the printed lines", name,
             expected.lines_in_pipe ? "has" : "has not");
    check(what, expected.lines_in_pipe ? has_both_lines(captured.pipe) : has_neither_line(captured.pipe));
    snprintf(what, sizeof(what), "%s: the header is in the file only", name);
    check(what, strstr(captured.pipe, "Final Mutiny log") == NULL);
    snprintf(what, sizeof(what), "%s: the file %s the lines printed before the open%s", name,
             expected.lines_in_file ? "has" : "has not", expected.lines_in_file ? ", right after the header" : "");
    check(what,
          expected.lines_in_file ? has_early_lines_after_header(captured.file) : has_no_early_line(captured.file));
    snprintf(what, sizeof(what), "%s: the pipe has the lines printed before the open, once", name);
    check(what, count_of(captured.pipe, EARLY_STDOUT_LINE) == 1 && count_of(captured.pipe, EARLY_STDERR_LINE) == 1);
}

/* A second run in the same folder: the first run's log is kept as final-mutiny-previous.log, and the new one starts
 * again. */
static void check_previous(const char *folder, ConsoleLogMode mode) {
    static Captured first;
    static Captured second;
    char path[PATH_BYTES];
    char previous_path[PATH_BYTES];
    char previous[TEXT_BYTES];
    char first_run[64];
    char second_run[64];
    const ConsoleLogMode opened = g_no_copy ? CONSOLE_LOG_FILE_ONLY : mode;

    snprintf(path, sizeof(path), "%s/previous/final-mutiny.log", folder);
    snprintf(previous_path, sizeof(previous_path), "%s/previous/final-mutiny-previous.log", folder);
    remove(path);
    remove(previous_path);
    run_mode(path, opened, print_two_lines, &first);
    snprintf(first_run, sizeof(first_run), "console_log: run %d", g_runs);
    run_mode(path, opened, print_two_lines, &second);
    snprintf(second_run, sizeof(second_run), "console_log: run %d", g_runs);
    read_file(previous_path, previous, sizeof(previous));
    check("previous: the last run's log is kept as final-mutiny-previous.log",
          strstr(previous, first_run) != NULL && strstr(previous, second_run) == NULL);
    check("previous: the new log starts again, with one header",
          strncmp(second.file, HEADER, strlen(HEADER)) == 0 && strstr(second.file + 1, "Final Mutiny log") == NULL &&
              strstr(second.file, second_run) != NULL && strstr(second.file, first_run) == NULL);
}

/* Every line printed before the report is in text, in order, and the report comes after the last of them. */
static int has_lines_then_report(const char *text) {
    const char *at = text;
    int line;

    for (line = 0; line < CRASH_LINES; line++) {
        char wanted[64];

        snprintf(wanted, sizeof(wanted), CRASH_LINE, line);
        at = strstr(at, wanted);
        if (at == NULL) {
            return 0;
        }
        at += strlen(wanted);
    }
    return strstr(at, CRASH_REPORT) != NULL;
}

/* A crash report in a copying mode: in the file and in the pipe, after every line printed before it. */
static void check_crash_report(const char *folder, ConsoleLogMode mode) {
    static Captured captured;
    char path[PATH_BYTES];
    const ConsoleLogMode opened = g_no_copy ? CONSOLE_LOG_FILE_ONLY : mode;

    snprintf(path, sizeof(path), "%s/crash/final-mutiny.log", folder);
    remove(path);
    run_mode(path, opened, print_lines_then_crash_report, &captured);
    check("crash: the file has the printed lines, and the report after them", has_lines_then_report(captured.file));
    check("crash: the pipe has the printed lines, and the report after them", has_lines_then_report(captured.pipe));
}

static void write_text(const char *path, const char *text) {
    FILE *file = fopen(path, "wb");

    if (file != NULL) {
        fputs(text, file);
        fclose(file);
    }
}

/* Another copy of the game writing the log, which holds it as the log does (log_file_open: a lock on Linux, no other
 * writer on Windows): the open refuses it, and moves neither the log nor the previous one. */
static void check_busy(const char *folder) {
    char busy_folder[PATH_BYTES];
    char path[PATH_BYTES];
    char previous_path[PATH_BYTES];
    static char log[TEXT_BYTES];
    static char previous[TEXT_BYTES];
    FILE *other_copy;
    int opened = 0;

    snprintf(busy_folder, sizeof(busy_folder), "%s/busy", folder);
    snprintf(path, sizeof(path), "%s/busy/final-mutiny.log", folder);
    snprintf(previous_path, sizeof(previous_path), "%s/busy/final-mutiny-previous.log", folder);
#ifdef _WIN32
    _mkdir(busy_folder);
#else
    mkdir(busy_folder, 0777);
#endif
    remove(path);
    write_text(previous_path, OLDER_LOG);
    other_copy = log_file_open(path, "Final Mutiny log%n");
    if (other_copy == NULL) {
        check("busy: the other copy opens its log", 0);
        return;
    }
    fputs(HELD_LOG, other_copy);
    fflush(other_copy);
    opened = console_log_open_mode(path, VERSION, CONSOLE_LOG_FILE_ONLY);
    if (opened) {
        console_log_close();
    } else {
        printf("console_log_open_mode: %s\n", console_log_error());
    }
    fclose(other_copy);
    read_file(path, log, sizeof(log));
    read_file(previous_path, previous, sizeof(previous));
    check("busy: a log that another copy of the game writes is not opened", !opened);
    check("busy: the log and the previous one stay as they are",
          strcmp(log, HELD_LOG) == 0 && strcmp(previous, OLDER_LOG) == 0);
}

int main(int argc, char **argv) {
    const char *folder;
    const Expected copied = {1, 1};
    const Expected file_only = {0, 1};

    if (argc < 2 || argc > 3 || (argc == 3 && strcmp(argv[2], "no-copy") != 0)) {
        fprintf(stderr, "usage: test_console_log FOLDER [no-copy]\n");
        return 2;
    }
    folder = argv[1];
    g_no_copy = argc == 3;
#ifdef _WIN32
    _mkdir(folder);
#else
    mkdir(folder, 0777);
#endif
#ifdef _WIN32
    const Expected redirected = {1, 0};

    check_mode(folder, "redirect", CONSOLE_LOG_REDIRECT, redirected);
    check_mode(folder, "console_tee", CONSOLE_LOG_CONSOLE_TEE, copied);
    check_previous(folder, CONSOLE_LOG_REDIRECT);
    check_crash_report(folder, CONSOLE_LOG_CONSOLE_TEE);
#else
    check_mode(folder, "tee", CONSOLE_LOG_TEE, copied);
    check_previous(folder, CONSOLE_LOG_TEE);
    check_crash_report(folder, CONSOLE_LOG_TEE);
#endif
    check_mode(folder, "file_only", CONSOLE_LOG_FILE_ONLY, file_only);
    check_busy(folder);
    if (g_failed) {
        return 1;
    }
    printf("PASS: the console log copies the output into its file in each mode, keeps it where it went, puts the "
           "lines printed before it opened after its header, keeps the last run's log, leaves the logs of another copy "
           "of the game alone, and puts a crash report after what was printed before it\n");
    return 0;
}
