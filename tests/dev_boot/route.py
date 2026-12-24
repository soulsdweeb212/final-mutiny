#!/usr/bin/env python3
"""Runs the developer boot without a window and checks the order of the overlays that the game loads, as the original
game loads them in Project64 (the decompilation's step 16 notes, pj64cap/ROUTES.md).

Usage: python3 tests/dev_boot/route.py ROUTE FOLDER PROGRAM --dev-boot FRAMES [OPTION ...]

ROUTE:
  idle          no button is pressed: after the title, overlay 3 (the menus) loads, and when the title's wait runs out
                the attract demo, a match (overlay 4, loop bits 0x1).
  demo          idle, checked against the original's recording n64/run5_demo for 595 frames into the attract demo's
                match: besides what every route is checked for (below), the seeds of the logos and the intro as far as
                they are comparable, and what the menus hand over to the match (DEMO).
  demo-idle-randoms  the control of the seeds: demo with the random number of each frame, so the seeds differ from
                the recording's: the check must fail.
  route1        the presses of tests/dev_boot/route1.pads (Exhibition, Single Match, 1P vs CPU, The Rock against The
                Rock): overlay 3, then overlays 1 and 2 for the versus screen (loop bits 0x12), then the match (overlay
                4, loop bits 0x18).
  route1-no-a   the control of route1: the same presses without the first A, on the Rumble Pak notice. The menus then
                lag one press behind, and the game must not reach the match the way route1 does: the check must fail.
  route1-other  the control of the resources: route1's presses and a press right on Superstar Select for each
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
  championship  the presses of tests/dev_boot/championship.pads (R to Single Play, Championship, World Heavyweight,
                The Rock): overlay 3, the chapter's story (overlays 1 and 2, loop bits 0x22), the rules (overlay 3,
                loop bits 0x2), the versus screen (overlays 1 and 2, loop bits 0x12) and the match (overlay 4).
  championship-no-r  the control of championship: without the R the A falls on Exhibition: the check must fail.
  survival      the presses of tests/dev_boot/survival.pads (R to Single Play, down to Survival, the arena, the
                rules, The Rock): overlay 3, the arena's introduction (overlays 1 and 2, loop bits 0x12), the match.
  survival-no-down  the control of survival: without the press down the A falls on Championship: the check must fail.
  round-trip    the presses of tests/dev_boot/round_trip.pads: route 1 into the match, then the pause menu's Quit
                Match and Yes: the decision (a draw), the menus again (overlays 1 and 2, loop bits 0x18, and overlay
                3), Exhibition and route 1's presses again into a second match (overlays 1 and 2, then overlay 4).
  round-trip-no-yes  the control of round-trip: without the press up the answer stays No, the first match goes on
                and no second one starts: the check must fail.
Multi Play's other match kinds, each with the presses of tests/dev_boot/NAME.pads (from the main menu's "Multi Play",
as route1; The Rock for every wrestler, RAW is WAR, the default rules): overlay 3, after the versus screen overlays 1
and 2 for the arena's opening view (loop bits 0x12), then the match (overlay 4, loop bits 0x18).
  tag           Exhibition, Tag Match (down once on the match kinds), 1P & CPU vs CPU & CPU.
  handicap      Exhibition, Handicap Match (down three times), 1P & CPU vs CPU.
  triple_threat Exhibition, Triple Threat Match (down twice), 1P vs CPU vs CPU.
  cage          Exhibition, Cage Match (down four times), 1P vs CPU.
  ladder        the main menu's Ladder Match (down five times), Single Match, 1P vs CPU.
  ironman       the main menu's Ironman Match (down six times), Single Match, 1P vs CPU.
  guest_referee the main menu's Guest Referee (down four times), Single Match, REF CPU vs CPU.
  royal_rumble  the main menu's Royal Rumble (down once), Random, 4 superstars, 1P vs CPU vs CPU vs CPU.
  king_of_the_ring
                the main menu's King of the Ring (down three times), Single Match, 16 superstars, Watch on the
                bracket's first match.
  pay_per_view  the main menu's Pay Per View (down twice): the event's name, the arena and the place filled in (a
                "?" typed on the keyboard for the names), one match, Single Match, 1P vs 2P, then Match on the card:
                overlays 1 and 2 for the show's opening (loop bits 0x22), overlay 3 again, overlays 1 and 2 for the
                entrances (loop bits 0x12), the match. The test captures display lists in the entrances, where each
                name plate calls overlay 2's list D_80125150.
  NAME-no-down  the control of each of them: the same presses without the first press down, so the menus open another
                match kind (or entry): the check must find the other loads or resources.
FOLDER gets the error log, the resource log, the seed log, for a control the changed pad script, and for demo the
hand-over log. PROGRAM and its options are the boot's command line; this script adds --pad-script, --error-log,
--res-log, --seed-log, --seed-at-menus, --no-idle-randoms (not for demo-idle-randoms) and for demo --hand-over.

Each route is compared with Project64's recording of the original game along the same presses (RECORDED). The run is
made as the recording was: without the random number of each frame (--no-idle-randoms), and from the recording's seed
at overlay 3's load (--seed-at-menus), because the logos and the intro take other times in Project64, which is no
reference for times, so the numbers drawn before the menus differ. From overlay 3's load on both take the same frames.
Checked:
- each overlay load with its frame: overlay 3 must load at frame 4167 (the original's 3497 + 670), and every later load
  the same number of frames after it as in the original; on routes 2, 3 and demo no other load may follow;
- the game's random seed at every frame from overlay 3's load to the end of the recording, which goes on into the
  match (the menus, the versus screens and the match draw random numbers, so another course shows in the seed);
- the ids of the resources that the game loads from overlay 3's load to the end of the recording, in the original's
  order (another wrestler, arena or number of players loads others);
- the error log: it must say that the run ended, and hold no crash, stand-in or port_fatal line.
Exit code: 0 passed, 1 failed, 77 skipped (no ROM).
"""
import os
import re
import subprocess
import sys
import zlib

EXIT_SKIP = 77
HERE = os.path.dirname(os.path.abspath(__file__))
MENUS_FRAME = 4167  # the developer boot's frame of overlay 3's load; the original's is 3497
OFFSET = MENUS_FRAME - 3497  # the developer boot's frame of an original frame, from overlay 3's load on
# (overlay, loop bits, frames after overlay 3's load) in the original's order, from ROUTES.md
ROUTES = {
    "idle": [(3, 0x0, 0), (4, 0x1, 4412 - 3497)],
    "demo": [(3, 0x0, 0), (4, 0x1, 4412 - 3497)],
    "route1": [(3, 0x0, 0), (1, 0x12, 4374 - 3497), (2, 0x12, 4374 - 3497), (4, 0x18, 4520 - 3497)],
    "route2": [(3, 0x0, 0), (5, 0x40, 3982 - 3497)],
    "route3": [(3, 0x0, 0), (5, 0x40, 3982 - 3497)],
    # pj64cap/n64/e_R2_champ1, e_R2_surv1 and e_R2_trip1
    "championship": [(3, 0x0, 0), (1, 0x22, 4137 - 3497), (2, 0x22, 4137 - 3497), (3, 0x2, 4465 - 3497),
                     (1, 0x12, 4634 - 3497), (2, 0x12, 4634 - 3497), (4, 0x18, 4780 - 3497)],
    "survival": [(3, 0x0, 0), (1, 0x12, 4214 - 3497), (2, 0x12, 4214 - 3497), (4, 0x18, 4520 - 3497)],
    "round-trip": [(3, 0x0, 0), (1, 0x12, 4374 - 3497), (2, 0x12, 4374 - 3497), (4, 0x18, 4520 - 3497),
                   (1, 0x18, 5093 - 3497), (2, 0x18, 5093 - 3497), (3, 0x0, 5093 - 3497),
                   (1, 0x12, 5774 - 3497), (2, 0x12, 5774 - 3497), (4, 0x18, 5920 - 3497)],
    # Multi Play's match kinds: n64/r1_NAME (the decompilation's step 16 notes, pj64cap/ROUTES.md)
    "tag": [(3, 0x0, 0), (1, 0x12, 4574 - 3497), (2, 0x12, 4574 - 3497), (4, 0x18, 4880 - 3497)],
    "handicap": [(3, 0x0, 0), (1, 0x12, 4494 - 3497), (2, 0x12, 4494 - 3497), (4, 0x18, 4720 - 3497)],
    "triple_threat": [(3, 0x0, 0), (1, 0x12, 4494 - 3497), (2, 0x12, 4494 - 3497), (4, 0x18, 4720 - 3497)],
    "cage": [(3, 0x0, 0), (1, 0x12, 4414 - 3497), (2, 0x12, 4414 - 3497), (4, 0x18, 4560 - 3497)],
    "ladder": [(3, 0x0, 0), (1, 0x12, 4514 - 3497), (2, 0x12, 4514 - 3497), (4, 0x18, 4660 - 3497)],
    "ironman": [(3, 0x0, 0), (1, 0x12, 4514 - 3497), (2, 0x12, 4514 - 3497), (4, 0x18, 4660 - 3497)],
    "guest_referee": [(3, 0x0, 0), (1, 0x12, 4594 - 3497), (2, 0x12, 4594 - 3497), (4, 0x18, 4820 - 3497)],
    "royal_rumble": [(3, 0x0, 0), (1, 0x12, 4754 - 3497), (2, 0x12, 4754 - 3497), (4, 0x18, 5060 - 3497)],
    "king_of_the_ring": [(3, 0x0, 0), (1, 0x12, 5794 - 3497), (2, 0x12, 5794 - 3497), (4, 0x18, 5940 - 3497)],
    "pay_per_view": [(3, 0x0, 0), (1, 0x22, 5294 - 3497), (2, 0x22, 5294 - 3497), (3, 0x0, 5374 - 3497),
                     (1, 0x12, 5694 - 3497), (2, 0x12, 5694 - 3497), (4, 0x18, 6694 - 3497)],
}
# Routes 2 and 3 stay in overlay 5 to the end of the run, and the demo in its match, as the original does: no load may
# follow.
EXACT_LOADS = {"route2", "route3", "demo"}
# Project64's recording of each route along the same presses (the decompilation's step 16 notes: pj64cap/n64/RUN, made
# by nm_bootcap.js; demo: n64/run5_demo, made by nm_boot.js; both leave out the idle thread's random number): the
# recording's last frame, the CRC-32 of the seed at every frame from 3498 to it (one "%08X\n" line each), the number of
# resources loaded from overlay 3's load at frame 3497 to it, and the CRC-32 of their ids in order (one "%04X\n" line
# each). Worked out from the recordings by the notes' step16/e/final/route_tables.py, which also compares a run's logs
# with a recording frame by frame and says where they part. Every recording reaches overlay 3 with the seed
# RECORDING_SEED. The developer boot loads the same resources in the same order, but the music's (0x2C1 to 0x2D7) 1 to
# 15 frames earlier: the stand-in of libmus (src/game_sdk.c) ends a song the moment it is stopped instead of fading it
# out. On pay_per_view, back in overlay 3 after the show's opening, the menus' next song (0x2D3 to 0x2D6) comes 31
# frames earlier and ahead of other resources, so there the ids are compared sorted (SORTED_IDS).
RECORDED = {
    "idle": (4606, 0x0E895990, 2473, 0xEB066A21),  # n64/title_idle
    "demo": (5007, 0x8C36B692, 2473, 0xEB066A21),  # n64/run5_demo
    "route1": (4786, 0xB452542F, 4373, 0xBBC57F4C),  # n64/menu_try4
    "route2": (4606, 0xDEE8AAEB, 2869, 0x674BC08B),  # n64/caw_try3
    "route3": (4846, 0x74336E8D, 3075, 0xBCEA6EF1),  # n64/caw_try5
    "championship": (5106, 0xCED6E2FE, 6576, 0x2D793E87),  # n64/e_R2_champ1
    "survival": (5106, 0x96C1843D, 3956, 0x19D73BFB),  # n64/e_R2_surv1
    "round-trip": (6106, 0x1762F8DC, 9954, 0x7BDDE865),  # n64/e_R2_trip1
    "tag": (5206, 0x6E06BA45, 4874, 0x05764A12),  # n64/r1_tag1
    "handicap": (5146, 0xC28CABEC, 4603, 0xD803597A),  # n64/r1_hc1
    "triple_threat": (5106, 0xF08B5D10, 4602, 0x097B962B),  # n64/r1_tt1
    "cage": (5006, 0xDCF25E1C, 4342, 0x94A55631),  # n64/r1_cage1
    "ladder": (5106, 0xD1014646, 4359, 0x3AB42145),  # n64/r1_ladder1
    "ironman": (5106, 0x44BAFB71, 4372, 0xB2FADC3E),  # n64/r1_iron1
    "guest_referee": (5106, 0x2D7D517D, 4602, 0xC6472BBC),  # n64/r1_gref1
    "royal_rumble": (5606, 0xD648245F, 4876, 0x1B884543),  # n64/r1_rumble1
    "king_of_the_ring": (6006, 0x25F8010F, 6486, 0xBAC307B0),  # n64/r1_kotr1
    "pay_per_view": (6726, 0x847B7F3F, 7037, 0x5D94A3DB),  # n64/r1_ppv2
}
SORTED_IDS = {"pay_per_view"}
RECORDING_SEED = 0x24EAEBE7
LOAD = re.compile(r"^dev-boot: frame (\d+): overlay (\d) loaded \(seed [0-9A-F]+, loop bits 0x([0-9A-F]+)\)$", re.M)


CONTROLS = {"route1-no-a": "route1", "route1-other": "route1", "route2-no-r": "route2", "route3-other": "route3",
            "championship-no-r": "championship", "survival-no-down": "survival", "round-trip-no-yes": "round-trip",
            "demo-idle-randoms": "demo"}
# Multi Play's match kinds: each one's control leaves out its first press down
MULTI_PLAY = ["tag", "handicap", "triple_threat", "cage", "ladder", "ironman", "guest_referee", "royal_rumble",
              "king_of_the_ring", "pay_per_view"]
CONTROLS.update({name + "-no-down": name for name in MULTI_PLAY})
# The press that each control leaves out (route1-other adds presses instead)
DROPPED = {"route1-no-a": "A", "route2-no-r": "R", "route3-other": "DDOWN", "championship-no-r": "R",
           "survival-no-down": "DDOWN", "round-trip-no-yes": "DUP"}
DROPPED.update({name + "-no-down": "DDOWN" for name in MULTI_PLAY})
# The controls whose route must then load other overlays or at other frames; Multi Play's must load other overlays,
# at other frames or other resources (another match kind may load at the same frames); the others must load other
# resources
LOAD_CONTROLS = {"route1-no-a", "route2-no-r", "championship-no-r", "survival-no-down", "round-trip-no-yes"}
LOAD_OR_RESOURCE_CONTROLS = {name + "-no-down" for name in MULTI_PLAY}
# route1-other's presses: right on the d-pad between the A that leaves the rules and the A that picks 1P's wrestler, and
# between that A and the one that picks the CPU's
OTHER_WRESTLERS = ["4820 DRIGHT 5", "4900 DRIGHT 5"]

# The attract demo of the original game, Project64's recording n64/run5_demo (nm_boot.js, the idle thread's random
# number left out: /mnt/c/n64/out/nm_boot/run5_demo on the developer's machine). It ends at its frame 5007, 595 frames
# into the match, so the run goes to 5007 + 670. In the recording the frame of a seed is the frame handed over, as in
# the seed log. RECORDED compares the seeds and the resources from overlay 3's load on; DEMO adds the seeds before it
# and some single seeds, which say more than a CRC when they differ.
# Before the menus the logos and the intro run ahead in Project64, more and more (the first random number 37 frames
# before the PC's, the title's "No Mercy" 108 frames), so their seeds are compared only as a row of values, as long as
# the numbers drawn do not depend on it: up to the original's frame 973, where the "No Mercy" text starts drawing its
# own (func_80112308_ovl2) while the scrolling names' still go on. The menus then start from the recording's seed.
DEMO = {
    # the first values the seed takes from the boot on, each value once, one "%08X\n" line each: their count and CRC-32
    "intro_seeds": 438,
    "intro_crc": 0x768BD652,
    # some of the seeds after overlay 3's load
    "seeds": {3498: 0x24EAEBE7, 4412: 0x3C4F6F6F, 4413: 0x359E6CE5, 4600: 0x2657707D, 4800: 0x2E9079F8,
              5007: 0x319E4461},
}
# What the menus hand over to the attract demo's match (n64/run5_demo/match_1.txt), the lines of the hand-over log by
# their address. Left out: the two match records' first bytes (made from the ROM), the roster tables and the save
# buffer (pointers on the PC, "?"), the heap cursor (a PC address) and D_80052E70 (the port's own variable, "?").
DEMO_HAND_OVER = {
    "800A10B0": "00000001", "80097FD8": "01", "80097EC0": "031020CF",
    "80097FB8": " ".join(["64 32 32 32 32 32 00 00"] * 4), "800A9950": "00000840",
    "800A4038": "1284 1283 1030 1031", "800A8958": "0 0 0 0", "800A6028": "0 0 0 0", "800A8440": "0",
    "8009ED10": "1 1 1 1", "800A10F0": "02 04", "800BD5A0": "04", "8009FE6C": "00", "800A9462": "00",
    "800A9468": "01 00 00 00 00 00 01 00", "800BD929": "00", "800AA078": "0 0", "800AA084": "0",
    "8009ED24": "00 00 00 00", "800A8760": " ".join(["00 01 05 03 02 04 07 06 0A"] * 4), "800A10EC": "0",
    "800BD4D0": "0504 0503 0406 0407 FFFF FFFF FFFF FFFF", "800A9358": "00 00 00 00 FF FF FF FF",
    "80053780": "3C4F6F6F", "800A945C": "12", "800484EC": "00000000 0000FFFF", "80047EB0": "0 1",
    "800457AC": "0",
}


def without_first(lines, button):
    first = next(i for i, line in enumerate(lines) if line.split()[1:2] == [button])
    return lines[:first] + lines[first + 1:]


def pad_script(route, folder):
    path = os.path.join(HERE, CONTROLS.get(route, route).replace("-", "_") + ".pads")
    if route not in CONTROLS:
        return path
    lines = open(path, encoding="utf-8").read().splitlines()
    if route in DROPPED:
        lines = without_first(lines, DROPPED[route])
    else:
        presses = [line for line in lines if line and not line.startswith("#")]
        lines = sorted(presses + OTHER_WRESTLERS, key=lambda line: int(line.split()[0]))
    changed = os.path.join(folder, route.replace("-", "_") + ".pads")
    with open(changed, "w", encoding="utf-8") as out:
        out.write("\n".join(lines) + "\n")
    return changed


def resource_ids_between(res_log, first, last):
    """The ids of the resources that the resource log has from frame first up to frame last, last not counted."""
    ids = []
    for line in res_log.splitlines():
        match = re.match(r"frame (\d+): resource 0x([0-9A-F]+)$", line)
        if match and first <= int(match.group(1)) < last:
            ids.append(int(match.group(2), 16))
    return ids


def check_demo(seed_log, hand_over):
    """The attract demo's differences from the original's recording (DEMO) before the menus and in single seeds and
    what the menus hand over to the match, as lines."""
    failures = []
    row = []
    for value in re.findall(r"^frame \d+ seed ([0-9A-F]{8})$", seed_log, re.M):
        if not row or row[-1] != value:
            row.append(value)
    row = row[:DEMO["intro_seeds"]]
    if zlib.crc32("".join(f"{v}\n" for v in row).encode()) != DEMO["intro_crc"]:
        failures.append(f"the first {DEMO['intro_seeds']} values of the seed before the menus are not the original's")
    seeds = {int(f): int(v, 16) for f, v in re.findall(r"^frame (\d+) seed ([0-9A-F]{8})$", seed_log, re.M)}
    for frame, seed in DEMO["seeds"].items():
        got = seeds.get(frame + OFFSET)
        if got != seed:
            failures.append(f"the seed at frame {frame + OFFSET} (the original's {frame}) is "
                            f"{'none' if got is None else f'{got:08X}'}, the original's {seed:08X}")
    lines = {line[:8]: line.split(":", 1)[1].strip()
             for line in hand_over.splitlines() if re.match(r"[0-9A-F]{8} ", line)}
    for address, values in DEMO_HAND_OVER.items():
        if lines.get(address) != values:
            failures.append(f"the match is handed {address}: {lines.get(address)}, the original {values}")
    return failures


def check_recorded(name, seed_log, res_log):
    """The run's differences from the route's recording (RECORDED) from overlay 3's load to the recording's end, as
    lines."""
    failures = []
    last, seeds_crc, count, ids_crc = RECORDED[name]
    seeds = dict(re.findall(r"^frame (\d+) seed ([0-9A-F]{8})$", seed_log, re.M))
    seed_row = [seeds.get(str(frame + OFFSET), "") for frame in range(3498, last + 1)]
    if str(last + OFFSET) not in seeds:
        failures.append(f"the seed log does not reach frame {last + OFFSET}, the end of the recording")
    elif zlib.crc32("".join(f"{seed}\n" for seed in seed_row).encode()) != seeds_crc:
        failures.append(f"the seeds of frames {3498 + OFFSET} to {last + OFFSET} are not the original's: the game took "
                        "another course")
    # The resource log counts frames from 1 (the frame the game is making), the boot's lines from 0.
    ids = resource_ids_between(res_log, MENUS_FRAME + 1, last + OFFSET + 2)
    if name in SORTED_IDS:
        ids.sort()
    if len(ids) != count:
        failures.append(f"from frame {MENUS_FRAME} to {last + OFFSET} the game loaded {len(ids)} resources, the "
                        f"original {count}: it took another way")
    elif zlib.crc32("".join(f"{i:04X}\n" for i in ids).encode()) != ids_crc:
        failures.append(f"the {count} resources from frame {MENUS_FRAME} to {last + OFFSET} are not the original's "
                        f"ids{'' if name in SORTED_IDS else ' in its order'}")
    return failures


def check(route, output, log):
    """The failures of the run in its overlay loads and its error log, as lines."""
    failures = []
    name = CONTROLS.get(route, route)
    expected = ROUTES[name]
    loads = [(int(f), int(n), int(bits, 16)) for f, n, bits in LOAD.findall(output) if int(n) != 1 or int(f) != 0]
    loads = [load for load in loads if load[1] != 2 or load[0] != 0]  # the boot's own loads of overlays 1 and 2
    got = [(n, bits, frame - MENUS_FRAME) for frame, n, bits in loads]
    only_these = name in EXACT_LOADS
    if got[:len(expected)] != expected or (only_these and len(got) != len(expected)):
        failures.append(f"the loads after the title were {got}, expected {expected} (overlay, loop bits, frames after "
                        f"overlay 3's load at {MENUS_FRAME})")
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
    seed_path = os.path.join(folder, f"{route}_seeds.log")
    hand_path = os.path.join(folder, f"{route}_hand_over.log")
    name = CONTROLS.get(route, route)
    if "--capture" in program:
        os.makedirs(program[program.index("--capture") + 1], exist_ok=True)
    command = [*program, "--error-log", log_path, "--res-log", res_path, "--seed-log", seed_path,
               "--seed-at-menus", f"0x{RECORDING_SEED:08X}"]
    if route != "demo-idle-randoms":
        command += ["--no-idle-randoms"]
    if name == "demo":
        command += ["--hand-over", hand_path]
    elif name != "idle":
        command += ["--pad-script", pad_script(route, folder)]
    done = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace")
    sys.stdout.write(done.stdout)
    if done.returncode == EXIT_SKIP:
        sys.exit(EXIT_SKIP)
    log = open(log_path, encoding="utf-8", errors="replace").read() if os.path.exists(log_path) else ""
    res_log = open(res_path, encoding="utf-8", errors="replace").read() if os.path.exists(res_path) else ""
    seed_log = open(seed_path, encoding="utf-8").read() if os.path.exists(seed_path) else ""
    failures = check(route, done.stdout, log) + check_recorded(name, seed_log, res_log)
    if name == "demo":
        hand_over = open(hand_path, encoding="utf-8").read() if os.path.exists(hand_path) else ""
        failures += check_demo(seed_log, hand_over)
    if done.returncode != 0:
        failures.append(f"the boot ended with exit code {done.returncode}")
    if route == "demo-idle-randoms":
        ok = done.returncode == 0 and any("the seeds of frames" in f for f in failures)
        print(f"{'ok' if ok else 'FAIL'}: with the random number of each frame the check finds that the seeds after "
              f"the menus' load are not the original's ({'; '.join(failures) or 'it found nothing'})")
        sys.exit(0 if ok else 1)
    if route in LOAD_CONTROLS:
        ok = done.returncode == 0 and any("the loads after the title" in f for f in failures)
        print(f"{'ok' if ok else 'FAIL'}: without that press the check finds that the route does not go on as "
              f"{CONTROLS[route]} does ({'; '.join(failures) or 'it found nothing'})")
        sys.exit(0 if ok else 1)
    if route in LOAD_OR_RESOURCE_CONTROLS:
        ok = done.returncode == 0 and any("the loads after the title" in f or "resources" in f for f in failures)
        print(f"{'ok' if ok else 'FAIL'}: without the first press down the check finds that the route does not go on "
              f"as {CONTROLS[route]} does ({'; '.join(failures) or 'it found nothing'})")
        sys.exit(0 if ok else 1)
    if route in CONTROLS:
        ok = (done.returncode == 0 and any("resources" in f for f in failures)
              and not any("the loads after the title" in f for f in failures))
        print(f"{'ok' if ok else 'FAIL'}: on another screen the check finds the other resources "
              f"({'; '.join(failures) or 'it found nothing'})")
        sys.exit(0 if ok else 1)
    for failure in failures:
        print(f"FAIL: {failure}")
    if not failures:
        last, _, count, _ = RECORDED[route]
        print(f"ok: {route}: the overlays loaded in the original's order, each at its frame, and from overlay 3's load "
              f"to frame {last + OFFSET} the seed at every frame and the {count} resources are the original's")
        if name == "demo":
            print("ok: demo: the seed before the menus as far as it is comparable, some single seeds and what the "
                  "menus hand over to the match are the original's")
    sys.exit(1 if failures else 0)


if __name__ == "__main__":
    main()
