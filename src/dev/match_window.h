/* The window of the developer match (final-mutiny-match --dev-match), and of the game (final-mutiny): it draws each
 * frame of the game with Fast3D and paces the game at the N64's speed. src/dev/dev_match.c calls it from the game's
 * hooks (src/game_sdk.h), all of them on the thread that opened the window, while the game stands still. C and C++. */
#ifndef FM_MATCH_WINDOW_H
#define FM_MATCH_WINDOW_H

#include <stddef.h>
#include <stdint.h>

#include "dev/inspector_data.h"
#include "frame_scene.h"
#include "game_sdk.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The windows a program adds to F1's Enhancements menu (for C++ it is defined at the end of this file). */
struct MatchWindowEnhancements;

typedef struct {
    int full_speed; /* 1: never wait for a retrace or for the display, for tests */
    int pictures;   /* 1: match_window_task will be asked to save pictures (Fast3D then draws at twice the size) */
    /* The Match Inspector's reader of the game (src/dev/man_records.h), in a program that has the game's code: with it,
     * F1's Debug menu has the Match Inspector (src/dev/match_inspector.h). NULL: no inspector. */
    InspectorReadMen read_men;
    /* What happens to the men (src/dev/man_records.h): with it and read_men, F1's Debug menu has the Player Console
     * (src/dev/player_console.h). NULL: no Player Console. */
    const InspectorPlayers *players;
    /* The draw switches (src/draw_switches.h): with them, the Match Inspector has its draw groups, and F1's Enhancements
     * menu, where there is one, "Hide the HUD", whose setting is then read when the window opens. NULL: none. */
    const InspectorDrawSwitches *draw_switches;
    /* 1: F1's Enhancements menu has the Boot setting (match_window_boot_screen), in the program that boots the game */
    int boot_menu;
    /* Adds the program's own windows to F1's Enhancements menu, such as the Sound Player (src/dev/sound_player.h):
     * called once while the window opens. NULL: none. */
    void (*add_windows)(struct MatchWindowEnhancements *enhancements);
    /* The reader of where everything 3D is (src/frame_scene.h), in a program that has the game's code: with it, F1's
     * Settings, Graphics, Frame rate 60 draws a picture between every two of the game's frames (src/frame_blend.h).
     * NULL: 30 pictures a second, whatever the setting. */
    FrameSceneRead read_scene;
    /* For tests: 60 draws those pictures whatever the setting, at full speed too; 0 follows the setting. */
    int forced_frame_rate;
} MatchWindowOptions;

/* How the game boots (F1, Enhancements, Boot; the settings file's gBootScreen): with the original's legal screen and
 * THQ and JAKKS logos, or with the splash screen in their place (src/splash.h). */
#define MATCH_WINDOW_BOOT_ORIGINAL 0
#define MATCH_WINDOW_BOOT_FINAL_MUTINY 1

/* What match_window_open returns when there is no screen to open the window on, or no OpenGL that can draw on it. */
#define MATCH_WINDOW_NO_SCREEN 2

/* Opens the window and returns 1. If it cannot, it prints why and returns MATCH_WINDOW_NO_SCREEN when the screen is
 * the reason, else 0. */
int match_window_open(const MatchWindowOptions *options);

/* Takes one graphics task. After the frame's last one it shows the frame, as one picture, and saves it as a PNG file
 * at picture if that is not NULL. At 60 pictures a second, the picture halfway from the frame before comes first, a
 * 60th of a second before the frame's own. The Gfx Debugger (F1, Debug) or the Match Inspector's pause may then hold
 * the frame: this returns when they let go.
 * Returns 0 after printing why if the picture could not be saved. */
int match_window_task(const GameSdkTask *task, const char *picture);

/* Waits for the next retrace, at 60 a second by a clock of its own (src/dev/retrace_clock.h), or slower in the Match
 * Inspector's slow motion, and answers the window's events. */
void match_window_retrace(void);

/* The path of the file name in LibUltraShip's app folder, the folder that holds the program (or $SHIP_HOME on Linux
 * when it is set), as its settings file final-mutiny.cfg.json. It needs no window: the player's launch asks it for its
 * log's path before the window opens (src/main.c). Fills path and returns 1, or returns 0 if it does not fit in size
 * bytes. */
int match_window_app_path(const char *name, char *path, size_t size);

/* 0 when the player has closed the window, or asked for the program's end in another way (Quit or Reset in the F1 menu,
 * Ctrl+C in the terminal). After a Reset restart_asked() is 1 too (src/restart.h). */
int match_window_is_open(void);

/* The window's controllers, as LibUltraShip's control deck maps the keyboard and the game pads (F1, Settings, Input
 * Editor changes the mapping): fills pads, and returns which controllers are plugged in (bit n for controller n + 1:
 * controller 1, which the keyboard plays, and one more for each game pad; src/pad_ports.h). *rumble_paks gets those
 * whose pad can rumble, which have a Rumble Pak for the game. The game's motor calls start and stop the pads' rumble
 * from match_window_open on (game_sdk_set_rumble). */
unsigned match_window_pads(GamePad pads[4], unsigned *rumble_paks);

/* For tests: keeps the program in the window's code for this long, as a window does that the player drags (on Windows)
 * or whose frame the Gfx Debugger holds. */
void match_window_hold(uint32_t milliseconds);

/* For tests: runs a command of the window's console (F1, Debug, Console), such as the Match Inspector's "slowmo 2" or
 * "step 50". Returns 0 after printing why if there is no such command or it fails. */
int match_window_command(const char *command);

/* The Boot setting, read from the settings file: MATCH_WINDOW_BOOT_FINAL_MUTINY (the default) or
 * MATCH_WINDOW_BOOT_ORIGINAL. */
int match_window_boot_screen(void);

/* Shows the splash screen (src/splash.h) with faces, the cube's pictures (src/splash_faces.h), until it has run its
 * course or a button of the window's controllers has ended it. When picture is not NULL, it saves the splash's frame
 * picture_frame there as a PNG file (the window must have been opened with MatchWindowOptions.pictures). Returns 0
 * when the player closed the window during the splash, else 1. */
int match_window_splash(const uint8_t *faces, const char *picture, int picture_frame);

/* 1: the game's frames are made unseen, as fast as the game makes them: no picture is drawn, the retraces do not wait,
 * and the sound is thrown away (src/audio/sound_output.h). The window's events are still answered, so it can be
 * closed. 0: as before; the retraces are counted from that moment on. The splash leaves the game's first frames, the
 * logos it takes the place of, unseen. */
void match_window_unseen(int unseen);

/* Closes the window and prints how fast the game ran. Nothing happens if none is open. */
void match_window_close(void);

#ifdef __cplusplus
}

#include <memory>
#include <string>
#include <vector>

namespace Fast {
class Fast3dWindow;
} // namespace Fast

// What MatchWindowOptions.add_windows gets: the window, to add its GUI windows to, and the names that F1's Enhancements
// menu lists, to which it adds each window's name.
struct MatchWindowEnhancements {
    std::shared_ptr<Fast::Fast3dWindow> window;
    std::vector<std::string> names;
};
#endif

#endif
