/* console_log: the console log's ways of copying the output into its file (src/console_log.h), without a ROM or a
 * window, so CI checks them on Linux and Windows alike. Each mode runs with fd 1 and 2 on a pipe of the test's, which
 * stands for the terminal, the console or ctest's pipe, and the test then reads the file and the pipe:
 * - Linux, the tee: the lines in the file and in the pipe;
 * - Windows, the redirect (a program with no console): the lines in the file;
 * - Windows, the console tee: the lines in the file and in the pipe;
 * - both, file only (a pipe or a file on Windows): the lines in the pipe, only the header in the file.
 * Before each open the test prints two lines with console_log_print_line, as the player's launch prints its version and
 * folder: they are in the pipe once, and in each copying mode in the file once, right after the header.
 * And a second run keeps the first run's log as final-mutiny-previous.log beside the new one; after 12 runs the last
 * ten runs' logs are there, each under its number; on Windows, a program with no output at all leaves no handle to
 * the log open when it closes it, so that a Reset's new start can open it; while another copy of the game writes the
 * log, the open refuses it and leaves both logs as they are; and a crash report, which writes straight to the files
 * and the console (console_log_write_crash_report), comes after every line printed before it (on Windows the copying
 * thread may still hold some of them). Then a console that holds its writers back, a pipe that nobody reads until the
 * test lets it go (a selection in a Windows console window, Ctrl+S in a terminal): the report still reaches the
 * console log and the error log while it holds, after every line printed before it, and the console gets it once let
 * go. On Windows the copying thread is then held by the console, with lines still in its pipe.
 * Usage: test_console_log FOLDER [no-copy|console-first|one-previous|log-held]. The control no-copy opens each
 * copying mode as file only: the check that the file has the lines must fail (it leaves the held console out, where
 * its own printing would wait). The control console-first plants the old fault (console_log_plant_crash_fault): the
 * held console must keep the report out of the files. The control one-previous keeps one older log
 * (console_log_set_history): the history's check must fail. The control log-held, on Windows, keeps a handle to the
 * log open: the open after the close must fail. */
#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L /* fileno, pipe, dup, nanosleep */
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "console_log.h"
#include "log_file.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <direct.h>
#include <fcntl.h>
#include <io.h>
#include <process.h>
#include <share.h>
#define dup _dup
#define dup2 _dup2
#define close _close
#define read _read
#define write _write
#define fileno _fileno
#define FILE_LINE_END "\r\n" /* the log's own line end on Windows (src/console_log.c) */
#else
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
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
#define HELD_LINES 50          /* fewer than the console tee's pipe holds, so that printing them never waits */
#define HELD_PIPE_BYTES 4096   /* the held console's pipe */
#define HELD_FILLER_BYTES 65536 /* more than the held console's pipe holds, so that it is full */
#define HELD_WAIT_MS 5000      /* how long the test waits for the report in the files; the copier's stop takes 1 s */
#define HELD_STEP_MS 50
#define HELD_SETTLE_MS 200     /* time enough for a copier that is not held to copy the lines */
#define HELD_CONSOLE_BYTES (HELD_FILLER_BYTES + 2 * TEXT_BYTES)
#define HISTORY_FILES 10 /* the logs that src/console_log.c keeps, the newest one's included */
#define HISTORY_RUNS 12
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
static int g_log_held;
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

static void write_crash_report(int error_log_fd) {
    const char *report = CRASH_REPORT "\n";

    console_log_write_crash_report(report, strlen(report), error_log_fd);
}

/* As src/crash_report.c does it, with no error log. */
static void print_lines_then_crash_report(void) {
    int line;

    for (line = 0; line < CRASH_LINES; line++) {
        printf(CRASH_LINE "\n", line);
    }
    write_crash_report(-1);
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

/* The name of the log of the run that is so many runs old; 0 is the newest. */
static void history_name(int age, char *name, size_t size) {
    if (age == 0) {
        snprintf(name, size, "final-mutiny.log");
    } else if (age == 1) {
        snprintf(name, size, "final-mutiny-previous.log");
    } else {
        snprintf(name, size, "final-mutiny-previous-%d.log", age);
    }
}

static int file_exists(const char *path) {
    FILE *file = fopen(path, "rb");

    if (file == NULL) {
        return 0;
    }
    fclose(file);
    return 1;
}

/* 12 runs in one folder: each of the last ten runs' logs under its number, and no older one. */
static void check_history(const char *folder, ConsoleLogMode mode) {
    static Captured captured;
    static char text[TEXT_BYTES];
    char path[PATH_BYTES];
    char name[64];
    char wanted_line[64];
    char what[256];
    int newest_run;
    int age;
    int run;

    for (age = 0; age <= HISTORY_RUNS; age++) {
        history_name(age, name, sizeof(name));
        snprintf(path, sizeof(path), "%s/history/%s", folder, name);
        remove(path);
    }
    snprintf(path, sizeof(path), "%s/history/final-mutiny.log", folder);
    for (run = 0; run < HISTORY_RUNS; run++) {
        run_mode(path, mode, print_two_lines, &captured);
    }
    newest_run = g_runs;
    for (age = 0; age <= HISTORY_RUNS; age++) {
        history_name(age, name, sizeof(name));
        snprintf(path, sizeof(path), "%s/history/%s", folder, name);
        if (age < HISTORY_FILES) {
            snprintf(wanted_line, sizeof(wanted_line), "console_log: run %d" FILE_LINE_END, newest_run - age);
            read_file(path, text, sizeof(text));
            snprintf(what, sizeof(what), "history: %s is the log of %d runs before", name, age);
            check(what, strstr(text, wanted_line) != NULL && count_of(text, "console_log: run ") == 1);
        } else {
            snprintf(what, sizeof(what), "history: there is no %s", name);
            check(what, !file_exists(path));
        }
    }
}

/* ---- Windows: a program with no output at all ---- */

#ifdef _WIN32
#define NO_CONSOLE_ARGUMENT "--no-console"
#define CHILD_LOG_NOT_OPENED 2
#define CHILD_LOG_HELD 3
#define CHILD_WAIT_MS 30000

/* In a process of its own, started with no console and no output. What it finds is its exit code. */
static int run_without_console(const char *path, int log_held) {
    FILE *again;

    if (!console_log_open(path, VERSION)) {
        return CHILD_LOG_NOT_OPENED;
    }
    print_two_lines();
    if (log_held) {
        _dup(_fileno(stdout));
    }
    console_log_close();
    printf("console_log: printed after the close\n");
    fflush(stdout);
    again = _fsopen(path, "a+b", _SH_DENYWR); /* as the next start opens it (src/log_file.c) */
    if (again == NULL) {
        return CHILD_LOG_HELD;
    }
    fclose(again);
    return 0;
}

static void check_no_console(const char *folder) {
    static char text[TEXT_BYTES];
    char program[PATH_BYTES];
    char path[PATH_BYTES];
    char command[2 * PATH_BYTES + 64];
    STARTUPINFOA startup = { 0 };
    PROCESS_INFORMATION child = { 0 };
    DWORD exit_code = 1;

    snprintf(path, sizeof(path), "%s/no_console/final-mutiny.log", folder);
    GetModuleFileNameA(NULL, program, sizeof(program));
    snprintf(command, sizeof(command), "\"%s\" \"%s\" %s%s", program, path, NO_CONSOLE_ARGUMENT,
             g_log_held ? " log-held" : "");
    startup.cb = sizeof(startup);
    if (!CreateProcessA(program, command, NULL, NULL, FALSE, DETACHED_PROCESS, NULL, NULL, &startup, &child)) {
        check("no console: the program starts", 0);
        return;
    }
    WaitForSingleObject(child.hProcess, CHILD_WAIT_MS);
    GetExitCodeProcess(child.hProcess, &exit_code);
    CloseHandle(child.hThread);
    CloseHandle(child.hProcess);
    read_file(path, text, sizeof(text));
    check("no console: the log opens", exit_code != CHILD_LOG_NOT_OPENED);
    check("no console: the file has the printed lines", has_both_lines(text));
    check("no console: nothing printed after the close is in the file", strstr(text, "after the close") == NULL);
    check("no console: once closed, the log can be opened again", exit_code == 0);
}
#endif

/* Every one of the lines printed before the report is in text, in order, and the report comes after the last of
 * them. */
static int has_lines_then_report(const char *text, int lines) {
    const char *at = text;
    int line;

    for (line = 0; line < lines; line++) {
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
    check("crash: the file has the printed lines, and the report after them",
          has_lines_then_report(captured.file, CRASH_LINES));
    check("crash: the pipe has the printed lines, and the report after them",
          has_lines_then_report(captured.pipe, CRASH_LINES));
}

/* ---- The held console ---- */

static void sleep_ms(int ms) {
#ifdef _WIN32
    Sleep((DWORD)ms);
#else
    struct timespec wait;

    wait.tv_sec = ms / 1000;
    wait.tv_nsec = (long)(ms % 1000) * 1000000L;
    nanosleep(&wait, NULL);
#endif
}

/* Waits until the file has wanted, at most HELD_WAIT_MS. */
static int file_gets(const char *path, const char *wanted, char *text, size_t size) {
    int waited_ms = 0;

    for (;;) {
        read_file(path, text, size);
        if (strstr(text, wanted) != NULL) {
            return 1;
        }
        if (waited_ms >= HELD_WAIT_MS) {
            return 0;
        }
        sleep_ms(HELD_STEP_MS);
        waited_ms += HELD_STEP_MS;
    }
}

/* The report comes after the last printed line that text has, and text has the last line printed. */
static int has_report_after_lines(const char *text, int lines) {
    char last[64];
    const char *report = strstr(text, CRASH_REPORT);
    const char *last_at;

    snprintf(last, sizeof(last), CRASH_LINE, lines - 1);
    last_at = strstr(text, last);
    return report != NULL && last_at != NULL && last_at < report && strstr(report, "console_log: line") == NULL;
}

typedef struct HeldConsole {
    int ends[2];
    int error_log_fd;
    char console[HELD_CONSOLE_BYTES]; /* what the console got once let go */
} HeldConsole;

static HeldConsole g_held;

#ifdef _WIN32
typedef HANDLE Thread;

static unsigned __stdcall run_crash_report(void *unused) {
    (void)unused;
    write_crash_report(g_held.error_log_fd);
    return 0;
}

static unsigned __stdcall read_held_console(void *unused) {
    (void)unused;
    read_pipe(g_held.ends[0], g_held.console, sizeof(g_held.console));
    return 0;
}

/* A write bigger than the pipe holds, which waits until someone reads it: every write after it waits too. */
static unsigned __stdcall fill_held_console(void *unused) {
    static char filler[HELD_FILLER_BYTES];
    const HANDLE console = (HANDLE)_get_osfhandle(g_held.ends[1]);
    DWORD written = 0;

    (void)unused;
    memset(filler, '.', sizeof(filler));
    WriteFile(console, filler, (DWORD)sizeof(filler), &written, NULL);
    return 0;
}

static Thread start_thread(unsigned(__stdcall *function)(void *)) {
    return (HANDLE)_beginthreadex(NULL, 0, function, NULL, 0, NULL);
}

static void join_thread(Thread thread) {
    if (thread != NULL) {
        WaitForSingleObject(thread, INFINITE);
        CloseHandle(thread);
    }
}

static int make_held_pipe(int ends[2]) {
    return _pipe(ends, HELD_PIPE_BYTES, _O_BINARY);
}

/* The console holds from the start: the copier is held writing the first line, which is in the file by then. */
static Thread hold_console(void) {
    const Thread filler = start_thread(fill_held_console);
    const HANDLE pipe_read = (HANDLE)_get_osfhandle(g_held.ends[0]);
    DWORD available = 0;
    int waited_ms = 0;

    while (waited_ms < HELD_WAIT_MS && PeekNamedPipe(pipe_read, NULL, 0, NULL, &available, NULL) && available == 0) {
        sleep_ms(HELD_STEP_MS);
        waited_ms += HELD_STEP_MS;
    }
    return filler;
}

/* Waits until the copier has written something of the first line to the file, at most HELD_WAIT_MS: the C library
 * may write an unbuffered stream's first character on its own. */
static void wait_for_first_piece(const char *path) {
    static char text[TEXT_BYTES];
    int waited_ms = 0;

    for (;;) {
        const char *header_end;

        read_file(path, text, sizeof(text));
        header_end = strstr(text, FILE_LINE_END);
        if (header_end != NULL && header_end[strlen(FILE_LINE_END)] != '\0') {
            return;
        }
        if (waited_ms >= HELD_WAIT_MS) {
            return;
        }
        sleep_ms(HELD_STEP_MS);
        waited_ms += HELD_STEP_MS;
    }
}

/* Prints the lines while the console holds: the copier writes the first piece to the file and is then held writing it
 * to the console, so the rest stays in its pipe. Whether it did. */
static int print_lines_while_held(const char *path) {
    static char text[TEXT_BYTES];
    char last[64];
    int line;

    snprintf(last, sizeof(last), CRASH_LINE, HELD_LINES - 1);
    printf(CRASH_LINE "\n", 0);
    wait_for_first_piece(path);
    for (line = 1; line < HELD_LINES; line++) {
        printf(CRASH_LINE "\n", line);
    }
    sleep_ms(HELD_SETTLE_MS);
    read_file(path, text, sizeof(text));
    return strstr(text, last) == NULL;
}
#else
typedef pthread_t *Thread;

static pthread_t g_threads[3];
static int g_thread_count;

static void *run_crash_report(void *unused) {
    (void)unused;
    write_crash_report(g_held.error_log_fd);
    return NULL;
}

static void *read_held_console(void *unused) {
    (void)unused;
    read_pipe(g_held.ends[0], g_held.console, sizeof(g_held.console));
    return NULL;
}

static Thread start_thread(void *(*function)(void *)) {
    pthread_t *thread = &g_threads[g_thread_count];

    if (g_thread_count >= 3 || pthread_create(thread, NULL, function, NULL) != 0) {
        return NULL;
    }
    g_thread_count++;
    return thread;
}

static void join_thread(Thread thread) {
    if (thread != NULL) {
        pthread_join(*thread, NULL);
    }
}

static int make_held_pipe(int ends[2]) {
    return pipe(ends);
}

/* The pipe filled to the last byte, without waiting, so that the next write to it waits. Whether it is full. */
static int hold_console(void) {
    static char filler[HELD_PIPE_BYTES];
    const int flags = fcntl(g_held.ends[1], F_GETFL);
    int full;

    memset(filler, '.', sizeof(filler));
    fcntl(g_held.ends[1], F_SETFL, flags | O_NONBLOCK);
    while (write(g_held.ends[1], filler, sizeof(filler)) > 0) {
    }
    while (write(g_held.ends[1], filler, 1) > 0) {
    }
    full = errno == EAGAIN;
    fcntl(g_held.ends[1], F_SETFL, flags);
    return full;
}

/* The tee writes each line to the terminal itself, so the lines come first, and then the hold. Whether it holds. */
static int print_lines_while_held(const char *path) {
    int line;

    (void)path;
    for (line = 0; line < HELD_LINES; line++) {
        printf(CRASH_LINE "\n", line);
    }
    return hold_console();
}
#endif

/* A crash while the console holds its writers back: the report reaches the console log and the error log while it
 * holds, after every line printed before it; the console gets it once let go. On Windows the console holds from the
 * start, on Linux from after the lines. */
static void check_crash_report_held(const char *folder, ConsoleLogMode mode) {
    static char file_while_held[TEXT_BYTES];
    static char errors_while_held[TEXT_BYTES];
    char path[PATH_BYTES];
    char errors_path[PATH_BYTES];
    FILE *errors;
    int saved_stdout_fd;
    int saved_stderr_fd;
    int opened;
    int held = 0;
    int report_in_file = 0;
    Thread filler = NULL;
    Thread crash = NULL;
    Thread reader;
#ifdef _WIN32
    const HANDLE saved_stdout_handle = GetStdHandle(STD_OUTPUT_HANDLE);
    const HANDLE saved_stderr_handle = GetStdHandle(STD_ERROR_HANDLE);
#endif

    snprintf(path, sizeof(path), "%s/held/final-mutiny.log", folder);
    snprintf(errors_path, sizeof(errors_path), "%s/held/final-mutiny-errors.log", folder);
    remove(path);
    remove(errors_path);
    fflush(stdout);
    fflush(stderr);
    if (make_held_pipe(g_held.ends) != 0) {
        check("crash, held console: a pipe for the test", 0);
        return;
    }
    saved_stdout_fd = dup(1);
    saved_stderr_fd = dup(2);
    dup2(g_held.ends[1], 1);
    dup2(g_held.ends[1], 2);
#ifdef _WIN32
    SetStdHandle(STD_OUTPUT_HANDLE, (HANDLE)_get_osfhandle(1));
    SetStdHandle(STD_ERROR_HANDLE, (HANDLE)_get_osfhandle(2));
    filler = hold_console();
#endif

    opened = console_log_open_mode(path, VERSION, mode);
    errors = fopen(errors_path, "wb");
    g_held.error_log_fd = errors != NULL ? fileno(errors) : -1;
    if (opened) {
        held = print_lines_while_held(path);
        crash = start_thread(run_crash_report);
        report_in_file = file_gets(path, CRASH_REPORT, file_while_held, sizeof(file_while_held));
        read_file(errors_path, errors_while_held, sizeof(errors_while_held));
    }

    /* The console let go: everything waiting for it goes on, and the pipe ends once every writer has closed it. */
    reader = start_thread(read_held_console);
    if (opened) {
        join_thread(crash);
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
    join_thread(filler);
    close(g_held.ends[1]);
    join_thread(reader);
    close(g_held.ends[0]);
    if (errors != NULL) {
        fclose(errors);
    }

    if (!opened) {
        printf("console_log_open_mode: %s\n", console_log_error());
    }
    check("crash, held console: the log opens", opened);
    check("crash, held console: the console holds its writers back when the report comes, with lines printed before",
          held);
    check("crash, held console: the file has the printed lines and the report while the console holds",
          report_in_file && has_lines_then_report(file_while_held, HELD_LINES));
    check("crash, held console: the error log has the report while the console holds",
          strstr(errors_while_held, CRASH_REPORT) != NULL);
    check("crash, held console: once let go, the console gets the report after the last line printed",
          has_report_after_lines(g_held.console, HELD_LINES));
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
    const char *control;
    int console_first;
    int one_previous;
    const Expected copied = {1, 1};
    const Expected file_only = {0, 1};

#ifdef _WIN32
    if (argc >= 3 && strcmp(argv[2], NO_CONSOLE_ARGUMENT) == 0) {
        return run_without_console(argv[1], argc == 4);
    }
#endif
    control = argc == 3 ? argv[2] : "";
    g_no_copy = strcmp(control, "no-copy") == 0;
    g_log_held = strcmp(control, "log-held") == 0;
    console_first = strcmp(control, "console-first") == 0;
    one_previous = strcmp(control, "one-previous") == 0;
    if (argc < 2 || argc > 3 || (argc == 3 && !g_no_copy && !g_log_held && !console_first && !one_previous)) {
        fprintf(stderr, "usage: test_console_log FOLDER [no-copy|console-first|one-previous|log-held]\n");
        return 2;
    }
    folder = argv[1];
    if (console_first) {
        console_log_plant_crash_fault();
    }
    if (one_previous) {
        console_log_set_history(2); /* this run's and the one before */
    }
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
    if (!g_no_copy) {
        check_history(folder, CONSOLE_LOG_REDIRECT);
    }
    check_no_console(folder);
    check_crash_report(folder, CONSOLE_LOG_CONSOLE_TEE);
    if (!g_no_copy) {
        check_crash_report_held(folder, CONSOLE_LOG_CONSOLE_TEE);
    }
#else
    check_mode(folder, "tee", CONSOLE_LOG_TEE, copied);
    check_previous(folder, CONSOLE_LOG_TEE);
    if (!g_no_copy) {
        check_history(folder, CONSOLE_LOG_TEE);
    }
    check_crash_report(folder, CONSOLE_LOG_TEE);
    if (!g_no_copy) {
        check_crash_report_held(folder, CONSOLE_LOG_TEE);
    }
#endif
    check_mode(folder, "file_only", CONSOLE_LOG_FILE_ONLY, file_only);
    check_busy(folder);
    if (g_failed) {
        return 1;
    }
    printf("PASS: the console log copies the output into its file in each mode, keeps it where it went, puts the "
           "lines printed before it opened after its header, keeps the last ten runs' logs, leaves the logs of "
           "another copy of the game alone, and puts a crash report after what was printed before it, in the files "
           "even while the console holds its writers back\n");
    return 0;
}
