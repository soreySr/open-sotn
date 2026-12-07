#!/usr/bin/env python3
"""The Northern Channel's art: original pixel art, drawn by code.

Writes the stage's tile pictures (RQTS) for the rooms tools/northern_channel.py
lays out, and gives that script the picture number for each tile. Every
picture here is drawn from scratch for this project (no game data): cool
blue-grey ashlar for the aqueduct's walls, stone slabs for ledges, translucent
water, and two 256 px backgrounds that repeat behind the rooms (far arches,
a plain buttressed wall).

    python3 tools/nch_art.py --preview DIR   # also writes PNG sheets to look at

Light falls from the upper left. Colours are kept to small ramps so the tiles
read as pixel art rather than noise.
"""
import os
import random
import struct
import sys
import zlib

TILE = 16

# --- colour ramps (r, g, b) ------------------------------------------------

STONE = [(18, 20, 31), (30, 34, 50), (44, 50, 70), (60, 68, 90), (79, 89, 111), (103, 114, 135), (132, 142, 160)]
MORTAR = (22, 24, 36)
MOSS = [(30, 52, 42), (44, 74, 50), (66, 102, 60), (98, 134, 74)]
STAIN = (40, 58, 70)
FAR = [(10, 11, 20), (16, 18, 30), (23, 26, 41), (31, 35, 53), (41, 46, 66), (53, 59, 80)]
GLOOM = (6, 7, 14)
WATER = (46, 96, 150)
WATER_DEEP = (28, 60, 104)
FOAM = [(120, 170, 210), (176, 214, 236), (224, 240, 248)]


def argb(c, a=255):
    return (a << 24) | (c[0] << 16) | (c[1] << 8) | c[2]


class Pic:
    """A small picture of ARGB pixels; 0 is see-through."""

    def __init__(self, w, h, fill=0):
        self.w, self.h = w, h
        self.px = [fill] * (w * h)

    def put(self, x, y, c, a=255):
        if 0 <= x < self.w and 0 <= y < self.h:
            self.px[y * self.w + x] = argb(c, a) if isinstance(c, tuple) else c

    def get(self, x, y):
        return self.px[y * self.w + x] if 0 <= x < self.w and 0 <= y < self.h else 0

    def rect(self, x0, y0, x1, y1, c, a=255):
        for y in range(y0, y1 + 1):
            for x in range(x0, x1 + 1):
                self.put(x, y, c, a)

    def crop(self, x0, y0, w, h):
        p = Pic(w, h)
        for y in range(h):
            for x in range(w):
                p.px[y * w + x] = self.get(x0 + x, y0 + y)
        return p


def hashed(*v):
    h = 2166136261
    for n in v:
        h = ((h ^ (n & 0xFFFFFFFF)) * 16777619) & 0xFFFFFFFF
    return h


# --- ashlar: the walls -----------------------------------------------------
#
# Blocks 32 x 16, each course shifted half a block. A block has a lit top edge
# and left edge, a shaded bottom and right, a few pits and chips, and a shade
# of its own; some carry a water stain or a crack.

def draw_block(pic, x0, y0, w, h, seed, ramp=STONE, base=3, stains=True):
    rnd = random.Random(seed)
    shade = base + rnd.choice([-1, 0, 0, 0, 1])
    shade = max(1, min(len(ramp) - 3, shade))
    for y in range(h):
        for x in range(w):
            c = shade
            # Soft bevel: light from the upper left.
            if y == 0 or x == 0:
                c = shade + 2
            elif y == 1 or x == 1:
                c = shade + 1
            elif y == h - 1 or x == w - 1:
                c = shade - 1
            elif y == h - 2 and x > 1:
                c = shade - (1 if (x + y) % 2 else 0)
            pic.put(x0 + x, y0 + y, ramp[max(0, min(len(ramp) - 1, c))])
    # Pits: dark pixels with a lit pixel below-right, in small clusters.
    for _ in range(rnd.randint(2, 5)):
        px, py = rnd.randint(3, w - 4), rnd.randint(3, h - 4)
        pic.put(x0 + px, y0 + py, ramp[max(0, shade - 1)])
        if rnd.random() < 0.6:
            pic.put(x0 + px + 1, y0 + py + 1, ramp[min(len(ramp) - 1, shade + 1)])
    # A chipped corner now and then.
    if rnd.random() < 0.35:
        cx = x0 + (w - 1 if rnd.random() < 0.5 else 0)
        cy = y0 + (h - 1 if rnd.random() < 0.5 else 0)
        pic.put(cx, cy, MORTAR)
    # A hairline crack.
    if rnd.random() < 0.2:
        x, y = x0 + rnd.randint(6, w - 7), y0 + 1
        for _ in range(rnd.randint(4, h - 3)):
            pic.put(x, y, ramp[max(0, shade - 2)])
            x += rnd.choice([-1, 0, 0, 1])
            y += 1
    # A water stain running down from the top.
    if stains and rnd.random() < 0.3:
        sx = x0 + rnd.randint(4, w - 6)
        for y in range(y0 + 1, y0 + rnd.randint(6, h - 1)):
            for dx in range(rnd.randint(1, 3)):
                if rnd.random() < 0.8:
                    pic.put(sx + dx, y, STAIN)


def ashlar(w, h, seed, ramp=STONE, base=3, block_w=32, block_h=16, stains=True):
    """A wall of blocks, w x h px, mortar between them."""
    pic = Pic(w, h, argb(MORTAR))
    for row in range(0, h // block_h + 1):
        off = (row % 2) * (block_w // 2)
        for col in range(-1, w // block_w + 1):
            x = col * block_w + off
            draw_block(pic, x, row * block_h, block_w - 1, block_h - 1, hashed(seed, row, col), ramp, base, stains)
    return pic


# --- the wall tiles --------------------------------------------------------
#
# A wall tile is one 16 x 16 cut of a 64 x 32 ashlar pattern (so a run of
# tiles shows whole blocks), in one of three shades, with its open sides
# finished: a coping stone along a top that can be walked on, a shadowed
# underside with drips, a lit left face, a shaded right one.

N, S, W, E = 1, 2, 4, 8
PATTERN_W, PATTERN_H = 64, 32


_sheets = {}


def wall_tile(cut_x, cut_y, variant, open_sides, seed):
    rnd = random.Random(hashed(seed, cut_x, cut_y, variant, open_sides))
    if variant not in _sheets:
        _sheets[variant] = ashlar(PATTERN_W, PATTERN_H, 1000 + variant)
    sheet = _sheets[variant]
    t = sheet.crop(cut_x * TILE, cut_y * TILE, TILE, TILE)
    if open_sides & N:  # coping: a lip of pale stone, moss on it here and there
        for x in range(TILE):
            t.put(x, 0, STONE[6])
            t.put(x, 1, STONE[5])
            t.put(x, 2, STONE[4])
            t.put(x, 3, STONE[1])
            t.put(x, 4, STONE[2] if x % 4 else STONE[1])
        x = 0
        while x < TILE:
            if rnd.random() < 0.3:
                n = rnd.randint(2, 5)
                for k in range(n):
                    if x + k < TILE:
                        t.put(x + k, 0, MOSS[3] if k in (1, n - 2) else MOSS[2])
                        t.put(x + k, 1, MOSS[1])
                        if rnd.random() < 0.5:
                            t.put(x + k, 2, MOSS[0])
                x += n + 2
            else:
                x += 1
    if open_sides & S:  # the underside: dark, with drips hanging
        for x in range(TILE):
            t.put(x, TILE - 1, STONE[0])
            t.put(x, TILE - 2, STONE[1])
            if t.get(x, TILE - 3) != argb(MORTAR):
                t.put(x, TILE - 3, STONE[2])
        for _ in range(rnd.randint(0, 2)):
            x = rnd.randint(2, TILE - 3)
            for y in range(TILE - 6, TILE):
                t.put(x, y, STAIN)
    if open_sides & W:
        for y in range(TILE):
            t.put(0, y, STONE[5])
            t.put(1, y, STONE[4])
    if open_sides & E:
        for y in range(TILE):
            t.put(TILE - 1, y, STONE[0])
            t.put(TILE - 2, y, STONE[1])
    if open_sides & N and open_sides & W:
        t.put(0, 0, STONE[6])
    if open_sides & N and open_sides & E:
        t.put(TILE - 1, 0, STONE[4])
        t.put(TILE - 1, 1, STONE[3])
    return t


# --- ledges: stone slabs on corbels ------------------------------------------

def ledge_tile(part):
    """part: 'left', 'mid' or 'right' end of a slab (or 'one' for a slab one tile long)."""
    t = Pic(TILE, TILE)
    for x in range(TILE):
        t.put(x, 0, STONE[6])
        t.put(x, 1, STONE[5])
        for y in range(2, 5):
            t.put(x, y, STONE[4] if (x + y) % 7 else STONE[3])
        t.put(x, 5, STONE[2])
        t.put(x, 6, STONE[0])
    if part in ("left", "one"):
        for y in range(0, 7):
            t.put(0, y, 0)
        t.put(1, 0, 0)
        t.put(1, 6, 0)
        # The corbel: a stepped bracket under the slab's end.
        for y, (a, b) in enumerate([(2, 9), (3, 8), (4, 7), (4, 6), (5, 6)]):
            for x in range(a, b + 1):
                t.put(x, 7 + y, STONE[4] if x == a else STONE[2] if x == b else STONE[3])
    if part in ("right", "one"):
        for y in range(0, 7):
            t.put(TILE - 1, y, 0)
        t.put(TILE - 2, 0, 0)
        t.put(TILE - 2, 6, 0)
        for y, (a, b) in enumerate([(6, 13), (7, 12), (8, 11), (9, 11), (9, 10)]):
            for x in range(a, b + 1):
                t.put(x, 7 + y, STONE[4] if x == a else STONE[1] if x == b else STONE[3])
    # Seams every few tiles' worth.
    if part == "mid":
        t.put(TILE - 1, 2, STONE[1])
        t.put(TILE - 1, 3, STONE[1])
        t.put(TILE - 1, 4, STONE[1])
    return t


# --- water -------------------------------------------------------------------

def water_tile(surface, seed):
    rnd = random.Random(seed)
    t = Pic(TILE, TILE)
    for y in range(TILE):
        for x in range(TILE):
            deep = y > 8 and (x + y) % 2 == 0
            t.put(x, y, WATER_DEEP if deep else WATER, 0x90)
    if surface:
        for x in range(TILE):
            wave = 1 if (x // 4) % 2 else 0
            t.put(x, wave, FOAM[1], 0xD0)
            t.put(x, wave + 1, FOAM[0], 0xB0)
        for _ in range(3):
            x, y = rnd.randint(1, TILE - 4), rnd.randint(4, 9)
            for k in range(rnd.randint(2, 4)):
                t.put(x + k, y, FOAM[0], 0xA0)
    else:
        for _ in range(2):
            x, y = rnd.randint(1, TILE - 4), rnd.randint(1, TILE - 2)
            for k in range(rnd.randint(2, 3)):
                t.put(x + k, y, (70, 124, 176), 0xA0)
    return t


# --- the backgrounds (256 x 256, repeating) -----------------------------------

def gothic_arch(pic, cx, top, half_w, bottom, fill_fn):
    """A pointed arch opening: sides straight below the spring line, two
    circle arcs meeting at a point above it."""
    spring = top + half_w * 3 // 2
    r = half_w * 2
    for y in range(top, bottom + 1):
        for x in range(cx - half_w, cx + half_w + 1):
            inside = True
            if y < spring:
                # Arcs centred on the far side's spring point.
                dl = (x - (cx + half_w)) ** 2 + (y - spring) ** 2
                dr = (x - (cx - half_w)) ** 2 + (y - spring) ** 2
                inside = dl <= r * r and dr <= r * r
            if inside:
                fill_fn(x, y)


def background_arches():
    """Far arcades: a dark back wall, two tall pointed arches a screen, and
    behind them gloom with a lit far wall."""
    pic = ashlar(256, 256, 77, ramp=FAR, base=2, block_w=32, block_h=16, stains=False)
    for bay in range(2):
        cx = bay * 128 + 64
        top, bottom, half = 40, 200, 34

        def gloom(x, y, cx=cx, top=top, bottom=bottom):
            depth = (y - top) / (bottom - top)
            c = GLOOM if (x + y) % 3 else FAR[0]
            if y > bottom - 36 and (y - bottom) % 9 == 0:
                c = FAR[1]  # far steps going down to the water
            if y > bottom - 12 and (x * 3 + y) % 7 == 0:
                c = (30, 48, 70)  # a glint of the far channel
            if abs(x - cx) < 6 and y > top + 50:
                c = FAR[1] if x - cx < 0 else FAR[0]  # a far pillar
            pic.put(x, y, c)

        # Moulding round the opening, then the opening.
        gothic_arch(pic, cx, top - 6, half + 6, bottom, lambda x, y: pic.put(x, y, FAR[4]))
        gothic_arch(pic, cx, top - 4, half + 4, bottom, lambda x, y: pic.put(x, y, FAR[3]))
        gothic_arch(pic, cx, top - 2, half + 2, bottom, lambda x, y: pic.put(x, y, FAR[1]))
        gothic_arch(pic, cx, top, half, bottom, gloom)
        # The sill.
        pic.rect(cx - half - 8, bottom + 1, cx + half + 8, bottom + 4, FAR[4])
        pic.rect(cx - half - 8, bottom + 5, cx + half + 8, bottom + 6, FAR[1])
    # Pilasters between the bays.
    for px in (0, 128):
        for y in range(256):
            for x in range(px - 9, px + 9):
                xx = x % 256
                c = FAR[3] if x < px - 6 else FAR[2] if x < px + 6 else FAR[1]
                if y % 32 == 31:
                    c = FAR[0]
                pic.put(xx, y, c)
        # A capital.
        pic.rect((px - 12) % 256, 30, (px - 12) % 256 + 23, 33, FAR[4])
    return pic


def background_wall():
    """A plain buttressed wall: big dark blocks, a drain mouth now and then,
    long stains under it."""
    pic = ashlar(256, 256, 91, ramp=FAR, base=2, block_w=48, block_h=24, stains=True)
    # Two buttresses a screen.
    for bx in (40, 168):
        for y in range(256):
            for x in range(bx, bx + 28):
                c = FAR[4] if x < bx + 3 else FAR[1] if x > bx + 24 else FAR[3]
                if y % 24 == 23:
                    c = FAR[1]
                pic.put(x, y, c)
    # Drain mouths with a stain beneath.
    for dx, dy in ((104, 60), (232, 156)):
        pic.rect(dx - 7, dy - 5, dx + 7, dy + 5, FAR[4])
        pic.rect(dx - 5, dy - 3, dx + 5, dy + 3, GLOOM)
        for y in range(dy + 6, dy + 70):
            for x in range(dx - 3, dx + 4):
                if (x * 7 + y) % 5:
                    pic.put(x, y, (24, 34, 44))
    return pic


# --- the tile set --------------------------------------------------------------

class TileSet:
    def __init__(self):
        self.pics = []          # picture 1 is pics[0]
        self.index = {}

    def add(self, key, pic):
        if key not in self.index:
            self.pics.append(pic)
            self.index[key] = len(self.pics)
        return self.index[key]

    def write(self, path):
        with open(path, "wb") as f:
            f.write(b"RQTS")
            f.write(struct.pack("<I", len(self.pics)))
            for p in self.pics:
                f.write(struct.pack("<256I", *p.px))


def build_tiles():
    ts = TileSet()
    for v in range(3):
        for cy in range(PATTERN_H // TILE):
            for cx in range(PATTERN_W // TILE):
                for sides in range(16):
                    ts.add(("wall", cx, cy, v, sides), wall_tile(cx, cy, v, sides, 5))
    for part in ("left", "mid", "right", "one"):
        ts.add(("ledge", part), ledge_tile(part))
    for k in range(2):
        ts.add(("water", True, k), water_tile(True, 300 + k))
        ts.add(("water", False, k), water_tile(False, 400 + k))
    for name, pic in (("arches", background_arches()), ("wall", background_wall())):
        for ty in range(16):
            for tx in range(16):
                ts.add(("bg", name, tx, ty), pic.crop(tx * TILE, ty * TILE, TILE, TILE))
    return ts


def tile_for(ts, grid, x, y):
    """The picture for grid cell (x, y): '#' wall, '-' ledge, '~' water."""
    h, w = len(grid), len(grid[0])
    ch = grid[y][x]

    def at(xx, yy):
        if xx < 0 or yy < 0 or xx >= w or yy >= h:
            return "#"
        return grid[yy][xx]

    if ch == "#":
        sides = 0
        sides |= N if at(x, y - 1) != "#" else 0
        sides |= S if at(x, y + 1) != "#" else 0
        sides |= W if at(x - 1, y) != "#" else 0
        sides |= E if at(x + 1, y) != "#" else 0
        variant = hashed(x // 2, y, 9) % 3
        return ts.index[("wall", x % (PATTERN_W // TILE), y % (PATTERN_H // TILE), variant, sides)]
    if ch == "-":
        l, r = at(x - 1, y) == "-", at(x + 1, y) == "-"
        part = "mid" if l and r else "left" if r else "right" if l else "one"
        return ts.index[("ledge", part)]
    if ch == "~":
        return ts.index[("water", at(x, y - 1) != "~" and at(x, y - 1) != "#", hashed(x, y) % 2)]
    return 0


def bg_rows(ts, kind):
    """A 16 x 16 tile background layer, as code-room hex rows."""
    name = "arches" if kind == "arches" else "wall"
    return ["".join("%04x" % ts.index[("bg", name, tx, ty)] for tx in range(16)) for ty in range(16)]


# --- sprites: indexed pictures (RQIX) and their palettes (RQPL) --------------------
#
# A sprite set is frames of parts; a part is a w x h block of 4-bit colour
# indices (0 see-through) in a 16-colour palette. Palettes are 15-bit
# PlayStation colours; bit 15 marks a colour see-through where the picture is
# drawn blended. The Northern Channel's palettes are numbered from 0x6000 (a
# shared range no stage uses).

def ps1(c, semi=False):
    v = (c[0] >> 3) | ((c[1] >> 3) << 5) | ((c[2] >> 3) << 10)
    if semi:
        v |= 0x8000
    return v if v else 0x0421  # 0 would be see-through


class Palettes:
    def __init__(self):
        self.table = {}

    def add(self, n, colours):
        """colours: up to 15 entries for indices 1-15, each (r, g, b) or ((r, g, b), semi)."""
        p = [0] * 16
        for i, c in enumerate(colours):
            p[i + 1] = ps1(c[0], c[1]) if isinstance(c[0], tuple) else ps1(c)
        self.table[n] = p

    def write(self, path):
        with open(path, "wb") as f:
            f.write(b"RQPL")
            f.write(struct.pack("<I", len(self.table)))
            for n in sorted(self.table):
                f.write(struct.pack("<H16H", n, *self.table[n]))


class Frame:
    def __init__(self, w, h, x=0, y=0):
        self.w, self.h, self.x, self.y = w, h, x, y
        self.idx = [0] * (w * h)

    def put(self, x, y, i):
        if 0 <= x < self.w and 0 <= y < self.h and i:
            self.idx[y * self.w + x] = i

    def get(self, x, y):
        return self.idx[y * self.w + x] if 0 <= x < self.w and 0 <= y < self.h else 0


def write_sprites(path, frames):
    """frames: a list (frame 1 first) of Frame or None; frame 0 is left empty."""
    with open(path, "wb") as f:
        f.write(b"RQIX")
        f.write(struct.pack("<I", len(frames) + 1))
        f.write(struct.pack("<H", 0))
        for fr in frames:
            if fr is None:
                f.write(struct.pack("<H", 0))
                continue
            f.write(struct.pack("<H", 1))
            f.write(struct.pack("<hhHHH", fr.x, fr.y, fr.w, fr.h, 0))
            f.write(bytes(fr.idx))


# --- waterfalls ----------------------------------------------------------------

WATERFALL_PAL = 0x6000


def waterfall_palette(pals):
    pals.add(WATERFALL_PAL, [((26, 54, 96), True), ((40, 84, 136), True), ((62, 118, 172), True),
                             ((104, 160, 208), True), ((168, 210, 238), True), ((236, 248, 255), False),
                             ((16, 34, 62), True)])


def waterfall_frames():
    """Frames 1-8: a 16 x 32 run of falling water that loops every 8 frames
    (each one 4 px further down); 9-12: a splash, 32 x 16; 13: the lip."""
    rnd = random.Random(42)
    period = 32
    # Per column: the brightness down one period, built from a few streaks.
    cols = []
    for x in range(TILE):
        col = [2] * period
        for _ in range(rnd.randint(2, 3)):
            start, length = rnd.randrange(period), rnd.randint(5, 14)
            level = rnd.choice([3, 3, 4, 4, 5])
            for k in range(length):
                fade = level - (1 if k in (0, length - 1) else 0)
                col[(start + k) % period] = max(col[(start + k) % period], fade)
        if rnd.random() < 0.35:  # a dark seam between sheets
            start = rnd.randrange(period)
            for k in range(rnd.randint(3, 8)):
                col[(start + k) % period] = 1
        cols.append(col)
    frames = []
    for k in range(8):
        f = Frame(TILE, 32)
        for y in range(32):
            for x in range(TILE):
                f.put(x, y, cols[x][(y - k * 4) % period])
        frames.append(f)
    for k in range(4):
        f = Frame(32, 16)
        r = random.Random(100 + k)
        for _ in range(26):
            cx, cy, rad = r.randint(2, 29), r.randint(5, 14), r.randint(1, 3)
            for y in range(cy - rad, cy + rad + 1):
                for x in range(cx - rad, cx + rad + 1):
                    d = (x - cx) ** 2 + (y - cy) ** 2
                    if d <= rad * rad:
                        f.put(x, y, 6 if d < rad * rad // 3 and r.random() < 0.7 else 5)
        for _ in range(18):  # spray thrown up
            f.put(r.randint(1, 30), r.randint(0, 6), r.choice([4, 5, 6]))
        frames.append(f)
    lip = Frame(TILE, 8)
    for x in range(TILE):
        lip.put(x, 2, 5)
        lip.put(x, 3, 6 if x % 5 else 5)
        lip.put(x, 4, 5)
        for y in range(5, 8):
            lip.put(x, y, 4)
    frames.append(lip)
    return frames


# --- tube bodies: the leech (and the wraith's chain) -----------------------------
#
# A body drawn along a spine: a run of discs, each a segment, big at the head
# and thin at the tail, lit from above, with a dark seam between segments and
# an outline all round.

def shade_disc(f, cx, cy, r, ramp_idx, seam=None):
    """Fill a disc; ramp_idx: palette indices dark to light (4 of them)."""
    r2 = r * r
    for y in range(int(cy - r) - 1, int(cy + r) + 2):
        for x in range(int(cx - r) - 1, int(cx + r) + 2):
            dx, dy = x + 0.5 - cx, y + 0.5 - cy
            d = dx * dx + dy * dy
            if d > r2:
                continue
            # Light from the upper left: the nearer the lit side, the lighter.
            lit = (-dy * 0.8 - dx * 0.35) / max(r, 0.5)
            k = 1 if lit < -0.35 else 2 if lit < 0.25 else 3
            if d > r2 * 0.72 and lit < 0:
                k = 0
            f.put(x, y, ramp_idx[k])
            f.idx[y * f.w + x] = ramp_idx[k] if 0 <= x < f.w and 0 <= y < f.h else 0
    return f


def outline(f, ink):
    keep = list(f.idx)
    for y in range(f.h):
        for x in range(f.w):
            if keep[y * f.w + x]:
                continue
            if any(0 <= x + dx < f.w and 0 <= y + dy < f.h and keep[(y + dy) * f.w + x + dx]
                   for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1))):
                f.idx[y * f.w + x] = ink


def spine(points, n):
    """n points spaced along a polyline."""
    import math
    lens = [0.0]
    for (x0, y0), (x1, y1) in zip(points, points[1:]):
        lens.append(lens[-1] + math.hypot(x1 - x0, y1 - y0))
    out = []
    for i in range(n):
        t = lens[-1] * i / max(1, n - 1)
        for k in range(1, len(points)):
            if lens[k] >= t or k == len(points) - 1:
                seg = lens[k] - lens[k - 1] or 1
                u = (t - lens[k - 1]) / seg
                out.append((points[k - 1][0] + (points[k][0] - points[k - 1][0]) * u,
                            points[k - 1][1] + (points[k][1] - points[k - 1][1]) * u))
                break
    return out


# --- the Silt Leech ----------------------------------------------------------------
#
# A pale eel-like crawler, about 22 px long, segmented, a round toothed mouth
# at the head (the left end: pictures face left, the game flips them). Frames
# (the behaviour's numbering, enemy.cpp leech::):
#   1-4 hanging, swaying   5-6 hanging, the mouth working (now and then)
#   7-8 dropping, curled   9-14 crawling (a wave down the body)
#   15-18 burrowing        19-22 swimming      23-24 darting, stretched out

LEECH_PAL = 0x6001
# indices: 1 ink, 2-5 body dark..light, 6 seam, 7 mouth dark, 8 mouth red, 9 teeth, 10 spots
def leech_palette(pals):
    pals.add(LEECH_PAL, [(34, 24, 32), (104, 88, 86), (146, 130, 118), (188, 174, 152), (226, 214, 190),
                         (78, 62, 66), (60, 14, 22), (172, 64, 70), (244, 238, 222), (120, 104, 96)])


def draw_leech(points, head_r=3.6, tail_r=1.8, mouth_open=0.0, segments=8):
    import math
    f = Frame(40, 28, -20, -14)
    pts = spine([(x + 20, y + 14) for x, y in points], segments)
    body = (2, 3, 4, 5)
    for i in reversed(range(len(pts))):
        u = i / max(1, len(pts) - 1)
        r = head_r + (tail_r - head_r) * u
        shade_disc(f, pts[i][0], pts[i][1], r, body)
    # Seams: a dark arc on the trailing edge of each segment.
    for i in range(1, len(pts) - 1):
        (x0, y0), (x1, y1) = pts[i], pts[i + 1]
        dx, dy = x1 - x0, y1 - y0
        L = math.hypot(dx, dy) or 1
        nx, ny = -dy / L, dx / L
        u = i / max(1, len(pts) - 1)
        r = head_r + (tail_r - head_r) * u
        mx, my = (x0 + x1) / 2, (y0 + y1) / 2
        for k in range(-int(r) + 1, int(r)):
            px, py = int(mx + nx * k), int(my + ny * k)
            if f.get(px, py) not in (0,):
                f.idx[py * f.w + px] = 6
    # Freckles.
    for i in range(2, len(pts) - 1, 3):
        px, py = int(pts[i][0]), int(pts[i][1] - 1)
        if f.get(px, py):
            f.idx[py * f.w + px] = 10
    outline(f, 1)
    # The mouth: a round dark hole on the head's leading face, red inside,
    # a ring of small teeth; wider when it works.
    hx, hy = pts[0]
    ax, ay = pts[0][0] - pts[1][0], pts[0][1] - pts[1][1]
    L = math.hypot(ax, ay) or 1
    mx, my = hx + ax / L * (head_r - 0.5), hy + ay / L * (head_r - 0.5)
    mr = 1.4 + mouth_open * 1.2
    for y in range(int(my - mr) - 1, int(my + mr) + 2):
        for x in range(int(mx - mr) - 1, int(mx + mr) + 2):
            d = (x + 0.5 - mx) ** 2 + (y + 0.5 - my) ** 2
            if d <= mr * mr and 0 <= x < f.w and 0 <= y < f.h:
                f.idx[y * f.w + x] = 8 if d < (mr * 0.55) ** 2 else 7
    for a in range(0, 360, 60):
        tx = int(round(mx + math.cos(math.radians(a)) * (mr + 0.2)))
        ty = int(round(my + math.sin(math.radians(a)) * (mr + 0.2)))
        if 0 <= tx < f.w and 0 <= ty < f.h and f.idx[ty * f.w + tx] in (7, 1, 2, 3):
            f.idx[ty * f.w + tx] = 9
    return f


def leech_frames():
    import math
    frames = []
    # Hanging: clinging along a ledge's underside (y -2 is the entity's top),
    # the front third drooping and swaying.
    def hang(sway, mouth=0.0):
        pts = []
        for i in range(12):
            x = -10 + i * 1.9
            droop = max(0.0, 5 - i) ** 1.6 * 0.55
            y = -3.5 + droop + math.sin(sway + i * 0.5) * 0.35 * max(0, 5 - i)
            pts.append((x + sway * 0.3 * max(0, 5 - i) / 5, y))
        return draw_leech(pts, mouth_open=mouth)
    for k in range(4):
        frames.append(hang(math.sin(k * math.pi / 2) * 2.4))
    frames.append(hang(0.4, 0.6))
    frames.append(hang(0.4, 1.0))
    # Dropping: curled into a C, then a tighter one.
    for tight in (0.8, 1.3):
        pts = [(math.cos(math.pi * 0.25 + t * tight * 2.4) * 6, math.sin(math.pi * 0.25 + t * tight * 2.4) * 5)
               for t in [i / 11 for i in range(12)]]
        frames.append(draw_leech(pts))
    # Crawling: a hump travels from tail to head; the head stays low.
    for k in range(6):
        ph = k * math.pi / 3
        pts = []
        for i in range(12):
            x = -11 + i * 1.95
            hump = max(0.0, math.sin(ph - i * 0.55)) * 2.6
            pts.append((x - (1.0 if k in (2, 3) else 0.0), 1.5 - hump))
        frames.append(draw_leech(pts))
    # Burrowing: sinking into the floor, less of it showing each frame.
    for k in range(4):
        pts = [(-10 + i * 1.9, 1.5 + k * 1.6 + max(0, 3 - i) * 0.3) for i in range(12)]
        f = draw_leech(pts)
        floor = 14 + 4  # the floor line in the frame (entity y + 4)
        for y in range(floor, f.h):
            for x in range(f.w):
                f.idx[y * f.w + x] = 0
        frames.append(f)
    # Swimming: a full wave down the body.
    for k in range(4):
        ph = k * math.pi / 2
        pts = [(-11 + i * 1.95, math.sin(ph + i * 0.7) * 1.8 * (0.4 + i / 11)) for i in range(12)]
        frames.append(draw_leech(pts))
    # Darting: stretched thin and straight, then the tail whipping.
    for whip in (0.0, 1.6):
        pts = [(-13 + i * 2.3, whip * math.sin(i * 0.9) * (i / 11)) for i in range(12)]
        frames.append(draw_leech(pts, head_r=3.2, tail_r=1.5))
    return frames


# --- the Sluice Wraith ---------------------------------------------------------------
#
# A drowned gatekeeper: a tall, ragged shape of dark water under a hood, a
# lantern glow where a face should be, rusted chains wound round it, the hem
# trailing into drips. Faces left. Frames (enemy.cpp wraith::):
#   1-6 drifting (the hem rippling, water running down it)
#   7-8 the glow flaring (now and then)   9-12 winding up, the arm going back
#   13-14 throwing                         15-16 flinching
#   17 the hook                            18 a chain link

WRAITH_PAL = 0x6002
# 1 ink, 2-6 water dark..light, 7-9 rust dark..light, 10-11 glow, 12 deep
def wraith_palette(pals):
    pals.add(WRAITH_PAL, [(10, 14, 28), (28, 52, 90), (42, 78, 124), (62, 110, 160), (98, 152, 198),
                          (156, 200, 232), (66, 36, 24), (116, 66, 38), (168, 106, 58), (236, 212, 128),
                          (255, 250, 214), (14, 24, 48)])


def wraith_frame(k, pose="drift", flare=False):
    import math
    f = Frame(56, 60, -28, -32)
    cx, top = 28, 32 - 24          # entity centre at (28, 32); the hood's top 24 px above it
    rnd = random.Random(500 + k)
    lean = {"drift": 0, "wind": 2, "throw": -3, "flinch": 3}[pose]
    # The robe: a column widening to a ragged hem that ripples.
    for y in range(top + 8, 32 + 22):
        u = (y - top - 8) / (32 + 22 - top - 8)
        half = 6 + u * 5 + math.sin(u * 6 + k * 1.05) * 1.2
        shift = lean * (1 - u) * 0.7 + math.sin(k * 1.05 + u * 4) * 1.5 * u
        for x in range(int(cx + shift - half), int(cx + shift + half) + 1):
            edge = abs(x - (cx + shift)) / max(half, 1)
            idx = 3 if edge < 0.45 else 2
            if x < cx + shift - half * 0.3 and y < 32 + 10:
                idx = 4  # the lit side
            f.put(x, y, idx)
        # Rags: points hanging off the hem.
    for j in range(6):
        hx = cx - 10 + j * 4 + int(math.sin(k * 1.05 + j) * 1.5)
        for d in range(rnd.randint(3, 7)):
            f.put(hx, 32 + 21 + d, 2 if d < 3 else 12)
    # Water running down the robe: light streaks that move with the frame.
    for j in range(5):
        sx = cx - 6 + j * 3
        for d in range(5):
            y = top + 12 + ((j * 9 + k * 4 + d) % 34)
            if f.get(sx, y):
                f.put(sx, y, 5 if d < 3 else 4)
    # Drips under the hem.
    for j in range(3):
        dx = cx - 7 + j * 7
        dy = 32 + 23 + (k * 3 + j * 5) % 7
        f.put(dx, dy, 5)
    # The hood and its opening, lit from within.
    for y in range(top, top + 14):
        for x in range(cx - 8, cx + 9):
            d = ((x - cx - lean * 0.5) / 7.5) ** 2 + ((y - top - 8) / 8.5) ** 2
            if d <= 1:
                f.put(x, y, 3 if x < cx - 2 and y < top + 7 else 2)
    gx, gy = cx - 3 + int(lean * 0.4), top + 8
    glow = 1.6 if flare else 1.0
    for y in range(gy - 4, gy + 5):
        for x in range(gx - 4, gx + 4):
            d = ((x - gx) / 3.4) ** 2 + ((y - gy) / 4.0) ** 2
            if d <= 1:
                f.put(x, y, 12)
            if d <= 0.45 * glow:
                f.put(x, y, 10)
            if d <= 0.12 * glow:
                f.put(x, y, 11)
    # Chains wound round it: two bands of rusted links.
    for band, (y0, slope) in enumerate(((top + 18, 0.35), (top + 30, -0.3))):
        for x in range(cx - 9, cx + 10):
            y = int(y0 + (x - cx) * slope)
            if f.get(x, y) and f.get(x, y) != 12:
                f.put(x, y, 8 if (x + band) % 3 else 9)
                f.put(x, y + 1, 7)
    # The arm on the facing (left) side, by pose.
    arm = {"drift": [(-6, 10), (-9, 16), (-10, 22)], "wind": [(-5, 10), (-2, 4), (2, -2)],
           "throw": [(-6, 10), (-14, 9), (-20, 8)], "flinch": [(-5, 10), (-7, 15), (-6, 20)]}[pose]
    if pose == "wind":
        arm = [(-5, 10), (-2 + k % 4, 6 - k % 4 * 2), (2 + k % 4, 0 - k % 4 * 2)]
    pts = spine([(cx + ax, top + ay) for ax, ay in arm], 7)
    for i, (px, py) in enumerate(pts):
        shade_disc(f, px, py, 2.2 - i * 0.15, (2, 3, 4, 5))
    hx, hy = pts[-1]
    if pose in ("wind", "throw"):  # the hook in its hand
        for d in range(-2, 3):
            f.put(int(hx) + d, int(hy) - 2, 9)
        f.put(int(hx) - 2, int(hy) - 1, 8)
        f.put(int(hx) + 2, int(hy) + 0, 8)
    outline(f, 1)
    if flare:  # the glow spilling onto the hood's rim
        for x in range(gx - 4, gx + 4):
            if f.get(x, gy - 5) in (2, 3):
                f.put(x, gy - 5, 5)
    return f


def wraith_frames():
    frames = [wraith_frame(k) for k in range(6)]
    frames += [wraith_frame(1, flare=True), wraith_frame(2, flare=True)]
    frames += [wraith_frame(k, "wind") for k in range(4)]
    frames += [wraith_frame(0, "throw"), wraith_frame(3, "throw")]
    frames += [wraith_frame(0, "flinch"), wraith_frame(3, "flinch")]
    hook = Frame(14, 14, -7, -7)
    for (x, y) in [(3, 2), (4, 2), (5, 3), (6, 4), (6, 5), (6, 6), (6, 7), (6, 8), (5, 9), (4, 10), (3, 10), (2, 9),
                   (2, 8), (7, 3), (8, 2), (9, 2), (10, 3), (6, 9)]:
        hook.put(x, y, 9 if y < 6 else 8)
    for (x, y) in [(1, 7), (1, 8), (2, 7)]:
        hook.put(x, y, 9)  # the barb
    outline(hook, 1)
    frames.append(hook)
    link = Frame(4, 4, -2, -2)
    for (x, y) in [(1, 0), (2, 0), (0, 1), (3, 1), (0, 2), (3, 2), (1, 3), (2, 3)]:
        link.put(x, y, 8 if y < 2 else 7)
    frames.append(link)
    return frames


# --- the Gargoyle Spout ---------------------------------------------------------------
#
# A stone head set in the wall, its jaw open, water running from it. Drawn
# facing left (out of a wall on the right; the game flips it for the other
# wall) and, turned a quarter, facing down out of a ceiling. Frames
# (enemy.cpp spout::), facing left then the same again facing down from 21:
#   1-4 quiet, a drip falling     5-6 the warning: water welling, eyes lit
#   7-8 spouting                  11-18 the same, cracked    19 broken

SPOUT_PAL = 0x6003
# 1 ink, 2-6 stone dark..light, 7 socket, 8-9 eye glow, 10-12 water, 13 moss
def spout_palette(pals):
    pals.add(SPOUT_PAL, [(16, 16, 24), (48, 52, 66), (72, 78, 96), (100, 106, 124), (132, 138, 154),
                         (170, 176, 188), (24, 24, 34), (120, 170, 210), (210, 236, 250), (52, 100, 150),
                         (110, 166, 212), (210, 236, 250), (60, 96, 58)])


def spout_head(state, k, cracked=False, broken=False, water=True):
    """state: 'quiet', 'warn' or 'jet'. 24 x 24, the head's centre at (12, 12)."""
    f = Frame(24, 24, -12, -12)
    # The mount: a carved block behind the head, flush with the wall (right).
    for y in range(2, 22):
        for x in range(14, 22):
            f.put(x, y, 4 if y in (2, 3) else 3 if x < 20 else 2)
    if broken:
        for y in range(6, 18):
            for x in range(8, 16):
                if (x + y * 3) % 5 or x > 10:
                    f.put(x, y, 2 if x < 11 else 3)
        for x, y in ((9, 9), (10, 13), (12, 16)):
            f.put(x, y, 1)
        outline(f, 1)
        return f
    jaw = {"quiet": 1, "warn": 2, "jet": 4}[state]
    # The skull: brow, snout and lower jaw, lit from the upper left.
    shape = []
    for y in range(4, 20):
        for x in range(3, 16):
            brow = y < 8 and x > 4
            snout = 8 <= y < 12 and x >= 3
            jawb = 12 + jaw <= y < 16 + jaw and x >= 5
            cheek = y < 18 and x >= 9
            if brow or snout or jawb or cheek:
                shape.append((x, y))
    for x, y in shape:
        c = 4
        if y < 6 or x < 5:
            c = 5
        if x > 12 or y > 15 + jaw:
            c = 3
        f.put(x, y, c)
    # The mouth between snout and jaw.
    for y in range(12, 12 + jaw):
        for x in range(3, 12):
            f.put(x, y, 7)
    for x in (4, 6, 8):
        f.put(x, 12, 6)       # upper fangs
        if jaw > 1:
            f.put(x + 1, 11 + jaw, 6)  # lower fangs
    # Brow ridge and the eye socket.
    for x in range(4, 12):
        f.put(x, 7, 2)
    for x, y in ((7, 8), (8, 8), (9, 8), (8, 9)):
        f.put(x, y, 7)
    if state == "warn":
        f.put(8, 8, 9)
        f.put(7, 8, 8)
    # A horn swept back, a nostril, moss in the crevices.
    for i, (x, y) in enumerate(((11, 3), (12, 2), (13, 2), (14, 1), (15, 1))):
        f.put(x, y, 5 if i < 2 else 4)
    f.put(4, 9, 2)
    for x, y in ((13, 17), (14, 18), (10, 18)):
        f.put(x, y, 13)
    # Water: a drip falling, welling, or the jet's start.
    if not water:
        pass
    elif state == "quiet":
        f.put(3, 13, 11)
        f.put(2, 14 + k * 2, 11)
        f.put(2, 15 + k * 2, 10)
    elif state == "warn":
        for y in range(13, 20):
            f.put(2, y, 11 if (y + k) % 3 else 12)
        f.put(1, 18, 11)
    else:
        for y in range(12, 12 + jaw):
            for x in range(0, 4):
                f.put(x, y, 12 if (x + y + k) % 3 == 0 else 11)
    if cracked:
        for x, y in ((6, 5), (7, 6), (7, 7), (8, 10), (9, 11), (9, 14), (10, 15), (12, 6), (13, 7)):
            if f.get(x, y) not in (0, 7):
                f.put(x, y, 1)
    outline(f, 1)
    return f


def turned_down(f):
    """A quarter turn: what faced left now faces down (its top, lit, goes left)."""
    g = Frame(f.h, f.w, -f.h // 2, -f.w // 2)
    for y in range(f.h):
        for x in range(f.w):
            g.put(y, f.w - 1 - x, f.idx[y * f.w + x])
    return g


def spout_frames():
    def set_for(cracked, water=True):
        out = [spout_head("quiet", k, cracked, water=water) for k in range(4)]
        out += [spout_head("warn", k, cracked, water=water) for k in range(2)]
        out += [spout_head("jet", k, cracked) for k in range(2)]
        return out

    def falling(f, state, k):
        """Facing down: the drip and the welling fall straight down from the mouth."""
        g = Frame(f.w, f.h + 8, f.x, f.y)
        g.idx[:len(f.idx)] = list(f.idx)
        if state == "quiet":
            g.put(13, 21 + k * 2, 11)
            g.put(13, 22 + k * 2, 10)
        elif state == "warn":
            for y in range(21, 31):
                g.put(13, y, 11 if (y + k) % 3 else 12)
        return g

    side = set_for(False) + [None, None] + set_for(True) + [spout_head("quiet", 0, broken=True)]
    while len(side) < 20:
        side.append(None)
    dry = set_for(False, False) + [None, None] + set_for(True, False) + [spout_head("quiet", 0, broken=True)]
    down = []
    for i, f in enumerate(dry):
        if f is None:
            down.append(None)
            continue
        t = turned_down(f)
        n = i % 10
        down.append(falling(t, "quiet" if n < 4 else "warn" if n < 6 else "jet", n % 4 if n < 4 else n % 2))
    while len(down) < 20:
        down.append(None)
    return side + down


def jet_frames():
    """For waterfall sets: frames 14-21, a 32 x 12 run of water flying left
    (a spout's sideways jet), each 4 px further on."""
    rnd = random.Random(7)
    rows = []
    for y in range(12):
        row = [3 if 2 < y < 9 else 2] * 32
        for _ in range(2):
            s, n = rnd.randrange(32), rnd.randint(4, 10)
            for i in range(n):
                row[(s + i) % 32] = 5 if 3 < y < 8 else 4
        rows.append(row)
    out = []
    for k in range(8):
        f = Frame(32, 12, 0, -6)
        for y in range(12):
            if y in (0, 11) and k % 2:
                continue
            for x in range(32):
                f.put(x, y, rows[y][(x + k * 4) % 32])
        out.append(f)
    return out


# --- PNG previews ----------------------------------------------------------------

def write_png(path, pic, scale=2):
    raw = bytearray()
    for y in range(pic.h * scale):
        raw.append(0)
        for x in range(pic.w * scale):
            c = pic.px[(y // scale) * pic.w + x // scale]
            raw += bytes(((c >> 16) & 255, (c >> 8) & 255, c & 255, (c >> 24) & 255))

    def chunk(t, d):
        return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)

    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(chunk(b"IHDR", struct.pack(">IIBBBBB", pic.w * scale, pic.h * scale, 8, 6, 0, 0, 0)))
        f.write(chunk(b"IDAT", zlib.compress(bytes(raw), 9)))
        f.write(chunk(b"IEND", b""))


def frame_sheet(frames, pal, cols=6):
    """Frames side by side on grey, in their palette, for looking at."""
    def colour(v):
        return ((v & 31) * 255 // 31, ((v >> 5) & 31) * 255 // 31, ((v >> 10) & 31) * 255 // 31)
    fw = max(f.w for f in frames) + 2
    fh = max(f.h for f in frames) + 2
    rows = (len(frames) + cols - 1) // cols
    out = Pic(cols * fw, rows * fh, argb((70, 74, 84)))
    for i, f in enumerate(frames):
        ox, oy = (i % cols) * fw + 1, (i // cols) * fh + 1
        for y in range(f.h):
            for x in range(f.w):
                n = f.idx[y * f.w + x]
                if n:
                    out.put(ox + x, oy + y, colour(pal[n]))
    return out


def sheet(pics, cols=16, gap=1):
    rows = (len(pics) + cols - 1) // cols
    out = Pic(cols * (TILE + gap), rows * (TILE + gap), argb((255, 0, 255)))
    for i, p in enumerate(pics):
        ox, oy = (i % cols) * (TILE + gap), (i // cols) * (TILE + gap)
        for y in range(TILE):
            for x in range(TILE):
                out.px[(oy + y) * out.w + ox + x] = p.px[y * TILE + x]
    return out


HERE = os.path.dirname(os.path.abspath(__file__))
PACK = os.path.join(HERE, "..", "content", "packs", "northern-channel")


def build_sprites():
    """The pack's sprite sets and palettes, written to its sprites/ folder."""
    out = os.path.join(PACK, "sprites")
    os.makedirs(out, exist_ok=True)
    pals = Palettes()
    waterfall_palette(pals)
    write_sprites(os.path.join(out, "nch_waterfall.isprites"), waterfall_frames() + jet_frames())
    leech_palette(pals)
    write_sprites(os.path.join(out, "silt_leech.isprites"), leech_frames())
    wraith_palette(pals)
    write_sprites(os.path.join(out, "sluice_wraith.isprites"), wraith_frames())
    spout_palette(pals)
    write_sprites(os.path.join(out, "gargoyle_spout.isprites"), spout_frames())
    pals.write(os.path.join(out, "northern_channel.palettes"))
    return pals


def main():
    ts = build_tiles()
    os.makedirs(os.path.join(PACK, "art"), exist_ok=True)
    ts.write(os.path.join(PACK, "art", "nch.tiles"))
    build_sprites()
    print(f"{len(ts.pics)} tile pictures written")
    if "--preview" in sys.argv:
        out = sys.argv[sys.argv.index("--preview") + 1]
        os.makedirs(out, exist_ok=True)
        write_png(os.path.join(out, "nch_bg_arches.png"), background_arches())
        write_png(os.path.join(out, "nch_bg_wall.png"), background_wall())
        write_png(os.path.join(out, "nch_wall_pattern.png"), ashlar(64, 32, 1000), 4)
        keep = [p for k, p in zip(ts.index, ts.pics) if k[0] != "bg" and (k[0] != "wall" or k[4] in (0, 1, 3, 5, 15))]
        write_png(os.path.join(out, "nch_tiles.png"), sheet(keep), 3)
        pals = build_sprites()
        for name, pal, frames in (("silt_leech", LEECH_PAL, leech_frames()),
                                  ("sluice_wraith", WRAITH_PAL, wraith_frames()),
                                  ("gargoyle_spout", SPOUT_PAL, [f for f in spout_frames() if f])):
            write_png(os.path.join(out, name + ".png"), frame_sheet(frames, pals.table[pal]), 4)


if __name__ == "__main__":
    main()
