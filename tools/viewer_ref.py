#!/usr/bin/env python3
"""Computes, from your ROM, what the viewer's --check compares its pictures with (docs/VIEWER.md), and writes it to a
JSON file in the build folder.

It is a second, separate reader of the same data, written in Python from the formats, like tools/res_digest.py, whose
resource reader it uses: the mesh format (vertices and triangles), the textures and palettes of models and effect
sprites (CI4 and CI8 texels, RGBA16 palettes, and the IA16 palettes the game makes for its sprites), and the TEX picture
format. It shares no code with the game's C. For each of the check's subjects it works out the colour every pixel of
the viewer's frame must have, the way the N64 draws it: the model, from all its parts and seen from two opposite sides,
and the effect sprite, from where the viewer's camera puts their vertices and the texel each pixel shows; the picture
from the tiles the game draws it in. For each part of the model it also writes the vertices and triangles its mesh
holds, which the check compares with the ones the game's functions build, and for the model the camera it placed, which
the check compares with the viewer's.

Usage, from the repository folder, with the build folder of the preset you use:
    python3 tools/viewer_ref.py [ROM] --out build/debug/viewer_ref.json [--model MESH TEX PAL [MESH TEX PAL ...]]
                                [--angle DEG] [--sprite TEX PAL] [--picture ID] [--wrong-picture ID]

--wrong-picture writes a wrong reference on purpose, for the test that the check fails on one
(viewer_check_detects_change): the picture's id and place are those of --picture, but its pixels are those of the
picture given here, drawn in the same place.

ROM is your ROM in any byte order; it goes before --model, which takes every id that follows it, three for each part.
Without it, the tool uses $FM_ROM, else baserom.z64 in the current folder, else the file given with --or-rom (CMake
gives the decompilation's baserom.z64), and exits with code 77 when there is none, which CTest reports as skipped. The
file it writes holds data decoded from the game, so --out must name a file in the build folder, which git ignores;
never commit it.

Adapted from Turnbuckle Dive's tools/viewer_ref.py (MIT, Copyright (c) 2026 soulsdweeb212), with No Mercy's subjects,
its meshes' second vertex form, models shaded by their vertex colours and drawn without a depth buffer, and the IA16
palettes the game makes for its effect sprites.
"""
import argparse
import hashlib
import json
import math
import os
import pathlib
import struct
import sys

# Importing res_digest would otherwise leave a __pycache__ folder in tools/, inside the repository.
sys.dont_write_bytecode = True
import res_digest  # noqa: E402

EXIT_SKIP = 77

# The game's picture: 480x240 pixels, shown at 4:3.
WIDTH, HEIGHT = 480, 240
# The background of the viewer's frames (fm::kBackgroundR, G and B in src/frame.h), in 8 bits per channel. In the
# reference, -1 stands for a pixel where the background shows.
BACKGROUND = (16, 24, 72)

# The subjects the viewer's --check draws unless told otherwise:
# - a corner of the ring, from the three parts the game's func_8001B548 builds it from, each a mesh, its texture and its
#   palette: the meshes of its table D_800500A0 and the palettes of D_800500B0, each texture the id after its palette.
#   It is turned -60 degrees, and then the other way (120 degrees), so that every triangle the camera saw from behind
#   faces it once;
# - an effect sprite of kind 6, one frame of the sprite animations the game plays in a match: the texture and palette
#   that the game's func_80023E9C loads into its sixth sprite slot (0x10AF + 5 and 0x10A2 + 5), which kind 6 uses;
# - the TEX picture 0x458A, 320x240 with 256 colours.
MODEL = ((0x54B, 0x7F8, 0x7F7), (0x54C, 0x7FA, 0x7F9), (0x54D, 0x7FC, 0x7FB))
ANGLE = -60.0
SPRITE = (0x10B4, 0x10A7)
SPRITE_KIND = 6
PICTURE = 0x458A
# The most parts a model may have, as in the viewer (kMaxModelParts): the ring's four corners of three parts each are
# twelve of the game's model records (func_8001B548).
MAX_PARTS = 12

# The viewer's camera (viewer/main.cpp, FitCamera): the ball around the model is 2 * FIT picture pixels high.
FIT = 100.0

# The effect sprite's four vertices, as the game's func_80023E9C makes them with func_8001072C: x and y, then s and t in
# 1/32 texel; z is 0. The game's func_8002365C draws them as two triangles.
SPRITE_VERTICES = ((-40, -40, 16, 1008), (40, -40, 1007, 1008), (-40, 40, 16, 15), (40, 40, 1007, 15))
SPRITE_TRIANGLES = ((0, 1, 2), (2, 1, 3))

# The effect sprites' colours: four tables in the game's main data, one byte per kind of sprite in each (red, green,
# blue, alpha; D_80052CC4, D_80052CCC, D_80052CD4 and D_80052CDC in the decompilation), which the game's func_8002365C
# sets as the primitive colour. The N64 copies the main segment from ROM 0x1060 to 0x80000460, so a main address less
# 0x7FFFF400 is its ROM offset.
SPRITE_COLOUR_TABLES = (0x80052CC4, 0x80052CCC, 0x80052CD4, 0x80052CDC)
MAIN_ROM = 0x7FFFF400

# How exact the reference is. The check reads each picture pixel back from the framebuffer pixel that holds its
# middle (fm::Picture::At); with a framebuffer of at least 960x480 pixels, which the check requires, that pixel's own
# middle is at most 0.25 picture pixels away. SAMPLE adds a margin for the GPU's rounding of positions, TEXEL_SLACK
# one for its rounding of texture coordinates, and SHADE_SLACK one, in 8-bit steps, for its rounding of the shade
# colour it interpolates between the vertices. A pixel may have every colour that a point within SAMPLE of its middle
# could get, and one with more than MAX_CHOICES possible colours is not compared.
SAMPLE = 0.3
TEXEL_SLACK = 0.01
SHADE_SLACK = 1.0
MAX_CHOICES = 6


# ---- The ROM's resources ----

def resource(rom, rid):
    """Returns resource rid's bytes, unpacked if it is compressed, read with tools/res_digest.py's reader of the
    resource table and the compression."""
    table = struct.unpack_from('>2I', rom, res_digest.RES_TABLE + (rid - 1) * 4)
    start = (table[0] & ~1) + res_digest.RES_BASE
    end = (table[1] & ~1) + res_digest.RES_BASE
    if table[0] & 1:
        size = struct.unpack_from('>I', rom, start)[0]
        return res_digest.unpack(rom[start + 4:end], size)
    return rom[start:end]


def checked(rid, decode, *args):
    """decode(*args), with the resource's id in front of the reason if it refuses them."""
    try:
        return decode(*args)
    except ValueError as error:
        raise ValueError('resource 0x%X: %s' % (rid, error)) from None


def s8(value):
    return value - 256 if value >= 128 else value


def s16(value):
    return ((value + 0x8000) & 0xFFFF) - 0x8000


def decode_mesh(data):
    """Decodes a mesh: its vertices as the 16-byte records the N64 draws (x, y, z, flag, s, t, then red, green, blue and
    alpha, or a normal and alpha) and its triangles as three vertex numbers each.

    The 8-byte header: byte 0 is the scale less one in its low 7 bits, and in its top bit the vertex form; byte 1 the
    number of vertices (its top bit is a flag); byte 2 the number of triangles; bytes 4 to 6 the mesh's origin in x, y
    and z as signed bytes in units of 16; and byte 7 the origin of the texture coordinates, s in its high 4 bits and t
    in its low 4, in units of 16 texels. Then 8 bytes per vertex: x, y and z as signed bytes from the origin, then in
    the first form s and t as unsigned bytes from the texture origin and red, green and blue; in the second (the top bit
    of byte 0 set) a byte of padding and s and t as big-endian 16-bit numbers, without the origin, and a normal of -56
    in each of x, y and z in place of the colour. Then 3 bytes per triangle. A vertex's position is (offset + origin)
    times the scale, its texture coordinates are in 1/32 texel with a quarter texel added, and its alpha is 255; each is
    kept in 16 bits (the game's func_8000C1A8)."""
    wide = data[0] & 0x80
    scale = (data[0] & 0x7F) + 1
    count = data[1] & 0x7F
    triangles = data[2]
    if not count or not triangles or not 0 <= len(data) - (8 + count * 8 + triangles * 3) <= 3:
        raise ValueError('it is not a mesh: %d vertices and %d triangles do not fit its %d bytes'
                         % (count, triangles, len(data)))
    origin = [s8(data[4 + axis]) * 16 for axis in range(3)]
    s_origin = (data[7] >> 4) * 16
    t_origin = (data[7] & 15) * 16
    vertices = []
    for i in range(count):
        v = data[8 + i * 8:16 + i * 8]
        position = [s16((s8(v[axis]) + origin[axis]) * scale) for axis in range(3)]
        if wide:
            s, t = struct.unpack_from('>HH', v, 4)
            vertices.append(position + [0, s16((s << 5) + 8), s16((t << 5) + 8), 200, 200, 200, 255])
        else:
            vertices.append(position + [0, s16(((v[3] + s_origin) << 5) + 8), s16(((v[4] + t_origin) << 5) + 8),
                                        v[5], v[6], v[7], 255])
    at = 8 + count * 8
    tris = [list(data[at + i * 3:at + i * 3 + 3]) for i in range(triangles)]
    return vertices, tris


class Texture:
    """A texture of the kind the game draws on models and effect sprites: an 8-byte header, then the texels row by
    row, 8 or 4 bits each (two to a byte, the first in the high bits), each a palette index. The header's bytes 4 and
    5 hold the clamp and mirror bits for s and t (the tile's G_TX_MIRROR = 1 and G_TX_CLAMP = 2), and bytes 6 and 7
    the width and height as powers of two. The game's function that loads it decides the bits: func_8000E784 takes 8
    when byte 2 is 1 and 4 otherwise, func_80023250 always 4."""

    def __init__(self, data, bits):
        if len(data) < 8 or data[6] > 10 or data[7] > 10:
            raise ValueError('it is not a texture: its bytes 6 and 7 do not give a width and a height')
        self.bits = bits
        self.width, self.height = 1 << data[6], 1 << data[7]
        self.mode_s, self.mode_t = data[4], data[5]
        size = self.width * self.height * bits // 8
        if len(data) < 8 + size:
            raise ValueError('it is not a texture: its %dx%d texels of %d bits do not fit its %d bytes'
                             % (self.width, self.height, bits, len(data)))
        self.texels = data[8:8 + size]

    def index(self, s, t):
        """The palette index of texel (s, t), which may lie outside the texture: the tile repeats it, mirrored every
        other time when its mirror bit is set, or stops at its edges when its clamp bit is set."""
        s, t = wrap(s, self.width, self.mode_s), wrap(t, self.height, self.mode_t)
        at = t * self.width + s
        if self.bits == 8:
            return self.texels[at]
        return self.texels[at // 2] >> 4 if at % 2 == 0 else self.texels[at // 2] & 15


def wrap(i, size, mode):
    if mode & 2:
        return min(max(i, 0), size - 1)
    if mode & 1:
        i %= 2 * size
        return 2 * size - 1 - i if i >= size else i
    return i % size


def scale_5_8(value):
    """A 5-bit colour channel in 8 bits, as Fast3D widens it (SCALE_5_8)."""
    return value * 255 // 31


def palette(data, entries, ia16):
    """A palette's entries as red, green, blue and alpha, 8 bits each. An RGBA16 entry is RGBA5551: 5 bits each of
    red, green and blue, then one alpha bit (0 transparent, 1 opaque). An IA16 entry is an intensity in its high byte,
    which gives red, green and blue alike, and an alpha in its low byte. Entries are big-endian."""
    if len(data) < entries * 2:
        raise ValueError('its %d bytes are too few for the %d palette entries the texture needs' % (len(data), entries))
    colours = []
    for i in range(entries):
        entry = struct.unpack_from('>H', data, i * 2)[0]
        if ia16:
            colours.append((entry >> 8, entry >> 8, entry >> 8, entry & 0xFF))
        else:
            colours.append((scale_5_8(entry >> 11), scale_5_8((entry >> 6) & 31), scale_5_8((entry >> 1) & 31),
                            255 if entry & 1 else 0))
    return colours


def sprite_palette(data):
    """The 16-entry palette of an effect sprite as the game makes it before drawing (its func_80010800 with mode 1,
    which func_80023E9C calls on each sprite's palette): each RGBA16 entry becomes an IA16 one whose intensity is the
    entry's green channel in 8 bits (its 5 bits shifted up by 3, plus 7 unless they are 0), and whose alpha is 255 less
    the square of (255 less those 8 bits, before the 7 is added) over 256, both in 8 bits; an entry whose green is 0
    becomes 0 (black, transparent). Returns the new palette's bytes, big-endian."""
    if len(data) < 32:
        raise ValueError('its %d bytes are too few for the 16 palette entries a sprite needs' % len(data))
    out = bytearray()
    for i in range(16):
        green = (struct.unpack_from('>H', data, i * 2)[0] >> 3) & 0xF8
        if green:
            alpha = 0xFF - ((((0xFF - green) * (0xFF - green)) & 0xFFFF) >> 8)
            intensity = green + 7
        else:
            alpha = intensity = 0
        out += struct.pack('>H', ((intensity << 8) | alpha) & 0xFFFF)
    return bytes(out)


# ---- Where the viewer's camera puts a model's vertices ----

def f32(x):
    """x rounded to a 32-bit float. The viewer and Fast3D work out the camera and the vertices in floats, which round
    after every step, and the reference rounds at the same steps."""
    return struct.unpack('<f', struct.pack('<f', x))[0]


def matrix_product(a, b):
    """a times b, the N64 way round, in floats added in the order C adds them (fm::MultiplyMatrices in src/frame.cpp,
    MatrixMul in Fast3D)."""
    return [[f32(f32(f32(f32(a[i][0] * b[0][j]) + f32(a[i][1] * b[1][j])) + f32(a[i][2] * b[2][j]))
                 + f32(a[i][3] * b[3][j])) for j in range(4)] for i in range(4)]


def fixed_point(m):
    """m as the N64 is given it: 16.16 fixed point, each element cut toward zero (fm::MatrixFromFloat), and turned
    back into floats as Fast3D reads it (the N64's RSP computes with the fixed-point numbers themselves)."""
    return [[f32(int(f32(v * 65536.0)) / 65536.0) for v in row] for row in m]


def fit_camera(vertices):
    """The viewer's camera for the vertices (x, y, z first; viewer/main.cpp, FitCamera): the middle of their box, and
    the radius of the ball around them from there. A model's camera is fitted over the vertices of all its parts."""
    low = [min(v[axis] for v in vertices) for axis in range(3)]
    high = [max(v[axis] for v in vertices) for axis in range(3)]
    middle = [f32((low[axis] + high[axis]) / 2.0) for axis in range(3)]
    radius = 0.0
    for v in vertices:
        d = [f32(v[axis] - middle[axis]) for axis in range(3)]
        radius = max(radius, f32(math.sqrt(f32(f32(f32(d[0] * d[0]) + f32(d[1] * d[1])) + f32(d[2] * d[2])))))
    return middle, radius


def place_vertices(vertices, camera, angle):
    """Where the camera (fit_camera's middle and radius) puts each vertex (x, y, z first): its x and y in picture pixels
    from the picture's top left corner.

    The camera (viewer/main.cpp, SetCamera) moves the middle to the origin, turns the model by angle degrees about the
    vertical axis, and scales it so that the ball is 2 * FIT pixels high. Its projection divides x by 160 and y by 120:
    the picture is 480x240 shown at 4:3, so a horizontal distance takes 1.5 times as many pixels as a vertical one, and
    the model keeps its shape on screen. There is no perspective, so every vertex keeps w = 1, and the viewport maps -1
    to 1 onto the picture's width and height. No subject here is drawn with a depth buffer, so the depth is not kept."""
    middle, radius = camera
    scale = f32(FIT / max(radius, 1.0))
    radians = f32(f32(f32(angle) * f32(3.14159265358979)) / 180.0)
    c, s = f32(math.cos(radians)), f32(math.sin(radians))
    move = [[1, 0, 0, 0], [0, 1, 0, 0], [0, 0, 1, 0], [-middle[0], -middle[1], -middle[2], 1]]
    turn = [[c, 0, -s, 0], [0, 1, 0, 0], [s, 0, c, 0], [0, 0, 0, 1]]
    size = [[scale, 0, 0, 0], [0, scale, 0, 0], [0, 0, scale, 0], [0, 0, 0, 1]]
    projection = [[f32(1 / 160), 0, 0, 0], [0, f32(1 / 120), 0, 0], [0, 0, -1 / 256, 0], [0, 0, 0, 1]]
    both = matrix_product(fixed_point(matrix_product(matrix_product(move, turn), size)), fixed_point(projection))
    placed = []
    for v in vertices:
        x, y, w = (f32(f32(f32(f32(v[0] * both[0][k]) + f32(v[1] * both[1][k])) + f32(v[2] * both[2][k]))
                       + both[3][k]) for k in (0, 1, 3))
        placed.append(((x / w + 1) * WIDTH / 2, (1 - y / w) * HEIGHT / 2))
    return placed


def texel_coordinates(s, t):
    """A vertex's texture coordinates in texels: its s and t (1/32 texel) times the scale 0xFFFF that the game's
    material lists and the viewer's frames give gSPTexture, over 0x10000 and rounded down, as Fast3D and the N64's RSP
    scale them."""
    return ((s * 0xFFFF) >> 16) / 32.0, ((t * 0xFFFF) >> 16) / 32.0


# ---- The colours of a frame of textured triangles ----

def rasterise(placed, texcoords, shades, triangles, cull_back):
    """Goes through the triangles in list order, as the GPU draws them, and works out the pixels each may reach and what
    it may give them. A pixel shows a triangle when its middle is inside it, and then the texel its texture coordinates
    fall in there: they vary linearly across a triangle, because the camera has no perspective, and the viewer samples
    textures without filtering. So does the shade colour (shades: one (red, green, blue) for each vertex, or None). With
    cull_back, a triangle whose vertices go clockwise on screen is not drawn (the N64's G_CULL_BACK, which the game's
    triangle list for a model turns on).

    Yields, for each triangle drawn, its number and its pixels, each as (x, y, inside, texels, shade): inside is True
    when the triangle surely covers the point the GPU samples for the pixel; texels are the texels (s, t) that may show
    there, None when there are more than MAX_CHOICES; shade is the lowest and the highest shade colour the pixel may get
    there, or None. Where a triangle's edge or a texel's edge passes within SAMPLE of the pixel's middle, the pixel may
    get either side (see SAMPLE)."""
    for number, (a, b, c) in enumerate(triangles):
        (x1, y1), (x2, y2), (x3, y3) = placed[a], placed[b], placed[c]
        # Twice the triangle's area, positive when its vertices go clockwise on screen, where y grows downwards.
        area2 = (x2 - x1) * (y3 - y1) - (y2 - y1) * (x3 - x1)
        if abs(area2) < 1e-9:
            continue
        maybe = False
        if cull_back:
            if area2 > 1e-3:
                continue
            # A sliver whose turn the GPU's rounding could decide either way: it may or may not be drawn.
            maybe = area2 > -1e-3
        sign = -1.0 if area2 > 0 else 1.0
        # Each edge as a line: (point, direction, length); a point is outside when the edge's function is positive.
        edges = []
        for (ax, ay), (bx, by) in (((x1, y1), (x2, y2)), ((x2, y2), (x3, y3)), ((x3, y3), (x1, y1))):
            length = math.hypot(bx - ax, by - ay)
            edges.append((ax, ay, bx - ax, by - ay, length, SAMPLE * (abs(bx - ax) + abs(by - ay)) / length))
        den = (x2 - x1) * (y3 - y1) - (x3 - x1) * (y2 - y1)

        def linear(q1, q2, q3):
            """A value given at the three vertices, as a function of the picture position: its gradient and how far it
            may move within SAMPLE of a point."""
            dqdx = ((q2 - q1) * (y3 - y1) - (q3 - q1) * (y2 - y1)) / den
            dqdy = ((q3 - q1) * (x2 - x1) - (q2 - q1) * (x3 - x1)) / den
            return q1, dqdx, dqdy, SAMPLE * (abs(dqdx) + abs(dqdy))

        u = linear(texcoords[a][0], texcoords[b][0], texcoords[c][0])
        v = linear(texcoords[a][1], texcoords[b][1], texcoords[c][1])
        shade = None if shades is None else [linear(shades[a][k], shades[b][k], shades[c][k]) for k in range(3)]

        def at(value, cx, cy):
            q1, dqdx, dqdy, reach = value
            middle = q1 + dqdx * (cx - x1) + dqdy * (cy - y1)
            return middle, reach

        left = max(0, int(math.floor(min(x1, x2, x3) - SAMPLE)))
        right = min(WIDTH - 1, int(math.floor(max(x1, x2, x3) + SAMPLE)))
        top = max(0, int(math.floor(min(y1, y2, y3) - SAMPLE)))
        bottom = min(HEIGHT - 1, int(math.floor(max(y1, y2, y3) + SAMPLE)))
        pixels = []
        for py in range(top, bottom + 1):
            cy = py + 0.5
            for px in range(left, right + 1):
                cx = px + 0.5
                # How far the middle is from each edge, outwards: the pixel is outside when its whole neighbourhood
                # is outside one edge, inside when it is inside all three, and on an edge otherwise.
                outside = False
                inside = not maybe
                for ax, ay, dx, dy, length, reach in edges:
                    distance = sign * (dx * (cy - ay) - dy * (cx - ax)) / length
                    if distance > reach:
                        outside = True
                        break
                    if distance > -reach:
                        inside = False
                if outside:
                    continue
                (mu, ru), (mv, rv) = at(u, cx, cy), at(v, cx, cy)
                ru += TEXEL_SLACK
                rv += TEXEL_SLACK
                texels = [(s, t) for t in range(math.floor(mv - rv), math.floor(mv + rv) + 1)
                          for s in range(math.floor(mu - ru), math.floor(mu + ru) + 1)]
                range_ = None
                if shade is not None:
                    ends = [at(channel, cx, cy) for channel in shade]
                    range_ = (tuple(max(0.0, m - r - SHADE_SLACK) for m, r in ends),
                              tuple(min(255.0, m + r + SHADE_SLACK) for m, r in ends))
                pixels.append((px, py, inside, texels if len(texels) <= MAX_CHOICES else None, range_))
        yield number, pixels


def shaded(texel, shade):
    """The colours a texel times a shade colour may give (the game's material lists combine TEXEL0 x SHADE), as the GPU
    keeps them, 8 bits per channel. shade is the lowest and the highest shade the pixel may get (rasterise). The result
    goes up with the shade in every channel, so a few shades from the lowest to the highest stand for all, close enough
    that every colour between two of them is within one 5-bit step of one of them, which the check allows (Near)."""
    low, high = shade
    product = [lambda s, k=k: texel[k] * s / 255.0 for k in range(3)]
    span = max((product[k](high[k]) - product[k](low[k])) / 8.0 for k in range(3))
    steps = max(1, math.ceil(span / 2.0))
    found = set()
    for i in range(steps + 1):
        f = i / steps
        found.add(tuple(min(255, round(product[k](low[k] + (high[k] - low[k]) * f))) for k in range(3)))
    return found


def draw_model(parts, camera, angle):
    """Works out the colours each pixel of the model's frame may have. The viewer draws the parts one after another,
    each with its triangles in list order and its back faces culled, without a depth buffer, as the game's lists ask
    (their render mode has no Z): a later triangle covers an earlier one. Each texel is multiplied by the shade colour,
    which the GPU interpolates between the vertices' colours (the colour combiner TEXEL0 x SHADE of the game's
    func_8000E784); a texel whose alpha is 0 is left out (CVG_X_ALPHA and ALPHA_CVG_SEL), and any other is drawn opaque.

    Returns a dictionary from (x, y) to the set of colours the pixel may have (None where there are more than
    MAX_CHOICES), and for each part the numbers of its triangles that face the camera."""
    state = {}
    fronts = []
    for part in parts:
        front = []
        for number, pixels in rasterise(place_vertices(part.vertices, camera, angle), part.texcoords, part.shades,
                                        part.triangles, cull_back=True):
            front.append(number)
            for px, py, inside, texels, shade in pixels:
                before = state.get((px, py), {BACKGROUND})
                if before is None:
                    continue
                if texels is None:
                    state[(px, py)] = None
                    continue
                shown = [part.colours[part.texture.index(s, t)] for s, t in texels]
                # The pixel keeps what it had where the triangle may not cover it, or may show a texel left out.
                after = set() if inside and all(alpha != 0 for *_, alpha in shown) else set(before)
                for red, green, blue, alpha in shown:
                    if alpha != 0:
                        after |= shaded((red, green, blue), shade)
                state[(px, py)] = after if len(after) <= MAX_CHOICES else None
        fronts.append(front)
    return state, fronts


def draw_blended(placed, texcoords, triangles, texture, colours, primitive):
    """Works out the colours each pixel of the frame may have when the triangles are drawn in list order over the
    background, without a depth buffer and without culling, as in the effect sprite's frame: a later triangle covers an
    earlier one. Each texel is multiplied by the primitive colour, its alpha by the primitive alpha (the colour combiner
    TEXEL0 x PRIMITIVE of the game's func_80023250), and the result is mixed with what is there by that alpha,
    colour x alpha + behind x (1 - alpha), in 8 bits per channel as the GPU's framebuffer keeps them. A texel's colour
    and alpha come from colours, the palette.

    Returns a dictionary from (x, y) to the set of colours the pixel may have, for the pixels the triangles may reach
    (None where there are more than MAX_CHOICES)."""
    state = {}
    for _, pixels in rasterise(placed, texcoords, None, triangles, cull_back=False):
        for px, py, inside, texels, _ in pixels:
            before = state.get((px, py), {BACKGROUND})
            if before is None:
                continue
            if texels is None:
                state[(px, py)] = None
                continue
            after = set() if inside else set(before)
            for s, t in texels:
                *colour, alpha = colours[texture.index(s, t)]
                colour = [c * p / 255.0 for c, p in zip(colour, primitive[:3])]
                alpha = alpha * primitive[3] / 255.0
                after |= {tuple(round(c * alpha / 255 + behind * (1 - alpha / 255)) for c, behind in zip(colour, old))
                          for old in before}
            state[(px, py)] = after if len(after) <= MAX_CHOICES else None
    return state


def pixel_table(state):
    """The frame's pixels in the form the check reads: 'colour_sets', a list of sets of colours, and 'pixels', 240
    rows of 480 numbers, each the place of the pixel's set in that list. A colour is (red << 10) | (green << 5) | blue
    in 5 bits each, as the picture reads back (the top 5 of the 8 bits the GPU keeps); -1 means the background shows.
    An empty set means the pixel is not compared."""
    sets, where = [], {}
    rows = []
    for py in range(HEIGHT):
        row = []
        for px in range(WIDTH):
            possible = state.get((px, py), {BACKGROUND})
            if possible is None:
                key = ()
            else:
                key = tuple(sorted({-1 if c == BACKGROUND else ((c[0] >> 3) << 10) | ((c[1] >> 3) << 5) | (c[2] >> 3)
                                    for c in possible}))
            if key not in where:
                where[key] = len(sets)
                sets.append(list(key))
            row.append(where[key])
        rows.append(row)
    return {'colour_sets': sets, 'pixels': rows}


# ---- The subjects ----

class Part:
    """A part of a model: a mesh, its texture and the texture's palette, by their ids. It holds the mesh's vertices and
    triangles, each vertex's texture coordinates in texels and its shade colour, the texture and its palette's colours.
    The game's func_8000E784 loads the texture as CI8 or CI4 by its byte 2, and reads the palette as RGBA16."""

    def __init__(self, rom, mesh, tex, pal):
        self.ids = (mesh, tex, pal)
        self.vertices, self.triangles = checked(mesh, decode_mesh, resource(rom, mesh))
        data = resource(rom, tex)
        self.texture = checked(tex, Texture, data, 8 if len(data) > 2 and data[2] == 1 else 4)
        self.colours = checked(pal, palette, resource(rom, pal), 256 if self.texture.bits == 8 else 16, False)
        self.texcoords = [texel_coordinates(v[4], v[5]) for v in self.vertices]
        self.shades = [tuple(v[6:9]) for v in self.vertices]


def model_reference(rom, ids, angle):
    """The model, from its parts (ids holds a mesh, a texture and a palette for each): each part's ids, vertices and
    triangles, the camera fitted over the vertices of all the parts, which share one space, and the frame seen at angle
    and at angle + 180 degrees, with the numbers of each part's triangles that face the camera there."""
    parts = [Part(rom, *part) for part in ids]
    camera = fit_camera([v for part in parts for v in part.vertices])
    views = []
    for turn in (angle, angle + 180.0):
        state, fronts = draw_model(parts, camera, turn)
        views.append(dict(angle=turn, front=fronts, **pixel_table(state)))
    return {'parts': [dict(zip(('mesh', 'texture', 'palette'), part.ids), vertices=part.vertices,
                           triangles=part.triangles) for part in parts],
            'camera': {'middle': camera[0], 'radius': camera[1]},
            'views': views}


def sprite_reference(rom, tex, pal):
    """The effect sprite: the game's func_80023250 loads the texture as CI4 with 16 palette entries, and the commands of
    func_8002365C around it read the palette as IA16 and draw the four vertices as two triangles, blended by alpha,
    without culling. The palette is the one the game makes from the resource (sprite_palette), and the primitive colour
    the one the game gives sprites of kind SPRITE_KIND, read from its tables in the ROM. The viewer turns the sprite to
    face the camera (angle 0)."""
    texture = checked(tex, Texture, resource(rom, tex), 4)
    colours = palette(checked(pal, sprite_palette, resource(rom, pal)), 16, True)
    primitive = tuple(rom[table - MAIN_ROM + SPRITE_KIND] for table in SPRITE_COLOUR_TABLES)
    vertices = [(x, y, 0) for x, y, _, _ in SPRITE_VERTICES]
    texcoords = [texel_coordinates(s, t) for _, _, s, t in SPRITE_VERTICES]
    state = draw_blended(place_vertices(vertices, fit_camera(vertices), 0.0), texcoords, SPRITE_TRIANGLES, texture,
                         colours, primitive)
    return dict(texture=tex, palette=pal, kind=SPRITE_KIND, **pixel_table(state))


def picture_reference(rom, pid, pixels_of=None):
    """Every pixel of the frame in which the viewer draws TEX picture pid.

    A TEX picture starts with "TEX" and a zero byte, its width and height (big-endian 16-bit), its bits per texel
    (byte 8) and its number of palette entries (16-bit at byte 10); its palette of RGBA16 entries starts at byte 16, and
    its texels follow, row by row, two to a byte with the first in the high bits when they are 4-bit (overlay 1's
    func_800E0680_ovl1 reads it this way). The viewer puts the picture in the middle of the frame, or at its edge when
    the picture is taller or wider than the frame. The texel's alpha bit decides between its colour and the background,
    which shows through where it is 0.

    How the N64 draws it: the game's func_800DACD8_ovl1 draws a picture in tiles 64 texels wide and 48 rows high (24
    for 8-bit pictures), each a texture rectangle from its top left corner up to, not including, the next tile's, and
    never past the picture's last column or row, which are left out. A tile's texels are loaded starting one texel to
    the left of the tile and one row above it (none at the picture's left and top edges). 4-bit texels are loaded two to
    a byte, from the byte that holds that first texel, so when that texel is the second of its byte, the load starts one
    texel further left still; the rectangle's texture coordinates count from the tile's first texel, so every texel of
    such a tile shows one place to the right of where the picture has it. This is the case for every tile but those at
    the left edge, because a tile starts at a multiple of 64 and so its first texel, one to the left, is odd. The game
    cuts every rectangle at the frame's right and bottom edges. A texture rectangle covers whole pixels, one texel
    each, so every pixel has exactly one colour.

    With pixels_of, another picture's id, the reference keeps pid's id and place but gives that picture's pixels, drawn
    from the same top left corner: a wrong reference (--wrong-picture)."""
    place = None
    if pixels_of is not None:
        place = picture_reference(rom, pid)
        pid = pixels_of
    data = resource(rom, pid)
    if data[:4] != b'TEX\0':
        raise ValueError('resource 0x%X is not a TEX picture' % pid)
    width, height = struct.unpack_from('>HH', data, 4)
    bits = data[8]
    entries = struct.unpack_from('>H', data, 10)[0]
    if (bits, entries) not in ((4, 16), (8, 256)):
        raise ValueError('resource 0x%X is a %dx%d picture of %d bits with %d colours; the reference handles 4-bit '
                         'pictures with 16 colours and 8-bit ones with 256' % (pid, width, height, bits, entries))
    colours = palette(data[16:], entries, False)
    texels = data[16 + entries * 2:]
    x0, y0 = max(0, (WIDTH - width) // 2), max(0, (HEIGHT - height) // 2)
    if place is not None:
        x0, y0 = place['x'], place['y']
    rows = 48 if bits == 4 else 24

    def index(s, t):
        if bits == 8:
            return texels[t * width + s]
        byte = texels[(t * width + s) // 2]
        return byte >> 4 if s % 2 == 0 else byte & 15

    state = {}
    for top in range(0, height, rows):
        for left in range(0, width, 64):
            shift = 1 if bits == 4 and left > 0 else 0
            for y in range(y0 + top, min(y0 + top + rows, y0 + height - 1, HEIGHT)):
                for x in range(x0 + left, min(x0 + left + 64, x0 + width - 1, WIDTH)):
                    red, green, blue, alpha = colours[index(x - x0 - shift, y - y0)]
                    if alpha:
                        state[(x, y)] = {(red, green, blue)}
    if place is not None:
        return dict(place, **pixel_table(state))
    return dict(id=pid, x=x0, y=y0, width=width, height=height, **pixel_table(state))


# ---- The command line ----

def find_rom(given, fallback):
    """The ROM's path as the viewer finds it (src/rom.h): the one given, else $FM_ROM, else baserom.z64 in the current
    folder, else fallback. None when nothing was named and none of them exists."""
    if given:
        return given
    if os.environ.get('FM_ROM'):
        return os.environ['FM_ROM']
    for candidate in ('baserom.z64', fallback):
        if candidate and pathlib.Path(candidate).is_file():
            return candidate
    return None


def resource_id(text):
    value = int(text, 16) if text.lower().startswith('0x') else int(text, 10)
    if not 1 <= value <= res_digest.RES_COUNT:
        raise argparse.ArgumentTypeError('a resource id is 1 to 0x%X' % res_digest.RES_COUNT)
    return value


def main():
    parser = argparse.ArgumentParser(description='Computes the reference for viewer --check from the ROM, without the '
                                                 'game\'s code.')
    parser.add_argument('rom', nargs='?', help='your ROM, in any byte order')
    parser.add_argument('--or-rom', metavar='PATH', help='the ROM to use when none is given, set or in this folder')
    parser.add_argument('--out', metavar='FILE', required=True,
                        help='where to write the reference: a file in the build folder, such as '
                             'build/debug/viewer_ref.json')
    parser.add_argument('--model', metavar='ID', nargs='+', type=resource_id,
                        help='the model\'s parts, each a mesh, its texture and its palette: ids in threes, for 1 to %d '
                             'parts (the ROM goes before this option)' % MAX_PARTS)
    parser.add_argument('--angle', type=float, default=ANGLE,
                        help='the model\'s first angle in degrees; the second is 180 degrees on')
    parser.add_argument('--sprite', metavar='ID', nargs=2, type=resource_id, default=list(SPRITE),
                        help='the effect sprite\'s texture and its palette')
    parser.add_argument('--picture', metavar='ID', type=resource_id, default=PICTURE, help='the TEX picture')
    parser.add_argument('--wrong-picture', metavar='ID', type=resource_id,
                        help='write a wrong reference on purpose: the pixels of this picture for the one of --picture')
    args = parser.parse_args()
    if args.model is None:
        model = MODEL
    elif len(args.model) % 3 != 0 or len(args.model) > 3 * MAX_PARTS:
        parser.error('--model takes ids in threes, a mesh, its texture and its palette, for 1 to %d parts' % MAX_PARTS)
    else:
        model = [args.model[i:i + 3] for i in range(0, len(args.model), 3)]

    path = find_rom(args.rom, args.or_rom)
    if path is None:
        print('SKIP: no ROM found (give its path, set FM_ROM to it, or put it in the decompilation\'s folder as '
              'baserom.z64)')
        sys.exit(EXIT_SKIP)
    try:
        rom = res_digest.to_z64(pathlib.Path(path).read_bytes())
    except OSError as error:
        sys.exit('ROM %s: %s' % (path, error.strerror))
    if rom is None:
        sys.exit('%s: not an N64 ROM' % path)
    if hashlib.sha1(rom).hexdigest() != res_digest.ROM_SHA1:
        sys.exit('%s: an N64 ROM, but not the supported one (SHA-1 %s expected)' % (path, res_digest.ROM_SHA1))

    try:
        reference = {
            'tool': 'tools/viewer_ref.py',
            'model': model_reference(rom, model, args.angle),
            'sprite': sprite_reference(rom, *args.sprite),
            'picture': picture_reference(rom, args.picture, args.wrong_picture),
        }
    except (ValueError, IndexError, struct.error) as error:
        sys.exit('%s: %s' % (path, error))
    pathlib.Path(args.out).write_text(json.dumps(reference, separators=(',', ':')))
    parts = ', '.join('mesh 0x%X (%d vertices, %d triangles) with texture 0x%X and palette 0x%X'
                      % (part['mesh'], len(part['vertices']), len(part['triangles']), part['texture'], part['palette'])
                      for part in reference['model']['parts'])
    views = reference['model']['views']
    wrong = ''
    if args.wrong_picture is not None:
        wrong = ' (wrong on purpose: with the pixels of picture 0x%X)' % args.wrong_picture
    print('reference for the model of %s at %g and %g degrees, sprite 0x%X with palette 0x%X (kind %d), and picture '
          '0x%X%s, from %s, written to %s' % (parts, views[0]['angle'], views[1]['angle'], args.sprite[0],
                                              args.sprite[1], SPRITE_KIND, args.picture, wrong, path, args.out))


if __name__ == '__main__':
    main()
