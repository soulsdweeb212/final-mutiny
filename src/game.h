/* The meeting point of the port and the game's C (the files compiled from the decompilation, docs/GAME_CODE.md): the
 * game functions the port calls, the functions the port provides to the game, and the port's stand-ins for game parts
 * that are not compiled yet.
 *
 * The decompilation's include/port.h and include/port_decls.h declare the same for the game's side. Port code includes
 * this file instead, because those need the game's own headers. src/game_check.c includes both, so a build with game
 * code stops with an error if the two ever declare something differently. C, and C++ inside extern "C".
 * Adapted from Turnbuckle Dive's src/game.h (MIT, Copyright (c) 2026 soulsdweeb212). */
#ifndef FM_GAME_H
#define FM_GAME_H

#include <stdint.h>

/* Lets GCC and Clang check the arguments of every port_fatal call against its format string, as they do for printf. */
#if defined(__GNUC__)
#define FM_PRINTF_FORMAT __attribute__((format(printf, 1, 2)))
#else
#define FM_PRINTF_FORMAT
#endif

/* A function that never returns: C11's keyword, or C++'s attribute for the C++ files that include this one. */
#ifdef __cplusplus
#define FM_NORETURN [[noreturn]]
#else
#define FM_NORETURN _Noreturn
#endif

/* Resource ids run from 1 to GAME_RES_COUNT (RES_COUNT in port.h). */
#define GAME_RES_COUNT 0x4C02u

/* The 16-byte resource descriptor that the game's func_80003BD0 writes and func_80003C94 returns (ResDesc in port.h).
 * The two addresses are ROM addresses, that is offsets into the ROM image, never pointers. */
typedef struct {
    uint32_t start; /* ROM address of the resource's data */
    uint32_t end;   /* ROM address where the next resource starts */
    int32_t size;   /* size in RAM once loaded (unpacked) */
    int32_t packed; /* end - start if the resource is LZSS-compressed in ROM, else 0 */
} GameResDesc;

/* ---- Game functions the port calls (the decompilation's src/main) ---- */

/* Reads the resource table from ROM and works out every resource's size (D_80062C10, D_80062C14). The game calls it
 * once at boot; the other loader functions need it first. */
void func_80003AB0(void);
/* Writes the GameResDesc of resource id to out. An id outside 1..GAME_RES_COUNT stops the program. */
void func_80003BD0(void *out, uint16_t id);
/* Loads resource id into dst, which must hold its size: a compressed resource is unpacked by the game's LZSS unpacker
 * func_80003D64, any other is copied. Returns the resource's GameResDesc. */
GameResDesc func_80003C94(uint16_t id, void *dst);
/* The game's LZSS unpacker: packed is a resource's packed bytes as the ROM has them, a big-endian u32 of the unpacked
 * size followed by the packed stream; out receives that many bytes. The writer of the game's archive calls it
 * (src/archive_write.c). */
void func_80003D64(int *packed, uint8_t *out);
/* Frees a block of the game's heap (func_800007D4); NULL is ignored. */
void func_8000093C(void *block);

/* ---- Functions the port provides to the game (port.h declares them for the game's side) ---- */

/* Prints the message and stops the program; the game's PC code calls it where the N64 would hang or crash
 * (src/port.c). */
FM_NORETURN void port_fatal(const char *fmt, ...) FM_PRINTF_FORMAT;
/* Copies size bytes of the ROM, starting at ROM address src, to dst (src/rom.c). */
void port_rom_read(void *dst, uint32_t src, uint32_t size);
/* func_80003C94 calls this once a whole resource is in RAM (src/port.c). */
void port_res_loaded(uint32_t id, void *buf, int32_t size);
/* func_80003C94 calls this first: when a source is set (port_res_source), the source gives resource id's size bytes
 * and this returns 1; otherwise it returns 0 and the loader reads the ROM (src/port.c). */
int32_t port_res_read(uint32_t id, void *buf, int32_t size);
/* Sets where port_res_read takes resources from: the game's archive (archive_open, src/archive.h) sets it, and NULL
 * goes back to the ROM. A source returns 1 when it gave the bytes; it stops the program when it cannot. */
void port_res_source(int (*source)(uint32_t id, void *buf, int32_t size));
/* The game's heap on PC (src/game_heap.c), which the game's func_800007D4 and func_8000093C call. */
void *port_heap_alloc(uint32_t bytes);
void port_heap_free(void *block);
/* Hands the freed blocks that port_heap_free still keeps to the C library, for a program that measures the memory in
 * use where the game reads no freed block: the developer match between two matches (src/game_heap.c). */
void port_heap_release_freed(void);
/* The bytes that follow every block of the game's heap. On the N64 more memory follows each block, and the game's
 * drawing reads into it (src/game_heap.c): its loads of some pictures and texts take one row of texels more than the
 * image has. So this is the longest row that one load can name: 1,024 texels of 8 bits. */
#define PORT_HEAP_FOLLOWER 0x400
/* 1 while a frame's display lists are followed, by Fast3D or by --capture: in the asan build, only then may the bytes
 * that follow a block be read. */
void port_heap_set_drawing(int drawing);
/* For the tests: the blocks made from now on are followed by this many bytes, at most PORT_HEAP_FOLLOWER. */
void port_heap_set_follower(uint32_t bytes);

/* func_80017C64, the song requester, calls this with each song a screen asks for, before it acts on it. 1 while the
 * Sound Player holds the songs and the call is the game's own: the requester then returns at once (src/game_sdk.c,
 * game_sdk_hold_songs). */
int32_t port_song_asked(int32_t song);
/* func_8012F848, which starts an animation on a man of the match, calls this each time it changes his animation: his
 * number (0 to 3), the new animation, the one that it replaces (-1 when the game has cleared that one first, as it does
 * to start the same one again) and how the new one is blended in. It only passes the news on (src/game_sdk.c,
 * game_sdk_set_anim_hook). */
void port_anim_started(int32_t slot, int16_t anim, int16_t previous, int32_t blend);
/* func_80003138, the render thread, calls these just before and just after it chooses which of the scene's chains a
 * frame draws (func_80002730), for the draw switches. They only pass the call on (src/game_sdk.c,
 * game_sdk_set_scene_choosing). */
void port_scene_choose_begin(void);
void port_scene_choose_end(void);

/* How many times the game has called port_res_loaded since the program started (src/port.c). */
uint32_t port_res_loaded_count(void);
/* The id of the last of them; 0 before the first. */
uint32_t port_res_last(void);

/* The game's frame, counted by the program that runs the game: it calls port_set_frame with 1 when the first frame
 * starts, and so on. Until then the frame is 0. The resource log and the crash report name it (src/port.c). */
void port_set_frame(uint32_t frame);
uint32_t port_frame(void);

/* ---- Game variables that the port's own code uses ----
 * The build defines the main program's (src/game_vars.h), and src/game_data.c the two of overlay 1. */

/* The resource table as the ROM has it, big-endian, and each resource's size once loaded, in the PC's byte order. */
extern uint32_t *D_80062C10;
extern uint32_t *D_80062C14;
/* How many blocks of the game's heap are in use. */
extern int32_t D_800A945C;

/* The game data the model, sprite and picture builders read: the grey mode and the switch of the material lists,
 * func_8000C674's grey-level factors, overlay 1's picture height scale, the mesh buffer, the effect sprites' colours
 * (red, green, blue and alpha, one table each) and overlay 1's render settings for pictures (big-endian words). */
extern uint16_t D_80047EB0;
extern uint16_t D_80047EB2;
extern double D_80055B30;
extern double D_80055B40;
extern double D_80055B48;
extern double D_80103260;
extern uint8_t D_800698F0[0x600];
extern uint8_t D_80052CC4[8];
extern uint8_t D_80052CCC[8];
extern uint8_t D_80052CD4[8];
extern uint8_t D_80052CDC[8];
extern uint8_t D_F3780[48];

/* Fills the main program's variables and overlay 1's two from the attached ROM (rom_attach in src/rom.h), so the game's
 * code sees the values the N64 would. res_init (src/resources.h) calls it before any game code runs. */
void game_data_init(void);

#endif
