/* The console log (src/console_log.h). One program writes the file, so LibUltraShip's lines reach it through the
 * standard output rather than through a file of LibUltraShip's own: on Windows two writers on one file fail (log_file.c
 * opens it deny-write). */
#ifndef _WIN32
#define _GNU_SOURCE /* fopencookie, fileno, flock */
#endif
#include "console_log.h"

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "log_file.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <direct.h>
#include <fcntl.h>
#include <io.h>
#include <process.h>
#include <share.h>
#else
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#define HEADER_PATTERN "Final Mutiny log%n"
#define LOG_ENDING ".log"
#define PREVIOUS_ENDING "-previous"
#define LOG_HISTORY 10 /* the starts whose logs are kept, this one's included; LibUltraShip keeps as many files */
#define PATH_BYTES 1024
#define REASON_BYTES 512
#define KEPT_BYTES 8192 /* the lines printed before the log opens: a few, with a path or two in each */
/* tests/first_launch's control: the file gets its header and nothing printed, as before the console log. */
#define FILE_ONLY_VARIABLE "FM_CONSOLE_LOG_FILE_ONLY"
#ifdef _WIN32
#define LINE_END "\r\n" /* what the CRT's text mode and spdlog write on Windows */
#define PIPE_CHUNK_BYTES 4096
#define COPIER_WAIT_MS 2000
#define CRASH_WAIT_MS 1000 /* how long a crash report waits for the copier to stop */
#define CRASH_TRY_MS 10
#define CRASH_KEPT_BYTES 65536 /* what a crash report takes out of the pipe, kept for the console */
#else
#define LINE_END "\n"
#endif

typedef struct ConsoleLog {
    int history; /* LOG_HISTORY, or a test's */
    int started;
    int at_exit_set;
    ConsoleLogMode mode;
    FILE *file;
    int fd;
    char reason[REASON_BYTES];
    char kept[KEPT_BYTES]; /* console_log_print_line's lines, each with its LINE_END, until a log opens */
    size_t kept_size;
#ifdef _WIN32
    int saved_stdout_fd;
    int saved_stderr_fd;
    HANDLE saved_stdout_handle;
    HANDLE saved_stderr_handle;
    HANDLE console;
    HANDLE pipe_read;
    int pipe_write_fd;
    HANDLE copier;
    unsigned copier_id;
    volatile LONG copier_stopping;      /* set by a crash report */
    volatile LONG copier_stopped;       /* set by the copier as it ends: it writes nothing more */
    volatile LONG copier_writing;       /* set by the copier while it copies a piece it has read: it is not reading */
    char crash_piece[PIPE_CHUNK_BYTES]; /* not on the stack, which a crash may have used up */
    char crash_kept[CRASH_KEPT_BYTES];  /* the pipe's last lines, for the console once the report is in the files */
    size_t crash_kept_size;
#else
    FILE *saved_stdout;
    FILE *saved_stderr;
#endif
    int crash_fault; /* tests/console_log's control: a crash report as before, the console first */
} ConsoleLog;

static ConsoleLog g_log = {
    .history = LOG_HISTORY,
    .mode = CONSOLE_LOG_FILE_ONLY,
    .fd = -1,
#ifdef _WIN32
    .saved_stdout_fd = -1,
    .saved_stderr_fd = -1,
    .pipe_write_fd = -1,
#endif
};

static void write_all(int fd, const char *bytes, size_t size) {
    size_t done = 0;

    while (done < size) {
#ifdef _WIN32
        const int written = _write(fd, bytes + done, (unsigned)(size - done));
#else
        const ssize_t written = write(fd, bytes + done, size - done);

        if (written < 0 && errno == EINTR) {
            continue;
        }
#endif
        if (written <= 0) {
            return;
        }
        done += (size_t)written;
    }
}

/* ---- The folder, the last run's log and the header ---- */

static void make_folder_of(const char *path) {
    char folder[PATH_BYTES];
    char *last_slash;
    char *last_backslash;

    snprintf(folder, sizeof(folder), "%s", path);
    last_slash = strrchr(folder, '/');
    last_backslash = strrchr(folder, '\\');
    if (last_backslash != NULL && (last_slash == NULL || last_backslash > last_slash)) {
        last_slash = last_backslash;
    }
    if (last_slash == NULL) {
        return;
    }
    *last_slash = '\0';
#ifdef _WIN32
    _mkdir(folder);
#else
    mkdir(folder, 0777);
#endif
}

/* An older start's log: final-mutiny-previous.log for the last one (number 1), then -previous-2.log and on. */
static void previous_path_of(const char *path, int number, char *previous, size_t size) {
    const size_t ending_length = strlen(LOG_ENDING);
    size_t name_length = strlen(path);
    char number_text[16] = "";

    if (name_length >= ending_length && strcmp(path + name_length - ending_length, LOG_ENDING) == 0) {
        name_length -= ending_length;
    }
    if (number > 1) {
        snprintf(number_text, sizeof(number_text), "-%d", number);
    }
    snprintf(previous, size, "%.*s%s%s%s", (int)name_length, path, PREVIOUS_ENDING, number_text, LOG_ENDING);
}

/* Looked at before the last run's log is moved, so that a second copy of the game leaves both logs alone. Linux lets a
 * file that another program writes be renamed under it, so the lock tells (log_file.c's). On Windows an open that
 * refuses other writers fails while another program has the file open to write (log_file.c's, or LibUltraShip's in
 * final-mutiny-match); the rename would fail then too, but only after the older previous log was removed. */
static int written_by_another_program(const char *path) {
#ifdef _WIN32
    int fd = -1;
    unsigned long system_error = 0;

    if (_sopen_s(&fd, path, _O_RDONLY | _O_BINARY, _SH_DENYWR, 0) == 0) {
        _close(fd);
        return 0;
    }
    _get_doserrno(&system_error);
    return system_error == ERROR_SHARING_VIOLATION;
#else
    const int fd = open(path, O_RDONLY | O_CLOEXEC);
    int locked;

    if (fd < 0) {
        return 0;
    }
    locked = flock(fd, LOCK_EX | LOCK_NB) != 0 && errno == EWOULDBLOCK;
    close(fd);
    return locked;
#endif
}

/* Windows' rename does not replace a file, so there the one at to goes first. A file that cannot be moved (a scanner
 * may hold it on Windows) never stops the start: one old log is lost then. */
static void move_log(const char *from, const char *to) {
    if (rename(from, to) != 0 && errno != ENOENT) {
        remove(to);
        rename(from, to);
    }
}

/* Each older log moves one number on, the oldest is replaced, and the last run's log becomes the previous one: so a
 * crashed run's log survives the next starts and Resets. */
static void keep_older_logs(const char *path) {
    char from[PATH_BYTES];
    char to[PATH_BYTES];
    const int oldest = g_log.history - 1;
    int number;

    for (number = oldest; number > 1; number--) {
        previous_path_of(path, number - 1, from, sizeof(from));
        previous_path_of(path, number, to, sizeof(to));
        move_log(from, to);
    }
    previous_path_of(path, 1, to, sizeof(to));
    move_log(path, to);
}

static void write_header(const char *version) {
    char started[64];
    const time_t now = time(NULL);
    const struct tm *local = localtime(&now);

    if (local == NULL || strftime(started, sizeof(started), "%Y-%m-%d %H:%M:%S", local) == 0) {
        snprintf(started, sizeof(started), "an unknown time");
    }
    fprintf(g_log.file, "Final Mutiny log: version %s, started %s" LINE_END, version, started);
}

/* A line that does not fit whole in the room left is not kept. */
static void keep_line(const char *line) {
    const size_t line_size = strlen(line);
    const size_t end_size = strlen(LINE_END);
    const size_t room = sizeof(g_log.kept) - g_log.kept_size;

    if (line_size + end_size > room) {
        return;
    }
    memcpy(g_log.kept + g_log.kept_size, line, line_size);
    g_log.kept_size += line_size;
    memcpy(g_log.kept + g_log.kept_size, LINE_END, end_size);
    g_log.kept_size += end_size;
}

/* In file-only mode nothing printed goes into the file, so the kept lines do not either. Either way they are used
 * up. */
static void write_kept_lines(ConsoleLogMode mode) {
    if (mode != CONSOLE_LOG_FILE_ONLY) {
        write_all(g_log.fd, g_log.kept, g_log.kept_size);
    }
    g_log.kept_size = 0;
}

/* ---- Linux: the tee ---- */

#ifndef _WIN32
typedef struct TeeTarget {
    int terminal_fd;
} TeeTarget;

static TeeTarget g_stdout_target = {1};
static TeeTarget g_stderr_target = {2};

static ssize_t tee_write(void *cookie, const char *bytes, size_t size) {
    const TeeTarget *target = cookie;
    const int log_fd = g_log.fd;

    write_all(target->terminal_fd, bytes, size);
    if (log_fd >= 0) {
        write_all(log_fd, bytes, size);
    }
    return (ssize_t)size;
}

static int start_tee(void) {
#ifdef __GLIBC__
    cookie_io_functions_t functions = {.write = tee_write};
    FILE *tee_stdout;
    FILE *tee_stderr;

    fflush(stdout);
    fflush(stderr);
    tee_stdout = fopencookie(&g_stdout_target, "w", functions);
    tee_stderr = fopencookie(&g_stderr_target, "w", functions);
    if (tee_stdout == NULL || tee_stderr == NULL) {
        if (tee_stdout != NULL) {
            fclose(tee_stdout);
        }
        if (tee_stderr != NULL) {
            fclose(tee_stderr);
        }
        return 0;
    }
    setvbuf(tee_stdout, NULL, _IOLBF, BUFSIZ);
    setvbuf(tee_stderr, NULL, _IONBF, 0);
    g_log.saved_stdout = stdout;
    g_log.saved_stderr = stderr;
    stdout = tee_stdout;
    stderr = tee_stderr;
    return 1;
#else
    return 0; /* fopencookie and an assignable stdout are glibc's (inferred: musl's stdout is const) */
#endif
}

/* The tee streams stay open: LibUltraShip's logger or anything else may still hold one. With the file closed they write
 * to the terminal alone. */
static void stop_tee(void) {
    fflush(stdout);
    fflush(stderr);
    stdout = g_log.saved_stdout;
    stderr = g_log.saved_stderr;
    g_log.saved_stdout = NULL;
    g_log.saved_stderr = NULL;
}
#endif

/* ---- Windows: the redirect and the console tee ---- */

#ifdef _WIN32
/* A program with no console starts with streams on no file (_fileno -2); NUL gives them one, which then becomes fd. */
static int point_stream_at(FILE *stream, int fd) {
    if (_fileno(stream) < 0) {
        FILE *reopened = NULL;

        if (freopen_s(&reopened, "NUL", "w", stream) != 0) {
            return 0;
        }
    }
    return _dup2(fd, _fileno(stream)) == 0;
}

/* fd 1 and 2 follow too where they can, for code that writes to them directly; a program with no console may not have
 * them (inferred), and only the streams are needed. */
static int point_standard_output_at(int fd, int text_mode) {
    const int stdout_fd_moved = _dup2(fd, 1) == 0;
    const int stderr_fd_moved = _dup2(fd, 2) == 0;
    HANDLE handle;

    if (!point_stream_at(stdout, fd) || !point_stream_at(stderr, fd)) {
        return 0;
    }
    if (text_mode) {
        if (stdout_fd_moved) {
            _setmode(1, _O_TEXT);
        }
        if (stderr_fd_moved) {
            _setmode(2, _O_TEXT);
        }
        _setmode(_fileno(stdout), _O_TEXT);
        _setmode(_fileno(stderr), _O_TEXT);
    }
    handle = (HANDLE)_get_osfhandle(_fileno(stdout));
    SetStdHandle(STD_OUTPUT_HANDLE, handle);
    SetStdHandle(STD_ERROR_HANDLE, handle);
    /* The CRT has no line buffering (_IOLBF is full buffering), and the lines must keep their order. */
    setvbuf(stdout, NULL, _IONBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);
    return 1;
}

/* A copy of fd, or -1 when stream is on no file (_fileno -2). The C library still has an fd 1 and 2 then, but _dup of
 * them gives a copy of something that is no file. */
static int saved_copy_of(FILE *stream, int fd) {
    return _fileno(stream) >= 0 ? _dup(fd) : -1;
}

static void save_standard_output(void) {
    fflush(stdout);
    fflush(stderr);
    g_log.saved_stdout_fd = saved_copy_of(stdout, 1);
    g_log.saved_stderr_fd = saved_copy_of(stderr, 2);
    g_log.saved_stdout_handle = GetStdHandle(STD_OUTPUT_HANDLE);
    g_log.saved_stderr_handle = GetStdHandle(STD_ERROR_HANDLE);
}

/* For a stream that had nothing before the log: NUL in place of the log, also where fd 1 or 2 and the stream's own
 * descriptor differ. A descriptor that kept the log would hold it after its close, and a Reset's new start, which opens
 * it while this program waits, would be refused. */
static void point_at_nothing(FILE *stream, int fd) {
    const int nothing = _open("NUL", _O_WRONLY);

    if (nothing < 0) {
        return;
    }
    _dup2(nothing, fd);
    if (_fileno(stream) >= 0) {
        _dup2(nothing, _fileno(stream));
    }
    if (nothing != fd && nothing != _fileno(stream)) {
        _close(nothing);
    }
}

/* fd 1 and 2 first, which closes their ends of the console tee's pipe; the saved copies stay open until the copier
 * has finished writing to the console's. */
static void give_standard_output_back(void) {
    fflush(stdout);
    fflush(stderr);
    if (g_log.saved_stdout_fd >= 0) {
        _dup2(g_log.saved_stdout_fd, 1);
        SetStdHandle(STD_OUTPUT_HANDLE, (HANDLE)_get_osfhandle(1));
    } else {
        point_at_nothing(stdout, 1);
        SetStdHandle(STD_OUTPUT_HANDLE, g_log.saved_stdout_handle);
    }
    if (g_log.saved_stderr_fd >= 0) {
        _dup2(g_log.saved_stderr_fd, 2);
        SetStdHandle(STD_ERROR_HANDLE, (HANDLE)_get_osfhandle(2));
    } else {
        point_at_nothing(stderr, 2);
        SetStdHandle(STD_ERROR_HANDLE, g_log.saved_stderr_handle);
    }
}

static void close_saved_output(void) {
    if (g_log.saved_stdout_fd >= 0) {
        _close(g_log.saved_stdout_fd);
        g_log.saved_stdout_fd = -1;
    }
    if (g_log.saved_stderr_fd >= 0) {
        _close(g_log.saved_stderr_fd);
        g_log.saved_stderr_fd = -1;
    }
}

static int start_redirect(void) {
    save_standard_output();
    return point_standard_output_at(g_log.fd, 1);
}

static void write_all_to_handle(HANDLE handle, const char *bytes, DWORD size) {
    DWORD done = 0;

    while (done < size) {
        DWORD written = 0;

        if (!WriteFile(handle, bytes + done, size - done, &written, NULL) || written == 0) {
            return;
        }
        done += written;
    }
}

/* The file first: a console can hold its writers back (a selection in its window, or Pause), and the file must not
 * wait for it. */
static void copy_piece(const char *bytes, DWORD size) {
    write_all(g_log.fd, bytes, size);
    write_all_to_handle(g_log.console, bytes, size);
}

/* Ends when every write end of the pipe is closed, or when a crash report stops it (ReadFile cancelled). */
static unsigned __stdcall copy_pipe(void *unused) {
    char bytes[PIPE_CHUNK_BYTES];

    (void)unused;
    while (!g_log.copier_stopping) {
        DWORD got = 0;
        const BOOL read_ok = ReadFile(g_log.pipe_read, bytes, sizeof(bytes), &got, NULL);

        if (!read_ok || got == 0) {
            break;
        }
        InterlockedExchange(&g_log.copier_writing, 1);
        copy_piece(bytes, got);
        InterlockedExchange(&g_log.copier_writing, 0);
    }
    InterlockedExchange(&g_log.copier_stopped, 1);
    return 0;
}

static int start_console_tee(void) {
    HANDLE read_end = NULL;
    HANDLE write_end = NULL;
    uintptr_t copier;

    if (!CreatePipe(&read_end, &write_end, NULL, 0)) {
        return 0;
    }
    g_log.pipe_read = read_end;
    g_log.pipe_write_fd = _open_osfhandle((intptr_t)write_end, _O_TEXT | _O_WRONLY);
    if (g_log.pipe_write_fd < 0) {
        CloseHandle(write_end);
        return 0;
    }
    save_standard_output();
    if (g_log.saved_stdout_fd < 0) {
        return 0;
    }
    /* A copy of the console's handle: moving fd 1 onto the pipe closes the handle it had. */
    g_log.console = (HANDLE)_get_osfhandle(g_log.saved_stdout_fd);
    if (!point_standard_output_at(g_log.pipe_write_fd, 0)) {
        return 0;
    }
    g_log.copier_stopping = 0;
    g_log.copier_stopped = 0;
    g_log.copier_writing = 0;
    copier = _beginthreadex(NULL, 0, copy_pipe, NULL, 0, &g_log.copier_id);
    if (copier == 0) {
        return 0;
    }
    g_log.copier = (HANDLE)copier;
    return 1;
}

/* The copier ends when every write end of the pipe is closed: fd 1 and 2 are given back first. */
static void stop_pipe(void) {
    if (g_log.pipe_write_fd >= 0) {
        _close(g_log.pipe_write_fd);
        g_log.pipe_write_fd = -1;
    }
    if (g_log.copier != NULL) {
        WaitForSingleObject(g_log.copier, COPIER_WAIT_MS);
        CloseHandle(g_log.copier);
        g_log.copier = NULL;
    }
    if (g_log.pipe_read != NULL) {
        CloseHandle(g_log.pipe_read);
        g_log.pipe_read = NULL;
    }
    g_log.console = NULL;
}

/* For a crash report: the copier stops between two pieces. A read that waits for the pipe is cancelled; a write to a
 * console that holds it back may not be (Windows did not cancel it for the pipe that stands for the console in
 * tests/console_log), and then the copier stops once the console lets it go. It waits at most CRASH_WAIT_MS, and not
 * when the crash is in the copier itself. It waits for the copier's flag, not for the thread's end: a thread's end
 * waits for the loader lock, which the crashed thread may hold.
 * 1 if the crash report may read the pipe: the copier has stopped, the crash is in it, or it is held writing a piece
 * that is in the file already (copy_piece writes there first) and will read no more. A copier that is reading, or
 * about to, keeps the pipe: a second reader could wait for ever, or put lines out of order. */
static int stop_copier_for_crash(void) {
    int waited_ms = 0;

    if (GetCurrentThreadId() == g_log.copier_id) {
        return 1;
    }
    InterlockedExchange(&g_log.copier_stopping, 1);
    while (!g_log.copier_stopped && waited_ms < CRASH_WAIT_MS) {
        CancelSynchronousIo(g_log.copier);
        Sleep(CRASH_TRY_MS);
        waited_ms += CRASH_TRY_MS;
    }
    return g_log.copier_stopped || g_log.copier_writing;
}

/* What does not fit is in the file only. */
static void keep_for_console(const char *bytes, DWORD size) {
    const size_t room = sizeof(g_log.crash_kept) - g_log.crash_kept_size;
    const size_t kept = size < room ? size : room;

    memcpy(g_log.crash_kept + g_log.crash_kept_size, bytes, kept);
    g_log.crash_kept_size += kept;
}

/* What is still in the pipe, once the copier reads no more: into the file now, and kept for the console, which gets it
 * once the report is in the files. A console that holds its writers back (a selection in its window) must not keep the
 * report out of them. */
static void copy_what_is_left(void) {
    DWORD available = 0;

    while (PeekNamedPipe(g_log.pipe_read, NULL, 0, NULL, &available, NULL) && available > 0) {
        const DWORD wanted = available < sizeof(g_log.crash_piece) ? available : (DWORD)sizeof(g_log.crash_piece);
        DWORD got = 0;

        if (!ReadFile(g_log.pipe_read, g_log.crash_piece, wanted, &got, NULL) || got == 0) {
            return;
        }
        if (g_log.crash_fault) {
            copy_piece(g_log.crash_piece, got);
        } else {
            write_all(g_log.fd, g_log.crash_piece, got);
            keep_for_console(g_log.crash_piece, got);
        }
    }
}

static void write_kept_to_console(void) {
    if (g_log.console != NULL) {
        write_all_to_handle(g_log.console, g_log.crash_kept, (DWORD)g_log.crash_kept_size);
    }
    g_log.crash_kept_size = 0;
}

static ConsoleLogMode mode_for_this_output(void) {
    const HANDLE output = GetStdHandle(STD_OUTPUT_HANDLE);
    const DWORD type = output == NULL || output == INVALID_HANDLE_VALUE ? FILE_TYPE_UNKNOWN : GetFileType(output);

    if (type == FILE_TYPE_CHAR) {
        return CONSOLE_LOG_CONSOLE_TEE;
    }
    if (type == FILE_TYPE_PIPE || type == FILE_TYPE_DISK) {
        return CONSOLE_LOG_FILE_ONLY;
    }
    return CONSOLE_LOG_REDIRECT;
}
#else
static ConsoleLogMode mode_for_this_output(void) {
    return CONSOLE_LOG_TEE;
}
#endif

/* ---- Opening and closing ---- */

static int start_mode(ConsoleLogMode mode) {
    switch (mode) {
#ifdef _WIN32
    case CONSOLE_LOG_REDIRECT:
        return start_redirect();
    case CONSOLE_LOG_CONSOLE_TEE:
        return start_console_tee();
#else
    case CONSOLE_LOG_TEE:
        return start_tee();
#endif
    case CONSOLE_LOG_FILE_ONLY:
        return 1;
    default:
        return 0;
    }
}

static int fail(const char *path, const char *reason) {
    snprintf(g_log.reason, sizeof(g_log.reason), "%s: %s", path, reason);
    return 0;
}

int console_log_open_mode(const char *path, const char *version, ConsoleLogMode mode) {
    if (g_log.file != NULL) {
        return fail(path, "the log is open already");
    }
    g_log.started = 1;
    if (!g_log.at_exit_set) {
        atexit(console_log_close);
        g_log.at_exit_set = 1;
    }
    make_folder_of(path);
    if (written_by_another_program(path)) {
        return fail(path, "another program of the port is writing it");
    }
    keep_older_logs(path);
    g_log.file = log_file_open(path, HEADER_PATTERN);
    if (g_log.file == NULL) {
        return fail(path, log_file_error());
    }
    setvbuf(g_log.file, NULL, _IONBF, 0);
#ifdef _WIN32
    g_log.fd = _fileno(g_log.file);
#else
    g_log.fd = fileno(g_log.file);
#endif
    write_header(version);
    if (mode == CONSOLE_LOG_FOR_THIS_OUTPUT) {
        mode = getenv(FILE_ONLY_VARIABLE) != NULL ? CONSOLE_LOG_FILE_ONLY : mode_for_this_output();
    }
    g_log.mode = mode;
    /* Before the copying starts, so that nothing printed can come between the header and them. */
    write_kept_lines(mode);
    if (!start_mode(mode)) {
        /* What was started is given back, and the file still gets the header and a crash report. */
        console_log_close();
        return fail(path, "the program's output could not be copied into it");
    }
    return 1;
}

int console_log_open(const char *path, const char *version) {
    return console_log_open_mode(path, version, CONSOLE_LOG_FOR_THIS_OUTPUT);
}

void console_log_set_history(int files) {
    g_log.history = files;
}

void console_log_print_line(FILE *stream, const char *line) {
    fprintf(stream, "%s\n", line);
    if (g_log.file == NULL) {
        keep_line(line);
    }
}

const char *console_log_error(void) {
    return g_log.reason;
}

int console_log_started(void) {
    return g_log.started;
}

int console_log_fd(void) {
    return g_log.fd;
}

/* With the Windows console tee: the copier stops, or is held by the console, and what is still in the pipe goes to the
 * file. */
static void flush_for_crash(void) {
#ifdef _WIN32
    if (g_log.mode != CONSOLE_LOG_CONSOLE_TEE || g_log.copier == NULL || g_log.pipe_read == NULL) {
        return;
    }
    if (stop_copier_for_crash()) {
        copy_what_is_left();
    }
#endif
}

/* The real stderr: 2, but the console's own while the Windows console tee has 2 in its pipe, and none (-1) with the
 * Windows redirect, where there is no stderr but the file. */
static int crash_stderr_fd(void) {
#ifdef _WIN32
    if (g_log.mode == CONSOLE_LOG_REDIRECT) {
        return -1;
    }
    if (g_log.mode == CONSOLE_LOG_CONSOLE_TEE) {
        return g_log.saved_stderr_fd;
    }
#endif
    return 2;
}

static void write_to_fd(int fd, const char *bytes, size_t size) {
    if (fd >= 0) {
        write_all(fd, bytes, size);
    }
}

void console_log_write_crash_report(const char *report, size_t size, int error_log_fd) {
    const int stderr_fd = crash_stderr_fd();

    flush_for_crash();
    if (g_log.crash_fault) {
        write_to_fd(stderr_fd, report, size);
        write_to_fd(error_log_fd, report, size);
        write_to_fd(g_log.fd, report, size);
        return;
    }
    write_to_fd(error_log_fd, report, size);
    write_to_fd(g_log.fd, report, size);
#ifdef _WIN32
    write_kept_to_console();
#endif
    write_to_fd(stderr_fd, report, size);
}

void console_log_plant_crash_fault(void) {
    g_log.crash_fault = 1;
}

void console_log_close(void) {
    if (g_log.file == NULL) {
        return;
    }
    switch (g_log.mode) {
#ifdef _WIN32
    case CONSOLE_LOG_REDIRECT:
    case CONSOLE_LOG_CONSOLE_TEE:
        give_standard_output_back();
        stop_pipe();
        close_saved_output();
        break;
#else
    case CONSOLE_LOG_TEE:
        if (g_log.saved_stdout != NULL) {
            stop_tee();
        }
        break;
#endif
    default:
        break;
    }
    g_log.mode = CONSOLE_LOG_FILE_ONLY;
    g_log.fd = -1;
    fclose(g_log.file);
    g_log.file = NULL;
}
