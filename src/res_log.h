/* The resource log: which resources the game loads, in order, each with the frame it was loaded in (src/res_log.c).
 * port_res_loaded (src/port.c) reports every resource here. Nothing is kept or written until a program asks for it, in
 * one or both of two ways: as lines of a file, and as calls of a function of its own. C and C++. */
#ifndef FM_RES_LOG_H
#define FM_RES_LOG_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Writes one line for each resource loaded from now on to the file at path (opened with src/log_file.h):
 *
 *     frame 12: resource 0x01EF
 *
 * The frame is port_frame's (src/game.h): 0 before the first one. Each line is in the file before the game goes on, so
 * the log of a run that crashes is whole. Returns 0 if the file cannot be opened; log_file_error says why. */
int res_log_open(const char *path);

/* Ends the file, if there is one. Returns 0 if a line could not be written since res_log_open, else 1. */
int res_log_close(void);

/* Calls watch(user, frame, id) for each resource loaded from now on, after its bytes are in the PC's order; NULL ends
 * that. It runs on the thread of the game that loaded the resource and must not call the game. */
typedef void (*ResLogWatch)(void *user, uint32_t frame, uint32_t id);
void res_log_watch(ResLogWatch watch, void *user);

/* For port_res_loaded only: the game has loaded resource id in this frame. */
void res_log_add(uint32_t frame, uint32_t id);

#ifdef __cplusplus
}
#endif

#endif
