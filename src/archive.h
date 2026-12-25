/* The game's archive: an .o2r file (a zip archive, the kind LibUltraShip reads) that the port writes once from the
 * player's ROM, so that the port can then run without the ROM. C and C++.
 *
 * What it holds (docs/GAME_CODE.md, "The game's archive", says why):
 * - FM_ARCHIVE_RES_FILE: each resource whose stored bytes differ from every earlier one's, as the game's loader has it
 *   once unpacked (the game's LZSS, func_80003D64), in the N64's byte order. 15,340 of the 19,458 resources; the other
 *   4,118 are stored in the ROM more than once and use the file of the first copy.
 * - FM_ARCHIVE_INDEX: for each resource id, 1 to GAME_RES_COUNT, six bytes: the id whose file holds its bytes
 *   (big-endian u16), then the first 4 bytes the ROM has at the resource's start, which the game reads by themselves.
 * - FM_ARCHIVE_ROM_LOW and FM_ARCHIVE_ROM_HIGH: the ROM before the resources (the code, the overlays and the game's
 *   data) and from their table on (the table, the sound banks and the rest), as they are.
 * - FM_ARCHIVE_STAMP: a text file with the archive's format and the SHA-1 of the ROM it was written from, which the
 *   port checks when it opens the archive. There is no LibUltraShip "version" file: LibUltraShip accepts an archive
 *   that has one only through a full ResourceManager, and the stamp says more (the exact ROM, and the format).
 * Adapted from Turnbuckle Dive's src/archive.h (MIT, Copyright (c) 2026 soulsdweeb212). */
#ifndef FM_ARCHIVE_H
#define FM_ARCHIVE_H

#include <stddef.h>
#include <stdint.h>

#include "rom.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The archive's name, in the folder the port keeps its files in. */
#define FM_ARCHIVE_NAME "nomercy.o2r"
/* The format of what the archive holds. The port writes the archive again when an archive has another. */
#define FM_ARCHIVE_FORMAT 1

#define FM_ARCHIVE_STAMP "nomercy/extract.txt"
#define FM_ARCHIVE_INDEX "nomercy/res/index"
#define FM_ARCHIVE_RES_FILE "nomercy/res/%04X"
#define FM_ARCHIVE_ROM_LOW "nomercy/rom/low"
#define FM_ARCHIVE_ROM_HIGH "nomercy/rom/high"
#define FM_ARCHIVE_INDEX_ENTRY 6

/* The ROM's layout around the resources (the game's func_80003AB0 and func_80003BD0): their data runs from
 * FM_ROM_RES_DATA up to their table, which holds GAME_RES_COUNT + 1 big-endian words (each resource's start, with bit 0
 * set when the resource is packed, relative to FM_ROM_RES_DATA, and the end of the last one, which is the table's own
 * start). FM_ROM_RES_TABLE_SIZE is the table's size, the least the high range can hold. */
#define FM_ROM_RES_DATA 0x1BD150u
#define FM_ROM_RES_TABLE 0x16C31D8u
#define FM_ROM_RES_TABLE_SIZE 0x1300Cu

/* Writes the archive at path from rom, which must be the supported ROM: to path's name with ".part" added, then renamed
 * to path, so that an archive is never left half-written. Returns 0, or -1 with the reason in why. In builds with the
 * game's code only (it unpacks with the game's func_80003D64). */
int archive_write(const Rom *rom, const char *path, char *why, size_t why_size);

/* Opens the archive at path with LibUltraShip and builds from it, in rom, the ROM image the game reads: the two ROM
 * ranges, every resource stored unpacked, and of each packed resource only its first 4 bytes; the game's loader
 * (func_80003C94) then takes every resource from the archive through port_res_read. First every file of the archive
 * is read once through libzip, which checks each one's CRC-32, so that a damaged archive is refused. rom->sparse is
 * set, so port_rom_read stops the program if the game reads anything else of a packed resource. The archive stays open
 * until archive_close. Returns 0, or -1 with the reason in why: no such file, damaged, not the game's archive, written
 * from another ROM, another format, or a file missing or of the wrong size (then the port writes it again). In
 * programs that link LibUltraShip. */
int archive_open(const char *path, Rom *rom, char *why, size_t why_size);
void archive_close(void);

#ifdef __cplusplus
}
#endif

#endif
