#!/usr/bin/env python3
"""Checks that a draw switch hides its part of the picture and leaves the match as it is (src/draw_switches.h).

Usage: python3 tests/dev_match/draw_switches.py CHECK FOLDER [BASE] --run PROGRAM --dev-match OPTION ...

It plays the matches with the switch that CHECK names and writes to FOLDER three logs of them: the match log
(src/dev/match_log.c), the men's log (src/dev/men_log.c) and the draw log (src/dev/draw_log.c: how many of the scene's
chains each frame drew, by draw group).

CHECK:
  base         no switch. The draw log must have every draw group of a match, the HUD and the fade in it, so that the
               other checks have something to hide. base-paused: the HUD, the fade and the pause menu.
  0 to 6       --hide-group with this number: the group is drawn in no frame.
  hud          --hide-hud: the HUD is drawn in no frame, and the pause menu and the fade as often as without it.
  all          every group hidden: none is drawn in any frame, and the game still has as many frames.

All but the base are held against the files of the base's run, in the folder BASE:
- the match log is the same in the columns of the game; its other two, main and draw, have what is drawn in them;
- the men's log is the same, byte for byte;
- what the switch does not hide is drawn as often in every frame;
- the program says that it has put everything back.

Exit code: 0 passed, 1 failed, 77 skipped (without the ROM).
"""
import argparse
import collections
import filecmp
import os
import re
import shutil
import subprocess
import sys

EXIT_SKIP = 77
GROUPS = ('0', '1', '2', '3', '4', '5', '6')  # the draw groups of a match
GROUP_5_PARTS = ('hud', 'pause', 'fade')
GAME_COLUMNS = 'seed,phase,result,men,ring'
MATCH_LOG_TOOL = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools', 'match_log.py')
g_failed = 0


def expect(ok, what):
    global g_failed
    print('%s: %s' % ('ok' if ok else 'FAIL', what))
    g_failed += not ok


def hide_options(check):
    if check.startswith('base'):
        return []
    if check == 'hud':
        return ['--hide-hud']
    groups = GROUPS if check == 'all' else (check,)
    return [word for group in groups for word in ('--hide-group', group)]


def play(program, folder, switches):
    """Plays the matches and returns what the program said."""
    shutil.rmtree(folder, ignore_errors=True)
    os.makedirs(folder)
    logs = [word for name in ('match', 'men', 'draw')
            for word in ('--%s-log' % name, os.path.join(folder, name + '.log'))]
    done = subprocess.run([*program, *logs, *switches], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                          errors='replace')
    sys.stdout.write(done.stdout)
    if done.returncode == EXIT_SKIP:
        sys.exit(EXIT_SKIP)
    expect(done.returncode == 0, 'exit code %d' % done.returncode)
    return done.stdout


def read_draw_log(folder):
    """The frames of the draw log: a dictionary of its columns for each."""
    with open(os.path.join(folder, 'draw.log')) as f:
        columns = f.readline().split()
        return [dict(zip(columns, map(int, line.split()))) for line in f]


def check_base(frames, paused):
    """Each part of the scene must be drawn in some frames, or hiding it would prove nothing."""
    parts = ['hud', 'fade', 'pause'] if paused else [*GROUPS, 'hud', 'fade']
    drawn = collections.Counter()
    for frame in frames:
        for part in parts:
            drawn[part] += frame[part] > 0
    print('frames in which each part is drawn, of %d: %s'
          % (len(frames), ', '.join('%s %d' % (part, drawn[part]) for part in parts)))
    for part in parts:
        expect(drawn[part] > 0, '%s is drawn in some frames' % name_of(part))


def name_of(part):
    return 'group ' + part if part.isdigit() else {'hud': 'the HUD', 'pause': 'the pause menu',
                                                   'fade': 'the fade'}[part]


def wanted_counts(base, check):
    """What a frame must draw with the switch, from what the base's frame drew."""
    wanted = dict(base)
    if check == 'hud':
        wanted['5'] -= wanted['hud']
        wanted['hud'] = 0
        return wanted
    for group in GROUPS if check == 'all' else (check,):
        wanted[group] = 0
        if group == '5':
            wanted.update(dict.fromkeys(GROUP_5_PARTS, 0))
    return wanted


def first_difference(frames, base_frames, check):
    """The first frame that does not draw what it must, in words; None when there is none."""
    for frame, base in zip(frames, base_frames):
        wanted = wanted_counts(base, check)
        where = 'match %d frame %d' % (frame['match'], frame['frame'])
        for part, count in wanted.items():
            if frame[part] == count:
                continue
            if count == 0:
                return '%s is still drawn at %s' % (name_of(part), where)
            return '%s has %d chains at %s, and %d without the switch' % (name_of(part), frame[part], where, count)
    return None


def check_switch(check, folder, base, said):
    compare = subprocess.run([sys.executable, '-B', MATCH_LOG_TOOL, os.path.join(base, 'match.log'),
                              os.path.join(folder, 'match.log'), '--columns', GAME_COLUMNS],
                             stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    expect(compare.returncode == 0, 'the match log is the same in the columns of the game (%s)'
           % compare.stdout.strip())
    same_men = filecmp.cmp(os.path.join(base, 'men.log'), os.path.join(folder, 'men.log'), shallow=False)
    expect(same_men, "the men's log is the same")

    frames, base_frames = read_draw_log(folder), read_draw_log(base)
    expect(len(frames) == len(base_frames), 'as many frames as without the switch (%d of %d)'
           % (len(frames), len(base_frames)))
    different = first_difference(frames, base_frames, check)
    expect(different is None, different or 'every frame draws all but what is hidden')

    hid = re.search(r'^dev-match: draw switches: hid (\d+) nodes in (\d+) frames, all put back$', said, re.M)
    expect(hid is not None, 'the program says that it has put everything back')


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('check', choices=('base', 'base-paused', *GROUPS, 'hud', 'all'))
    parser.add_argument('folder')
    parser.add_argument('base', nargs='?')
    parser.add_argument('--run', nargs=argparse.REMAINDER, required=True)
    options = parser.parse_args()
    sys.stdout.reconfigure(line_buffering=True)
    is_base = options.check.startswith('base')
    if not is_base and not os.path.exists(os.path.join(options.base, 'draw.log')):
        sys.exit(EXIT_SKIP)  # the base's run was skipped
    said = play(options.run, options.folder, hide_options(options.check))
    if g_failed:
        sys.exit(1)
    if is_base:
        check_base(read_draw_log(options.folder), options.check == 'base-paused')
        expect('draw switches' not in said, 'without a switch the program says nothing of them')
    else:
        check_switch(options.check, options.folder, options.base, said)
    sys.exit(1 if g_failed else 0)


if __name__ == '__main__':
    main()
