/* Adapted from Turnbuckle Dive's src/resources.c (MIT, Copyright (c) 2026 soulsdweeb212). */
#include "resources.h"

#include <stdlib.h>

#include "res_convert.h"

#ifndef FM_BOOT
/* Not in the program that boots the game (FM_BOOT), which takes only res_tables_open and the loads for its splash
 * screen: game_data_init's src/game_data.c defines two of overlay 1's variables, which that program has among the
 * variables of all its overlays already, so the link would find them twice. */
void res_init(void) {
    game_data_init();
    res_tables_open();
}
#endif

void res_tables_open(void) {
    func_80003AB0();
}

/* The buffer is malloc'd at exactly the resource's size rather than taken from the game's heap, so that
 * AddressSanitizer (the asan preset) reports any write by the game's loader past the resource's end. */
uint8_t *res_load(uint32_t id, GameResDesc *desc) {
    uint8_t *buf;

    if (D_80062C14 == NULL) {
        port_fatal("res_load: resource 0x%X was asked for before res_init", id);
    }
    if (id < 1 || id > GAME_RES_COUNT) {
        port_fatal("res_load: resource id 0x%X is outside 1..0x%X", id, GAME_RES_COUNT);
    }
    func_80003BD0(desc, (uint16_t)id);
    if (desc->size < 0) {
        port_fatal("res_load: resource 0x%X has a negative size (%d)", id, (int)desc->size);
    }
    buf = malloc(desc->size > 0 ? (size_t)desc->size : 1);
    if (buf == NULL) {
        port_fatal("res_load: no memory for resource 0x%X (%d bytes)", id, (int)desc->size);
    }
    *desc = func_80003C94((uint16_t)id, buf);
    return buf;
}

/* A packed resource's bytes from the ROM, unpacked into unpacked as the game's loader does it. Returns 0 when there is
 * no memory. */
static int unpack_from_rom(const GameResDesc *desc, uint8_t *unpacked) {
    const uint32_t packed_size = (uint32_t)desc->packed;
    int *packed = malloc(packed_size);

    if (packed == NULL) {
        return 0;
    }
    port_rom_read(packed, desc->start, packed_size);
    func_80003D64(packed, unpacked);
    free(packed);
    return 1;
}

uint8_t *res_copy(uint32_t id, uint32_t *size) {
    GameResDesc desc;
    uint8_t *bytes;
    int read;

    *size = 0;
    if (D_80062C14 == NULL) {
        return NULL;
    }
    if (id < 1 || id > GAME_RES_COUNT) {
        port_fatal("res_copy: resource id 0x%X is outside 1..0x%X", id, GAME_RES_COUNT);
    }
    func_80003BD0(&desc, (uint16_t)id);
    if (desc.size <= 0) {
        return NULL;
    }
    bytes = malloc((size_t)desc.size);
    if (bytes == NULL) {
        return NULL;
    }
    /* The archive first: with it open, the ROM image lacks the packed resources' bytes (src/rom.h). */
    read = port_res_read(id, bytes, desc.size);
    if (!read && desc.packed != 0) {
        read = unpack_from_rom(&desc, bytes);
    } else if (!read) {
        port_rom_read(bytes, desc.start, (uint32_t)desc.size);
        read = 1;
    }
    if (!read) {
        free(bytes);
        return NULL;
    }
    res_convert(id, bytes, desc.size);
    *size = (uint32_t)desc.size;
    return bytes;
}

void res_shutdown(void) {
    res_tables_close();
}

void res_tables_close(void) {
    func_8000093C(D_80062C14);
    func_8000093C(D_80062C10);
    D_80062C14 = NULL;
    D_80062C10 = NULL;
}
