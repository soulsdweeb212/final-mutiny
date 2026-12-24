#!/usr/bin/env python3
"""The save file of the developer boot (src/game_saves.c): the flash chip's 128 KiB kept in a file, in the N64's byte
order, read before the game runs and written whole, through a new file, after each frame in which the game wrote to it.

Usage: python3 tests/dev_boot/save_file.py KIND FOLDER PROGRAM

KIND:
  missing       a run with --save-file naming no file: the flash starts erased, the game makes its new save, and the
                file is there afterwards, 128 KiB, with the game's header page in the N64's order (number 0x4000 at
                +0x02, magic number 0x80721 at +0x18, both big-endian).
  missing-no-option  the control: the same run without --save-file: no file is made, and the check must fail.
  damaged       a file of 1,000 bytes, no size a flash save has: the run says so on stderr and in the error log,
                starts with an erased flash, and leaves the file as it was, though the game writes its new save.
  damaged-whole-size  the control: a file of 128 KiB of the same junk is taken for a flash save, and the game's new
                save writes over it: the check must fail.
  round-trip    a wrestler made and saved (tests/dev_boot/create_wrestler.pads, which then plays a match with it),
                then the program run again with the same file along tests/dev_boot/created_wrestler_match.pads: the
                game reads the save, and its match has the same wrestler for both sides, as the first run's (the
                wrestler ids and the first bytes of both match records in the hand-over log).
  round-trip-fresh  the control: the second run with a file that is not there yet: the page EDIT 1 holds other
                wrestlers, and the check must fail.
  project64     the first run's file as Project64 keeps it (each 32-bit word's bytes the other way round), once only up
                to its last page that is not erased, as Project64 writes it, and once whole: each is read in, a copy
                of it is kept as FILE.project64, the file is then the whole chip in the N64's order (so that the next
                start keeps no second copy), and the second run has the made wrestler, as in round-trip.
  project64-unturned  the control: the short file in the N64's order: it has no header page in Project64's order, so
                it is refused, the game finds no save, and the check must fail.
  atomic        a new save made, then the options changed and saved (tests/dev_boot/save_options.pads) with --fault
                save-write, which stops the program in the middle of the save file's write: the old file is whole and
                unchanged, the cut-off write is in FILE.new, and the next run reads the old file.
  atomic-no-fault  the control: the same without the fault: the options are saved into the file, and the check that
                the file is unchanged must fail.
FOLDER gets the files and logs of the runs, PROGRAM is final-mutiny-boot.
Exit code: 0 passed, 1 failed, 77 skipped (no ROM).
"""
import os
import re
import subprocess
import sys

EXIT_SKIP = 77
HERE = os.path.dirname(os.path.abspath(__file__))
FLASH_BYTES = 0x20000
PAGE_BYTES = 0x80
ERASED_PAGE = b"\xff" * PAGE_BYTES
HEADER_NUMBER = 0x4000
HEADER_MAGIC = 0x80721
NEW_SAVE_FRAMES = 600         # the game makes its new save within these frames of the boot
CREATE_FRAMES = 6925          # create_wrestler.pads: the wrestler made and saved, then into the match
MATCH_FRAMES = 5300           # created_wrestler_match.pads: overlay 4 loads at frame 5270
OPTIONS_FRAMES = 5000         # save_options.pads: the options saved at frame 4931
DAMAGED_BYTES = 1000
# The error log's lines that say something went wrong (as tests/dev_boot/soak.py), apart from the planted stop.
BAD_LINE = re.compile(r"crashed|hangs|stand-in|port_fatal|sanitizer|dev-boot failed")
# The hand-over log's lines that tell the match's wrestlers (src/dev/hand_over.c): of the four wrestler ids, the two
# of a single match's sides (the other two differ between runs that reach the same match by other screens).
WRESTLER_LINES = ("wrestler ids", "record 0 first 16 bytes", "record 1 first 16 bytes")
SIDES = 2


class Skip(Exception):
    pass


class Runs:
    def __init__(self, folder, program):
        self.folder = folder
        self.program = program
        self.failures = []

    def path(self, name):
        return os.path.join(self.folder, name)

    def fail(self, what):
        self.failures.append(what)
        print(f"FAIL: {what}")

    def run(self, name, frames, options, planted_stop=False):
        """Runs the boot without a window; returns its output. A run must end with exit code 0 and nothing wrong in
        its error log, unless planted_stop: then it must stop with the planted fault."""
        log = self.path(f"{name}_errors.log")
        command = [*self.program, "--dev-boot", str(frames), "--headless", "--error-log", log, *options]
        done = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace")
        lines = [line for line in done.stdout.splitlines() if line.startswith("save:") or "overlay 4" in line]
        print(f"run {name}: exit code {done.returncode}" + "".join(f"\n  {line}" for line in lines))
        if done.returncode == EXIT_SKIP:
            raise Skip()
        text = open(log, encoding="utf-8", errors="replace").read() if os.path.exists(log) else ""
        if planted_stop:
            if done.returncode == 0 or "planted by --fault save-write" not in text:
                self.fail(f"run {name}: the planted fault did not stop the program (exit code {done.returncode})")
        else:
            if done.returncode != 0:
                self.fail(f"run {name}: exit code {done.returncode}")
            for line in text.splitlines():
                if BAD_LINE.search(line):
                    self.fail(f"run {name}: the error log says: {line}")
        return done.stdout, text

    def fresh(self, name):
        """The path of a save file that is not there."""
        path = self.path(name)
        for leftover in (path, path + ".new", path + ".project64", path + ".project64-2"):
            if os.path.exists(leftover):
                os.remove(leftover)
        return path


def read(path):
    with open(path, "rb") as f:
        return f.read()


def write(path, data):
    with open(path, "wb") as f:
        f.write(data)


def header_pages(chip):
    """The pages of chip that are the game's header page in the N64's order."""
    pages = []
    for page in range(len(chip) // PAGE_BYTES):
        bytes_ = chip[page * PAGE_BYTES:(page + 1) * PAGE_BYTES]
        number = int.from_bytes(bytes_[0x02:0x04], "big")
        magic = int.from_bytes(bytes_[0x18:0x1C], "big")
        if number == HEADER_NUMBER and magic == HEADER_MAGIC:
            pages.append(page)
    return pages


def turn_words(data):
    """The N64's order to Project64's, or back: each 32-bit word's 4 bytes the other way round."""
    turned = bytearray(data)
    for i in range(0, len(turned), 4):
        turned[i:i + 4] = turned[i:i + 4][::-1]
    return bytes(turned)


def without_erased_end(chip):
    """chip up to its last page that is not erased, as Project64 writes its file."""
    end = len(chip)
    while end > 0 and chip[end - PAGE_BYTES:end] == ERASED_PAGE:
        end -= PAGE_BYTES
    return chip[:end]


def wrestlers(hand_over):
    """The lines of the hand-over log that tell the first match's wrestlers, without their N64 address."""
    found = {}
    for line in hand_over.splitlines():
        for name in WRESTLER_LINES:
            if name in line:
                found[name] = line.split(": ", 1)[-1]
    if "wrestler ids" in found:
        found["wrestler ids"] = " ".join(found["wrestler ids"].split()[:SIDES])
    return found


def check_missing(runs, with_option):
    path = runs.fresh("missing.flash")
    out, _ = runs.run("missing", NEW_SAVE_FRAMES, ["--save-file", path] if with_option else [])
    if not os.path.exists(path):
        runs.fail("the run made no save file")
        return
    chip = read(path)
    if "is not there yet" not in out:
        runs.fail("the run did not say that the save file was not there")
    if len(chip) != FLASH_BYTES:
        runs.fail(f"the save file has {len(chip)} bytes, where the flash has {FLASH_BYTES}")
    pages = header_pages(chip)
    if not pages:
        runs.fail("the save file has no header page in the N64's order")
    if os.path.exists(path + ".new"):
        runs.fail("the write left its .new file behind")
    if not runs.failures:
        print(f"ok: the new save is in the file, header pages {', '.join(hex(p) for p in pages)} in the N64's order")


def check_damaged(runs, size):
    path = runs.fresh("damaged.flash")
    junk = bytes((i * 7 + 3) & 0xFF for i in range(size))
    write(path, junk)
    out, log = runs.run("damaged", NEW_SAVE_FRAMES, ["--save-file", path])
    said = f"is {DAMAGED_BYTES} bytes"
    if said not in out:
        runs.fail(f"the run did not say on stderr that the file {said}")
    if not any(line.startswith("frame") and "save:" in line and said in line for line in log.splitlines()):
        runs.fail(f"the error log does not say that the file {said}")
    if read(path) != junk:
        runs.fail("the damaged file was written over")
    if os.path.exists(path + ".new"):
        runs.fail("a write of the damaged file was started")
    if not runs.failures:
        print("ok: the damaged file was refused, said so, and left as it was")


def make_wrestler_save(runs, name):
    """The first run of round-trip: a wrestler made and saved, then a match with it. Returns the save file and the
    match's wrestlers."""
    path = runs.fresh(f"{name}.flash")
    hand_over = runs.path(f"{name}_create_hand_over.txt")
    runs.run(f"{name}_create", CREATE_FRAMES, ["--save-file", path, "--pad-script",
                                               os.path.join(HERE, "create_wrestler.pads"), "--hand-over", hand_over])
    made = wrestlers(open(hand_over).read()) if os.path.exists(hand_over) else {}
    if len(made) != len(WRESTLER_LINES):
        runs.fail("the first run's match did not start")
    if not os.path.exists(path):
        runs.fail("the first run made no save file")
    return path, made


def check_wrestler_read_back(runs, name, path, made):
    """The second run of round-trip: the made wrestler on both sides of the match, read from the save in path."""
    hand_over = runs.path(f"{name}_hand_over.txt")
    if os.path.exists(hand_over):
        os.remove(hand_over)
    out, _ = runs.run(name, MATCH_FRAMES, ["--save-file", path, "--pad-script",
                                          os.path.join(HERE, "created_wrestler_match.pads"), "--hand-over", hand_over])
    played = wrestlers(open(hand_over).read()) if os.path.exists(hand_over) else {}
    if not played:
        runs.fail(f"run {name}: the match did not start")
        return out
    for line in WRESTLER_LINES:
        if played.get(line) != made.get(line):
            runs.fail(f"run {name}: the match's {line} are {played.get(line)}, the made wrestler's {made.get(line)}")
    return out


def check_round_trip(runs, fresh_second):
    path, made = make_wrestler_save(runs, "round_trip")
    if fresh_second:
        path = runs.fresh("round_trip_fresh.flash")
    out = check_wrestler_read_back(runs, "round_trip_again", path, made)
    if not fresh_second and "save: read" not in out:
        runs.fail("the second run did not say that it read the save file")
    if not runs.failures:
        print(f"ok: the second run read the save and played the made wrestler ({made['wrestler ids']})")


def check_project64(runs, turned):
    path, made = make_wrestler_save(runs, "project64")
    if runs.failures:
        return
    chip = read(path)
    files = [("project64_short.fla", without_erased_end(chip))]
    if turned:
        files.append(("project64_whole.fla", chip))
    for name, data in files:
        fla = runs.fresh(name)
        given = turn_words(data) if turned else data
        write(fla, given)
        failures_before = len(runs.failures)
        out = check_wrestler_read_back(runs, name.replace(".", "_"), fla, made)
        if "a Project64 save" not in out:
            runs.fail(f"{name}: the run did not say that it read a Project64 save")
        if not os.path.exists(fla + ".project64") or read(fla + ".project64") != given:
            runs.fail(f"{name}: no copy of the Project64 file as it was ({name}.project64)")
        now = read(fla)
        if len(now) != FLASH_BYTES or not header_pages(now):
            runs.fail(f"{name}: the file is not the whole chip in the N64's order after it was read in")
        if os.path.exists(fla + ".project64-2"):
            runs.fail(f"{name}: a second copy {name}.project64-2 was kept")
        if len(runs.failures) == failures_before:
            print(f"ok: {name} ({len(given)} bytes) was read in, kept as {name}.project64, and had the made wrestler")


def check_atomic(runs, planted):
    path = runs.fresh("atomic.flash")
    runs.run("atomic_new_save", NEW_SAVE_FRAMES, ["--save-file", path])
    if not os.path.exists(path):
        runs.fail("the first run made no save file")
        return
    old = read(path)
    options = ["--save-file", path, "--pad-script", os.path.join(HERE, "save_options.pads")]
    runs.run("atomic_options", OPTIONS_FRAMES, options + (["--fault", "save-write"] if planted else []),
             planted_stop=planted)
    if read(path) != old:
        runs.fail("the save file changed")
    if planted:
        cut = read(path + ".new") if os.path.exists(path + ".new") else b""
        if len(cut) != FLASH_BYTES // 2:
            runs.fail(f"the cut-off write is not in {path}.new ({len(cut)} bytes there)")
        out, _ = runs.run("atomic_after", NEW_SAVE_FRAMES, ["--save-file", path])
        if "save: read" not in out:
            runs.fail("the run after the stop did not read the old file")
    if not runs.failures:
        print("ok: the write stopped half way left the old file whole, and the next run read it")


KINDS = {
    "missing": (lambda runs: check_missing(runs, True), False),
    "missing-no-option": (lambda runs: check_missing(runs, False), True),
    "damaged": (lambda runs: check_damaged(runs, DAMAGED_BYTES), False),
    "damaged-whole-size": (lambda runs: check_damaged(runs, FLASH_BYTES), True),
    "round-trip": (lambda runs: check_round_trip(runs, False), False),
    "round-trip-fresh": (lambda runs: check_round_trip(runs, True), True),
    "project64": (lambda runs: check_project64(runs, True), False),
    "project64-unturned": (lambda runs: check_project64(runs, False), True),
    "atomic": (lambda runs: check_atomic(runs, True), False),
    "atomic-no-fault": (lambda runs: check_atomic(runs, False), True),
}


def main():
    if len(sys.argv) < 4 or sys.argv[1] not in KINDS:
        sys.exit(__doc__)
    kind, folder, program = sys.argv[1], sys.argv[2], sys.argv[3:]
    check, control = KINDS[kind]
    folder = os.path.join(folder, kind)
    os.makedirs(folder, exist_ok=True)
    runs = Runs(folder, program)
    try:
        check(runs)
    except Skip:
        sys.exit(EXIT_SKIP)
    if control:
        found = bool(runs.failures)
        print(f"{'ok' if found else 'FAIL'}: the control {kind}: the check "
              f"{'fails, as it must' if found else 'did not fail'}")
        sys.exit(0 if found else 1)
    sys.exit(1 if runs.failures else 0)


if __name__ == "__main__":
    main()
