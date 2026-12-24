/* The hand-over log (src/dev/hand_over.h). Each value is found by its N64 address through the map of the game's
 * variables (game_vars_address), which knows where every N64 offset of an object lies on the PC, so that a record whose
 * PC layout differs is still read at the right place. A value is read at the width that the PC keeps it at, which is
 * the width of the recording's kind except where a field says otherwise (pc_widths), and written as the N64's bytes
 * would show it. */
#include "dev/hand_over.h"

#include <stdio.h>
#include <string.h>

#include "game_vars.h"
#include "log_file.h"

typedef enum { KIND_U8, KIND_U16, KIND_S16, KIND_U32, KIND_S32 } FieldKind;

#define MOST_BYTES 64 /* the longest field, the button maps, has 36 */

typedef struct {
    const char *name; /* as nm_boot.js names it */
    uint32_t n64;     /* the N64 address of the first value */
    FieldKind kind;   /* as nm_boot.js reads it */
    uint32_t count;   /* values in a row */
    /* NULL: the PC keeps each value at the kind's width. Else the widths in bytes, one digit for each piece, in which
     * the PC keeps the field's bytes, from its first on: the same bytes, but whole values of the PC's own variables
     * and fields, which are in the PC's byte order. */
    const char *pc_widths;
} HandOverField;

/* nm_boot.js's HANDOVER, in its order. The roster tables and the save buffer are pointers on the PC, which the map
 * gives no N64 bytes for: they show "?". */
static const HandOverField kFields[] = {
    { "D_800A10B0 loop bits", 0x800A10B0, KIND_U32, 1, NULL },
    { "D_80097FD8 slot mode", 0x80097FD8, KIND_U8, 1, NULL },
    { "D_80097EC0 match flags", 0x80097EC0, KIND_U32, 1, NULL },
    { "D_80097EC0+0xF8 start condition [4][8]", 0x80097FB8, KIND_U8, 32, NULL },
    { "D_800A9950 rule bits", 0x800A9950, KIND_U32, 1, NULL },
    { "D_800A4038 wrestler ids", 0x800A4038, KIND_S32, 4, NULL },
    { "D_800A8958 costumes", 0x800A8958, KIND_S32, 4, NULL },
    { "D_800A5FB8+0x70 controllers", 0x800A6028, KIND_S32, 4, NULL },
    { "D_800A5FB8+0x2488 match category", 0x800A8440, KIND_S32, 1, NULL },
    { "D_8009ED0C+4 CPU levels", 0x8009ED10, KIND_S16, 4, NULL },
    { "D_800A10E4+0xC song, +0xD place", 0x800A10F0, KIND_U8, 2, NULL },
    { "D_800BD4D0+0xD0 home ring", 0x800BD5A0, KIND_U8, 1, NULL },
    { "D_8009FDEC+0x80 time-limit index", 0x8009FE6C, KIND_U8, 1, NULL },
    { "D_800A945C+6 count-out index", 0x800A9462, KIND_U8, 1, NULL },
    { "D_800A945C+0xC..+0x13 options", 0x800A9468, KIND_U8, 8, NULL },
    { "D_800BD900+0x29 tag timer index", 0x800BD929, KIND_U8, 1, NULL },
    { "D_800AA050+0x28/+0x2C seconds entry", 0x800AA078, KIND_S32, 2, NULL },
    { "D_800AA050+0x34 title index", 0x800AA084, KIND_S32, 1, NULL },
    { "D_8009ED20+4 team sizes", 0x8009ED24, KIND_U8, 4, NULL },
    { "D_800A875C+4 button maps [4][9]", 0x800A8760, KIND_U8, 36, NULL },
    { "D_800A10E4+8 result bits", 0x800A10EC, KIND_S32, 1, NULL },
    { "D_80047E90/94 roster tables", 0x80047E90, KIND_U32, 2, NULL },
    { "D_800BD4D0 entrant ids [0..7]", 0x800BD4D0, KIND_U16, 8, NULL },
    { "D_800A9358 entrant costumes [0..7]", 0x800A9358, KIND_U8, 8, NULL },
    /* a match record of 0x114 bytes: two bytes, a 16-bit value (in the PC's byte order there), then bytes */
    { "D_80097FE0 record 0 first 16 bytes", 0x80097FE0, KIND_U8, 16, "112111111111111" },
    { "D_80097FE0 record 1 first 16 bytes", 0x800980F4, KIND_U8, 16, "112111111111111" },
    { "D_80053780 seed", 0x80053780, KIND_U32, 1, NULL },
    { "D_800435F0 heap cursor, D_800A945C blocks", 0x800435F0, KIND_U32, 1, NULL },
    { "D_800A945C heap blocks", 0x800A945C, KIND_S32, 1, NULL },
    /* D_800484F0 and D_800484F2 are 16-bit variables of their own */
    { "D_800484EC HUD once, D_800484F0 model once", 0x800484EC, KIND_U32, 2, "422" },
    { "D_80047EB0 grey mode, D_80047EB2 combiner", 0x80047EB0, KIND_S16, 2, NULL },
    { "D_80052E70 mono", 0x80052E70, KIND_S32, 1, NULL },
    { "D_800457AC elimination count", 0x800457AC, KIND_S32, 1, NULL },
    { "D_800457B0 save buffer", 0x800457B0, KIND_U32, 1, NULL },
};

static FILE *g_file;
static int g_failed; /* something could not be written */

static uint32_t kind_size(FieldKind kind) {
    switch (kind) {
    case KIND_U8:
        return 1;
    case KIND_U16:
    case KIND_S16:
        return 2;
    default:
        return 4;
    }
}

static const char *kind_name(FieldKind kind) {
    static const char *const kNames[] = { "u8", "u16", "s16", "u32", "s32" };

    return kNames[kind];
}

/* Reads one value of `width` bytes (1, 2 or 4) that the PC keeps at the N64 address n64 into bytes, most significant
 * first, as the N64 holds it. Returns 0 where the map has no PC place for all of its bytes in one piece. */
static int read_piece(uint32_t n64, uint32_t width, uint8_t *bytes) {
    const uint8_t *place = game_vars_address(n64);
    const uint8_t *last = game_vars_address(n64 + width - 1);
    uint32_t value = 0;
    uint16_t half;
    uint32_t k;

    if (place == NULL || last != place + width - 1) {
        return 0;
    }
    if (width == 1) {
        value = place[0];
    } else if (width == 2) {
        memcpy(&half, place, 2);
        value = half;
    } else {
        memcpy(&value, place, 4);
    }
    for (k = 0; k < width; k++) {
        bytes[k] = (uint8_t)(value >> (8 * (width - 1 - k)));
    }
    return 1;
}

/* Reads the whole field into bytes, as the N64 holds it; known[i] says whether byte i was found. */
static void read_field(const HandOverField *field, uint8_t *bytes, int *known) {
    const uint32_t size = kind_size(field->kind);
    const uint32_t total = size * field->count;
    uint32_t at = 0;
    uint32_t piece = 0;
    uint32_t k;

    while (at < total) {
        const uint32_t width = field->pc_widths != NULL ? (uint32_t)(field->pc_widths[piece] - '0') : size;
        const int found = read_piece(field->n64 + at, width, bytes + at);

        for (k = 0; k < width; k++) {
            known[at + k] = found;
        }
        at += width;
        piece++;
    }
}

/* One value as nm_boot.js writes it, from its bytes: hex with two digits a byte for the unsigned kinds, decimal for
 * the signed ones. "?" where the map has no PC place for one of its bytes. */
static void write_value(FieldKind kind, const uint8_t *bytes, const int *known) {
    const uint32_t size = kind_size(kind);
    uint32_t value = 0;
    uint32_t k;

    for (k = 0; k < size; k++) {
        if (!known[k]) {
            fputs(" ?", g_file);
            return;
        }
        value = (value << 8) | bytes[k];
    }
    switch (kind) {
    case KIND_U8:
        fprintf(g_file, " %02X", value);
        break;
    case KIND_U16:
        fprintf(g_file, " %04X", value);
        break;
    case KIND_S16:
        fprintf(g_file, " %d", (int16_t)value);
        break;
    case KIND_U32:
        fprintf(g_file, " %08X", value);
        break;
    case KIND_S32:
        fprintf(g_file, " %d", (int32_t)value);
        break;
    }
}

int hand_over_open(const char *path) {
    hand_over_close();
    g_failed = 0;
    g_file = log_file_open(path, "match %*u at frame %*u%n");
    return g_file != NULL;
}

int hand_over_close(void) {
    if (g_file != NULL) {
        if (fclose(g_file) != 0) {
            g_failed = 1;
        }
        g_file = NULL;
    }
    return !g_failed;
}

void hand_over_write(uint32_t number, uint32_t frame) {
    uint8_t bytes[MOST_BYTES];
    int known[MOST_BYTES];
    size_t i;
    uint32_t k;

    if (g_file == NULL) {
        return;
    }
    fprintf(g_file, "match %u at frame %u\n\n", number, frame);
    for (i = 0; i < sizeof(kFields) / sizeof(kFields[0]); i++) {
        const HandOverField *field = &kFields[i];
        const uint32_t size = kind_size(field->kind);

        read_field(field, bytes, known);
        fprintf(g_file, "%08X %s (%s):", field->n64, field->name, kind_name(field->kind));
        for (k = 0; k < field->count; k++) {
            write_value(field->kind, bytes + k * size, known + k * size);
        }
        fputc('\n', g_file);
    }
    fputc('\n', g_file);
    if (ferror(g_file) || fflush(g_file) != 0) {
        g_failed = 1;
    }
}
