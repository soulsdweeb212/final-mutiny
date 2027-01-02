/* Reset (src/restart.h). Turnbuckle Dive starts the program again in the middle of a frame; here main does it at its
 * end, because a file that is still open would stay open in the new start, which would then find its own log in use
 * (src/log_file.c).
 * Adapted from Turnbuckle Dive's src/dev/inspector.cpp (MIT, Copyright (c) 2026 soulsdweeb212). */
#ifndef _WIN32
#define _GNU_SOURCE /* setenv, unsetenv, execv */
#endif
#include "restart.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <unistd.h>
#endif

#define COUNT_TEXT_BYTES 16

static struct {
    char **argv;
    unsigned count;
    int asked;
    int fault;
} g_restart;

/* ---- The count, in the environment ---- */

static void set_count_variable(unsigned count) {
    char text[COUNT_TEXT_BYTES];

    snprintf(text, sizeof(text), "%u", count);
#ifdef _WIN32
    _putenv_s(RESTART_COUNT_VARIABLE, text);
#else
    setenv(RESTART_COUNT_VARIABLE, text, 1);
#endif
}

static void remove_count_variable(void) {
#ifdef _WIN32
    _putenv_s(RESTART_COUNT_VARIABLE, ""); /* an empty value removes the variable */
#else
    unsetenv(RESTART_COUNT_VARIABLE);
#endif
}

void restart_remember_command(int argc, char **argv) {
    const char *count = getenv(RESTART_COUNT_VARIABLE);

    (void)argc; /* argv ends with a NULL */
    g_restart.argv = argv;
    g_restart.count = count != NULL ? (unsigned)strtoul(count, NULL, 10) : 0;
    remove_count_variable();
}

unsigned restart_count(void) {
    return g_restart.count;
}

void restart_ask(void) {
    g_restart.asked = 1;
}

int restart_asked(void) {
    return g_restart.asked;
}

void restart_plant_fault(void) {
    g_restart.fault = 1;
}

/* ---- The new start ---- */

#ifdef _WIN32
#define PROGRAM_PATH_CHARS 32768 /* the longest path that Windows has */

static int goes_to_pipe_or_file(HANDLE handle) {
    DWORD type;

    if (handle == NULL || handle == INVALID_HANDLE_VALUE) {
        return 0;
    }
    type = GetFileType(handle);
    return type == FILE_TYPE_PIPE || type == FILE_TYPE_DISK;
}

static void let_new_start_have(HANDLE handle) {
    if (handle != NULL && handle != INVALID_HANDLE_VALUE) {
        SetHandleInformation(handle, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT);
    }
}

static int cannot_start(void) {
    fprintf(stderr, "reset: could not start the program again (Windows error %lu)\n", GetLastError());
    return 1;
}

/* Windows has no exec: _execv starts a new process and ends this one, so the terminal and Steam would think that the
 * game has ended, and it joins the arguments without quotes, so a path with a space would come apart. So the new start
 * gets this one's command line as it is, and this one waits for it and passes its exit code on. */
static int start_and_wait(void) {
    static wchar_t program[PROGRAM_PATH_CHARS];
    const HANDLE output = GetStdHandle(STD_OUTPUT_HANDLE);
    const HANDLE errors = GetStdHandle(STD_ERROR_HANDLE);
    /* A test reads the output through a pipe or a file, which the new start must be given. Otherwise it inherits
     * nothing: it shares this one's console by itself. */
    const BOOL give_output = goes_to_pipe_or_file(output) || goes_to_pipe_or_file(errors);
    const DWORD length = GetModuleFileNameW(NULL, program, PROGRAM_PATH_CHARS);
    STARTUPINFOW startup = { 0 };
    PROCESS_INFORMATION started = { 0 };
    DWORD exit_code = 1;
    wchar_t *command_line;
    BOOL created;

    if (length == 0 || length >= PROGRAM_PATH_CHARS) {
        return cannot_start();
    }
    command_line = _wcsdup(GetCommandLineW()); /* a copy: CreateProcessW may write into it */
    if (command_line == NULL) {
        fprintf(stderr, "reset: could not start the program again (no memory)\n");
        return 1;
    }
    startup.cb = sizeof(startup);
    if (give_output) {
        startup.dwFlags = STARTF_USESTDHANDLES;
        startup.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
        startup.hStdOutput = output;
        startup.hStdError = errors;
        let_new_start_have(startup.hStdInput);
        let_new_start_have(startup.hStdOutput);
        let_new_start_have(startup.hStdError);
    }
    created = CreateProcessW(program, command_line, NULL, NULL, give_output, 0, NULL, NULL, &startup, &started);
    free(command_line);
    if (!created) {
        return cannot_start();
    }
    /* Ctrl+C in the terminal reaches both: the new start ends the game, and this one must still be there to pass its
     * exit code on. Only after CreateProcessW, because a new process inherits this. */
    SetConsoleCtrlHandler(NULL, TRUE);
    WaitForSingleObject(started.hProcess, INFINITE);
    GetExitCodeProcess(started.hProcess, &exit_code);
    CloseHandle(started.hThread);
    CloseHandle(started.hProcess);
    return (int)exit_code;
}
#else
/* The process stays the same one, so the terminal, Steam and CTest still see one game. Files that other libraries left
 * open stay open on purpose: the AppImage's runtime keeps its folder mounted through one of them (inferred). */
static int start_in_place(void) {
#ifdef __linux__
    execv("/proc/self/exe", g_restart.argv); /* the program's own file, wherever it was started from */
#endif
    execvp(g_restart.argv[0], g_restart.argv);
    fprintf(stderr, "reset: could not start the program again (%s)\n", strerror(errno));
    return 1;
}
#endif

int restart_program(int result) {
    if (g_restart.fault) {
        return result;
    }
    printf("reset: starting the program again\n");
    set_count_variable(g_restart.count + 1);
    fflush(NULL); /* the new start does not get what is still in the buffers */
#ifdef _WIN32
    return start_and_wait();
#else
    return start_in_place();
#endif
}
