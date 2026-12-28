"""Paints the Northern Channel's rooms: original pixel art, drawn by code.

Each room is painted whole (its stone, the arcades behind it, its ledges and
fittings), then cut into 16 x 16 tiles, the same tiles shared (cut()). Light
falls from the upper left. Everything is worked out as a brightness from 0 to
1 and set down in a short ramp of colours with a little ordered dithering, so
it reads as pixel art. Nothing here is taken from the game.

Far backgrounds are 512 x 256 and repeat (layer flag WRAP_WHOLE), scrolling
at half the room's speed.
"""
import math

from nch_art import Pic, argb, hashed

T = 16
BAYER = [0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5]


def ramp(*stops, n=12):
    """n colours through the stops (dark to light), as ARGB."""
    out = []
    for i in range(n):
        t = i * (len(stops) - 1) / (n - 1)
        k = min(int(t), len(stops) - 2)
        u = t - k
        out.append(argb(tuple(int(round(a + (b - a) * u)) for a, b in zip(stops[k], stops[k + 1]))))
    return out


class Theme:
    def __init__(self, stone, back, metal, moss, far, light, period=128, half=40, bars=False, damp=0.3):
        self.stone, self.back, self.metal, self.moss, self.far = stone, back, metal, moss, far
        self.light, self.period, self.half, self.bars, self.damp = light, period, half, bars, damp


BRONZE = ramp((14, 10, 12), (60, 36, 26), (124, 80, 44), (190, 140, 76), (244, 220, 150))
VERDIGRIS = ramp((8, 16, 20), (22, 54, 54), (52, 104, 92), (106, 160, 134), (188, 220, 190))
IRON = ramp((8, 8, 14), (34, 34, 46), (70, 70, 84), (122, 122, 132), (196, 196, 196))
BONE = ramp((26, 18, 20), (90, 70, 60), (160, 138, 110), (226, 212, 176))
MOSS = ramp((8, 20, 16), (22, 50, 30), (50, 88, 42), (104, 136, 62))
WEED = ramp((4, 20, 24), (12, 52, 50), (30, 92, 76), (84, 146, 104))

THEMES = {
    "aqueduct": Theme(ramp((8, 9, 12), (32, 35, 36), (74, 78, 70), (122, 126, 108), (168, 170, 146), (218, 216, 188)),
                      ramp((6, 7, 14), (18, 22, 36), (36, 44, 60), (62, 72, 86)),
                      VERDIGRIS, MOSS, "aqueduct", (150, 170, 190)),
    "tower": Theme(ramp((10, 7, 9), (40, 30, 30), (86, 68, 58), (134, 110, 88), (178, 154, 122), (226, 206, 166)),
                   ramp((8, 5, 12), (26, 18, 32), (52, 38, 52), (86, 66, 76)),
                   BRONZE, MOSS, "tower", (190, 150, 110), half=34),
    "drowned": Theme(ramp((4, 9, 13), (18, 38, 44), (44, 76, 78), (82, 120, 114), (130, 164, 148), (188, 212, 184)),
                     ramp((3, 7, 14), (10, 24, 36), (22, 48, 60), (42, 78, 86)),
                     VERDIGRIS, WEED, "drowned", (90, 170, 170), bars=True, damp=0.6),
    "reservoir": Theme(ramp((8, 7, 16), (34, 32, 54), (74, 72, 102), (118, 118, 146), (166, 168, 186), (222, 222, 226)),
                       ramp((6, 5, 16), (20, 18, 42), (40, 38, 72), (68, 68, 106)),
                       BRONZE, MOSS, "reservoir", (150, 150, 220), half=46),
}
THEMES["save"] = Theme(ramp((12, 10, 14), (52, 48, 52), (108, 104, 100), (164, 160, 148), (212, 208, 190), (250, 246, 226)),
                       ramp((6, 10, 18), (14, 32, 46), (30, 62, 72), (66, 104, 104)), BRONZE, MOSS, "tower", (190, 170, 120))
THEMES["loading"] = THEMES["save"]


# --- noise and textures ----------------------------------------------------------

def noise(cell, seed, size=256):
    """Smooth noise, size x size, that repeats; 0 to 1."""
    n = size // cell
    lat = [[hashed(seed, i, j) % 1000 / 999.0 for i in range(n)] for j in range(n)]
    ease = [(k / cell) ** 2 * (3 - 2 * k / cell) for k in range(cell)]
    out = []
    for y in range(size):
        a, b, v = lat[y // cell], lat[(y // cell + 1) % n], ease[y % cell]
        line = [p + (q - p) * v for p, q in zip(a, b)]
        out.append([line[x // cell] + (line[(x // cell + 1) % n] - line[x // cell]) * ease[x % cell] for x in range(size)])
    return out


def masonry(seed, courses, widths, rough, mortar):
    """A 256 x 256 wall of dressed blocks as brightness, repeating. Every
    block has its own shade, worn corners, a lit top and left edge that breaks
    up, and a face of soft facets."""
    big, small, fine = noise(32, seed), noise(8, seed + 1), noise(4, seed + 2)
    tex = [[0.0] * 256 for _ in range(256)]
    y0 = row = 0
    while y0 < 256:
        h = courses[row % len(courses)]
        x0, col = 0, 0
        start = hashed(seed, row, 77) % 24
        while x0 < 256:
            w = widths[hashed(seed, row, col) % len(widths)]
            if 256 - x0 - w < 14:
                w = 256 - x0
            tone = 0.46 + (hashed(seed, row, col, 3) % 100 - 50) / 420.0
            for y in range(h):
                yy = y0 + y
                for x in range(w):
                    xx = (x0 + x + start) & 255
                    wear = (small[yy][xx] - 0.5) * 3.2
                    e = min(x, w - 1 - x, y, h - 1 - y) + wear * (0.5 if min(x, w - 1 - x) + min(y, h - 1 - y) > 6 else 1.0)
                    if min(x, y) < 1 or e < 0.3:
                        v = mortar
                    else:
                        # The face: facets where the noise steps, over a slow drift.
                        f = big[yy][xx] * 0.6 + small[yy][xx] * 0.4
                        v = tone + (f - 0.5) * rough + (fine[yy][xx] - 0.5) * rough * 0.35
                        if y - wear * 0.6 < 2.2 or x - wear * 0.6 < 2.0:
                            v += 0.2 if fine[yy][xx] > 0.28 else 0.05
                        elif h - y + wear * 0.6 < 3.2 or w - x + wear * 0.6 < 3.0:
                            v -= 0.16
                        if small[yy][xx] < 0.2 and fine[yy][xx] < 0.42:
                            v -= 0.14     # pits
                    tex[yy][xx] = v
            x0 += w
            col += 1
        y0 += h
        row += 1
    return tex


_made = {}


def made(key, fn, *a):
    if key not in _made:
        _made[key] = fn(*a)
    return _made[key]


def wall_tex():
    return made("wall", masonry, 11, [20, 28, 16, 24, 40], [28, 36, 44, 24, 32], 0.34, 0.1)


def back_tex():
    return made("back", masonry, 23, [16, 12, 16, 20], [24, 20, 30, 16], 0.26, 0.16)


def cloud():
    return made("cloud", noise, 16, 5)


def grain():
    return made("grain", noise, 4, 9)


# --- a canvas ----------------------------------------------------------------------

class Canvas:
    """A room being painted: ARGB pixels (0 shows the far background)."""

    def __init__(self, w, h):
        self.w, self.h = w, h
        self.px = [0] * (w * h)

    def tone(self, x, y, r, v):
        """Brightness v (0-1) in ramp r, dithered a little."""
        if 0 <= x < self.w and 0 <= y < self.h:
            n = len(r)
            k = v * (n - 1) + (BAYER[(y & 3) * 4 + (x & 3)] - 7.5) / 26.0
            self.px[y * self.w + x] = r[0 if k < 0.5 else n - 1 if k >= n - 1.5 else int(k + 0.5)]

    def put(self, x, y, c):
        if 0 <= x < self.w and 0 <= y < self.h:
            self.px[y * self.w + x] = c

    def shade(self, x, y, k):
        """Darkens (k < 1) or lightens what is there."""
        if 0 <= x < self.w and 0 <= y < self.h:
            c = self.px[y * self.w + x]
            if c:
                r, g, b = (c >> 16) & 255, (c >> 8) & 255, c & 255
                self.px[y * self.w + x] = argb((min(255, int(r * k)), min(255, int(g * k)), min(255, int(b * k))))

    def blob(self, cx, cy, rx, ry, r, lo=0.15, hi=0.85, keep=None):
        """A rounded form lit from the upper left."""
        for y in range(int(cy - ry), int(cy + ry) + 1):
            for x in range(int(cx - rx), int(cx + rx) + 1):
                dx, dy = (x + 0.5 - cx) / rx, (y + 0.5 - cy) / ry
                d = dx * dx + dy * dy
                if d <= 1 and (keep is None or keep(x, y)):
                    lit = 0.5 - 0.42 * dx - 0.5 * dy - 0.25 * d
                    self.tone(x, y, r, lo + (hi - lo) * max(0.0, min(1.0, lit)) if d < 0.86 or lit > 0.5 else lo * 0.4)

    def slab(self, x0, y0, x1, y1, r, base=0.5):
        """A dressed block, bevelled."""
        g = grain()
        for y in range(int(y0), int(y1) + 1):
            for x in range(int(x0), int(x1) + 1):
                v = base + (g[y & 255][x & 255] - 0.5) * 0.14
                if y == int(y0) or x == int(x0):
                    v += 0.26
                elif y == int(y1) or x == int(x1):
                    v -= 0.26
                self.tone(x, y, r, v)


# --- the arcade behind a room --------------------------------------------------------

def arch(dx, dy, half):
    """How far inside a pointed arch's opening a point is (px; below 0 out of
    it). dx from its middle, dy below its springing (negative above)."""
    dx = abs(dx)
    if dy >= 0:
        return half - dx
    big = half * 1.55
    return big - math.hypot(dx + big - half, dy)


def behind(room, th, x, y, floor, tier, centre):
    """The wall behind the room at a pixel: (brightness, ramp) or None where
    the far background shows through an opening. `floor` is the row (px) the
    arcade stands on, `tier` its height."""
    gx, gy = x & 255, y & 255
    up = floor - y            # height over the arcade's floor
    if up < 0 or up >= tier * 8:
        return back_tex()[gy][gx] * 0.8, th.back
    level = up % tier
    p = th.period if room.w > 16 else 256
    k = (x - centre + p // 2) % p - p // 2      # from the arch's middle
    spring = min(84, tier - 76)
    inside = arch(k, spring - level, th.half)
    sill = 22
    if level < sill:                            # a parapet under the openings
        if level >= sill - 5:
            return 0.86 - (sill - level) * 0.09, th.back
        if level >= sill - 7:
            return 0.12, th.back
        q = abs(k) % 24
        if q in (0, 23):
            return 0.2, th.back
        d = max(abs(q - 12) / 9.0, abs(level - 8) / 6.0)
        return (0.62 if 0.8 < d < 1.0 and (q < 12) else 0.3 if d < 0.8 else 0.5), th.back
    if inside > 0:
        if inside < 2:
            return 0.08, th.back                # the opening's far edge, in shadow
        if th.bars or (x - k) in room.barred:
            bar = (k + 128) % 12
            if bar < 3 or (level % 40 < 3):
                return (0.8, 0.5, 0.2)[min(bar, 2) if bar < 3 else level % 40], th.metal
        return None
    if inside > -11:                            # the arch's moulding, cut in wedges
        if level > spring:
            a = math.atan2(level - spring + 6, abs(k) + 1.0)
            joint = int(a * 14) % 2 == 0 and (a * 14) % 1 < 0.14
        else:
            joint = level % 18 == 0
        v = {0: 0.3, 1: 0.95, 2: 0.8, 3: 0.55, 4: 0.3, 5: 0.7, 6: 0.85, 7: 0.75, 8: 0.6, 9: 0.45, 10: 0.2}[int(-inside)]
        if k > 0 and level <= spring:           # its right-hand jamb faces away from the light
            v *= 0.75
        return (0.14 if joint else v), th.back
    # Pilasters between the arches, with a capital at the springing and a base.
    c = (x - centre) % p - p // 2
    r = 9
    near = abs(level - spring)
    if near < 7:
        r = 11 + (6 - near) // 2
    elif level < sill + 8:
        r = 12
    if abs(c) <= r and level < tier - 26:
        u = c / (r + 1.0)
        v = 0.78 - 0.55 * u * u - 0.32 * u
        if near < 7:
            v += (0.2, -0.1, 0.12, 0.0, -0.2, 0.1, 0.05)[near]
        elif c % 5 == 0:
            v -= 0.22                          # flutes
        return max(0.05, v), th.back
    if tier - 14 <= level < tier - 4:           # a string course over each tier
        return (0.14, 0.4, 0.62, 0.9, 0.7, 0.5, 0.62, 0.8, 0.5, 0.2)[int(tier - 5 - level)], th.back
    return back_tex()[gy][gx], th.back


# --- painting a room ---------------------------------------------------------------------

def solid_at(room, x, y):
    if x < 0 or y < 0 or x >= room.w * T or y >= room.h * T:
        # Past an edge: as the edge itself, so doorways run on out of it.
        x, y = min(max(x, 0), room.w * T - 1), min(max(y, 0), room.h * T - 1)
    c = room.g[y // T][x // T]
    if c == "#":
        return True
    if c == "/":
        return (y & 15) >= 15 - (x & 15)
    if c == "\\":
        return (y & 15) >= (x & 15)
    return False


def paint(room):
    if room.kind == "loading_room":
        return paint_loading(room)
    th = THEMES[room.theme]
    W, H = room.w * T, room.h * T
    # Barred arches in the long rooms: the one nearest each grate.
    room.barred = set()
    if room.w > 16:
        centre = W // 2 if room.w <= 32 else 128
        for d in room.decor:
            if d[0] == "grate":
                room.barred.add(centre + round(((d[1] + d[3] / 2) * T - centre) / th.period) * th.period)
    cv = Canvas(W, H)
    solid = [[solid_at(room, x, y) for x in range(W)] for y in range(H)]
    FAR = 99
    # Runs of stone up, down, left and right to the open (px), and the same in
    # the open to the stone above.
    up = [[0] * W for _ in range(H)]
    down = [[0] * W for _ in range(H)]
    left = [[0] * W for _ in range(H)]
    right = [[0] * W for _ in range(H)]
    roof = [[FAR] * W for _ in range(H)]
    prev, proof = [FAR] * W, [0] * W
    for y in range(H):
        s = solid[y]
        prev = up[y] = [(min(p + 1, FAR) if v else 0) for p, v in zip(prev, s)]
        proof = roof[y] = [(0 if v else min(p + 1, FAR)) for p, v in zip(proof, s)]
        n = FAR
        for x in range(W):
            n = min(n + 1, FAR) if s[x] else 0
            left[y][x] = n
        n = FAR
        for x in range(W - 1, -1, -1):
            n = min(n + 1, FAR) if s[x] else 0
            right[y][x] = n
    prev = [FAR] * W
    for y in range(H - 1, -1, -1):
        prev = down[y] = [(min(p + 1, FAR) if v else 0) for p, v in zip(prev, solid[y])]
    # How deep in the stone (a chamfer distance), for its darkness.
    deep = [[0.0] * W for _ in range(H)]
    for y in range(H):
        a, d, s = deep[y - 1] if y else None, deep[y], solid[y]
        for x in range(W):
            if s[x]:
                v = d[x - 1] + 1 if x else 200.0
                if a:
                    v = min(v, a[x] + 1, (a[x - 1] + 1.4) if x else 200.0, (a[x + 1] + 1.4) if x < W - 1 else 200.0)
                else:
                    v = min(v, 200.0)
                d[x] = v
    for y in range(H - 1, -1, -1):
        a, d, s = deep[y + 1] if y < H - 1 else None, deep[y], solid[y]
        for x in range(W - 1, -1, -1):
            if s[x]:
                v = d[x]
                if x < W - 1:
                    v = min(v, d[x + 1] + 1)
                if a:
                    v = min(v, a[x] + 1, (a[x + 1] + 1.4) if x < W - 1 else 200.0, (a[x - 1] + 1.4) if x else 200.0)
                d[x] = v

    floor = (room.h - 4) * T if room.h == 16 else (room.h - 3) * T
    tier = 176
    centre = W // 2 if room.w <= 32 else 128
    wt, cl, gr = wall_tex(), cloud(), grain()
    ox, oy = (room.map[0] * 256) & 255, (room.map[1] * 256) & 255
    table = room.table * T if any("~" in row for row in room.g) and not room.bells else (0 if room.bells else H + 999)
    black = argb((4, 4, 8))
    for y in range(H):
        gy = (y + oy) & 255
        for x in range(W):
            gx = (x + ox) & 255
            if not solid[y][x]:
                b = behind(room, th, x, y, floor, tier, centre)
                if b is None:
                    continue
                v, r = b
                over = roof[y][x]
                v *= 0.62 + 0.38 * min(over, 40) / 40.0          # the shade under the roof
                v *= 0.86 + 0.3 * (cl[(y >> 1) & 255][(x >> 1) & 255] - 0.3)
                if y > table - 40:                               # damp near the water
                    v *= 0.85
                    if cl[gy][gx] * 0.7 + gr[gy][gx] * 0.34 + min(0.0, (y - table) / 80.0) > 0.7 and r is th.back:
                        cv.tone(x, y, th.moss, v * 0.45)
                        continue
                cv.tone(x, y, r, v * 0.92)
                continue
            d = deep[y][x]
            if d > 66:
                cv.put(x, y, black)
                continue
            u, n, l, rr = up[y][x], down[y][x], left[y][x], right[y][x]
            v = wt[gy][gx] + 0.06
            if u <= 9:                                           # the coping of a floor
                j = (x + ox * 1) % 34
                v = (0.98, 0.9, 0.72, 0.66, 0.62, 0.56, 0.4, 0.14, 0.24)[u - 1] + (gr[gy][gx] - 0.5) * 0.18
                if u <= 6 and j == 0:
                    v = 0.12
                elif u <= 6 and j == 1:
                    v += 0.1
                if u <= 2 and gr[(gy * 3) & 255][gx] < 0.2:      # chips
                    v = 0.45
            elif n <= 11:                                        # the cornice under a ceiling
                q = (x + ox) % 10
                v = (0.1, 0.3, 0.52, 0.78, 0.2, 0.44, 0.5, 0.56, 0.6, 0.86, 0.2)[n - 1]
                if 5 <= n <= 9:
                    v = v if q < 6 else 0.1
                    if q == 0:
                        v += 0.2
                v *= 0.92
            elif min(l, rr) <= (12 if ((y + oy) >> 4) & 1 else 8):  # dressed corner stones
                e = min(l, rr)
                v = 0.6 + (gr[gy][gx] - 0.5) * 0.16 + (cl[gy][gx] - 0.5) * 0.2
                if (y + oy) & 15 == 0:
                    v = 0.12
                elif (y + oy) & 15 == 1:
                    v += 0.16
                elif (y + oy) & 15 == 15:
                    v -= 0.14
                if e == (12 if ((y + oy) >> 4) & 1 else 8):
                    v = 0.14
                if e <= 2:
                    v += 0.22 if l <= rr else -0.24              # lit on the side facing left
            fade = 1.0 if d < 22 else max(0.1, 1.0 - (d - 22) / 46.0)
            v = max(0.0, v) * fade
            # Green: moss on the tops, slime by and under the water.
            damp = cl[(gy + 40) & 255][gx] * 0.72 + gr[gy][(gx + 9) & 255] * 0.2 + cl[(gx * 2) & 255][(gy * 2) & 255] * 0.1
            wet = y > table - 24
            if (u <= 7 and damp > 0.62 + u * 0.03 - (0.12 if wet else 0) and room.theme not in ("save",)) or \
                    (wet and d < 26 and damp > (0.64 if y > table else 0.7)):
                cv.tone(x, y, th.moss, v * 0.95 + 0.06)
                continue
            # Water stains running down under the copings.
            if 9 < u < 60 and cl[(gx * 3) & 255][7] > 0.7 and gr[gy][gx] > 0.3:
                v *= 0.74
            cv.tone(x, y, th.stone, v)
    details(cv, room, th, solid, up, table)
    for item in room.decor:
        DECOR[item[0]](cv, room, th, *item[1:])
    ledges(cv, room, th)
    return cv


def details(cv, room, th, solid, up, table):
    """Grass and weed on the floors, roots and drips under the ceilings."""
    W, H = cv.w, cv.h
    if room.theme == "save":
        return
    cl = cloud()
    for y in range(8, H - 8):
        for x in range(W):
            if solid[y][x] == solid[y - 1][x]:
                continue
            if solid[y][x]:     # a floor
                h = hashed(room.map[0], x, y) % 100
                m = cl[(y + 40) & 255][x & 255]
                if m > 0.6 and h < 46:
                    n = 2 + h % 4 + (4 if y > table and h % 3 == 0 else 0)
                    lean = (h % 3) - 1
                    for k in range(n):
                        cv.tone(x + (lean if k > n // 2 else 0), y - 1 - k, th.moss, 0.25 + 0.6 * k / n)
            else:               # a ceiling: roots, moss hanging down
                h = hashed(room.map[0], x, y, 5) % 100
                m = cl[y & 255][(x + 90) & 255]
                if m > 0.66 and h < 34:
                    n = 3 + hashed(x, y) % 14
                    for k in range(n):
                        cv.tone(x + int(math.sin(k * 0.5 + h) * 0.8), y + k, th.moss, 0.7 - 0.55 * k / n)


def ledges(cv, room, th):
    """Stone shelves on iron brackets, let into the wall behind."""
    gr = grain()
    for ty, row in enumerate(room.g):
        x = 0
        while x < room.w:
            if row[x] != "-":
                x += 1
                continue
            x0 = x
            while x < room.w and row[x] == "-":
                x += 1
            a, b, y0 = x0 * T, x * T - 1, ty * T
            for px in range(a, b + 1):
                for k in range(16):      # its shadow on the wall
                    cv.shade(px + 3, y0 + 9 + k, 0.5 + k / 34.0)
            for px in range(a + 2, b - 1):
                j = (px - a) % 32
                for k in range(9):
                    v = (0.96, 0.84, 0.66, 0.6, 0.55, 0.48, 0.3, 0.5, 0.16)[k] + (gr[(y0 + k) & 255][px & 255] - 0.5) * 0.2
                    if k < 6 and j == 0:
                        v = 0.14
                    if px == a + 2:
                        v += 0.16
                    if px == b - 2:
                        v -= 0.2
                    cv.tone(px, y0 + k, th.stone, v)
                if hashed(px, ty, 8) % 7 == 0 and cloud()[y0 & 255][px & 255] > 0.45 and room.theme != "save":
                    for k in range(hashed(px, ty) % 7):
                        cv.tone(px, y0 + 7 + k, th.moss, 0.62 - k * 0.05)
            for bx, way in ((a + 7, 1), (b - 7, -1)):   # the brackets: a scroll of iron
                for k in range(13):
                    cv.tone(bx, y0 + 9 + k, th.metal, 0.55)
                    cv.tone(bx + 1, y0 + 9 + k, th.metal, 0.25)
                for k in range(26):
                    t = k / 25.0 * math.pi / 2
                    cx, cy = bx + way * int(12 * (1 - math.cos(t))), y0 + 21 - int(11 * math.sin(t))
                    cv.tone(cx, cy, th.metal, 0.7)
                    cv.tone(cx, cy + 1, th.metal, 0.3)
                cv.blob(bx + way * 5, y0 + 13, 2.6, 2.6, th.metal)


# --- fittings ----------------------------------------------------------------------------
#
# Positions are tiles (they may be halves); y the row the thing starts at, or
# the floor row a standing thing stands on.

def link(cv, x, y, k, r, dim=1.0):
    if k % 6 < 4:
        if k % 12 < 6:
            cv.tone(x - 1, y, r, 0.72 * dim)
            cv.tone(x + 1, y, r, 0.36 * dim)
            if k % 6 in (0, 3):
                cv.tone(x, y, r, 0.6 * dim)
        else:
            cv.tone(x, y, r, 0.62 * dim)
    else:
        cv.tone(x, y, r, 0.4 * dim)


def d_lamp_chain(cv, room, th, x, top, bottom):
    for k, y in enumerate(range(top * T, bottom * T + 1)):
        link(cv, x * T + 8, y, k, IRON)


def d_chain(cv, room, th, x, y, n):
    for k in range(int(n * T)):
        link(cv, int(x * T) + 8, int(y * T) + k, k, IRON, 0.8)
    cv.blob(x * T + 8, (y + n) * T + 3, 5, 5, IRON)
    cv.blob(x * T + 8, (y + n) * T + 3, 2, 2, IRON, 0.0, 0.1)


def d_wheel(cv, room, th, x, y, r):
    """A sluice wheel on the back wall: rim, spokes, hub, and its rack."""
    cx, cy = x * T + 8, y * T
    for yy in range(int(cy - r * 2.1), int(cy + r * 2.1)):    # the rack it lifts
        for k in range(8):
            cv.tone(int(cx + r + 3 + k), yy, IRON, (0.6, 0.5, 0.42, 0.36, 0.3, 0.26, 0.2, 0.1)[k] if yy % 9 > 2 or k > 3 else 0.06)
    for yy in range(int(cy - r - 5), int(cy + r + 6)):
        for xx in range(int(cx - r - 5), int(cx + r + 6)):
            dx, dy = xx + 0.5 - cx, yy + 0.5 - cy
            d = math.hypot(dx, dy)
            a = math.atan2(dy, dx)
            lit = 0.5 - 0.3 * (dx + dy) / (r * 1.2)
            if r < d < r + 5 and math.sin(a * 16) > 0.1:
                cv.tone(xx, yy, th.metal, lit * 0.8)
            elif r - 5 < d <= r:
                cv.tone(xx, yy, th.metal, lit + (0.24 if d > r - 1.5 else -0.2 if d < r - 4 else 0))
            elif d <= 7:
                cv.tone(xx, yy, th.metal, 0.9 - d * 0.09 if d > 3 else 0.12)
            elif d <= r - 5:
                q = abs(math.sin(a * 3)) * d
                if q < 2.6:
                    cv.tone(xx, yy, th.metal, 0.7 - q * 0.17)


def d_pipe_v(cv, room, th, x, y, n):
    x0, y0 = int(x * T), int(y * T)
    for yy in range(y0, y0 + n * T):
        k = (yy - y0) % 48
        wide = 7 if k < 6 else 5
        for dx in range(-wide, wide + 1):
            u = dx / (wide + 1.0)
            v = 0.75 - 0.5 * u * u - 0.42 * u
            if k in (0, 5):
                v -= 0.3
            cv.tone(x0 + 8 + dx, yy, th.metal, max(0.05, v))


def d_pipe_h(cv, room, th, x, y, n):
    x0, y0 = int(x * T), int(y * T)
    for xx in range(x0, x0 + n * T):
        k = (xx - x0) % 64
        wide = 8 if k < 7 else 6
        for dy in range(-wide, wide + 1):
            u = dy / (wide + 1.0)
            v = 0.72 - 0.45 * u * u - 0.45 * u
            if k in (0, 6):
                v -= 0.3
            cv.tone(xx, y0 + 8 + dy, th.metal, max(0.05, v))
        if k == 34:                                  # it hangs from straps
            for yy in range(y0 - 16, y0 + 1):
                cv.tone(xx, yy, IRON, 0.5)
                cv.tone(xx + 1, yy, IRON, 0.25)
        if hashed(xx, y0) % 23 == 0:                 # and leaks
            for d in range(hashed(xx) % 12):
                cv.tone(xx, y0 + 15 + d, th.moss, 0.6 - d * 0.04)


def d_grate(cv, room, th, x, y, w, h):
    """A barred opening in the back wall, dark behind."""
    if room.w > 16:
        return      # an arch of the arcade, barred (paint)
    x0, y0, x1, y1 = int(x * T), int(y * T), int((x + w) * T) - 1, int((y + h) * T) - 1
    mid, half = (x0 + x1) / 2.0, (x1 - x0) / 2.0
    for yy in range(y0 - 5, y1 + 6):
        for xx in range(x0 - 5, x1 + 6):
            d = arch(xx - mid, yy - (y0 + half * 0.9), half)
            if yy > y1:
                if d > -5:
                    cv.tone(xx, yy, th.back, (0.95, 0.75, 0.55, 0.4, 0.15)[yy - y1 - 1])
            elif d > 0:
                bx, by = (xx - x0) % 10, (yy - y0) % 26
                if bx in (4, 5, 6) or by < 3:
                    cv.tone(xx, yy, IRON, (0.75, 0.5, 0.25)[bx - 4] if bx in (4, 5, 6) else 0.5 - by * 0.12)
                else:
                    cv.tone(xx, yy, th.back, 0.03 + 0.05 * (d > 6))
            elif d > -5:
                cv.tone(xx, yy, th.back, (0.3, 0.9, 0.75, 0.55, 0.2)[int(-d)] * (1 if xx < mid else 0.75))


def d_statue(cv, room, th, x, y):
    """A hooded keeper of the waters on a plinth, holding a tall key."""
    cx, fy = int(x * T) + 8, int(y * T)
    st = th.stone
    cv.slab(cx - 15, fy - 6, cx + 15, fy - 1, st, 0.42)
    cv.slab(cx - 12, fy - 18, cx + 12, fy - 7, st, 0.5)
    cv.slab(cx - 14, fy - 21, cx + 14, fy - 18, st, 0.62)
    for yy in range(fy - 66, fy - 21):           # the robe, in folds
        t = (yy - (fy - 66)) / 45.0
        half = 6.5 + 4.5 * t + 1.2 * math.sin(t * 5)
        for xx in range(int(cx - half), int(cx + half) + 1):
            u = (xx - cx) / half
            v = 0.6 - 0.34 * u - 0.2 * u * u + 0.16 * math.sin(xx * 1.15 + t * 2.4)
            if abs(u) > 0.9:
                v = 0.1
            cv.tone(xx, yy, st, v)
    cv.blob(cx, fy - 62, 9, 7, st)               # shoulders
    cv.blob(cx, fy - 73, 6.4, 8, st)             # the hood
    cv.blob(cx - 1, fy - 71, 3.4, 5, st, 0.0, 0.12)
    cv.tone(cx - 2, fy - 72, st, 0.4)
    for yy in range(fy - 60, fy - 22):           # the key
        cv.tone(cx - 9, yy, th.metal, 0.8)
        cv.tone(cx - 8, yy, th.metal, 0.35)
    for a in range(24):
        t = a / 24.0 * math.tau
        cv.tone(int(cx - 8 + 4 * math.cos(t)), int(fy - 64 + 4 * math.sin(t)), th.metal, 0.6 - 0.3 * math.sin(t))
    for yy in (fy - 28, fy - 24):
        for k in range(4):
            cv.tone(cx - 13 + k, yy, th.metal, 0.7)
    cv.blob(cx - 7, fy - 50, 3, 2.6, st)         # its hands on it
    cv.blob(cx - 6, fy - 45, 3, 2.6, st)


def d_bones(cv, room, th, x, y):
    cx, fy = int(x * T) + 8, int(y * T)
    for k, (dx, w, dy) in enumerate(((-14, 9, 2), (-5, 11, 3), (4, 8, 2), (-9, 7, 5))):
        for i in range(w):
            cv.tone(cx + dx + i, fy - dy + (i // 4 if k % 2 else -(i // 4)), BONE, 0.75 if i not in (0, w - 1) else 0.95)
            cv.tone(cx + dx + i, fy - dy + 1 + (i // 4 if k % 2 else -(i // 4)), BONE, 0.3)
    for k in range(5):                           # ribs
        for t in range(8):
            cv.tone(cx + 2 + k * 3 + int(2 * math.sin(t / 7.0 * math.pi)), fy - 3 - t, BONE, 0.7 - t * 0.04)
    cv.blob(cx - 12, fy - 8, 4.4, 4.2, BONE, 0.25, 1.0)
    cv.slab(cx - 14, fy - 5, cx - 11, fy - 3, BONE, 0.6)
    for dx in (-14, -11):
        cv.blob(cx + dx, fy - 8, 1.4, 1.5, BONE, 0.0, 0.05)


def d_window(cv, room, th, x, y):
    """A round window of leaded glass, moonlight in it."""
    cx, cy, r = x * T + 8, y * T + 24, 26
    glass = [ramp((8, 14, 40), (30, 70, 130), (120, 190, 220)), ramp((10, 30, 34), (30, 110, 104), (150, 230, 200)),
             ramp((30, 12, 40), (96, 50, 120), (200, 160, 230)), ramp((44, 24, 10), (160, 100, 40), (250, 220, 140))]
    for yy in range(int(cy - r - 7), int(cy + r + 8)):
        for xx in range(int(cx - r - 7), int(cx + r + 8)):
            dx, dy = xx + 0.5 - cx, yy + 0.5 - cy
            d = math.hypot(dx, dy)
            a = math.atan2(dy, dx)
            if r <= d < r + 7:
                v = (0.15, 0.95, 0.8, 0.5, 0.7, 0.45, 0.12)[int(d - r)] - 0.22 * (dx + dy) / r
                cv.tone(xx, yy, th.back, max(0.05, v))
            elif d < r:
                petal = r * (0.62 + 0.3 * abs(math.cos(a * 4)))
                seam = abs(math.sin(a * 4)) * d < 1.1 or abs(d - petal) < 1.1 or abs(d - 8) < 1.1
                if seam:
                    cv.put(xx, yy, argb((8, 8, 14)))
                else:
                    pane = 3 if d < 8 else (int((a + math.pi) / math.pi * 4) % 2) if d < petal else 2
                    cv.tone(xx, yy, glass[pane], 0.62 - 0.3 * dy / r + 0.16 * math.sin(dx * 0.6 + dy * 0.9))


def d_gate(cv, room, th, x, y):
    """The great water gate: bronze leaves under a carved arch, chained shut."""
    cx, fy, half = int(x * T) + 8, int(y * T), 40
    spring = fy - 66
    for yy in range(fy - 130, fy):
        for xx in range(cx - half - 18, cx + half + 19):
            dx, dy = xx + 0.5 - cx, yy - spring
            d = arch(dx, dy, half)
            if d <= -18 or (d <= -12 and yy > spring and yy % 30 < 2):
                continue
            if d <= 0:                              # the arch, in three steps
                k = -d
                v = (0.2, 0.98, 0.86, 0.6, 0.2, 0.7, 0.8, 0.74, 0.66, 0.58, 0.2, 0.9, 0.8, 0.66, 0.6, 0.5, 0.4, 0.12)[min(17, int(k))]
                if dx > 0:
                    v *= 0.8
                a = math.atan2(-dy, abs(dx) + 1) if dy < 0 else 0
                if 5 <= k < 10 and ((a * 16) % 1 < 0.16 if dy < 0 else yy % 16 == 0):
                    v = 0.14
                cv.tone(xx, yy, th.stone, v)
                continue
            if abs(dx) < 1.5:
                cv.tone(xx, yy, th.metal, 0.03)
                continue
            # The leaves: rows of panels, each with a wave worked in it.
            px, py = int(abs(dx) - 2) % 18, (yy - spring) % 22
            v = 0.42 - 0.18 * dx / half + 0.1 * (cloud()[yy & 255][xx & 255] - 0.5)
            if px in (0, 17) or py in (0, 21):
                v = 0.78 if px == 0 or py == 0 else 0.12
            elif px in (1, 16) or py in (1, 20):
                v = 0.2 if px == 1 or py == 1 else 0.6
            else:
                w = math.sin((px + (dx < 0) * 9) * 0.7 + py * 0.5) + math.sin(py * 0.9)
                v += 0.22 if w > 0.7 else -0.12 if w < -0.7 else 0
            if d < 3:
                v *= 0.4
            cv.tone(xx, yy, th.metal, v)
    for side in (-1, 1):                            # ring handles in beasts' mouths
        hx = cx + side * 12
        cv.blob(hx, fy - 44, 6, 6, th.metal)
        for a in range(40):
            t = a / 40.0 * math.tau
            cv.tone(int(hx + 6 * math.cos(t)), int(fy - 36 + 7 * math.sin(t)), th.metal, 0.9 if math.sin(t) < 0 else 0.5)
        cv.tone(hx - 2, fy - 46, th.metal, 0.0)
        cv.tone(hx + 2, fy - 46, th.metal, 0.0)
    for k in range(64):                             # chains across it, and their lock
        for side in (-1, 1):
            link(cv, cx + side * (k - 32), fy - 60 + int(k * 0.62), k, IRON, 1.1)
    cv.slab(cx - 6, fy - 46, cx + 6, fy - 33, BRONZE, 0.6)
    cv.blob(cx, fy - 40, 2, 3, BRONZE, 0.0, 0.05)
    # The keystone: a face with water running from its mouth, long dry.
    ky = spring - 58
    cv.slab(cx - 11, ky - 12, cx + 11, ky + 12, th.stone, 0.6)
    cv.blob(cx, ky, 9, 11, th.stone, 0.3, 1.0)
    for dx in (-4, 4):
        cv.blob(cx + dx, ky - 2, 2.2, 1.8, th.stone, 0.0, 0.06)
    cv.blob(cx, ky + 6, 3.2, 3, th.stone, 0.0, 0.08)


DECOR = {"lamp_chain": d_lamp_chain, "chain": d_chain, "wheel": d_wheel, "pipe_v": d_pipe_v, "pipe_h": d_pipe_h, "grate": d_grate,
         "statue": d_statue, "bones": d_bones, "window": d_window, "gate": d_gate}


# --- the loading room ---------------------------------------------------------------------

def paint_loading(room):
    """A carved water gate hanging in the dark: two sea beasts hold up an
    arch, waves on its keystone, and the walk between the red doors."""
    cv = Canvas(256, 256)
    white = THEMES["save"].stone
    teal = ramp((6, 14, 24), (16, 46, 60), (34, 88, 96), (92, 150, 140))
    deep = ramp((6, 8, 24), (20, 26, 62), (44, 56, 104), (104, 122, 160))
    black = argb((0, 0, 0))
    for i in range(256 * 256):
        cv.px[i] = black
    cl, gr = cloud(), grain()
    mid, spring = 127.5, 126
    for y in range(40, 192):                         # the wall between the doors: scales
        for x in range(256):
            rx, ry = (x - mid) / 122.0, (y - spring) / 78.0
            if y < spring and rx * rx + ry * ry > 1:
                continue
            if y >= 176:
                v = (0.9, 0.62, 0.5, 0.2, 0.36, 0.42, 0.44, 0.44, 0.42, 0.4, 0.36, 0.34, 0.2, 0.6, 0.5, 0.2)[y - 176]
                cv.tone(x, y, BRONZE, v * (0.9 if x % 32 else 0.4))
                continue
            row = (y + 4) // 9
            sx, sy = (x + (row % 2) * 8) % 16 - 7.5, (y + 4) % 9
            d = math.hypot(sx, sy - 0.5)
            v = 0.2 if 7.4 < d < 8.6 else 0.62 - d * 0.045
            shade = 0.55 + 0.45 * min(1.0, (y - 48) / 90.0) if y < 138 else 1.0
            cv.tone(x, y, teal if hashed(row, (x + (row % 2) * 8) // 16) % 5 else deep, v * shade)
    for x0 in (62, 186):                             # two bands of bronze up the wall
        for y in range(70, 176):
            for k in range(9):
                cv.tone(x0 + k, y, BRONZE, (0.15, 0.8, 0.5, 0.3, 0.55, 0.3, 0.5, 0.35, 0.1)[k] + (0.2 if y % 12 < 2 and 2 < k < 6 else 0))
    for y in range(28, 140):                         # the arch over it
        for x in range(256):
            rx, ry = (x - mid) / 122.0, (y - spring) / 80.0
            if y > spring:
                continue
            r = math.hypot(rx, ry)
            if 0.86 < r <= 1.08:
                k = (r - 0.86) / 0.22
                a = math.atan2(-ry, rx)
                v = 0.25 if k < 0.06 else 0.9 if k < 0.16 else 0.35 if k < 0.24 else 0.62 if k < 0.78 else 0.3 if k < 0.84 else 0.95 if k < 0.94 else 0.2
                if 0.24 <= k < 0.78:                 # a running wave cut in the face
                    w = math.sin(a * 34 + math.sin(k * 6) * 1.6)
                    v = 0.82 if w > 0.35 else 0.28 if w < -0.5 else 0.55
                cv.tone(x, y, white, v - 0.14 * rx + (gr[y][x] - 0.5) * 0.12)
    # The keystone: a shell over a shield.
    for y in range(26, 84):
        for x in range(98, 158):
            dx, dy = x + 0.5 - 128, y - 62
            d = math.hypot(dx, dy * 1.05)
            if dy < 8 and d < 30 + 2.4 * math.cos(math.atan2(dy, dx) * 18):
                a = math.atan2(dy, dx)
                v = 0.62 + 0.3 * math.sin(a * 18) * min(1, d / 14.0) - 0.006 * dx - d * 0.006
                cv.tone(x, y, white, 0.12 if d > 28.6 else v)
    for y in range(58, 88):
        half = 13 - max(0, y - 72) * 0.8
        for x in range(int(128 - half), int(128 + half) + 1):
            e = min(x - (128 - half), 128 + half - x, y - 58)
            cv.tone(x, y, white if e < 3 else deep, (0.95, 0.7, 0.2)[int(e)] if e < 3 else 0.4 - (y - 70) * 0.012)
    for x in range(120, 137):                        # three waves on it
        for k in range(3):
            cv.tone(x, 66 + k * 5 + int(1.6 * math.sin(x * 0.9 + k)), white, 0.85)
    # The beasts: a long scaled neck curling down each side, a finned head in.
    for side in (-1, 1):
        path = []
        for k in range(150):
            t = k / 149.0
            px = 128 + side * (118 - 40 * math.sin(t * 2.6) * (1 - t) - 4 * math.sin(t * 9))
            path.append((px, 206 - 128 * t, 13 - 7.5 * t))
        for px, py, r in path:
            for yy in range(int(py - 2), int(py + 2)):
                for xx in range(int(px - r), int(px + r) + 1):
                    u = (xx - px) / r
                    scale = 0.12 * math.sin(yy * 1.0 + abs(u) * 4) + 0.08 * math.sin(xx * 1.3)
                    cv.tone(xx, yy, white, 0.1 if abs(u) > 0.92 else 0.62 - 0.36 * u - 0.24 * u * u + scale)
            if int(py) % 9 == 0:                     # its back fin
                for k in range(int(6 + r * 0.4)):
                    cv.tone(int(px + side * (r + k)), int(py + k * 0.7), teal, 0.9 - k * 0.07)
                    cv.tone(int(px + side * (r + k)), int(py + k * 0.7 + 1), teal, 0.4)
        # The head: a long jaw, open, with fangs; a crest of fins behind it.
        hx, hy = path[-1][0] - side * 4, path[-1][1] - 2
        for k in range(7):
            for d in range(22 - k * 2):
                fx, fy = hx + side * (4 + d * (0.95 - k * 0.07)), hy - 3 - d * (0.1 + k * 0.2)
                cv.tone(int(fx), int(fy), teal, 0.95 - d * 0.035)
                cv.tone(int(fx), int(fy) + 1, teal, 0.5)
                cv.tone(int(fx), int(fy) + 2, teal, 0.25)
        for k in range(26):                          # upper jaw, tapering to a hooked snout
            t = k / 25.0
            top = hy - 7 + 6 * t * t
            for yy in range(int(top), int(hy + 4 - t * 2)):
                cv.tone(int(hx - side * k), yy, white, 0.92 - (yy - top) * 0.07 - (0.12 if side > 0 else 0) if yy > top else 0.98)
        for k in range(21):                          # lower jaw, hanging open
            top = hy + 6 + k * 0.32
            for yy in range(int(top), int(top + 5 - k * 0.12)):
                cv.tone(int(hx + side * 3 - side * k), yy, white, 0.7 - (yy - top) * 0.13)
            for yy in range(int(hy + 4 - k * 0.08), int(top)):
                cv.tone(int(hx + side * 3 - side * k), yy, deep, 0.05)
        for k in (9, 14, 19, 23):                    # fangs
            for d in range(5 if k == 23 else 3):
                cv.tone(int(hx - side * k), int(hy + 2 + d), BONE, 0.95)
        cv.blob(hx, hy - 1, 9, 8, white)
        cv.blob(hx - side * 5, hy - 3, 2.6, 2, BRONZE, 0.4, 1.0)
        cv.tone(int(hx - side * 5), int(hy - 3), BRONZE, 0.0)
        for k in range(8):                           # the brow
            cv.tone(int(hx - side * (1 + k)), int(hy - 6 + k * 0.3), white, 0.12)
        for k in range(10):                          # and a horn swept back
            cv.tone(int(hx + side * (1 + k)), int(hy - 8 - k * 0.55), BONE, 0.9)
            cv.tone(int(hx + side * (1 + k)), int(hy - 7 - k * 0.55), BONE, 0.45)
    # The floor: capped stone, a frieze under it, fading out.
    for y in range(192, 226):
        for x in range(256):
            k = y - 192
            if k < 8:
                v = (0.98, 0.9, 0.7, 0.64, 0.58, 0.5, 0.34, 0.1)[k]
                if x % 32 == 0 and k < 7:
                    v = 0.1
                cv.tone(x, y, white, v + (gr[y][x] - 0.5) * 0.14)
            elif k < 22:
                w = math.sin(x * math.tau / 32) * 3 + 15
                v = 0.85 if abs(k - w) < 1.6 else 0.45 if k > w else 0.2
                cv.tone(x, y, teal, v)
            elif k < 25:
                cv.tone(x, y, white, (0.8, 0.5, 0.15)[k - 22])
            else:
                cv.tone(x, y, white, max(0.0, 0.3 - (k - 25) * 0.04) * (cl[y][x] + 0.3))
    return cv


# --- far backgrounds ------------------------------------------------------------------------

FAR = {
    "aqueduct": ramp((4, 6, 14), (12, 20, 34), (26, 42, 58), (48, 72, 86), (92, 122, 126)),
    "tower": ramp((6, 4, 10), (22, 14, 24), (44, 30, 38), (74, 54, 54), (120, 92, 76)),
    "drowned": ramp((2, 6, 14), (6, 20, 34), (12, 42, 56), (26, 72, 82), (74, 126, 120)),
    "reservoir": ramp((5, 4, 16), (16, 14, 40), (34, 34, 72), (62, 66, 112), (118, 126, 168)),
}


def far_background(kind):
    """512 x 256, repeating both ways: arcades going off into mist, three deep."""
    r = FAR[kind]
    cv = Canvas(512, 256)
    cl, big = cloud(), made("mist", noise, 64, 31)
    # (period, half-width of its arches, tier, spring, shift, brightness, haze)
    layers = {
        "aqueduct": [(64, 20, 128, 74, 0, 0.42), (128, 44, 256, 150, 40, 0.24), (256, 96, 256, 128, 100, 0.1)],
        "tower": [(64, 18, 64, 34, 16, 0.4), (128, 40, 128, 66, 0, 0.24), (256, 100, 256, 140, 60, 0.1)],
        "drowned": [(64, 22, 128, 60, 8, 0.36), (128, 46, 256, 120, 70, 0.22), (256, 104, 256, 150, 20, 0.09)],
        "reservoir": [(64, 24, 256, 176, 0, 0.44), (128, 48, 256, 150, 64, 0.26), (512, 200, 256, 110, 0, 0.1)],
    }[kind]
    for y in range(256):
        for x in range(512):
            mist = 0.6 * big[y][x & 255] + 0.4 * cl[y][(x // 2) & 255]
            v = 0.5 + 0.3 * (mist - 0.5)
            if kind in ("reservoir", "drowned"):       # shafts of light falling through it
                s = (x + y // 2) % 256
                if 90 < s < 124 or 150 < s < 162:
                    v += 0.1
            for p, half, tier, spring, shift, tone in layers:
                level = (y + shift) % tier
                level = tier - level
                k = (x + shift * 2 + p // 2) % p - p // 2
                d = arch(k, spring - level, half)
                if d > 0 and level > (6 if tier > 64 else 4):
                    continue
                edge = 0.09 if -3 < d <= -1 and k < 0 else 0.05 if -2 < d <= 0 else 0.0
                course = -0.03 if (level % 12 == 0 or (k + (level // 12 % 2) * 9) % 18 == 0) else 0.0
                top = 0.08 if tier - 3 < level or 4 < level <= 6 else 0.0
                v = tone + (mist - 0.5) * 0.16 + edge + (course + top) * (1.2 if tone < 0.3 else 0.7)
            if kind == "tower":                        # great wheels turning over in the dark
                for cx, cy, rr in ((150, 90, 44), (214, 150, 26), (420, 60, 34)):
                    d = math.hypot(x - cx, y - cy)
                    if d < rr + 4:
                        a = math.atan2(y - cy, x - cx)
                        if rr - 7 < d < rr + (3 if math.sin(a * 14) > 0 else 0) or d < 7 or abs(math.sin(a * 3)) * d < 3:
                            v = 0.3 + 0.1 * (cx - x + cy - y) / rr
            cv.tone(x, y, r, max(0.0, min(1.0, v * 1.18)))
    return cv


# --- into tiles ----------------------------------------------------------------------------

def cut(cv, tiles):
    """The canvas as rows of picture numbers in the tile set (0: nothing there)."""
    rows = []
    for ty in range(cv.h // T):
        row = []
        for tx in range(cv.w // T):
            px = []
            for y in range(T):
                at = (ty * T + y) * cv.w + tx * T
                px += cv.px[at:at + T]
            if not any(px):
                row.append(0)
                continue
            p = Pic(T, T)
            p.px = px
            row.append(tiles.add(tuple(px), p))
        rows.append(row)
    return rows
