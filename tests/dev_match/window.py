#!/usr/bin/env python3
"""Checks the developer match in its window (src/dev/match_window.cpp) from outside, where CTest alone cannot.

Usage: python3 tests/dev_match/window.py CHECK FOLDER PROGRAM --dev-match [OPTION ...]

CHECK:
  all-cores  while the match plays, every thread of the program may use every processor core that this test may use.
  one-core   the same look at a match without a window: all its threads but one, the watchdog, are kept on one core.
  close      the program is asked to end while the match plays. SDL turns the signal, as it does Ctrl+C in the terminal,
             into the same request as the window's close button: the program says so and ends with exit code 0 within
             ten seconds.
  speed      the game gets 60 retraces a second, within 1%.
  slow-motion  the Match Inspector's slow motion 2 (--window-command "slowmo 2"): 30 retraces a second, within 1%.
  pause      the Match Inspector's step command (--window-command "step N") lets the match run N frames and then holds
             it: the match log stops growing at frame N or N + 1 while the program goes on. Asked to end then, the
             program says so and ends with exit code 0 within ten seconds.
  inspector  the Match Inspector shows (its own settings file in FOLDER/home, given in $SHIP_HOME, says so) in every
             picture of the run and reads the match in each, and the run's match log is the same as without it:
             FOLDER/match.log.
             inspector-hidden: the control, the same with a settings file that does not show it.
  player-console  the same for the Player Console (player_log.py checks what it hears), which also opens whole in the
             game's window.
             player-console-hidden: the control, as above.
  sixty      60 pictures a second, asked for by the options (--frame-rate 60): a picture halfway between every two
             frames, MOST_BLENDED of them moving something, and the run's match log in FOLDER/match.log (CTest
             compares it with the one without a window). sixty-off: the control, the same with --frame-rate 30.
  sixty-setting  F1's Frame rate setting at 60 (its own settings file in FOLDER/home, given in $SHIP_HOME), at the
             N64's speed: the same pictures (a frame that came behind the clock may be drawn once, at most MOST_LATE
             of them), 60 retraces a second within 1%, as at 30, and the clock never started again.
             sixty-setting-30: the control, with the setting at 30.
  capture    frames 100 and 130 are captured with the window and without one: the display lists are the same text, and
             the two pictures show something, and not the same. capture-white: the same with the frames 1 and 130.
  draw-switches  frame DRAWN_FRAME without a switch, with each draw group hidden (--hide-group), with the HUD hidden
             (--hide-hud), with every group hidden, and then with one group more at a time, in the order in which the
             game draws them. Hiding a part changes the picture, and a group, but for MOST_UNSEEN, only where it paints
             itself: where adding it to the groups drawn before it changes their picture. The display list without a
             switch is the one of a match without a window.
             draw-switches-ignored: the picture without group 0 only, for the control --fault ignore-switches.
  hud-setting  F1's "Hide the HUD" in a settings file of its own, in FOLDER/home, given in $SHIP_HOME: the program says
             that the HUD was hidden. hud-setting-off: the control, with a settings file that does not ask for it.
             hud-setting-test-run: with --full-speed in the options the program does not read it.
  no-screen  where no window can open, the program says so and ends with exit code 77, which CTest reports as a skipped
             test: the window tests are skipped on a machine without a screen or without OpenGL.
  no-archive the control of no-screen: a fault of the program's own is no reason to skip. Where the program plays in its
             window, a link to it in FOLDER, where LibUltraShip's f3d.o2r is missing, must fail with exit code 1.

The program writes into FOLDER, which is emptied first. Linux only.
Exit code: 0 passed, 1 failed, 77 skipped: without the ROM, without a screen for the window (but in no-screen), or with
a single core where the cores are looked at.
"""
import glob
import json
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
PLAYING = 40  # frames in the match log after which the match plays
MOST_BLENDED = 0.9  # the share of the halfway pictures that must move something: the others come after a camera cut
GAME_WINDOW = (640, 480)  # the size of the game's window the first time it opens
MOST_LATE = 0.05  # the share of the frames that may be drawn once at the N64's speed, because they came behind the clock
DRAW_GROUPS = (0, 1, 2, 3, 4, 5, 6)  # the draw groups of a match
DRAWN_FRAME = 300  # a frame in the fight that draws the HUD and the groups of DRAW_ORDER
DRAW_ORDER = (0, 6, 3, 4, 5)  # as the game draws them (func_80002730); 1 and 2 are for a wrestler at the ropes
LEAST_CHANGED = 200  # the pixels that hiding a part must change at least
MOST_UNSEEN = 0.01  # the share of them that a group may paint in the colour that is there already
g_failed = 0


def expect(ok, what):
    global g_failed
    print('%s: %s' % ('ok' if ok else 'FAIL', what))
    g_failed += not ok


def finish():
    sys.exit(1 if g_failed else 0)


def run(program, *options):
    """Runs the program to its end and returns its exit code and output."""
    done = subprocess.run([*program, *options], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True,
                          errors='replace')
    sys.stdout.write(done.stdout)
    if done.returncode == EXIT_SKIP:
        sys.exit(EXIT_SKIP)
    return done.returncode, done.stdout


class Match:
    """The program while it plays, from frame PLAYING on."""

    def __init__(self, program, folder):
        log = os.path.join(folder, 'match.log')
        self.out = open(os.path.join(folder, 'out.txt'), 'w+', errors='replace')
        self.process = subprocess.Popen([*program, '--match-log', log], stdout=self.out, stderr=subprocess.STDOUT)
        for _ in range(1200):
            if self.process.poll() is not None:
                break
            if os.path.exists(log):
                with open(log) as f:
                    if sum(1 for _ in f) > PLAYING + 2:
                        return
            time.sleep(0.05)
        self.end()
        if self.process.returncode == EXIT_SKIP:
            sys.exit(EXIT_SKIP)
        sys.exit('window: FAIL: the match did not start')

    def end(self):
        """Waits for the program's end and returns its output; a program that goes on is stopped after ten seconds."""
        try:
            self.process.wait(10)
        except subprocess.TimeoutExpired:
            print('window: the program goes on, so it is stopped')
            self.process.kill()
            self.process.wait()
        self.out.seek(0)
        text = self.out.read()
        sys.stdout.write(text)
        return text


def cores_of(pid):
    """For each thread of a program its name and the cores it may use, as the system names them, such as 0-7."""
    threads = []
    for path in sorted(glob.glob('/proc/%s/task/*/status' % pid)):
        try:
            with open(path) as f:
                fields = dict(line.split(':', 1) for line in f if ':' in line)
        except OSError:
            continue  # the thread has just ended
        threads.append((fields['Name'].strip(), fields['Cpus_allowed_list'].strip()))
    return threads


def check_cores(program, folder, one):
    mine = cores_of('self')[0][1]
    if re.fullmatch(r'\d+', mine):
        print('window: skipped, this test may use only one core')
        sys.exit(EXIT_SKIP)
    match = Match(program, folder)
    threads = cores_of(match.process.pid)
    match.process.kill()
    match.end()
    for name, cores in threads:
        print('thread %-16s may use the cores %s' % (name, cores))
    kept = [cores for _, cores in threads if cores != mine]
    if one:
        expect(len(threads) > 3 and len(threads) - len(kept) == 1 and len(set(kept)) == 1 and kept[0].isdigit(),
               'all threads but one are kept on one core (%d of %d threads)' % (len(kept), len(threads)))
    else:
        expect(len(threads) > 3 and not kept,
               'every thread may use the cores %s (%d of %d threads may not)' % (mine, len(kept), len(threads)))


def check_close(program, folder):
    match = Match(program, folder)
    start = time.monotonic()
    match.process.send_signal(signal.SIGTERM)
    text = match.end()
    expect(re.search(r'^dev-match: the window was closed in match 1, after frame \d+$', text, re.M) is not None,
           'the program says that the window was closed')
    expect(match.process.returncode == 0, 'exit code %d, %.1f seconds later' % (match.process.returncode,
                                                                             time.monotonic() - start))


def check_speed(program, wanted):
    code, text = run(program)
    expect(code == 0, 'exit code %d' % code)
    found = re.search(r'retraces in [\d.]+ seconds, ([\d.]+) a second', text)
    speed = float(found.group(1)) if found else 0.0
    expect(wanted * 0.99 <= speed <= wanted * 1.01,
           'the speed is %d retraces a second within 1%%: %.2f' % (wanted, speed))


def frames_in_log(path):
    """The frames in the match log so far: every line but the match's two first ones."""
    with open(path) as f:
        return sum(1 for _ in f) - 2


def check_pause(program, folder):
    command = program[program.index('--window-command') + 1].split()
    steps = int(command[1]) if command[0] == 'step' else -1
    match = Match(program, folder)
    log = os.path.join(folder, 'match.log')
    frames, still_since = -1, time.monotonic()
    for _ in range(600):
        now = frames_in_log(log)
        if now != frames:
            frames, still_since = now, time.monotonic()
        elif time.monotonic() - still_since > 3.0:
            break
        time.sleep(0.05)
    going = match.process.poll() is None
    expect(going and steps <= frames <= steps + 1,
           'the match holds at frame %d (step %d asked) for 3 seconds while the program goes on' % (frames, steps))
    start = time.monotonic()
    match.process.send_signal(signal.SIGTERM)
    text = match.end()
    expect(re.search(r'^dev-match: the window was closed in match 1, after frame \d+$', text, re.M) is not None,
           'the program says that the window was closed')
    expect(match.process.returncode == 0, 'exit code %d, %.1f seconds later' % (match.process.returncode,
                                                                             time.monotonic() - start))


def use_settings(folder, cvars):
    """Gives the program a settings file of its own, in FOLDER/home, with these CVars."""
    home = os.path.join(folder, 'home')
    os.makedirs(home)
    with open(os.path.join(home, 'final-mutiny.cfg.json'), 'w') as f:
        json.dump({'CVars': cvars}, f)
    os.environ['SHIP_HOME'] = home


def check_player_console(program, folder, shown):
    use_settings(folder, {'gPlayerConsoleShown': 1} if shown else {})
    code, text = run(program, '--match-log', os.path.join(folder, 'match.log'))
    expect(code == 0, 'exit code %d' % code)
    pictures = re.search(r'^dev-match: window: (\d+) pictures;', text, re.M)
    console = re.search(r'^dev-match: window: the Player Console showed in (\d+) pictures; it heard \d+ animation '
                        r'starts, \d+ set directly, \d+ from another record$', text, re.M)
    expect(pictures is not None and console is not None and console.group(1) == pictures.group(1),
           'the Player Console showed in every picture (%s of %s)' % (console and console.group(1),
                                                                      pictures and pictures.group(1)))
    if shown:
        place = place_in_settings(folder, 'Player Console')
        whole = place is not None and place[0] >= 0 and place[1] >= 0 and \
            place[0] + place[2] <= GAME_WINDOW[0] and place[1] + place[3] <= GAME_WINDOW[1]
        expect(whole, 'the Player Console opens whole in a game window of %dx%d (x, y, width, height: %s)'
               % (*GAME_WINDOW, place))


def place_in_settings(folder, window):
    """Where one of F1's windows was at the run's end, as ImGui keeps it beside the settings file: x, y, width, height."""
    with open(os.path.join(folder, 'home', 'imgui.ini')) as f:
        found = re.search(r'^\[Window\]\[%s\]\nPos=(-?\d+),(-?\d+)\nSize=(\d+),(\d+)$' % re.escape(window), f.read(),
                          re.M)
    return tuple(map(int, found.groups())) if found else None


def check_inspector(program, folder, shown):
    use_settings(folder, {'gMatchInspectorShown': 1} if shown else {})
    code, text = run(program, '--match-log', os.path.join(folder, 'match.log'))
    expect(code == 0, 'exit code %d' % code)
    pictures = re.search(r'^dev-match: window: (\d+) pictures;', text, re.M)
    shown = re.search(r'^dev-match: window: the Match Inspector showed in (\d+) pictures, (\d+) of them in a match$',
                      text, re.M)
    expect(pictures is not None and shown is not None and shown.group(1) == pictures.group(1),
           'the Match Inspector showed in every picture (%s of %s)' % (shown and shown.group(1),
                                                                       pictures and pictures.group(1)))
    expect(pictures is not None and shown is not None and shown.group(2) == pictures.group(1),
           'the Match Inspector read the match in every picture (%s of %s)' % (shown and shown.group(2),
                                                                               pictures and pictures.group(1)))


def window_counts(text):
    """The pictures the window drew of the game's frames, the halfway ones among them, those that were blended, and
    the frames drawn once because they came behind the clock."""
    pictures = re.search(r'^dev-match: window: (\d+) pictures;', text, re.M)
    halfway = re.search(r'^dev-match: window: (\d+) pictures halfway between frames, (\d+) of them blended; '
                        r'[\d.]+ ms of drawing each; (\d+) frames drawn once, behind the clock$', text, re.M)
    frames = int(pictures.group(1)) if pictures else 0
    if halfway is None:
        return frames, 0, 0, 0
    return frames, int(halfway.group(1)), int(halfway.group(2)), int(halfway.group(3))


def check_sixty(program, folder, setting):
    if setting is not None:
        use_settings(folder, {'gFrameRate': setting})
    code, text = run(program, '--match-log', os.path.join(folder, 'match.log'))
    expect(code == 0, 'exit code %d' % code)
    frames, halfway, blended, late = window_counts(text)
    expect(frames > 0 and halfway + late == frames,
           'a picture halfway between every two frames (%d halfway pictures and %d frames drawn once, behind the clock, '
           'for %d frames)' % (halfway, late, frames))
    expect(late <= frames * MOST_LATE,
           'at most %d%% of the frames drawn once, behind the clock (%d of %d)' % (MOST_LATE * 100, late, frames))
    expect(halfway > 0 and blended >= halfway * MOST_BLENDED,
           'at least %d%% of the halfway pictures move something (%d of %d)' % (MOST_BLENDED * 100, blended,
                                                                             halfway))
    if setting is not None:
        found = re.search(r'retraces in [\d.]+ seconds, ([\d.]+) a second; the clock started again (\d+) times', text)
        speed = float(found.group(1)) if found else 0.0
        restarts = int(found.group(2)) if found else -1
        expect(59.4 <= speed <= 60.6, 'the speed is 60 retraces a second within 1%%: %.2f' % speed)
        expect(restarts == 0, 'the clock never started again (%d times)' % restarts)


def read_png(path):
    """The pixels of a PNG picture as src/frame.cpp writes it, 3 bytes each: 8-bit RGB, no row filtered."""
    with open(path, 'rb') as f:
        data = f.read()
    at, packed = 8, b''
    while at < len(data):
        size, kind = struct.unpack_from('>I4s', data, at)
        packed += data[at + 8:at + 8 + size] if kind == b'IDAT' else b''
        at += 12 + size
    rows = zlib.decompress(packed)
    row = struct.unpack_from('>I', data, 16)[0] * 3 + 1  # the byte before each row names its filter
    return b''.join(rows[at + 1:at + row] for at in range(0, len(rows), row))


def check_capture(program, folder, first):
    lists, pictures = {}, []
    for name, more in (('window', []), ('headless', ['--headless'])):
        place = os.path.join(folder, name)
        os.makedirs(place)
        code, _ = run(program, '--capture', place, '--capture-frames', '%d,130' % first, '--stop-after', '130', *more)
        expect(code == 0, 'exit code %d' % code)
        wanted = ['dl_%05d.txt' % first, 'dl_00130.txt']
        wanted += [] if more else ['port_%05d.png' % first, 'port_00130.png']
        expect(sorted(os.listdir(place)) == wanted, 'the files are ' + ' '.join(wanted))
        if g_failed:
            return
        lists[name] = []
        for path in sorted(glob.glob(place + '/dl_*.txt')):
            with open(path) as f:
                lists[name].append(f.read())
        pictures += [read_png(path) for path in sorted(glob.glob(place + '/port_*.png'))]
    expect(lists['window'] == lists['headless'] and lists['window'][0].count('# task ') > 1,
           'the display lists are the same with and without a window')
    for number, picture in zip((first, 130), pictures):
        colours = len({picture[at:at + 3] for at in range(0, len(picture), 3 * 101)})
        expect(colours > 100, 'the picture of frame %d shows something: %d colours' % (number, colours))
    expect(pictures[0] != pictures[1], 'the two pictures differ')


def capture_frame(program, folder, name, *options):
    """Captures DRAWN_FRAME into FOLDER/NAME and returns its display list and, with a window, its pixels."""
    place = os.path.join(folder, name)
    os.makedirs(place)
    frame = str(DRAWN_FRAME)
    code, _ = run(program, '--capture', place, '--capture-frames', frame, '--stop-after', frame, *options)
    if code != 0:
        sys.exit('FAIL: exit code %d of the run "%s"' % (code, name))
    with open(os.path.join(place, 'dl_%05d.txt' % DRAWN_FRAME)) as f:
        commands = f.read()
    picture = os.path.join(place, 'port_%05d.png' % DRAWN_FRAME)
    return commands, read_png(picture) if os.path.exists(picture) else None


def different_pixels(a, b):
    """The places of the pixels in which two pictures of the same size differ."""
    return {at for at in range(0, len(a), 3) if a[at:at + 3] != b[at:at + 3]}


def hide_groups(groups):
    return [word for group in groups for word in ('--hide-group', str(group))]


def pixels_of_group(program, folder, whole, group):
    """The pixels that hiding GROUP changes in the whole picture, which must be some."""
    _, without = capture_frame(program, folder, 'without_%d' % group, *hide_groups([group]))
    changed = different_pixels(whole, without)
    expect(len(changed) >= LEAST_CHANGED, 'hiding group %d changed %d pixels' % (group, len(changed)))
    return changed


def check_draw_switches(program, folder, ignored):
    commands, whole = capture_frame(program, folder, 'whole')
    if ignored:
        pixels_of_group(program, folder, whole, 0)
        return
    headless_commands, _ = capture_frame(program, folder, 'headless', '--headless')
    expect(commands == headless_commands, 'without a switch the display list is the one of a match without a window')
    _, nothing = capture_frame(program, folder, 'nothing', *hide_groups(DRAW_GROUPS))
    expect(nothing.count(0) == len(nothing), 'with every group hidden the picture is black')
    before = nothing
    for place, group in enumerate(DRAW_ORDER):
        changed = pixels_of_group(program, folder, whole, group)
        # Nothing is drawn after the group here, so what it changes is what it paints itself, its shadows too. The
        # near turnbuckles cover the ends of the ropes, which are drawn among them, partly in the black of the arena.
        up_to_group = DRAW_ORDER[:place + 1]
        later = [other for other in DRAW_GROUPS if other not in up_to_group]
        _, after = capture_frame(program, folder, 'up_to_%d' % group, *hide_groups(later))
        unseen = changed - different_pixels(before, after)
        expect(len(unseen) <= MOST_UNSEEN * len(changed), 'group %d paints them itself, all but %d'
               % (group, len(unseen)))
        before = after
    _, without_hud = capture_frame(program, folder, 'without_hud', '--hide-hud')
    hud = different_pixels(whole, without_hud)
    expect(len(hud) >= LEAST_CHANGED, 'hiding the HUD changed %d pixels' % len(hud))


def check_hud_setting(program, folder, hide, test_run):
    use_settings(folder, {'gHideHud': 1} if hide else {})
    code, text = run(program)
    expect(code == 0, 'exit code %d' % code)
    found = re.search(r'^dev-match: draw switches: the HUD was hidden in (\d+) frames$', text, re.M)
    hidden = int(found.group(1)) if found else 0
    if test_run:
        expect(hidden == 0, 'the HUD was hidden in no frame (%d)' % hidden)
    else:
        expect(hidden > 0, 'the HUD was hidden in some frames (%d)' % hidden)


def check_no_screen(program):
    done = subprocess.run(program, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors='replace')
    sys.stdout.write(done.stdout)
    if done.returncode == EXIT_SKIP and 'Pass the path to your ROM' in done.stdout:
        sys.exit(EXIT_SKIP)
    expect(done.returncode == EXIT_SKIP and re.search(r'^dev-match: no window here; --headless plays the match without '
                                                      r'one$', done.stdout, re.M) is not None,
           'the program says that there is no window here and ends with exit code 77 (it ended with %d)'
           % done.returncode)


def check_no_archive(program, folder):
    code, _ = run(program, '--full-speed', '--stop-after', '1')
    expect(code == 0, 'the program plays in its window here (exit code %d)' % code)
    if g_failed:
        return
    link = os.path.join(folder, os.path.basename(program[0]))
    os.link(program[0], link)
    done = subprocess.run([link, *program[1:], '--full-speed', '--stop-after', '1'], stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, text=True, errors='replace')
    sys.stdout.write(done.stdout)
    expect(done.returncode == 1 and re.search(r'could not open .*f3d\.o2r', done.stdout) is not None and
           'dev-match: FAIL: the window could not be opened' in done.stdout,
           'without f3d.o2r the program fails with exit code 1 (it ended with %d)' % done.returncode)


def main():
    check, folder, program = sys.argv[1], sys.argv[2], sys.argv[3:]
    shutil.rmtree(folder, ignore_errors=True)
    os.makedirs(folder)
    sys.stdout.reconfigure(line_buffering=True)
    if check in ('all-cores', 'one-core'):
        check_cores(program, folder, check == 'one-core')
    elif check == 'close':
        check_close(program, folder)
    elif check == 'speed':
        check_speed(program, 60)
    elif check == 'slow-motion':
        check_speed(program, 30)
    elif check == 'pause':
        check_pause(program, folder)
    elif check in ('inspector', 'inspector-hidden'):
        check_inspector(program, folder, check == 'inspector')
    elif check in ('player-console', 'player-console-hidden'):
        check_player_console(program, folder, check == 'player-console')
    elif check in ('sixty', 'sixty-off'):
        check_sixty(program, folder, None)
    elif check in ('sixty-setting', 'sixty-setting-30'):
        check_sixty(program, folder, 60 if check == 'sixty-setting' else 30)
    elif check in ('capture', 'capture-white'):
        check_capture(program, folder, 100 if check == 'capture' else 1)
    elif check in ('draw-switches', 'draw-switches-ignored'):
        check_draw_switches(program, folder, check == 'draw-switches-ignored')
    elif check in ('hud-setting', 'hud-setting-off', 'hud-setting-test-run'):
        check_hud_setting(program, folder, check != 'hud-setting-off', check == 'hud-setting-test-run')
    elif check == 'no-screen':
        check_no_screen(program)
    elif check == 'no-archive':
        check_no_archive(program, folder)
    else:
        sys.exit(__doc__)
    finish()


if __name__ == '__main__':
    main()
