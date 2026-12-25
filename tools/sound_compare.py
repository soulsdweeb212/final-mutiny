#!/usr/bin/env python3
"""Compares the port's music player and sound with the original game's (docs/GAME_CODE.md, "The sound").

The recording DIR is made in Project64 with the notes' nm_sound.js: calls.txt (the game's libmus calls 'a' and their
answers 'r', libmus's synthesizer calls 's', the audio buffers 'b', each with the number of player ticks so far) and
audio.raw. The port writes its own side:
- music_replay DIR DIR/port_calls.txt plays the recording's game calls on the port's player, each between the same two
  ticks; the player's answers and synthesizer calls must then be the original's, line for line;
- final-mutiny --dev-boot ... --sound-log FILE logs the game's calls and answers on the PC, each with its frame; with
  --game FILE the game's calls are compared frame by frame (the PC's frame less FRAME_OFFSET, as tests/dev_boot/route.py
  counts them), which shows that the game asks the same and is answered the same at the same frames;
- port_audio.raw (16-bit stereo in the PC's order, 28800 Hz, raw or WAV), when the port makes sound (music_replay
  --sound WAV makes it in the recording's own audio frames, so the two line up sample for sample): the two lined up,
  and for each stretch of 5 seconds the loudness of each and how alike they are (1.0 the same); the same means every
  stretch alike above 0.98 and its level within 0.5 dB.

Usage: tools/sound_compare.py DIR [--port FILE] [--game FILE] [--audio FILE | --no-audio] [--wav] [--show N]
Exit code: 0 all compared parts the same (the sound: alike), 1 a difference.

Adapted in part from Turnbuckle Dive's tools/sound_compare.py (MIT, Copyright (c) 2026 soulsdweeb212).
"""
import argparse
import array
import math
import os
import sys
import wave

RATE = 28800
FRAME_OFFSET = 671  # a PC frame of the developer boot's route is the original's + 670, counted from 1
MENUS_FRAME = 3497  # the original's frame of overlay 3's load, from which both take the same frames
NAME_ONLY = ('MusStartSong', 'MusPtrBankInitialize', 'MusFxBankInitialize', 'MusFxBankSetSingle',
             'MusFxBankSetPtrBank', 'MusInitialize')


def read_lines(path, kinds):
    with open(path) as f:
        for line in f:
            parts = line.split()
            if parts and parts[0] in kinds:
                yield parts


def compare_synth(original_path, port_path, show):
    """The 's' lines grouped by tick, and the 'r' lines in order."""
    def synth(path):
        ticks = {}
        for parts in read_lines(path, ('s',)):
            ticks.setdefault(int(parts[1]), []).append(' '.join(parts[2:]))
        return ticks

    def answers(path):
        return [(int(p[1]), ' '.join(p[3:])) for p in read_lines(path, ('r',))]

    ok = True
    a, b = synth(original_path), synth(port_path)
    last = min(max(a, default=0), max(b, default=0))
    total = same = shown = 0
    for tick in sorted(set(a) | set(b)):
        if tick > last:
            break
        x, y = a.get(tick, []), b.get(tick, [])
        total += max(len(x), len(y))
        for i in range(max(len(x), len(y))):
            p = x[i] if i < len(x) else '(none)'
            q = y[i] if i < len(y) else '(none)'
            if p == q:
                same += 1
            elif shown < show:
                print(f'  tick {tick}: original {p!r}, port {q!r}')
                shown += 1
    print(f'synthesizer calls: {same} of {total} the same (ticks 1 to {last})')
    ok &= same == total
    x, y = answers(original_path), answers(port_path)
    n = min(len(x), len(y))
    same = sum(1 for i in range(n) if x[i] == y[i])
    for i in [i for i in range(n) if x[i] != y[i]][:show]:
        print(f'  answer {i}: original {x[i]}, port {y[i]}')
    print(f'answers to the game: {same} of {n} the same' + ('' if len(x) == len(y) else f' ({len(x)} and {len(y)})'))
    ok &= same == n and len(x) == len(y)
    return ok


def compare_game(original_path, port_path, show, first):
    """The game's calls ('a') and answers ('r') by frame, from the original's frame `first` on (overlay 3's load:
    before it the logos and the intro take other times in Project64): the PC's log has the recording's lines, its
    ticks its own; a song is named by its address and a bank by its name in the recording, so only the
    call's name is compared for those."""
    def calls(path, offset):
        out = []
        for parts in read_lines(path, ('a', 'r')):
            frame = int(parts[2]) - offset
            words = parts[3:]
            if parts[0] == 'a' and words[0] in NAME_ONLY:
                words = words[:1]
            out.append((frame, parts[0] + ' ' + ' '.join(words)))
        return out

    x = [c for c in calls(original_path, 0) if c[0] >= first]
    y = [c for c in calls(port_path, FRAME_OFFSET) if c[0] >= first]
    last = min(x[-1][0] if x else 0, y[-1][0] if y else 0)
    x = [c for c in x if c[0] <= last]
    y = [c for c in y if c[0] <= last]
    same = 0
    shown = 0
    for i in range(max(len(x), len(y))):
        p = x[i] if i < len(x) else None
        q = y[i] if i < len(y) else None
        if p == q:
            same += 1
        elif shown < show:
            print(f'  call {i}: original {p}, port {q}')
            shown += 1
    print(f"the game's calls and answers from frame {first} to {last}: {same} of {max(len(x), len(y))} the same, at "
          f"the same frames")
    return same == len(x) == len(y)


def read_raw(path, big_endian):
    """16-bit samples: a raw file, or a WAV file's data (the port's --sound-wav and music_replay --sound)."""
    data = array.array('h')
    with open(path, 'rb') as f:
        raw = f.read()
    if raw[:4] == b'RIFF':
        raw = raw[raw.index(b'data') + 8:]
    data.frombytes(raw[:len(raw) // 2 * 2])
    if big_endian != (sys.byteorder == 'big'):
        data.byteswap()
    return data


def mono(stereo):
    return [(stereo[2 * i] + stereo[2 * i + 1]) / 2 for i in range(len(stereo) // 2)]


def first_sound(samples, level=200):
    for i, v in enumerate(samples):
        if abs(v) > level:
            return i
    return -1


def best_offset(a, b, around, span=4096, search=2048):
    """The shift of b against a (b[i + shift] ~ a[i]) that matches them best near sample `around` of a."""
    best, best_score = 0, -1.0
    seg = a[around:around + span]
    for shift in range(-search, search + 1):
        start = around + shift
        if start < 0 or start + span > len(b):
            continue
        other = b[start:start + span]
        num = sum(x * y for x, y in zip(seg, other))
        den = math.sqrt(sum(x * x for x in seg) * sum(y * y for y in other)) or 1.0
        if num / den > best_score:
            best, best_score = shift, num / den
    return best, best_score


def compare_audio(directory, port_path, write_wav):
    a = read_raw(os.path.join(directory, 'audio.raw'), True)
    b = read_raw(port_path, False)
    ma, mb = mono(a), mono(b)
    sa, sb = first_sound(ma), first_sound(mb)
    if sa < 0 or sb < 0:
        print('sound: one of the recordings is silent')
        return False
    coarse = sb - sa
    shift, score = best_offset(ma, mb[coarse:] if coarse >= 0 else [0.0] * -coarse + mb, sa)
    offset = coarse + shift
    print(f'sound: the port is {offset} samples ({offset / RATE * 1000:.1f} ms) after the original '
          f'(match {score:.3f} where the sound starts)')
    step = RATE * 5
    print('  from   original   port    level   alike')
    start = sa
    alike = []
    while start + step <= len(ma) and start + offset + step <= len(mb):
        x = ma[start:start + step]
        y = mb[start + offset:start + offset + step]
        rx = math.sqrt(sum(v * v for v in x) / step)
        ry = math.sqrt(sum(v * v for v in y) / step)
        num = sum(p * q for p, q in zip(x, y))
        den = math.sqrt(sum(p * p for p in x) * sum(q * q for q in y)) or 1.0
        if rx == 0 and ry == 0:
            print(f'  {start / RATE:5.1f}s        0        0   (both silent)')
        else:
            level = 20 * math.log10(ry / rx) if rx > 0 and ry > 0 else float('nan')
            print(f'  {start / RATE:5.1f}s {rx:8.0f} {ry:8.0f} {level:+6.1f} dB {num / den:6.3f}')
            alike.append((num / den, abs(level) if rx > 0 and ry > 0 else 99.0))
        start += step
    if write_wav:
        n = min(len(a) // 2 - sa, len(b) // 2 - sa - offset)
        for name, data, first in (('original.wav', a, sa), ('port.wav', b, sa + offset)):
            with wave.open(os.path.join(directory, name), 'wb') as w:
                w.setnchannels(2)
                w.setsampwidth(2)
                w.setframerate(RATE)
                part = array.array('h', data[2 * first:2 * (first + n)])
                if sys.byteorder == 'big':
                    part.byteswap()
                w.writeframes(part.tobytes())
        print(f'wrote original.wav and port.wav ({n / RATE:.1f} s each, lined up) to {directory}')
    if alike:
        print(f'sound: alike {min(a for a, _ in alike):.4f} at the least, level within {max(l for _, l in alike):.2f} dB')
    return bool(alike) and min(a for a, _ in alike) > 0.98 and max(l for _, l in alike) < 0.5


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('dir')
    parser.add_argument('--port', help="music_replay's output (default DIR/port_calls.txt)")
    parser.add_argument('--game', help="the PC's --sound-log, to compare the game's calls frame by frame")
    parser.add_argument('--audio', help='the port\'s sound (default DIR/port_audio.raw, when it exists)')
    parser.add_argument('--from', dest='first', type=int, default=MENUS_FRAME,
                        help="--game: the original's first frame compared (default: overlay 3's load)")
    parser.add_argument('--no-audio', action='store_true', help='leave the sound out')
    parser.add_argument('--wav', action='store_true', help='write original.wav and port.wav, lined up')
    parser.add_argument('--show', type=int, default=20, help='how many differences to print')
    args = parser.parse_args()
    original = os.path.join(args.dir, 'calls.txt')
    ok = True
    port = args.port or os.path.join(args.dir, 'port_calls.txt')
    if os.path.exists(port):
        ok &= compare_synth(original, port, args.show)
    if args.game:
        ok &= compare_game(original, args.game, args.show, args.first)
    audio = args.audio or os.path.join(args.dir, 'port_audio.raw')
    if os.path.exists(audio) and not args.no_audio:
        ok &= compare_audio(args.dir, audio, args.wav)
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main())
