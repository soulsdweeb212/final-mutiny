/* The men's log (src/dev/men_log.h). Where the match log has a checksum of the four men's records, this file has their
 * bytes, so that tools/n64_compare.py can name the field that differs from the original game. A frame takes 3,444
 * bytes. The file starts with
 *
 *     "FMMENLG1", the size of a record (0x358) and the number of men (4)
 *
 * and then has for each frame
 *
 *     the number of the match, the frame, the seed of the game's random numbers, how far the match is (D_801591FC),
 *     the decision's bits (D_800A10EC), and the four records
 *
 * Every number has 4 bytes, in this computer's byte order, and so have the records, which lie as on the N64
 * (D_80159990, 0x358 bytes each). Eight fields of a record hold an address, as a handle on the PC (src/slots.h). The
 * log has the N64's address instead, so that it can be compared: the address of the variable that the handle leads to,
 * ELSEWHERE for a block of the game's heap, and NO_FIELD for a place in a variable that the N64 does not have. */
#include "dev/men_log.h"

#include <stdio.h>
#include <string.h>

#include "game.h"
#include "game_vars.h"
#include "log_file.h"
#include "slots.h"

extern uint8_t D_80159990[]; /* the four men */
extern int32_t D_801591FC;   /* the match's phase */
extern uint8_t D_800A10E4[]; /* +8: the decision's bits */
extern uint32_t D_80053780;  /* the seed of the random numbers */

#define MAN_SIZE 0x358
#define MEN 4
#define ELSEWHERE 0xFFFFFFFFu
#define NO_FIELD 0xFFFFFFFEu

/* Where a record has an address. */
static const uint16_t kAddresses[] = { 0xC4, 0x2E4, 0x310, 0x344, 0x348, 0x34C, 0x350, 0x354 };

static FILE *g_file;

/* The N64's address of the place `offset` bytes behind the start of var. */
static uint32_t place_in(const GameVar *var, uint32_t offset) {
    uint32_t n64 = var->n64;
    uint32_t pc = 0;
    uint32_t p, f;

    if (var->part_count == 0) {
        return n64 + offset;
    }
    for (p = var->first_part; p < var->first_part + var->part_count; p++) {
        const GameVarPart *part = &game_var_map.parts[p];
        const uint32_t row = part->pc_row != 0 ? (offset - pc) / part->pc_row : part->count;

        if (row < part->count) {
            const uint32_t in_row = offset - pc - row * part->pc_row;

            for (f = part->first_field; f < part->first_field + part->field_count; f++) {
                if (game_var_map.fields[f].pc == in_row) {
                    return n64 + row * part->n64_row + game_var_map.fields[f].n64;
                }
            }
            return in_row == 0 ? n64 + row * part->n64_row : NO_FIELD;
        }
        n64 += part->count * part->n64_row;
        pc += part->count * part->pc_row;
    }
    return NO_FIELD;
}

static uint32_t n64_address(uint32_t handle) {
    const uint8_t *at;
    uint32_t i;

    if (handle - (PORT_SLOT_BASE + 1) >= port_slot_count()) {
        return handle; /* 0, or a number that is no handle, which then shows as a difference */
    }
    at = port_slot_to_ptr(handle);
    for (i = 0; i < game_var_map.var_count; i++) {
        const GameVar *var = &game_var_map.vars[i];

        if (at >= var->pc && at < var->pc + var->pc_bytes) {
            return place_in(var, (uint32_t)(at - var->pc));
        }
    }
    return ELSEWHERE;
}

int men_log_open(const char *path) {
    static const uint32_t kSizes[2] = { MAN_SIZE, MEN };

    g_file = log_file_open(path, "FMMENLG1%n");
    if (g_file == NULL) {
        return 0;
    }
    fputs("FMMENLG1", g_file);
    fwrite(kSizes, sizeof(kSizes), 1, g_file);
    return 1;
}

int men_log_close(void) {
    int failed = 0;

    if (g_file != NULL) {
        failed = ferror(g_file) != 0;
        failed |= fclose(g_file) != 0;
        g_file = NULL;
    }
    return !failed;
}

void men_log_frame(uint32_t match, uint32_t frame) {
    uint32_t head[5] = { match, frame, D_80053780, (uint32_t)D_801591FC, 0 };
    uint8_t men[MEN * MAN_SIZE];
    size_t i, k;

    if (g_file == NULL) {
        return;
    }
    memcpy(&head[4], D_800A10E4 + 8, 4);
    memcpy(men, D_80159990, sizeof(men));
    for (i = 0; i < MEN; i++) {
        for (k = 0; k < sizeof(kAddresses) / sizeof(kAddresses[0]); k++) {
            uint8_t *field = men + i * MAN_SIZE + kAddresses[k];
            uint32_t word;

            memcpy(&word, field, 4);
            word = n64_address(word);
            memcpy(field, &word, 4);
        }
    }
    fwrite(head, sizeof(head), 1, g_file);
    fwrite(men, sizeof(men), 1, g_file);
}
