/* The program side of the test of the game's variables (tests/game_vars/check.py). It links every game file of the
 * match, fills the variables from the ROM as the match does, the main program's with game_vars_load_main and overlay
 * 4's with the game's own loader, func_8000073C, and then does one of two things.
 *
 *     game_vars_check dump ROM [FAULT OBJECT]    writes every variable's bytes to its output, for check.py
 *     game_vars_check reload ROM [FAULT]         the match's second load of overlay 4, checked here
 *
 * dump writes text lines, each followed by the bytes it announces: "anchor ADDRESS" (the address of game_var_map, from
 * which check.py works out where the system loaded the program), "handle HANDLE ADDRESS" for each handle given out,
 * "object NAME ADDRESS BYTES" and the bytes, and "end". check.py gets everything else from elsewhere: what the bytes
 * must be from the ROM and the decompilation's map, and where each variable and function is from the program's symbols.
 * A FAULT spoils the named object after the fill, which check.py must notice: "unturned" puts its first 2-, 4- or
 * 8-byte value back into the ROM's byte order, "moved" makes its first address point 2 bytes further, and "function"
 * puts another function of the map into its first function address.
 *
 * reload notes what every variable holds after the first load, writes other values over all of them, as a match does,
 * and loads overlay 4 again. Its variables must then be as after the first load, every other one as the match left it,
 * and the handles must be the same. The faults: "no-load" leaves the second load out, "dirty" changes one variable of
 * zeros after it, "main-too" loads the main program's variables again as well.
 *
 * Exit codes: 0 all right; 1 a check failed, printed as "FAIL"; 2 wrong arguments; 77 no ROM, for CTest. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

#include "game.h"
#include "game_vars.h"
#include "rom.h"
#include "slots.h"

/* The game's loader gets a row of the overlay table by value: nine 32-bit words. */
typedef struct {
    int32_t word[9];
} OverlayRow;
void func_8000073C(OverlayRow row);
/* The rows of overlays 1 and 4 (the main loop func_80026888 passes them). */
extern unsigned char D_80052DA0[];
extern unsigned char D_80052E0C[];

static void load_overlay(const unsigned char *row) {
    OverlayRow copy;

    memcpy(&copy, row, sizeof(copy));
    func_8000073C(copy);
}

static double milliseconds(void) {
    struct timespec now;

    timespec_get(&now, TIME_UTC);
    return (double)now.tv_sec * 1e3 + (double)now.tv_nsec * 1e-6;
}

static const GameVar *find_object(const char *name) {
    uint32_t i;

    for (i = 0; i < game_var_map.var_count; i++) {
        if (strcmp(game_var_map.vars[i].name, name) == 0) {
            return &game_var_map.vars[i];
        }
    }
    return NULL;
}

/* ---- dump ---- */

/* Spoils the first field of object that fits the fault. Returns 0 if it has none. */
static int spoil(const char *fault, const GameVar *object) {
    const GameVarPart *part = &game_var_map.parts[object->first_part];
    uint32_t i;

    for (i = 0; i < part->field_count; i++) {
        const GameVarField *field = &game_var_map.fields[part->first_field + i];
        unsigned char *p = object->pc + field->pc;

        if (strcmp(fault, "unturned") == 0 && field->code >= '2' && field->code <= '8') {
            uint32_t width = (uint32_t)(field->code - '0');
            unsigned char value[8];
            uint32_t k;

            memcpy(value, p, width);
            for (k = 0; k < width; k++) {
                p[k] = value[width - 1 - k];
            }
            return 1;
        }
        if (strcmp(fault, "moved") == 0 && field->code == GAME_VAR_POINTER) {
            unsigned char *target;

            memcpy(&target, p, sizeof(target));
            target += 2;
            memcpy(p, &target, sizeof(target));
            return 1;
        }
        if (strcmp(fault, "function") == 0 && field->code == GAME_VAR_FUNCTION) {
            void (*now)(void);
            uint32_t other;

            memcpy(&now, p, sizeof(now));
            other = game_var_functions[0].pc == now;
            memcpy(p, &game_var_functions[other].pc, sizeof(now));
            return 1;
        }
    }
    return 0;
}

static int dump(void) {
    uint32_t i;

#ifdef _WIN32
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    printf("anchor %llx\n", (unsigned long long)(uintptr_t)&game_var_map);
    for (i = 1; i <= port_slot_count(); i++) {
        printf("handle %x %llx\n", PORT_SLOT_BASE + i,
               (unsigned long long)(uintptr_t)port_slot_to_ptr(PORT_SLOT_BASE + i));
    }
    for (i = 0; i < game_var_map.var_count; i++) {
        const GameVar *object = &game_var_map.vars[i];

        printf("object %s %llx %x\n", object->name, (unsigned long long)(uintptr_t)object->pc, object->pc_bytes);
        fwrite(object->pc, 1, object->pc_bytes, stdout);
    }
    printf("end\n");
    return 0;
}

/* ---- reload ---- */

static int is_overlay4(const GameVar *object) {
    return object->section == GAME_VARS_OVL4_DATA || object->section == GAME_VARS_OVL4_BSS;
}

/* What the "match" leaves in byte n of an object: never what the byte held before. */
static unsigned char other_value(unsigned char byte, uint32_t n) {
    return (unsigned char)(byte ^ (0x80 | (n & 0x7F)));
}

/* Copies every object's bytes, one object behind the other, into a new block. */
static unsigned char *copy_objects(void) {
    size_t size = 0;
    unsigned char *copy;
    unsigned char *to;
    uint32_t i;

    for (i = 0; i < game_var_map.var_count; i++) {
        size += game_var_map.vars[i].pc_bytes;
    }
    copy = malloc(size);
    if (copy == NULL) {
        port_fatal("game_vars_check: no memory for a copy of the variables");
    }
    to = copy;
    for (i = 0; i < game_var_map.var_count; i++) {
        memcpy(to, game_var_map.vars[i].pc, game_var_map.vars[i].pc_bytes);
        to += game_var_map.vars[i].pc_bytes;
    }
    return copy;
}

/* Compares every object with what it must hold after a reload: overlay 4's as in first, every other one changed. */
static int compare_objects(const unsigned char *first) {
    uint32_t wrong = 0;
    uint32_t i;
    uint32_t n;

    for (i = 0; i < game_var_map.var_count; i++) {
        const GameVar *object = &game_var_map.vars[i];

        for (n = 0; n < object->pc_bytes; n++) {
            unsigned char expected = is_overlay4(object) ? first[n] : other_value(first[n], n);

            if (object->pc[n] != expected) {
                if (wrong++ < 5) {
                    printf("FAIL: %s+0x%X is not %s\n", object->name, n,
                           is_overlay4(object) ? "as after the first load" : "as the match left it");
                }
                break;
            }
        }
        first += object->pc_bytes;
    }
    if (wrong != 0) {
        printf("FAIL: %u objects are wrong after the second load\n", wrong);
    }
    return wrong != 0;
}

static int reload(const char *fault) {
    OverlayRow row1;
    OverlayRow row4;
    unsigned char *first = copy_objects();
    uint32_t *handles = calloc(game_var_map.var_count, sizeof(*handles)); /* of each object */
    uint32_t given;
    uint32_t overlay4_objects = 0;
    double time = 0;
    uint32_t pass;
    uint32_t i;
    uint32_t n;
    int failures = 0;

    if (handles == NULL) {
        port_fatal("game_vars_check: no memory for the handles");
    }
    for (i = 0; i < game_var_map.var_count; i++) { /* as the game keeps them in its records */
        handles[i] = port_ptr_to_slot(game_var_map.vars[i].pc);
    }
    given = port_slot_count();
    memcpy(&row1, D_80052DA0, sizeof(row1));
    memcpy(&row4, D_80052E0C, sizeof(row4));
    for (i = 0; i < game_var_map.var_count; i++) {
        const GameVar *object = &game_var_map.vars[i];

        overlay4_objects += (uint32_t)is_overlay4(object);
        for (n = 0; n < object->pc_bytes; n++) {
            object->pc[n] = other_value(object->pc[n], n);
        }
    }
    /* Three more matches, as the main loop runs them: overlay 1 first, which must change nothing. */
    for (pass = 0; pass < 3; pass++) {
        double start;

        func_8000073C(row1);
        start = milliseconds();
        if (strcmp(fault, "no-load") != 0) {
            func_8000073C(row4);
        }
        time += milliseconds() - start;
        if (strcmp(fault, "main-too") == 0) {
            game_vars_load_main();
        }
        if (strcmp(fault, "dirty") == 0) {
            for (i = 0; game_var_map.vars[i].section != GAME_VARS_OVL4_BSS; i++) {
            }
            game_var_map.vars[i].pc[0] = 1;
        }
        failures += compare_objects(first);
        if (failures != 0) {
            break;
        }
        for (i = 0; i < game_var_map.var_count; i++) {
            if (is_overlay4(&game_var_map.vars[i])) {
                memset(game_var_map.vars[i].pc, 0x11 * (int)(pass + 1), game_var_map.vars[i].pc_bytes);
            }
        }
    }
    for (i = 0; i < game_var_map.var_count; i++) {
        if (port_slot_to_ptr(handles[i]) != game_var_map.vars[i].pc ||
            port_ptr_to_slot(game_var_map.vars[i].pc) != handles[i]) {
            printf("FAIL: the handle of %s changed\n", game_var_map.vars[i].name);
            failures++;
        }
    }
    if (port_slot_count() != given) {
        printf("FAIL: there were %u handles after the first load and %u after the last\n", given, port_slot_count());
        failures++;
    }
    free(handles);
    free(first);
    if (failures == 0) {
        printf("ok: overlay 4's %u objects are the same after 3 more loads (%.2f ms each), the %u others untouched, "
               "%u handles still lead to them\n",
               overlay4_objects, time / 3, game_var_map.var_count - overlay4_objects, given);
    }
    return failures != 0;
}

int main(int argc, char **argv) {
    const char *fault = argc > 3 ? argv[3] : "";
    const char *path;
    RomStatus status;
    Rom rom;
    double start;
    int is_dump = argc > 2 && strcmp(argv[1], "dump") == 0;
    int result;

    if (argc < 2 || (!is_dump && strcmp(argv[1], "reload") != 0)) {
        fprintf(stderr, "Usage: game_vars_check dump|reload [ROM [FAULT [OBJECT]]]\n");
        return 2;
    }
    path = rom_find(argc > 2 && argv[2][0] != '\0' ? argv[2] : NULL);
    status = rom_load(path, &rom);
    if (status != ROM_OK) {
        fprintf(stderr, "ROM %s: %s\n", path, rom_status_text(status));
        if (status == ROM_WRONG_HASH) {
            rom_free(&rom);
        }
        return status == ROM_NOT_FOUND ? 77 : 1;
    }
    rom_attach(&rom);
    game_vars_use_functions(game_var_functions, game_var_function_count);
    start = milliseconds();
    game_vars_load_main();
    fprintf(stderr, "the main program's variables filled in %.2f ms", milliseconds() - start);
    start = milliseconds();
    load_overlay(D_80052E0C);
    fprintf(stderr, ", overlay 4's in %.2f ms\n", milliseconds() - start);
    if (is_dump) {
        const GameVar *object = argc > 4 ? find_object(argv[4]) : NULL;

        if (argc > 3 && (object == NULL || !spoil(fault, object))) {
            fprintf(stderr, "game_vars_check: %s has no field to spoil\n", argc > 4 ? argv[4] : "no object");
            return 2;
        }
        result = dump();
    } else {
        result = reload(fault);
    }
    rom_free(&rom);
    return result;
}
