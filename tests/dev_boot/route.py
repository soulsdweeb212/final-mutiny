#!/usr/bin/env python3
"""Runs the developer boot without a window and checks the order of the overlays that the game loads, as the original
game loads them in Project64 (the decompilation's step 16 notes, pj64cap/ROUTES.md).

Usage: python3 tests/dev_boot/route.py ROUTE FOLDER PROGRAM --dev-boot FRAMES [OPTION ...]

ROUTE:
  idle          no button is pressed: after the title, overlay 3 (the menus) loads, and when the title's wait runs out
                the attract demo, a match (overlay 4, loop bits 0x1).
  route1        the presses of tests/dev_boot/route1.pads (Exhibition, Single Match, 1P vs CPU, The Rock against The
                Rock): overlay 3, then overlays 1 and 2 for the versus screen (loop bits 0x12), then the match (overlay
                4, loop bits 0x18).
  route1-no-a   the control of route1: the same presses without the first A, on the Rumble Pak notice. The menus then
                lag one press behind, and the game must not reach the match the way route1 does: the check must fail.
  route1-other  the control of the count of resources: route1's presses and a press right on Superstar Select for each
                side, so the match is Triple H against Steve Austin, with the same overlays at the same frames: the
                check must find the other resources.
  route2        the presses of tests/dev_boot/route2.pads (R, R to Commissioner, A on Smackdown Mall): overlay 3, then
                overlay 5, the Smackdown Mall (loop bits 0x40), and its menu.
  route2-no-r   the control of route2: the same presses without the first R, so the A falls on Single Play's first
                entry and overlay 5 does not load: the check must fail.
  route3        the presses of tests/dev_boot/route3.pads: route2, then A on Superstar Options, down to Clone a
                Superstar and A: overlay 5's wrestler screen, with no other overlay load.
  route3-other  the control of route3: the same presses without the press down, so the A falls on Edit a Superstar:
                the check must find the other resources.
FOLDER gets the error log, the resource log and, for a control, the changed pad script. PROGRAM and its options are
the boot's command line; this script adds --pad-script, --error-log and --res-log.

Each load is checked with its frame: overlay 3 must load at frame 4167 (the original's 3497 + 670), and every later
load the same number of frames after it as in the original; on routes 2 and 3 no other load may follow overlay 5's.
From overlay 3's frame to overlay 4's (on routes 2 and 3, to a frame of the last screen) the game must load as many
resources as the original does (another wrestler, arena or number of players loads others, at the same frames). The
error log must say that the run ended, and hold no crash, stand-in or port_fatal line.
Exit code: 0 passed, 1 failed, 77 skipped (no ROM).
"""
import os
import re
import subprocess
import sys

EXIT_SKIP = 77
HERE = os.path.dirname(os.path.abspath(__file__))
MENUS_FRAME = 4167  # the developer boot's frame of overlay 3's load; the original's is 3497
# (overlay, loop bits, frames after overlay 3's load) in the original's order, from ROUTES.md
ROUTES = {
    "idle": [(3, 0x0, 0), (4, 0x1, 4412 - 3497)],
    "route1": [(3, 0x0, 0), (1, 0x12, 4374 - 3497), (2, 0x12, 4374 - 3497), (4, 0x18, 4520 - 3497)],
    "route2": [(3, 0x0, 0), (5, 0x40, 3982 - 3497)],
    "route3": [(3, 0x0, 0), (5, 0x40, 3982 - 3497)],
}
# Where the count of resources ends, in frames after overlay 3's load: at the last load (the match) unless named here.
# Routes 2 and 3 end on a screen of overlay 5: the original's frames 4600 (n64/caw_try3) and 4840 (n64/caw_try5).
COUNT_END = {"route2": 4600 - 3497, "route3": 4840 - 3497}
# The resources that the original loads from the frame of overlay 3's load up to the frame of overlay 4's, that frame not
# counted (the decompilation's step 16 notes: pj64cap/n64/title_idle/log.txt and menu_try4/log.txt). The developer boot
# loads the same ones in the same order (checked 2026-12-22); on route 1 with two other wrestlers it loads 3277. Routes 2
# and 3: n64/caw_try3 and caw_try5/log.txt (the same ones in the same order on route 2, checked 2026-12-23).
RESOURCES = {"idle": 955, "route1": 2950, "route2": 2869, "route3": 3075}
LOAD = re.compile(r"^dev-boot: frame (\d+): overlay (\d) loaded \(seed [0-9A-F]+, loop bits 0x([0-9A-F]+)\)$", re.M)


CONTROLS = {"route1-no-a": "route1", "route1-other": "route1", "route2-no-r": "route2", "route3-other": "route3"}
# route1-other's presses: right on the d-pad between the A that leaves the rules and the A that picks 1P's wrestler, and
# between that A and the one that picks the CPU's
OTHER_WRESTLERS = ["4820 DRIGHT 5", "4900 DRIGHT 5"]


def without_first(lines, button):
    first = next(i for i, line in enumerate(lines) if line.split()[1:2] == [button])
    return lines[:first] + lines[first + 1:]


def pad_script(route, folder):
    path = os.path.join(HERE, CONTROLS.get(route, route) + ".pads")
    if route not in CONTROLS:
        return path
    lines = open(path, encoding="utf-8").read().splitlines()
    if route == "route1-no-a":
        lines = without_first(lines, "A")
    elif route == "route2-no-r":
        lines = without_first(lines, "R")
    elif route == "route3-other":
        lines = without_first(lines, "DDOWN")
    else:
        presses = [line for line in lines if line and not line.startswith("#")]
        lines = sorted(presses + OTHER_WRESTLERS, key=lambda line: int(line.split()[0]))
    changed = os.path.join(folder, route.replace("-", "_") + ".pads")
    with open(changed, "w", encoding="utf-8") as out:
        out.write("\n".join(lines) + "\n")
    return changed


def resources_between(res_log, first, last):
    """How many resources the resource log has from frame first up to frame last, last not counted."""
    count = 0
    for line in res_log.splitlines():
        match = re.match(r"frame (\d+): resource ", line)
        if match and first <= int(match.group(1)) < last:
            count += 1
    return count


def check(route, output, log, res_log):
    """The failures of the run, as lines."""
    failures = []
    name = CONTROLS.get(route, route)
    expected = ROUTES[name]
    loads = [(int(f), int(n), int(bits, 16)) for f, n, bits in LOAD.findall(output) if int(n) != 1 or int(f) != 0]
    loads = [load for load in loads if load[1] != 2 or load[0] != 0]  # the boot's own loads of overlays 1 and 2
    got = [(n, bits, frame - MENUS_FRAME) for frame, n, bits in loads]
    # Routes 2 and 3 stay in overlay 5 to the end of the run, as the original does: no load may follow.
    only_these = name in COUNT_END
    if got[:len(expected)] != expected or (only_these and len(got) != len(expected)):
        failures.append(f"the loads after the title were {got}, expected {expected} (overlay, loop bits, frames after "
                        f"overlay 3's load at {MENUS_FRAME})")
    else:
        # The resource log counts frames from 1 (the frame the game is making), the boot's lines from 0.
        end_frame = MENUS_FRAME + COUNT_END.get(name, expected[-1][2])
        loaded = resources_between(res_log, MENUS_FRAME + 1, end_frame + 1)
        if loaded != RESOURCES[name]:
            failures.append(f"from overlay 3's load to frame {end_frame} the game loaded {loaded} resources, the "
                            f"original {RESOURCES[name]}: it took another way through the menus")
    for line in log.splitlines():
        if re.search(r"crashed|stand-in|port_fatal|sanitizer|dev-boot failed", line):
            failures.append(f"the error log says: {line}")
    if "the run ends" not in log:
        failures.append("the error log does not say that the run ended")
    return failures


def main():
    if len(sys.argv) < 5 or sys.argv[1] not in (*ROUTES, *CONTROLS):
        sys.exit(__doc__)
    route, folder, program = sys.argv[1], sys.argv[2], sys.argv[3:]
    os.makedirs(folder, exist_ok=True)
    log_path = os.path.join(folder, f"{route}_errors.log")
    res_path = os.path.join(folder, f"{route}_resources.log")
    command = [*program, "--error-log", log_path, "--res-log", res_path]
    if route != "idle":
        command += ["--pad-script", pad_script(route, folder)]
    done = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace")
    sys.stdout.write(done.stdout)
    if done.returncode == EXIT_SKIP:
        sys.exit(EXIT_SKIP)
    log = open(log_path, encoding="utf-8", errors="replace").read() if os.path.exists(log_path) else ""
    res_log = open(res_path, encoding="utf-8", errors="replace").read() if os.path.exists(res_path) else ""
    failures = check(route, done.stdout, log, res_log)
    if done.returncode != 0:
        failures.append(f"the boot ended with exit code {done.returncode}")
    if route in ("route1-no-a", "route2-no-r"):
        ok = done.returncode == 0 and any("the loads after the title" in f for f in failures)
        print(f"{'ok' if ok else 'FAIL'}: without that press the check finds that the route does not go on as "
              f"{CONTROLS[route]} does ({'; '.join(failures) or 'it found nothing'})")
        sys.exit(0 if ok else 1)
    if route in ("route1-other", "route3-other"):
        ok = done.returncode == 0 and len(failures) == 1 and "resources" in failures[0]
        print(f"{'ok' if ok else 'FAIL'}: on another screen the check finds the other resources "
              f"({'; '.join(failures) or 'it found nothing'})")
        sys.exit(0 if ok else 1)
    for failure in failures:
        print(f"FAIL: {failure}")
    if not failures:
        print(f"ok: {route}: the overlays loaded in the original's order, each at its frame, with the original's "
              f"{RESOURCES[route]} resources after overlay 3's load")
    sys.exit(1 if failures else 0)


if __name__ == "__main__":
    main()
