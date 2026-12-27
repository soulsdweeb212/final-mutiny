#!/usr/bin/env python3
"""Plays songs with the Sound Player (src/dev/sound_player.cpp) in a window run of the boot, through the window's
console (--window-commands), and checks them in the run's --sound-log and its lines.

Usage: python3 tests/sound_player/check.py KIND FOLDER PROGRAM --dev-boot FRAMES [OPTION ...]

KIND:
  play       on the title, while the game's song plays: song 14 (a layered menu song) at frame 700, 40 (a jingle) at 820
             and 73 (a song) at 940. Each must start once, the layered one with its four parts' handles, and the game
             must start nothing of its own while they play: its own requests wait. When the intro's screen comes
             (frame 1194), the songs must go back to the game ("the screen changed"), and the game's next song must
             start at frame 1402, as in a run without the Sound Player. Then song 18 (the other layered song) at 1450,
             stopped at 1530: the songs go back ("the song was stopped") and the game's own song, which its screen
             goes on asking for, must start again.
  song-hold  the control: the same with --fault song-hold, which lets the game's requests go on while the songs are
             held, as Turnbuckle Dive's hold does. The check must fail.

The run has no ROM-free form: without the ROM the program ends with 77, which CTest reports as skipped.
Exit code: 0 passed, 1 failed, 77 skipped.
"""
import os
import re
import subprocess
import sys

EXIT_SKIP = 77

# Each song the player plays: its number, the frame its play_song is given at, how many handles it starts with, and
# the frame of the stop_song after it (None: the game's screen changes first).
SONGS = [(14, 700, 4, None), (40, 820, 1, None), (73, 940, 1, None), (18, 1450, 4, 1530)]
# The intro's screen, where the game itself fades its song out (frame 1194 in a run without the Sound Player): the
# songs must go back between the third song's request and the game's next song, which starts at GAME_SONG_FRAME in a
# run without the Sound Player (tests/dev_boot's runs; the baseline's sound log).
GAME_SONG_FRAME = 1402
# After a stop, the game's own song must start again within the fade (16), the requester's 15-frame wait and a few more.
RESTART_WITHIN = 60

ASKED = re.compile(r"^Sound Player: frame (\d+): song (\d+) asked for$")
PLAYS = re.compile(r"^Sound Player: frame (\d+): song (\d+) plays \(handles([ \d]*)\)$")
GIVEN_BACK = re.compile(r"^Sound Player: frame (\d+): the songs go back to the game \((.*)\)$")
# "a TICK FRAME NAME ARGS" and "r TICK FRAME NAME ANSWER" (src/dev/dev_boot.c, on_sound_call).
ANSWER = re.compile(r"^r \d+ (\d+) (\S+) (-?\d+)$")


def window_commands():
    commands = []
    for song, frame, _, stop in SONGS:
        commands.append(f"{frame} play_song {song}")
        if stop is not None:
            commands.append(f"{stop} stop_song")
    return "; ".join(commands)


def read_lines(stdout):
    """The Sound Player's lines: songs asked for and started, by song, and the give-backs in order."""
    asked = {}
    plays = {}
    given_back = []
    for line in stdout.splitlines():
        if m := ASKED.match(line):
            asked[int(m.group(2))] = int(m.group(1))
        elif m := PLAYS.match(line):
            plays.setdefault(int(m.group(2)), []).append((int(m.group(1)), [int(h) for h in m.group(3).split()]))
        elif m := GIVEN_BACK.match(line):
            given_back.append((int(m.group(1)), m.group(2)))
    return asked, plays, given_back


def song_starts(sound_log):
    """Every song or jingle that started, as (frame, call, handle)."""
    starts = []
    for line in sound_log.splitlines():
        m = ANSWER.match(line)
        if m and m.group(2) in ("MusStartSong", "MusStartEffect") and int(m.group(3)) != 0:
            starts.append((int(m.group(1)), m.group(2), int(m.group(3))))
    return starts


def check(stdout, sound_log):
    """The failures found, as sentences."""
    failures = []
    asked, plays, given_back = read_lines(stdout)
    player_handles = set()
    for song, frame, handle_count, _ in SONGS:
        started = plays.get(song, [])
        if asked.get(song) != frame:
            failures.append(f"song {song} was not asked for at frame {frame}")
        elif len(started) != 1:
            failures.append(f"song {song} started {len(started)} times, not once")
        else:
            start_frame, handles = started[0]
            if len(handles) != handle_count:
                failures.append(f"song {song} started with {len(handles)} handles, not {handle_count}")
            player_handles.update(handles)
            print(f"song {song}: asked for at frame {frame}, plays from frame {start_frame} with handles {handles}")

    # The give-backs: one at the intro's screen, one at the stop.
    third_asked = SONGS[2][1]
    last_asked = SONGS[3][1]
    stop_frame = SONGS[3][3]
    screen = [g for g in given_back if third_asked <= g[0] < GAME_SONG_FRAME]
    stopped = [g for g in given_back if g[0] == stop_frame]
    other = [g for g in given_back if g not in screen and g not in stopped]
    if len(screen) != 1 or screen[0][1] != "the screen changed":
        failures.append(f"the songs did not go back once at the intro's screen, between frames {third_asked} and "
                        f"{GAME_SONG_FRAME}: {screen}")
    else:
        print(f"the songs went back to the game at frame {screen[0][0]}: {screen[0][1]}")
    if len(stopped) != 1 or stopped[0][1] != "the song was stopped":
        failures.append(f"stop_song at frame {stop_frame} did not give the songs back: {stopped}")
    if other:
        failures.append(f"the songs went back to the game at other times: {other}")

    # The held times, from each first request to its give-back: every song or jingle started is the player's.
    held = []
    if screen:
        held.append((SONGS[0][1], screen[0][0]))
    if stopped:
        held.append((last_asked, stop_frame))
    starts = song_starts(sound_log)
    game_starts = [s for s in starts if s[2] not in player_handles]
    in_hold = [s for s in game_starts if any(first <= s[0] <= last for first, last in held)]
    if in_hold:
        failures.append(f"the game started songs of its own while the player's played: {in_hold[:5]}")
    after_screen = [s for s in game_starts if screen and screen[0][0] < s[0] < last_asked]
    if not after_screen or after_screen[0][0] != GAME_SONG_FRAME or after_screen[0][1] != "MusStartSong":
        failures.append(f"the game's next song did not start at frame {GAME_SONG_FRAME}, as without the Sound "
                        f"Player: {after_screen[:3]}")
    else:
        print(f"the game's next song started at frame {after_screen[0][0]} (handle {after_screen[0][2]})")
    after_stop = [s for s in game_starts if s[0] > stop_frame]
    if not after_stop or after_stop[0][0] > stop_frame + RESTART_WITHIN or after_stop[0][1] != "MusStartSong":
        failures.append(f"the game's own song did not start again within {RESTART_WITHIN} frames of the stop: "
                        f"{after_stop[:3]}")
    else:
        print(f"after the stop the game's own song started again at frame {after_stop[0][0]} "
              f"(handle {after_stop[0][2]})")
    return failures


def main():
    if len(sys.argv) < 5 or sys.argv[1] not in ("play", "song-hold"):
        sys.exit(__doc__)
    kind, folder, program = sys.argv[1], sys.argv[2], sys.argv[3:]
    os.makedirs(folder, exist_ok=True)
    sound_path = os.path.join(folder, f"{kind}_sound.log")
    errors_path = os.path.join(folder, f"{kind}_errors.log")
    # A save file of its own, erased at each start, rather than the one a window run keeps beside the program.
    save_path = os.path.join(folder, f"{kind}.flash")
    if os.path.exists(save_path):
        os.remove(save_path)
    command = [*program, "--sound-log", sound_path, "--error-log", errors_path, "--save-file", save_path,
               "--window-commands", window_commands()]
    if kind == "song-hold":
        command += ["--fault", "song-hold"]
    done = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace")
    sys.stdout.write(done.stdout)
    if done.returncode == EXIT_SKIP:
        sys.exit(EXIT_SKIP)
    sound_log = open(sound_path, encoding="utf-8").read() if os.path.exists(sound_path) else ""
    failures = check(done.stdout, sound_log)
    if done.returncode != 0:
        failures.append(f"the boot ended with exit code {done.returncode}")
    if kind == "song-hold":
        ok = done.returncode == 0 and len(failures) > 0
        print(f"{'ok' if ok else 'FAIL'}: with the game's requests let through the check fails "
              f"({'; '.join(failures) or 'it found nothing'})")
        sys.exit(0 if ok else 1)
    for failure in failures:
        print(f"FAIL: {failure}")
    print("sound_player: passed" if not failures else "sound_player: FAILED")
    sys.exit(0 if not failures else 1)


if __name__ == "__main__":
    main()
