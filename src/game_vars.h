/* The game's variables on the PC: where each one is, how its bytes in the ROM are turned into its PC layout, and the
 * functions that fill them (src/game_vars_fill.c). C only.
 *
 * The decompilation's port/game_vars.tsv lists every variable that the game files use: its N64 address, its size on
 * both machines, and how each value in it is turned. tools/game_vars.py writes C from that list into the build folder
 * when CMake configures: one variable per object, with the list as the tables below (game_vars.c),
 * and the functions whose addresses the game's tables hold (game_functions.c). None of it holds a value of the game:
 * the variables are filled from the player's ROM when the program starts.
 *
 * Adapted in part from Turnbuckle Dive's src/game_vars.h (MIT, Copyright (c) 2026 soulsdweeb212). */
#ifndef FM_GAME_VARS_H
#define FM_GAME_VARS_H

#include <stdint.h>

/* ---- The map of the game's variables ---- */

/* What a field of an object holds. The numbers are the letters of game_vars.tsv. */
typedef enum {
    GAME_VAR_VALUE_1 = '1', /* a byte */
    GAME_VAR_VALUE_2 = '2', /* a big-endian value of 2, 4 or 8 bytes, which the PC gets in its own byte order */
    GAME_VAR_VALUE_4 = '4',
    GAME_VAR_VALUE_8 = '8',
    GAME_VAR_POINTER = 'p',  /* the address of data, or 0: 4 bytes in the ROM, a pointer on the PC */
    GAME_VAR_FUNCTION = 'f', /* the address of a function, or 0: 4 bytes in the ROM, a function pointer on the PC */
    GAME_VAR_HANDLE = 'h',   /* the address of data, or 0: 4 bytes in the ROM, a handle (src/slots.h) on the PC */
    GAME_VAR_NUMBER = 'n',   /* a number or an address: 4 bytes in the ROM, 8 on the PC */
    GAME_VAR_COMMAND = 'g',  /* a display-list command: 8 bytes in the ROM, port.h's 16-byte Gfx on the PC */
} GameVarCode;

/* A field of a row: its place in the row on each machine. */
typedef struct {
    uint32_t n64;
    uint32_t pc;
    uint8_t code; /* GameVarCode */
} GameVarField;

/* count rows with the same fields, one behind the other. */
typedef struct {
    uint32_t count;
    uint32_t n64_row; /* a row's bytes on the N64 */
    uint32_t pc_row;  /* and on the PC */
    uint32_t first_field;
    uint32_t field_count;
} GameVarPart;

typedef enum {
    GAME_VAR_ZERO, /* starts as zeros */
    GAME_VAR_FILL, /* filled from the ROM, each field as its code says */
    GAME_VAR_PORT, /* the port's own: cleared when the program starts (main_start_values in game_vars_fill.c) */
} GameVarKind;

/* One object. The N64 name D_XXXXXXXX is the PC variable of the same name, of pc_bytes bytes at pc. */
typedef struct {
    const char *name;
    uint8_t *pc;
    uint32_t n64;
    uint32_t n64_bytes;
    uint32_t pc_bytes;
    uint32_t first_part;
    uint32_t part_count; /* 0: an object of zeros with the same layout on both machines */
    uint8_t section;     /* GameVarSectionId */
    uint8_t kind;        /* GameVarKind */
} GameVar;

/* The parts of the N64's memory that the variables come from. */
typedef enum {
    GAME_VARS_MAIN_DATA,
    GAME_VARS_MAIN_BSS,
    GAME_VARS_OVL4_DATA,
    GAME_VARS_OVL4_BSS,
    GAME_VARS_OTHER, /* memory outside the program's own: the frame buffers, the boot code's variables */
    GAME_VARS_SECTIONS
} GameVarSectionId;

#define GAME_VARS_NO_ROM 0xFFFFFFFFu

typedef struct {
    uint32_t start; /* N64 address */
    uint32_t end;
    uint32_t rom; /* where start is in the ROM; GAME_VARS_NO_ROM for a section that starts as zeros */
} GameVarSection;

/* The whole map. vars is sorted by N64 address. */
typedef struct {
    const GameVarSection *sections; /* GAME_VARS_SECTIONS of them */
    const GameVar *vars;
    uint32_t var_count;
    const GameVarPart *parts;
    uint32_t part_count;
    const GameVarField *fields;
    uint32_t field_count;
} GameVarMap;

/* A function whose address a table of the game holds. */
typedef struct {
    uint32_t n64;
    void (*pc)(void);
} GameVarFunction;

/* The game's map (the generated game_vars.c). */
extern const GameVarMap game_var_map;

/* The functions in the game's tables, sorted by N64 address (the generated game_functions.c). Only a program that
 * links every game file of the match can link this one. */
extern const GameVarFunction game_var_functions[];
extern const uint32_t game_var_function_count;

/* ---- Filling the variables ---- */

/* Hands over the functions that the tables' addresses are turned into. A program that links every game file calls it
 * with the two variables above before it fills anything. Without it, a function's address in the data stops the
 * program. */
void game_vars_use_functions(const GameVarFunction *functions, uint32_t count);

/* Gives the main program's variables the values they start with: those of the ROM (rom_attach in src/rom.h comes
 * first), and zeros for the others. Once, before any game code runs. */
void game_vars_load_main(void);

/* Gives overlay 4's variables the values they start with. The game's loader calls it for every match
 * (port_overlay_load in src/overlay.c). The objects stay where they are, so pointers and handles to them stay valid. */
void game_vars_load_overlay4(void);

/* The PC address of the N64 address n64 of overlay 4 or the main program. NULL if no object holds it. */
void *game_vars_address(uint32_t n64);

/* ---- What the functions above are made of, for the tests ---- */

/* Copies size bytes of the ROM, from ROM address rom on, to dst (port_rom_read in src/game.h). */
typedef void (*GameVarRead)(void *dst, uint32_t rom, uint32_t size);

/* Fills or clears every object of one section of map. A map that would read or write outside an object stops the
 * program, and so does an address that no object holds. */
void game_vars_fill_section(const GameVarMap *map, GameVarSectionId section, GameVarRead read);
/* game_vars_address for any map. */
void *game_vars_find(const GameVarMap *map, uint32_t n64);

#endif
