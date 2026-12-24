/* Fills the game's variables from the player's ROM (src/game_vars.h says what the map of them holds).
 *
 * The N64 copies the main program from the ROM into memory once, at start, and an overlay each time the game loads it;
 * its data then has the values that the ROM holds, big-endian and with 4-byte addresses. On the PC each object is a C
 * variable of its own, so the bytes are turned one field at a time: a value gets the PC's byte order, an address
 * becomes a pointer to the PC variable that stands for the same N64 memory, and a field behind an address moves to its
 * place in the PC's layout.
 *
 * Every number of the map is checked before it is used: a wrong map stops the program with the name of the object, and
 * never writes outside it.
 *
 * Adapted in part from Turnbuckle Dive's src/game_vars.c (MIT, Copyright (c) 2026 soulsdweeb212). */
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "game_vars.h"
#include "slots.h"

/* One field on its way from the ROM to the PC variable, for the messages. */
typedef struct {
    const GameVarMap *map;
    const GameVar *var;
    uint32_t offset; /* the field's N64 offset in the object */
} Place;

static const GameVarFunction *g_functions;
static uint32_t g_function_count;

/* The sections that are in the N64's memory now (game_vars_set_in_memory): every one until the first call. */
static uint32_t g_in_memory = 0xFFFFFFFFu;

void game_vars_use_functions(const GameVarFunction *functions, uint32_t count) {
    g_functions = functions;
    g_function_count = count;
}

static uint32_t read_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

/* ---- Turning an N64 address into a PC address ---- */

const GameVar *game_vars_find_in_section(const GameVarMap *map, GameVarSectionId section, uint32_t n64) {
    const GameVarSection *place = &map->sections[section];
    uint32_t lo = place->first_var;
    uint32_t hi = place->first_var + place->var_count;

    if (n64 < place->start || n64 >= place->end || hi > map->var_count) {
        return NULL;
    }
    while (lo < hi) { /* binary search for the first object of the section behind n64 */
        uint32_t mid = lo + (hi - lo) / 2;

        if (map->vars[mid].n64 <= n64) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    if (lo == place->first_var) {
        return NULL;
    }
    const GameVar *var = &map->vars[lo - 1];
    if (n64 - var->n64 >= var->n64_bytes) {
        return NULL;
    }
    return var;
}

/* The object that holds n64 in the sections that are in memory now. Two such objects would mean that the sections in
 * memory are not one configuration of the N64's memory (tools/game_vars.py checks the map's): the program stops. */
static const GameVar *find_var(const GameVarMap *map, uint32_t n64) {
    const GameVar *found = NULL;
    int section;

    for (section = 0; section < GAME_VARS_SECTIONS; section++) {
        if (!(g_in_memory & GAME_VARS_BIT(section))) {
            continue;
        }
        const GameVar *var = game_vars_find_in_section(map, (GameVarSectionId)section, n64);
        if (var == NULL) {
            continue;
        }
        if (found != NULL) {
            port_fatal("game_vars: the address 0x%08X lies in %s and in %s, which are not in memory together; "
                       "say which overlays are loaded first (game_vars_set_in_memory)",
                       n64, found->name, var->name);
        }
        found = var;
    }
    return found;
}

/* Where byte `offset` of the object on the N64 is in the PC variable. An object with the same layout on both machines
 * has it at the same offset. Else the field that holds the byte says where it is; a byte of padding has no place. */
static int find_offset(const GameVarMap *map, const GameVar *var, uint32_t offset, uint32_t *pc) {
    uint32_t n64_start = 0;
    uint32_t pc_start = 0;
    uint32_t moved = 0;
    uint32_t i;
    uint32_t j;

    for (i = 0; i < var->part_count; i++) {
        moved |= map->parts[var->first_part + i].n64_row != map->parts[var->first_part + i].pc_row;
    }
    if (!moved) {
        *pc = offset;
        return offset < var->pc_bytes;
    }
    for (i = 0; i < var->part_count; i++) {
        const GameVarPart *part = &map->parts[var->first_part + i];
        uint32_t in_part = offset - n64_start;

        if (in_part < part->count * part->n64_row) {
            uint32_t row = in_part / part->n64_row;
            uint32_t in_row = in_part % part->n64_row;

            for (j = 0; j < part->field_count; j++) {
                const GameVarField *field = &map->fields[part->first_field + j];
                uint32_t width = 4; /* the N64 bytes of a field: 4 for an address */

                if (field->code >= GAME_VAR_VALUE_1 && field->code <= GAME_VAR_VALUE_8) {
                    width = (uint32_t)(field->code - '0');
                } else if (field->code == GAME_VAR_COMMAND) {
                    width = 8;
                }
                if (in_row >= field->n64 && in_row - field->n64 < width) {
                    if (in_row != field->n64 && field->code > GAME_VAR_VALUE_8) {
                        return 0; /* the middle of an address: the PC's bytes there mean something else */
                    }
                    *pc = pc_start + row * part->pc_row + field->pc + (in_row - field->n64);
                    return *pc < var->pc_bytes;
                }
            }
            return 0;
        }
        n64_start += part->count * part->n64_row;
        pc_start += part->count * part->pc_row;
    }
    return 0;
}

void *game_vars_find(const GameVarMap *map, uint32_t n64) {
    const GameVar *var = find_var(map, n64);
    uint32_t offset;

    if (var == NULL || !find_offset(map, var, n64 - var->n64, &offset)) {
        return NULL;
    }
    return var->pc + offset;
}

void *game_vars_address(uint32_t n64) {
    return game_vars_find(&game_var_map, n64);
}

/* The pointer for an address that the game's data holds. */
static void *resolve(const Place *place, uint32_t n64) {
    void *p = game_vars_find(place->map, n64);

    if (p == NULL) {
        port_fatal("game_vars: %s+0x%X holds the address 0x%08X, where the map of the game's variables has no object",
                   place->var->name, place->offset, n64);
    }
    return p;
}

static void (*resolve_function(const Place *place, uint32_t n64))(void) {
    uint32_t lo = 0;
    uint32_t hi = g_function_count;

    if (g_functions == NULL) {
        port_fatal("game_vars: %s+0x%X holds the function 0x%08X, but this program has no table of the game's "
                   "functions (game_vars_use_functions)",
                   place->var->name, place->offset, n64);
    }
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2;

        if (g_functions[mid].n64 == n64) {
            return g_functions[mid].pc;
        }
        if (g_functions[mid].n64 < n64) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    port_fatal("game_vars: %s+0x%X holds the function 0x%08X, which the map of the game's variables does not list",
               place->var->name, place->offset, n64);
}

/* ---- Turning one field ---- */

/* The whole of the N64's memory as a program sees it: 8 MiB from 0x80000000. */
static int is_n64_address(uint32_t word) {
    return word >= 0x80000000u && word < 0x80800000u;
}

/* A field that holds a number in some rows and an address in others. The game tells them apart by their size, on the
 * N64 by 0x80000000, so the PC's address must be above that too. */
static uint64_t turn_number(const Place *place, uint32_t word) {
    uintptr_t p;

    if (!is_n64_address(word)) {
        return (uint64_t)(int64_t)(int32_t)word;
    }
    p = (uintptr_t)resolve(place, word);
    if (p < 0x80000000u) {
        port_fatal("game_vars: %s+0x%X: the PC address %p of 0x%08X could be taken for a number", place->var->name,
                   place->offset, (void *)p, word);
    }
    return p;
}

/* A display-list command. Its second word is an address in the commands that load from memory; every other second word
 * is a number and stays as it is. */
static void turn_command(const Place *place, uint8_t *to, const uint8_t *from) {
    uint32_t w0 = read_be32(from);
    uint32_t w1 = read_be32(from + 4);
    uintptr_t words[2];

    words[0] = w0;
    words[1] = w1;
    switch (w0 >> 24) {
    case 0x01: /* G_VTX */
    case 0xDA: /* G_MTX */
    case 0xDC: /* G_MOVEMEM */
    case 0xDE: /* G_DL */
    case 0xFD: /* G_SETTIMG */
    case 0xFE: /* G_SETZIMG */
    case 0xFF: /* G_SETCIMG */
        /* A physical address (0x00050878) names the same place as the CPU's address (0x80050878). */
        words[1] = (uintptr_t)resolve(place, w1 | 0x80000000u);
        if (words[1] & 1) {
            port_fatal("game_vars: %s+0x%X: a display-list command holds the odd PC address %p", place->var->name,
                       place->offset, (void *)words[1]);
        }
        break;
    case 0xDB: /* G_MOVEWORD; index 6 sets a segment's address */
        if (((w0 >> 16) & 0xFF) == 6) {
            port_fatal("game_vars: %s+0x%X: a display list sets a segment, which is not supported", place->var->name,
                       place->offset);
        }
        break;
    default:
        break;
    }
    memcpy(to, words, sizeof(words));
}

/* The bytes a field takes on each machine; 0 for a code that does not exist. */
static void field_widths(uint8_t code, uint32_t *n64, uint32_t *pc) {
    switch (code) {
    case GAME_VAR_VALUE_1:
    case GAME_VAR_VALUE_2:
    case GAME_VAR_VALUE_4:
    case GAME_VAR_VALUE_8:
        *n64 = *pc = (uint32_t)(code - '0');
        break;
    case GAME_VAR_POINTER:
    case GAME_VAR_FUNCTION:
    case GAME_VAR_NUMBER:
        *n64 = 4;
        *pc = 8;
        break;
    case GAME_VAR_HANDLE:
        *n64 = *pc = 4;
        break;
    case GAME_VAR_COMMAND:
        *n64 = 8;
        *pc = 16;
        break;
    default:
        *n64 = *pc = 0;
        break;
    }
}

static void turn_field(const Place *place, uint8_t code, uint8_t *to, const uint8_t *from) {
    uint32_t width;
    uint32_t i;

    switch (code) {
    case GAME_VAR_POINTER: {
        uint32_t word = read_be32(from);
        void *p = word != 0 ? resolve(place, word) : NULL;

        memcpy(to, &p, sizeof(p));
        break;
    }
    case GAME_VAR_FUNCTION: {
        uint32_t word = read_be32(from);
        void (*function)(void) = word != 0 ? resolve_function(place, word) : NULL;

        memcpy(to, &function, sizeof(function));
        break;
    }
    case GAME_VAR_HANDLE: {
        uint32_t word = read_be32(from);
        uint32_t handle = word != 0 ? port_ptr_to_slot(resolve(place, word)) : 0;

        memcpy(to, &handle, sizeof(handle));
        break;
    }
    case GAME_VAR_NUMBER: {
        uint64_t value = turn_number(place, read_be32(from));

        memcpy(to, &value, sizeof(value));
        break;
    }
    case GAME_VAR_COMMAND:
        turn_command(place, to, from);
        break;
    default: /* a value: its bytes in the other order */
        width = (uint32_t)(code - '0');
        for (i = 0; i < width; i++) {
            to[i] = from[width - 1 - i];
        }
        break;
    }
}

/* ---- Filling objects ---- */

_Noreturn static void bad_map(const GameVar *var, const char *what) {
    port_fatal("game_vars: the map of the game's variables is wrong for %s: %s", var->name, what);
}

/* Checks every offset the map gives for var, so that turning it stays inside its bytes on both machines. The sums are
 * made in 64 bits: none of them can wrap around. */
static void check_var(const GameVarMap *map, const GameVar *var) {
    const GameVarSection *section = &map->sections[var->section];
    uint64_t n64 = 0;
    uint64_t pc = 0;
    uint32_t i;
    uint32_t j;

    if (var->pc == NULL || var->pc_bytes == 0 || var->n64_bytes == 0) {
        bad_map(var, "it has no bytes");
    }
    if (var->n64 < section->start || (uint64_t)var->n64 + var->n64_bytes > section->end) {
        bad_map(var, "it is not inside its section");
    }
    if ((uint64_t)var->first_part + var->part_count > map->part_count) {
        bad_map(var, "its parts are not in the table");
    }
    for (i = 0; i < var->part_count; i++) {
        const GameVarPart *part = &map->parts[var->first_part + i];

        if ((uint64_t)part->first_field + part->field_count > map->field_count) {
            bad_map(var, "its fields are not in the table");
        }
        if (part->count == 0 || part->n64_row == 0 || part->pc_row == 0) {
            bad_map(var, "a part is empty");
        }
        for (j = 0; j < part->field_count; j++) {
            const GameVarField *field = &map->fields[part->first_field + j];
            uint32_t n64_width;
            uint32_t pc_width;

            field_widths(field->code, &n64_width, &pc_width);
            if (n64_width == 0) {
                bad_map(var, "a field has an unknown code");
            }
            if ((uint64_t)field->n64 + n64_width > part->n64_row || (uint64_t)field->pc + pc_width > part->pc_row) {
                bad_map(var, "a field is outside its row");
            }
        }
        n64 += (uint64_t)part->count * part->n64_row;
        pc += (uint64_t)part->count * part->pc_row;
        if (n64 > var->n64_bytes || pc > var->pc_bytes) {
            bad_map(var, "its parts are larger than the object");
        }
    }
    if (var->part_count != 0 ? n64 != var->n64_bytes || pc != var->pc_bytes : var->kind == GAME_VAR_FILL) {
        bad_map(var, "its parts do not cover the object");
    }
}

static void fill_var(const GameVarMap *map, const GameVar *var, GameVarRead read) {
    uint32_t rom = map->sections[var->section].rom + (var->n64 - map->sections[var->section].start);
    uint8_t *bytes = malloc(var->n64_bytes);
    const uint8_t *from = bytes;
    uint8_t *to = var->pc;
    Place place;
    uint32_t i;
    uint32_t j;
    uint32_t row;

    if (bytes == NULL) {
        port_fatal("game_vars: no memory for %s (0x%X bytes)", var->name, var->n64_bytes);
    }
    read(bytes, rom, var->n64_bytes);
    memset(var->pc, 0, var->pc_bytes); /* the bytes between the fields */
    place.map = map;
    place.var = var;
    for (i = 0; i < var->part_count; i++) {
        const GameVarPart *part = &map->parts[var->first_part + i];

        for (row = 0; row < part->count; row++) {
            for (j = 0; j < part->field_count; j++) {
                const GameVarField *field = &map->fields[part->first_field + j];

                place.offset = (uint32_t)(from - bytes) + field->n64;
                turn_field(&place, field->code, to + field->pc, from + field->n64);
            }
            from += part->n64_row;
            to += part->pc_row;
        }
    }
    free(bytes);
}

void game_vars_fill_section(const GameVarMap *map, GameVarSectionId section, GameVarRead read) {
    uint32_t i;

    for (i = 0; i < map->var_count; i++) {
        const GameVar *var = &map->vars[i];

        if (var->section >= GAME_VARS_SECTIONS) {
            bad_map(var, "its section does not exist");
        }
        if (var->section != section) {
            continue;
        }
        check_var(map, var);
        if (i > 0 && map->vars[i - 1].section == section &&
            (uint64_t)map->vars[i - 1].n64 + map->vars[i - 1].n64_bytes > var->n64) {
            bad_map(var, "it lies over the object before it, or the list is not sorted");
        }
        if (var->kind == GAME_VAR_FILL) {
            if (map->sections[section].rom == GAME_VARS_NO_ROM) {
                bad_map(var, "its section is not in the ROM");
            }
            fill_var(map, var, read);
        } else {
            memset(var->pc, 0, var->pc_bytes);
        }
    }
}

/* ---- The game's own map ---- */

/* The values that the N64's boot code leaves outside the program. D_80000300 is libultra's osTvType, which the N64 sets
 * from the console: 1 is NTSC, the only region of the supported ROM. D_8000030C (the developer boot's map) is
 * osResetType, 0 for a cold start, the console switched on; it stays as game_vars_load_main cleared it. */
static void main_start_values(void) {
    uint32_t tv_type = 1;
    const GameVar *var = game_vars_find_in_section(&game_var_map, GAME_VARS_OTHER, 0x80000300u);

    if (var != NULL && var->pc_bytes >= sizeof(tv_type)) {
        memcpy(var->pc, &tv_type, sizeof(tv_type));
    }
}

void game_vars_load_main(void) {
    game_vars_fill_section(&game_var_map, GAME_VARS_OTHER, port_rom_read);
    game_vars_fill_section(&game_var_map, GAME_VARS_MAIN_BSS, port_rom_read);
    game_vars_fill_section(&game_var_map, GAME_VARS_MAIN_DATA, port_rom_read);
    main_start_values();
}

int game_vars_has_section(GameVarSectionId section) {
    const GameVarSection *place = &game_var_map.sections[section];
    int has = place->end > place->start;
    return has;
}

void game_vars_load_overlay(int number) {
    switch (number) {
    case 1:
        game_vars_fill_section(&game_var_map, GAME_VARS_OVL1_BSS, port_rom_read);
        game_vars_fill_section(&game_var_map, GAME_VARS_OVL1_DATA, port_rom_read);
        break;
    case 2:
        game_vars_fill_section(&game_var_map, GAME_VARS_OVL2_BSS, port_rom_read);
        game_vars_fill_section(&game_var_map, GAME_VARS_OVL2_DATA, port_rom_read);
        game_vars_fill_section(&game_var_map, GAME_VARS_OVERLAYS_BSS, port_rom_read);
        break;
    case 3:
        game_vars_fill_section(&game_var_map, GAME_VARS_OVL3_BSS, port_rom_read);
        game_vars_fill_section(&game_var_map, GAME_VARS_OVL3_DATA, port_rom_read);
        game_vars_fill_section(&game_var_map, GAME_VARS_OVERLAYS_BSS, port_rom_read);
        break;
    case 5:
        game_vars_fill_section(&game_var_map, GAME_VARS_OVL5_BSS, port_rom_read);
        game_vars_fill_section(&game_var_map, GAME_VARS_OVL5_DATA, port_rom_read);
        game_vars_fill_section(&game_var_map, GAME_VARS_OVERLAYS_BSS, port_rom_read);
        break;
    case 4:
        game_vars_fill_section(&game_var_map, GAME_VARS_OVL4_BSS, port_rom_read);
        game_vars_fill_section(&game_var_map, GAME_VARS_OVL4_DATA, port_rom_read);
        game_vars_fill_section(&game_var_map, GAME_VARS_OVERLAYS_BSS, port_rom_read);
        break;
    default:
        port_fatal("game_vars_load_overlay: overlay %d has no variables in this program", number);
    }
}

void game_vars_set_in_memory(uint32_t sections) {
    g_in_memory = sections;
}
