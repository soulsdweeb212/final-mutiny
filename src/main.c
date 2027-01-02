/* Final Mutiny. This file makes two programs, which link different game files and variables (the decompilation's sets
 * "boot" and "match"), so each one runs only its own modes:
 * - final-mutiny (FM_BOOT), the game. Started with no developer option, it is the player's launch: the game from its
 *   archive, which the first launch writes from the player's ROM (src/first_launch.h), from a natural boot in a window
 *   until the window is closed. With --dev-boot FRAMES it is the developer boot, the same game from the ROM for FRAMES
 *   frames (src/dev/dev_boot.c).
 * - final-mutiny-match (built with game code, docs/GAME_CODE.md), the developer program: it finds the player's ROM,
 *   checks it and prints what it found, then loads the game's resources with the game's own loader (--res: only
 *   resource ID, and prints its first bytes), or with --dev-match plays matches without the menus
 *   (src/dev/dev_match.c).
 * A build without game code (CI) makes only final-mutiny, from this file without FM_BOOT: it checks the ROM.
 * Usage: USAGE, below. --extract FILE writes the game's archive (src/archive.h) from the ROM and stops; --archive
 * FILE takes the ROM image and the resources from that archive instead of the ROM, with any other option.
 * Exit codes: 0 the supported ROM, and the matches passed their checks (the boot drew its frames, the game ran until
 * its window was closed); 1 no ROM found, not an N64 ROM, an archive that cannot be opened or written, wrong arguments,
 * or a match, a boot or the game that failed; 2 an N64 ROM, but not the supported one; 77 --dev-match, --dev-boot or
 * --extract without a ROM (or --archive naming no file), or a match or a boot without a screen or OpenGL for its
 * window, which CTest reports as a skipped test.
 * Adapted from Turnbuckle Dive's src/main.c (MIT, Copyright (c) 2026 soulsdweeb212). */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio/sound.h"
#include "audio/sound_dump.h"
#include "console_log.h"
#include "crash_report.h"
#include "dev/dev_boot.h"
#include "dev/dev_match.h"
#include "game.h"
#include "restart.h"
#include "rom.h"
#ifdef FM_ARCHIVE
#include "archive.h"
#endif
#ifdef FM_PLAYER_LAUNCH
#include "dev/match_window.h"
#include "first_launch.h"
#endif
#ifdef FM_GAME_CODE
#include "resources.h"
#endif
#if defined(FM_MATCH) || defined(FM_BOOT)
#include "game_vars.h"
#endif

#ifndef FM_VERSION
#define FM_VERSION "dev"
#endif
#define VERSION_LINE_BYTES 128
#define RESET_LINE_BYTES 64
#define LAST_DRAW_GROUP 7 /* src/draw_switches.h */

static const char USAGE[] =
    "Usage: final-mutiny [--headless --frames N] [--no-splash] [ROM]\n"
    "       final-mutiny --extract FILE [ROM]\n"
    "       final-mutiny[-match] --archive FILE [any other option, in place of the ROM]\n"
    "       final-mutiny --dev-boot FRAMES [--headless] [--full-speed] [--no-splash] [--no-idle-randoms]\n"
    "                    [--res-log FILE] [--error-log FILE] [--save-file FILE] [--seed-log FILE]\n"
    "                    [--hand-over FILE] [--seed-at-menus SEED] [--sound-log FILE]\n"
    "                    [--pad-script FILE] [--record-pads FILE] [--replay-pads FILE] [--random-pads SEED]\n"
    "                    [--capture FOLDER --capture-frames N,N-N,...] [--sound-wav FILE] [ROM]\n"
    "       final-mutiny-match [--res ID] [ROM]\n"
    "       final-mutiny-match --sound-dump FOLDER [ROM]\n"
    "       final-mutiny-match --dev-match [--headless] [--seed N] [--matches N] [--match-file FILE]\n"
    "                    [--random-pads SEED] [--frame-cap N] [--stop-after N] [--no-idle-randoms] [--full-speed]\n"
    "                    [--match-log FILE] [--men-log FILE] [--res-log FILE]\n"
    "                    [--players N] [--pad-script FILE] [--pad-bot SEED] [--record-pads FILE] [--replay-pads FILE]\n"
    "                    [--capture FOLDER --capture-frames N,N-N,...] [--sound-wav FILE]\n"
    "                    [--hide-group N]... [--hide-hud] [ROM]\n"
    "With no developer option, final-mutiny starts the game in its window, from its archive, which the first launch\n"
    "writes from the ROM; --headless runs it without the window for N frames (--frames N), for the tests.\n"
    "--no-splash boots with the original's logos, whatever F1's Enhancements, Boot says.\n"
    "--hide-group N leaves a draw group out of the picture (0 the arena, 3 the ring posts and the cage, 4 the men and\n"
    "ropes, 1 and 2 the men at the ropes, 5 the HUD and more, 6 the ring mat), and --hide-hud the HUD alone; the match\n"
    "plays the same.\n";

/* Reads a resource id written in hex with 0x (0x4C02) or in decimal (19458). Returns 0 if the text is not one. */
static uint32_t parse_res_id(const char *text) {
    int base = 10;
    char *end;
    unsigned long value;

    if (text[0] == '0' && (text[1] == 'x' || text[1] == 'X')) {
        base = 16;
        text += 2;
    }
    /* strtoul would also accept leading spaces and a minus sign. */
    if (!isxdigit((unsigned char)text[0])) {
        return 0;
    }
    value = strtoul(text, &end, base);
    if (*end != '\0' || value > GAME_RES_COUNT) {
        return 0;
    }
    return (uint32_t)value;
}

#ifdef FM_ARCHIVE
static int file_exists(const char *path) {
    FILE *f = fopen(path, "rb");

    if (f == NULL) {
        return 0;
    }
    fclose(f);
    return 1;
}
#endif

#if defined(FM_GAME_CODE) && !defined(FM_BOOT)
/* Runs the game's own ROM loader, compiled from the decompilation, on the checked ROM: with res_id 0 it loads every
 * resource and prints a summary, else only resource res_id, and prints its size and first bytes. A breakpoint in the
 * decompilation's src/main/func_80003D64.c (the game's LZSS unpacker) stops in here for each compressed one. */
static void run_game_loader(const Rom *rom, uint32_t res_id) {
    GameResDesc desc;
    uint8_t *buf;

    rom_attach(rom);
#ifdef FM_MATCH
    /* This program has every function of the match, whose addresses are in the game's variables. */
    game_vars_use_functions(game_var_functions, game_var_function_count);
#endif
    res_init();
    if (res_id != 0) {
        int i, shown;

        buf = res_load(res_id, &desc);
        printf("Loaded: resource 0x%04X (%u), %d bytes", res_id, res_id, (int)desc.size);
        if (desc.packed > 0) {
            printf(", unpacked from %d bytes at ROM 0x%07X\n", (int)desc.packed, desc.start);
        } else {
            printf(", copied from ROM 0x%07X\n", desc.start);
        }
        shown = desc.size < 16 ? (int)desc.size : 16;
        printf("Bytes:  ");
        for (i = 0; i < shown; i++) {
            printf("%02X%s", buf[i], i + 1 < shown ? " " : "");
        }
        printf("%s\n", desc.size > 16 ? " ..." : "");
        free(buf);
    } else {
        uint32_t id, compressed = 0;
        unsigned long long bytes = 0;

        for (id = 1; id <= GAME_RES_COUNT; id++) {
            buf = res_load(id, &desc);
            if (desc.packed > 0) {
                compressed++;
            }
            bytes += (unsigned long long)desc.size;
            free(buf);
        }
        printf("Loaded: %u resources with the game's loader, %u of them compressed, %llu bytes\n", GAME_RES_COUNT,
               compressed, bytes);
    }
    res_shutdown();
    rom_attach(NULL);
}
#endif

/* Reads a number, in decimal or in hex with 0x, after the option argv[*i] and moves *i to it. Returns 0 if there is
 * none or if it is smaller than least. */
static int option_number(int argc, char **argv, int *i, uint32_t least, uint32_t *value) {
    const char *text = *i + 1 < argc ? argv[*i + 1] : "";
    const int hex = text[0] == '0' && (text[1] == 'x' || text[1] == 'X');
    char *end;
    unsigned long long number;

    if (!isdigit((unsigned char)text[0])) {
        fprintf(stderr, "%s: a number must follow\n", argv[*i]);
        return 0;
    }
    number = strtoull(text, &end, hex ? 16 : 10);
    if (*end != '\0' || number < least || number > UINT32_MAX) {
        fprintf(stderr, "%s %s: a number from %u to %u must follow, in decimal or in hex such as 0x4C02\n", argv[*i],
                text, least, UINT32_MAX);
        return 0;
    }
    *value = (uint32_t)number;
    (*i)++;
    return 1;
}

/* Reads one option of the developer match at argv[*i] and moves *i to its last word. Returns 1, 0 if argv[*i] is no
 * such option, or -1 if something is wrong with it. */
static int match_option(int argc, char **argv, int *i, DevMatchOptions *match, int *players) {
    const char *option = argv[*i];
    const char **text = NULL;

    if (strcmp(option, "--full-speed") == 0) {
        match->full_speed = 1;
        return 1;
    }
    if (strcmp(option, "--no-idle-randoms") == 0) {
        match->no_idle_random = 1;
        return 1;
    }
    if (strcmp(option, "--hide-hud") == 0) {
        match->hide_hud = 1;
        return 1;
    }
    if (strcmp(option, "--hide-group") == 0) {
        uint32_t group = 0;

        if (!option_number(argc, argv, i, 0, &group)) {
            return -1;
        }
        if (group > LAST_DRAW_GROUP) {
            fprintf(stderr, "--hide-group %u: from 0 to %d\n", group, LAST_DRAW_GROUP);
            return -1;
        }
        match->hide_groups |= 1u << group;
        return 1;
    }
    if (strcmp(option, "--seed") == 0) {
        match->has_seed = 1;
        return option_number(argc, argv, i, 0, &match->seed) ? 1 : -1;
    }
    if (strcmp(option, "--matches") == 0) {
        return option_number(argc, argv, i, 1, &match->matches) ? 1 : -1;
    }
    if (strcmp(option, "--players") == 0) {
        if (!option_number(argc, argv, i, 0, &match->players)) {
            return -1;
        }
        if (match->players > 4) {
            fprintf(stderr, "--players %u: from 0 to 4\n", match->players);
            return -1;
        }
        *players = 1;
        return 1;
    }
    if (strcmp(option, "--pad-bot") == 0) {
        return option_number(argc, argv, i, 1, &match->pad_bot) ? 1 : -1;
    }
    if (strcmp(option, "--random-pads") == 0) {
        return option_number(argc, argv, i, 1, &match->random_pads) ? 1 : -1;
    }
    if (strcmp(option, "--frame-cap") == 0) {
        return option_number(argc, argv, i, 1, &match->frame_cap) ? 1 : -1;
    }
    if (strcmp(option, "--stop-after") == 0) {
        return option_number(argc, argv, i, 1, &match->stop_after) ? 1 : -1;
    }
    if (strcmp(option, "--hold") == 0) { /* for the tests (src/dev/dev_match.c), so it is not in USAGE */
        return option_number(argc, argv, i, 1, &match->hold) ? 1 : -1;
    }
    if (strcmp(option, "--frame-rate") == 0) { /* for the tests (src/frame_blend.h), so it is not in USAGE either */
        if (!option_number(argc, argv, i, 1, &match->frame_rate)) {
            return -1;
        }
        if (match->frame_rate != 30 && match->frame_rate != 60) {
            fprintf(stderr, "--frame-rate %u: 30 or 60\n", match->frame_rate);
            return -1;
        }
        return 1;
    }
    if (strcmp(option, "--match-file") == 0) {
        text = &match->match_file;
    } else if (strcmp(option, "--match-log") == 0) {
        text = &match->match_log;
    } else if (strcmp(option, "--men-log") == 0) {
        text = &match->men_log;
    } else if (strcmp(option, "--draw-log") == 0) { /* for the tests (src/dev/draw_log.h), so it is not in USAGE */
        text = &match->draw_log;
    } else if (strcmp(option, "--res-log") == 0) {
        text = &match->res_log;
    } else if (strcmp(option, "--record-pads") == 0) {
        text = &match->record_pads;
    } else if (strcmp(option, "--replay-pads") == 0) {
        text = &match->replay_pads;
    } else if (strcmp(option, "--pad-script") == 0) {
        text = &match->pad_script;
    } else if (strcmp(option, "--capture") == 0) {
        text = &match->capture;
    } else if (strcmp(option, "--capture-frames") == 0) {
        text = &match->capture_frames;
    } else if (strcmp(option, "--fault") == 0) { /* for the tests (src/dev/dev_match.c), so it is not in USAGE */
        text = &match->fault;
    } else if (strcmp(option, "--window-command") == 0) { /* for the tests, so it is not in USAGE either */
        text = &match->window_command;
    } else {
        return 0;
    }
    if (*i + 1 >= argc || strncmp(argv[*i + 1], "--", 2) == 0) {
        fprintf(stderr, "%s: a name must follow\n", option);
        return -1;
    }
    *text = argv[++*i];
    return 1;
}

/* The developer boot's options from those that the command line gave (match_option reads both modes' options into
 * a DevMatchOptions). Returns 0, after saying why, if one of them is the developer match's alone. */
static int boot_options(const DevMatchOptions *match, int players, uint32_t frames, int headless,
                        DevBootOptions *boot) {
    /* The boot knows these planted faults, for the tests: the developer match's crash, a stop by port_fatal, a stop in
     * the middle of writing the save file, --logos-check one frame early, the game's song requests let through while
     * the Sound Player holds the songs, a Reset that starts nothing, a splash that hands over at the JAKKS logo, and a
     * game's heap without the bytes that follow each block. */
    const int boot_fault = match->fault != NULL &&
                           (strcmp(match->fault, "crash") == 0 || strcmp(match->fault, "fatal") == 0 ||
                            strcmp(match->fault, "save-write") == 0 || strcmp(match->fault, "logos-end-early") == 0 ||
                            strcmp(match->fault, "song-hold") == 0 || strcmp(match->fault, "reset-no-restart") == 0 ||
                            strcmp(match->fault, "splash-ends-on-jakks") == 0 ||
                            strcmp(match->fault, "heap-exact") == 0);
    const int match_only = match->match_file != NULL || match->matches != 0 || match->has_seed ||
                           match->frame_cap != 0 || match->stop_after != 0 || match->match_log != NULL ||
                           match->men_log != NULL || players || match->pad_bot != 0 || match->hold != 0 ||
                           match->window_command != NULL || match->hide_groups != 0 || match->hide_hud ||
                           match->draw_log != NULL ||
                           (match->fault != NULL && !boot_fault);

    if (match_only) {
        fprintf(stderr, "--dev-boot takes --headless, --full-speed, --no-idle-randoms, --res-log, --error-log, "
                        "--save-file, --seed-log, --hand-over, --seed-at-menus, --sound-log, --pad-script, --record-pads, "
                        "--replay-pads, --random-pads, --fault crash, fatal, save-write, song-hold, reset-no-restart, "
                        "splash-ends-on-jakks or heap-exact, --capture, --capture-frames, --no-splash and "
                        "--window-commands; the others are the developer match's\n");
        return 0;
    }
    if ((match->replay_pads != NULL) + (match->pad_script != NULL) > 1) {
        fprintf(stderr, "--replay-pads and --pad-script each give the pads: one of them at most\n");
        return 0;
    }
    if (match->replay_pads != NULL && match->random_pads != 0) {
        fprintf(stderr, "--replay-pads gives all four controllers, and --random-pads too: one of them at most\n");
        return 0;
    }
    memset(boot, 0, sizeof(*boot));
    boot->frames = frames;
    boot->window = !headless;
    boot->full_speed = match->full_speed;
    boot->no_idle_random = match->no_idle_random;
    boot->res_log = match->res_log;
    boot->record_pads = match->record_pads;
    boot->replay_pads = match->replay_pads;
    boot->pad_script = match->pad_script;
    boot->capture = match->capture;
    boot->capture_frames = match->capture_frames;
    boot->random_pads = match->random_pads;
    boot->frame_rate = match->frame_rate;
    boot->fault = boot_fault ? match->fault : NULL;
    return 1;
}

#ifdef FM_PLAYER_LAUNCH
/* The player's windowed launch writes what it prints to CONSOLE_LOG in the game's folder (src/console_log.h). The game
 * runs without it when it cannot be written. */
#define CONSOLE_LOG "logs/final-mutiny.log"

static void open_console_log(void) {
    char path[1024];

    if (!match_window_app_path(CONSOLE_LOG, path, sizeof(path))) {
        printf("The log: the path of %s in the game's folder is too long; the game runs without it\n", CONSOLE_LOG);
        return;
    }
    if (!console_log_open(path, FM_VERSION)) {
        printf("The log %s\n", console_log_error());
        printf("The game runs without its log\n");
        return;
    }
    printf("Log: %s\n", path);
}
#endif

static void print_reset_count(void) {
    char line[RESET_LINE_BYTES];

    if (restart_count() == 0) {
        return;
    }
    snprintf(line, sizeof(line), "reset: started again by Reset (%u so far)", restart_count());
    /* Printed before the player's launch can open its log, which then gets it after its header. */
    console_log_print_line(stdout, line);
}

int main(int argc, char **argv) {
    const char *rom_arg = NULL;
    const char *error_log = NULL; /* --error-log FILE */
    const char *save_file = NULL; /* --save-file FILE */
    const char *seed_log = NULL;  /* --seed-log FILE */
    const char *hand_over = NULL; /* --hand-over FILE */
    const char *sound_dump_dir = NULL; /* --sound-dump FOLDER */
    const char *sound_wav = NULL;      /* --sound-wav FILE */
    const char *sound_log = NULL; /* --sound-log FILE */
    const char *window_commands = NULL; /* --window-commands TEXT, for the tests (src/dev/dev_boot.h) */
    const char *archive_arg = NULL; /* --archive FILE: the game's archive instead of the ROM */
    const char *extract_arg = NULL; /* --extract FILE: write the game's archive from the ROM and stop */
    int has_menus_seed = 0;       /* --seed-at-menus SEED */
    int no_splash = 0;            /* --no-splash */
    int force_splash = 0;         /* --force-splash, for the tests */
    const char *splash_picture = NULL; /* --splash-picture FILE, for the tests */
    int logos_check = 0;          /* --logos-check, for the tests */
    uint32_t menus_seed = 0;
    DevMatchOptions match;
    DevBootOptions boot;
    int dev_match = 0;
    int dev_boot = 0;
    uint32_t boot_frames = 0;
    int headless = 0;
    uint32_t play_frames = 0; /* --frames N: the player's game stops after N frames, for the tests */
    int play = 0;             /* the player's launch: final-mutiny with no developer option */
    int players = 0; /* --players was given */
    int match_options = 0;
    int result = 0;
    char version_line[VERSION_LINE_BYTES];
    const char *path;
    uint32_t res_id = 0;
    RomStatus status;
    Rom rom;
    int i;

    restart_remember_command(argc, argv);
    crash_report_install();
    print_reset_count();
    memset(&match, 0, sizeof(match));
    for (i = 1; i < argc; i++) {
        int got = match_option(argc, argv, &i, &match, &players);

        if (got < 0) {
            return 1;
        }
        if (got > 0) {
            match_options = 1;
            continue;
        }
        if (strcmp(argv[i], "--archive") == 0 && i + 1 < argc) {
            archive_arg = argv[++i];
        } else if (strcmp(argv[i], "--extract") == 0 && i + 1 < argc) {
            extract_arg = argv[++i];
        } else if (strcmp(argv[i], "--headless") == 0) {
            /* In every program and mode: the player's launch takes it too, for the tests (rom_missing). */
            headless = 1;
        } else if (strcmp(argv[i], "--frames") == 0) {
            if (!option_number(argc, argv, &i, 1, &play_frames)) {
                return 1;
            }
        } else if (strcmp(argv[i], "--res") == 0 && i + 1 < argc) {
            res_id = parse_res_id(argv[++i]);
            if (res_id == 0) {
                fprintf(stderr, "--res %s: a resource id is 1 to %u, in decimal or in hex such as 0x4C02\n", argv[i],
                        GAME_RES_COUNT);
                return 1;
            }
#ifndef FM_GAME_CODE
            fprintf(stderr, "--res: this build has no game code (docs/GAME_CODE.md says how to build it)\n");
            return 1;
#endif
#ifdef FM_BOOT
            fprintf(stderr, "--res: final-mutiny-match loads single resources; this program is the game\n");
            return 1;
#endif
        } else if (strcmp(argv[i], "--error-log") == 0 && i + 1 < argc) {
            error_log = argv[++i];
        } else if (strcmp(argv[i], "--save-file") == 0 && i + 1 < argc) {
            save_file = argv[++i];
        } else if (strcmp(argv[i], "--seed-log") == 0 && i + 1 < argc) {
            seed_log = argv[++i];
        } else if (strcmp(argv[i], "--hand-over") == 0 && i + 1 < argc) {
            hand_over = argv[++i];
        } else if (strcmp(argv[i], "--sound-dump") == 0 && i + 1 < argc) {
            sound_dump_dir = argv[++i];
        } else if (strcmp(argv[i], "--sound-wav") == 0 && i + 1 < argc) {
            sound_wav = argv[++i];
        } else if (strcmp(argv[i], "--sound-log") == 0 && i + 1 < argc) {
            sound_log = argv[++i];
        } else if (strcmp(argv[i], "--window-commands") == 0 && i + 1 < argc) { /* for the tests: not in USAGE */
            window_commands = argv[++i];
        } else if (strcmp(argv[i], "--seed-at-menus") == 0) {
            if (!option_number(argc, argv, &i, 0, &menus_seed)) {
                return 1;
            }
            has_menus_seed = 1;
        } else if (strcmp(argv[i], "--no-splash") == 0) {
            no_splash = 1;
        } else if (strcmp(argv[i], "--force-splash") == 0) { /* for the tests (src/dev/dev_boot.h), not in USAGE */
            force_splash = 1;
        } else if (strcmp(argv[i], "--splash-picture") == 0 && i + 1 < argc) { /* for the tests too */
            splash_picture = argv[++i];
        } else if (strcmp(argv[i], "--logos-check") == 0) { /* for the tests too */
            logos_check = 1;
        } else if (strcmp(argv[i], "--dev-match") == 0) {
            dev_match = 1;
        } else if (strcmp(argv[i], "--dev-boot") == 0) {
            if (!option_number(argc, argv, &i, 0, &boot_frames)) {
                return 1;
            }
            dev_boot = 1;
        } else if (strncmp(argv[i], "--", 2) == 0 || rom_arg != NULL) {
            fputs(USAGE, stderr);
            return 1;
        } else {
            rom_arg = argv[i];
        }
    }
    if (((error_log != NULL || save_file != NULL || seed_log != NULL || hand_over != NULL || sound_log != NULL ||
          window_commands != NULL || has_menus_seed) &&
         !dev_boot) ||
        (match_options && !dev_match && !dev_boot) ||
        ((dev_match || dev_boot) && res_id != 0) ||
        (sound_dump_dir != NULL && (dev_match || dev_boot || res_id != 0)) ||
        (sound_wav != NULL && !dev_match && !dev_boot) ||
        (dev_match && dev_boot) ||
        (play_frames != 0 && (dev_match || dev_boot || res_id != 0 || sound_dump_dir != NULL)) ||
        (extract_arg != NULL && (archive_arg != NULL || dev_match || dev_boot || res_id != 0 ||
                                 sound_dump_dir != NULL)) ||
        (archive_arg != NULL && rom_arg != NULL) ||
        ((force_splash || splash_picture != NULL || logos_check) && !dev_boot)) {
        fputs(USAGE, stderr);
        return 1;
    }
#ifndef FM_ARCHIVE
    if (archive_arg != NULL || extract_arg != NULL) {
        fprintf(stderr, "%s: this build has no game archive (it needs game code and LibUltraShip; docs/GAME_CODE.md)\n",
                archive_arg != NULL ? "--archive" : "--extract");
        return 1;
    }
#endif
    if (dev_boot) {
#if !defined(FM_BOOT) && defined(FM_GAME_CODE)
        fprintf(stderr, "--dev-boot: this program has the match's game files only; final-mutiny, built beside it, "
                        "runs the boot (docs/GAME_CODE.md)\n");
        return 1;
#elif !defined(FM_BOOT)
        fprintf(stderr, "--dev-boot: this build has no game code (docs/GAME_CODE.md says how to build it)\n");
        return 1;
#endif
#ifndef FM_WINDOW
        if (!headless) {
            fprintf(stderr, "--dev-boot: this build has no window (it was configured without FM_BUILD_HELLO); "
                            "--headless runs the boot without one\n");
            return 1;
        }
#endif
        if ((match.capture != NULL) != (match.capture_frames != NULL)) {
            fprintf(stderr, "--capture FOLDER and --capture-frames N,N,... belong together\n");
            return 1;
        }
        if (!boot_options(&match, players, boot_frames, headless, &boot)) {
            return 1;
        }
        boot.error_log = error_log;
        boot.save_file = save_file;
        boot.seed_log = seed_log;
        boot.hand_over = hand_over;
        boot.sound_log = sound_log;
        boot.window_commands = window_commands;
        boot.has_menus_seed = has_menus_seed;
        boot.menus_seed = menus_seed;
        boot.no_splash = no_splash;
        boot.force_splash = force_splash;
        boot.splash_picture = splash_picture;
        boot.logos_check = logos_check;
    }
    if (dev_match) {
#ifdef FM_BOOT
        fprintf(stderr, "--dev-match: this program is the game; final-mutiny-match, built beside it, plays the "
                        "developer match (docs/GAME_CODE.md)\n");
        return 1;
#endif
#ifndef FM_MATCH
        fprintf(stderr, "--dev-match: this build has no match (docs/GAME_CODE.md says how to build it)\n");
        return 1;
#endif
#ifndef FM_WINDOW
        if (!headless) {
            fprintf(stderr, "--dev-match: this build has no window (it was configured without FM_BUILD_HELLO); "
                            "--headless plays the match without one\n");
            return 1;
        }
#endif
        if ((match.capture != NULL) != (match.capture_frames != NULL)) {
            fprintf(stderr, "--capture FOLDER and --capture-frames N,N,... belong together\n");
            return 1;
        }
        match.window = !headless;
        if ((match.replay_pads != NULL) + (match.pad_script != NULL) + (match.pad_bot != 0) > 1) {
            fprintf(stderr, "--replay-pads, --pad-script and --pad-bot each give the pads: one of them at most\n");
            return 1;
        }
        /* One player in a window, or for the pad bot; without them the computer plays both. */
        if (!players) {
            match.players = match.window || match.pad_bot != 0 ? 1 : 0;
        } else if (match.pad_bot != 0 && match.players == 0) {
            fprintf(stderr, "--pad-bot plays the players' controllers, and --players 0 has none\n");
            return 1;
        }
    }
#ifdef FM_BOOT
    play = !dev_boot && sound_dump_dir == NULL && extract_arg == NULL;
#else
    if (play_frames != 0) {
        fprintf(stderr, "--frames: for the game, which final-mutiny starts with no developer option\n");
        return 1;
    }
#endif
    if (play) {
#ifndef FM_WINDOW
        if (!headless) {
            fprintf(stderr, "The game: this build has no window (it was configured without FM_BUILD_HELLO); "
                            "--headless --frames N runs it without one\n");
            return 1;
        }
#endif
        memset(&boot, 0, sizeof(boot));
        boot.frames = play_frames;
        boot.window = !headless;
        boot.play = 1;
        boot.no_splash = no_splash;
    }
    if (match.frame_rate != 0 && (headless || (!dev_boot && !dev_match))) {
        fprintf(stderr, "--frame-rate: for --dev-boot and --dev-match in a window\n");
        return 1;
    }
    if (no_splash && !dev_boot && !play) {
        fprintf(stderr, "--no-splash: for the game and --dev-boot, which boot it\n");
        return 1;
    }

    if (match.fault != NULL && strcmp(match.fault, "reset-no-restart") == 0) {
        restart_plant_fault();
    }

    snprintf(version_line, sizeof(version_line), "Final Mutiny %s", FM_VERSION);
    /* Printed before the player's launch can open its log, which then gets it after its header (src/console_log.h). */
    console_log_print_line(stdout, version_line);
#ifdef FM_ARCHIVE
    /* --archive: the ROM image comes from the game's archive (src/archive.h), and the game's loader takes each resource
     * from the archive's files. */
    if (archive_arg != NULL) {
        char why[512];

        if (archive_open(archive_arg, &rom, why, sizeof(why)) != 0) {
            fflush(stdout);
            fprintf(stderr, "Archive: %s\n", why);
            return (dev_match || dev_boot) && !file_exists(archive_arg) ? 77 : 1;
        }
        path = archive_arg;
        status = ROM_OK;
    } else
#endif
#ifdef FM_PLAYER_LAUNCH
    if (play) {
        /* The player's launch: the game's archive, written from the ROM on the first launch (src/first_launch.h). The
         * developer modes read the ROM itself. */
        first_launch_boxes(!headless);
        if (!first_launch_choose_folder()) {
            return 1; /* first_launch_choose_folder has told the player */
        }
        /* Opened before the ROM is read, so that the archive's writing and a missing ROM's reason are in it too. The
         * tests' headless launches write nothing in the folder. */
        if (!headless) {
            open_console_log();
        }
        status = first_launch_open(rom_arg, &rom, &path);
        if (path == NULL) {
            return 1; /* no ROM given and none found; first_launch_open said where to put it */
        }
    } else
#endif
    {
        path = rom_find(rom_arg);
        status = rom_load(path, &rom);
    }
    if (status != ROM_OK && status != ROM_WRONG_HASH) {
#ifdef FM_PLAYER_LAUNCH
        if (play) {
            char text[1024];

            snprintf(text, sizeof(text), "ROM %s: %s. Pass the path to your ROM as the first argument, or put it in "
                     "the program's folder.", path, rom_status_text(status));
            first_launch_tell(text);
            return 1;
        }
#endif
        /* stdout is buffered when it is not a terminal; flush it so messages keep their order. */
        fflush(stdout);
        fprintf(stderr, "ROM %s: %s\n", path, rom_status_text(status));
        fprintf(stderr, "Pass the path to your ROM as the first argument, or set FM_ROM.\n");
        return (dev_match || dev_boot || extract_arg != NULL) && status == ROM_NOT_FOUND ? 77 : 1;
    }
    printf("%s %s\n", rom.sparse ? "Archive:" : "ROM:    ", path);
    printf("Size:   %zu bytes (%zu MiB)\n", rom.size, rom.size >> 20);
    printf("Order:  %s\n", rom_order_text(rom.order));
    printf("Name:   %s\n", rom.name);
    printf("SHA-1:  %s\n", rom.sha1);
    if (status == ROM_WRONG_HASH) {
#ifdef FM_PLAYER_LAUNCH
        if (play) {
            char text[1024];

            snprintf(text, sizeof(text), "%s is not the supported ROM of No Mercy: its SHA-1 is %s, and the supported "
                     "ROM's is %s.", path, rom.sha1, FM_ROM_SHA1);
            first_launch_tell(text);
            rom_free(&rom);
            return 2;
        }
#endif
        fflush(stdout);
        fprintf(stderr, "This ROM is not supported. Expected SHA-1 %s.\n", FM_ROM_SHA1);
        rom_free(&rom);
        return 2;
    }
    printf("Status: supported ROM%s\n", rom.sparse ? ", from the game's archive" : "");
#ifdef FM_ARCHIVE
    if (extract_arg != NULL) {
        char why[512];
        const int written = archive_write(&rom, extract_arg, why, sizeof(why));

        if (written != 0) {
            fflush(stdout);
            fprintf(stderr, "Archive %s: %s\n", extract_arg, why);
        } else {
            printf("Archive: wrote %s\n", extract_arg);
        }
        rom_free(&rom);
        return written != 0;
    }
#endif
    /* The game's sound into a WAV file as it is made (src/audio/sound.h), when the run plays any. */
    if (sound_wav != NULL && sound_capture_start(sound_wav) != 0) {
#ifdef FM_ARCHIVE
        archive_close();
#endif
        rom_free(&rom);
        return 1;
    }
    if (sound_dump_dir != NULL) {
        result = sound_dump(rom.data, rom.size, sound_dump_dir);
    } else if (dev_match) {
#ifdef FM_MATCH
        result = dev_match_run(&rom, &match);
#endif
    } else if (play && headless && play_frames == 0) {
        /* After the ROM check, which rom_missing runs with --headless alone. */
        fflush(stdout);
        fprintf(stderr, "--headless runs the game without its window for the tests: --frames N says when it stops\n");
        result = 1;
    } else if (dev_boot || play) {
#ifdef FM_BOOT
        result = dev_boot_run(&rom, &boot);
#endif
#ifdef FM_PLAYER_LAUNCH
        if (play && result == 77) {
            first_launch_tell("The game cannot start: there is no screen to open its window on, or no OpenGL for it.");
            result = 1;
        } else if (play && play_frames == 0 && result != 0) {
            /* Without --frames (the tests' limit), the player's game fails only where its window cannot start. */
            first_launch_tell("The game cannot start: its window could not be opened. The log logs/final-mutiny.log in "
                              "the game's folder says why.");
        }
#endif
    } else {
#if defined(FM_GAME_CODE) && !defined(FM_BOOT)
        run_game_loader(&rom, res_id);
#endif
    }
    sound_capture_stop();
    sound_end();
#ifdef FM_ARCHIVE
    archive_close();
#endif
    rom_free(&rom);
#ifdef FM_PLAYER_LAUNCH
    console_log_close();
#endif
    if (restart_asked()) {
        result = restart_program(result);
    }
    return result;
}
