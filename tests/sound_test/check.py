#!/usr/bin/env python3
"""Plays a sample with the Sound Test (src/dev/sound_test.cpp) in a window run of the boot, through the window's console
(--window-commands), and looks for it in the run's sound (--sound-wav).

Usage: python3 tests/sound_test/check.py KIND FOLDER PROGRAM

KIND:
  play      two runs of the boot's first 600 frames, near whose end the game's first song starts. The second shows the
            window and plays sample 35 of the sound effects, which loops, from frame 300 until it is stopped at frame
            400. The program must say both. The game's own sound calls (--sound-log) must be the same in both runs.
            Their sound must be the same, sample for sample, up to frame 300 and after frame 400, and differ in
            between.
  silence   the control: the sample is played at volume 0. The check must fail.

The runs have settings, a save file and logs of their own in FOLDER, which is emptied first. LibUltraShip reads the
settings' folder ($SHIP_HOME) on Linux only, so this test is for Linux. Without the ROM the program ends with 77, which
CTest reports as skipped.
Exit code: 0 passed, 1 failed, 77 skipped.
"""
import array
import os
import shutil
import subprocess
import sys
import wave

EXIT_SKIP = 77

FRAMES = 600
PLAY_FRAME = 300
STOP_FRAME = 400
BANK = 1
SAMPLE = 35
# What the window gives a sample when the command names no more: the recorded note, and its starting values.
NOTE = 48
VOLUME = 100
PAN = 64
REVERB = 0

RETRACES_PER_FRAME = 2
SAMPLES_PER_RETRACE = 480
CHANNELS = 2
# The first frame takes fewer retraces, the sound is made a little ahead or behind, and a stop is heard for a moment.
SLACK_SAMPLES = 4 * SAMPLES_PER_RETRACE

failures = []


def expect(ok, what):
    print(f"{'ok' if ok else 'FAIL'}: {what}")
    if not ok:
        failures.append(what)


def run(program, folder, name, shown, commands):
    """One run; returns what it printed, its sound log and its sound's samples (left, right, left, ...)."""
    home = os.path.join(folder, f"{name}_home")
    os.makedirs(home)
    with open(os.path.join(home, "final-mutiny.cfg.json"), "w", encoding="utf-8") as settings:
        settings.write('{"CVars": {"gSoundTestShown": %d}}\n' % (1 if shown else 0))
    files = {kind: os.path.join(folder, f"{name}.{kind}") for kind in ("flash", "err", "log", "wav")}
    command = [program, "--dev-boot", str(FRAMES), "--full-speed", "--no-idle-randoms",
               "--save-file", files["flash"], "--error-log", files["err"],
               "--sound-log", files["log"], "--sound-wav", files["wav"]]
    if commands:
        command += ["--window-commands", commands]
    done = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace",
                          env=dict(os.environ, SHIP_HOME=home))
    sys.stdout.write(done.stdout)
    if done.returncode == EXIT_SKIP:
        sys.exit(EXIT_SKIP)
    expect(done.returncode == 0, f"run {name}: exit code {done.returncode}")
    if done.returncode != 0:
        sys.exit(1)
    with open(files["log"], encoding="utf-8") as log:
        sound_log = log.read()
    with wave.open(files["wav"], "rb") as sound:
        samples = array.array("h", sound.readframes(sound.getnframes()))
    return done.stdout, sound_log, samples


def differing_samples(first, second):
    """The places, in samples of one channel, where the two sounds differ."""
    return [i // CHANNELS for i, (a, b) in enumerate(zip(first, second)) if a != b]


def sample_of_frame(frame):
    return frame * RETRACES_PER_FRAME * SAMPLES_PER_RETRACE


def check(program, folder, volume):
    _, plain_log, plain = run(program, folder, "plain", False, None)
    commands = (f"{PLAY_FRAME} sound_test {BANK} {SAMPLE} {NOTE} {volume} {PAN} {REVERB}; "
                f"{STOP_FRAME} sound_test_stop")
    out, played_log, played = run(program, folder, "played", True, commands)

    lines = out.splitlines()
    plays = f"Sound Test: frame {PLAY_FRAME}: bank {BANK} sample {SAMPLE} plays at note {NOTE} (pitch 1.000)"
    expect(plays in lines, f"the program says: {plays}")
    stopped = f"Sound Test: frame {STOP_FRAME}: stopped"
    expect(stopped in lines, f"the program says: {stopped}")
    expect(len(plain_log) > 0 and plain_log == played_log, "the game's own sound calls are the same")
    expect(len(plain) > 0 and len(plain) == len(played), f"the sounds are as long ({len(plain) // CHANNELS} samples)")

    differ = differing_samples(plain, played)
    expect(len(differ) > 0, "the Sound Test's sample is in the sound" if differ else
           "the Sound Test's sample is not in the sound")
    if not differ:
        return
    print(f"the sounds differ in {len(differ)} places, from sample {differ[0]} to {differ[-1]}")
    expect(abs(differ[0] - sample_of_frame(PLAY_FRAME)) <= SLACK_SAMPLES,
           f"the first difference is at frame {PLAY_FRAME} (sample {sample_of_frame(PLAY_FRAME)})")
    expect(abs(differ[-1] - sample_of_frame(STOP_FRAME)) <= SLACK_SAMPLES,
           f"the last difference is at frame {STOP_FRAME} (sample {sample_of_frame(STOP_FRAME)})")


def main():
    if len(sys.argv) != 4 or sys.argv[1] not in ("play", "silence"):
        sys.exit(__doc__)
    kind, folder, program = sys.argv[1], os.path.abspath(sys.argv[2]), os.path.abspath(sys.argv[3])
    shutil.rmtree(folder, ignore_errors=True)
    os.makedirs(folder)
    check(program, folder, 0 if kind == "silence" else VOLUME)
    print("sound_test: FAILED" if failures else "sound_test: passed")
    sys.exit(1 if failures else 0)


if __name__ == "__main__":
    main()
