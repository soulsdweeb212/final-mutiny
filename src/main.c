/* Final Mutiny. The program finds the player's ROM, checks it, and prints what it found; in a build with
 * game code (docs/GAME_CODE.md) it then loads the game's resources with the game's own loader, or with --dev-match
 * plays matches without the menus (src/dev/dev_match.c).
 * The same file makes final-mutiny-boot (FM_BOOT), the developer boot: with --dev-boot FRAMES it starts the game from
 * its main loop, as the N64 does (src/dev/dev_boot.c). The two programs link different game files and variables (the
 * decompilation's sets "match" and "devboot"), so each one runs only its own mode.
 * Usage: USAGE, below. --res loads only resource ID and prints its first bytes.
 * Exit codes: 0 the supported ROM, and the matches passed their checks (the boot drew its frames); 1 no ROM found, not
 * an N64 ROM, wrong arguments, or a match or a boot that failed; 2 an N64 ROM, but not the supported one; 77
 * --dev-match or --dev-boot without a ROM, or without a screen or OpenGL for its window, which CTest reports as a
 * skipped test.
 * Adapted from Turnbuckle Dive's src/main.c (MIT, Copyright (c) 2026 soulsdweeb212). */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio/sound.h"
#include "audio/sound_dump.h"
#include "crash_report.h"
#include "dev/dev_boot.h"
#include "dev/dev_match.h"
#include "game.h"
#include "rom.h"
#ifdef FM_GAME_CODE
#include "resources.h"
#endif
#if defined(FM_MATCH) || defined(FM_BOOT)
#include "game_vars.h"
#endif

#ifndef FM_VERSION
#define FM_VERSION "dev"
#endif

static const char USAGE[] =
    "Usage: final-mutiny [--res ID] [ROM]\n"
    "       final-mutiny --sound-dump FOLDER [ROM]\n"
    "       final-mutiny --dev-match [--headless] [--seed N] [--matches N] [--match-file FILE] [--random-pads SEED]\n"
    "                    [--frame-cap N] [--stop-after N] [--no-idle-randoms] [--full-speed]\n"
    "                    [--match-log FILE] [--men-log FILE] [--res-log FILE]\n"
    "                    [--players N] [--pad-script FILE] [--pad-bot SEED] [--record-pads FILE] [--replay-pads FILE]\n"
    "                    [--capture FOLDER --capture-frames N,N-N,...] [--sound-wav FILE] [ROM]\n"
    "       final-mutiny-boot --dev-boot FRAMES [--headless] [--full-speed] [--no-idle-randoms] [--res-log FILE]\n"
    "                    [--error-log FILE] [--save-file FILE] [--seed-log FILE] [--hand-over FILE]\n"
    "                    [--seed-at-menus SEED] [--sound-log FILE]\n"
    "                    [--pad-script FILE] [--record-pads FILE] [--replay-pads FILE] [--random-pads SEED]\n"
    "                    [--capture FOLDER --capture-frames N,N-N,...] [--sound-wav FILE] [ROM]\n";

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
static int match_option(int argc, char **argv, int *i, DevMatchOptions *match, int *headless, int *players) {
    const char *option = argv[*i];
    const char **text = NULL;

    if (strcmp(option, "--headless") == 0) {
        *headless = 1;
        return 1;
    }
    if (strcmp(option, "--full-speed") == 0) {
        match->full_speed = 1;
        return 1;
    }
    if (strcmp(option, "--no-idle-randoms") == 0) {
        match->no_idle_random = 1;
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
    if (strcmp(option, "--match-file") == 0) {
        text = &match->match_file;
    } else if (strcmp(option, "--match-log") == 0) {
        text = &match->match_log;
    } else if (strcmp(option, "--men-log") == 0) {
        text = &match->men_log;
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
    /* The boot knows three planted faults, for the tests: the developer match's crash, a stop by port_fatal, and a stop
     * in the middle of writing the save file. */
    const int boot_fault = match->fault != NULL &&
                           (strcmp(match->fault, "crash") == 0 || strcmp(match->fault, "fatal") == 0 ||
                            strcmp(match->fault, "save-write") == 0);
    const int match_only = match->match_file != NULL || match->matches != 0 || match->has_seed ||
                           match->frame_cap != 0 || match->stop_after != 0 || match->match_log != NULL ||
                           match->men_log != NULL || players || match->pad_bot != 0 || match->hold != 0 ||
                           (match->fault != NULL && !boot_fault);

    if (match_only) {
        fprintf(stderr, "--dev-boot takes --headless, --full-speed, --no-idle-randoms, --res-log, --error-log, "
                        "--save-file, --seed-log, --hand-over, --seed-at-menus, --sound-log, --pad-script, --record-pads, "
                        "--replay-pads, --random-pads, --fault crash, fatal or save-write, --capture and "
                        "--capture-frames; the others are the developer match's\n");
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
    boot->fault = boot_fault ? match->fault : NULL;
    return 1;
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
    int has_menus_seed = 0;       /* --seed-at-menus SEED */
    uint32_t menus_seed = 0;
    DevMatchOptions match;
    DevBootOptions boot;
    int dev_match = 0;
    int dev_boot = 0;
    uint32_t boot_frames = 0;
    int headless = 0;
    int players = 0; /* --players was given */
    int match_options = 0;
    int result = 0;
    const char *path;
    uint32_t res_id = 0;
    RomStatus status;
    Rom rom;
    int i;

    crash_report_install();
    memset(&match, 0, sizeof(match));
    for (i = 1; i < argc; i++) {
        int got = match_option(argc, argv, &i, &match, &headless, &players);

        if (got < 0) {
            return 1;
        }
        if (got > 0) {
            match_options = 1;
            continue;
        }
        if (strcmp(argv[i], "--res") == 0 && i + 1 < argc) {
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
            fprintf(stderr, "--res: final-mutiny loads single resources; this program is the developer boot\n");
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
        } else if (strcmp(argv[i], "--seed-at-menus") == 0) {
            if (!option_number(argc, argv, &i, 0, &menus_seed)) {
                return 1;
            }
            has_menus_seed = 1;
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
          has_menus_seed) &&
         !dev_boot) ||
        (match_options && !dev_match && !dev_boot) ||
        ((dev_match || dev_boot) && res_id != 0) ||
        (sound_dump_dir != NULL && (dev_match || dev_boot || res_id != 0)) ||
        (sound_wav != NULL && !dev_match && !dev_boot) ||
        (dev_match && dev_boot)) {
        fputs(USAGE, stderr);
        return 1;
    }
    if (dev_boot) {
#ifndef FM_BOOT
        fprintf(stderr, "--dev-boot: this program has the match's game files only; final-mutiny-boot, built beside it, "
                        "runs the boot (docs/GAME_CODE.md)\n");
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
        boot.has_menus_seed = has_menus_seed;
        boot.menus_seed = menus_seed;
    }
    if (dev_match) {
#ifdef FM_BOOT
        fprintf(stderr, "--dev-match: this program is the developer boot; final-mutiny plays the developer match\n");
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
    path = rom_find(rom_arg);

    printf("Final Mutiny %s\n", FM_VERSION);
    status = rom_load(path, &rom);
    if (status != ROM_OK && status != ROM_WRONG_HASH) {
        /* stdout is buffered when it is not a terminal; flush it so messages keep their order. */
        fflush(stdout);
        fprintf(stderr, "ROM %s: %s\n", path, rom_status_text(status));
        fprintf(stderr, "Pass the path to your ROM as the first argument, or set FM_ROM.\n");
        return (dev_match || dev_boot) && status == ROM_NOT_FOUND ? 77 : 1;
    }
    printf("ROM:    %s\n", path);
    printf("Size:   %zu bytes (%zu MiB)\n", rom.size, rom.size >> 20);
    printf("Order:  %s\n", rom_order_text(rom.order));
    printf("Name:   %s\n", rom.name);
    printf("SHA-1:  %s\n", rom.sha1);
    if (status == ROM_WRONG_HASH) {
        fflush(stdout);
        fprintf(stderr, "This ROM is not supported. Expected SHA-1 %s.\n", FM_ROM_SHA1);
        rom_free(&rom);
        return 2;
    }
    printf("Status: supported ROM\n");
    /* The game's sound into a WAV file as it is made (src/audio/sound.h), when the run plays any. */
    if (sound_wav != NULL && sound_capture_start(sound_wav) != 0) {
        rom_free(&rom);
        return 1;
    }
    if (sound_dump_dir != NULL) {
        result = sound_dump(rom.data, rom.size, sound_dump_dir);
    } else if (dev_match) {
#ifdef FM_MATCH
        result = dev_match_run(&rom, &match);
#endif
    } else if (dev_boot) {
#ifdef FM_BOOT
        result = dev_boot_run(&rom, &boot);
#endif
    } else {
#if defined(FM_GAME_CODE) && !defined(FM_BOOT)
        run_game_loader(&rom, res_id);
#endif
    }
    sound_capture_stop();
    sound_end();
    rom_free(&rom);
    return result;
}
