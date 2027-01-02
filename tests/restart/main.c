/* restart: a program that Resets itself twice (src/restart.h), without a ROM, a window or sound, so CI runs it on Linux
 * and Windows alike. Each start prints its count, its process id and its arguments. The last one prints its environment
 * from a program of its own and ends with exit code 7. tests/restart/check.py starts it and checks what it prints.
 * Usage: test_restart [no-restart|unquoted] ARG... With no-restart the Reset starts nothing (restart_plant_fault). With
 * unquoted, on Windows, the program starts itself as Turnbuckle Dive does, with _execv. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "restart.h"

#ifdef _WIN32
#include <process.h>
#define process_id _getpid
#define PRINT_ENVIRONMENT "set"
#else
#include <unistd.h>
#define process_id getpid
#define PRINT_ENVIRONMENT "env"
#endif

#define RESETS 2
#define LAST_EXIT_CODE 7

static void print_start(int argc, char **argv) {
    int i;

    printf("start: count %u, process %d\n", restart_count(), (int)process_id());
    for (i = 1; i < argc; i++) {
        printf("argument: %s\n", argv[i]);
    }
    fflush(stdout);
}

int main(int argc, char **argv) {
    const char *control = argc > 1 ? argv[1] : "";

    restart_remember_command(argc, argv);
    print_start(argc, argv);
    if (strcmp(control, "no-restart") == 0) {
        restart_plant_fault();
    }
    if (restart_count() == RESETS) {
        printf("environment:\n");
        fflush(stdout);
        if (system(PRINT_ENVIRONMENT) != 0) {
            printf("the environment could not be printed\n");
        }
        return LAST_EXIT_CODE;
    }
#ifdef _WIN32
    if (strcmp(control, "unquoted") == 0) {
        char next_count[16];

        snprintf(next_count, sizeof(next_count), "%u", restart_count() + 1);
        _putenv_s(RESTART_COUNT_VARIABLE, next_count);
        _execv(argv[0], (const char *const *)argv);
        return 1;
    }
#endif
    restart_ask();
    return restart_asked() ? restart_program(0) : 1;
}
