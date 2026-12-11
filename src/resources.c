/* Adapted from Turnbuckle Dive's src/resources.c (MIT, Copyright (c) 2026 soulsdweeb212). */
#include "resources.h"

#include <stdlib.h>

void res_init(void) {
    game_data_init();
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

void res_shutdown(void) {
    func_8000093C(D_80062C14);
    func_8000093C(D_80062C10);
    D_80062C14 = NULL;
    D_80062C10 = NULL;
}
