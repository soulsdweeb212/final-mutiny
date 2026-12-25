#!/usr/bin/env python3
"""Draws packaging/final-mutiny.png, the AppImage's icon: a wrestling ring seen from the front (posts, three ropes, the
apron), the port's own picture with nothing from the game. Python's standard library only.

    python3 packaging/make_icon.py packaging/final-mutiny.png
"""
import struct
import sys
import zlib

SIZE = 256
CORNER_RADIUS = 40
BACKGROUND = (32, 40, 60, 255)
POST = (208, 208, 208, 255)
ROPES = ((208, 48, 48, 255), (240, 240, 240, 255), (48, 80, 208, 255))
APRON = (90, 100, 120, 255)
MAT = (232, 232, 224, 255)


def inside_rounded_square(x, y):
    nearest_x = min(max(x, CORNER_RADIUS), SIZE - 1 - CORNER_RADIUS)
    nearest_y = min(max(y, CORNER_RADIUS), SIZE - 1 - CORNER_RADIUS)
    return (x - nearest_x) ** 2 + (y - nearest_y) ** 2 <= CORNER_RADIUS ** 2


def colour_at(x, y):
    if not inside_rounded_square(x, y):
        return (0, 0, 0, 0)
    left_post = 44 <= x < 60
    right_post = 196 <= x < 212
    if (left_post or right_post) and 52 <= y < 196:
        return POST
    for rope_index, rope_y in enumerate((84, 116, 148)):
        if 60 <= x < 196 and rope_y <= y < rope_y + 8:
            return ROPES[rope_index]
    if 36 <= x < 220 and 196 <= y < 204:
        return MAT
    if 36 <= x < 220 and 204 <= y < 224:
        return APRON
    return BACKGROUND


def png_chunk(kind, data):
    body = kind + data
    return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body))


def main():
    if len(sys.argv) != 2:
        sys.exit("usage: make_icon.py OUTPUT.png")
    rows = bytearray()
    for y in range(SIZE):
        rows.append(0)  # filter type 0: the row's bytes as they are
        for x in range(SIZE):
            rows.extend(colour_at(x, y))
    header = struct.pack(">IIBBBBB", SIZE, SIZE, 8, 6, 0, 0, 0)  # 8 bits a channel, RGBA
    png = b"\x89PNG\r\n\x1a\n" + png_chunk(b"IHDR", header) + png_chunk(b"IDAT", zlib.compress(bytes(rows), 9)) \
        + png_chunk(b"IEND", b"")
    with open(sys.argv[1], "wb") as f:
        f.write(png)


main()
