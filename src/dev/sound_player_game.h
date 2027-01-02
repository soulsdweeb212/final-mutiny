/* The Sound Player's calls into the game (src/dev/sound_player_game.c): it plays the game's songs, sound effects and
 * menu sounds with the game's own functions, the ones its screens and matches call, so that they go through the game's
 * sound code and then the port's music player as the game's own do. C and C++. Call them only while the game stands
 * still in a hook (src/game_sdk.h), as the window's drawing does; none of them waits for a message.
 * Adapted from Turnbuckle Dive's src/dev/sound_player_game.h (MIT, Copyright (c) 2026 soulsdweeb212). */
#ifndef FM_SOUND_PLAYER_GAME_H
#define FM_SOUND_PLAYER_GAME_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The game's song numbers, 0 to 0x4F (func_80017C64 ignores the others). */
#define SP_SONGS 0x50
/* The jingles of the jingles' bank (D_80062BFC), 0 to 49: songs SP_FIRST_JINGLE_SONG to 72, in order. The song table
 * leaves seven of those songs empty, so the game never plays their jingles. */
#define SP_JINGLES 50
#define SP_FIRST_JINGLE_SONG 23
/* The game's sound-effect numbers, 0 to 0xB4: every game path plays only those (func_800173C0, func_80017780). */
#define SP_EFFECTS 0xB5
/* The menus' sound ids, which func_800173C0 turns into effect numbers through a table of its own. */
#define SP_MENU_FIRST 0x401
#define SP_MENU_COUNT 0x2C
/* The match's sound ids, which func_80017780 turns into effect numbers through D_80048238. */
#define SP_MATCH_SOUNDS 0x7F

/* What a song number is, as the song table D_800480D8 says. */
typedef enum {
    SP_SONG_NONE,    /* nothing (a request for it fades the song out) */
    SP_SONG_SINGLE,  /* one song resource */
    SP_SONG_LAYERED, /* one part of a layered song: the menus' four-part songs, which crossfade from part to part */
    SP_SONG_JINGLE   /* an effect of the jingles' bank (D_80062BFC) */
} SpSongKind;

typedef struct {
    SpSongKind kind;
    int resource; /* SP_SONG_SINGLE: its resource id; SP_SONG_LAYERED: the resource of its part */
    int bank;     /* SP_SONG_LAYERED: which layered song, 0 or 1 */
    int part;     /* SP_SONG_LAYERED: which of its four parts, 0 to 3 */
    int jingle;   /* SP_SONG_JINGLE: its effect number in the jingles' bank */
    int volume;   /* the song's volume (D_80048180), 0x80 as written; -1: the options' setting (func_800181F4) */
} SpSong;

/* Song number `number` (0 to SP_SONGS - 1) as the song table has it. */
SpSong sp_song(int number);

/* The song the requester last started (D_80048504): -1 or 0 while it changes songs, and 0 while a layered song starts
 * until its crossfade has ended. */
int sp_current_song(void);
/* The song the game's screens last asked for (game_sdk_song_asked), -1 before the first. */
int sp_song_asked(void);
/* Whether the requester's song, jingle or layered parts still play (read from the music player, unlogged). */
int sp_song_playing(void);

/* The player's songs. sp_take_songs takes the songs from the game (game_sdk_hold_songs: the screens' own requests
 * wait) and fades out whatever the requester plays over `fade` frames. sp_request_song then asks for song `song` with
 * the game's func_80017C64, as a screen asks for its own: call it once a game frame until it returns 1, once the song
 * has started (the song before it has faded out, 15 frames have passed, and a layered song has crossfaded to its part).
 * sp_held_song_playing says whether the player's song still plays; sp_give_songs fades it out and gives the songs back
 * to the game, whose screen then starts its own again, even when it is the same song. */
void sp_take_songs(int fade);
int sp_request_song(int song, int fade);
/* As sp_request_song, for a jingle that the song table leaves out (0 to SP_JINGLES - 1), which the requester cannot
 * start: once the song before it has faded out, it starts with func_800037EC, the game's own starter of jingles. */
int sp_request_unlisted_jingle(int jingle, int fade);
int sp_held_song_playing(void);
void sp_give_songs(int fade);
/* Whether the game has gone on to another screen since sp_take_songs: another overlay in either slot, another screen
 * of the menus (D_800457A4) or around a match (D_800A872C), or its screens asking for another song. Its own song
 * should then play. */
int sp_scene_changed(void);
/* The handles of the player's song (at most GAME_SDK_HELD_SONGS, src/game_sdk.h); returns how many. */
int sp_held_handles(int32_t *handles);

/* Starts effect `number` at `volume` (0x80: as written) in the middle, as the match starts its effects
 * (func_8000367C); returns its handle (0: not played). */
uint32_t sp_play_effect(int number, int volume);
/* Plays a menu sound (SP_MENU_FIRST onwards) as the menus do (func_800173C0); returns its handle. */
uint32_t sp_play_menu_sound(int id);
/* The effect number a menu sound or a match sound plays (negative: none). */
int sp_menu_sound_effect(int id);
int sp_match_sound_effect(int id);
/* Whether the sound of `handle` still plays (func_80003734); stops it over 2 frames as the game does (func_80017444);
 * stops every effect, the jingles too (func_8001747C). */
int sp_effect_playing(uint32_t handle);
void sp_stop_effect(uint32_t handle);
void sp_stop_effects(void);

/* The game's music and effects volumes, 0 to 127 (127 from the boot): func_80003944 and func_80003A38 set them, as the
 * game's own options do. */
int sp_music_volume(void);
void sp_set_music_volume(int volume);
int sp_effects_volume(void);
void sp_set_effects_volume(int volume);

#ifdef __cplusplus
}
#endif

#endif
