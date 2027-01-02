/* The Sound Player's calls into the game (src/dev/sound_player_game.h). It is compiled with the game's settings and
 * calls the game's functions by their decompiled names:
 * - func_80017C64: the song requester, which the screens call at every frame with the song they want;
 * - func_800037EC: starts a jingle, as the requester does;
 * - func_8000367C: starts an effect at a volume, as the match's func_80017780 does;
 * - func_800173C0: plays a menu sound by its id;
 * - func_80017444: stops an effect; func_8001747C: stops every effect (MusStop(1, 4));
 * - func_80003944 and func_80003A38: the music and the effects volumes.
 * Whether a handle still plays is read from the port's music player instead of asked with the game's func_80003734:
 * the window asks it for every row at every picture, which would fill the --sound-log with questions the game never
 * asks.
 * Adapted from Turnbuckle Dive's src/dev/sound_player_game.c (MIT, Copyright (c) 2026 soulsdweeb212). */
#include "common.h"

#include "dev/sound_player_game.h"

#include "audio/music.h"
#include "game_sdk.h"

void func_80017C64(s32 song, s16 vol, s8 flag);
s32 func_800037EC(s16 jingle);
s32 func_8000367C(s16 number, s16 volume, s16 pan, s16 restart, s16 priority);
void func_80017444(s32 handle);
void func_8001747C(void);
void func_80003944(s8 volume);
void func_80003A38(s8 volume);

extern s16 D_800480D8[];  /* the song table: for each song number a resource id, a layered part or a jingle */
extern s16 D_80048180[];  /* each song's volume */
extern s16 *D_80048230[]; /* each layered song's four part resources */
extern s16 D_80048504;    /* the song the requester last started */
extern s32 D_80043620;    /* the handle of its single song or jingle */
extern s32 D_8004850C[4]; /* the handles of its layered song's four parts */
extern u8 D_80048350[];   /* the menus' sound table, 0x3E bytes into it (func_800173C0) */
extern u16 D_80048238[];  /* each match sound id's effect number (func_80017780) */
extern s16 D_80062C04;    /* the music volume, as func_80003944 keeps it: volume << 8, | 0xFF when not 0 */
extern s16 D_80062C06;    /* the effects volume, the same way (func_80003A38) */
extern s16 D_800457A4;    /* the menus' screen (overlay 3, func_8010F3FC_ovl3) */
extern s32 D_800A872C;    /* the screen around a match (overlay 2, func_8010B5BC_ovl2) */

/* The song table's words (func_80017C64): bit 14 marks a layered part, with its bank in bits 8 and up and its part in
 * bits 0 and 1; otherwise a resource id from 0x2C0 on is a song, a smaller number a jingle, and a negative one none. */
#define LAYERED_BIT 0x4000
#define LAYERED_BANK_MASK 0xBFFF
#define LAYERED_BANK_SHIFT 8
#define LAYERED_PART_MASK 3
#define FIRST_SONG_RESOURCE 0x2C0
#define LAYERED_PARTS 4

/* func_80017C64's arguments: song 0 is none, and any flag but 0 switches the music on (the screens pass 0x50). */
#define SONG_NONE 0
#define MUSIC_ON 0x50
/* D_80048504 while a song fades out: the value func_80017C64 itself leaves then. */
#define REQUESTER_FADING (-1)

/* func_8000367C's arguments as the match's func_80017780 passes them: in the middle, not started again if it plays,
 * at the priority its bank gives. */
#define PAN_MIDDLE 0x80
#define NO_RESTART 0
#define OWN_PRIORITY (-1)

/* The menus' sound table: the ids from SP_MENU_FIRST on, one u16 each, 0x3E bytes into D_80048350 (func_800173C0). */
#define MENU_TABLE_OFFSET 0x3E

#define VOLUME_MAX 127
#define VOLUME_SHIFT 8

/* The screen the game was on when the Sound Player took the songs (sp_scene_changed); game_sdk notes the song asked. */
static struct {
    s32 overlay_1;
    s32 overlay_2;
    s16 menus_screen;
    s32 match_screen;
} g_scene;

SpSong sp_song(int number) {
    SpSong song = { SP_SONG_NONE, 0, 0, 0, 0, 0 };
    s16 word;

    if (number < 0 || number >= SP_SONGS) {
        return song;
    }
    word = D_800480D8[number];
    song.volume = D_80048180[number];
    if (word > 0 && (word & LAYERED_BIT) != 0) {
        song.kind = SP_SONG_LAYERED;
        song.bank = (s16)(word & LAYERED_BANK_MASK) >> LAYERED_BANK_SHIFT;
        song.part = word & LAYERED_PART_MASK;
        song.resource = D_80048230[song.bank][song.part];
    } else if (word >= FIRST_SONG_RESOURCE) {
        song.kind = SP_SONG_SINGLE;
        song.resource = word;
    } else if (word >= 0) {
        song.kind = SP_SONG_JINGLE;
        song.jingle = word;
    }
    return song;
}

int sp_current_song(void) {
    return D_80048504;
}

int sp_song_asked(void) {
    return game_sdk_song_asked();
}

/* The requester's own handles: its single song or jingle, and its layered parts. */
static int requester_handles(int32_t handles[GAME_SDK_HELD_SONGS]) {
    int count = 0;
    int part;

    if (D_80043620 != 0) {
        handles[count] = D_80043620;
        count++;
    }
    for (part = 0; part < LAYERED_PARTS; part++) {
        if (D_8004850C[part] != 0) {
            handles[count] = D_8004850C[part];
            count++;
        }
    }
    return count;
}

static int any_playing(const int32_t *handles, int count) {
    const struct Music *music = game_sdk_music();
    int i;

    for (i = 0; i < count; i++) {
        if (music_handle_ask(music, handles[i]) > 0) {
            return 1;
        }
    }
    return 0;
}

int sp_song_playing(void) {
    int32_t handles[GAME_SDK_HELD_SONGS];
    const int count = requester_handles(handles);

    return any_playing(handles, count);
}

/* While the songs are held, the requester's handles are the player's: the game's own requests do not run. */
static void hold_requester_handles(void) {
    int32_t handles[GAME_SDK_HELD_SONGS];
    const int count = requester_handles(handles);

    game_sdk_set_held_songs(handles, count);
}

/* Fades out whatever the requester plays, with a request for no song, as a screen without music makes one. */
static void fade_out_songs(int fade) {
    /* The requester ignores a request for the song it has (D_80048504), and 0 stands both for "no song" and for "a
     * layered song still starting": then it is set to what the requester itself leaves while a song fades, so that the
     * request is acted on. */
    if (D_80048504 == SONG_NONE) {
        D_80048504 = REQUESTER_FADING;
    }
    game_sdk_player_calls(1);
    func_80017C64(SONG_NONE, (s16)fade, MUSIC_ON);
    game_sdk_player_calls(0);
}

void sp_take_songs(int fade) {
    game_sdk_hold_songs(1);
    g_scene.overlay_1 = port_loaded_overlay(PORT_SLOT_1);
    g_scene.overlay_2 = port_loaded_overlay(PORT_SLOT_2);
    g_scene.menus_screen = D_800457A4;
    g_scene.match_screen = D_800A872C;
    fade_out_songs(fade);
    hold_requester_handles();
}

int sp_request_song(int song, int fade) {
    game_sdk_player_calls(1);
    func_80017C64(song, (s16)fade, MUSIC_ON);
    game_sdk_player_calls(0);
    hold_requester_handles();
    if (D_80048504 != song) {
        return 0;
    }
    return sp_held_song_playing();
}

int sp_request_unlisted_jingle(int jingle, int fade) {
    const int quiet = D_80048504 == SONG_NONE && !sp_song_playing();

    game_sdk_player_calls(1);
    if (quiet) {
        func_800037EC((s16)jingle);
    } else {
        func_80017C64(SONG_NONE, (s16)fade, MUSIC_ON);
    }
    game_sdk_player_calls(0);
    hold_requester_handles();
    return quiet && sp_held_song_playing();
}

int sp_held_song_playing(void) {
    int32_t handles[GAME_SDK_HELD_SONGS];
    const int count = game_sdk_held_songs(handles);

    return any_playing(handles, count);
}

void sp_give_songs(int fade) {
    fade_out_songs(fade);
    game_sdk_hold_songs(0);
}

int sp_scene_changed(void) {
    if (game_sdk_scene_changed()) {
        return 1;
    }
    if (port_loaded_overlay(PORT_SLOT_1) != g_scene.overlay_1) {
        return 1;
    }
    if (port_loaded_overlay(PORT_SLOT_2) != g_scene.overlay_2) {
        return 1;
    }
    if (D_800457A4 != g_scene.menus_screen) {
        return 1;
    }
    return D_800A872C != g_scene.match_screen;
}

int sp_held_handles(int32_t *handles) {
    return game_sdk_held_songs(handles);
}

uint32_t sp_play_effect(int number, int volume) {
    s32 handle;

    if (number < 0 || number >= SP_EFFECTS) {
        return 0;
    }
    handle = func_8000367C((s16)number, (s16)volume, PAN_MIDDLE, NO_RESTART, OWN_PRIORITY);
    return (uint32_t)handle;
}

uint32_t sp_play_menu_sound(int id) {
    const s32 handle = func_800173C0(id);

    return (uint32_t)handle;
}

int sp_menu_sound_effect(int id) {
    const u16 *table = (const u16 *)(D_80048350 + MENU_TABLE_OFFSET);

    if (id < SP_MENU_FIRST || id >= SP_MENU_FIRST + SP_MENU_COUNT) {
        return -1;
    }
    return (s16)table[id - SP_MENU_FIRST];
}

int sp_match_sound_effect(int id) {
    if (id < 0 || id >= SP_MATCH_SOUNDS) {
        return -1;
    }
    return (s16)D_80048238[id];
}

int sp_effect_playing(uint32_t handle) {
    if (handle == 0) {
        return 0;
    }
    return music_handle_ask(game_sdk_music(), (int32_t)handle) > 0;
}

void sp_stop_effect(uint32_t handle) {
    func_80017444((s32)handle);
}

void sp_stop_effects(void) {
    func_8001747C();
}

static int clamped_volume(int volume) {
    if (volume < 0) {
        return 0;
    }
    if (volume > VOLUME_MAX) {
        return VOLUME_MAX;
    }
    return volume;
}

int sp_music_volume(void) {
    return (u16)D_80062C04 >> VOLUME_SHIFT;
}

void sp_set_music_volume(int volume) {
    func_80003944((s8)clamped_volume(volume));
}

int sp_effects_volume(void) {
    return (u16)D_80062C06 >> VOLUME_SHIFT;
}

void sp_set_effects_volume(int volume) {
    func_80003A38((s8)clamped_volume(volume));
}
