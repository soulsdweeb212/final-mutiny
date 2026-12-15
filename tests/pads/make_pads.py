#!/usr/bin/env python3
"""Writes a pad file of plain inputs for the developer match's --replay-pads (src/dev/dev_pads.h says what is in one):
controller 1 moves its stick and presses a button now and then, as a player who does not look at the screen would. The
records are for any frame, so the file fits every match. Nothing in it comes from the game.

Usage: python3 tests/pads/make_pads.py FILE READS SEED [--change OFFSET]

--change OFFSET writes the file with the byte at OFFSET changed (all its bits turned over), for the tests' controls.
It needs only Python 3.
"""
import argparse
import struct

ANY_FRAME = 0xFFFFFFFF
PLUGGED = 0xF  # all four controllers, as without a window
PRESSES = (0x8000, 0x8000, 0x4000, 0x4000, 0x0010, 0x0020, 0x0008, 0x0004, 0x0002, 0x0001)  # never Start, never two
DIRECTIONS = ((0, 0), (0, 80), (56, 56), (80, 0), (56, -56), (0, -80), (-56, -56), (-80, 0), (-56, 56))


def main():
    parser = argparse.ArgumentParser(description='Writes a pad file of plain inputs.')
    parser.add_argument('file')
    parser.add_argument('reads', type=int)
    parser.add_argument('seed', type=int)
    parser.add_argument('--change', type=int, default=-1, metavar='OFFSET')
    args = parser.parse_args()

    state = args.seed or 1
    def random():
        nonlocal state
        state = (state * 1103515245 + 12345) & 0xFFFFFFFF
        return state >> 8

    data = bytearray(b'FMPADS01')
    stick = (0, 0)
    hold = 0
    for _ in range(args.reads):
        if hold == 0:
            stick = DIRECTIONS[random() % len(DIRECTIONS)]
            hold = 10 + random() % 31
        hold -= 1
        buttons = PRESSES[random() % len(PRESSES)] if random() % 10 == 0 else 0
        data += struct.pack('<IB3x', ANY_FRAME, PLUGGED)
        data += struct.pack('<Hbb', buttons, stick[0], stick[1]) + bytes(12)
    if args.change >= 0:
        data[args.change] ^= 0xFF
    with open(args.file, 'wb') as f:
        f.write(data)


if __name__ == '__main__':
    main()
