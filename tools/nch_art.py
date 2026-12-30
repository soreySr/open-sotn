#!/usr/bin/env python3
"""The Northern Channel's sprites and tile file: original pixel art, drawn by code.

Its enemies, torches, falling water, title and palettes, and the tile set file
(RQTS) that tools/nch_paint.py's rooms are cut into. Every picture here is
drawn from scratch for this project (no game data).

    python3 tools/nch_art.py --preview DIR   # writes PNG sheets to look at

Light falls from the upper left.
"""
import math
import os
import random
import struct
import sys
import zlib

import twin_emblem

TILE = 16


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
    def __init__(self, w, h, x=0, y=0, pal=0):
        self.w, self.h, self.x, self.y, self.pal = w, h, x, y, pal
        self.idx = [0] * (w * h)

    def put(self, x, y, i):
        if 0 <= x < self.w and 0 <= y < self.h and i:
            self.idx[y * self.w + x] = i

    def get(self, x, y):
        return self.idx[y * self.w + x] if 0 <= x < self.w and 0 <= y < self.h else 0

    def tone(self, x, y, ramp, v):
        """Brightness v (0-1) in a run of palette indices, dark to light, dithered a little."""
        k = v * (len(ramp) - 1) + (DITHER[(int(y) & 1) * 2 + (int(x) & 1)] - 1.5) / 7.0
        self.put(int(x), int(y), ramp[max(0, min(len(ramp) - 1, int(k + 0.5)))])

    def ball(self, cx, cy, rx, ry, ramp, lo=0.1, hi=0.95):
        """A rounded form lit from the upper left."""
        for y in range(int(cy - ry), int(cy + ry) + 1):
            for x in range(int(cx - rx), int(cx + rx) + 1):
                dx, dy = (x + 0.5 - cx) / rx, (y + 0.5 - cy) / ry
                d = dx * dx + dy * dy
                if d <= 1:
                    self.tone(x, y, ramp, lo + (hi - lo) * max(0.0, min(1.0, 0.55 - 0.42 * dx - 0.5 * dy - 0.25 * d)))


DITHER = [0, 2, 3, 1]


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
            f.write(struct.pack("<hhHHH", fr.x, fr.y, fr.w, fr.h, fr.pal))
            f.write(bytes(fr.idx))


# --- waterfalls ----------------------------------------------------------------

WATERFALL_PAL = 0x6000


def waterfall_palette(pals):
    pals.add(WATERFALL_PAL, [((22, 52, 78), True), ((36, 80, 108), True), ((62, 116, 144), True),
                             ((108, 164, 184), True), ((176, 218, 226), True), ((240, 252, 250), False),
                             ((12, 30, 50), True)])


def waterfall_frames():
    """Frames 1-8: a 16 x 32 run of falling water that loops every 8 frames
    (each one 4 px further down); 9-12: a splash, 32 x 16; 13: the lip."""
    period = 32
    cols = []
    for x in range(TILE):
        rnd = random.Random(420 + x // 2 * 7)
        base = 2 + (1 if math.sin(x * math.tau / 8) > 0.3 else 0)       # ropes of water, 8 px apart
        col = [base] * period
        for _ in range(3):
            start, length, level = rnd.randrange(period), rnd.randint(6, 15), rnd.choice([3, 4, 4, 5])
            for i in range(length):                                     # each rope brightest at its foot
                v = level - (2 if i < 2 else 1 if i < length // 2 else 0)
                col[(start + i) % period] = max(col[(start + i) % period], v)
        if x % 8 == 5:
            for i in range(period):
                if rnd.random() < 0.75:
                    col[i] = 1
        cols.append(col)
    frames = []
    for k in range(8):
        f = Frame(TILE, 32)
        for y in range(32):
            for x in range(TILE):
                f.put(x, y, cols[x][(y - k * 4) % period])
        frames.append(f)
    for k in range(4):                                                  # the foam where it lands
        f = Frame(32, 16)
        r = random.Random(100 + k)
        for x in range(32):
            heap = 5 + 3 * math.sin(x * 0.42 + k * 1.6) + 2 * math.sin(x * 0.9 - k * 2.2)
            heap *= min(1.0, x / 6.0, (31 - x) / 6.0)
            for d in range(int(heap) + 2):
                f.put(x, 15 - d, 6 if d >= heap - 1 else 5 if (x + d + k) % 3 else 4)
        for _ in range(16):
            x = r.randint(3, 28)
            y = r.randint(0, 9)
            f.put(x, y, r.choice([4, 5, 5, 6]))
            f.put(x, y + 1, 4)
        frames.append(f)
    lip = Frame(TILE, 8)                                                # it curls over the edge
    for x in range(TILE):
        w = 1 if x % 8 < 5 else 0
        for y, i in ((1, 4), (2, 6 if w else 5), (3, 5), (4, 5 if w else 4), (5, 4), (6, 3 + w), (7, 3)):
            lip.put(x, y, i)
    frames.append(lip)
    return frames


def spray_frames():
    """For waterfall sets: frames 22-25, a jet breaking on the wall at its
    left: 24 x 32, the wall at x 0."""
    out = []
    for k in range(4):
        f = Frame(24, 32, 0, -16)
        r = random.Random(300 + k)
        for _ in range(46):
            a = r.uniform(-1.35, 1.35)
            d = r.uniform(1, 17) * (1 if abs(a) > 0.5 else 0.6)
            x, y = d * math.cos(a) * 0.8, 16 + d * math.sin(a)
            i = 6 if d < 6 else 5 if d < 11 else 4
            f.put(int(x), int(y), i)
            f.put(int(x) + 1, int(y), max(3, i - 1))
        for y in range(9, 23):
            for x in range(int(3 + 2 * math.sin(y + k * 1.7))):
                f.put(x, y, 6)
        out.append(f)
    return out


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
#   25-28 scraps of it

LEECH_PAL = 0x6001
# indices: 1 ink, 2-5 body dark..light, 6 seam, 7 mouth dark, 8 mouth red, 9 teeth, 10 spots
def leech_palette(pals):
    pals.add(LEECH_PAL, [(34, 24, 32), (104, 88, 86), (146, 130, 118), (188, 174, 152), (226, 214, 190),
                         (78, 62, 66), (60, 14, 22), (172, 64, 70), (244, 238, 222), (120, 104, 96)])


def draw_leech(points, head_r=3.6, tail_r=1.8, mouth_open=0.0, segments=8):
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
    # What it bursts into: four scraps.
    for rx, ry in ((3.2, 2.4), (2.4, 2.6), (3.6, 1.8), (2.0, 1.8)):
        f = Frame(10, 8, -5, -4)
        f.ball(5, 4, rx, ry, (2, 3, 4, 5))
        f.put(5, 5, 8)
        f.put(4, 5, 7)
        outline(f, 1)
        frames.append(f)
    return frames


# --- the Sluice Wraith ---------------------------------------------------------------
#
# A drowned gatekeeper: a tall hooded shape of dark water, a lantern's flame
# where a face should be, bone hands, rusted chains wound round it, the hem
# running away into drips. Faces left. Frames (enemy.cpp wraith:: and bits::):
#   1-6 drifting (the robe rippling, water running down it)
#   7-8 the flame flaring (now and then)   9-12 winding up, the arm going back
#   13-14 throwing                          15-16 flinching
#   17 the hook      18 a chain link       19-26 falling in on itself

WRAITH_PAL = 0x6002
# 1 ink, 2-7 water dark..light, 8-10 rust dark..light, 11-13 flame, 14-15 bone
W_WATER, W_RUST, W_FLAME, W_BONE = (1, 2, 3, 4, 5, 6, 7), (1, 8, 9, 10), (11, 12, 13), (1, 14, 15)


def wraith_palette(pals):
    pals.add(WRAITH_PAL, [(6, 8, 20), (16, 30, 58), (26, 52, 88), (40, 80, 120), (66, 116, 152), (112, 164, 188),
                          (188, 226, 232), (64, 34, 24), (124, 70, 40), (190, 124, 70), (196, 104, 32), (248, 196, 84),
                          (255, 250, 214), (124, 112, 96), (222, 210, 176)])


def chain_run(f, points, ramp=W_RUST, start=0):
    """Links along a line, seen now flat, now edge on."""
    pts = spine(points, max(2, int(sum(math.hypot(b[0] - a[0], b[1] - a[1]) for a, b in zip(points, points[1:])))))
    for k, (x, y) in enumerate(pts):
        q = (k + start) % 8
        x, y = int(round(x)), int(round(y))
        if q < 5:
            for dx, dy, v in ((0, -1, 0.95), (0, 1, 0.45), (0, 0, 0.15 if q in (1, 2, 3) else 0.75)):
                f.tone(x + dx, y + dy, ramp, v)
        else:
            f.tone(x, y, ramp, 0.7)


def bone_hand(f, x, y, way=-1, grip=False):
    f.ball(x, y, 2.6, 2.4, W_BONE, 0.3, 1.0)
    for k in range(3):
        n = 2 if grip else 4
        for d in range(n):
            f.put(int(x + way * (2 + d)), int(y - 1 + k * 1.6 + d * (0.3 if not grip else 0.8)), 15 if k == 0 or d == 0 else 14)


def wraith_frame(k, pose="drift", flare=False):
    f = Frame(72, 92, -36, -54)
    ox, oy = 36, 54                 # the entity's centre
    ph = k * math.tau / 6
    lean = {"drift": 0.0, "wind": 4.0, "throw": -5.0, "flinch": 6.0}[pose]
    top = oy - 30
    bob = math.sin(ph) * 0.8

    def mid(y):                     # the middle of the body at a height
        t = (y - top) / 60.0
        return ox + lean * (1 - t) + math.sin(ph + t * 4.5) * 2.2 * t * t + 3 * t * t

    # The far sleeve, behind.
    for d in range(16):
        t = d / 15.0
        f.ball(mid(top + 20) + 7 + t * 4, top + 22 + t * 15 + bob, 4.4 - t * 0.6, 3.4, W_WATER, 0.0, 0.42)
    bone_hand(f, mid(top + 20) + 11, top + 40 + bob, way=1)
    # The robe: folds running down it, its hem breaking up into water.
    for y in range(int(top + 14), oy + 37):
        t = (y - top - 14) / (oy + 37.0 - top - 14)
        half = 8.5 + 6.5 * t ** 0.8 + math.sin(t * 7 + ph) * 0.9
        cx = mid(y)
        for x in range(int(cx - half), int(cx + half) + 1):
            u = (x - cx) / half
            if t > 0.72:            # ragged: tongues of water, moving
                tongue = 0.5 + 0.5 * math.sin(x * 0.85 + ph + math.sin(x * 0.37) * 3)
                if (t - 0.72) / 0.28 > 0.12 + 0.88 * tongue:
                    continue
            fold = math.sin(u * 7.5 + t * 2.6 + math.sin(t * 5 + ph) * 0.7)
            v = 0.40 - 0.30 * u - 0.12 * u * u + 0.20 * fold - 0.10 * t
            run = (y * 1.0 - k * 5 + hashed(x // 2, 3) % 30) % 30   # water running down
            if run < 5 and hashed(x // 2, 9) % 3 == 0:
                v += 0.34 - run * 0.05
            f.tone(x, y, W_WATER, max(0.03, min(1.0, v)))
    # Drips off the hem.
    for j in range(7):
        dx = mid(oy + 34) - 13 + j * 4.4
        dy = oy + 26 + (k * 2 + j * 5) % 12
        f.put(int(dx), int(dy), 6)
        f.put(int(dx), int(dy) - 1, 5)
    # Chains round the body, sagging, and a loose end swinging behind.
    for y0, slope, sag in ((top + 27, 0.35, 4), (top + 40, -0.28, 3.5)):
        cx = mid(y0)
        pts = [(cx - 11 + i * 3.7, y0 + (i * 3.7 - 11) * slope + sag * math.sin(i / 6.0 * math.pi) + bob) for i in range(7)]
        chain_run(f, pts, start=int(y0) % 8)
    ex = mid(top + 44) + 10
    chain_run(f, [(ex, top + 40), (ex + 4 + math.sin(ph) * 2, top + 50), (ex + 3 + math.sin(ph - 0.8) * 4, top + 62)])
    # Mantle and hood.
    cx = mid(top + 14)
    f.ball(cx + 1, top + 19 + bob, 12.5, 7.5, W_WATER, 0.05, 0.86)
    for y in range(int(top + 13), int(top + 26)):          # its scalloped edge
        for x in range(int(cx - 12), int(cx + 14)):
            if f.get(x, y) and abs(((x - cx - 1) / 12.5) ** 2 + ((y - top - 19 - bob) / 7.5) ** 2 - 0.86) < 0.1 and y > top + 20:
                f.tone(x, y, W_WATER, 0.75 if x % 4 else 0.1)
    hx, hy = mid(top + 8) - 1, top + 9 + bob
    for y in range(int(hy - 13), int(hy + 12)):
        for x in range(int(hx - 10), int(hx + 13)):
            dx, dy = (x + 0.5 - hx) / 8.6, (y + 0.5 - hy) / 10.0
            peak = dx - max(0.0, -dy - 0.4) * 0.8            # drawn to a point behind
            d = peak * peak + dy * dy
            if d <= 1:
                f.tone(x, y, W_WATER, max(0.05, 0.62 - 0.4 * peak - 0.35 * dy - 0.1 * d + 0.1 * math.sin(peak * 6 + dy * 3)))
    # The opening, and the flame in it.
    gx, gy = hx - 3.4, hy + 1.2
    for y in range(int(gy - 8), int(gy + 9)):
        for x in range(int(gx - 6), int(gx + 7)):
            d = ((x + 0.5 - gx) / 5.2) ** 2 + ((y + 0.5 - gy) / 7.4) ** 2
            if d <= 1:
                f.put(x, y, 1 if d < 0.74 else 7 if x < gx else 2)
    big = 1.35 if flare else 1.0
    wag = math.sin(ph * 2) * 0.9
    for y in range(int(gy - 7), int(gy + 6)):
        for x in range(int(gx - 5), int(gx + 6)):
            t = (gy + 4.5 - y) / (9.0 * big)                # 0 at its foot, 1 at its tip
            if not 0 <= t <= 1:
                continue
            w = (3.0 * big) * math.sqrt(max(0.0, 1 - t)) * (0.55 + 0.9 * t if t < 0.5 else 1.0)
            d = abs(x + 0.5 - gx - wag * t * 1.6)
            if d < w:
                f.put(x, y, 13 if d < w * 0.36 and t < 0.6 else 12 if d < w * 0.72 else 11)
    # The near arm: a wide sleeve running with water, a hand of bone.
    sx, sy = mid(top + 18) - 7, top + 20 + bob
    arm = {"drift": [(0, 0), (-5, 9), (-8, 17)], "throw": [(0, 0), (-11, -1), (-21, -3)], "flinch": [(0, 0), (-3, 9), (-2, 16)],
           "wind": [(0, 0), (4 + k, -4 - k * 2), (10 + k * 2.4, -9 - k * 4)]}[pose]
    pts = spine([(sx + a, sy + b) for a, b in arm], 12)
    for i, (px, py) in enumerate(pts):
        r = 3.4 + (2.0 * i / 11 if pose != "wind" else 1.2 * i / 11)
        f.ball(px, py + r * 0.3, r, r * 0.95, W_WATER, 0.08, 0.95)
    ex, ey = pts[-1]
    if pose != "wind":
        for j in range(4):          # the cuff, dripping
            for d in range(3 + (j * 5 + k * 2) % 5):
                f.put(int(ex - 3 + j * 2), int(ey + 4 + d), 5 if d < 2 else 4)
    way = 1 if pose == "wind" else -1
    bone_hand(f, ex + way * 4, ey, way, grip=pose in ("wind", "throw"))
    if pose == "wind":              # the hook, swung up behind, on its chain
        chain_run(f, [(ex + 5, ey), (ex + 7, ey - 5)])
        stamp(f, hook_frame(), int(ex + 1), int(ey - 13))
    elif pose == "throw":
        chain_run(f, [(ex - 5, ey), (ex - 12, ey + 1)])
    outline(f, 1)
    if flare:                       # the light spilling on the hood's rim and the mantle
        for y in range(int(gy - 9), int(gy + 14)):
            for x in range(int(gx - 8), int(gx + 2)):
                if f.get(x, y) in (6, 7):
                    f.put(x, y, 12)
    return f


def stamp(f, g, x0, y0):
    for y in range(g.h):
        for x in range(g.w):
            f.put(x0 + x, y0 + y, g.idx[y * g.w + x])


def hook_frame():
    """A barbed iron hook, its shank to the right (it flies left)."""
    hook = Frame(18, 14, -8, -7)
    for a in range(-40, 200, 4):    # the bend
        t = math.radians(a)
        x, y = 7 - 5.2 * math.sin(t), 7 - 4.6 * math.cos(t) * -1
        hook.tone(x, y, W_RUST, 0.9 - 0.5 * (y > 7))
        hook.tone(x + 1, y, W_RUST, 0.5)
    for x in range(8, 16):          # the shank and its eye
        hook.tone(x, 3, W_RUST, 1.0)
        hook.tone(x, 4, W_RUST, 0.45)
    for x, y in ((15, 2), (16, 2), (17, 3), (17, 4), (16, 5), (15, 5)):
        hook.tone(x, y, W_RUST, 0.7)
    for x, y in ((9, 10), (10, 9), (11, 8), (10, 10), (9, 9)):   # the point and its barb
        hook.put(x, y, 15 if x > 9 else 10)
    outline(hook, 1)
    return hook


def wraith_frames():
    frames = [wraith_frame(k) for k in range(6)]
    frames += [wraith_frame(1, flare=True), wraith_frame(3, flare=True)]
    frames += [wraith_frame(k, "wind") for k in range(4)]
    frames += [wraith_frame(0, "throw"), wraith_frame(3, "throw")]
    frames += [wraith_frame(0, "flinch"), wraith_frame(3, "flinch")]
    frames.append(hook_frame())
    link = Frame(6, 5, -3, -2)
    for x, y, v in ((1, 0, 1), (2, 0, 1), (3, 0, .9), (4, 0, .7), (0, 1, .9), (5, 1, .5), (0, 2, .7), (5, 2, .4), (1, 3, .5), (2, 3, .4),
                    (3, 3, .4), (4, 3, .3)):
        link.tone(x, y, W_RUST, v)
    frames.append(link)
    # Its death: what held the water together is gone. Each column of it
    # falls, faster and faster, while the light goes out.
    whole = wraith_frame(0, "flinch")
    for k in range(8):
        f = Frame(whole.w, whole.h + 24, whole.x, whole.y)
        for y in range(whole.h):
            for x in range(whole.w):
                i = whole.idx[y * whole.w + x]
                if not i or i in W_RUST[1:]:
                    continue
                if i in W_FLAME and k > 2:
                    continue
                h = hashed(x // 2, y // 3, 4)
                if h % 9 < k * 1.15:
                    continue
                fall = int((k * k * 0.9) * (0.55 + (hashed(x // 2) % 10) / 11.0) * (0.5 + y / whole.h))
                spread = int((x - whole.w / 2) * k * 0.035)
                f.put(x + spread, y + fall, min(7, i + (h % 3 == 0)) if 1 < i < 7 else i if i not in (14, 15) or k < 3 else 6)
        frames.append(f)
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
    """state: 'quiet', 'warn' or 'jet'. 32 x 32, the head's centre at (16, 16):
    a sea-beast's head of stone on a round boss, its jaw dropping to spout."""
    f = Frame(32, 32, -16, -16)
    st = (1, 2, 3, 4, 5, 6)
    for y in range(3, 29):                   # the boss it is carved on: a ring of petals
        for x in range(17, 26):
            u, v = (x - 25) / 8.0, (y - 15.5) / 12.6
            d = u * u + v * v
            if d <= 1:
                f.tone(x, y, st, 0.62 - 0.3 * v - 0.25 * u * 0.4 + (0.2 if y % 5 == 0 else -0.16 if y % 5 == 4 else 0))
    if broken:
        for y in range(8, 24):
            for x in range(14, 22):
                if ((x - 21) / 7.0) ** 2 + ((y - 15.5) / 7.5) ** 2 < 0.8 + 0.3 * math.sin(y * 1.9):
                    f.tone(x, y, st, 0.25 + 0.3 * (hashed(x // 2, y // 2) % 100) / 100)
        for y in range(12, 18):
            for x in range(17, 20):
                f.put(x, y, 7)
        outline(f, 1)
        return f
    jaw = {"quiet": 1, "warn": 3, "jet": 6}[state]
    f.ball(17, 14, 7.5, 9, st)               # the skull
    for i in range(6):                       # fins swept back over it
        for d in range(7 - i // 2):
            f.tone(17 + d, 5 + i * 2 - d * 0.5 + i * 0.3, st, 0.85 - d * 0.09 - (i % 2) * 0.35)
    f.ball(10.5, 13, 6.5, 4.2, st, 0.2, 1.0)    # the snout
    f.ball(6, 12, 2.6, 2.4, st, 0.3, 1.0)
    f.put(5, 12, 1)
    for y in range(16, 16 + jaw + 2):        # the open throat
        for x in range(5, 17):
            f.put(x, y, 7)
    for x in range(5, 17):                   # the lower jaw
        dy = jaw + (0.18 * jaw) * (16 - x) / 6.0
        for d in range(4):
            f.tone(x, 16 + dy + d, st, 0.8 - d * 0.22 - (x - 5) * 0.01)
    for x in (5, 8, 11):                     # fangs
        f.put(x, 16, 6)
        if jaw > 1:
            f.put(x, 17, 5)
        if jaw > 2:
            f.put(x + 1, 15 + jaw, 6)
    for x in range(10, 18):                  # a heavy brow, the eye deep under it
        f.tone(x, 8 + (x - 10) * -0.15, st, 0.95)
        f.tone(x, 9 + (x - 10) * -0.15, st, 0.15)
    for x, y in ((12, 10), (13, 10), (14, 10), (12, 11), (13, 11)):
        f.put(x, y, 7)
    if state != "quiet":
        f.put(12, 10, 8)
        f.put(13, 10, 9)
    for j in range(4):                       # scales down its cheek
        f.tone(17 + j % 2, 14 + j * 2, st, 0.15)
        f.tone(16 + j % 2, 13 + j * 2, st, 0.8)
    for x, y in ((20, 22), (21, 23), (15, 23), (22, 8), (21, 7), (23, 21)):
        f.put(x, y, 13)
    # Water: a drip falling, welling, or the jet's start.
    if water and state == "quiet":
        f.put(5, 19, 11)
        f.put(5, 20 + k * 3, 12)
        f.put(5, 21 + k * 3, 11)
    elif water and state == "warn":
        for y in range(18, 30):
            for x in (4, 5, 6):
                f.put(x, y, 12 if (y + x + k * 2) % 4 == 0 else 11 if x < 6 else 10)
    elif state == "jet":
        for y in range(16, 16 + jaw + 1):
            for x in range(0, 10):
                f.put(x, y, 12 if (x + y * 3 + k * 2) % 5 < 2 else 11 if y < 20 else 10)
    if cracked:
        for x, y in ((12, 4), (13, 5), (13, 6), (14, 7), (15, 12), (15, 13), (16, 14), (16, 15), (17, 16), (18, 17), (19, 18), (20, 12),
                     (21, 13), (21, 14), (9, 11), (9, 12), (10, 13), (22, 16)):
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
            g.put(16, 29 + k * 2, 12)
            g.put(16, 30 + k * 2, 11)
        elif state == "warn":
            for y in range(28, 40):
                for x in (15, 16, 17):
                    g.put(x, y, 12 if (y + x + k * 2) % 4 == 0 else 11 if x < 17 else 10)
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
    rubble = []                              # 41-44: pieces of it
    for n, (rx, ry) in enumerate(((4.2, 3.2), (3, 2.6), (2.4, 3), (2, 1.8))):
        f = Frame(12, 10, -6, -5)
        f.ball(6, 5, rx, ry, (1, 2, 3, 4, 5, 6))
        if n < 2:
            f.put(6, 5, 1)
            f.put(7, 4, 1)
        outline(f, 1)
        rubble.append(f)
    return side + down + rubble


JET_PAL = 0x6008


def jet_palette(pals):
    """A spout's jet: a hard white core in a clear, bright blue, where the falls are dull and see-through."""
    pals.add(JET_PAL, [((14, 52, 96), True), ((22, 92, 156), True), ((44, 146, 206), True), ((112, 206, 238), False),
                       ((198, 242, 252), False), ((255, 255, 255), False), ((10, 34, 70), True)])


def jet_run(along, across, k):
    """The colour of a jet's water `along` px down it, `across` (0-11) its
    width, in its k-th picture: two strands wound round a white core, 4 px
    further on each time. It repeats every 32 px and 8 pictures."""
    a = (along - 4 * k) % 32
    turn = a / 16.0 * math.tau
    d = across - 5.5
    edge = 5.2 + 0.7 * math.sin(a / 32.0 * math.tau * 3)
    if abs(d) > edge:
        return 0
    strand = math.sin(turn + d * 0.55)
    if abs(d) < 1.6:
        return 6 if strand > -0.6 else 5
    if strand > 0.62:
        return 6 if abs(d) < 3.4 else 5
    if strand < -0.7:
        return 2 if abs(d) > 2.6 else 3
    return 4 if abs(d) < 3.6 else 3


def jet_frames():
    """For waterfall sets: frames 14-21, a 32 x 12 run of a spout's sideways
    jet flying left, each 4 px further on."""
    out = []
    for k in range(8):
        f = Frame(32, 12, 0, -6)
        for y in range(12):
            for x in range(32):
                f.put(x, y, jet_run(31 - x, y, k))
        out.append(f)
    return out


def down_jet_frames():
    """For waterfall sets: frames 26-33, the same jet straight down, 12 x 32."""
    out = []
    for k in range(8):
        f = Frame(12, 32, -6, 0)
        for y in range(32):
            for x in range(12):
                f.put(x, y, jet_run(y, x, k))
        out.append(f)
    return out


# --- torches -----------------------------------------------------------------------
#
# The stage's animation set 33 (nch_ovl33), its breakables: frames 1-4 the
# lantern lit, 5 broken; 6-9 the fish sconce, 10 broken; 11-14 the brazier, 15
# broken; 16-17 their glow, added to what is behind. Placed by their middle.

TORCH_PAL, GLOW_PAL = 0x6004, 0x6005
T_BRONZE, T_GREEN, T_FIRE, T_IRON = (1, 2, 3, 4, 5), (1, 6, 7, 8), (9, 10, 11, 12), (1, 13, 14, 15)
TORCH_SET = 33


def torch_palette(pals):
    # 1 ink, 2-5 bronze, 6-8 verdigris, 9-12 flame (a cold sea-green fire), 13-15 iron
    pals.add(TORCH_PAL, [(10, 8, 14), (70, 42, 26), (128, 84, 44), (190, 142, 78), (246, 224, 156), (24, 62, 60), (56, 118, 102),
                         (130, 186, 156), (18, 92, 120), (48, 176, 180), (150, 240, 214), (244, 255, 244), (38, 38, 50), (84, 84, 98),
                         (160, 160, 166)])
    pals.add(GLOW_PAL, [((int(4 + 3 * i), int(8 + 9.5 * i), int(10 + 9 * i)), True) for i in range(15)])


def flame(f, cx, foot, h, w, k):
    """A flame h tall standing at (cx, foot), leaning and splitting as it burns."""
    ph = k * math.tau / 4
    for y in range(int(foot - h), int(foot) + 1):
        t = (foot - y) / h
        sway = math.sin(ph + t * 4) * 1.6 * t
        half = w * (math.sin(min(1.0, t * 1.6 + 0.35) * math.pi / 2) if t < 0.4 else (1 - (t - 0.4) / 0.6) ** 0.8)
        for x in range(int(cx + sway - half - 1), int(cx + sway + half + 2)):
            d = abs(x + 0.5 - cx - sway) / max(half, 0.6)
            if d <= 1:
                f.put(x, y, 12 if d < 0.4 and t < 0.55 else 11 if d < 0.65 and t < 0.8 else 10 if d < 0.9 else 9)
    for j in range(2):                        # sparks going up
        f.put(int(cx + math.sin(ph + j * 3) * w), int(foot - h - 1 - (k * 2 + j * 3) % 6), 11)


def lantern(k, broken=False):
    f = Frame(24, 40, -12, -16, TORCH_PAL)
    cx = 12
    for y, half in ((3, 1), (4, 2), (5, 4), (6, 6), (7, 8), (8, 8)):      # the cap
        for x in range(cx - half, cx + half + 1):
            f.tone(x, y, T_BRONZE, 0.85 - (x - cx + half) / (2.0 * half + 1) * 0.7 + (0.15 if y in (3, 7) else 0))
    for a in range(12):                                                  # the ring it hangs by
        t = a / 12 * math.tau
        f.tone(cx + 2.4 * math.cos(t), 1.6 + 1.8 * math.sin(t), T_IRON, 0.7)
    if not broken:
        flame(f, cx, 26, 14, 4.2, k)
    for y in range(9, 28):                                               # the cage, swelling in the middle
        t = (y - 9) / 18.0
        half = 6 + 2.6 * math.sin(t * math.pi)
        for q in (-1, -0.42, 0.42, 1):
            if broken and q in (-0.42, 1) and 13 < y < 23:
                continue
            f.tone(cx + q * half, y, T_IRON, 0.85 if q < 0 else 0.4)
        if y in (9, 18, 27) and not (broken and y == 18):
            for x in range(int(cx - half), int(cx + half) + 1):
                f.tone(x, y, T_IRON, 0.75 if x < cx else 0.4)
    for y, half in ((28, 7), (29, 6), (30, 4), (31, 2), (32, 1), (33, 1), (34, 0)):  # the foot, a drop
        for x in range(cx - half, cx + half + 1):
            f.tone(x, y, T_BRONZE, 0.7 - (x - cx + half) / (2.0 * half + 1) * 0.6)
    outline(f, 1)
    return f


def sconce(k, broken=False):
    """A bronze fish leaping up the wall, the flame in its open mouth."""
    f = Frame(28, 44, -14, -24, TORCH_PAL)
    if not broken:
        flame(f, 14, 17, 15, 4.6, k)
    for i in range(40):                       # the body, curving down to its tail
        t = i / 39.0
        x, y = 14 + math.sin(t * 3.0) * 4.5, 18 + t * 18
        f.ball(x, y, 5.6 - 3.8 * t, 3.2 - 1.2 * t, T_GREEN if i % 6 < 3 else T_BRONZE, 0.1, 0.95)
    for d in range(7):                        # the tail's two flukes
        for w in range(3):
            f.tone(14.6 - d * 0.9, 36 + d * 0.5 + w, T_BRONZE, 0.9 - d * 0.08 - w * 0.2)
            f.tone(15 + d * 0.9, 36 + d * 0.5 + w, T_BRONZE, 0.6 - d * 0.06 - w * 0.2)
    for d in range(6):                        # side fins
        f.tone(8 - d, 24 + d * 0.8, T_BRONZE, 0.95 - d * 0.1)
        f.tone(8 - d, 25 + d * 0.8, T_BRONZE, 0.4)
        f.tone(20 + d, 24 + d * 0.8, T_BRONZE, 0.7 - d * 0.1)
        f.tone(20 + d, 25 + d * 0.8, T_BRONZE, 0.3)
    for x in range(7, 22):                    # thick lips, open upward
        y = 17 + 2.6 * (1 - ((x - 14) / 7.5) ** 2) ** 0.5
        if broken and x > 16:
            continue
        for w in range(3):
            f.tone(x, y + w, T_BRONZE, 0.95 - w * 0.25 - (x - 7) * 0.02)
    for x in (10, 18):
        if not (broken and x == 18):
            f.put(x, 22, 12 if not broken else 1)
            f.put(x, 23, 1)
    outline(f, 1)
    return f


def brazier(k, broken=False):
    """A standing bowl of fire on three feet; its foot is 16 px under its middle."""
    f = Frame(32, 48, -16, -32, TORCH_PAL)
    if not broken:
        flame(f, 16, 21, 18, 7, k)
        flame(f, 11, 21, 9, 3.2, k + 1)
        flame(f, 21, 21, 10, 3.2, k + 2)
    for y in range(20, 29):                   # the bowl, a band of waves on it
        half = 11 - max(0, y - 22) * 1.35
        for x in range(int(16 - half), int(16 + half) + 1):
            if broken and x > 20 and y < 25:
                continue
            u = (x - 16) / half
            v = 0.62 - 0.45 * u - 0.15 * u * u + (0.3 if y == 20 else 0)
            f.tone(x, y, T_GREEN if y in (23, 24) and (x + y) % 4 < 2 else T_BRONZE, v)
    for y in range(29, 42):                   # the stem, with a knot in it
        half = 1.6 + (2.4 if y in (33, 34) else 1.2 if y in (32, 35) else 0)
        for x in range(int(16 - half), int(16 + half) + 1):
            f.tone(x, y, T_BRONZE, 0.75 - 0.4 * (x - 16) / half)
    for side in (-1, 1):                      # clawed feet
        for d in range(9):
            for w in range(2):
                f.tone(16 + side * d, 40 + d * 0.65 + w, T_BRONZE, (0.8 if side < 0 else 0.5) - w * 0.3)
    f.ball(16, 45, 2, 2.4, T_BRONZE)
    outline(f, 1)
    return f


def glow(size):
    f = Frame(80, 80, -40, -44, GLOW_PAL)
    for y in range(80):
        for x in range(80):
            d = math.hypot(x + 0.5 - 40, y + 0.5 - 40) / size
            if d < 1:
                v = (1 - d) ** 1.4 * 14.4 + (DITHER[(y & 1) * 2 + (x & 1)] - 1.5) * 0.3
                f.put(x, y, max(0, min(15, int(v + 0.5))))
    return f


def torch_frames():
    out = []
    for make in (lantern, sconce, brazier):
        out += [make(k) for k in range(4)] + [make(0, broken=True)]
    return out + [glow(33), glow(30)]


# --- the title -----------------------------------------------------------------------
#
# "Northern Channel" in our own chancery italic, written with a broad pen: each
# letter is a few strokes through these points (x right, y up from the line it
# stands on, px), slanted as they are drawn. Two halves of 116 x 40 px, as
# the area name banner takes them; the colour index is how much ink there is.

PEN = {
    "N": (17, [[(-3, 3), (-1.5, 0.6), (0.6, 0.2), (2, 3), (2.6, 9), (3.2, 16.4)], [(1.2, 15.4), (3.3, 17), (5, 13), (9, 5), (12, 0.2)],
               [(12, 0.2), (12.4, 7), (13.2, 13.5), (15, 17), (18.4, 16.2)]]),
    "C": (13.5, [[(13, 13.6), (12.2, 16), (9.4, 17.2), (5, 15), (1.8, 10), (1, 5), (3, 1), (6.6, 0), (10, 1), (12.6, 3.4)]]),
    "o": (9.5, [[(5.4, 10.6), (2.6, 9), (0.9, 5.2), (1.6, 1.4), (4, 0), (6.8, 1.8), (8.2, 5.8), (7.4, 9.4), (5.4, 10.6)]]),
    "r": (7.5, [[(0.4, 8.8), (1.8, 10.4), (2.4, 8), (2, 0.2)], [(2.2, 5), (3.8, 8.4), (5.6, 10.4), (7.4, 10)]]),
    "t": (6.5, [[(3.2, 14.6), (2.6, 8), (2.4, 2.4), (3.2, 0.3), (4.8, 0.5), (6.4, 2.2)], [(0, 9.8), (3, 10.4), (6.4, 10.6)]]),
    "h": (10.5, [[(0.6, 17.2), (2.4, 19), (2.8, 16), (2.2, 8), (2, 0.2)],
                 [(2.2, 5), (4.2, 8.6), (6.6, 10.6), (8, 9), (7.6, 4), (7.8, 1), (9, 0.3), (10.6, 1.8)]]),
    "e": (8, [[(1.8, 4.8), (5, 6), (7, 8.4), (5.8, 10.6), (3.2, 9.6), (1, 5.6), (1.5, 1.4), (3.8, 0), (6, 1), (7.8, 3)]]),
    "n": (10.5, [[(0.4, 8.8), (1.8, 10.4), (2.4, 8), (2, 0.2)],
                 [(2.2, 5), (4.2, 8.6), (6.6, 10.6), (8, 9), (7.6, 4), (7.8, 1), (9, 0.3), (10.6, 1.8)]]),
    "a": (10, [[(8, 9.6), (5.8, 10.6), (2.8, 9), (0.9, 5), (1.4, 1), (3.2, 0.2), (5.6, 2.8), (7.6, 7.4)],
               [(8.3, 10.4), (7.6, 5), (7.6, 1.2), (8.6, 0.3), (10.2, 1.8)]]),
    "l": (5, [[(0.8, 17.2), (2.6, 19), (3, 15), (2.4, 6), (2.6, 1.4), (3.6, 0.2), (5.4, 1.8)]]),
    " ": (7, []),
}


def smooth(points, step=0.06):
    """Through the points by a curve (Catmull-Rom)."""
    p = [points[0]] + points + [points[-1]]
    out = []
    for i in range(1, len(p) - 2):
        a, b, c, d = p[i - 1:i + 3]
        t = 0.0
        while t < 1:
            out.append(tuple(0.5 * (2 * b[j] + (c[j] - a[j]) * t + (2 * a[j] - 5 * b[j] + 4 * c[j] - d[j]) * t * t
                                    + (3 * b[j] - a[j] - 3 * c[j] + d[j]) * t ** 3) for j in (0, 1)))
            t += step
    return out + [points[-1]]


def title_frames(text="Northern Channel"):
    gap, fine = 1.15, 4
    width = sum(PEN[c][0] + gap for c in text) - gap
    W, H = 232, 40
    ink = [0] * (W * fine * H * fine)
    x0, base = 128 - 12 - width / 2 - 2, 25.0
    nib = [(math.cos(math.radians(38)) * k / 6.0, math.sin(math.radians(38)) * k / 6.0) for k in range(-6, 7)]
    for c in text:
        adv, strokes = PEN[c]
        for stroke in strokes:
            for x, y in smooth(stroke):
                px, py = x0 + x + 0.2 * y, base - y
                for nx, ny in nib:
                    for ex, ey in ((0, 0), (-0.12, 0.2), (0.12, -0.2)):
                        qx, qy = int((px + nx * 0.86 + ex) * fine), int((py - ny * 0.86 + ey) * fine)
                        if 0 <= qx < W * fine and 0 <= qy < H * fine:
                            ink[qy * W * fine + qx] = 1
        x0 += adv + gap
    frames = []
    for half in range(2):
        f = Frame(116, H, 0, 0)
        for y in range(H):
            for x in range(116):
                n = sum(ink[(y * fine + b) * W * fine + ((half * 116 + x) * fine + a)] for a in range(fine) for b in range(fine))
                f.put(x, y, min(15, int(n * 15 / 13 + 0.5)))
        frames.append(f)
    return frames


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


WATER_PAL = 0x6006
EMBLEM_PAL = 0x6007

HERE = os.path.dirname(os.path.abspath(__file__))
PACK = os.path.join(HERE, "..", "content", "packs", "northern-channel")


def emblem_frame(pals):
    """The Twin Emblem's icon (twin_emblem.py), about its centre as the disc's item icons are."""
    rows = twin_emblem.pixels()
    colours = sorted({c for row in rows for c in row if c})
    pals.add(EMBLEM_PAL, [tuple(v << 3 for v in c) for c in colours])
    f = Frame(twin_emblem.SIZE, twin_emblem.SIZE, -twin_emblem.SIZE // 2, -twin_emblem.SIZE // 2, EMBLEM_PAL)
    for y, row in enumerate(rows):
        for x, c in enumerate(row):
            if c:
                f.put(x, y, colours.index(c) + 1)
    return f


def build_sprites():
    """The pack's sprite sets and palettes, written to its sprites/ folder."""
    out = os.path.join(PACK, "sprites")
    os.makedirs(out, exist_ok=True)
    pals = Palettes()
    waterfall_palette(pals)
    jet_palette(pals)
    write_sprites(os.path.join(out, "nch_waterfall.isprites"), waterfall_frames() + jet_frames() + spray_frames() + down_jet_frames())
    leech_palette(pals)
    write_sprites(os.path.join(out, "silt_leech.isprites"), leech_frames())
    wraith_palette(pals)
    write_sprites(os.path.join(out, "sluice_wraith.isprites"), wraith_frames())
    spout_palette(pals)
    write_sprites(os.path.join(out, "gargoyle_spout.isprites"), spout_frames())
    torch_palette(pals)
    write_sprites(os.path.join(out, "nch_ovl%d.isprites" % TORCH_SET), torch_frames())
    write_sprites(os.path.join(out, "nch_stage_name.isprites"), title_frames())
    write_sprites(os.path.join(out, "twin_emblem.isprites"), [emblem_frame(pals)])
    # The see-through water (render_channel.cpp): shallow, deep, its light, the crest's body and edge.
    pals.add(WATER_PAL, [(46, 104, 116), (10, 34, 58), (150, 220, 208), (112, 172, 182), (226, 248, 240)])
    pals.write(os.path.join(out, "northern_channel.palettes"))
    return pals


def main():
    pals = build_sprites()
    if "--preview" in sys.argv:
        out = sys.argv[sys.argv.index("--preview") + 1]
        os.makedirs(out, exist_ok=True)
        for name, pal, frames, cols in (("silt_leech", LEECH_PAL, leech_frames(), 8), ("sluice_wraith", WRAITH_PAL, wraith_frames(), 8),
                                        ("gargoyle_spout", SPOUT_PAL, [f for f in spout_frames() if f], 9),
                                        ("nch_waterfall", WATERFALL_PAL, waterfall_frames() + jet_frames() + spray_frames() + down_jet_frames(), 9),
                                        ("nch_torches", TORCH_PAL, torch_frames()[:15], 5)):
            write_png(os.path.join(out, name + ".png"), frame_sheet(frames, pals.table[pal], cols), 3)
        name = Pic(232, 40, argb((24, 24, 28)))
        for half, f in enumerate(title_frames()):
            for y in range(f.h):
                for x in range(f.w):
                    v = f.idx[y * f.w + x] * 16
                    if v:
                        name.put(half * 116 + x, y, (v, v, v))
        write_png(os.path.join(out, "nch_stage_name.png"), name, 4)


if __name__ == "__main__":
    main()
