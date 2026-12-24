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
  route1-no-lag the control of the frames: route1 as it is, checked as if its song 0x2CA (MUSIC_LATER) came at
                Project64's frame: the check must find the one resource a frame late.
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
  create_wrestler  the presses of tests/dev_boot/create_wrestler.pads: route2, then Superstar Options' Create a
                Superstar, the first empty slot, the editor's default choices saved (Start, Yes); out of the Mall
                (overlays 1 and 3, loop bits 0x3) to Multi Play, Exhibition, Single Match, and on Superstar Select the
                page EDIT 1: the new wrestler for 1P and for the CPU; the versus screen and the arena's opening view
                (overlays 1 and 2, loop bits 0x12) and the match (overlay 4, loop bits 0x18).
  create_wrestler-no-down  the control of create_wrestler: without the press down the A falls on Edit a Superstar:
                the check must find the other loads or resources.
  mall_edit     the presses of tests/dev_boot/mall_edit.pads: route2, then Superstar Options' Edit a Superstar, into
                its first screen (Superstar Select), with no other overlay load.
  mall_edit-no-r  the control of mall_edit: without the first R the A falls on Single Play's first entry and overlay 5
                does not load: the check must fail.
  mall_shop     the presses of tests/dev_boot/mall_shop.pads: route2, then down to the Mall's Shop and A, into its
                first screen (the costumes), with no other overlay load.
  mall_data     the presses of tests/dev_boot/mall_data.pads: route2, then down twice to the Mall's Data and A, into its
                first screen. The original's recording has a Controller Pak, the port none: the screens differ (a
                question to create a note, "No Controller Pak detected."), the seeds and the resources do not.
  mall_shop-no-down, mall_data-no-down  their controls: without the first press down the A falls on Superstar
                Options: the check must find the other resources.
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
  order (another wrestler, arena or number of players loads others), and the frame of each (the original's + 670;
  MUSIC_LATER lists the few songs that come a frame or two later than in Project64, whose music runs fast);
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
    # create-a-wrestler: n64/f1_caw9
    "create_wrestler": [(3, 0x0, 0), (5, 0x40, 3982 - 3497), (1, 0x3, 4799 - 3497), (3, 0x3, 4799 - 3497),
                        (1, 0x12, 5754 - 3497), (2, 0x12, 5754 - 3497), (4, 0x18, 5900 - 3497)],
    # the Mall's other screens: n64/f1_edit1, f1_shop1, f1_data1
    "mall_edit": [(3, 0x0, 0), (5, 0x40, 3982 - 3497)],
    "mall_shop": [(3, 0x0, 0), (5, 0x40, 3982 - 3497)],
    "mall_data": [(3, 0x0, 0), (5, 0x40, 3982 - 3497)],
}
# Routes 2 and 3 stay in overlay 5 to the end of the run, and the demo in its match, as the original does: no load may
# follow.
EXACT_LOADS = {"route2", "route3", "demo", "mall_edit", "mall_shop", "mall_data"}
# Project64's recording of each route along the same presses (the decompilation's step 16 notes: pj64cap/n64/RUN, made
# by nm_bootcap.js; demo: n64/run5_demo, made by nm_boot.js; both leave out the idle thread's random number): the
# recording's last frame, the CRC-32 of the seed at every frame from 3498 to it (one "%08X\n" line each), the number of
# resources loaded from overlay 3's load at frame 3497 to it, the CRC-32 of their ids in order (one "%04X\n" line each)
# and the CRC-32 of their frames with their ids (one "%d %04X\n" line each, the original's frame; None for demo, whose
# recording has no frames on its resource lines; idle has the same resources at their frames). Worked out from the
# recordings by the notes' step16/f/review/route_frames.py (F2's step16/f/F2/route_frames.py with F1's routes; made from
# step16/e/final/route_tables.py), which also compares a run's resource log with a recording frame by frame and says
# where they part. Every recording reaches overlay 3 with the seed RECORDING_SEED.
RECORDED = {
    "idle": (4606, 0x0E895990, 2473, 0xEB066A21, 0x5C3BD1BB),  # n64/title_idle
    "demo": (5007, 0x8C36B692, 2473, 0xEB066A21, None),  # n64/run5_demo
    "route1": (4786, 0xB452542F, 4373, 0xBBC57F4C, 0x6DFF937F),  # n64/menu_try4
    "route2": (4606, 0xDEE8AAEB, 2869, 0x674BC08B, 0x18E36CDD),  # n64/caw_try3
    "route3": (4846, 0x74336E8D, 3075, 0xBCEA6EF1, 0x79C544BB),  # n64/caw_try5
    "championship": (5106, 0xCED6E2FE, 6576, 0x2D793E87, 0x96F0972A),  # n64/e_R2_champ1
    "survival": (5106, 0x96C1843D, 3956, 0x19D73BFB, 0x98A171DF),  # n64/e_R2_surv1
    "round-trip": (6106, 0x1762F8DC, 9954, 0x7BDDE865, 0xAF9C7C39),  # n64/e_R2_trip1
    "tag": (5206, 0x6E06BA45, 4874, 0x05764A12, 0xE667681D),  # n64/r1_tag1
    "handicap": (5146, 0xC28CABEC, 4603, 0xD803597A, 0xD5CBFA38),  # n64/r1_hc1
    "triple_threat": (5106, 0xF08B5D10, 4602, 0x097B962B, 0x0AD9BC40),  # n64/r1_tt1
    "cage": (5006, 0xDCF25E1C, 4342, 0x94A55631, 0x6F49C024),  # n64/r1_cage1
    "ladder": (5106, 0xD1014646, 4359, 0x3AB42145, 0xC12BFABA),  # n64/r1_ladder1
    "ironman": (5106, 0x44BAFB71, 4372, 0xB2FADC3E, 0x3174D256),  # n64/r1_iron1
    "guest_referee": (5106, 0x2D7D517D, 4602, 0xC6472BBC, 0x6742A9AA),  # n64/r1_gref1
    "royal_rumble": (5606, 0xD648245F, 4876, 0x1B884543, 0x4D5B50A8),  # n64/r1_rumble1
    "king_of_the_ring": (6006, 0x25F8010F, 6486, 0xBAC307B0, 0x10FCF79C),  # n64/r1_kotr1
    "pay_per_view": (6726, 0x847B7F3F, 7037, 0xA1C869DF, 0xEA5ECBF1),  # n64/r1_ppv2
    "create_wrestler": (6251, 0x107E0EAB, 7880, 0x9F036953, 0x1F851806),  # n64/f1_caw9
    "mall_edit": (4466, 0x3BF7ED0F, 3067, 0xC78137B2, 0x5A38FBD6),  # n64/f1_edit1
    "mall_shop": (4466, 0x73E44A0E, 3033, 0x9E38E0A0, 0xB1B3904C),  # n64/f1_shop1
    "mall_data": (4466, 0xD774EC8D, 2873, 0x8CD1EC17, 0xB10A345A),  # n64/f1_data1
}
# The songs that the PC loads later than Project64's recording, (the original's frame, id): how many frames later; the
# check takes them back by as many. Each waits
# for the old song or jingle to fade out (func_80017C64: its end, then 15 frames); libmus's player ends a fade after a
# number of its ticks, and ticks once a retrace on the console (src/game_sdk.c, "Sound"), but about 9% more often in
# Project64, whose clock runs fast against its retraces (its log of the player, the notes' step16/f/F2/n64: 12,802
# ticks in 11,774 audio frames), and also while it loads, which the PC does in no time. So a fade there ends a frame or
# two sooner, and the next song with it. A lag of 0: the PC loads the song in the original's frame, but after the other
# resources of the frame where the original loads it first (create_wrestler 4799: in Project64 the Mall's last call of
# func_80017C64 finds the old song ended and loads the next one before overlays 1 and 3 load; on the PC the old song
# still fades out at that call and the menus' first call loads it, after their pictures). The check puts each song
# back where the original has it. The step 16 notes' f/review/n64/caw_mus has Project64's log of the player along
# create_wrestler's presses (mus.txt); its 5772 waited for a fade that ended in the load of frame 5754 there, and its
# 5947 0x2CA is route1's 4567 song (the reason there not worked out, inferred).
MUSIC_LATER = {
    "route1": {(4567, 0x2CA): 1},
    "round-trip": {(4567, 0x2CA): 1},
    "route2": {(3980, 0x2C1): 1, (3980, 0x2C2): 1, (3980, 0x2C3): 1, (3980, 0x2C4): 1},
    "route3": {(3980, 0x2C1): 1, (3980, 0x2C2): 1, (3980, 0x2C3): 1, (3980, 0x2C4): 1},
    "championship": {(4097, 0x2D7): 1},
    "pay_per_view": {(5405, 0x2D3): 2, (5405, 0x2D4): 2, (5405, 0x2D5): 2, (5405, 0x2D6): 2},
    "create_wrestler": {(3980, 0x2C1): 1, (3980, 0x2C2): 1, (3980, 0x2C3): 1, (3980, 0x2C4): 1,
                        (4799, 0x2D3): 0, (4799, 0x2D4): 0, (4799, 0x2D5): 0, (4799, 0x2D6): 0,
                        (5772, 0x2CD): 1, (5947, 0x2CA): 1},
    "mall_edit": {(3980, 0x2C1): 1, (3980, 0x2C2): 1, (3980, 0x2C3): 1, (3980, 0x2C4): 1},
    "mall_shop": {(3980, 0x2C1): 1, (3980, 0x2C2): 1, (3980, 0x2C3): 1, (3980, 0x2C4): 1},
    "mall_data": {(3980, 0x2C1): 1, (3980, 0x2C2): 1, (3980, 0x2C3): 1, (3980, 0x2C4): 1},
}
RECORDING_SEED = 0x24EAEBE7
LOAD = re.compile(r"^dev-boot: frame (\d+): overlay (\d) loaded \(seed [0-9A-F]+, loop bits 0x([0-9A-F]+)\)$", re.M)


CONTROLS = {"route1-no-a": "route1", "route1-other": "route1", "route1-no-lag": "route1", "route2-no-r": "route2",
            "route3-other": "route3", "championship-no-r": "championship", "survival-no-down": "survival",
            "round-trip-no-yes": "round-trip", "demo-idle-randoms": "demo",
            "create_wrestler-no-down": "create_wrestler", "mall_edit-no-r": "mall_edit",
            "mall_shop-no-down": "mall_shop", "mall_data-no-down": "mall_data"}
# Multi Play's match kinds: each one's control leaves out its first press down
MULTI_PLAY = ["tag", "handicap", "triple_threat", "cage", "ladder", "ironman", "guest_referee", "royal_rumble",
              "king_of_the_ring", "pay_per_view"]
CONTROLS.update({name + "-no-down": name for name in MULTI_PLAY})
# The press that each control leaves out (route1-other adds presses instead)
DROPPED = {"route1-no-a": "A", "route2-no-r": "R", "route3-other": "DDOWN", "championship-no-r": "R",
           "survival-no-down": "DDOWN", "round-trip-no-yes": "DUP", "create_wrestler-no-down": "DDOWN",
           "mall_edit-no-r": "R", "mall_shop-no-down": "DDOWN", "mall_data-no-down": "DDOWN"}
DROPPED.update({name + "-no-down": "DDOWN" for name in MULTI_PLAY})
# The controls whose route must then load other overlays or at other frames; Multi Play's must load other overlays,
# at other frames or other resources (another match kind may load at the same frames); the others must load other
# resources
LOAD_CONTROLS = {"route1-no-a", "route2-no-r", "championship-no-r", "survival-no-down", "round-trip-no-yes",
                 "mall_edit-no-r"}
LOAD_OR_RESOURCE_CONTROLS = {name + "-no-down" for name in MULTI_PLAY} | {"create_wrestler-no-down"}
# The controls whose route runs as it is and is checked without its MUSIC_LATER: the frame check must find it
FRAME_CONTROLS = {"route1-no-lag"}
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
    if route not in CONTROLS or route in FRAME_CONTROLS:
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


def resources_between(res_log, first, last):
    """The (frame, id) of each resource that the resource log has from frame first up to frame last, last not
    counted."""
    resources = []
    for line in res_log.splitlines():
        match = re.match(r"frame (\d+): resource 0x([0-9A-F]+)$", line)
        if match and first <= int(match.group(1)) < last:
            resources.append((int(match.group(1)), int(match.group(2), 16)))
    return resources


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


def check_recorded(name, seed_log, res_log, music_later):
    """The run's differences from the route's recording (RECORDED) from overlay 3's load to the recording's end, as
    lines; music_later: the route's MUSIC_LATER."""
    failures = []
    last, seeds_crc, count, ids_crc, frames_crc = RECORDED[name]
    seeds = dict(re.findall(r"^frame (\d+) seed ([0-9A-F]{8})$", seed_log, re.M))
    seed_row = [seeds.get(str(frame + OFFSET), "") for frame in range(3498, last + 1)]
    if str(last + OFFSET) not in seeds:
        failures.append(f"the seed log does not reach frame {last + OFFSET}, the end of the recording")
    elif zlib.crc32("".join(f"{seed}\n" for seed in seed_row).encode()) != seeds_crc:
        failures.append(f"the seeds of frames {3498 + OFFSET} to {last + OFFSET} are not the original's: the game took "
                        "another course")
    # The resource log counts frames from 1 (the frame the game is making), the boot's lines from 0. Each resource at
    # the original's frame (the PC's less 670); a song of music_later taken back by its lag and put ahead of the other
    # resources of that frame, where the original loads it (Python's sort keeps the order of the others).
    later = {(frame + lag, i): frame for (frame, i), lag in music_later.items()}
    resources = []
    for frame, i in resources_between(res_log, MENUS_FRAME + 1, last + OFFSET + 2):
        original = frame - OFFSET - 1
        if (original, i) in later:
            resources.append((later[(original, i)], 0, i))
        else:
            resources.append((original, 1, i))
    resources.sort(key=lambda resource: resource[:2])
    ids = [i for _, _, i in resources]
    if len(ids) != count:
        failures.append(f"from frame {MENUS_FRAME} to {last + OFFSET} the game loaded {len(ids)} resources, the "
                        f"original {count}: it took another way")
    elif zlib.crc32("".join(f"{i:04X}\n" for i in ids).encode()) != ids_crc:
        failures.append(f"the {count} resources from frame {MENUS_FRAME} to {last + OFFSET} are not the original's "
                        "ids in its order")
    elif frames_crc is not None:
        if zlib.crc32("".join(f"{frame} {i:04X}\n" for frame, _, i in resources).encode()) != frames_crc:
            failures.append(f"the {count} resources from frame {MENUS_FRAME} to {last + OFFSET} are the original's, "
                            "but not each at the original's frame + 670 (or as MUSIC_LATER says)")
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
    music_later = {} if route in FRAME_CONTROLS else MUSIC_LATER.get(name, {})
    failures = check(route, done.stdout, log) + check_recorded(name, seed_log, res_log, music_later)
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
    if route in FRAME_CONTROLS:
        ok = done.returncode == 0 and len(failures) == 1 and "not each at the original's frame" in failures[0]
        print(f"{'ok' if ok else 'FAIL'}: without MUSIC_LATER the check finds the song a frame late "
              f"({'; '.join(failures) or 'it found nothing'})")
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
        last, _, count, _, _ = RECORDED[route]
        print(f"ok: {route}: the overlays loaded in the original's order, each at its frame, and from overlay 3's load "
              f"to frame {last + OFFSET} the seed at every frame and the {count} resources are the original's"
              f"{', each at its frame' if RECORDED[route][4] is not None else ''}")
        if name == "demo":
            print("ok: demo: the seed before the menus as far as it is comparable, some single seeds and what the "
                  "menus hand over to the match are the original's")
    sys.exit(1 if failures else 0)


if __name__ == "__main__":
    main()
