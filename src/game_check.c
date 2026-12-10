/* A check, not code: this file is compiled with the game's settings and never linked. It stops the build if src/game.h
 * (the port's declarations of what it shares with the game) ever disagrees with the decompilation's include/port.h and
 * include/port_decls.h (the game's declarations of the same).
 * - Each function and variable that both sides declare is declared twice here, and the compiler rejects two
 *   declarations of one name with different types.
 * - The asserts below compare what the compiler does not: the two descriptor types (which must stay separate types,
 *   one per side), member by member, and the resource count.
 * - func_80003C94 returns a descriptor, and two struct types are never the same type in C, so its two declarations
 *   cannot both be seen here. game.h's is renamed while it is read, and each is compared with the type written below.
 * Adapted from Turnbuckle Dive's src/game_check.c (MIT, Copyright (c) 2026 soulsdweeb212). */

/* The game's types, then port.h and port_decls.h. Game files include system headers before common.h, because port.h
 * renames some C library functions (bzero, for example); the headers below declare none of those, and coming after
 * common.h lets <stddef.h> replace common.h's NULL without a warning. */
#include "common.h"

#include <stddef.h>

#define func_80003C94 fm_game_h_func_80003C94
#include "game.h"
#undef func_80003C94

_Static_assert(GAME_RES_COUNT == RES_COUNT, "src/game.h and port.h count a different number of resources");
_Static_assert(sizeof(GameResDesc) == sizeof(ResDesc), "GameResDesc (src/game.h) and ResDesc (port.h) differ in size");

/* A member must be at the same offset and have the same type in both. The type counts even where the size stays the
 * same: a size that became unsigned on one side only would make the port's "size < 0" checks dead code. GCC and Clang,
 * the only compilers that build game code, both have __builtin_types_compatible_p and __typeof__. */
#define FM_SAME_MEMBER(member)                                                                                         \
    (offsetof(GameResDesc, member) == offsetof(ResDesc, member) &&                                                     \
     __builtin_types_compatible_p(__typeof__(((GameResDesc *)0)->member), __typeof__(((ResDesc *)0)->member)))
_Static_assert(FM_SAME_MEMBER(start), "GameResDesc.start and ResDesc.start differ in offset or type");
_Static_assert(FM_SAME_MEMBER(end), "GameResDesc.end and ResDesc.end differ in offset or type");
_Static_assert(FM_SAME_MEMBER(size), "GameResDesc.size and ResDesc.size differ in offset or type");
_Static_assert(FM_SAME_MEMBER(packed), "GameResDesc.packed and ResDesc.packed differ in offset or type");

_Static_assert(__builtin_types_compatible_p(__typeof__(&func_80003C94), ResDesc (*)(uint16_t, void *)),
               "port_decls.h declares func_80003C94 differently from the type checked here");
_Static_assert(__builtin_types_compatible_p(__typeof__(&fm_game_h_func_80003C94), GameResDesc (*)(uint16_t, void *)),
               "src/game.h declares func_80003C94 differently from the type checked here");
