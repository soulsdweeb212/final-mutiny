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
8. A folder the program cannot write to, the ROM given: the game runs from the ROM this time, and the program says why.
9. A file that is an N64 ROM but not the supported one, given: the program says so and ends with exit code 2.
10. The player's game in its window (SDL's offscreen driver, no sound device) for SAVE_FRAMES frames, from the
    archive: the game's save file, its log and its settings are written into the folder. Skipped where no window can
    open.
At the end the folders are deleted, archives and all: an archive holds the game's data and is never kept.

The folder is given to the program in $SHIP_HOME, which LibUltraShip reads on Linux only, so on other systems the test
is skipped; it is skipped too (exit code 77) when there is no ROM, as on CI.

Usage: check.py PROGRAM FOLDER ROM   ($FM_ROM, when it is set, is the ROM instead)
Adapted from Turnbuckle Dive's tests/first_launch/check.py (MIT, Copyright (c) 2026 soulsdweeb212).
"""
import os
import re
import shutil
import stat
import struct
import subprocess
import sys
import zipfile

SKIP = 77
ARCHIVE = "nomercy.o2r"
STAMP = "nomercy/extract.txt"
FROM_ARCHIVE = "Status: supported ROM, from the game's archive"
FROM_ROM = "Status: supported ROM\n"
WRITING = "Writing the game's archive"
UNUSABLE = "The game's archive cannot be used"
FRAMES = 300
BOOTED = f"Stopped after {FRAMES} frames (--frames)"
SAVE_FRAMES = 600  # the game makes its new save within these frames of the boot (tests/dev_boot/save_file.py)
SAVE_FILE = "final-mutiny.flash"
FLASH_BYTES = 0x20000
NO_WINDOW = "The game cannot start: there is no screen"


def run(program, folder, args, rom_variable=None, window=False):
    env = dict(os.environ, SHIP_HOME=folder, FM_NO_DECOMP_ROM="1")
    env.pop("FM_ROM", None)
    if rom_variable is not None:
        env["FM_ROM"] = rom_variable
    if window:
        # Out of sight, with no sound device; the graphics driver keeps a few blocks to the end (as the window tests).
        env.update(SDL_VIDEO_DRIVER="offscreen", SDL_AUDIO_DRIVER="dummy", ASAN_OPTIONS="detect_leaks=0")
        frames = ["--frames", str(SAVE_FRAMES)]
    else:
        frames = ["--headless", "--frames", str(FRAMES)]
    done = subprocess.run([program] + args + frames, cwd=folder, env=env,
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=600)
    # The program's output goes into the test's, where CTest finds any sanitizer report (the asan preset).
    print(done.stdout)
    return done.returncode, done.stdout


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


def written_again(code, out, archive, why):
    return (code == 0 and UNUSABLE in out and why in out and WRITING in out and FROM_ARCHIVE in out and BOOTED in out
            and os.path.isfile(archive) and not os.path.exists(archive + ".part"))


def main():
    if len(sys.argv) != 4:
        print("usage: check.py PROGRAM FOLDER ROM")
        return 2
    program, folder = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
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
            check("a folder that cannot be written to: the game runs from the ROM and the program says why",
                  code == 0 and "could not be written" in out and "runs from the ROM this time" in out
                  and FROM_ROM in out and BOOTED in out and not os.path.exists(os.path.join(locked, ARCHIVE)))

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
                  and os.path.isfile(save) and os.path.getsize(save) == FLASH_BYTES
                  and os.path.isfile(os.path.join(folder, "logs", "final-mutiny.log"))
                  and os.path.isfile(os.path.join(folder, "final-mutiny.cfg.json")))
    finally:
        if os.path.isdir(locked):
            os.chmod(locked, stat.S_IRWXU)
        shutil.rmtree(locked, ignore_errors=True)
        shutil.rmtree(folder, ignore_errors=True)
    print("PASS: the player's launch writes the game's archive once, starts from it after, writes it again when it "
          "cannot be used, runs from the ROM when it cannot be written, and keeps its files in its folder")
    return 0


if __name__ == "__main__":
    sys.exit(main())
