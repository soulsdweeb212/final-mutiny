/* The port's versions of the Nintendo functions for saving: the cartridge's flash chip, the Controller Pak and the
 * Transfer Pak (the Game Boy pak). The developer boot calls them: overlay 1 reads the save from the flash at the start
 * of the front end, writes it when the options change, and looks for paks on its pak screens. The decompilation's
 * notes of wave B1 (group g2) list each call and what the game expects of it.
 *
 * The flash chip: 0x400 pages of 0x80 bytes, in 8 sectors of 0x80 pages. An erased byte reads 0xFF, and a write can
 * only clear bits, as on the real chip. A transfer from or to the chip ends with a message to the queue the game gives
 * (the game waits for it with osRecvMesg); here the transfer is done at once and the message sent before the function
 * returns. With a blank flash the game finds no save of its own, erases the whole chip, writes a new header page and
 * fills the save with its defaults (func_80004C28, func_80004CE4, func_800E49FC_ovl1).
 *
 * The save file (step 17, decided by the user 2026-12-24): the chip is kept in one file, its 128 KiB in the N64's byte
 * order, which is how the game's code hands the bytes over (the decompilation turns the numbers of each page on the
 * way, func_80004054 and func_80004148). So the file is the original's flash byte for byte after the same actions,
 * and an emulator's save can be read in. Project64's .fla keeps each 32-bit word with its 4 bytes the other way round,
 * and only up to the last page written: game_saves_use_file takes such a file and turns it round, after keeping a copy
 * of it. The file is read once, before the game runs, and written whole after the game has written to the chip or
 * erased it, as Turnbuckle Dive keeps its SRAM (game_sdk.c's game_sdk_sram_file and sram_write_file): through a new
 * file that then takes the old one's place. Without a file the chip is blank at each start and lives in memory only.
 *
 * The Controller Pak and the Transfer Pak answer "no pak", and the game shows its own message (decided for step 16,
 * 2026-12-15; the Controller Pak's file comes later, D15).
 *
 * The functions keep the decompilation's names, with libultra's names beside them (its docs/sdk_functions.md has the
 * evidence for each).
 * The save file's reading and writing adapted from Turnbuckle Dive's src/game_sdk.c (MIT, Copyright (c) 2026
 * soulsdweeb212). */
#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L /* fileno, fsync */
#endif
#include <errno.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "error_log.h"
#include "game.h"
#include "game_sdk.h"

#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif

/* ---- The flash chip ---- */

#define FLASH_PAGE_BYTES 0x80
#define FLASH_PAGES 0x400
#define FLASH_SECTOR_PAGES 0x80
#define FLASH_ERASED 0xFF
#define FLASH_BYTES (FLASH_PAGES * FLASH_PAGE_BYTES)

/* The whole chip, and its page buffer: osFlashWriteBuffer fills it, osFlashWriteArray writes it into a page. */
static uint8_t g_flash[FLASH_PAGES][FLASH_PAGE_BYTES];
static uint8_t g_flash_buffer[FLASH_PAGE_BYTES];
static int g_flash_ready;        /* 0 until the chip has been erased once, at the program's first flash call or when
                                  * the save file is read */
static uint32_t g_flash_changes; /* the writes and erases the game has made since the program started */

/* The chip is blank when the program starts, as a new cartridge's, unless the save file gave it its bytes. */
static void flash_start(void) {
    if (!g_flash_ready) {
        memset(g_flash, FLASH_ERASED, sizeof(g_flash));
        memset(g_flash_buffer, FLASH_ERASED, sizeof(g_flash_buffer));
        g_flash_ready = 1;
    }
}

static void check_page(const char *function, int32_t page, int32_t count) {
    if (page < 0 || count < 0 || page + count > FLASH_PAGES) {
        port_fatal("%s: pages 0x%X to 0x%X, where the flash has 0x%X", function, (int)page, (int)(page + count),
                   FLASH_PAGES);
    }
}

/* A transfer has ended: the game's queue gets its message, as the N64's interrupt sends it. */
static void transfer_done(void *mq) {
    func_80036E00(mq, 0, 0);
}

/* osFlashInit: sets the chip up and returns the cartridge handle the other calls use. The game ignores it. */
void *func_8002FED0(void) {
    flash_start();
    return g_flash;
}

/* osFlashAllErase: erases every page. 0: done. */
int32_t func_800300E0(void) {
    flash_start();
    memset(g_flash, FLASH_ERASED, sizeof(g_flash));
    g_flash_changes++;
    return 0;
}

/* osFlashSectorErase: erases the sector of 0x80 pages that page lies in. 0: done. The game declares the page as a
 * 16-bit number in one file, so only those bits count. */
int32_t func_80030220(int32_t page) {
    const int32_t number = (uint16_t)page;
    const int32_t first = number - number % FLASH_SECTOR_PAGES;

    flash_start();
    check_page("func_80030220 (osFlashSectorErase)", first, FLASH_SECTOR_PAGES);
    memset(g_flash[first], FLASH_ERASED, FLASH_SECTOR_PAGES * FLASH_PAGE_BYTES);
    g_flash_changes++;
    return 0;
}

/* osFlashWriteBuffer: copies one page's bytes from dram into the chip's page buffer and sends mq its message. 0: done
 * (func_80004054 calls it again until it answers 0). */
int32_t func_80030370(void *mb, int32_t priority, void *dram, void *mq) {
    (void)mb;
    (void)priority;
    flash_start();
    memcpy(g_flash_buffer, dram, FLASH_PAGE_BYTES);
    transfer_done(mq);
    return 0;
}

/* osFlashWriteArray: writes the page buffer into page. A write only clears bits, as the chip does: the game erases a
 * sector before it writes into it again. 0: done. */
int32_t func_80030410(int32_t page) {
    const int32_t number = (uint16_t)page;
    int i;

    flash_start();
    check_page("func_80030410 (osFlashWriteArray)", number, 1);
    for (i = 0; i < FLASH_PAGE_BYTES; i++) {
        g_flash[number][i] &= g_flash_buffer[i];
    }
    g_flash_changes++;
    return 0;
}

/* osFlashReadArray: copies count pages from page on into dram and sends mq its message. 0: done (func_80004148
 * calls it again until it answers 0). */
int32_t func_80030560(void *mb, int32_t priority, int32_t page, void *dram, int32_t count, void *mq) {
    (void)mb;
    (void)priority;
    flash_start();
    check_page("func_80030560 (osFlashReadArray)", page, count);
    memcpy(dram, g_flash[page], (size_t)count * FLASH_PAGE_BYTES);
    transfer_done(mq);
    return 0;
}

/* ---- The save file ---- */

#define NEW_FILE_SUFFIX ".new"             /* a write goes here first; this file then takes the save file's place */
#define PROJECT64_COPY_SUFFIX ".project64" /* the copy of a Project64 file that was read in */
#define MOST_PROJECT64_COPIES 99           /* .project64, then .project64-2 and on: an older copy stays as it is */
#define WORD_BYTES 4                       /* Project64 keeps each 32-bit word with these 4 bytes the other way round */

/* How a page of the chip is known for the game's header page (the decompilation's FlashPage and FlashHeader): its
 * number is 0x4000 and its magic number 0x80721 (func_80004368), both big-endian. Only needed to tell a Project64 file
 * of the whole 128 KiB from one in the N64's order. */
#define HEADER_NUMBER_OFFSET 0x02
#define HEADER_NUMBER 0x4000
#define HEADER_MAGIC_OFFSET 0x18
#define HEADER_MAGIC 0x80721

static char *g_save_path;        /* the save file, or NULL: none, or one that must not be written */
static uint32_t g_saved_changes; /* g_flash_changes when the chip and the file last held the same bytes */
static int g_write_fault;        /* game_saves_plant_write_fault was called */

/* A problem with the save file: on stderr and in the error log. */
static void say_problem(const char *format, ...) {
    va_list args;
    char message[1024];

    va_start(args, format);
    vsnprintf(message, sizeof(message), format, args);
    va_end(args);
    fflush(stdout);
    fprintf(stderr, "save: %s\n", message);
    error_log_write("save: %s", message);
}

/* path with suffix added, in memory of its own (free it), or NULL if there is no memory. */
static char *path_with_suffix(const char *path, const char *suffix) {
    const size_t pathLength = strlen(path);
    const size_t suffixLength = strlen(suffix);
    char *joined = malloc(pathLength + suffixLength + 1);

    if (joined == NULL) {
        return NULL;
    }
    memcpy(joined, path, pathLength);
    memcpy(joined + pathLength, suffix, suffixLength + 1);
    return joined;
}

static uint32_t read_be16(const uint8_t *bytes) {
    const uint32_t value = (uint32_t)bytes[0] << 8 | bytes[1];
    return value;
}

static uint32_t read_be32(const uint8_t *bytes) {
    const uint32_t value = (uint32_t)bytes[0] << 24 | (uint32_t)bytes[1] << 16 | (uint32_t)bytes[2] << 8 | bytes[3];
    return value;
}

/* How many pages of the whole chip in chip look like the game's header page in the N64's order. */
static int count_header_pages(const uint8_t *chip) {
    int count = 0;
    int page;

    for (page = 0; page < FLASH_PAGES; page++) {
        const uint8_t *bytes = chip + page * FLASH_PAGE_BYTES;
        const uint32_t number = read_be16(bytes + HEADER_NUMBER_OFFSET);
        const uint32_t magic = read_be32(bytes + HEADER_MAGIC_OFFSET);

        if (number == HEADER_NUMBER && magic == HEADER_MAGIC) {
            count++;
        }
    }
    return count;
}

/* Project64's order to the N64's, or back: each 32-bit word's 4 bytes the other way round. size is a multiple of 4. */
static void turn_words(uint8_t *bytes, size_t size) {
    size_t word;

    for (word = 0; word < size; word += WORD_BYTES) {
        uint8_t *w = bytes + word;
        const uint8_t first = w[0];
        const uint8_t second = w[1];

        w[0] = w[3];
        w[1] = w[2];
        w[2] = second;
        w[3] = first;
    }
}

/* A chip (a file's bytes, erased after its end) is Project64's when no page is a header page in the N64's order, and
 * some page is one with its words turned round. */
static int chip_is_project64(uint8_t *chip) {
    int turnedHeaders;

    if (count_header_pages(chip) > 0) {
        return 0;
    }
    turn_words(chip, FLASH_BYTES);
    turnedHeaders = count_header_pages(chip);
    turn_words(chip, FLASH_BYTES);
    return turnedHeaders > 0;
}

/* Writes size bytes into a file at path that is not there yet. Returns 0 if it is there, or if it cannot be written
 * whole (and then removes what was written). */
static int write_new_file(const char *path, const uint8_t *bytes, size_t size) {
    FILE *existing = fopen(path, "rb");
    FILE *out;
    int written;

    if (existing != NULL) {
        fclose(existing);
        return 0;
    }
    out = fopen(path, "wb");
    if (out == NULL) {
        return 0;
    }
    written = fwrite(bytes, 1, size, out) == size;
    if (fclose(out) != 0) {
        written = 0;
    }
    if (!written) {
        remove(path);
    }
    return written;
}

/* Keeps a copy of a Project64 file as it was read, beside it: path.project64, or path.project64-2 and on when that is
 * there already. Returns the copy's name (free it), or NULL if no copy could be made. */
static char *keep_project64_copy(const char *path, const uint8_t *bytes, size_t size) {
    int number;

    for (number = 1; number <= MOST_PROJECT64_COPIES; number++) {
        char suffix[32];
        char *copy;

        if (number == 1) {
            snprintf(suffix, sizeof(suffix), "%s", PROJECT64_COPY_SUFFIX);
        } else {
            snprintf(suffix, sizeof(suffix), "%s-%d", PROJECT64_COPY_SUFFIX, number);
        }
        copy = path_with_suffix(path, suffix);
        if (copy == NULL) {
            return NULL;
        }
        if (write_new_file(copy, bytes, size)) {
            return copy;
        }
        free(copy);
    }
    return NULL;
}

static int write_save_file(void);

/* Sends what out holds to the disk before the new file takes the old one's place, so that a machine that loses its
 * power just after (a handheld whose battery runs out) keeps one whole save file, old or new. Returns 0 if it could
 * not. */
static int send_to_disk(FILE *out) {
    if (fflush(out) != 0) {
        return 0;
    }
#ifdef _WIN32
    return _commit(_fileno(out)) == 0;
#else
    return fsync(fileno(out)) == 0;
#endif
}

/* The chip from a Project64 file of size bytes: its words turned round, and the pages after the file's end erased.
 * The original is copied first, and the save file is then written at once in the N64's order, so that the next start
 * reads it as it is (else each start would keep another copy). */
static GameSavesFile read_project64(const char *path, uint8_t *bytes, size_t size) {
    char *copy = keep_project64_copy(path, bytes, size);

    if (copy == NULL) {
        say_problem("%s is a Project64 save, and no copy of it could be made beside it (%s): the game starts with no "
                    "save and will not write it",
                    path, PROJECT64_COPY_SUFFIX);
        return GAME_SAVES_FILE_REFUSED;
    }
    turn_words(bytes, size);
    memcpy(g_flash, bytes, size);
    g_save_path = path_with_suffix(path, "");
    printf("save: read %s, a Project64 save (%zu bytes, turned to the N64's byte order); the original is kept as %s\n",
           path, size, copy);
    error_log_write("save: %s was a Project64 save, kept as %s", path, copy);
    free(copy);
    write_save_file();
    return GAME_SAVES_FILE_PROJECT64;
}

GameSavesFile game_saves_use_file(const char *path) {
    uint8_t *bytes = malloc(FLASH_BYTES + 1); /* one more than a chip, to see that a file is longer */
    GameSavesFile found;
    FILE *in;
    size_t size;
    int readFailed;

    free(g_save_path);
    g_save_path = NULL;
    flash_start();
    memset(g_flash, FLASH_ERASED, sizeof(g_flash));
    g_saved_changes = g_flash_changes;
    if (bytes == NULL) {
        say_problem("no memory to read %s: the game starts with no save and will not write it", path);
        return GAME_SAVES_FILE_REFUSED;
    }
    in = fopen(path, "rb");
    if (in == NULL) {
        if (errno == ENOENT) {
            g_save_path = path_with_suffix(path, "");
            printf("save: %s is not there yet: the flash starts erased, and the game's first write makes the file\n",
                   path);
            free(bytes);
            return GAME_SAVES_FILE_MISSING;
        }
        say_problem("%s cannot be opened (%s): the game starts with no save and will not write it", path,
                    strerror(errno));
        free(bytes);
        return GAME_SAVES_FILE_REFUSED;
    }
    size = fread(bytes, 1, FLASH_BYTES + 1, in);
    readFailed = ferror(in);
    fclose(in);

    if (readFailed) {
        say_problem("%s cannot be read: the game starts with no save and will not write it", path);
        found = GAME_SAVES_FILE_REFUSED;
    } else if (size > 0 && size <= FLASH_BYTES && size % FLASH_PAGE_BYTES == 0) {
        memset(bytes + size, FLASH_ERASED, FLASH_BYTES - size);
        const int fromProject64 = chip_is_project64(bytes);

        if (size == FLASH_BYTES && !fromProject64) {
            memcpy(g_flash, bytes, FLASH_BYTES);
            g_save_path = path_with_suffix(path, "");
            printf("save: read %s\n", path);
            found = GAME_SAVES_FILE_READ;
        } else if (fromProject64) {
            found = read_project64(path, bytes, size);
        } else {
            say_problem("%s is %zu bytes, where a flash save has %u, and has no header page of the game in "
                        "Project64's byte order, as a shorter Project64 save does: the game starts with no save and "
                        "will not write it",
                        path, size, (unsigned)FLASH_BYTES);
            found = GAME_SAVES_FILE_REFUSED;
        }
    } else {
        say_problem("%s is %s%zu bytes, where a flash save has %u (or, from Project64, a multiple of %u up to that): "
                    "the game starts with no save and will not write it",
                    path, size > FLASH_BYTES ? "more than " : "", size > FLASH_BYTES ? (size_t)FLASH_BYTES : size,
                    (unsigned)FLASH_BYTES, (unsigned)FLASH_PAGE_BYTES);
        found = GAME_SAVES_FILE_REFUSED;
    }
    free(bytes);
    return found;
}

/* Writes the whole chip to the save file: into path.new first, which then takes its place (Turnbuckle Dive's
 * sram_write_file). Returns 0 if it could not. */
static int write_save_file(void) {
    char *temporary = path_with_suffix(g_save_path, NEW_FILE_SUFFIX);
    FILE *out;
    int written;

    if (temporary == NULL) {
        say_problem("no memory to write %s", g_save_path);
        return 0;
    }
    out = fopen(temporary, "wb");
    if (out != NULL && g_write_fault) {
        fwrite(g_flash, 1, FLASH_BYTES / 2, out);
        fclose(out);
        port_fatal("planted by --fault save-write: the program stops with half the flash written to %s", temporary);
    }
    written = out != NULL && fwrite(g_flash, 1, FLASH_BYTES, out) == FLASH_BYTES && send_to_disk(out);
    if (out != NULL && fclose(out) != 0) {
        written = 0;
    }
#ifdef _WIN32
    if (written) {
        remove(g_save_path); /* rename does not replace a file on Windows */
    }
#endif
    if (written && rename(temporary, g_save_path) != 0) {
        written = 0;
    }
    if (!written) {
        say_problem("could not write %s", g_save_path);
        remove(temporary);
    }
    free(temporary);
    return written;
}

int game_saves_flush(void) {
    if (g_save_path == NULL || g_flash_changes == g_saved_changes) {
        return 1;
    }
    g_saved_changes = g_flash_changes;
    return write_save_file();
}

void game_saves_plant_write_fault(void) {
    g_write_fault = 1;
}

/* ---- The Controller Pak and the Transfer Pak: "no pak" ----
 * The game starts every use of a pak with osPfsInitPak or osGbpakInit, and stops when that answers 1 (PFS_ERR_NOPACK):
 * the others are not reached, and answer the same if they are. osGbpakPower, which the game calls only for a pak that
 * it has opened, answers 0. */
#define PFS_ERR_NOPACK 1

int32_t osPfsInitPak(void *queue, void *pfs, int32_t channel) {
    (void)queue;
    (void)pfs;
    (void)channel;
    return PFS_ERR_NOPACK;
}

/* osPfsAllocateFile */
int32_t osPfsAllocateFile(void *pfs, int32_t company, int32_t game, void *name, void *extension, int32_t bytes,
                          int32_t *file) {
    (void)pfs;
    (void)company;
    (void)game;
    (void)name;
    (void)extension;
    (void)bytes;
    (void)file;
    return PFS_ERR_NOPACK;
}

/* osPfsReadWriteFile */
int32_t osPfsReadWriteFile(void *pfs, int32_t file, uint8_t flag, int32_t offset, int32_t bytes, uint8_t *buffer) {
    (void)pfs;
    (void)file;
    (void)flag;
    (void)offset;
    (void)bytes;
    (void)buffer;
    return PFS_ERR_NOPACK;
}

/* osPfsDeleteFile */
int32_t func_8003A050(void *pfs, uint16_t company, int32_t game, void *name, void *extension) {
    (void)pfs;
    (void)company;
    (void)game;
    (void)name;
    (void)extension;
    return PFS_ERR_NOPACK;
}

/* osPfsFileState */
int32_t func_8003A6B0(void *pfs, int32_t file, void *state) {
    (void)pfs;
    (void)file;
    (void)state;
    return PFS_ERR_NOPACK;
}

/* osPfsFindFile */
int32_t func_8003A850(void *pfs, int32_t company, int32_t game, uint8_t *name, uint8_t *extension, int32_t *file) {
    (void)pfs;
    (void)company;
    (void)game;
    (void)name;
    (void)extension;
    (void)file;
    return PFS_ERR_NOPACK;
}

/* osPfsFreeBlocks */
int32_t func_8003ACF0(void *pfs, int32_t *bytes) {
    (void)pfs;
    (void)bytes;
    return PFS_ERR_NOPACK;
}

/* osPfsNumFiles */
int32_t func_8003AE00(void *pfs, int32_t *maximum, int32_t *used) {
    (void)pfs;
    (void)maximum;
    (void)used;
    return PFS_ERR_NOPACK;
}

/* osPfsRepairId */
int32_t func_8003B1D0(void *pfs) {
    (void)pfs;
    return PFS_ERR_NOPACK;
}

/* __osContRamRead: reads 32 bytes of a pak's memory. */
int32_t __osContRamRead(void *queue, int32_t channel, uint16_t address, uint8_t *buffer) {
    (void)queue;
    (void)channel;
    (void)address;
    (void)buffer;
    return PFS_ERR_NOPACK;
}

/* __osContRamWrite: writes 32 bytes of a pak's memory. */
int32_t __osContRamWrite(void *queue, int32_t channel, uint16_t address, uint8_t *buffer, int32_t force) {
    (void)queue;
    (void)channel;
    (void)address;
    (void)buffer;
    (void)force;
    return PFS_ERR_NOPACK;
}

/* osGbpakInit */
int32_t func_80038BD0(void *queue, void *pfs, int32_t channel) {
    (void)queue;
    (void)pfs;
    (void)channel;
    return PFS_ERR_NOPACK;
}

/* osGbpakGetStatus */
int32_t func_80038DD0(uint8_t *pfs, uint8_t *status) {
    (void)pfs;
    (void)status;
    return PFS_ERR_NOPACK;
}

/* osGbpakPower: switches an opened pak's power on or off. */
int32_t func_80038EF0(int32_t *pfs, int32_t on) {
    (void)pfs;
    (void)on;
    return 0;
}

/* osGbpakReadWrite (port_decls.h declares it for the game with these types) */
int32_t func_80039010(uint8_t *pfs, uint16_t flag, uint16_t address, uint8_t *buffer, uint16_t size) {
    (void)pfs;
    (void)flag;
    (void)address;
    (void)buffer;
    (void)size;
    return PFS_ERR_NOPACK;
}

/* osGbpakReadId */
int32_t func_800391F0(void *pfs, void *id, void *status) {
    (void)pfs;
    (void)id;
    (void)status;
    return PFS_ERR_NOPACK;
}

/* osGbpakCheckConnector */
int32_t func_80039430(void *pfs, void *status) {
    (void)pfs;
    (void)status;
    return PFS_ERR_NOPACK;
}
