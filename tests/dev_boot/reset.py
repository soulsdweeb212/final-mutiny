#!/usr/bin/env python3
"""Checks a Reset in the game's window (src/restart.h) from outside: the console's "reset", which F1's Reset and Ctrl+R
go through too.

Usage: python3 tests/dev_boot/reset.py KIND FOLDER PROGRAM

KIND:
  same   PROGRAM final-mutiny. The boot for 700 frames with a Reset at frame 650, after the game has made its new save.
         The program starts again by itself, with the save, and plays its 700 frames. Then, as the reference, a run of
         650 frames that makes a save and a new run of 700 frames with it, each started from here. The start after the
         Reset is a plain start: the same seed at every frame, the same error log and the same save file.
         same-no-restart: the control, with a Reset that starts nothing (--fault reset-no-restart).
  match  PROGRAM final-mutiny-match. The developer match, with a Reset as soon as its window is open: the program
         starts again and plays 30 frames.
         match-no-restart: the control, as above.

The program writes into FOLDER, which is emptied first, and finds its settings there too ($SHIP_HOME, which
LibUltraShip reads on Linux only). In the asan preset the runs keep LeakSanitizer off, as the window tests do.
Exit code: 0 passed, 1 failed, 77 skipped (no ROM, or no screen for the window).
"""
import os
import re
import shutil
import subprocess
import sys

EXIT_SKIP = 77
FRAMES = 700
RESET_FRAME = 650  # the new save exists by frame 600 (tests/dev_boot/save_file.py)
MATCH_FRAMES = 30
STARTS_AGAIN = "reset: starting the program again"
STARTED_AGAIN = "reset: started again by Reset (1 so far)"
VERSION = re.compile(r"^Final Mutiny \S+$", re.M)
g_failed = 0


def expect(ok, what):
    global g_failed
    print("%s: %s" % ("ok" if ok else "FAIL", what))
    g_failed += not ok


def run(program, folder, options):
    """Runs the program in its window, out of sight and silent, in folder; returns its exit code and output."""
    home = os.path.join(folder, "home")
    os.makedirs(home, exist_ok=True)
    env = dict(os.environ, SDL_VIDEO_DRIVER="offscreen", SDL_AUDIO_DRIVER="dummy", ASAN_OPTIONS="detect_leaks=0",
               SHIP_HOME=home)
    env.pop("FM_RESET_COUNT", None)
    done = subprocess.run([program, *options], cwd=folder, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                          text=True, errors="replace", timeout=500)
    sys.stdout.write(done.stdout)
    if done.returncode == EXIT_SKIP:
        sys.exit(EXIT_SKIP)
    return done.returncode, done.stdout


def read_file(path):
    try:
        with open(path, "rb") as f:
            return f.read()
    except OSError:
        return None


def check_restarted(code, out):
    """The program started again once, and ended well. Returns what the second start printed."""
    expect(out.count(STARTS_AGAIN) == 1 and out.count(STARTED_AGAIN) == 1 and len(VERSION.findall(out)) == 2,
           "the program starts again after the Reset, once")
    expect(code == 0, "exit code %d" % code)
    return out.partition(STARTED_AGAIN)[2]


def boot_options(frames):
    return ["--dev-boot", str(frames), "--full-speed", "--no-idle-randoms", "--save-file", "save.flash",
            "--seed-log", "seed.log", "--error-log", "errors.log"]


def check_same(program, folder, fault):
    reset_place = os.path.join(folder, "reset")
    plain_place = os.path.join(folder, "plain")
    os.makedirs(reset_place)
    os.makedirs(plain_place)
    code, out = run(program, reset_place,
                    boot_options(FRAMES) + ["--window-commands", "%d reset" % RESET_FRAME] + fault)
    second = check_restarted(code, out)
    # The command runs as frame 650 is drawn, before that frame is counted.
    expect(out.count("dev-boot: Reset after frame %d\n" % (RESET_FRAME - 1)) == 1, "the first start says where it ended")
    expect("FAIL" not in out, "the frames that the first start did not play are no failure")
    expect("dev-boot: passed after %d frames" % FRAMES in second, "the second start plays its %d frames" % FRAMES)
    expect("save: " in second and "is not there yet" not in second, "the second start has the save of the first")
    if g_failed:
        return
    for frames in (RESET_FRAME, FRAMES):
        plain_code, _ = run(program, plain_place, boot_options(frames))
        expect(plain_code == 0, "the plain run of %d frames: exit code %d" % (frames, plain_code))
    for name in ("seed.log", "errors.log", "save.flash"):
        after_reset = read_file(os.path.join(reset_place, name))
        plain = read_file(os.path.join(plain_place, name))
        expect(bool(plain) and after_reset == plain,
               "%s is the same after a Reset as after a plain start (%s bytes)" % (name, plain and len(plain)))


def check_match(program, folder, fault):
    code, out = run(program, folder, ["--dev-match", "--players", "0", "--full-speed", "--no-idle-randoms",
                                      "--stop-after", str(MATCH_FRAMES), "--window-command", "reset"] + fault)
    second = check_restarted(code, out)
    expect(out.count("dev-match: Reset in match ") == 1, "the first start says where it ended")
    expect(re.search(r"^dev-match: passed: 1 matches, %d frames" % MATCH_FRAMES, second, re.M) is not None,
           "the second start plays its %d frames" % MATCH_FRAMES)


def main():
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    kind, folder, program = sys.argv[1], sys.argv[2], os.path.abspath(sys.argv[3])
    shutil.rmtree(folder, ignore_errors=True)
    os.makedirs(folder)
    base, _, control = kind.partition("-")
    fault = ["--fault", "reset-no-restart"] if control else []
    if base == "same":
        check_same(program, folder, fault)
    elif base == "match":
        check_match(program, folder, fault)
    else:
        sys.exit(__doc__)
    sys.exit(1 if g_failed else 0)


if __name__ == "__main__":
    main()
