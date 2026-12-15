#!/usr/bin/env python3
"""Tests tools/n64_compare.py on small files of its own making, so it needs no ROM and no capture of the original game:
two that are the same must agree, and each mistake planted in the port's side must be named.

Usage: python3 tests/n64_compare/test.py TOOL FOLDER

The files go into FOLDER, which is emptied first; CMake gives it a folder in the build folder.
Exit code: 0 when every case went as it must, else 1.
"""
import os
import shutil
import struct
import subprocess
import sys
import zlib

MAN_SIZE, MEN = 0x358, 4
FRAMES = 5
ELSEWHERE = 0xFFFFFFFF  # what the port's log has for an address in the game's heap
# Some values of a man's record, of every width: the offset, the format and the value.
VALUES = ((0x014, 'i', 0x22), (0x080, 'H', 0x1234), (0x082, 'H', 1), (0x0A0, 'h', 2), (0x0A4, 'h', -3),
          (0x0E9, 'B', 0x18), (0x120, 'f', -180.25), (0x2E4, 'I', 0x8009FE70), (0x30A, 'H', 0xABCD), (0x340, 'I', 7))
g_failed = 0


def man_log(path, magic, order, frames=FRAMES, change=None, heap=0x801C1230):
    """change: (frame, man, offset, format, value) written over the usual value."""
    with open(path, 'wb') as f:
        f.write(magic + struct.pack(order + '2I', MAN_SIZE, MEN))
        for frame in range(1, frames + 1):
            seed = 0x0A6B99CD + frame
            if change is not None and change[:2] == (frame, 'seed'):
                seed += 1
            men = bytearray(MEN * MAN_SIZE)
            for man in range(MEN):
                for offset, kind, value in VALUES + ((0x348, 'I', heap), (0x0A2, 'h', frame)):
                    struct.pack_into(order + kind, men, man * MAN_SIZE + offset, value)
            if change is not None and change[0] == frame and change[1] != 'seed':
                _, man, offset, kind, value = change
                struct.pack_into(order + kind, men, man * MAN_SIZE + offset, value)
            f.write(struct.pack(order + '5I', 1, frame, seed, 2, 0) + men)


LIST = """# frame 30
# task 0 last 0
0 DC38000E @
m 00010000 00000000 00000001 00000000 00000000 00010000 00000000 00000001 00000000 00000000 00000000 00000000 00000000 \
00000000 00000000 00000000
0 01002004 @
v 0010 FFF0 0000 0000 0100 0200 FF00FF80
v 0011 FFF0 0000 0000 0100 0200 FF00FF80
0 DE000000 @
1 05000204 00000000
1 DF000000 00000000
0 DF000000 00000000
# task 1 last 1
0 FA000000 000000FE
0 DF000000 00000000
"""


def png(path, width, height, colour_at):
    raw = b''.join(b'\0' + b''.join(bytes(colour_at(x, y)) for x in range(width)) for y in range(height))

    def chunk(name, body):
        return struct.pack('>I', len(body)) + name + body + struct.pack('>I', zlib.crc32(name + body))
    with open(path, 'wb') as f:
        f.write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>2I5B', width, height, 8, 2, 0, 0, 0)) +
                chunk(b'IDAT', zlib.compress(raw)) + chunk(b'IEND', b''))


def picture(x, y):
    return (4 * x % 256, 8 * y % 256, 100)


def capture(folder, text, colour_at=None):
    """The port's window is 100x60, so the game's 4:3 picture in its middle is 80x60, twice the N64's 40x30 here."""
    os.makedirs(folder, exist_ok=True)
    with open(os.path.join(folder, 'dl_00030.txt'), 'w') as f:
        f.write(text)
    path = os.path.join(folder, 'port_00030.png')
    if os.path.exists(path):
        os.remove(path)
    if colour_at is not None:
        png(path, 100, 60, lambda x, y: colour_at((x - 10) // 2, y // 2) if 10 <= x < 90 else (255, 0, 255))


def expect(name, code, text, *arguments):
    global g_failed
    done = subprocess.run([sys.executable, '-B', sys.argv[1], *arguments], stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, text=True)
    ok = done.returncode == code and text in done.stdout
    print('%s: %s' % ('ok' if ok else 'FAIL', name))
    if not ok:
        print('expected exit code %d and "%s", got %d and\n%s' % (code, text, done.returncode, done.stdout))
        g_failed = 1


def expect_true(ok, name):
    global g_failed
    print('%s: %s' % ('ok' if ok else 'FAIL', name))
    g_failed |= not ok


def test_records():
    def check(name, code, text, **port):
        man_log('port.men', b'FMMENLG1', '<', **{'heap': ELSEWHERE, **port})
        expect(name, code, text, 'records', 'n64.bin', 'port.men')

    man_log('n64.bin', b'NMN64LS1', '>')
    check('the same match', 0, 'the same: 5 frames')
    check('another animation frame', 1, 'man 2 +0x0A4 animation frame     N64 0xFFFD (-3)',
          change=(4, 2, 0xA4, 'h', -2))
    check('the frames before a difference', 1, 'the 3 frames before it are the same', change=(4, 2, 0xA4, 'h', -2))
    check('another byte', 1, 'man 0 +0x0E9', change=(1, 0, 0xE9, 'B', 0x10))
    check('another float', 1, 'port 0xC3344001',
          change=(2, 1, 0x120, 'I', 0xC3344001))
    check('two halves stored as one word', 1, 'man 3 +0x080', change=(2, 3, 0x80, 'I', 0x12340001))
    check('another seed', 1, 'seed', change=(5, 'seed'))
    check('an address of a variable instead of the heap', 1, 'man 0 +0x348', heap=0x8009FE70)
    check('a match that ends too soon', 1, 'the N64 has 5 frames, the port 4', frames=4)
    expect('the two files in the wrong order', 2, 'does not start with', 'records', 'port.men', 'n64.bin')
    expect('a missing file', 77, 'is missing', 'records', 'n64.bin', 'none.men')


def test_frames():
    def check(name, code, text, lists=LIST, colour_at=picture, *options):
        capture('port', lists, colour_at)
        expect(name, code, text, 'frames', 'n64', 'port', *options)

    capture('n64', LIST)
    png(os.path.join('n64', 'fb_00030.png'), 40, 30, picture)
    check('the same frame', 0, '1 frames agree')
    check('the picture is the same', 0, '100.0% of the pixels')
    check('another flag of a vertex', 0, 'the unused flag of 1 vertices', LIST.replace('v 0010 FFF0 0000 0000',
                                                                                       'v 0010 FFF0 0000 ABCD'))
    check('another place of a vertex', 1, 'vertex of task 0', LIST.replace('v 0011', 'v 0012'))
    check('another brightness of a vertex', 1, 'vertex of task 0', LIST.replace('FF80\n0 DE', 'FF81\n0 DE'))
    check('another matrix', 1, 'matrix of task 0', LIST.replace('m 00010000', 'm 00010001'))
    check('another colour', 1, 'command of task 1', LIST.replace('000000FE', '000000FF'))
    check('another depth', 1, 'command of task 0', LIST.replace('1 05000204', '0 05000204'))
    check('a task too few', 1, 'the port 10', LIST[:LIST.index('# task 1')])
    # Of the 1200 pixels, 60 are 5%.
    check('few wrong pixels', 0, '95.0% of the pixels', LIST, lambda x, y: (0, 0, 0) if y < 1 or y < 2 and x < 20
          else picture(x, y))
    check('too many wrong pixels', 1, 'too few pixels', LIST, lambda x, y: (0, 0, 0) if y < 2 else picture(x, y))
    check('a picture that is a little darker', 0, '100.0% of the pixels', LIST,
          lambda x, y: [max(0, c - 32) for c in picture(x, y)])
    check('no picture', 1, 'port_00030.png is missing', LIST, None)
    check('no picture, and none is asked for', 0, '(without their pictures)', LIST, None, '--no-pictures')
    capture('port', LIST, picture)
    with open(os.path.join('port', 'port_00030.png'), 'rb') as f:
        before = f.read()
    expect("--out names the port's folder", 2, 'is one of the folders compared', 'frames', 'n64', 'port', '--out',
           'port')
    with open(os.path.join('port', 'port_00030.png'), 'rb') as f:
        expect_true(f.read() == before, "the port's picture stays as it is")
    with open(os.path.join('port', 'port_00030.png'), 'r+b') as f:
        f.truncate(60)
    expect('a broken picture', 2, 'the PNG is broken', 'frames', 'n64', 'port')
    capture('port', '', picture)
    expect('an empty list', 2, 'has no task', 'frames', 'n64', 'port')
    os.remove(os.path.join('port', 'dl_00030.txt'))
    expect('a frame that the port did not capture', 1, 'the port has no capture of it', 'frames', 'n64', 'port')
    expect('a missing folder', 77, 'is missing', 'frames', 'n64', 'none')


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    sys.argv[1] = os.path.abspath(sys.argv[1])
    folder = sys.argv[2]
    shutil.rmtree(folder, ignore_errors=True)
    os.makedirs(folder)
    os.chdir(folder)
    test_records()
    test_frames()
    sys.exit(g_failed)


if __name__ == '__main__':
    main()
