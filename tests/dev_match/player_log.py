#!/usr/bin/env python3
"""Checks the Player Console's log of a match against the men's records.

Usage: python3 tests/dev_match/player_log.py FOLDER [--drop N] [--late] [--run PROGRAM --dev-match OPTION ...]

With --run it first plays the matches in the window: the console's player_log command writes the Player Console's lines
to FOLDER/player.log, and --men-log the four men's records at the end of each frame to FOLDER/men.log
(src/dev/men_log.c, code that the Player Console has no part in). Then, or with the files of an earlier run:

- the log must have starts of animations, and none "from another record", so that each start the game tells of is one of
  the four men's;
- where a man's animation is another one at a frame's end than at the end of the frame before, and at a match's first
  frame, the log must have a start of an animation on him in that frame;
- the last animation that a frame has in the log for a man must be the one in his record;
- the animation that a start replaces must be the one before it in the log, and a restart's the same one.

It prints how many animations were "set directly", without a start; such a one fails the second check.
--drop N: a control. The N-th start that the second check needs is left out of the log.
--late: a control. The log is read as if the game told of a start only after it had noted the new animation as the
man's, so that each start replaces itself.

Exit code: 0 passed, 1 failed, 77 skipped (without the ROM, or without a screen for the window).
"""
import argparse
import collections
import os
import re
import shutil
import struct
import subprocess
import sys

EXIT_SKIP = 77
MEN = 4
MAN_SIZE = 0x358
WRESTLER_ID = 0xA0  # the record's fields
ANIMATION = 0xA6
NO_MAN = -1
MAGIC = b'FMMENLG1'
HEAD = struct.Struct('=5I')  # a frame of the men's log: the match, the frame, the seed, the phase, the decision's bits
MOST_SHOWN = 10

LINE = re.compile(r'^frame (?P<frame>\d+): \[ *\d+\] man (?P<man>\d) .*\(0x[0-9A-F]+\) +anim 0x(?P<anim>[0-9A-F]{4}) '
                  r'(?:restart|<- 0x(?P<replaced>[0-9A-F]{4})) +(?P<how>blend -?\d+|set directly|from another record) ')

Start = collections.namedtuple('Start', 'anim replaced how')  # replaced: None for a restart


def play(folder, program):
    shutil.rmtree(folder, ignore_errors=True)
    os.makedirs(folder)
    command = [*program, '--window-command', 'player_log player.log', '--men-log', 'men.log']
    done = subprocess.run(command, cwd=folder, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                          errors='replace')
    sys.stdout.write(done.stdout)
    if done.returncode == EXIT_SKIP:
        sys.exit(EXIT_SKIP)
    if done.returncode != 0:
        sys.exit('FAIL: exit code %d' % done.returncode)


def read_player_log(path):
    """The animations in the Player Console's log, by match, frame and man, each in the log's order."""
    changes = collections.defaultdict(list)
    match, last = 1, 0
    with open(path) as f:
        for text in f:
            line = LINE.match(text)
            if line is None:
                continue
            frame = int(line['frame'])
            if frame < last:
                match += 1
            last = frame
            # The program counts the frame that it makes, and while it makes a match's first one the number is still 0.
            replaced = int(line['replaced'], 16) if line['replaced'] else None
            start = Start(int(line['anim'], 16), replaced, line['how'])
            changes[match, max(frame, 1), int(line['man'])].append(start)
    return changes


def read_men_log(path):
    """For each frame of the men's log: the match, the frame and each man's wrestler and animation."""
    with open(path, 'rb') as f:
        data = f.read()
    if data[:len(MAGIC)] != MAGIC or struct.unpack_from('=2I', data, len(MAGIC)) != (MAN_SIZE, MEN):
        sys.exit('FAIL: %s is no log of the men' % path)
    at = len(MAGIC) + 8
    while at < len(data):
        match, frame = HEAD.unpack_from(data, at)[:2]
        at += HEAD.size
        men = []
        for man in range(MEN):
            wrestler = struct.unpack_from('=h', data, at + man * MAN_SIZE + WRESTLER_ID)[0]
            animation = struct.unpack_from('=H', data, at + man * MAN_SIZE + ANIMATION)[0]
            men.append((wrestler, animation))
        at += MEN * MAN_SIZE
        yield match, frame, men


def wrong_replaced(changes, late):
    """The starts that do not replace the animation before them in the log, as sentences. A man's first one in a match
    has none before it."""
    faults = []
    had = {}
    for (match, frame, man), of_frame in sorted(changes.items()):
        for change in of_frame:
            restart = change.replaced is None
            replaced = change.anim if late or restart else change.replaced
            before = had.get((match, man))
            had[match, man] = change.anim
            if before is not None and replaced != before:
                faults.append('frame %d man %d: animation 0x%04X replaced 0x%04X, and the log has 0x%04X before it'
                              % (frame, man, change.anim, replaced, before))
    return faults


def compare(folder, drop, late):
    """The faults found, as sentences."""
    changes = read_player_log(os.path.join(folder, 'player.log'))
    every = [change for of_man in changes.values() for change in of_man]
    starts = sum(change.how.startswith('blend') for change in every)
    elsewhere = sum(change.how == 'from another record' for change in every)
    print('%d animation starts, %d set directly, %d from another record'
          % (starts, sum(change.how == 'set directly' for change in every), elsewhere))
    if starts == 0:
        return ['no animation start heard']
    faults = []
    if elsewhere != 0:
        faults.append('%d starts from another record' % elsewhere)
    before = [None] * MEN
    needed = 0
    for match, frame, men in read_men_log(os.path.join(folder, 'men.log')):
        for man, (wrestler, animation) in enumerate(men):
            if frame == 1:
                before[man] = None
            if wrestler == NO_MAN:
                before[man] = None
                continue
            in_log = changes.get((match, frame, man), [])
            changed = animation != before[man]
            before[man] = animation
            if changed:
                needed += 1
                if needed == drop:
                    in_log = []
                if not any(change.how.startswith('blend') for change in in_log):
                    faults.append('frame %d man %d: animation 0x%04X without a start' % (frame, man, animation))
                    continue
            if in_log and in_log[-1].anim != animation:
                faults.append('frame %d man %d: animation 0x%04X, and the log has 0x%04X' % (frame, man, animation,
                                                                                            in_log[-1].anim))
    print("%d animations new at a frame's end" % needed)
    if needed == 0:
        faults.append('the men never changed their animation')
    return faults + wrong_replaced(changes, late)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('folder')
    parser.add_argument('--drop', type=int, default=0)
    parser.add_argument('--late', action='store_true')
    parser.add_argument('--run', nargs=argparse.REMAINDER)
    options = parser.parse_args()
    sys.stdout.reconfigure(line_buffering=True)
    if options.run:
        play(options.folder, options.run)
    elif not os.path.exists(os.path.join(options.folder, 'player.log')):
        sys.exit(EXIT_SKIP)  # the run before was skipped
    faults = compare(options.folder, options.drop, options.late)
    for fault in faults[:MOST_SHOWN]:
        print('FAIL: ' + fault)
    print('player_log: %s' % ('%d faults' % len(faults) if faults else 'passed'))
    sys.exit(1 if faults else 0)


if __name__ == '__main__':
    main()
