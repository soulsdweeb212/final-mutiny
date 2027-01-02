/* The game as the tests man_records and man_events have it (tests/man_records/fake_game.h). */
#include "fake_game.h"

#include <stdio.h>
#include <string.h>

#include "dev/roster.h"
#include "game.h"
#include "game_sdk.h"
#include "overlay.h"

uint8_t D_80159990[INSPECTOR_MEN * MAN_SIZE];
int16_t D_8016B920[INSPECTOR_MEN];
int16_t D_8015961C[INSPECTOR_MEN];
uint32_t D_80144CAC;
int32_t D_801591FC;
uint32_t D_80053780;
int16_t D_80158F10;
uint8_t D_80097EC0[0x100];
int32_t D_80159628;
int16_t D_80151EDC;
int16_t D_80151EDE;

int32_t fake_overlay;
uint32_t fake_frame;
void (*fake_anim_hook)(int slot, int anim, int previous, int blend);

int32_t port_loaded_overlay(int32_t slot) {
    return slot == MATCH_SLOT ? fake_overlay : 0;
}

uint32_t port_frame(void) {
    return fake_frame;
}

void game_sdk_set_anim_hook(void (*hook)(int slot, int anim, int previous, int blend)) {
    fake_anim_hook = hook;
}

void fake_name(char name[INSPECTOR_NAME_SIZE], char kind, int32_t wrestler_id, int32_t costume) {
    snprintf(name, INSPECTOR_NAME_SIZE, "%c%d-%d", kind, (int)wrestler_id, (int)costume);
}

int roster_wrestler(int32_t wrestler_id, int32_t costume, RosterWrestler *out) {
    char name[INSPECTOR_NAME_SIZE];

    memset(out, 0, sizeof(*out));
    if (wrestler_id == NAMELESS_ID) {
        return 0;
    }
    fake_name(name, 'L', wrestler_id, costume);
    memcpy(out->name, name, sizeof(out->name));
    if (wrestler_id != NO_SHORT_NAME_ID) {
        fake_name(name, 'S', wrestler_id, costume);
        memcpy(out->short_name, name, sizeof(out->short_name));
    }
    return 1;
}

static void put(int man, uint32_t offset, const void *value, size_t size) {
    memcpy(D_80159990 + man * MAN_SIZE + offset, value, size);
}

void put8(int man, uint32_t offset, uint8_t value) {
    put(man, offset, &value, sizeof(value));
}

void put16(int man, uint32_t offset, int16_t value) {
    put(man, offset, &value, sizeof(value));
}

void put32(int man, uint32_t offset, int32_t value) {
    put(man, offset, &value, sizeof(value));
}

void put_float(int man, uint32_t offset, float value) {
    put(man, offset, &value, sizeof(value));
}
