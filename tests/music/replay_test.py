#!/usr/bin/env python3
"""The port's music player against a recording of the original game (tests/music/replay.c, tools/sound_compare.py).

The recording is made in Project64 with the notes' nm_sound.js and stays outside the repository (it holds sound made
from the ROM); the test runs when the environment variable FM_SOUND_RECORDING names its folder, and is skipped (exit
code 77) otherwise. It plays the recording's game calls on the port's player and requires every answer and every
synthesizer call to be the original's. With --sound (a build with the synthesizer) it also makes the sound in the
recording's own audio frames and requires it to be alike the recording's (tools/sound_compare.py: every stretch of 5
seconds alike above 0.98, its level within 0.5 dB).

Usage: replay_test.py MUSIC_REPLAY [--sound | --fault pitch]. The control --fault pitch writes one pitch off: the test
must fail. Exit code: 0 the same, 1 a difference, 77 no recording.
"""
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
COMPARE = os.path.join(HERE, '..', '..', 'tools', 'sound_compare.py')


def main():
    options = sys.argv[2:]
    if len(sys.argv) < 2 or options not in ([], ['--sound'], ['--fault', 'pitch']):
        print('usage: replay_test.py MUSIC_REPLAY [--sound | --fault pitch]', file=sys.stderr)
        return 2
    sound = options == ['--sound']
    recording = os.environ.get('FM_SOUND_RECORDING')
    if not recording or not os.path.exists(os.path.join(recording, 'calls.txt')):
        print('replay_test: no recording (set FM_SOUND_RECORDING to a folder of nm_sound.js); skipped')
        return 77
    with tempfile.TemporaryDirectory() as folder:
        out = os.path.join(folder, 'port_calls.txt')
        wav = os.path.join(folder, 'port_audio.wav')
        replay = subprocess.run([sys.argv[1]] + (['--sound', wav] if sound else options) + [recording, out])
        if replay.returncode != 0:
            print('replay_test: FAIL: music_replay stopped')
            return 1
        audio = ['--audio', wav] if sound else ['--no-audio']
        compare = subprocess.run([sys.executable, COMPARE, recording, '--port', out] + audio)
    if compare.returncode != 0:
        print('replay_test: FAIL: the player differs from the original')
        return 1
    print('replay_test: the player answers and plays as the original')
    return 0


if __name__ == '__main__':
    sys.exit(main())
