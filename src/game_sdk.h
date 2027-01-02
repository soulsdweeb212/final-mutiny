/* The port's versions of the Nintendo and sound functions that the match program calls (src/game_sdk.c), and the
 * hooks through which a program that runs the game sees its frames, paces them and gives it its controllers. C and C++.
 *
 * A program runs the game like this:
 *
 *     game_sdk_set_hooks(&hooks);                         optional: without hooks it runs at full speed, unseen
 *     game_sdk_run(func_80026888, func_80000F8C());       returns after game_sdk_stop()
 *
 * Adapted in part from Turnbuckle Dive's src/game_sdk.h (MIT, Copyright (c) 2026 soulsdweeb212). */
#ifndef FM_GAME_SDK_H
#define FM_GAME_SDK_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- For the program that runs the game ---- */

/* One controller's state as the game reads it: the N64's button bits (A is 0x8000) and stick. */
typedef struct {
    uint16_t buttons;
    int8_t stick_x;
    int8_t stick_y;
} GamePad;

/* One graphics task, as the draw hook gets it. The commands and everything they point at belong to the game, which
 * writes over them later: the hook draws them, or copies them, before it returns. */
typedef struct {
    const void *commands; /* the display list: port.h's 16-byte Gfx, the last one G_ENDDL */
    uint32_t count;       /* how many commands, the last one included */
    void *framebuffer;    /* the frame buffer the game draws this frame into (port.h's GfxTask.framebuffer) */
    int last;             /* 1 for the frame's last task: the N64 shows the frame buffer after it */
} GameSdkTask;

/* What a program that runs the game provides. Every function may be NULL. All of them are called on the thread that
 * called game_sdk_run, while the game stands still, so they may use the window and read the game's variables. They must
 * not call a game function that waits for a message. */
typedef struct {
    void *user; /* the first argument of every hook */
    /* Draws one graphics task. The game takes it as finished when the hook returns. */
    void (*draw)(void *user, const GameSdkTask *task);
    /* One vertical retrace, of which the N64 has 60 a second: a program that shows the game waits here for the next
     * one. It should wait until retrace `number` is due by a clock of its own, and return at once when that moment has
     * passed: on the N64 the retraces go on while the game works. number counts them from 1. The game only sees the
     * retraces that it waits for, two for each frame it draws. */
    void (*retrace)(void *user, uint32_t number);
    /* Fills the four controllers' states, which are all zeros (nothing pressed) when it is called. Called once for each
     * time the game reads the controllers. */
    void (*read_pads)(void *user, GamePad pads[4]);
} GameSdkHooks;

/* Sets the hooks (copied), or none with NULL. */
void game_sdk_set_hooks(const GameSdkHooks *hooks);

/* Which controllers are plugged in: bit n for controller n + 1. All four (0xF) at first. The game sees a change the
 * next time it reads the controllers. A controller taken out loses its Rumble Pak, and the pak's motor stops. */
void game_sdk_set_plugged(unsigned ports);

/* Which plugged-in controllers have a Rumble Pak: bit n for controller n + 1; none at first. The game looks for paks
 * every few frames, so it sees a new one soon. A pak taken out while its motor runs is stopped. */
void game_sdk_set_rumble_paks(unsigned paks);

/* The function that starts (on 1) or stops (on 0) the motor of controller `channel`'s Rumble Pak (0 to 3), when the
 * game asks or a pak goes; NULL, as at first, for none. It is called on the thread that called game_sdk_run, or on the
 * program's own thread when the program itself changes the paks. */
void game_sdk_set_rumble(void (*rumble)(int channel, int on));

/* 1: stops every running motor for as long as the program holds the game still (as while the Gfx Debugger shows a
 * frame), without the game knowing; 0: starts again those that the game has left running. */
void game_sdk_hold_rumble(int hold);

/* Gives the function that draws one of the game's random numbers (the game's func_80036110), or NULL, as at first, for
 * none. It takes the place of the N64's idle thread, which draws them without end while the game waits, so that the
 * game never goes through the same numbers twice. The port draws one for every second retrace that the game waits for.
 * A frame takes two, so that is one for each frame; a wait without a frame, as while a match loads, follows the same
 * rule. Nothing in it depends on a clock, so the same input gives the same numbers on every run. */
void game_sdk_set_idle_random(uint32_t (*draw)(void));

/* Runs the game: entry (func_80026888) in a thread of its own, with the priority that the N64 gives it, until entry
 * returns, which func_80026888 never does, or until game_sdk_stop is called. task_queue is the address of the queue
 * that the game sends its graphics tasks to (func_80000F8C's result); NULL if it sends none.
 * The game's threads are gone when this returns, but the game's variables are as it left them. */
void game_sdk_run(void (*entry)(void), const void *task_queue);

/* Ends game_sdk_run. Called by a hook, it takes effect when the hook returns. Called on one of the game's threads, by a
 * function of the port that the game has called, it does not return. */
void game_sdk_stop(void);

/* How many retraces the game has waited for since game_sdk_run started. */
uint32_t game_sdk_retraces(void);

/* ---- Sound ----
 * The game's libmus calls go to the port's music player (src/audio/music.h), which ticks once a retrace. */

/* Someone watching the game's calls to libmus, as the sound log does: `call` after each call, with libmus's name for it,
 * its count arguments (a pointer argument is left out) and its answer (0 for a function that gives none); `tick` before
 * each tick of the player, with the retrace's number. Either may be NULL. Called on a game thread. */
typedef struct {
    void (*call)(void *user, const char *name, int count, const int32_t *arguments, int32_t answer);
    void (*tick)(void *user, uint32_t retrace);
    void *user;
} GameSdkSoundWatch;

/* Starts (or with NULL stops) watching; the record must stay as long as it is watched. */
void game_sdk_set_sound_watch(const GameSdkSoundWatch *watch);

/* Where the player's six synthesizer calls go (src/audio/music.h, MusicVoices; copied); NULL for nowhere. */
struct MusicVoices;
void game_sdk_set_sound_voices(const struct MusicVoices *voices);

/* The player itself, for the tests and the sound log. */
struct Music;
struct Music *game_sdk_music(void);

/* ---- The Sound Player's hold on the songs (src/dev/sound_player_game.h) ----
 * The game's screens ask for their song at every frame through func_80017C64, the song requester, which tells the port
 * first (port_song_asked). While the Sound Player plays a song it holds the songs: the game's own requests then return
 * at once, without touching the requester's state, and the game's own libmus calls neither start a song, nor stop the
 * songs with MusStop, nor stop a held song with MusHandleStop. The Sound Player's own requests run between
 * game_sdk_player_calls(1) and (0), as a screen's would. Nothing is held unless the Sound Player is used. */

/* The most song handles held at once: the requester's song or jingle, and the four parts of a layered song. */
#define GAME_SDK_HELD_SONGS 5

/* 1: holds the songs, from the screen the game is on now; 0: gives them back. Either forgets the held handles. */
void game_sdk_hold_songs(int hold);
/* 1 around the Sound Player's own calls into the game, which are let through; 0 after them. */
void game_sdk_player_calls(int on);
/* The handles of the Sound Player's song (count of them, at most GAME_SDK_HELD_SONGS), which the game's MusHandleStop
 * leaves alone while held; game_sdk_held_songs gives them back and returns their count. */
void game_sdk_set_held_songs(const int32_t *handles, int count);
int game_sdk_held_songs(int32_t handles[GAME_SDK_HELD_SONGS]);
/* 1 when, since the hold started, the game's screens have asked for another song than the first they asked for: a new
 * screen, whose own song should then play again. 0 while nothing is held. (The Sound Player also watches the overlays
 * and the screens' own variables, which only a program with the game's code has.) */
int game_sdk_scene_changed(void);
/* The song the game's screens last asked for (0 to 0x4F), the Sound Player's requests left out; -1 before the first. */
int32_t game_sdk_song_asked(void);
/* For the tests (final-mutiny --dev-boot ... --fault song-hold): the game's requests go on while the songs are held, as
 * in Turnbuckle Dive's hold, which No Mercy's layered menu songs break. */
void game_sdk_plant_song_hold_fault(void);

/* ---- The game's animations ----
 * Who hears of each animation that the game starts on a man of the match (port_anim_started in src/game.h, which the
 * game's func_8012F848 calls): the man's number, 0 to 3, the new and the previous animation (-1: cleared before, as the
 * game does to start the same one again) and the blend. NULL, the default, hears nothing. The hook runs on the game's
 * thread in the middle of its frame, so it may only take notes. The Player Console sets it (src/dev/man_records.h).
 * Adapted from Turnbuckle Dive's src/game_sdk.h (MIT, Copyright (c) 2026 soulsdweeb212). */
void game_sdk_set_anim_hook(void (*hook)(int slot, int anim, int previous, int blend));
/* For the tests (final-mutiny-match --fault anim-hook): the hook hears nothing. */
void game_sdk_plant_anim_hook_fault(void);

/* ---- The scene's choice ----
 * What runs just before and just after the game's render thread chooses what a frame draws (port_scene_choose_begin and
 * _end in src/game.h, which the game's func_80003138 calls). NULL, the default: nothing. The draw switches use them
 * (src/draw_switches.h). Both run on the render thread, and no other thread of the game runs between them. */
void game_sdk_set_scene_choosing(void (*begin)(void), void (*end)(void));

/* ---- The save file (src/game_saves.c) ----
 * The cartridge's 128 KiB flash chip kept in one file: the chip's bytes in the N64's order, as the game writes them.
 * A program that wants one calls game_saves_use_file before the game runs, and game_saves_flush at each frame's end
 * and when the game stops. Without a file the chip is blank at each start and lives in memory only. */

/* How game_saves_use_file found the file. */
typedef enum {
    GAME_SAVES_FILE_READ,      /* the chip is the file's bytes */
    GAME_SAVES_FILE_MISSING,   /* no file: the chip starts erased, and the first write makes the file */
    GAME_SAVES_FILE_PROJECT64, /* a Project64 .fla, turned into the N64's order; the original was copied beside it
                                * first (game_saves_use_file says where), and the save file was then written at once
                                * in the N64's order */
    GAME_SAVES_FILE_REFUSED    /* unreadable, or of a size no flash image has: the chip starts erased, and the file is
                                * never written (so a file someone cares about is not lost); the error log says why */
} GameSavesFile;

/* Keeps the chip in the file at path from now on: reads it now, and writes it at each game_saves_flush after the game
 * has written or erased the chip. Says on stdout, and for a problem on stderr and the error log, what it found. */
GameSavesFile game_saves_use_file(const char *path);

/* Writes the whole chip to the save file if the game has written to it or erased it since the last time: into the file
 * with ".new" added to its name first, which then takes the save file's place, so that a program stopped while
 * writing leaves the old file whole. A save that takes the game several writes reaches the file once. Returns 0 if the
 * file could not be written (after saying so on stderr and the error log), else 1, also when there is nothing to do. */
int game_saves_flush(void);

/* For the tests (final-mutiny --dev-boot FRAMES --fault save-write): the next write of the save file stops the program
 * with port_fatal when half the chip is in the ".new" file, as a crash in the middle of a write would. */
void game_saves_plant_write_fault(void);

/* ---- For the game ----
 * The functions that the game's files call, with Nintendo's names beside them. game_sdk.c says what each does. Where
 * port_decls.h declares one, the types are the same: tests/game_sdk/frame_game.c includes both, so a difference stops
 * the build. The game's files declare the others themselves, some with other types that pass the same values (an s32 0
 * for "no message", void for a result that nobody reads). */

/* libultra: message queues, events and threads */
void func_80036B60(void *mq, void *msgs, int32_t count);                          /* osCreateMesgQueue */
int32_t func_80036CD0(void *mq, void *msg, int32_t wait);                         /* osRecvMesg */
int32_t func_80036E00(void *mq, int32_t msg, int32_t wait);                       /* osSendMesg */
void func_80036F30(int32_t event, void *mq, int32_t msg);                         /* osSetEventMesg */
void func_80037520(void *thread, int32_t id, void (*entry)(void), int32_t arg, void *stack,
                   int32_t priority);                                             /* osCreateThread */
void func_800376E0(void *thread);                                                 /* osStartThread */
void func_80000D38(void *sc, void *client, void *mq);                             /* osScAddClient */
int32_t func_8002E980(int32_t mask);                                              /* osSetIntMask */

/* libultra: the cartridge and the caches */
void *port_osCartRomInit(void);                                                   /* osCartRomInit */
int32_t func_8002EDA0(void *handle, void *request, int32_t direction);            /* osEPiStartDma */
void port_osInvalDCache(void *address, int32_t size);                             /* osInvalDCache */
void func_800343C0(void *address, int32_t size);                                  /* osInvalICache */
void func_80034440(void *address, int32_t size);                                  /* osWritebackDCache */
void func_800344C0(void);                                                         /* osWritebackDCacheAll */

/* libultra: the controllers and the Rumble Pak */
int32_t func_80034770(void *mq, void *plugged, void *status);                     /* osContInit */
int32_t func_80034A80(int32_t count);                                             /* osContSetCh */
int32_t func_800344F0(void *mq);                                                  /* osContStartQuery */
void func_80034570(void *status);                                                 /* osContGetQuery */
int32_t func_80034590(void *mq);                                                  /* osContStartReadData */
void func_80034618(void *pads);                                                   /* osContGetReadData */
int32_t func_800399D4(void *mq, void *pak, int32_t channel);                      /* osMotorInit */
int32_t func_80039890(void *pak, int32_t on);                                     /* __osMotorAccess */

/* libultra: the flash chip, the Controller Pak and the Transfer Pak (src/game_saves.c: the flash in memory, no paks) */
void *func_8002FED0(void);                                                        /* osFlashInit */
int32_t func_800300E0(void);                                                      /* osFlashAllErase */
int32_t func_80030220(int32_t page);                                              /* osFlashSectorErase */
int32_t func_80030370(void *mb, int32_t priority, void *dram, void *mq);          /* osFlashWriteBuffer */
int32_t func_80030410(int32_t page);                                              /* osFlashWriteArray */
int32_t func_80030560(void *mb, int32_t priority, int32_t page, void *dram, int32_t count,
                      void *mq);                                                  /* osFlashReadArray */
int32_t osPfsInitPak(void *queue, void *pfs, int32_t channel);
int32_t osPfsAllocateFile(void *pfs, int32_t company, int32_t game, void *name, void *extension, int32_t bytes,
                          int32_t *file);
int32_t osPfsReadWriteFile(void *pfs, int32_t file, uint8_t flag, int32_t offset, int32_t bytes, uint8_t *buffer);
int32_t func_8003A050(void *pfs, uint16_t company, int32_t game, void *name, void *extension); /* osPfsDeleteFile */
int32_t func_8003A6B0(void *pfs, int32_t file, void *state);                      /* osPfsFileState */
int32_t func_8003A850(void *pfs, int32_t company, int32_t game, uint8_t *name, uint8_t *extension,
                      int32_t *file);                                             /* osPfsFindFile */
int32_t func_8003ACF0(void *pfs, int32_t *bytes);                                 /* osPfsFreeBlocks */
int32_t func_8003AE00(void *pfs, int32_t *maximum, int32_t *used);                /* osPfsNumFiles */
int32_t func_8003B1D0(void *pfs);                                                 /* osPfsRepairId */
int32_t __osContRamRead(void *queue, int32_t channel, uint16_t address, uint8_t *buffer);
int32_t __osContRamWrite(void *queue, int32_t channel, uint16_t address, uint8_t *buffer, int32_t force);
int32_t func_80038BD0(void *queue, void *pfs, int32_t channel);                   /* osGbpakInit */
int32_t func_80038DD0(uint8_t *pfs, uint8_t *status);                             /* osGbpakGetStatus */
int32_t func_80038EF0(int32_t *pfs, int32_t on);                                  /* osGbpakPower */
int32_t func_80039010(uint8_t *pfs, uint16_t flag, uint16_t address, uint8_t *buffer,
                      uint16_t size);                                             /* osGbpakReadWrite */
int32_t func_800391F0(void *pfs, void *id, void *status);                         /* osGbpakReadId */
int32_t func_80039430(void *pfs, void *status);                                   /* osGbpakCheckConnector */

/* libultra: the clock */
uint64_t func_80037890(void);                                                     /* osGetTime */

/* libultra: video */
void func_80038250(void *mode);                                                   /* osViSetMode */
void func_800382A0(int32_t features);                                             /* osViSetSpecialFeatures */
void func_80038410(float scale);                                                  /* osViSetYScale */
void func_800387C0(int32_t black);                                                /* osViBlack */

/* libmus */
void func_80026F60(void *config);                                                 /* MusInitialize */
void func_80027AD8(void *bank, void *waves);                                      /* MusPtrBankInitialize */
void func_80027CA0(void *bank);                                                   /* MusFxBankInitialize */
void func_80027D38(void *bank);                                                   /* MusFxBankSetSingle */
void func_80027D50(void *bank, void *pointers);                                   /* MusFxBankSetPtrBank */
void func_800271E8(int32_t classes, int16_t volume);                              /* MusSetMasterVolume */
int32_t func_80027214(void *song);                                                /* MusStartSong */
int32_t func_80027494(int16_t number);                                            /* MusStartEffect */
int32_t func_80027514(int16_t number, int16_t volume, int16_t pan, int16_t restart,
                      int16_t priority);                                          /* MusStartEffect2 */
void func_8002762C(int32_t classes, int32_t speed);                               /* MusStop */
int32_t func_800276F8(int32_t classes);                                           /* MusAsk */
int32_t func_80027778(int32_t handle, int16_t speed);                             /* MusHandleStop */
int32_t func_8002782C(int32_t handle);                                            /* MusHandleAsk */
int32_t func_80027884(int32_t handle, int16_t volume);                            /* MusHandleSetVolume */
int32_t func_80027A50(int32_t handle, int16_t reverb);                            /* MusHandleSetReverb */
int32_t func_800278E4(int32_t handle, int32_t pan);                               /* MusHandleSetPan */
void func_80029CC4(int32_t pan_to_middle);                                        /* AKI's: sets D_80052E70 */

/* rspboot, the RSP's boot code: the game puts its address, and func_80040450's distance from it, in each task. */
extern char func_80040380[0xD0];
extern char func_80040450[1];

#ifdef __cplusplus
}
#endif

#endif
