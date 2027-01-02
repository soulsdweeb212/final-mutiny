#!/usr/bin/env python3
"""Checks the splash screen of the developer boot in its window (src/dev/dev_boot.c, src/splash.h) from outside.

Usage: python3 tests/dev_boot/splash.py KIND FOLDER PROGRAM [FRAMES]   (PROGRAM: final-mutiny)

KIND:
  same     the boot to FRAMES in the window at full speed, once with the splash (--force-splash, as a run with logs
           otherwise leaves it out) and once without: the splash says that the logos before Asmik Ace's run unseen,
           the window shows the game from frame 319, where it finds the Asmik Ace logo whole, and so FRAMES - 318
           pictures instead of FRAMES; the game is the same in both: the
           overlays load at the same frames with the same seeds, and the seed logs, the error logs and the save files
           are the same, byte for byte.
           same-other-seed: the control, the same with the second run's random number of each frame left out
           (--no-idle-randoms), so that its seeds differ and the check must find it.
           same-wrong-picture: the control of the hand-over, the same with the splash taking the JAKKS logo for the
           Asmik Ace logo (--fault splash-ends-on-jakks), so that the window shows the game too early.
  picture  the splash's frame 147 saved as a picture (--splash-picture): Kane's mask on the top in red and on the sides
           in at least one of blue, green and purple, and the name in gold. The picture is drawn from the user's ROM:
           it stays in FOLDER, never in the repository.
           picture-no-splash: the control, the same with --no-splash, which shows no splash and saves no picture.
  setting  F1's Boot setting, in a settings file of the test's own (FOLDER/home, given in $SHIP_HOME): with no
           settings file the boot shows the splash (the setting's default), with gBootScreen 0 it does not, with
           --no-splash it does not either, and neither with --window-commands, a test's option (a command that does
           nothing, "10 stop_song"). Each run is 30 frames in the window at the N64's speed.
           setting-wrong-name: the control, the same with the setting written under another name, which the program
           does not read, so the run with it shows the splash.
  closed   the program, with no frame limit, is asked to end one second into the splash (after the line that says it
           starts). SDL turns the signal, as it does Ctrl+C in the terminal, into the same request as the window's
           close button: the program says that the window was closed during the splash, ends with exit code 0 within
           ten seconds and never starts the game.
           closed-late: the control, the same request eight seconds in, after the splash, which the check must find.

The program writes into FOLDER, which is emptied first, and finds its settings there too ($SHIP_HOME), so the tests
leave the build folder's settings file alone. LibUltraShip reads $SHIP_HOME on Linux only: Linux only. In the asan
preset the runs keep LeakSanitizer off, as the window tests do.
Exit code: 0 passed, 1 failed, 77 skipped (no ROM, or no screen for the window).
"""
import colorsys
import os
import re
import shutil
import signal
import struct
import subprocess
import sys
import time
import zlib

EXIT_SKIP = 77
UNSEEN_FRAMES = 318  # BOOT_LOGOS_END - 1 (src/dev/dev_boot.h)
SPLASH_LINE = ("The splash screen (F1, Enhancements, Boot): the legal screen and the THQ and JAKKS logos run "
               "unseen")
HANDED_OVER = re.compile(r"^dev-boot: frame (\d+): the Asmik Ace logo is whole: the window shows the game from here$",
                         re.M)
NO_LOGO_FOUND = "the splash found no Asmik Ace logo"
LOAD = re.compile(r"^dev-boot: frame \d+: overlay \d loaded \(seed [0-9A-F]+, loop bits 0x[0-9A-F]+\)$", re.M)
PICTURES = re.compile(r"^dev-match: window: (\d+) pictures;", re.M)
CLOSED_IN_SPLASH = "dev-boot: the window was closed during the splash"
g_failed = 0


def expect(ok, what):
    global g_failed
    print("%s: %s" % ("ok" if ok else "FAIL", what))
    g_failed += not ok


def finish():
    sys.exit(1 if g_failed else 0)


def window_env(folder, home=None):
    """Out of sight, with no sound device, and with the program's settings in a folder of the run's own (home, else
    FOLDER/home), so that no run reads or writes the build folder's settings file."""
    if home is None:
        home = os.path.join(folder, "home")
        os.makedirs(home, exist_ok=True)
    return dict(os.environ, SDL_VIDEO_DRIVER="offscreen", SDL_AUDIO_DRIVER="dummy", ASAN_OPTIONS="detect_leaks=0",
                SHIP_HOME=home)


def run(program, folder, options, home=None):
    """Runs the boot in its window, in folder, to its end; returns its exit code and output."""
    done = subprocess.run([program, *options], cwd=folder, env=window_env(folder, home), stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, text=True, errors="replace", timeout=900)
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


def pictures_shown(out):
    found = PICTURES.search(out)
    return int(found.group(1)) if found else None


def check_same(program, folder, frames, control):
    splash_options = ["--force-splash"]
    original_options = []
    if control == "other-seed":
        original_options.append("--no-idle-randoms")
    elif control == "wrong-picture":
        splash_options += ["--fault", "splash-ends-on-jakks"]
    runs = {}
    for name, extra in (("splash", splash_options), ("original", original_options)):
        place = os.path.join(folder, name)
        os.makedirs(place)
        options = ["--dev-boot", str(frames), "--full-speed", "--seed-log", "seed.log", "--error-log", "errors.log",
                   "--save-file", "save.flash", *extra]
        code, out = run(program, place, options)
        expect(code == 0, "%s: exit code %d" % (name, code))
        runs[name] = (place, out)
    splash_place, splash_out = runs["splash"]
    original_place, original_out = runs["original"]
    expect(SPLASH_LINE in splash_out and SPLASH_LINE not in original_out,
           "the run with the splash, and only it, says that the logos before Asmik Ace's run unseen")
    handed_over = [int(frame) for frame in HANDED_OVER.findall(splash_out)]
    expect(handed_over == [UNSEEN_FRAMES + 1],
           "the window shows the game from frame %d, with the Asmik Ace logo whole (%s)"
           % (UNSEEN_FRAMES + 1, handed_over))
    expect(NO_LOGO_FOUND not in splash_out, "the splash found the Asmik Ace logo")
    expect(pictures_shown(splash_out) == frames - UNSEEN_FRAMES and pictures_shown(original_out) == frames,
           "the window showed %d pictures with the splash and %d without it (%s and %s)"
           % (frames - UNSEEN_FRAMES, frames, pictures_shown(splash_out), pictures_shown(original_out)))
    splash_loads = LOAD.findall(splash_out)
    original_loads = LOAD.findall(original_out)
    expect(len(splash_loads) >= 2 and splash_loads == original_loads,
           "the same %d overlay loads, at the same frames with the same seeds" % len(splash_loads))
    for name in ("seed.log", "errors.log", "save.flash"):
        a = read_file(os.path.join(splash_place, name))
        b = read_file(os.path.join(original_place, name))
        expect(a is not None and a == b, "the %s files are the same (%s bytes)" % (name, a and len(a)))


def read_png(path):
    """The pixels of a PNG picture as src/frame.cpp writes it, 3 bytes each: 8-bit RGB, no row filtered."""
    with open(path, "rb") as f:
        data = f.read()
    at, packed = 8, b""
    while at < len(data):
        size, kind = struct.unpack_from(">I4s", data, at)
        packed += data[at + 8:at + 8 + size] if kind == b"IDAT" else b""
        at += 12 + size
    rows = zlib.decompress(packed)
    row = struct.unpack_from(">I", data, 16)[0] * 3 + 1  # the byte before each row names its filter
    return b"".join(rows[at + 1:at + row] for at in range(0, len(rows), row))


# The colours looked for in the picture: a hue in degrees, and how far from it a pixel may be.
HUES = {"red": (0, 15), "gold": (45, 10), "green": (120, 20), "blue": (220, 20), "purple": (280, 20)}
SEEN = 200  # pixels of a colour that count as showing it


def colour_counts(pixels):
    counts = dict.fromkeys(HUES, 0)
    for at in range(0, len(pixels), 3):
        r, g, b = pixels[at], pixels[at + 1], pixels[at + 2]
        hue, saturation, value = colorsys.rgb_to_hsv(r / 255, g / 255, b / 255)
        if saturation < 0.4 or value < 0.3:
            continue
        for name, (centre, width) in HUES.items():
            distance = abs(hue * 360 - centre) % 360
            if min(distance, 360 - distance) <= width:
                counts[name] += 1
    return counts


def check_picture(program, folder, control):
    picture = os.path.join(folder, "splash.png")
    options = ["--dev-boot", "1", "--full-speed", "--force-splash", "--splash-picture", picture]
    if control:
        options.append("--no-splash")
    code, _ = run(program, folder, options)
    expect(code == 0, "exit code %d" % code)
    expect(os.path.isfile(picture), "the splash's frame 147 is saved as %s" % picture)
    if not os.path.isfile(picture):
        return
    counts = colour_counts(read_png(picture))
    print("pixels of each colour: %s" % ", ".join("%s %d" % item for item in counts.items()))
    sides = [name for name in ("blue", "green", "purple") if counts[name] >= SEEN]
    expect(counts["red"] >= SEEN, "the red mask on the top shows (%d pixels)" % counts["red"])
    expect(len(sides) >= 1, "a recoloured side shows (%s)" % (", ".join(sides) or "none"))
    expect(counts["gold"] >= SEEN, "the name shows in gold (%d pixels)" % counts["gold"])


def check_setting(program, folder, control):
    home = os.path.join(folder, "home")
    os.makedirs(home)
    settings = os.path.join(home, "final-mutiny.cfg.json")
    name = "gBootScreenWrong" if control else "gBootScreen"
    for label, contents, extra, shown in (("no settings file", None, [], True),
                                          ("gBootScreen 0", '{"CVars": {"%s": 0}}\n' % name, [], False),
                                          ("--no-splash", None, ["--no-splash"], False),
                                          ("--window-commands", None, ["--window-commands", "10 stop_song"], False)):
        if os.path.exists(settings):
            os.remove(settings)
        if contents is not None:
            with open(settings, "w") as f:
                f.write(contents)
        code, out = run(program, folder, ["--dev-boot", "30", "--save-file", "save.flash", *extra], home)
        expect(code == 0, "%s: exit code %d" % (label, code))
        pictures = 30 - UNSEEN_FRAMES if shown else 30
        has_splash = SPLASH_LINE in out
        expect(has_splash == shown, "%s: the splash %s" % (label, "shows" if shown else "does not show"))
        if not shown:
            expect(pictures_shown(out) == pictures, "%s: 30 pictures (%s)" % (label, pictures_shown(out)))


def check_closed(program, folder, control):
    wait = 8.0 if control else 1.0
    path = os.path.join(folder, "out.txt")
    with open(path, "w+", errors="replace") as out:
        process = subprocess.Popen([program, "--dev-boot", "0", "--force-splash", "--save-file", "save.flash"],
                                   cwd=folder, env=window_env(folder), stdout=out, stderr=subprocess.STDOUT)
        # The program prints SPLASH_LINE as the splash starts; the sanitizers make the start slow.
        for _ in range(600):
            if process.poll() is not None:
                break
            with open(path, errors="replace") as printed:
                if SPLASH_LINE in printed.read():
                    break
            time.sleep(0.1)
        time.sleep(wait)
        if process.poll() is None:
            process.send_signal(signal.SIGTERM)
        try:
            code = process.wait(timeout=10)
        except subprocess.TimeoutExpired:
            process.kill()
            code = process.wait()
        out.seek(0)
        text = out.read()
    sys.stdout.write(text)
    if code == EXIT_SKIP:
        sys.exit(EXIT_SKIP)
    expect(code == 0, "exit code %d after the request to end, %.0f seconds in" % (code, wait))
    expect(CLOSED_IN_SPLASH in text, "the program says that the window was closed during the splash")
    expect(LOAD.search(text) is None, "the game never started: no overlay was loaded")


def main():
    if len(sys.argv) < 4:
        sys.exit(__doc__)
    kind, folder, program = sys.argv[1], sys.argv[2], os.path.abspath(sys.argv[3])
    shutil.rmtree(folder, ignore_errors=True)
    os.makedirs(folder)
    base, _, control = kind.partition("-")  # control: the control's name, or "" for the check itself
    if base == "same":
        check_same(program, folder, int(sys.argv[4]), control)
    elif base == "picture":
        check_picture(program, folder, control)
    elif base == "setting":
        check_setting(program, folder, control)
    elif base == "closed":
        check_closed(program, folder, control)
    else:
        sys.exit(__doc__)
    finish()


if __name__ == "__main__":
    main()
