/* The game's side of the save_order test (main.c says what it checks). It is compiled with the game's headers and
 * settings, like a game file, and calls the game's functions from the game's main thread, as overlay 1 does.
 *
 * Every expected value is worked out from the game's assembly: func_80004CE4 stores 0x4000 as the header's number, the
 * u64 1 as its save counter and 0x80721 as its magic number; func_8000401C's checksum is -1 XORed with the page's 32
 * words, word 1 taken as 0; func_80004714 links chunk 0 to 0x2000 and each later chunk to the page of the one before;
 * func_800ECFFC_ovl1 stores halfwords (sh) at +0x0 to +0x12 of the run's block and copies the run record's rows, whose
 * codes the N64 keeps as halfwords (sh in func_800EE640_ovl1). On the N64 every one of them is big-endian in memory,
 * and so on the chip. */
#include "common.h"

#include <stdio.h>
#include <string.h>

#include "game_sdk.h"

#include "save_order.h"

#define IMAGE_SIZE 0x7170     /* the save image (func_800E49FC_ovl1 opens the flash with it) */
#define IMAGE_BLOCK 0x9F40    /* func_800E49FC_ovl1's heap block, whose start is the image */
#define PAGE_BYTES 0x80
#define PAGE_HEAD 8           /* link, number, checksum */
#define CHUNK_BYTES 0x78
#define CHUNK_COUNT ((IMAGE_SIZE + CHUNK_BYTES - 1) / CHUNK_BYTES)
#define GAME_PAGES 0x3FE      /* the pages the game uses (func_80004148) */
#define HEADER_NUMBER 0x4000
#define FIRST_CHUNK_LINK 0x2000
#define HEADER_MAGIC 0x80721
#define RUN_BLOCK 0x6D5C      /* func_800E3934_ovl1 */
#define RUN_ROWS (RUN_BLOCK + 0x14)

s32 func_80004CE4(void);
s32 func_80004EE8(void);
int func_80004DD8(void);
void func_800ECFFC_ovl1(void);
u16 func_800ECEF0_ovl1(void);
extern u8 *D_800F6134;
extern RunRecord D_80097EC0;
extern u8 D_80043630[];
extern u8 D_80043638[];

static u8 g_image[IMAGE_BLOCK];
static u8 g_loaded[IMAGE_BLOCK];
static u8 g_queue[0x18];
static s32 g_messages[1];
static u8 g_request[0x18]; /* osFlashReadArray's request block, which the port does not look at */

static int fault(const char *name) {
    return strcmp(g_save_order_fault, name) == 0;
}

static u32 be16_at(const u8 *p) {
    return ((u32)p[0] << 8) | p[1];
}

static u32 be32_at(const u8 *p) {
    return (be16_at(p) << 16) | be16_at(p + 2);
}

static void read_chip_page(s32 page, u8 *bytes) {
    func_80030560(g_request, 0, page, bytes, 1, g_queue);
    func_80036CD0(g_queue, NULL, 1);
}

/* func_8000401C as the N64 works it out: its words are big-endian. */
static u32 n64_checksum(const u8 *page) {
    u32 sum = 0xFFFFFFFF;
    s32 word;

    for (word = 0; word < PAGE_BYTES / 4; word++) {
        if (word != 1) {
            sum ^= be32_at(page + word * 4);
        }
    }
    return sum;
}

static void expect_page_value(s32 page, s32 offset, const char *field, u32 actual, u32 expected) {
    char what[96];

    snprintf(what, sizeof(what), "page 0x%X +0x%X (%s)", (int)page, (int)offset, field);
    save_order_expect(what, actual, expected);
}

static void expect_marks(s32 page, const u8 *bytes) {
    s32 i;

    for (i = 0; i < 8; i++) {
        expect_page_value(page, 0x10 + i, "the first mark", bytes[0x10 + i], D_80043630[i]);
        expect_page_value(page, 0x20 + i, "the second mark", bytes[0x20 + i], D_80043638[i]);
    }
}

/* The control unturned-page: page 0 as the port wrote it before step 17, its numbers and checksum in the PC's order. */
static void plant_unturned_header(void) {
    FlashPage page = D_80062CA8;
    const u32 *words = (const u32 *)&page;
    u32 sum = 0xFFFFFFFF;
    s32 word;

    page.checksum = 0;
    for (word = 0; word < PAGE_BYTES / 4; word++) {
        sum ^= words[word];
    }
    page.checksum = (s32)sum;
    func_80030220(0);
    func_80030370(g_request, 0, &page, g_queue);
    func_80036CD0(g_queue, NULL, 1);
    func_80030410(0);
}

/* 1. A new flash: func_80004C28 finds no save and makes the flash new (func_80004CE4), with its header on page 0. */
static void check_new_header(void) {
    u8 page[PAGE_BYTES];
    s32 opened;

    D_800F6134 = g_image;
    opened = func_80004C28(g_image, IMAGE_SIZE);
    save_order_expect("func_80004C28's answer on a blank flash (1: made new)", (u32)opened, 1);
    if (fault("unturned-page")) {
        plant_unturned_header();
    }
    read_chip_page(0, page);
    expect_page_value(0, 0x0, "link", be16_at(page + 0x0), 0);
    expect_page_value(0, 0x2, "number", be16_at(page + 0x2), HEADER_NUMBER);
    expect_page_value(0, 0x4, "checksum", be32_at(page + 0x4), n64_checksum(page));
    expect_page_value(0, 0x8, "save counter, high half", be32_at(page + 0x8), 0);
    expect_page_value(0, 0xC, "save counter, low half", be32_at(page + 0xC), 1);
    expect_page_value(0, 0x18, "magic number", be32_at(page + 0x18), HEADER_MAGIC);
    expect_page_value(0, 0x1C, "first chunk's page", be16_at(page + 0x1C), 0);
    expect_page_value(0, 0x1E, "header's own page", be16_at(page + 0x1E), 0);
    expect_page_value(0, 0x28, "count of chunks", be16_at(page + 0x28), 0);
    expect_marks(0, page);
}

/* 2. The first save of an image: every chunk in a page of its own, then a header. Returns the newest header's page. */
static s32 check_first_save(void) {
    s32 chunkPage[CHUNK_COUNT];
    s32 headerPage = -1;
    u8 page[PAGE_BYTES];
    s32 saved;
    s32 chunks = 0;
    s32 i;

    for (i = 0; i < IMAGE_BLOCK; i++) {
        g_image[i] = (u8)(i * 13 + 7 + (i >> 8));
    }
    saved = func_80004EE8();
    save_order_expect("func_80004EE8's answer (0: saved)", (u32)saved, 0);
    for (i = 0; i < CHUNK_COUNT; i++) {
        chunkPage[i] = -1;
    }
    for (i = 0; i < GAME_PAGES; i++) {
        u32 number;

        read_chip_page(i, page);
        number = be16_at(page + 0x2);
        if (number < CHUNK_COUNT) {
            chunkPage[number] = i;
            chunks++;
            expect_page_value(i, 0x4, "checksum", be32_at(page + 0x4), n64_checksum(page));
            save_order_expect("a chunk's bytes are the image's, as they are",
                              memcmp(page + PAGE_HEAD, g_image + number * CHUNK_BYTES, CHUNK_BYTES) == 0, 1);
        } else if (number == HEADER_NUMBER && be32_at(page + 0xC) == 2) {
            headerPage = i;
        }
    }
    save_order_expect("the number of chunk pages", (u32)chunks, CHUNK_COUNT);
    for (i = 0; i < CHUNK_COUNT && chunkPage[i] >= 0; i++) {
        read_chip_page(chunkPage[i], page);
        expect_page_value(chunkPage[i], 0x0, "link", be16_at(page + 0x0),
                          i == 0 ? FIRST_CHUNK_LINK : (u32)chunkPage[i - 1]);
    }
    save_order_expect("a header with the save counter 2 was written", headerPage >= 0, 1);
    if (headerPage >= 0 && chunkPage[0] >= 0 && chunkPage[CHUNK_COUNT - 1] >= 0) {
        read_chip_page(headerPage, page);
        expect_page_value(headerPage, 0x0, "link", be16_at(page + 0x0), (u32)chunkPage[CHUNK_COUNT - 1]);
        expect_page_value(headerPage, 0x4, "checksum", be32_at(page + 0x4), n64_checksum(page));
        expect_page_value(headerPage, 0x8, "save counter, high half", be32_at(page + 0x8), 0);
        expect_page_value(headerPage, 0x18, "magic number", be32_at(page + 0x18), HEADER_MAGIC);
        expect_page_value(headerPage, 0x1C, "first chunk's page", be16_at(page + 0x1C), (u32)chunkPage[0]);
        expect_page_value(headerPage, 0x1E, "header's own page", be16_at(page + 0x1E), (u32)headerPage);
        expect_page_value(headerPage, 0x28, "count of chunks", be16_at(page + 0x28), CHUNK_COUNT);
        expect_marks(headerPage, page);
    }
    return headerPage;
}

/* 3. The game opens the flash again, as after a restart, and reads the save into another image. */
static void check_load(u8 *image, const u8 *expected, const char *what) {
    s32 opened;
    s32 loaded;

    memset(image, 0, IMAGE_BLOCK);
    opened = func_80004C28(image, IMAGE_SIZE);
    save_order_expect("func_80004C28's answer on a saved flash (0: found)", (u32)opened, 0);
    loaded = func_80004DD8();
    save_order_expect("func_80004DD8's answer (0: read)", (u32)loaded, 0);
    save_order_expect(what, memcmp(image, expected, IMAGE_SIZE) == 0, 1);
}

static u16 row_code(s32 row, s32 i) {
    return (u16)(((i & 3) << 12) | (row << 8) | (0x10 * i) | 0x5);
}

static void fill_run_record(void) {
    s32 row;
    s32 i;

    memset(&D_80097EC0, 0, sizeof(D_80097EC0));
    D_80097EC0.unk14 = 0x0123;
    D_80097EC0.unk18 = 0x12345678;
    for (i = 0; i < 8; i++) {
        D_80097EC0.unk2C[i] = (u16)(0xA00 + i * 0x11);
        D_80097EC0.unk3C[i] = (u8)(i & 3);
    }
    for (i = 0; i < 0x10; i++) {
        D_80097EC0.unk44[i / 8][i % 8] = (u8)(0x20 + i);
    }
    for (row = 0; row < RUN_MATCH_ROWS; row++) {
        for (i = 0; i < 4; i++) {
            D_80097EC0.unk58[row].entrants[i] = row_code(row, i);
        }
        D_80097EC0.unk58[row].kind = (u8)(0x30 + row);
        D_80097EC0.unk58[row].result = (u8)(0x40 + row);
    }
    for (i = 0; i < 10; i++) {
        D_80097EC0.unkBC[i] = (u8)(0x50 + i);
    }
    for (i = 0; i < 0x31; i++) {
        D_80097EC0.unkC6[i] = (u8)(0x60 + i);
    }
}

/* 4. The run's block: func_800ECFFC_ovl1 writes it into the open image and saves it; func_800ECEF0_ovl1 reads it. */
static void check_run_block(void) {
    const u8 *block = g_loaded + RUN_BLOCK;
    char what[96];
    u16 savedMatch;
    s32 row;
    s32 i;

    D_800F6134 = g_loaded;
    fill_run_record();
    func_800ECFFC_ovl1();
    if (fault("unturned-rows")) {
        memcpy(g_loaded + RUN_ROWS, D_80097EC0.unk58, sizeof(D_80097EC0.unk58));
    }
    save_order_expect("run block +0x0 (the current match)", be16_at(block), 0x0123);
    for (i = 0; i < 8; i++) {
        snprintf(what, sizeof(what), "run block +0x%X (wrestler code %d)", (int)(2 + i * 2), (int)i);
        save_order_expect(what, be16_at(block + 2 + i * 2), (u32)(0xA00 + i * 0x11) | ((u32)(i & 3) << 12));
    }
    save_order_expect("run block +0x12 (the low half of the record's +0x18)", be16_at(block + 0x12), 0x5678);
    for (row = 0; row < RUN_MATCH_ROWS; row++) {
        const u8 *imageRow = block + 0x14 + row * (s32)sizeof(RunMatchLog);

        for (i = 0; i < 4; i++) {
            snprintf(what, sizeof(what), "run block +0x%X (row %d's %s code)", (int)(0x14 + row * 10 + i * 2), (int)row,
                    i == 0 ? "first" : "next");
            save_order_expect(what, be16_at(imageRow + i * 2), row_code(row, i));
        }
        snprintf(what, sizeof(what), "run block +0x%X (row %d's kind)", (int)(0x14 + row * 10 + 8), (int)row);
        save_order_expect(what, imageRow[8], (u32)(0x30 + row));
        snprintf(what, sizeof(what), "run block +0x%X (row %d's result)", (int)(0x14 + row * 10 + 9), (int)row);
        save_order_expect(what, imageRow[9], (u32)(0x40 + row));
    }
    save_order_expect("run block +0x78 (the kept wrestlers' bytes)", memcmp(block + 0x78, D_80097EC0.unk44, 0x10) == 0,
                      1);
    save_order_expect("run block +0x88 (the record's +0xBC)", memcmp(block + 0x88, D_80097EC0.unkBC, 10) == 0, 1);
    save_order_expect("run block +0x92 (the bit array)", memcmp(block + 0x92, D_80097EC0.unkC6, 0x31) == 0, 1);
    if (fault("unturned-rows")) {
        return;
    }

    check_load(g_image, g_loaded, "the image read back after the run was saved is the image saved");
    D_800F6134 = g_image;
    memset(&D_80097EC0, 0, sizeof(D_80097EC0));
    savedMatch = func_800ECEF0_ovl1();
    save_order_expect("func_800ECEF0_ovl1's answer (the current match)", savedMatch, 0x0123);
    save_order_expect("the loaded run's +0x18", (u32)D_80097EC0.unk18, 0x5678);
    for (row = 0; row < RUN_MATCH_ROWS; row++) {
        for (i = 0; i < 4; i++) {
            snprintf(what, sizeof(what), "the loaded run's row %d code %d", (int)row, (int)i);
            save_order_expect(what, D_80097EC0.unk58[row].entrants[i], row_code(row, i));
        }
        save_order_expect("a loaded row's kind", D_80097EC0.unk58[row].kind, (u32)(0x30 + row));
        save_order_expect("a loaded row's result", D_80097EC0.unk58[row].result, (u32)(0x40 + row));
    }
    for (i = 0; i < 8; i++) {
        save_order_expect("a loaded wrestler code", D_80097EC0.unk2C[i], (u32)(0xA00 + i * 0x11));
        save_order_expect("a loaded costume", D_80097EC0.unk3C[i], (u32)(i & 3));
    }
}

void save_order_main(void) {
    func_80036B60(g_queue, g_messages, 1);
    func_800300E0();
    check_new_header();
    if (fault("unturned-page")) {
        return;
    }
    check_first_save();
    check_load(g_loaded, g_image, "the image read back is the image saved");
    check_run_block();
}
