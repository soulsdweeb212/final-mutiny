/* The player's launch: where the game's data comes from when final-mutiny is started to play rather than for a
 * developer mode. C and C++.
 *
 * The port runs from the game's archive (src/archive.h), which it writes itself, once, from the player's ROM, into the
 * folder it keeps its files in: LibUltraShip's app folder (Ship::Context::GetAppDirectoryPath), which is the folder
 * that holds the program, or $SHIP_HOME on Linux (first_launch_choose_folder, below, sets it when the program's folder
 * cannot be written to). The port's logs, settings and save file are kept there too, never in the current folder.
 *
 * 1. With a ROM given (the first argument, or $FM_ROM): that ROM is loaded and checked. The archive is written from it
 *    when the folder has none, or has one that cannot be used (written in another format, from another ROM, or
 *    damaged), and the game then runs from the archive.
 * 2. With no ROM given: the archive in the folder, when it can be used. If not, the port looks for the ROM, under any
 *    name ending in .z64, .n64 or .v64, in the folder, in the folder that holds the AppImage (from $APPIMAGE; without
 *    an AppImage, the program's folder) and in the current folder, then (builds made beside the decompilation) the
 *    decompilation's baserom.z64; the first one that is the supported ROM (by its SHA-1) is used as in 1. For the
 *    tests, $FM_NO_DECOMP_ROM (any value) leaves the decompilation's baserom.z64 out of the search.
 * 3. When the archive cannot be written (a full disk), the game runs from the ROM this time, and the port says why. A
 *    folder the port cannot write to at all stops the player's launch first (first_launch_choose_folder).
 *
 * Adapted from Turnbuckle Dive's src/first_launch.h (MIT, Copyright (c) 2026 soulsdweeb212). */
#ifndef FM_FIRST_LAUNCH_H
#define FM_FIRST_LAUNCH_H

#include "rom.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Chooses the folder for the port's files before anything uses it, and says which it is ("Folder: ..."). On Linux,
 * when $SHIP_HOME is not set and the program's folder cannot be written to (a program installed where the player
 * cannot write), it sets $SHIP_HOME to ${XDG_DATA_HOME:-~/.local/share}/final-mutiny, as the AppImage's launcher
 * (packaging/AppRun) does for the AppImage's folder. Either way it tells the player where the files went: in a message
 * box (first_launch_tell's way) on the start that writes the archive there, printed on the others. Returns 1, or 0
 * when the chosen folder cannot be written to either ($SHIP_HOME naming such a folder; on Windows, where the folder is
 * always the program's own, a program in Program Files), after telling the player: the game cannot keep its archive,
 * save, settings or logs, so the player's launch stops (exit code 1). */
int first_launch_choose_folder(void);

/* Opens the game's data as above, into rom. rom_arg is the ROM given on the command line, or NULL. Returns:
 * - ROM_OK: rom is the archive's ROM image (rom->sparse is set), or the ROM itself when the archive could not be
 *   written; *shown is the file it came from, to show the player.
 * - ROM_WRONG_HASH: the ROM given is not the supported one; rom holds it, for the caller to report, and *shown is it.
 * - any other status: no data. *shown is the ROM given, for the caller to report, or NULL when no ROM was given and
 *   none was found; first_launch_open has then said where to put the ROM. */
RomStatus first_launch_open(const char *rom_arg, Rom *rom, const char **shown);

/* A player who starts the program by double-clicking it has no terminal to read its messages in. With
 * first_launch_boxes(1) (the player's launch without --headless), first_launch_tell also shows its text in a message
 * box; first_launch_open tells "No ROM found" this way, and src/main.c the other problems of the player's launch.
 * first_launch_tell always writes the text to stderr. */
void first_launch_boxes(int on);
void first_launch_tell(const char *text);

#ifdef __cplusplus
}
#endif

#endif
