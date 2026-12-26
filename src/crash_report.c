/* The crash report (src/crash_report.h). On Linux it looks like this:
 *
 *     Final Mutiny crashed: SIGSEGV, a read or write outside the program's memory, at address 0x10
 *     Where: frame 1234, retrace 2468; resources loaded: 57, the last one 0x01EF
 *     Functions, the innermost first:
 *       0  0x1a2b3c  func_80003D64
 *       1  0x1a1eff  func_80003C94
 *     Their files and lines: addr2line -Cfpie /path/to/final-mutiny 0x1a2b3c 0x1a1eff
 *
 * The numbers are places in the program's file, as addr2line wants them: with the debug information it names the file
 * and line, and the static functions, which have only a "?" in the list, and so has every function of a program that
 * was not linked with its names (ENABLE_EXPORTS in CMakeLists.txt).
 *
 * port_fatal (src/port.c) prints its own first line and calls abort(), and the report then starts with "Where".
 *
 * It is printed from a signal handler, while the program may be in any state: a lock may be held, the heap may be
 * broken. So the handler only calls what may be called there: it builds the text in memory of its own and prints it
 * with write(). Two functions are exceptions, glibc's backtrace() and dladdr(). They take no memory once
 * crash_report_install has called backtrace() for the first time, but they could fail in a badly broken program. So
 * the handler prints the first two lines before it calls them, and if they crash, the system ends the program.
 * The handler then gives the signal back to the system, which ends the program as if there had been no report: the
 * shell sees the signal, and a core dump or a debugger shows the fault itself.
 *
 * AddressSanitizer answers the same signals with a report of its own, and it is the better one. In a build with the
 * sanitizers this file leaves them all to it, except SIGABRT, which it does not answer; and it asks the sanitizers to
 * call print_where after a report of theirs.
 *
 * Windows has no signals for crashes: there the system calls on_exception, and the report has no list of functions. */
#if defined(__linux__)
#define _GNU_SOURCE /* dladdr, sigaltstack, tgkill's number */
#endif
#include "crash_report.h"

#include <errno.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "console_log.h"
#include "error_log.h"
#include "game.h"
#include "game_sdk.h"

#if defined(__has_feature)
#if __has_feature(address_sanitizer)
#define SANITIZED 1
#endif
#elif defined(__SANITIZE_ADDRESS__)
#define SANITIZED 1
#endif
#ifndef SANITIZED
#define SANITIZED 0
#endif

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <io.h>
#elif defined(__linux__)
#include <dirent.h>
#include <dlfcn.h>
#include <elf.h>
#include <execinfo.h>
#include <link.h>
#include <semaphore.h>
#include <stdatomic.h>
#include <sys/syscall.h>
#include <time.h>
#include <ucontext.h>
#include <unistd.h>
#else
#include <unistd.h>
#endif

static int g_installed;

/* ---- Text, without the C library's printf ---- */

typedef struct {
    char bytes[8192];
    size_t used;
} Text;

static void add(Text *t, const char *s) {
    while (*s != '\0' && t->used < sizeof(t->bytes)) {
        t->bytes[t->used++] = *s++;
    }
}

static void add_number(Text *t, uintptr_t value, unsigned base, int width) {
    char digits[24];
    char one[2] = { 0, 0 };
    int n = 0;

    do {
        digits[n++] = "0123456789abcdef"[value % base];
        value /= base;
    } while (value != 0);
    while (n < width) {
        digits[n++] = '0';
    }
    while (n > 0) {
        one[0] = digits[--n];
        add(t, one);
    }
}

static void add_hex(Text *t, uintptr_t value) {
    add(t, "0x");
    add_number(t, value, 16, 1);
}

/* Writes the text to one file descriptor. */
static void write_all(int fd, const Text *t) {
    size_t done = 0;

    while (done < t->used) {
#ifdef _WIN32
        int n = _write(fd, t->bytes + done, (unsigned)(t->used - done));
#else
        ssize_t n = write(fd, t->bytes + done, t->used - done);

        if (n < 0 && errno == EINTR) {
            continue;
        }
#endif
        if (n <= 0) {
            break;
        }
        done += (size_t)n;
    }
}

/* Prints the text to stderr, to the error log when one is open (src/error_log.h) and to the console log when one is
 * open (src/console_log.h), after what the program printed before, and empties it. */
static void print(Text *t) {
    const int stderr_fd = console_log_stderr_fd();
    const int error_log = error_log_fd();
    const int console_log = console_log_fd();

    console_log_flush_for_crash();
    if (stderr_fd >= 0) {
        write_all(stderr_fd, t);
    }
    if (error_log >= 0) {
        write_all(error_log, t);
    }
    if (console_log >= 0) {
        write_all(console_log, t);
    }
    t->used = 0;
}

/* ---- Where the game is ---- */

static volatile int g_slot1_overlay;
static volatile int g_slot2_overlay;

void crash_report_note_slots(int slot1, int slot2) {
    g_slot1_overlay = slot1;
    g_slot2_overlay = slot2;
}

static void add_where(Text *t) {
    uint32_t loaded = port_res_loaded_count();

    add(t, "Where: ");
    if (port_frame() == 0) {
        add(t, "before the first frame");
    } else {
        add(t, "frame ");
        add_number(t, port_frame(), 10, 1);
    }
    add(t, ", retrace ");
    add_number(t, game_sdk_retraces(), 10, 1);
    add(t, "; resources loaded: ");
    add_number(t, loaded, 10, 1);
    if (loaded != 0) {
        add(t, ", the last one 0x");
        add_number(t, port_res_last(), 16, 4);
    }
    if (g_slot1_overlay != 0 || g_slot2_overlay != 0) {
        add(t, "; overlays in the slots: ");
        add_number(t, (uintptr_t)g_slot1_overlay, 10, 1);
        add(t, " and ");
        add_number(t, (uintptr_t)g_slot2_overlay, 10, 1);
    }
    add(t, "\n");
}

#if defined(__linux__)

/* ---- Linux: the running functions ---- */

#define MAX_FRAMES 64

static char g_program[1024]; /* the program's file, for addr2line */

/* Finds what addr2line calls the address: its place in the file that it was loaded from. *info says which file. */
static uintptr_t file_address(const void *address, Dl_info *info) {
    const ElfW(Ehdr) * header;

    memset(info, 0, sizeof(*info));
    if (dladdr(address, info) == 0 || info->dli_fbase == NULL) {
        info->dli_fbase = NULL;
        return (uintptr_t)address;
    }
    header = info->dli_fbase;
    return header->e_type == ET_DYN ? (uintptr_t)address - (uintptr_t)info->dli_fbase : (uintptr_t)address;
}

/* Prints the functions that this thread is running, from a signal handler: context is the handler's third argument,
 * which says where the thread was. */
static void print_functions(Text *t, const void *context) {
    const ucontext_t *thread = context;
    void *frames[MAX_FRAMES];
    uintptr_t lines[MAX_FRAMES];
    Dl_info program;
    Dl_info info;
    void *pc = NULL;
    void *caller = NULL;
    int known = 1; /* pc holds where the thread was */
    int count = backtrace(frames, MAX_FRAMES);
    int line_count = 0;
    int first = 0;
    int i;

#if defined(__x86_64__)
    pc = (void *)(uintptr_t)thread->uc_mcontext.gregs[REG_RIP];
#elif defined(__aarch64__)
    pc = (void *)(uintptr_t)thread->uc_mcontext.pc;
#else
    (void)thread;
    known = 0;
#endif
    /* The list starts with this handler; what was running before it starts at pc. */
    for (i = 0; known && i < count; i++) {
        if (frames[i] == pc) {
            first = i;
            break;
        }
    }
    file_address(pc, &info);
    if (known && info.dli_fbase == NULL) {
        /* A call through a bad function pointer: there is no function at pc, so backtrace() cannot go on from there.
         * The call has just put the address to return to on the stack, or in a register. */
#if defined(__x86_64__)
        caller = *(void **)(uintptr_t)thread->uc_mcontext.gregs[REG_RSP];
#elif defined(__aarch64__)
        caller = (void *)(uintptr_t)thread->uc_mcontext.regs[30];
#endif
        frames[0] = pc;
        frames[1] = caller;
        first = 0;
        count = 2;
    }
    file_address((const void *)(uintptr_t)print_functions, &program);
    add(t, "Functions, the innermost first:\n");
    for (i = first; i < count; i++) {
        /* All but the innermost are addresses to return to, just behind the call. */
        int back = frames[i] != pc;
        uintptr_t address = file_address((char *)frames[i] - back, &info);

        add(t, i - first < 10 ? "  " : " ");
        add_number(t, (uintptr_t)(i - first), 10, 1);
        add(t, "  ");
        add_hex(t, address);
        add(t, "  ");
        if (info.dli_fbase == NULL) {
            add(t, "no function is at this address");
        } else if (info.dli_fbase != program.dli_fbase) {
            add(t, info.dli_sname != NULL ? info.dli_sname : "?");
            add(t, " in ");
            add(t, info.dli_fname);
        } else {
            add(t, info.dli_sname != NULL ? info.dli_sname : "?");
            lines[line_count++] = address;
        }
        add(t, "\n");
    }
    if (line_count != 0) {
        add(t, "Their files and lines: addr2line -Cfpie ");
        add(t, g_program);
        for (i = 0; i < line_count; i++) {
            add(t, " ");
            add_hex(t, lines[i]);
        }
        add(t, "\n");
    }
    print(t);
}

/* ---- Linux: the crash ---- */

static const struct {
    int number;
    const char *text;
} SIGNALS[] = {
    { SIGABRT, NULL }, /* abort(): whoever called it has said why */
    { SIGSEGV, "SIGSEGV, a read or write outside the program's memory" },
    { SIGBUS, "SIGBUS, a read or write that the system could not do" },
    { SIGFPE, "SIGFPE, a whole number divided by zero, or a result too large for its type" },
    { SIGILL, "SIGILL, an instruction that the processor does not have" },
};
#define SIGNAL_COUNT (sizeof(SIGNALS) / sizeof(SIGNALS[0]))

static atomic_flag g_reporting = ATOMIC_FLAG_INIT;
static Text g_text; /* the handler's, which only one thread enters; a thread's own stack may be used up */

static void on_signal(int number, siginfo_t *info, void *context) {
    struct sigaction usual;
    size_t i;

    if (atomic_flag_test_and_set(&g_reporting)) {
        for (;;) {
            pause(); /* another thread is printing its report, and ends the program */
        }
    }
    for (i = 0; i < SIGNAL_COUNT; i++) {
        if (SIGNALS[i].number == number && SIGNALS[i].text != NULL) {
            add(&g_text, "\nFinal Mutiny crashed: ");
            add(&g_text, SIGNALS[i].text);
            if (info->si_code <= 0) {
                add(&g_text, " (another program sent it)");
            } else if (number == SIGSEGV && info->si_code == SI_KERNEL) {
                /* The processor does not say which: the upper 16 bits are not a copy of bit 47. */
                add(&g_text, ", at an address that cannot exist on this processor");
            } else {
                add(&g_text, ", at address ");
                add_hex(&g_text, (uintptr_t)info->si_addr);
            }
            add(&g_text, "\n");
        }
    }
    add_where(&g_text);
    print(&g_text);
    print_functions(&g_text, context);

    /* The signal is blocked until this handler returns; then it comes again, and the system ends the program. */
    memset(&usual, 0, sizeof(usual));
    usual.sa_handler = SIG_DFL;
    sigaction(number, &usual, NULL);
    raise(number);
}

/* A handler runs on this memory, not on the thread's own stack, which may be used up. */
#define HANDLER_STACK 0x10000

void crash_report_thread(void) {
    static _Thread_local char memory[HANDLER_STACK];
    stack_t stack;

    if (!g_installed || SANITIZED) {
        return;
    }
    memset(&stack, 0, sizeof(stack));
    stack.ss_sp = memory;
    stack.ss_size = sizeof(memory);
    sigaltstack(&stack, NULL);
}

/* ---- Linux: a hang ---- */

static sem_t g_thread_done;

static void on_ask(int number, siginfo_t *info, void *context) {
    int saved = errno;

    (void)number;
    (void)info;
    print_functions(&g_text, context);
    sem_post(&g_thread_done);
    errno = saved;
}

/* Has every other thread print what it is running, one after the other. */
static void print_threads(void) {
    struct sigaction ask;
    struct dirent *entry;
    DIR *threads = opendir("/proc/self/task");
    pid_t me = (pid_t)syscall(SYS_gettid);

    if (threads == NULL || sem_init(&g_thread_done, 0, 0) != 0) {
        return;
    }
    memset(&ask, 0, sizeof(ask));
    ask.sa_sigaction = on_ask;
    ask.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_RESTART;
    sigfillset(&ask.sa_mask);
    sigaction(SIGUSR2, &ask, NULL);
    while ((entry = readdir(threads)) != NULL) {
        pid_t thread = (pid_t)atoi(entry->d_name);
        struct timespec limit;

        if (thread <= 0 || thread == me) {
            continue;
        }
        add(&g_text, "Thread ");
        add_number(&g_text, (uintptr_t)thread, 10, 1);
        add(&g_text, "\n");
        print(&g_text);
        if (syscall(SYS_tgkill, getpid(), thread, SIGUSR2) != 0) {
            continue;
        }
        clock_gettime(CLOCK_REALTIME, &limit);
        limit.tv_sec += 2;
        while (sem_timedwait(&g_thread_done, &limit) != 0) {
            if (errno != EINTR) {
                /* It does not answer, and could still write into g_text: the rest goes without. */
                closedir(threads);
                return;
            }
        }
    }
    closedir(threads);
}

/* ---- Linux: switching it on ---- */

#if SANITIZED
/* From the sanitizers' <sanitizer/common_interface_defs.h>. */
void __sanitizer_set_death_callback(void (*callback)(void));

static void print_where(void) {
    static Text text;

    add(&text, "\nA sanitizer stopped the program; its report is on stderr\n");
    add_where(&text);
    print(&text);
}

static void leave_to_sanitizers(void) {
    void (*set_callback)(void (*callback)(void)) = NULL;
    void *ubsan;

    __sanitizer_set_death_callback(print_where);
    /* With GCC the two sanitizers are two libraries, each with a function of that name and a callback of its own. The
     * name leads to AddressSanitizer's, so the other one is looked up in its library. */
    ubsan = dlopen("libubsan.so.1", RTLD_LAZY | RTLD_NOLOAD);
    if (ubsan != NULL) {
        *(void **)&set_callback = dlsym(ubsan, "__sanitizer_set_death_callback");
        if (set_callback != NULL) {
            set_callback(print_where);
        }
    }
}
#endif

void crash_report_install(void) {
    struct sigaction action;
    struct sigaction old;
    void *frames[1];
    ssize_t length;
    size_t i;

    if (g_installed) {
        return;
    }
    g_installed = 1;
    length = readlink("/proc/self/exe", g_program, sizeof(g_program) - 1);
    g_program[length > 0 ? length : 0] = '\0';
    backtrace(frames, 1); /* the first call loads a library, which a signal handler must not do */
    crash_report_thread();
    memset(&action, 0, sizeof(action));
    action.sa_sigaction = on_signal;
    action.sa_flags = SA_SIGINFO | SA_ONSTACK;
    sigfillset(&action.sa_mask);
    for (i = 0; i < SIGNAL_COUNT; i++) {
        if (SANITIZED && SIGNALS[i].number != SIGABRT) {
            continue;
        }
        /* A handler that is there already, such as LibUltraShip's, stays. */
        if (sigaction(SIGNALS[i].number, NULL, &old) == 0 && old.sa_handler == SIG_DFL) {
            sigaction(SIGNALS[i].number, &action, NULL);
        }
    }
#if SANITIZED
    leave_to_sanitizers();
#endif
}

#else

/* ---- Windows, and any other system: what happened and where the game was ---- */

static void on_abort(int number) {
    static Text text;

    (void)number;
    add_where(&text);
    print(&text);
    /* abort() goes on and ends the program. */
}

#ifdef _WIN32
static LONG WINAPI on_exception(EXCEPTION_POINTERS *exception) {
    static Text text;
    const EXCEPTION_RECORD *record = exception->ExceptionRecord;
    uintptr_t address = (uintptr_t)record->ExceptionAddress;
    uintptr_t program = (uintptr_t)GetModuleHandleW(NULL);

    add(&text, "\nFinal Mutiny crashed: Windows exception ");
    add_hex(&text, record->ExceptionCode);
    if (record->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && record->NumberParameters >= 2) {
        add(&text, record->ExceptionInformation[0] == 0   ? ", a read of address "
                   : record->ExceptionInformation[0] == 1 ? ", a write to address "
                                                          : ", a call to address ");
        add_hex(&text, record->ExceptionInformation[1]);
    }
    add(&text, ", in the code at ");
    add_hex(&text, address);
    add(&text, " (the program starts at ");
    add_hex(&text, program);
    add(&text, ")\n");
    add_where(&text);
    print(&text);
    return EXCEPTION_CONTINUE_SEARCH; /* Windows ends the program as it would without the report */
}
#endif

void crash_report_install(void) {
    if (g_installed) {
        return;
    }
    g_installed = 1;
    signal(SIGABRT, on_abort);
#ifdef _WIN32
    if (!SANITIZED) {
        SetUnhandledExceptionFilter(on_exception);
    }
#endif
}

void crash_report_thread(void) {
}

#endif

_Noreturn void crash_report_hang(unsigned seconds) {
    static Text text;

    add(&text, "\nFinal Mutiny stopped: the game hangs: no new frame for ");
    add_number(&text, seconds, 10, 1);
    add(&text, " seconds\n");
    print(&text);
#if defined(__linux__)
    if (g_installed) {
        add_where(&g_text);
        print(&g_text);
        print_threads();
    }
#endif
    /* Not exit(): it would wait for a thread that hangs while it prints, and so could fflush(stdout). A program that
     * wants its output whole flushes it before. */
    _Exit(1);
}
