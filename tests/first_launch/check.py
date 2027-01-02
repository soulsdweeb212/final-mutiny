"""first_launch: checks the player's launch (src/first_launch.h) with a folder of its own for the port's files.

Each launch but the last runs the game from its boot for FRAMES frames without a window (--headless --frames), as the
player's game runs in its window. Every launch runs with $FM_NO_DECOMP_ROM, so that the program cannot find the
decompilation's baserom.z64, and without $FM_ROM unless it says so.
1. No ROM anywhere: the program says where to put it, ends with exit code 1 and writes nothing.
2. The ROM given as the first argument: the program writes the game's archive into the folder and boots the game from
   it; no .part file is left.
3. The next launch, with no ROM: it boots from the archive and writes nothing.
4. An archive with one byte damaged inside the packed bytes of its largest file (as a disk might damage it), the ROM
   given: the file's CRC-32 no longer fits, so the program says the archive cannot be used, writes it again and runs
   from it.
5. A damaged archive (cut to half its size), with the ROM in the folder under another name (a link to it, named as a
   player might name it): the program says the archive cannot be used, finds the ROM, writes the archive again and
   runs from it.
6. An archive of another format, the ROM given: written again.
7. An archive written from another ROM, the ROM given in $FM_ROM: written again.
8. $SHIP_HOME a folder the program cannot write to, the ROM given: the program says so and stops with exit code 1
   before it reads the ROM, and writes nothing.
9. A file that is an N64 ROM but not the supported one, given: the program says so and ends with exit code 2.
10. The player's game in its window (SDL's offscreen driver, no sound device) for SAVE_FRAMES frames, from the
    archive: every file it writes (PLAYER_FILES: the archive, the save file with the game's header page, the error
    log, the settings, ImGui's settings, the console log) is in the folder, and the console log logs/final-mutiny.log
    holds what the program printed (the ROM's status, an overlay's load) and LibUltraShip's lines. Right after its
    header come the two lines printed before it could open, word for word as the console shows them, each printed
    once: "Final Mutiny VERSION" and "Folder: FOLDER".
11. A new version put in the same folder (the archive's stamp names another format), with the ROM left beside it: the
    archive is written again, and the save file is read and kept byte for byte. The console log of step 10 is kept as
    logs/final-mutiny-previous.log, and the new one says the archive was written.
12. Steam's "Exit game": the game in its window with no frame limit gets SIGTERM once it has made its new save; SDL
    turns it into a request to quit, so the window closes, the run ends with exit code 0 and the save file is whole
    (no FILE.new left). With no frame limit and no settings file, the game starts with the splash screen (F1's Boot
    setting's default), its pictures made from the archive.
13. No $SHIP_HOME, the program (linked with its f3d.o2r and game pad list into a folder of its own, as a player
    installs it) started from another current folder: every file beside the program, none in the current folder.
14. The same program folder made read-only, $HOME a folder of the test's: every file in ~/.local/share/final-mutiny
    (the AppImage launcher's rule, packaging/AppRun), the program says so, and nothing is written into the program's
    folder or the current folder. The note that says so is printed before the console log opens, after the version
    and the folder, and the log has the three lines right after its header.
15. The AppImage in a folder the player cannot write to, with the ROM beside it: the program started through
    packaging/AppRun (in a stand-in AppDir), $APPIMAGE naming a stand-in AppImage file in that read-only folder, $HOME
    a folder of the test's. With no ROM there yet, "No ROM found" says to put it beside the AppImage, in that folder;
    with the ROM there (under a name of the player's), it is found there, every file goes into
    ~/.local/share/final-mutiny, the program says so, and nothing is written beside the AppImage or into the current
    folder.
16. The log level (F1, Debug, Log level) at Warning in the settings file, run after 11: the console log has none of
    LibUltraShip's info lines that come after the settings are read (the log starts before that), still has the game's
    own lines, and the settings file keeps the choice.
10 to 16 are skipped where no window can open. At the end the folders are deleted, archives and all: an archive holds
the game's data and is never kept.

The folder is given to the program in $SHIP_HOME (but in 13 and 14), which LibUltraShip reads on Linux only, so on
other systems the test is skipped; it is skipped too (exit code 77) when there is no ROM, as on CI.

Each of 10's console log, 12, 13, 14, 15 and 16 has a control, CONTROL below, which runs that step alone with a fault
planted (the function's comment says which); the check must fail it ("FAIL: ...").

Usage: check.py PROGRAM FOLDER ROM [CONTROL]   ($FM_ROM, when it is set, is the ROM instead)
Adapted from Turnbuckle Dive's tests/first_launch/check.py (MIT, Copyright (c) 2026 soulsdweeb212).
"""
import json
import os
import re
import shutil
import signal
import stat
import struct
import subprocess
import sys
import tempfile
import time
import zipfile

SKIP = 77
ARCHIVE = "nomercy.o2r"
STAMP = "nomercy/extract.txt"
FROM_ARCHIVE = "Status: supported ROM, from the game's archive"
WRITING = "Writing the game's archive"
UNUSABLE = "The game's archive cannot be used"
FRAMES = 300
BOOTED = f"Stopped after {FRAMES} frames (--frames)"
SAVE_FRAMES = 600  # the game makes its new save within these frames of the boot (tests/dev_boot/save_file.py)
SAVE_FILE = "final-mutiny.flash"
SAVE_WAIT_SECONDS = 120
FLASH_BYTES = 0x20000
PAGE_BYTES = 0x80
HEADER_NUMBER = 0x4000
HEADER_MAGIC = 0x80721
SETTINGS_FILE = "final-mutiny.cfg.json"
CONSOLE_LOG = os.path.join("logs", "final-mutiny.log")
PREVIOUS_CONSOLE_LOG = os.path.join("logs", "final-mutiny-previous.log")
# Every file the player's game in its window writes, all in its folder.
PLAYER_FILES = (ARCHIVE, SAVE_FILE, "final-mutiny-errors.log", SETTINGS_FILE, "imgui.ini", CONSOLE_LOG)
NOT_WRITABLE = "cannot be written to, so the game keeps its archive, your save, its settings and its logs in"
LEVEL_WARNING = 3  # spdlog's level "warn" (src/log_level.h)
LATER_INFO_LINE = "[info] SDL Audio initialized"  # LibUltraShip's, after it has read the settings
NO_WINDOW = "The game cannot start: there is no screen"
SPLASH = "The splash screen (F1, Enhancements, Boot)"  # src/dev/dev_boot.c, as the splash starts


def launch_env(folder, rom_variable=None, window=False, home=None, appimage=None, extra_env=None):
    """The environment of a launch: $SHIP_HOME is folder, or not set when folder is None (the program then chooses its
    folder itself); home, when given, is $HOME, with no $XDG_DATA_HOME; appimage, when given, is $APPIMAGE (else it is
    not set, as outside an AppImage); extra_env, when given, is added last."""
    env = dict(os.environ, FM_NO_DECOMP_ROM="1")
    for name in ("FM_ROM", "SHIP_HOME", "APPIMAGE"):
        env.pop(name, None)
    if folder is not None:
        env["SHIP_HOME"] = folder
    if appimage is not None:
        env["APPIMAGE"] = appimage
    if home is not None:
        env["HOME"] = home
        env.pop("XDG_DATA_HOME", None)
    if rom_variable is not None:
        env["FM_ROM"] = rom_variable
    if window:
        # Out of sight, with no sound device; the graphics driver keeps a few blocks to the end (as the window tests).
        env.update(SDL_VIDEO_DRIVER="offscreen", SDL_AUDIO_DRIVER="dummy", ASAN_OPTIONS="detect_leaks=0")
    if extra_env is not None:
        env.update(extra_env)
    return env


def run(program, folder, args, rom_variable=None, window=False, cwd=None, home=None, appimage=None, extra_env=None):
    env = launch_env(folder, rom_variable, window, home, appimage, extra_env)
    if window:
        frames = ["--frames", str(SAVE_FRAMES)]
    else:
        frames = ["--headless", "--frames", str(FRAMES)]
    done = subprocess.run([program] + args + frames, cwd=cwd or folder, env=env,
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=600)
    # The program's output goes into the test's, where CTest finds any sanitizer report (the asan preset).
    print(done.stdout)
    return done.returncode, done.stdout


def stop_like_steam(program, folder, extra_env):
    """The player's game in its window with no frame limit, stopped as Steam's "Exit game" stops it: SIGTERM once the
    game has made its new save. Returns the exit code and the output, or None when no save came."""
    env = dict(launch_env(folder, window=True), **extra_env)
    save = os.path.join(folder, SAVE_FILE)
    # The output goes to a file: a pipe that nobody reads while the game runs could fill and hold the game still.
    with tempfile.TemporaryFile("w+") as output:
        game = subprocess.Popen([program], cwd=folder, env=env, stdout=output, stderr=subprocess.STDOUT, text=True)
        waited = 0.0
        while not os.path.isfile(save) and game.poll() is None and waited < SAVE_WAIT_SECONDS:
            time.sleep(0.5)
            waited += 0.5
        made = os.path.isfile(save)
        if made:
            game.send_signal(signal.SIGTERM)
        else:
            game.kill()
        game.wait(timeout=120)
        output.seek(0)
        out = output.read()
    print(out)
    return (game.returncode, out) if made else None


def has_header_page(path):
    """Whether the save file holds the game's header page in the N64's order (tests/dev_boot/save_file.py)."""
    with open(path, "rb") as f:
        chip = f.read()
    for page in range(0, len(chip), PAGE_BYTES):
        number = struct.unpack(">H", chip[page + 2:page + 4])[0]
        magic = struct.unpack(">I", chip[page + 0x18:page + 0x1C])[0]
        if number == HEADER_NUMBER and magic == HEADER_MAGIC:
            return True
    return False


def program_folder(program, folder):
    """A folder that holds the program as a player installs it, with the files it reads beside it (links where the
    file system allows them)."""
    fresh(folder)
    build = os.path.dirname(program)
    for name in (os.path.basename(program), "f3d.o2r", "gamecontrollerdb.txt"):
        source = os.path.join(build, name)
        try:
            os.link(source, os.path.join(folder, name))
        except OSError:
            shutil.copy2(source, os.path.join(folder, name))
    return os.path.join(folder, os.path.basename(program))


def player_files_in(folder):
    return all(os.path.isfile(os.path.join(folder, name)) for name in PLAYER_FILES)


def check(step, ok):
    if not ok:
        print(f"FAIL: {step}")
        sys.exit(1)
    print(f"ok: {step}")


def fresh(folder):
    shutil.rmtree(folder, ignore_errors=True)
    os.makedirs(folder)


def change_stamp(archive, change):
    """Writes the archive again with its stamp changed by change(text)."""
    copy = archive + ".copy"
    with zipfile.ZipFile(archive) as old, zipfile.ZipFile(copy, "w", zipfile.ZIP_STORED) as new:
        for item in old.infolist():
            data = old.read(item.filename)
            if item.filename == STAMP:
                data = change(data.decode("ascii")).encode("ascii")
            new.writestr(item, data)
    os.replace(copy, archive)


def damage_one_byte(archive):
    """Flips the byte half way through the packed bytes of the archive's largest file, behind the zip's back."""
    with zipfile.ZipFile(archive) as z:
        largest = max(z.infolist(), key=lambda item: item.compress_size)
    with open(archive, "r+b") as f:
        f.seek(largest.header_offset + 26)
        name_size, extra_size = struct.unpack("<HH", f.read(4))
        place = largest.header_offset + 30 + name_size + extra_size + largest.compress_size // 2
        f.seek(place)
        byte = f.read(1)[0]
        f.seek(place)
        f.write(bytes([byte ^ 0xFF]))
    print(f"damaged: the byte at {place}, inside the packed bytes of {largest.filename}")


def read_text(path):
    if not os.path.isfile(path):
        return ""
    with open(path, errors="replace") as f:
        return f.read()


def early_lines_in_log(log, out, early):
    """Whether the console's first lines are early, the lines the program printed before its console log could open,
    each printed once, and the log has them word for word right after its header, each once."""
    console = out.splitlines()
    lines = log.splitlines()
    count = len(early)
    return (console[:count] == early and lines[1:count + 1] == early
            and all(console.count(line) == 1 and lines.count(line) == 1 for line in early))


def check_console_log(program, folder, rom, control=None, out=""):
    """10, the console log: after the game's window run (out: what it printed), logs/final-mutiny.log holds what the
    program printed (the ROM's status, the load of overlay 1) and LibUltraShip's lines ("[info]"), and right after its
    header the version and folder lines printed before it opened. The control "console-log" runs the window run with
    $FM_CONSOLE_LOG_FILE_ONLY set, which keeps the printed lines out of the file (only its header goes in), as before
    the console log: the check must fail."""
    if control == "console-log":
        fresh(folder)
        run(program, folder, [rom])
        _, out = run(program, folder, [], window=True, extra_env={"FM_CONSOLE_LOG_FILE_ONLY": "1"})
    log = read_text(os.path.join(folder, CONSOLE_LOG))
    version = out.splitlines()[0] if out else ""
    check("the game in its window: its console log holds what it printed and LibUltraShip's lines",
          log.startswith("Final Mutiny log: version ") and "Status: supported ROM" in log
          and re.search(r"frame \d+: overlay 1 loaded", log) is not None and "] [info] " in log)
    check("the game in its window: the version and folder lines, printed before the console log opened, are in it "
          "right after its header, word for word, and on the console once",
          version.startswith("Final Mutiny ") and early_lines_in_log(log, out, [version, f"Folder: {folder}"]))


def check_previous_console_log(folder, log_before):
    """11, the console log: the next window run keeps step 10's log as logs/final-mutiny-previous.log, and its own log
    starts again (the archive written again is in it, not in the previous one)."""
    log = read_text(os.path.join(folder, CONSOLE_LOG))
    previous = read_text(os.path.join(folder, PREVIOUS_CONSOLE_LOG))
    check("the next run keeps the last console log as logs/final-mutiny-previous.log and starts its own again",
          previous == log_before and WRITING in log and WRITING not in previous
          and log.count("Final Mutiny log: version ") == 1)


def check_log_level(program, folder, rom, control=None):
    """16. The log level Warning in the settings file. The control "log-level-wrong-name" writes it under a name that the
    program does not read, so that LibUltraShip's info lines are in the log: the check must fail."""
    if control is not None:
        fresh(folder)
        run(program, folder, [rom])
    name = "gLogLevel" if control is None else "gLogLevelWrong"
    settings = os.path.join(folder, SETTINGS_FILE)
    with open(settings, "w") as f:
        json.dump({"CVars": {name: LEVEL_WARNING}}, f)
    code, _ = run(program, folder, [], window=True)
    log = read_text(os.path.join(folder, CONSOLE_LOG))
    with open(settings) as f:
        kept = json.load(f).get("CVars", {}).get(name)
    check("gLogLevel 3 in the settings file: none of LibUltraShip's later info lines in the console log, the game's own "
          "lines in it, and the setting kept",
          code == 0 and LATER_INFO_LINE not in log and "Status: supported ROM" in log
          and re.search(r"frame \d+: overlay 1 loaded", log) is not None and kept == LEVEL_WARNING)


def check_steam_exit(program, folder, rom, control=None):
    """12. Steam's "Exit game": SIGTERM, which SDL turns into a request to quit. The window closes, the run ends, and
    the save is whole. The control "sigterm-unhandled" asks SDL to leave SIGTERM alone (SDL_NO_SIGNAL_HANDLERS), so
    that SIGTERM ends the program at once, as before SDL had started: the check must fail."""
    save = os.path.join(folder, SAVE_FILE)
    extra_env = {"SDL_NO_SIGNAL_HANDLERS": "1"} if control == "sigterm-unhandled" else {}
    fresh(folder)
    code, out = run(program, folder, [rom])
    stopped = stop_like_steam(program, folder, extra_env) if code == 0 else None
    check("SIGTERM (Steam's Exit game) after the game made its save: the window closes, the run ends with 0, and the "
          "save is whole",
          stopped is not None and stopped[0] == 0 and "the window was closed" in stopped[1]
          and os.path.getsize(save) == FLASH_BYTES and has_header_page(save) and not os.path.exists(save + ".new"))
    check("the game in its window with no frame limit starts with the splash screen, made from the archive",
          stopped is not None and SPLASH in stopped[1])


def check_other_folder(program, folder, rom, control=None):
    """13. Started by Steam from a folder of its choosing, with no $SHIP_HOME: the program's files go beside the
    program, nothing into the current folder. The control "dev-boot" starts the developer boot instead, which keeps
    its error log in the current folder: the check must fail."""
    start = folder + "_start"
    installed = program_folder(program, folder + "_program")
    fresh(start)
    if control == "dev-boot":
        env = launch_env(None, window=True)
        done = subprocess.run([installed, "--dev-boot", str(SAVE_FRAMES), rom], cwd=start, env=env,
                              stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=600)
        print(done.stdout)
        code = done.returncode
    else:
        code, out = run(installed, None, [rom], window=True, cwd=start)
    in_start = os.listdir(start)
    print(f"in the current folder: {in_start}")
    check("no $SHIP_HOME, started from another folder: every file beside the program, none in the current folder",
          code == 0 and player_files_in(os.path.dirname(installed)) and in_start == [])


def check_read_only_program(program, folder, rom, control=None):
    """14. The program in a folder the player cannot write to, with no $SHIP_HOME: its files go to
    ~/.local/share/final-mutiny, as the AppImage's launcher would choose, and it says so. The control "ship-home"
    sets $SHIP_HOME to the program's folder, as a launcher that ignored the rule would: the check must fail."""
    start = folder + "_start"
    home = folder + "_home"
    installed = program_folder(program, folder + "_program")
    program_dir = os.path.dirname(installed)
    os.chmod(program_dir, stat.S_IRUSR | stat.S_IXUSR)
    if os.access(program_dir, os.W_OK):
        print("SKIP: a program folder that cannot be written to (this user can write to any folder)")
        return
    fresh(home)
    fresh(start)
    data = os.path.join(home, ".local", "share", "final-mutiny")
    ship_home = program_dir if control == "ship-home" else None
    code, out = run(installed, ship_home, [rom], window=True, cwd=start, home=home)
    check("the program in a folder it cannot write to: every file in ~/.local/share/final-mutiny, and it says so",
          code == 0 and f"{NOT_WRITABLE} {data}" in out and player_files_in(data) and os.listdir(start) == []
          and len(os.listdir(program_dir)) == 3)
    log = read_text(os.path.join(data, CONSOLE_LOG))
    version = out.splitlines()[0] if out else ""
    note = f"The folder {program_dir} {NOT_WRITABLE} {data}."
    check("the program in a folder it cannot write to: the note that says so, printed before the console log opened, "
          "is in it after the version and folder lines, right after its header",
          version.startswith("Final Mutiny ") and early_lines_in_log(log, out, [version, f"Folder: {data}", note]))


def check_read_only_appimage(program, folder, rom, control=None):
    """15. The AppImage in a folder the player cannot write to, with the ROM beside it: packaging/AppRun sends the files
    to ~/.local/share/final-mutiny, and the program finds the ROM beside the AppImage ($APPIMAGE's folder). The control
    "appimage-unset" leaves $APPIMAGE unset, so that the AppImage's folder is left out of the search, as before the
    program read $APPIMAGE, and skips the "No ROM found" part: the check that the ROM beside the AppImage is found there
    must fail."""
    start = folder + "_start"
    home = folder + "_home"
    beside = folder + "_appimage"
    data = os.path.join(home, ".local", "share", "final-mutiny")
    # A stand-in AppDir as tools/make_appimage.sh lays it out: AppRun, and the program with its files in usr/bin.
    appdir = folder + "_appdir"
    fresh(appdir)
    program_folder(program, os.path.join(appdir, "usr", "bin"))
    apprun = os.path.join(appdir, "AppRun")
    shutil.copy2(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "packaging", "AppRun"), apprun)
    # The folder the player put the AppImage in: a stand-in AppImage file, and later the ROM.
    fresh(beside)
    appimage = os.path.join(beside, "FinalMutiny-x86_64.AppImage")
    with open(appimage, "wb"):
        pass
    os.chmod(beside, stat.S_IRUSR | stat.S_IXUSR)
    if os.access(beside, os.W_OK):
        print("SKIP: an AppImage folder that cannot be written to (this user can write to any folder)")
        return
    given = None if control == "appimage-unset" else appimage
    fresh(start)
    if control is None:
        fresh(home)
        code, out = run(apprun, None, [], cwd=start, home=home, appimage=given)
        check("the AppImage in a folder it cannot write to, no ROM yet: the program says to put it beside the AppImage",
              code == 1 and f"beside the AppImage, in {beside} (or in {data}, the game's folder)" in out)

    os.chmod(beside, stat.S_IRWXU)
    found = os.path.join(beside, "WWF No Mercy (USA).z64")
    os.symlink(rom, found)
    os.chmod(beside, stat.S_IRUSR | stat.S_IXUSR)
    fresh(home)
    code, out = run(apprun, None, [], window=True, cwd=start, home=home, appimage=given)
    check("the AppImage in a folder it cannot write to, the ROM beside it: found there",
          code == 0 and f"from the ROM {found}" in out and FROM_ARCHIVE in out)
    left_beside = sorted(os.listdir(beside))
    check("the AppImage in a folder it cannot write to: every file in ~/.local/share/final-mutiny, it says so, and "
          "nothing beside the AppImage or in the current folder",
          f"{NOT_WRITABLE} {data}" in out and player_files_in(data) and os.listdir(start) == []
          and left_beside == sorted([os.path.basename(appimage), os.path.basename(found)]))


CONTROLS = {"console-log": check_console_log, "sigterm-unhandled": check_steam_exit, "dev-boot": check_other_folder,
            "ship-home": check_read_only_program, "appimage-unset": check_read_only_appimage,
            "log-level-wrong-name": check_log_level}


def written_again(code, out, archive, why):
    return (code == 0 and UNUSABLE in out and why in out and WRITING in out and FROM_ARCHIVE in out and BOOTED in out
            and os.path.isfile(archive) and not os.path.exists(archive + ".part"))


def main():
    if len(sys.argv) not in (4, 5) or (len(sys.argv) == 5 and sys.argv[4] not in CONTROLS):
        print("usage: check.py PROGRAM FOLDER ROM [" + "|".join(CONTROLS) + "]")
        return 2
    program, folder = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
    control = sys.argv[4] if len(sys.argv) == 5 else None
    rom = os.path.abspath(os.environ.get("FM_ROM") or sys.argv[3])
    if not sys.platform.startswith("linux"):
        print("SKIP: LibUltraShip reads SHIP_HOME on Linux only")
        return SKIP
    if not os.path.isfile(rom):
        print(f"SKIP: no ROM ({rom})")
        return SKIP
    archive = os.path.join(folder, ARCHIVE)
    locked = os.path.join(folder + "_locked")
    try:
        if control is not None:
            # A control runs its step alone, with what it plants; check() ends the program when the step fails.
            CONTROLS[control](program, folder, rom, control)
            return 0
        fresh(folder)
        code, out = run(program, folder, [])
        check("no ROM anywhere: the program says where to put it, ends with 1 and writes nothing",
              code == 1 and "No ROM found" in out and os.listdir(folder) == [])

        code, out = run(program, folder, [rom])
        check("the ROM given: the archive is written and the game boots from it",
              code == 0 and WRITING in out and FROM_ARCHIVE in out and BOOTED in out and os.path.isfile(archive)
              and not os.path.exists(archive + ".part"))

        code, out = run(program, folder, [])
        check("the next launch boots from the archive and writes nothing",
              code == 0 and WRITING not in out and FROM_ARCHIVE in out and BOOTED in out)

        damage_one_byte(archive)
        code, out = run(program, folder, [rom])
        check("an archive with one byte damaged inside a file is written again (the file's CRC-32 no longer fits)",
              written_again(code, out, archive, "CRC error"))

        with open(archive, "r+b") as f:
            f.truncate(os.path.getsize(archive) // 2)
        found = os.path.join(folder, "My No Mercy.Z64")
        os.symlink(rom, found)
        code, out = run(program, folder, [])
        os.remove(found)
        check("a damaged archive is written again from the ROM found in the folder",
              written_again(code, out, archive, "") and f"from the ROM {found}" in out)

        change_stamp(archive, lambda text: re.sub(r"format \d+", "format 9999", text))
        code, out = run(program, folder, [rom])
        check("an archive of another format is written again", written_again(code, out, archive, "another format"))

        change_stamp(archive, lambda text: re.sub(r"rom [0-9a-f]{40}", "rom " + "0" * 40, text))
        code, out = run(program, folder, [], rom_variable=rom)
        check("an archive from another ROM is written again", written_again(code, out, archive, "another ROM"))

        fresh(locked)
        os.chmod(locked, stat.S_IRUSR | stat.S_IXUSR)
        if os.access(locked, os.W_OK):
            print("SKIP: a folder that cannot be written to (this user can write to any folder)")
        else:
            code, out = run(program, locked, [rom])
            check("$SHIP_HOME a folder that cannot be written to: the program says so and stops, before the ROM",
                  code == 1 and f"cannot write to its folder {locked}" in out and "ROM:" not in out
                  and os.listdir(locked) == [])

        other = os.path.join(folder, "other.z64")
        with open(other, "wb") as f:
            f.write(bytes([0x80, 0x37, 0x12, 0x40]) + bytes(0x10000 - 4))
        code, out = run(program, folder, [other])
        check("an N64 ROM that is not the supported one: the program says so and ends with 2",
              code == 2 and "is not the supported ROM of No Mercy" in out)

        code, out = run(program, folder, [], window=True)
        if code == 1 and NO_WINDOW in out:
            print("SKIP: the game in its window (no screen, or no OpenGL for it)")
        else:
            save = os.path.join(folder, SAVE_FILE)
            check("the game in its window: from the archive, its save, log and settings in the folder",
                  code == 0 and FROM_ARCHIVE in out and f"Stopped after {SAVE_FRAMES} frames (--frames)" in out
                  and os.path.isfile(save) and os.path.getsize(save) == FLASH_BYTES and has_header_page(save)
                  and player_files_in(folder))
            check_console_log(program, folder, rom, out=out)
            log_before = read_text(os.path.join(folder, CONSOLE_LOG))
            with open(save, "rb") as f:
                saved = f.read()

            # A new version of the program, put in the same folder: its archive format differs, so the archive is
            # written again from the ROM the player left beside it, and the save is read and kept.
            change_stamp(archive, lambda text: re.sub(r"format \d+", "format 9999", text))
            beside = os.path.join(folder, "No Mercy.z64")
            os.symlink(rom, beside)
            code, out = run(program, folder, [], window=True)
            os.remove(beside)
            with open(save, "rb") as f:
                kept = f.read() == saved
            check("a new version in the same folder: the archive is written again, the save is read and kept",
                  code == 0 and WRITING in out and FROM_ARCHIVE in out and f"save: read {save}" in out and kept)
            check_previous_console_log(folder, log_before)
            check_log_level(program, folder, rom)

            check_steam_exit(program, folder, rom)
            check_other_folder(program, folder, rom)
            check_read_only_program(program, folder, rom)
            check_read_only_appimage(program, folder, rom)
    finally:
        for left in (locked, folder + "_program", folder + "_appimage"):
            if os.path.isdir(left):
                os.chmod(left, stat.S_IRWXU)
        for left in (locked, folder, folder + "_program", folder + "_start", folder + "_home", folder + "_appimage",
                     folder + "_appdir"):
            shutil.rmtree(left, ignore_errors=True)
    print("PASS: the player's launch writes the game's archive once, starts from it after, writes it again when it "
          "cannot be used or a new version needs it, stops when its folder cannot be written, keeps every file in its "
          "folder (beside the program, or ~/.local/share/final-mutiny when that cannot be written), writes what it "
          "prints to its console log at the log level of its settings, finds the ROM beside the AppImage, and keeps "
          "its save across versions and Steam's SIGTERM")
    return 0


if __name__ == "__main__":
    sys.exit(main())
