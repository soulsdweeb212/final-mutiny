/* The ROM check on a made-up image, so it needs no ROM and runs on CI. The image has an N64 header word and a name,
 * and is not the supported ROM, so the check must find it in all three byte orders, give the same SHA-1 for each, and
 * still refuse it. A wrong first word and a too-small image must be refused as not an N64 ROM, and one changed byte
 * must change the SHA-1 (so the check really compares). */
#include <stdio.h>
#include <string.h>

#include "rom.h"
#include "rom_test_util.h"

#define IMAGE_SIZE 0x2000

static int failures;

static void expect(int ok, const char *what) {
    if (!ok) {
        printf("FAIL %s\n", what);
        failures++;
    }
}

int main(void) {
    static const RomByteOrder orders[] = { ROM_ORDER_Z64, ROM_ORDER_N64, ROM_ORDER_V64 };
    static const char *const order_names[] = { "z64", "n64", "v64" };
    uint8_t image[IMAGE_SIZE];
    char z64_sha1[41];
    char label[80];
    RomStatus status;
    Rom rom;
    size_t i;
    uint8_t *copy;

    image[0] = 0x80;
    image[1] = 0x37;
    image[2] = 0x12;
    image[3] = 0x40;
    for (i = 4; i < IMAGE_SIZE; i++) {
        image[i] = (uint8_t)(i * 7 + (i >> 8));
    }
    memcpy(image + 0x20, "TEST IMAGE          ", 20);

    z64_sha1[0] = '\0';
    for (i = 0; i < 3; i++) {
        copy = copy_in_order(image, IMAGE_SIZE, orders[i]);
        status = rom_load_memory(copy, IMAGE_SIZE, &rom);
        snprintf(label, sizeof(label), "%s: refused as not the supported ROM", order_names[i]);
        expect(status == ROM_WRONG_HASH, label);
        if (status != ROM_WRONG_HASH) {
            continue;
        }
        snprintf(label, sizeof(label), "%s: byte order found", order_names[i]);
        expect(rom.order == orders[i], label);
        snprintf(label, sizeof(label), "%s: converted back to the z64 image", order_names[i]);
        expect(rom.size == IMAGE_SIZE && memcmp(rom.data, image, IMAGE_SIZE) == 0, label);
        snprintf(label, sizeof(label), "%s: header name read", order_names[i]);
        expect(strcmp(rom.name, "TEST IMAGE") == 0, label);
        if (i == 0) {
            memcpy(z64_sha1, rom.sha1, sizeof(z64_sha1));
        } else {
            snprintf(label, sizeof(label), "%s: same SHA-1 as the z64 image", order_names[i]);
            expect(strcmp(rom.sha1, z64_sha1) == 0, label);
        }
        rom_free(&rom);
    }

    /* One changed byte must give another SHA-1. */
    copy = copy_in_order(image, IMAGE_SIZE, ROM_ORDER_Z64);
    copy[IMAGE_SIZE / 2] ^= 1;
    status = rom_load_memory(copy, IMAGE_SIZE, &rom);
    expect(status == ROM_WRONG_HASH && strcmp(rom.sha1, z64_sha1) != 0, "one changed byte changes the SHA-1");
    rom_free(&rom);

    /* No N64 header word in any byte order. */
    copy = copy_in_order(image, IMAGE_SIZE, ROM_ORDER_Z64);
    copy[0] = 0x12;
    status = rom_load_memory(copy, IMAGE_SIZE, &rom);
    expect(status == ROM_NOT_N64 && rom.data == NULL, "a wrong first word is not an N64 ROM");

    /* Smaller than the 4 KiB header and boot code. */
    copy = copy_in_order(image, 0x800, ROM_ORDER_Z64);
    status = rom_load_memory(copy, 0x800, &rom);
    expect(status == ROM_NOT_N64 && rom.data == NULL, "a 2 KiB image is not an N64 ROM");

    if (failures == 0) {
        printf("rom_order: all checks passed\n");
    }
    return failures != 0;
}
