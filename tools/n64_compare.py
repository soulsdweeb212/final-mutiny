#!/usr/bin/env python3
"""Compares the developer match with the same match of the original game, run in the emulator Project64
(docs/GAME_CODE.md, "Comparing with the original game").

    python3 tools/n64_compare.py records N64_DIR/nm_men.bin PORT.men [--max N] [--frames N]
    python3 tools/n64_compare.py frames N64_DIR PORT_DIR [--max N] [--out DIR] [--no-pictures]

The script nm_lockstep.js plays the match in Project64 and writes N64_DIR: nm_men.bin, the records of the four men at
each frame; dl_NNNNN.txt, the display lists of frame NNNNN; fb_NNNNN.png, its picture at the N64's 480x240. The port
plays the same match with --no-idle-randoms: --men-log writes PORT.men, and --capture DIR --capture-frames LIST writes
dl_NNNNN.txt and, with a window, port_NNNNN.png into PORT_DIR.

records compares every byte of every man, the seed of the random numbers, how far the match is and the decision, frame
by frame. It prints the first frame where something differs with each field that differs there and its two values.

frames compares each frame that Project64 captured: every command of the display lists in order, every vertex, matrix
and viewport by its value, and the two pictures. Addresses are left out, because they differ between the machines. The
port's picture is cut to the game's 4:3 and averaged down to the N64's size; then 95% of the pixels must be within 32
of 255 of the N64's in each of red, green and blue.

Exit code: 0 when everything agrees, 1 for a difference, 2 for a file that cannot be used, 77 when a file or folder is
missing, so CTest reports a skipped test. It needs only Python 3.

Adapted from Turnbuckle Dive's tools/n64_compare.py (MIT, Copyright (c) 2026 soulsdweeb212).
"""
import argparse
import operator
import os
import re
import struct
import sys
import zlib

EXIT_SKIP = 77


def stop(message, code=2):
    print('n64_compare: ' + message, file=sys.stderr)
    sys.exit(code)


def load(path):
    if not os.path.exists(path):
        stop('%s is missing' % path, EXIT_SKIP)
    with open(path, 'rb') as f:
        return f.read()


# ---- The records of the men ----

MEN, MAN_SIZE = 4, 0x358
HEAD = 20  # the numbers before the records: match, frame, seed, phase, result

# How wide the values of a man's record are: from this offset on, up to the next row's. The decompilation's
# tools/port_layouts.py finds them in all uses of the record in the game's code, and checks that no byte is used in two
# widths. A wrong width here shows as a difference, because the port keeps each value in the PC's byte order.
WIDTHS = ((0x000, 4), (0x080, 2), (0x0C4, 4), (0x0C8, 2), (0x0E2, 1), (0x0FC, 4), (0x2EC, 1), (0x306, 2), (0x310, 4),
          (0x314, 1), (0x316, 2), (0x326, 1), (0x33C, 2), (0x340, 4), (MAN_SIZE, 0))
# These hold an address. The port's log has the N64's address for them, or this number for a block of the heap.
ADDRESSES = (0xC4, 0x2E4, 0x310, 0x344, 0x348, 0x34C, 0x350, 0x354)
ELSEWHERE = b'\xFF\xFF\xFF\xFF'
HEAP = (0x8016E000, 0x8038F800)
# Fields that hold a 32-bit float, as ranges, and the names of the fields whose meaning is known (tools/gdb/man.py).
FLOATS = ((0xFC, 0x108), (0x114, 0x2B0), (0x2B8, 0x2E4))
NAMES = {0x08: 'opponent', 0x0C: 'partner', 0x14: 'state', 0x18: 'step', 0x82: 'place', 0x9E: 'number',
         0xA0: 'wrestler', 0xA2: 'animation frames left', 0xA4: 'animation frame', 0xA6: 'animation', 0xAA: 'health',
         0xAC: 'health limit', 0xE9: 'role', 0x10C: 'angle', 0x120: 'body x', 0x124: 'body y', 0x128: 'body z',
         0x2B8: 'distance'}


def fields():
    """(offset, width) of every value of a record."""
    for (start, width), (end, _) in zip(WIDTHS, WIDTHS[1:]):
        for offset in range(start, end, width):
            yield offset, width


# Puts the bytes of four records of the PC into the N64's order.
TURNED = operator.itemgetter(*[man * MAN_SIZE + offset + width - 1 - i for man in range(MEN)
                               for offset, width in fields() for i in range(width)])


def read_log(path, magic, order):
    """(frame's head, men) for each frame of the first match."""
    data = load(path)
    if data[:8] != magic or struct.unpack_from(order + '2I', data, 8) != (MAN_SIZE, MEN):
        stop('%s does not start with %s and four men of 0x%X bytes' % (path, magic.decode(), MAN_SIZE))
    size = HEAD + MEN * MAN_SIZE
    frames = []
    for at in range(16, len(data) - size + 1, size):
        match, *head = struct.unpack_from(order + '5I', data, at)
        if match == 1:
            frames.append((tuple(head), data[at + HEAD:at + size]))
    if not frames:
        stop('%s has no frame' % path)
    return frames


def in_heap(raw):
    return HEAP[0] <= struct.unpack('>I', raw)[0] < HEAP[1]


def show(offset, raw):
    """A value for a person."""
    text = '0x' + raw.hex().upper()
    if any(first <= offset < last for first, last in FLOATS):
        return '%s (%g)' % (text, struct.unpack('>f', raw)[0])
    return '%s (%d)' % (text, int.from_bytes(raw, 'big', signed=True))


def differences(n64, port):
    """(what, the N64's value, the port's) of everything that differs in a frame."""
    found = []
    for what, a, b in zip(('frame', 'seed', 'phase', 'result'), n64[0], port[0]):
        if a != b:
            found.append((what, '0x%08X' % a, '0x%08X' % b))
    men = bytes(TURNED(port[1]))
    if men == n64[1]:
        return found
    for man in range(MEN):
        for offset, width in fields():
            at = man * MAN_SIZE + offset
            a, b = n64[1][at:at + width], men[at:at + width]
            if a == b or offset in ADDRESSES and b == ELSEWHERE and in_heap(a):
                continue
            name = ' ' + NAMES[offset] if offset in NAMES else ''
            found.append(('man %d +0x%03X%s' % (man, offset, name), show(offset, a), show(offset, b)))
    return found


def records(args):
    n64 = read_log(args.n64, b'NMN64LS1', '>')
    port = read_log(args.port, b'FMMENLG1', '<')
    if args.frames:
        n64, port = n64[:args.frames], port[:args.frames]
    print('%d frames from Project64, %d from the port' % (len(n64), len(port)))
    for i, (a, b) in enumerate(zip(n64, port)):
        found = differences(a, b)
        if found:
            print('the first difference is at frame %d, with %d values:' % (a[0][0], len(found)))
            for what, x, y in found[:args.max]:
                print('    %-32s N64 %-28s port %s' % (what, x, y))
            if len(found) > args.max:
                print('    ... and %d more' % (len(found) - args.max))
            print('the %d frames before it are the same' % i)
            return 1
    count = min(len(n64), len(port))
    if len(n64) != len(port):
        print('the same for %d frames, but then one match goes on: the N64 has %d frames, the port %d'
              % (count, len(n64), len(port)))
        return 1
    print('the same: %d frames, every byte of the four men, the seed, the phase and the decision' % count)
    return 0


# ---- The display lists ----

def read_lists(path):
    """The lines of a capture, with one for the start of each task, and the flags of its vertices. Nothing reads a
    vertex's flag, neither the N64's graphics code nor the port's. The game leaves it unset in the ropes, so there it is
    whatever the memory held before. So the flags are compared apart from the rest and only counted."""
    lines, flags = [], []
    for line in load(path).decode('ascii', 'replace').splitlines():
        if line.startswith('# task') or line and not line.startswith('#'):
            words = line.upper().split()
            if words[0] == 'V' and len(words) == 8:
                flags.append(words[4])
                words[4] = '-'
            lines.append(' '.join(words))
    if not any(line.startswith('# TASK') for line in lines):
        stop('%s has no task' % path)
    return lines, flags


def kind(line):
    return {'V': 'vertex', 'M': 'matrix', 'P': 'viewport', '#': 'task'}.get(line[:1], 'command')


def compare_lists(n64, port, most):
    """Prints how the two lists differ. Returns whether they agree."""
    (n64, flags), (port, port_flags) = n64, port
    counts = {}
    for line in n64:
        counts[kind(line)] = counts.get(kind(line), 0) + 1
    print('    display lists: ' + ', '.join('%d %s' % (counts.get(k, 0), v) for k, v in (
        ('task', 'tasks'), ('command', 'commands'), ('vertex', 'vertices'), ('matrix', 'matrices'),
        ('viewport', 'viewports'))), end='')
    wrong = [i for i, (a, b) in enumerate(zip(n64, port)) if a != b]
    if not wrong and len(n64) == len(port):
        unset = sum(1 for a, b in zip(flags, port_flags) if a != b)
        print(': the same' + (' (but for the unused flag of %d vertices)' % unset if unset else ''))
        return True
    print('; %d lines differ, and the N64 has %d lines, the port %d' % (len(wrong), len(n64), len(port)))
    task = -1
    shown = 0
    for i, a in enumerate(n64):
        task += kind(a) == 'task'
        b = port[i] if i < len(port) else '(nothing)'
        if a != b and shown < most:
            shown += 1
            print('        line %d, %s of task %d:\n            N64  %s\n            port %s'
                  % (i + 1, kind(a), task, a, b))
    return False


# ---- The pictures ----

def read_png(path):
    """(width, height, rows of RGB bytes) of a PNG with 8 bits for each of red, green and blue, with or without
    alpha."""
    try:
        return decode_png(path)
    except (zlib.error, struct.error, IndexError, ValueError) as error:
        stop('%s: the PNG is broken (%s)' % (path, error))


def decode_png(path):
    data = load(path)
    if data[:8] != b'\x89PNG\r\n\x1a\n':
        stop('%s is no PNG' % path)
    at, packed, width, height, size = 8, b'', 0, 0, 0
    while at + 8 <= len(data):
        length, name = struct.unpack_from('>I4s', data, at)
        body = data[at + 8:at + 8 + length]
        if name == b'IHDR':
            width, height, depth, colour, _, _, interlace = struct.unpack('>2I5B', body)
            if depth != 8 or colour not in (2, 6) or interlace:
                stop('%s: only PNGs with 8 bits for each colour and without interlacing can be read' % path)
            size = 3 if colour == 2 else 4
        elif name == b'IDAT':
            packed += body
        at += 12 + length
    raw = zlib.decompress(packed)
    stride = width * size
    if size == 0 or width == 0 or height == 0 or len(raw) < height * (stride + 1):
        stop('%s: the PNG has no picture, or less of it than its size says' % path)
    rows, above = [], bytearray(stride)
    for y in range(height):
        method = raw[y * (stride + 1)]
        line = bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        if method == 2:
            line = bytearray((a + b) & 0xFF for a, b in zip(line, above))
        elif method != 0:
            for x in range(stride):
                a = line[x - size] if x >= size else 0
                b = above[x]
                c = above[x - size] if x >= size else 0
                if method == 1:
                    line[x] = (line[x] + a) & 0xFF
                elif method == 3:
                    line[x] = (line[x] + (a + b) // 2) & 0xFF
                else:
                    p = a + b - c
                    pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                    line[x] = (line[x] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 0xFF
        above = line
        if size == 4:
            rgb = bytearray(3 * width)
            rgb[0::3], rgb[1::3], rgb[2::3] = line[0::4], line[1::4], line[2::4]
            line = rgb
        rows.append(bytes(line))
    return width, height, rows


def write_png(path, width, height, rows):
    def chunk(name, body):
        return struct.pack('>I', len(body)) + name + body + struct.pack('>I', zlib.crc32(name + body) & 0xFFFFFFFF)
    with open(path, 'wb') as f:
        f.write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>2I5B', width, height, 8, 2, 0, 0, 0)) +
                chunk(b'IDAT', zlib.compress(b''.join(b'\0' + row for row in rows))) + chunk(b'IEND', b''))


def shrink(width, height, rows, to_width, to_height):
    """The 4:3 picture in the middle of the window, averaged down to another size."""
    across = min(width, height * 4 // 3)
    down = across * 3 // 4
    left, top = (width - across) // 2, (height - down) // 2
    if across < to_width or down < to_height:
        stop("the port's picture of %dx%d is smaller than the N64's" % (width, height))
    edges = [left + x * across // to_width for x in range(to_width + 1)]
    out = []
    for y in range(to_height):
        lines = rows[top + y * down // to_height:top + (y + 1) * down // to_height]
        sums = [list(map(sum, zip(*(line[k::3] for line in lines)))) for k in range(3)]  # each column's, by colour
        row = bytearray()
        for a, b in zip(edges, edges[1:]):
            count = len(lines) * (b - a)
            row += bytes((2 * sum(colour[a:b]) + count) // (2 * count) for colour in sums)
        out.append(bytes(row))
    return out


def compare_pictures(n64_path, port_path, name, args):
    """Prints how far the two pictures are apart. Returns whether they are within the limits."""
    width, height, n64 = read_png(n64_path)
    port = shrink(*read_png(port_path), width, height)
    far = []
    for a, b in zip(n64, port):
        line = [abs(x - y) for x, y in zip(a, b)]
        far.append(bytes(max(line[x:x + 3]) for x in range(0, 3 * width, 3)))
    sorted_far = sorted(b''.join(far))
    share = sum(1 for v in sorted_far if v <= args.tolerance) / len(sorted_far)
    ok = share >= args.share / 100
    print('    picture: %.1f%% of the pixels within %d of 255; median %d, 99th percentile %d%s' % (
        100 * share, args.tolerance, sorted_far[len(sorted_far) // 2], sorted_far[len(sorted_far) * 99 // 100],
        '' if ok else ': too few pixels (%g%% are needed)' % args.share))
    if args.out:
        os.makedirs(args.out, exist_ok=True)
        write_png(os.path.join(args.out, 'n64_%s.png' % name), width, height, n64)
        write_png(os.path.join(args.out, 'port_%s.png' % name), width, height, port)
        write_png(os.path.join(args.out, 'far_%s.png' % name), width, height,
                  [bytes(min(255, 4 * v) for v in row for _ in range(3)) for row in far])
    return ok


def frames(args):
    for folder in (args.n64, args.port):
        if not os.path.isdir(folder):
            stop('%s is missing' % folder, EXIT_SKIP)
    if args.out and os.path.realpath(args.out) in (os.path.realpath(args.n64), os.path.realpath(args.port)):
        stop('--out %s is one of the folders compared, whose pictures it would write over' % args.out)
    names = sorted(m.group(1) for m in (re.fullmatch(r'dl_(\d{5})\.txt', f) for f in os.listdir(args.n64)) if m)
    if not names:
        stop('%s has no dl_NNNNN.txt' % args.n64)
    bad = []
    for name in names:
        print('frame %d' % int(name))
        path = os.path.join(args.port, 'dl_%s.txt' % name)
        if not os.path.exists(path):
            print('    the port has no capture of it')
            bad.append(name)
            continue
        ok = compare_lists(read_lists(os.path.join(args.n64, 'dl_%s.txt' % name)), read_lists(path), args.max)
        if not args.no_pictures:
            pair = [os.path.join(args.n64, 'fb_%s.png' % name), os.path.join(args.port, 'port_%s.png' % name)]
            missing = [p for p in pair if not os.path.exists(p)]
            for p in missing:
                print('    picture: %s is missing' % os.path.basename(p))
            ok = not missing and compare_pictures(*pair, name, args) and ok
        if not ok:
            bad.append(name)
    if bad:
        print('%d of %d frames differ: %s' % (len(bad), len(names), ', '.join(str(int(n)) for n in bad)))
        return 1
    print('%d frames agree%s' % (len(names), ' (without their pictures)' if args.no_pictures else ''))
    return 0


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    commands = parser.add_subparsers(dest='command', required=True)
    r = commands.add_parser('records', help='the men at every frame')
    r.add_argument('n64', metavar='N64_FILE')
    r.add_argument('port', metavar='PORT_FILE')
    r.add_argument('--max', type=int, default=20, help='how many values of a frame to print (default: %(default)s)')
    r.add_argument('--frames', type=int, default=0, help='compare only the first N frames')
    f = commands.add_parser('frames', help='the display lists and pictures of single frames')
    f.add_argument('n64', metavar='N64_DIR')
    f.add_argument('port', metavar='PORT_DIR')
    f.add_argument('--max', type=int, default=8, help='how many different lines of a frame to print')
    f.add_argument('--no-pictures', action='store_true', help='only the display lists')
    f.add_argument('--tolerance', type=int, default=32, help='how far a colour may be off, of 255')
    f.add_argument('--share', type=float, default=95, help='the percentage of pixels that must be within that')
    f.add_argument('--out', metavar='DIR', help='write both pictures at the same size and their difference into DIR, '
                   'another folder than the two compared')
    args = parser.parse_args()
    return records(args) if args.command == 'records' else frames(args)


if __name__ == '__main__':
    sys.exit(main())
