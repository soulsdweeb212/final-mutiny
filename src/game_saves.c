/* The port's versions of the Nintendo functions for saving: the cartridge's flash chip, the Controller Pak and the
 * Transfer Pak (the Game Boy pak). The developer boot calls them: overlay 1 reads the save from the flash at the start
 * of the front end, writes it when the options change, and looks for paks on its pak screens. The decompilation's
 * notes of wave B1 (group g2) list each call and what the game expects of it.
 *
 * Decided for step 16 (the user, 2026-12-15): the flash is kept in memory, blank at each start of the program, and
 * never written to disk (a save file comes in step 17, as Turnbuckle Dive's); the Controller Pak and the Transfer Pak
 * answer "no pak", and the game shows its own message.
 *
 * The flash chip: 0x400 pages of 0x80 bytes, in 8 sectors of 0x80 pages. An erased byte reads 0xFF, and a write can
 * only clear bits, as on the real chip. A transfer from or to the chip ends with a message to the queue the game gives
 * (the game waits for it with osRecvMesg); here the transfer is done at once and the message sent before the function
 * returns. With a blank flash the game finds no save of its own, erases the whole chip, writes a new header page and
 * fills the save with its defaults (func_80004C28, func_80004CE4, func_800E49FC_ovl1).
 *
 * The functions keep the decompilation's names, with libultra's names beside them (its docs/sdk_functions.md has the
 * evidence for each). */
#include <stdint.h>
#include <string.h>

#include "game.h"
#include "game_sdk.h"

/* ---- The flash chip ---- */

#define FLASH_PAGE_BYTES 0x80
#define FLASH_PAGES 0x400
#define FLASH_SECTOR_PAGES 0x80
#define FLASH_ERASED 0xFF

/* The whole chip, and its page buffer: osFlashWriteBuffer fills it, osFlashWriteArray writes it into a page. */
static uint8_t g_flash[FLASH_PAGES][FLASH_PAGE_BYTES];
static uint8_t g_flash_buffer[FLASH_PAGE_BYTES];
static int g_flash_ready; /* 0 until the chip has been erased once, at the program's first flash call */

/* The chip is blank when the program starts, as a new cartridge's. */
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
