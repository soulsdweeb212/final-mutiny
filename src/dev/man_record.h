/* One of the game's four man records, D_80159990 (0x358 bytes each), with the fields whose meaning is established.
 * The PC keeps the N64's layout for this record, with each address as a 4-byte handle (src/slots.h), so the N64's
 * offsets hold here too. The decompilation has no shared type for it: each game file declares the fields it uses, under
 * names that are only offsets. The sources are those of tools/gdb/man.py; "(inferred)" marks what is not proven.
 * In Visual Studio's Watch window, ((ManRecord *)D_80159990)[1] shows man 1. C only. */
#ifndef FM_MAN_RECORD_H
#define FM_MAN_RECORD_H

#include <stddef.h>
#include <stdint.h>

#define MAN_RECORDS 4
#define MAN_RECORD_SIZE 0x358
#define MAN_EMPTY (-1) /* ManRecord.wrestler_id of a place without a man */

/* ManRecord.meter_bits */
#define MAN_METER_SPECIAL 0x04 /* the SPECIAL is on: the meter shows 100 and ManRecord.special is its amount */

typedef struct {
    float x;
    float y;
    float z;
} ManVec3;

typedef struct {
    int32_t held_by;         /* 0x000 who holds or attacks him (inferred: func_800E5890.c copies it in Revenge's order) */
    int32_t second_attacker; /* 0x004 (inferred, as held_by) */
    int32_t opponent;        /* 0x008 the opponent's number (func_800E5890.c) */
    int32_t partner;         /* 0x00C the partner's number, his own in singles (func_800E5890.c) */
    uint8_t pad010[0x014 - 0x010];
    int32_t state;           /* 0x014 index into the state handlers D_80144CF0 (func_800E5890.c); src/dev/man_states.h */
    int32_t step;            /* 0x018 the step inside the state */
    uint8_t pad01C[0x082 - 0x01C];
    uint16_t place;          /* 0x082 1 in the ring, 2 on the apron; the other bits are not established (func_801300F0.c) */
    uint8_t pad084[0x09E - 0x084];
    int16_t number;          /* 0x09E his number, 0 to 3 (func_80114DBC.c) */
    int16_t wrestler_id;     /* 0x0A0 the wrestler's id, MAN_EMPTY for none (func_80115000.c) */
    int16_t anim_frames_left; /* 0x0A2 (func_8012F848.c) */
    int16_t anim_frame;      /* 0x0A4 */
    int16_t anim_id;         /* 0x0A6 */
    uint8_t pad0A8[0x0AA - 0x0A8];
    int16_t health;          /* 0x0AA (func_8011CD60.c) */
    int16_t health_max;      /* 0x0AC its upper limit (func_80114DBC.c) */
    int16_t spirit;          /* 0x0AE the meter, shown from 1 to 99 (func_8011D328.c) */
    int16_t special;         /* 0x0B0 the SPECIAL's amount while MAN_METER_SPECIAL is set (func_8011D328.c) */
    uint8_t pad0B2[0x0C4 - 0x0B2];
    uint32_t handle0C4;      /* 0x0C4 an address, a handle on the PC; what it leads to is not established */
    uint8_t pad0C8[0x0E9 - 0x0C8];
    uint8_t role;            /* 0x0E9 INSPECTOR_ROLE_* bits, src/dev/inspector_data.h (func_80115000.c) */
    uint8_t pad0EA[0x0EE - 0x0EA];
    uint8_t meter_bits;      /* 0x0EE MAN_METER_* bits (func_8011D328.c) */
    uint8_t pad0EF[0x0FC - 0x0EF];
    ManVec3 position;        /* 0x0FC where he stands; y is 90 on the mat (match_log.c, func_80133CC0.c) */
    uint8_t pad108[0x10C - 0x108];
    int32_t angle;           /* 0x10C the way he faces, 0x1000 a full turn (func_8011D848.c, func_800EBA84.c) */
    uint8_t pad110[0x120 - 0x110];
    ManVec3 body_position;   /* 0x120 where his body's first part is, used for distances (func_800E5890.c) */
    uint8_t pad12C[0x2B8 - 0x12C];
    float distance;          /* 0x2B8 to the opponent (func_800E5890.c) */
    uint8_t pad2BC[0x2C4 - 0x2BC];
    float body[5];           /* 0x2C4 five values, 50 at the start, that hits lower; which part is which is unknown */
    uint8_t pad2D8[0x2E4 - 0x2D8];
    uint32_t handle2E4;      /* 0x2E4 an address, a handle on the PC */
    uint8_t pad2E8[0x2EC - 0x2E8];
    uint8_t anim_length;     /* 0x2EC the animation's frames (func_8012F848.c) */
    uint8_t pad2ED[0x310 - 0x2ED];
    uint32_t handle310;      /* 0x310 an address, a handle on the PC */
    uint8_t pad314[0x344 - 0x314];
    uint32_t handles344[5];  /* 0x344 addresses, handles on the PC; 0x348 a place on the wall or the ring's edge (inferred) */
} ManRecord;

_Static_assert(offsetof(ManRecord, held_by) == 0x000, "ManRecord.held_by");
_Static_assert(offsetof(ManRecord, second_attacker) == 0x004, "ManRecord.second_attacker");
_Static_assert(offsetof(ManRecord, opponent) == 0x008, "ManRecord.opponent");
_Static_assert(offsetof(ManRecord, partner) == 0x00C, "ManRecord.partner");
_Static_assert(offsetof(ManRecord, state) == 0x014, "ManRecord.state");
_Static_assert(offsetof(ManRecord, step) == 0x018, "ManRecord.step");
_Static_assert(offsetof(ManRecord, place) == 0x082, "ManRecord.place");
_Static_assert(offsetof(ManRecord, number) == 0x09E, "ManRecord.number");
_Static_assert(offsetof(ManRecord, wrestler_id) == 0x0A0, "ManRecord.wrestler_id");
_Static_assert(offsetof(ManRecord, anim_frames_left) == 0x0A2, "ManRecord.anim_frames_left");
_Static_assert(offsetof(ManRecord, anim_frame) == 0x0A4, "ManRecord.anim_frame");
_Static_assert(offsetof(ManRecord, anim_id) == 0x0A6, "ManRecord.anim_id");
_Static_assert(offsetof(ManRecord, health) == 0x0AA, "ManRecord.health");
_Static_assert(offsetof(ManRecord, health_max) == 0x0AC, "ManRecord.health_max");
_Static_assert(offsetof(ManRecord, spirit) == 0x0AE, "ManRecord.spirit");
_Static_assert(offsetof(ManRecord, special) == 0x0B0, "ManRecord.special");
_Static_assert(offsetof(ManRecord, handle0C4) == 0x0C4, "ManRecord.handle0C4");
_Static_assert(offsetof(ManRecord, role) == 0x0E9, "ManRecord.role");
_Static_assert(offsetof(ManRecord, meter_bits) == 0x0EE, "ManRecord.meter_bits");
_Static_assert(offsetof(ManRecord, position) == 0x0FC, "ManRecord.position");
_Static_assert(offsetof(ManRecord, angle) == 0x10C, "ManRecord.angle");
_Static_assert(offsetof(ManRecord, body_position) == 0x120, "ManRecord.body_position");
_Static_assert(offsetof(ManRecord, distance) == 0x2B8, "ManRecord.distance");
_Static_assert(offsetof(ManRecord, body) == 0x2C4, "ManRecord.body");
_Static_assert(offsetof(ManRecord, handle2E4) == 0x2E4, "ManRecord.handle2E4");
_Static_assert(offsetof(ManRecord, anim_length) == 0x2EC, "ManRecord.anim_length");
_Static_assert(offsetof(ManRecord, handle310) == 0x310, "ManRecord.handle310");
_Static_assert(offsetof(ManRecord, handles344) == 0x344, "ManRecord.handles344");
_Static_assert(sizeof(ManRecord) == MAN_RECORD_SIZE, "ManRecord's size");

#endif
