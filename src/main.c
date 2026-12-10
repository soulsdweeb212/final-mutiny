/* Final Mutiny. At this stage the program only finds the player's ROM, checks it, and prints what it found.
 * Exit codes: 0 the supported ROM; 1 no ROM found, or not an N64 ROM; 2 an N64 ROM, but not the supported one.
 * Adapted from Turnbuckle Dive's src/main.c (MIT, Copyright (c) 2026 soulsdweeb212). */
#include <stdio.h>
#include <stdlib.h>

#include "rom.h"

#ifndef FM_VERSION
#define FM_VERSION "dev"
#endif

int main(int argc, char **argv) {
    const char *path = rom_find(argc > 1 ? argv[1] : NULL);
    RomStatus status;
    Rom rom;

    printf("Final Mutiny %s\n", FM_VERSION);
    status = rom_load(path, &rom);
    if (status != ROM_OK && status != ROM_WRONG_HASH) {
        /* stdout is buffered when it is not a terminal; flush it so messages keep their order. */
        fflush(stdout);
        fprintf(stderr, "ROM %s: %s\n", path, rom_status_text(status));
        fprintf(stderr, "Pass the path to your ROM as the first argument, or set FM_ROM.\n");
        return 1;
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
    rom_free(&rom);
    return 0;
}
