#!/usr/bin/env python3
"""Builds the Northern Channel pack's rooms (content/packs/northern-channel).

The Northern Channel is an original stage (stage id "nch"): a gothic aqueduct
under the Castle Entrance, reached through an opening cut in the left wall of
the trapdoor shaft (no3_01), across from the unused save room. This script is
its layout, running west from the shaft: every room is drawn from boxes of the grid characters in
core/include/requiem/room.h ('#' block, '.' empty, '-' drop-through ledge,
'~' water), with a plain wall or far arches behind (backdrop), so the rooms can be reshaped by editing the plans below and
running it again:

    tools/northern_channel.py

It writes rooms/*.json and checks that every doorway has a matching opening
in the room on the other side. The design notes are in
docs/NORTHERN_CHANNEL.md.
"""
import json
import os
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
PACK = os.path.join(ROOT, "content", "packs", "northern-channel")
SQ = 16  # tiles to a map square


class Room:
    def __init__(self, rid, name, map_xy, size):
        self.id, self.name, self.map = rid, name, list(map_xy)
        self.w, self.h = size[0] * SQ, size[1] * SQ
        self.g = [["#"] * self.w for _ in range(self.h)]
        self.doors = []  # (side, first tile, last tile)
        self.spawn = None
        self.backdrop = "wall"  # or "arches": a room with depth
        self.enemies = []       # (definition, tile x, tile y, params or None), placed after mirror()

    def box(self, x0, y0, x1, y1, c="."):
        """Fills tiles x0..x1, y0..y1 (inclusive) with c."""
        for y in range(max(0, y0), min(self.h, y1 + 1)):
            for x in range(max(0, x0), min(self.w, x1 + 1)):
                self.g[y][x] = c

    def ledge(self, x0, x1, y):
        self.box(x0, y, x1, y, "-")

    def water(self, x0, y0, x1, y1):
        """Water over what is open in the box (walls stay walls)."""
        for y in range(max(0, y0), min(self.h, y1 + 1)):
            for x in range(max(0, x0), min(self.w, x1 + 1)):
                if self.g[y][x] in ".-":
                    self.g[y][x] = "~"

    def door(self, side, sq, rows=(8, 11), depth=3):
        """A doorway 4 tiles high (rows 8-11 of map square sq, floor below)
        in the left or right wall, or 3 tiles wide (columns rows[0]..rows[1]
        of square sq) in the top or bottom."""
        a, b = sq * SQ + rows[0], sq * SQ + rows[1]
        if side == "left":
            self.box(0, a, depth - 1, b)
        elif side == "right":
            self.box(self.w - depth, a, self.w - 1, b)
        elif side == "top":
            self.box(a, 0, b, depth - 1)
        else:
            self.box(a, self.h - depth, b, self.h - 1)
        self.doors.append((side, a, b))

    def json(self):
        rows = ["".join(r) for r in self.g]
        if self.spawn:
            x, y = self.spawn
            rows[y] = rows[y][:x] + "P" + rows[y][x + 1:]
        out = {"id": self.id, "stage": "nch", "name": self.name, "map": self.map, "backdrop": self.backdrop}
        if ART is None:
            out["grid"] = rows
        else:
            # A code room: the collision codes, the tile pictures (nch_art.py)
            # and a far background that repeats (half the room's speed).
            grid = ["".join(r) for r in self.g]
            out["size"] = [self.w, self.h]
            if self.spawn:
                out["spawn"] = list(self.spawn)
            out["codes"] = ["".join("%02x" % CODES[ch] for ch in row) for row in grid]
            out["fg"] = {"flags": 0, "rows": ["".join("%04x" % nch_art.tile_for(ART, grid, x, y) for x in range(self.w))
                                              for y in range(self.h)]}
            out["bg"] = {"width": 16, "height": 16, "scroll": 5, "flags": 0x1000, "rows": nch_art.bg_rows(ART, self.backdrop)}
        if self.enemies:  # at the middle of their tile (a floater's centre)
            out["enemies"] = [{"kind": k, "x": x * 16 + (0 if k == "nch_waterfall" else 8),
                               "y": y * 16 + (0 if k == "nch_waterfall" else 8), **({"params": p} if p is not None else {})}
                              for k, x, y, p in self.enemies]
        return out


import nch_art  # noqa: E402

# Collision codes (core/include/requiem/collision.h col::): empty, block,
# drop-through ledge, water.
CODES = {".": 0x00, "#": 0x03, "-": 0xE7, "~": 0xED}
ART = None  # the tile set, once nch_art has drawn it (None: grid rooms, no pictures)


def build():
    rooms = []

    # 0. The sluice gate: in from the trapdoor shaft on the right (rows 8-11),
    # along a short hall, down a hole at its left end.
    r = Room("nch_00", "Northern Channel: Sluice Gate", (1, 42), (1, 1))
    r.box(1, 4, 14, 11)
    r.door("right", 0)
    r.door("bottom", 0, (2, 4), 5)
    r.box(5, 2, 10, 3)            # a vault in the ceiling
    r.spawn = (12, 11)
    rooms.append(r)

    # 1. The overflow shaft: three squares straight down, ledges from side to
    # side, out at the bottom right.
    r = Room("nch_01", "Northern Channel: Overflow Shaft", (1, 43), (1, 3))
    r.box(2, 0, 13, 43)
    r.door("top", 0, (2, 4))
    r.door("right", 2)
    for i, y in enumerate(range(6, 41, 4)):
        if i % 2:
            r.ledge(8, 13, y)
        else:
            r.ledge(2, 7, y)
    r.box(2, 42, 6, 43, "~")      # a pool at the bottom
    r.spawn = (10, 43)
    rooms.append(r)

    # 2. The upper aqueduct: a long walk on the channel's wall. The walkway
    # breaks over the water in places; arches hang from the roof.
    r = Room("nch_02", "Northern Channel: Upper Aqueduct", (2, 45), (6, 1))
    r.backdrop = "arches"
    r.box(0, 3, 95, 11)           # the hall
    r.box(0, 12, 95, 14)          # the channel under the walkway
    r.water(0, 13, 95, 14)
    r.box(0, 12, 95, 12, "#")     # the walkway
    for x in (14, 34, 54, 74):    # gaps down into the water
        r.box(x, 12, x + 3, 12)
    for x in range(8, 92, 12):    # arches: piers down from the roof
        r.box(x, 3, x + 1, 5, "#")
    r.door("left", 0)
    r.door("right", 0)
    r.spawn = (4, 11)
    rooms.append(r)

    # 3. The cistern: a tall flooded hall. In at the top left, ledges down
    # to a door on the right halfway, and under the water a way on at the
    # bottom right.
    r = Room("nch_03", "Northern Channel: Cistern", (8, 45), (2, 3))
    r.backdrop = "arches"
    r.box(1, 3, 30, 46)
    r.door("left", 0)
    r.door("right", 1)
    r.door("right", 2)
    r.box(1, 12, 8, 12, "#")      # the landing inside the door
    for x0, y in ((12, 14), (20, 17), (26, 20), (16, 22), (6, 25), (14, 28), (24, 28)):
        r.ledge(x0, x0 + 5, y)
    r.box(26, 28, 30, 28, "#")    # the floor at the right-hand door
    r.water(1, 31, 30, 46)        # the flooded bottom square
    r.box(10, 38, 20, 40, "#")    # a sunken block
    r.box(25, 44, 30, 46, "#")    # the step up to the way on
    r.spawn = (4, 11)
    rooms.append(r)

    # 4. The falls gallery: platforms between waterfalls over a deep pit.
    r = Room("nch_04", "Northern Channel: Falls Gallery", (10, 46), (3, 1))
    r.backdrop = "arches"
    r.box(0, 3, 47, 11)
    r.box(6, 12, 41, 14)          # the pit
    r.water(6, 14, 41, 14)
    for x0, y in ((9, 10), (16, 8), (23, 10), (30, 8), (36, 10)):
        r.ledge(x0, x0 + 3, y)
    r.door("left", 0)
    r.door("right", 0)
    r.spawn = (3, 11)
    rooms.append(r)

    # 5. The lock tower: three squares high; in from the gallery halfway up
    # and from the drowned passage at the bottom, out to the high gallery
    # at the top and the lower conduit at the bottom.
    r = Room("nch_05", "Northern Channel: Lock Tower", (13, 45), (1, 3))
    r.box(2, 2, 13, 43)
    r.door("left", 1)
    r.door("left", 2)
    r.door("right", 0)
    r.door("right", 2)
    for i, y in enumerate(range(12, 41, 4)):
        if i % 2:
            r.ledge(3, 8, y)
        else:
            r.ledge(7, 12, y)
    r.box(13, 12, 15, 12, "#")    # the sill under the top door
    r.box(0, 28, 2, 28, "#")      # under the gallery's door
    r.water(2, 41, 13, 43)
    r.spawn = (8, 43)
    rooms.append(r)

    # 6. The drowned passage: under the water from the cistern to the tower.
    r = Room("nch_06", "Northern Channel: Drowned Passage", (10, 47), (3, 1))
    r.box(0, 4, 47, 11)
    r.box(14, 2, 18, 3)           # air pockets
    r.box(30, 2, 34, 3)
    r.water(0, 6, 47, 11)
    for x in (10, 22, 38):        # pillars to swim round
        r.box(x, 4, x + 1, 8, "#")
    r.door("left", 0)
    r.door("right", 0)
    r.spawn = (3, 11)
    rooms.append(r)

    # 7. The high gallery: a walk under the vaults, holes down into the
    # lower conduit's roof space.
    r = Room("nch_07", "Northern Channel: High Gallery", (14, 45), (4, 1))
    r.backdrop = "arches"
    r.box(0, 4, 63, 11)
    for x in range(6, 60, 10):
        r.box(x, 2, x + 4, 3)     # vaults
    for x0, y in ((20, 8), (40, 8)):
        r.ledge(x0, x0 + 4, y)
    r.door("left", 0)
    r.door("right", 0)
    r.spawn = (3, 11)
    rooms.append(r)

    # 8. The lower conduit: a half-flooded pipe with steps up and down.
    r = Room("nch_08", "Northern Channel: Lower Conduit", (14, 47), (4, 1))
    r.box(0, 5, 63, 11)
    r.box(12, 12, 50, 13)         # the sunken middle
    r.water(12, 10, 50, 13)
    r.box(24, 5, 27, 8, "#")      # a low beam to duck under
    r.door("left", 0)
    r.door("right", 0)
    r.spawn = (3, 11)
    rooms.append(r)

    # 9. The reservoir: a great flooded hall; in at the top left and bottom
    # left, out to the right halfway. (A room for parallax scenery.)
    r = Room("nch_09", "Northern Channel: Reservoir", (18, 45), (3, 3))
    r.backdrop = "arches"
    r.box(1, 2, 46, 45)
    r.door("left", 0)
    r.door("left", 2)
    r.door("right", 1)
    r.box(0, 12, 6, 12, "#")      # the top door's balcony
    r.box(40, 28, 47, 28, "#")    # the right door's landing
    for x0, y in ((10, 15), (18, 18), (26, 15), (34, 18), (30, 22), (22, 25), (14, 28),
                  (24, 31), (34, 25)):
        r.ledge(x0, x0 + 4, y)
    r.water(1, 33, 46, 45)        # the flooded bottom
    r.box(0, 44, 46, 45, "#")     # the floor
    r.spawn = (3, 11)
    rooms.append(r)

    # 10. The long channel: east along the water, a walk with pits.
    r = Room("nch_10", "Northern Channel: Long Channel", (21, 46), (6, 1))
    r.backdrop = "arches"
    r.box(0, 3, 95, 11)
    for x in range(12, 88, 16):   # pits into the channel
        r.box(x, 12, x + 4, 14)
        r.water(x, 13, x + 4, 14)
    for x in range(20, 92, 16):   # buttresses
        r.box(x, 3, x + 2, 6, "#")
    r.door("left", 0)
    r.door("right", 0)
    r.spawn = (3, 11)
    rooms.append(r)

    # 11. The channel's end: the way on is left for later.
    r = Room("nch_11", "Northern Channel: Channel's End", (27, 46), (1, 1))
    r.box(1, 3, 13, 11)
    r.door("left", 0)
    r.spawn = (6, 11)
    rooms.append(r)
    return rooms


def mirror(rooms):
    """The level runs west from the shaft (the owner's choice: other stages
    will take the ground to the east). The plans above are drawn running
    east; every room but the first is turned left for right, about the
    overflow shaft's column (map x 1), so x becomes 3 - x - width. The first
    room stays as drawn: its doorway faces the trapdoor shaft on its right,
    and its hole (columns 2-4) still drops into the shaft, which is open
    across its whole top."""
    sides = {"left": "right", "right": "left", "top": "top", "bottom": "bottom"}
    for r in rooms:
        if r.id == "nch_00":
            continue
        r.g = [row[::-1] for row in r.g]
        if r.spawn:
            r.spawn = (r.w - 1 - r.spawn[0], r.spawn[1])
        r.doors = [(sides[sd], a, b) if sd in ("left", "right")
                   else (sd, a, b) if (r.id, sd) == ("nch_01", "top")  # under the first room's hole
                   else (sd, r.w - 1 - b, r.w - 1 - a)
                   for sd, a, b in r.doors]
        r.map[0] = 3 - r.map[0] - r.w // SQ


# A gargoyle spout's params: which way it spouts (0 down, 1 left, 2 right)
# plus 4 times its delay in frames before its first jet.
DOWN, LEFT, RIGHT = 0, 1, 2


def spout(x, y, facing, delay=0):
    return ("gargoyle_spout", x, y, facing + 4 * delay)


def leech(x, y):
    return ("silt_leech", x, y)


# The enemies, by room, in the rooms' tiles as they are after mirror()
# (docs/NORTHERN_CHANNEL.md). The mermen are the disc's. A spout sits in
# the open tile against its wall or ceiling; one in a wall sits 3 tiles over
# the ledge it guards, at the height of Alucard's sword (and of his chest).
ENEMIES = {
    "nch_01": [leech(4, 11), leech(10, 15), leech(4, 27), leech(10, 31)],
    "nch_02": [("sluice_wraith", 60, 7), ("sluice_wraith", 24, 7)],
    "nch_03": [spout(1, 17, RIGHT), ("merman", 7, 40), ("merman", 15, 36)],
    "nch_04": [spout(13, 3, DOWN, 0), spout(19, 3, DOWN, 30), spout(26, 3, DOWN, 60), spout(33, 3, DOWN, 90)],
    "nch_05": [spout(2, 17, RIGHT, 0), spout(2, 33, RIGHT, 0), spout(13, 13, LEFT, 105), spout(13, 29, LEFT, 105),
               leech(5, 21), leech(5, 37)],
    "nch_06": [leech(16, 9), leech(22, 9), leech(40, 9), ("merman", 30, 9)],
    "nch_07": [("sluice_wraith", 32, 6)],
    "nch_08": [leech(20, 11), leech(28, 11), leech(44, 11), leech(37, 9), leech(38, 9), ("merman", 32, 12)],
    "nch_09": [leech(11, 19), leech(27, 19), leech(11, 26), leech(16, 38), leech(34, 38),
               ("merman", 10, 38), ("merman", 21, 40), ("merman", 38, 38)],
    "nch_10": [("sluice_wraith", 73, 7), ("sluice_wraith", 41, 7), ("sluice_wraith", 25, 7)],
}


# Waterfalls (scenery, drawn by the "nch_waterfall" definition): top-left
# tile, width and height in tiles (height even), and in front of everything
# or behind the room's tiles.
def fall(x, y, w, h, front=False):
    assert h % 2 == 0, "a waterfall's height is a whole number of 32 px runs"
    return ("nch_waterfall", x, y, w | (h << 8) | (0x10000 if front else 0))


FALLS = {
    "nch_03": [fall(24, 3, 4, 28)],
    "nch_04": [fall(6, 3, 2, 12), fall(22, 3, 3, 12), fall(40, 3, 2, 12), fall(30, 3, 1, 12, front=True)],
    "nch_09": [fall(6, 2, 2, 32), fall(38, 2, 3, 32), fall(30, 2, 1, 32, front=True)],
}


def place_enemies(rooms):
    for r in rooms:
        for k, x, y, *params in ENEMIES.get(r.id, []) + FALLS.get(r.id, []):
            assert r.g[y][x] != "#", f"{r.id}: {k} at ({x}, {y}) is in a wall"
            if k == "gargoyle_spout":
                facing = params[0] & 3
                bx, by = {DOWN: (x, y - 1), LEFT: (x + 1, y), RIGHT: (x - 1, y)}[facing]
                assert r.g[by][bx] == "#", f"{r.id}: spout at ({x}, {y}) has no wall behind it"
            r.enemies.append((k, x, y, params[0] if params else None))


def check(rooms):
    """Every doorway must meet an opening in the room beside it."""
    at = {}
    for r in rooms:
        for sx in range(r.w // SQ):
            for sy in range(r.h // SQ):
                at[(r.map[0] + sx, r.map[1] + sy)] = r
    bad = []
    for r in rooms:  # the owner's rule: below the castle's ground (rows 45 on, but the way in)
        if r.map[1] < 45 and r.id not in ("nch_00", "nch_01"):
            bad.append(f"{r.id} starts at map row {r.map[1]}: keep the stage at row 45 or lower")
        for side, a, b in r.doors:
            for t in range(a, b + 1):
                if side in ("left", "right"):
                    gx = r.map[0] * SQ + (-1 if side == "left" else r.w)
                    gy = r.map[1] * SQ + t
                else:
                    gx = r.map[0] * SQ + t
                    gy = r.map[1] * SQ + (-1 if side == "top" else r.h)
                o = at.get((gx // SQ, gy // SQ))
                if o is None:
                    continue  # a way out of the stage (a teleport)
                lx, ly = gx - o.map[0] * SQ, gy - o.map[1] * SQ
                if o.g[ly][lx] == "#":
                    bad.append(f"{r.id} {side} door tile {t}: {o.id} is solid at ({lx}, {ly})")
    return bad


def main():
    rooms = build()
    mirror(rooms)
    place_enemies(rooms)
    bad = check(rooms)
    if bad:
        print("\n".join(bad))
        return 1
    global ART
    ART = nch_art.build_tiles()
    os.makedirs(os.path.join(PACK, "art"), exist_ok=True)
    ART.write(os.path.join(PACK, "art", "nch.tiles"))
    nch_art.build_sprites()
    out = os.path.join(PACK, "rooms")
    os.makedirs(out, exist_ok=True)
    for r in rooms:
        with open(os.path.join(out, r.id + ".json"), "w") as f:
            json.dump(r.json(), f, indent=1)
            f.write("\n")
    print(f"{len(rooms)} rooms written to {out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
