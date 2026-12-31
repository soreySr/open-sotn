"""The Northern Channel's layout: its rooms, water, enemies, torches and items.

Read by tools/northern_channel.py, which checks the plans, has them painted
and writes the pack. Plans are drawn running east; mirror() turns them west.
Grid characters are those of core/include/requiem/room.h: '#' block, '.' open,
'-' drop-through ledge, '~' water, '/' and '\\\\' 45-degree floors.

One water table serves the whole deep level: absolute tile row 765, the first
row under the floors of map row 47 (WATER_ROW). Water is always held by
stone: check() refuses a water tile with an open tile beside or below it.
"""
SQ = 16  # tiles to a map square
WATER_ROW = 47 * SQ + 13

DOOR_ROWS = (6, 9)          # where the castle's red doors and loading rooms have their doorways


class Room:
    def __init__(self, rid, name, map_xy, size, theme):
        self.id, self.name, self.map = rid, name, list(map_xy)
        self.w, self.h = size[0] * SQ, size[1] * SQ
        self.g = [["#"] * self.w for _ in range(self.h)]
        self.theme = theme      # how it is painted (nch_paint.THEMES)
        self.doors = []         # (side, first tile, last tile)
        self.spawn = None
        self.enemies = []       # (definition, tile x, tile y, params or None), placed after mirror()
        self.objects = []       # room objects, px, placed after mirror()
        self.decor = []         # (what, tile x, tile y, *more), in plan tiles, mirrored
        self.kind = None        # "save_room" or "loading_room"
        self.mirrored = True
        self.bells = False      # its water may stand at other heights (air under a roof)

    @property
    def table(self):
        """The room's own row of the shared water table."""
        return WATER_ROW - self.map[1] * SQ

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

    def ramp(self, x, floor, steps, up=True):
        """A 45-degree rise (or fall) of `steps` tiles whose first tile is at
        x, starting from the floor row `floor` (its top). Solid underneath."""
        for k in range(steps):
            cx = x + k
            y = floor - 1 - k if up else floor - steps + k
            self.g[y][cx] = "/" if up else "\\"
            self.box(cx, y + 1, cx, floor + 2, "#")

    def door(self, side, sq, rows=(8, 11), depth=3):
        """A doorway 4 tiles high (rows 8-11 of map square sq, floor below)
        in the left or right wall, or some columns wide in the top or bottom."""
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

    def seal(self):
        """Stone round the room's edges, two tiles deep, but for its doorways."""
        for x in range(self.w):
            for y in range(self.h):
                edge = min(x, self.w - 1 - x) < 2
                side = "left" if x < 2 else "right"
                if edge and not any(sd == side and a <= y <= b for sd, a, b in self.doors):
                    self.g[y][x] = "#"

    def add(self, what, x, y, *more):
        self.decor.append((what, x, y, *more))


def build():
    rooms = []

    # 0. The sluice gate: in from the loading room on the right (rows 8-11),
    # along a short hall, down a hole at its left end. Not mirrored.
    # Its door stands two tiles higher than the stage's own doorways: the
    # height of the castle's red doors and of the loading room behind it.
    r = Room("nch_00", "Northern Channel: Sluice Gate", (1, 42), (1, 1), "aqueduct")
    r.mirrored = False
    r.box(1, 4, 14, 11)
    r.box(11, 10, 14, 11, "#")    # the landing before the door
    r.ramp(9, 12, 2)
    r.door("right", 0, DOOR_ROWS)
    r.door("bottom", 0, (2, 4), 5)
    r.box(4, 3, 11, 3)            # a vault in the ceiling
    r.box(6, 2, 9, 2)
    r.add("wheel", 7.5, 8, 26)
    r.spawn = (12, 9)
    rooms.append(r)

    # 1. The overflow shaft: three squares straight down, ledges from side to
    # side, out at the bottom; a shallow pool sunk in its floor.
    r = Room("nch_01", "Northern Channel: Overflow Shaft", (1, 43), (1, 3), "aqueduct")
    r.box(2, 0, 13, 43)
    r.door("top", 0, (2, 4))
    r.box(2, 0, 10, 1, "#")       # the roof, under the first room's floor, but for its hole (columns 2-4 once turned)
    r.door("right", 2)
    for i, y in enumerate(range(6, 38, 4)):
        if i % 2:
            r.ledge(8, 13, y)
        else:
            r.ledge(2, 7, y)
    r.box(12, 19, 14, 21)         # a niche in the wall for a torch
    r.box(3, 38, 5, 38, "#")      # the lip of the pool's spout
    r.box(2, 38, 2, 38, "#")
    r.box(3, 44, 8, 45)           # the pool: one tile of water, one down from the floor
    r.water(3, 45, 8, 45)
    r.add("pipe_v", 1, 4, 30)
    r.add("grate", 9, 26, 3, 4)
    r.spawn = (10, 43)
    rooms.append(r)

    # 2. The upper aqueduct: a long walk on the channel's wall. The walkway
    # breaks over the water in places and climbs a bridge in the middle.
    r = Room("nch_02", "Northern Channel: Upper Aqueduct", (2, 45), (6, 1), "aqueduct")
    r.box(0, 3, 95, 11)
    r.box(3, 13, 92, 14)          # the channel, in its culvert
    r.water(3, 13, 92, 14)
    for x, n in ((13, 4), (30, 5), (62, 4), (79, 5)):  # gaps down into the water
        r.box(x, 12, x + n - 1, 12)
    r.ramp(41, 12, 2)             # the bridge
    r.box(43, 10, 52, 12, "#")
    r.ramp(53, 12, 2, up=False)
    r.box(41, 13, 54, 14, "#")    # its pier stands in the channel...
    r.box(43, 14, 52, 14, "~")    # ...which runs on through its arch
    for x in (43, 52):
        r.box(x, 13, x, 14, "#")
    r.box(43, 13, 52, 14, "#")
    for x in range(8, 92, 12):    # piers hanging from the roof
        r.box(x, 3, x + 1, 4 if 40 < x < 56 else 5, "#")
    r.ledge(30, 34, 8)
    r.ledge(72, 76, 8)
    r.door("left", 0)
    r.door("right", 0)
    for x in (22, 70):
        r.add("grate", x, 5, 4, 5)
    r.spawn = (4, 11)
    rooms.append(r)

    # 3. The cistern: a tall flooded hall. In at the top left, ledges down
    # to a door on the right in its second square, and under the water a way
    # on at the bottom right. Stone steps climb out of the water.
    r = Room("nch_03", "Northern Channel: Cistern", (8, 45), (2, 4), "drowned")
    r.box(1, 3, 30, 60)
    r.door("left", 0)
    r.door("right", 1)
    r.door("right", 3)
    r.box(0, 12, 8, 13, "#")      # the landing inside the door
    for x0, y in ((11, 15), (18, 18), (24, 21), (15, 22), (6, 25), (14, 28), (8, 32), (16, 35), (7, 39)):
        r.ledge(x0, x0 + 5, y)
    r.box(23, 28, 31, 30, "#")    # the floor at the right-hand door
    r.box(27, 31, 31, 33, "#")
    r.box(27, 5, 30, 8)           # a high shelf with something on it
    r.box(26, 9, 31, 10, "#")
    r.ledge(20, 24, 13)
    r.water(0, 45, 31, 60)
    r.box(1, 43, 5, 61, "#")      # steps out of the water
    r.box(6, 47, 9, 61, "#")
    r.box(10, 51, 13, 61, "#")
    r.box(14, 55, 16, 61, "#")
    r.box(17, 58, 19, 61, "#")
    r.box(20, 49, 24, 51, "#")    # a sunken block
    r.ledge(18, 23, 42)
    r.add("pipe_v", 29, 34, 20)
    r.add("statue", 15, 55)
    r.add("grate", 3, 17, 3, 5)
    r.spawn = (4, 11)
    rooms.append(r)

    # 4. The falls gallery: platforms between waterfalls over a deep pit.
    r = Room("nch_04", "Northern Channel: Falls Gallery", (10, 46), (3, 1), "aqueduct")
    r.box(0, 3, 47, 11)
    r.box(6, 12, 41, 14)          # the pit
    r.water(6, 13, 41, 14)
    for x0, y in ((9, 10), (16, 8), (23, 10), (30, 8), (36, 10)):
        r.ledge(x0, x0 + 3, y)
    r.box(22, 14, 26, 14, "#")
    r.door("left", 0)
    r.door("right", 0)
    r.spawn = (3, 11)
    rooms.append(r)

    # 5. The lock tower: in from the gallery halfway up and, under the water,
    # from the drowned passage; out to the high gallery at the top, a save
    # room beside the gallery's door and the lower conduit further down.
    r = Room("nch_05", "Northern Channel: Lock Tower", (13, 45), (1, 4), "tower")
    r.box(2, 2, 13, 60)
    r.door("left", 1)
    r.door("left", 3)
    r.door("right", 0)
    r.door("right", 1)
    r.door("right", 2)
    r.box(0, 28, 5, 29, "#")      # the gallery's landing
    r.box(11, 28, 15, 29, "#")    # the save room's
    r.box(11, 12, 15, 13, "#")    # the high gallery's
    r.box(11, 44, 15, 45, "#")    # the conduit's
    for x0, x1, y in ((4, 9, 16), (8, 13, 20), (5, 9, 24), (5, 10, 32), (2, 6, 36), (5, 10, 40)):
        r.ledge(x0, x1, y)
    r.water(0, 45, 15, 60)
    for x0, y in ((10, 57), (5, 53), (9, 50), (5, 47)):  # stones to climb out by
        r.box(x0, y, x0 + 3, y + 1, "#")
    r.add("wheel", 7.5, 6, 30)
    r.add("chain", 3, 2, 12)
    r.add("chain", 12, 14, 6)
    r.spawn = (3, 27)
    rooms.append(r)

    # 6. The drowned passage: flooded to its roof, between the cistern and
    # the tower, with two bells of air.
    r = Room("nch_06", "Northern Channel: Drowned Passage", (10, 48), (3, 1), "drowned")
    r.bells = True
    r.box(0, 5, 47, 11)
    r.box(8, 3, 40, 12)
    r.box(12, 1, 18, 2)           # the bells
    r.box(29, 1, 35, 2)
    r.water(0, 3, 47, 12)
    for x in (10, 22, 38):        # pillars to swim round
        r.box(x, 3, x + 1, 7, "#")
    r.box(20, 11, 25, 12, "#")
    r.door("left", 0)
    r.door("right", 0)
    r.water(0, 8, 47, 11)
    r.add("statue", 16, 13)
    r.add("bones", 30, 13)
    r.spawn = (3, 11)
    rooms.append(r)

    # 7. The high gallery: a walk under the vaults.
    r = Room("nch_07", "Northern Channel: High Gallery", (14, 45), (4, 1), "tower")
    r.box(0, 4, 63, 11)
    for x in range(6, 60, 10):
        r.box(x, 2, x + 4, 3)     # vaults
    r.ramp(17, 12, 2)             # a raised gallery in the middle
    r.box(19, 10, 27, 12, "#")
    r.box(28, 8, 37, 12, "#")
    r.ramp(26, 10, 2)
    r.ramp(38, 10, 2, up=False)
    r.box(40, 10, 45, 12, "#")
    r.ramp(46, 12, 2, up=False)
    r.ledge(51, 55, 8)
    r.door("left", 0)
    r.door("right", 0)
    r.add("statue", 10, 12)
    r.add("statue", 58, 12)
    r.spawn = (3, 11)
    rooms.append(r)

    # 8. The lower conduit: a long pipe hall, its floor sunk into the water.
    r = Room("nch_08", "Northern Channel: Lower Conduit", (14, 47), (4, 1), "drowned")
    r.box(0, 5, 63, 11)
    r.box(10, 12, 53, 13)         # the basin: a tile of air over a tile of water
    r.box(20, 14, 26, 14)         # deeper pools
    r.box(36, 14, 42, 14)
    r.water(10, 13, 53, 14)
    r.box(29, 12, 33, 15, "#")    # an island
    r.box(29, 5, 33, 7, "#")      # a low beam over it
    r.ledge(21, 25, 9)
    r.ledge(37, 41, 9)
    r.door("left", 0)
    r.door("right", 0)
    r.add("pipe_h", 10, 6, 18)
    r.add("pipe_h", 34, 6, 20)
    r.spawn = (3, 11)
    rooms.append(r)

    # 9. The reservoir: a great flooded hall; in at the top left and lower
    # left, out to the right by three doors, the last under the water.
    r = Room("nch_09", "Northern Channel: Reservoir", (18, 45), (3, 4), "reservoir")
    r.box(1, 3, 46, 60)
    r.door("left", 0)
    r.door("left", 2)
    r.door("right", 0)
    r.door("right", 1)
    r.door("right", 3)
    r.box(0, 12, 6, 13, "#")      # the high gallery's balcony
    r.box(41, 12, 47, 13, "#")    # the loft's
    r.box(40, 28, 47, 30, "#")    # the long channel's landing
    r.box(0, 44, 7, 47, "#")      # the conduit's
    for x0, y in ((9, 15), (16, 13), (24, 14), (32, 13), (17, 18), (25, 21), (33, 24), (24, 27), (14, 24), (6, 28), (14, 32),
                  (22, 36), (31, 32), (13, 40), (30, 40)):
        r.ledge(x0, x0 + 4, y)
    r.water(1, 45, 47, 60)
    r.box(16, 58, 19, 61, "#")    # a drowned mound to climb out by...
    r.box(20, 54, 23, 61, "#")
    r.box(24, 50, 27, 61, "#")
    r.box(28, 53, 29, 61, "#")
    r.box(30, 57, 32, 61, "#")
    r.box(12, 51, 15, 52, "#")    # ...to the conduit's landing
    r.box(8, 48, 11, 49, "#")
    r.box(34, 48, 37, 54, "#")    # ...or the far shore, over the vault's way in
    r.box(38, 44, 46, 54, "#")
    r.add("statue", 26, 50)
    r.add("chain", 12, 2, 8)
    r.add("chain", 35, 2, 7)
    r.spawn = (3, 11)
    rooms.append(r)

    # 10. The long channel: along the water, a walk with pits and a bridge.
    r = Room("nch_10", "Northern Channel: Long Channel", (21, 46), (6, 1), "reservoir")
    r.box(0, 3, 95, 11)
    for x, n in ((11, 5), (26, 7), (62, 7), (80, 5)):   # pits into the channel
        r.box(x, 12, x + n - 1, 14)
        r.water(x, 13, x + n - 1, 14)
    r.ledge(28, 30, 9)
    r.ledge(64, 66, 9)
    r.ramp(38, 12, 3)
    r.box(41, 9, 51, 12, "#")
    r.box(45, 11, 47, 12, "#")
    r.ramp(52, 12, 3, up=False)
    for x in (20, 36, 56, 73, 89):  # buttresses
        r.box(x, 3, x + 1, 5, "#")
    r.door("left", 0)
    r.door("right", 0)
    r.add("statue", 46, 9)
    r.spawn = (3, 11)
    rooms.append(r)

    # 11. The channel's end: a raised hall between two statues. The way on is
    # left for later.
    r = Room("nch_11", "Northern Channel: Channel's End", (27, 46), (2, 1), "reservoir")
    r.box(1, 3, 28, 11)
    r.box(7, 2, 24, 2)
    r.door("left", 0)
    r.ramp(9, 12, 2)
    r.box(11, 10, 28, 12, "#")
    r.add("statue", 13.5, 10)
    r.add("statue", 27, 10)
    r.spawn = (4, 11)
    rooms.append(r)

    # 12. The passage between the shaft and the stage: a loading room, at its
    # true place, not mirrored. In play it has the looks of the castle's own
    # loading rooms (pack.json, "look_from"), so its rows are theirs.
    r = Room("nch_12", "Northern Channel: Water Door", (2, 42), (1, 1), "loading")
    r.mirrored, r.kind = False, "loading_room"
    r.box(0, DOOR_ROWS[0], 15, DOOR_ROWS[1])
    r.doors += [("left", *DOOR_ROWS), ("right", *DOOR_ROWS)]
    r.spawn = (8, 9)
    rooms.append(r)

    # 13. A save room off the tower.
    r = Room("nch_13", "Northern Channel: Lock Keeper's Rest", (14, 46), (1, 1), "save")
    r.kind = "save_room"
    r.box(2, 4, 12, 11)
    r.box(4, 3, 10, 3)
    r.door("left", 0)
    r.spawn = (3, 11)
    rooms.append(r)

    # 14. The keeper's loft: a small end room behind the reservoir's top door.
    r = Room("nch_14", "Northern Channel: Keeper's Loft", (21, 45), (1, 1), "tower")
    r.box(1, 4, 13, 11)
    r.box(4, 3, 10, 3)
    r.door("left", 0)
    r.box(9, 11, 13, 12, "#")
    r.add("window", 8.5, 5)
    r.add("bones", 5, 12)
    r.spawn = (3, 11)
    rooms.append(r)

    # 15. The drowned vault: an end room under the reservoir, with a bell of
    # air and a dry shelf.
    r = Room("nch_15", "Northern Channel: Drowned Vault", (21, 48), (1, 1), "drowned")
    r.bells = True
    r.box(1, 2, 13, 11)
    r.water(1, 6, 13, 11)
    r.box(9, 5, 13, 11, "#")
    r.box(6, 9, 8, 11, "#")
    r.box(0, 2, 2, 7, "#")
    r.door("left", 0)
    r.water(0, 8, 8, 11)
    r.add("bones", 4.5, 12)
    r.spawn = (4, 11)
    rooms.append(r)
    for r in rooms:
        if r.id != "nch_01" and r.kind != "loading_room":
            r.seal()
    return rooms


TURNED = {"/": "\\", "\\": "/"}


def mirror(rooms):
    """The level runs west from the shaft (the owner's choice: other stages
    will take the ground to the east). Every mirrored room is turned left for
    right about the overflow shaft's column (map x 1): x becomes 3 - x - width.
    The first room stays as drawn: its doorway faces the shaft on its right,
    and its hole (columns 2-4) still drops into the shaft, whose roof is open
    under it."""
    sides = {"left": "right", "right": "left", "top": "top", "bottom": "bottom"}
    for r in rooms:
        if not r.mirrored:
            continue
        r.g = [[TURNED.get(c, c) for c in row[::-1]] for row in r.g]
        if r.spawn:
            r.spawn = (r.w - 1 - r.spawn[0], r.spawn[1])
        r.doors = [(sides[sd], a, b) if sd in ("left", "right")
                   else (sd, a, b) if (r.id, sd) == ("nch_01", "top")  # under the first room's hole
                   else (sd, r.w - 1 - b, r.w - 1 - a)
                   for sd, a, b in r.doors]
        turned = []
        for d in r.decor:
            x = r.w - d[1]
            if d[0] in ("grate", "pipe_h"):
                x -= d[3]
            elif d[0] in ("pipe_v", "chain"):
                x -= 1
            turned.append((d[0], x, *d[2:]))
        r.decor = turned
        r.map[0] = 3 - r.map[0] - r.w // SQ


# A gargoyle spout's params: which way it spouts (0 down, 1 left, 2 right)
# plus 4 times its delay in frames before its first jet.
DOWN, LEFT, RIGHT = 0, 1, 2


def spout(x, y, facing, delay=0):
    return ("gargoyle_spout", x, y, facing + 4 * delay)


def leech(x, y):
    return ("silt_leech", x, y)


def wraith(x, y):
    return ("sluice_wraith", x, y)


def merman(x, y):
    return ("merman", x, y)


# The enemies, by room, in the rooms' tiles as they are after mirror()
# (docs/NORTHERN_CHANNEL.md). Each kind comes in alone before they mix:
# leeches in the shaft, wraiths on the aqueduct, mermen in the cistern, spouts
# in the falls gallery. Nothing within 8 tiles of a doorway it could be met
# in; mermen only in the two tall halls, where they have room to leap.
ENEMIES = {
    "nch_01": [leech(4, 11), leech(11, 15), leech(4, 27), leech(11, 31)],
    "nch_02": [leech(63, 9), wraith(72, 6), leech(21, 9), wraith(32, 6)],
    "nch_03": [spout(2, 20, RIGHT), leech(15, 29), merman(14, 52), merman(6, 53)],
    "nch_04": [spout(12, 3, DOWN, 0), spout(20, 3, DOWN, 40), spout(27, 3, DOWN, 80), spout(33, 3, DOWN, 120)],
    "nch_05": [spout(2, 17, RIGHT, 0), spout(13, 33, LEFT, 90), leech(5, 21), leech(8, 41)],
    "nch_06": [leech(15, 9), leech(30, 9), leech(36, 9)],
    "nch_07": [leech(10, 9), wraith(30, 5), spout(50, 4, DOWN, 45), spout(20, 4, DOWN, 0)],
    "nch_08": [leech(24, 10), leech(40, 10), leech(24, 14), leech(40, 14), spout(31, 8, DOWN, 30)],
    "nch_09": [leech(21, 15), leech(12, 25), wraith(24, 30), leech(31, 25), merman(33, 54), merman(24, 47),
               spout(2, 35, RIGHT, 60)],
    "nch_10": [wraith(76, 6), leech(66, 10), leech(30, 10), wraith(45, 4), spout(60, 3, DOWN, 0), spout(34, 3, DOWN, 60)],
    "nch_15": [leech(12, 10)],
}


# Waterfalls (scenery, drawn by the "nch_waterfall" definition): top-left
# tile, width and height in tiles (height even), and in front of everything
# or behind the room's tiles. Each starts under stone and ends in water.
def fall(x, y, w, h, front=False):
    assert h % 2 == 0, "a waterfall's height is a whole number of 32 px runs"
    return ("nch_waterfall", x, y, w | (h << 8) | (0x10000 if front else 0))


FALLS = {
    "nch_01": [fall(10, 39, 3, 6)],
    "nch_03": [fall(12, 3, 2, 42)],
    "nch_04": [fall(6, 3, 3, 10), fall(23, 3, 2, 10), fall(39, 3, 3, 10), fall(30, 3, 1, 10, front=True)],
    "nch_08": [fall(52, 5, 2, 8), fall(10, 5, 2, 8)],
    "nch_09": [fall(23, 3, 3, 42), fall(11, 3, 2, 42)],
    "nch_10": [fall(63, 3, 3, 10), fall(28, 3, 3, 10)],
}

# --- torches ---------------------------------------------------------------------
#
# The stage's own (its stage data's "breakables", drawn by nch_art.py): 1 a
# caged lantern on a chain, 2 the same lantern on a stand (its foot at the
# object's y + 32), 3 a standing brazier (its foot at y + 16). What one
# holds comes out whenever it is broken; it is lit again the next visit.
LANTERN, STAND, BRAZIER = 1, 2, 3
SMALL_HEART, BIG_HEART, GOLD_1, GOLD_5, GOLD_25, GOLD_50, GOLD_100 = 0, 1, 2, 3, 4, 5, 6
DAGGER, AXE, CROSS, HOLY_WATER, STOPWATCH, BIBLE, REBOUND, VIBHUTI, AGUNEA = range(14, 23)

TORCHES = {  # (kind, tile x, tile y, what it holds): the hanging lantern's tile; the others' floor row
    "nch_00": [(STAND, 6, 12, SMALL_HEART), (STAND, 12, 10, SMALL_HEART)],
    "nch_01": [(STAND, 8, 6, SMALL_HEART), (LANTERN, 5, 13, SMALL_HEART), (STAND, 2, 18, BIG_HEART), (LANTERN, 10, 26, GOLD_25),
               (STAND, 4, 44, HOLY_WATER)],
    "nch_02": [(LANTERN, 80, 6, SMALL_HEART), (LANTERN, 69, 6, SMALL_HEART), (LANTERN, 57, 6, GOLD_50), (BRAZIER, 51, 10, BIG_HEART),
               (BRAZIER, 44, 10, SMALL_HEART), (LANTERN, 33, 6, SMALL_HEART), (LANTERN, 21, 5, AXE), (LANTERN, 9, 6, SMALL_HEART)],
    "nch_03": [(STAND, 26, 12, SMALL_HEART), (LANTERN, 18, 10, SMALL_HEART), (LANTERN, 9, 14, GOLD_25), (LANTERN, 20, 20, BIG_HEART),
               (BRAZIER, 6, 28, SMALL_HEART), (LANTERN, 21, 27, CROSS), (LANTERN, 11, 32, SMALL_HEART), (LANTERN, 23, 36, BIG_HEART)],
    "nch_04": [(LANTERN, 36, 7, SMALL_HEART), (LANTERN, 30, 5, BIG_HEART), (LANTERN, 23, 7, SMALL_HEART), (LANTERN, 16, 5, SMALL_HEART),
               (BRAZIER, 3, 12, GOLD_50)],
    "nch_05": [(LANTERN, 8, 12, SMALL_HEART), (STAND, 5, 20, BIG_HEART), (STAND, 11, 28, SMALL_HEART), (LANTERN, 7, 36, SMALL_HEART),
               (STAND, 10, 40, STOPWATCH)],
    "nch_07": [(LANTERN, 55, 6, SMALL_HEART), (LANTERN, 42, 5, SMALL_HEART), (BRAZIER, 33, 8, BIG_HEART), (BRAZIER, 28, 8, GOLD_50),
               (LANTERN, 15, 5, SMALL_HEART), (LANTERN, 6, 5, SMALL_HEART)],
    "nch_08": [(STAND, 57, 12, SMALL_HEART), (LANTERN, 46, 8, SMALL_HEART), (LANTERN, 40, 7, BIG_HEART), (LANTERN, 24, 7, SMALL_HEART),
               (LANTERN, 17, 8, HOLY_WATER), (STAND, 6, 12, SMALL_HEART)],
    "nch_09": [(LANTERN, 36, 11, SMALL_HEART), (LANTERN, 28, 9, SMALL_HEART), (LANTERN, 13, 9, BIG_HEART), (LANTERN, 28, 15, GOLD_100),
               (LANTERN, 12, 20, SMALL_HEART), (LANTERN, 39, 24, SMALL_HEART), (BRAZIER, 5, 28, BIG_HEART), (LANTERN, 23, 32, SMALL_HEART),
               (LANTERN, 32, 36, SMALL_HEART), (BRAZIER, 42, 44, BIBLE), (LANTERN, 14, 36, BIG_HEART)],
    "nch_10": [(LANTERN, 87, 7, SMALL_HEART), (LANTERN, 78, 6, SMALL_HEART), (LANTERN, 66, 6, BIG_HEART), (BRAZIER, 53, 9, SMALL_HEART),
               (BRAZIER, 45, 9, GOLD_100), (LANTERN, 30, 6, SMALL_HEART), (LANTERN, 18, 6, BIG_HEART), (LANTERN, 8, 7, SMALL_HEART)],
    "nch_11": [(BRAZIER, 25, 12, BIG_HEART), (BRAZIER, 14, 10, GOLD_100), (BRAZIER, 6, 10, BIG_HEART)],
    "nch_14": [(STAND, 8, 12, SMALL_HEART), (STAND, 2, 11, BIG_HEART)],
    "nch_15": [(STAND, 5, 5, BIG_HEART)],
}

# --- items, once each -------------------------------------------------------------
#
# The stage's "prize_drops"; ids are an item's number + 0x80 (body items
# after the 169 hand items). None of these is placed anywhere in the disc's
# castle, so finding one here takes nothing from it.
PRIZES = [
    ("Coral circlet", 341), ("Luminus", 233), ("Elven cloak", 348), ("High potion", 288), ("Life vessel", 23),
    ("Heart vessel", 12),
]
ITEMS = {  # (prize, tile x, floor row)
    "nch_03": [("High potion", 2, 9)],
    "nch_06": [("Heart vessel", 24, 11)],
    "nch_11": [("Luminus", 10, 10), ("Life vessel", 4, 10)],
    "nch_14": [("Elven cloak", 4, 11)],
    "nch_15": [("Coral circlet", 4, 5)],
}

# --- relics -------------------------------------------------------------------------
#
# The Twin Emblem (relic 30, the owner's own: pack.json's "relics"), floating
# at the far end of the hall, where he walks into it.
RELICS = {"nch_11": [(30, 136, 120)]}  # (number, x, y in the room's pixels)


def place(rooms):
    """Enemies, falls, torches and items, into the turned rooms."""
    prize = {name: k for k, (name, _) in enumerate(PRIZES)}
    for r in rooms:
        for k, x, y, *params in ENEMIES.get(r.id, []) + FALLS.get(r.id, []):
            assert r.g[y][x] != "#", f"{r.id}: {k} at ({x}, {y}) is in a wall"
            if k == "gargoyle_spout":
                bx, by = {DOWN: (x, y - 1), LEFT: (x + 1, y), RIGHT: (x - 1, y)}[params[0] & 3]
                assert r.g[by][bx] == "#", f"{r.id}: spout at ({x}, {y}) has no wall behind it"
            if k == "merman":
                assert r.g[y][x] == "~", f"{r.id}: merman at ({x}, {y}) is not in water"
            if k == "nch_waterfall":
                w, h = params[0] & 0xFF, (params[0] >> 8) & 0xFF
                for c in range(x, x + w):
                    assert r.g[y - 1][c] == "#", f"{r.id}: the fall at ({x}, {y}) has no source over column {c}"
                    assert r.g[y + h][c] == "~", f"{r.id}: the fall at ({x}, {y}) doesn't land in water at column {c}"
            r.enemies.append((k, x, y, params[0] if params else None))
        for kind, x, y, holds in TORCHES.get(r.id, []):
            high = {STAND: 3, BRAZIER: 2}.get(kind, 0)   # tiles it takes over its floor
            for up in range(1, high + 1):
                assert r.g[y - up][x] == ".", f"{r.id}: no room for the torch standing at ({x}, {y})"
            if high:
                assert r.g[y][x] in "#-", f"{r.id}: the torch standing at ({x}, {y}) has no floor"
            else:
                assert r.g[y][x] == ".", f"{r.id}: the lantern at ({x}, {y}) is not in the open"
            middle = {STAND: y * 16 - 32, BRAZIER: y * 16 - 16}.get(kind, y * 16 + 8)
            r.objects.append(("breakable", x * 16 + 8, middle, kind << 12 | holds))
            if kind == LANTERN:  # its chain goes up to the ceiling (or the ledge over it)
                assert r.g[y + 1][x] in ".~", f"{r.id}: the lantern at ({x}, {y}) hangs into what is under it"
                top = y
                while r.g[top - 1][x] not in "#-":
                    top -= 1
                # (A ledge is the upper half of its tile: up to its underside.)
                r.decor.append(("lamp_chain", x, top - 0.5 if r.g[top - 1][x] == "-" else top, y))
        for name, x, y in ITEMS.get(r.id, []):
            assert r.g[y][x] in "#-" and r.g[y - 1][x] != "#", f"{r.id}: {name} at ({x}, {y}) has no floor"
            r.objects.append(("persistent_item_drop", x * 16 + 8, y * 16 - 8, prize[name]))
        for number, x, y in RELICS.get(r.id, []):  # after the rest: a save knows what he has taken by its place in the list
            assert r.g[y // 16][x // 16] == ".", f"{r.id}: relic at ({x}, {y}) is not in the open"
            r.objects.append(("relic_orb", x, y, number))
        # Red doors (red_door.cpp): params 0x100 stands at the room's right edge.
        if r.id == "nch_00":
            r.objects.append(("red_door", 248, DOOR_ROWS[0] * 16 + 1, 0x100))
            r.objects.append(("stage_name_popup", 128, 128, 0))


def sheets(rooms):
    """The see-through water over each body of water (nch_water definition):
    boxes of water tiles, each no taller or wider than 255. Bit 16: no open
    surface; bits 17-22 how many tiles under the surface it starts."""
    for r in rooms:
        surface = {}  # each water tile's body's highest row: how deep it lies under
        for y in range(r.h):
            for x in range(r.w):
                if r.g[y][x] == "~" and (x, y) not in surface:
                    body, todo = {(x, y)}, [(x, y)]
                    while todo:
                        cx, cy = todo.pop()
                        for n in ((cx - 1, cy), (cx + 1, cy), (cx, cy - 1), (cx, cy + 1)):
                            if 0 <= n[0] < r.w and 0 <= n[1] < r.h and r.g[n[1]][n[0]] == "~" and n not in body:
                                body.add(n)
                                todo.append(n)
                    top = min(cy for _, cy in body)
                    surface.update((c, top) for c in body)
        done = set()
        for y in range(r.h):
            for x in range(r.w):
                if r.g[y][x] != "~" or (x, y) in done:
                    continue
                x1 = x

                def top_open(c):
                    return y > 0 and r.g[y - 1][c] not in "#~"
                open_top = top_open(x)
                while x1 + 1 < r.w and r.g[y][x1 + 1] == "~" and (x1 + 1, y) not in done and top_open(x1 + 1) == open_top:
                    x1 += 1
                y1 = y
                while y1 + 1 < r.h and all(r.g[y1 + 1][c] == "~" and (c, y1 + 1) not in done for c in range(x, x1 + 1)):
                    y1 += 1
                for yy in range(y, y1 + 1):
                    for xx in range(x, x1 + 1):
                        done.add((xx, yy))
                deep = y - surface[(x, y)]
                r.enemies.append(("nch_water", x, y, (x1 - x + 1) | (y1 - y + 1) << 8 | (0 if open_top else 0x10000) | min(deep, 63) << 17))


def check(rooms):
    """Doorways meet openings; water is held in; joined water is level."""
    at = {}
    for r in rooms:
        for sx in range(r.w // SQ):
            for sy in range(r.h // SQ):
                sq = (r.map[0] + sx, r.map[1] + sy)
                if sq in at:
                    raise SystemExit(f"{r.id} and {at[sq].id} are both at {sq}")
                at[sq] = r
    bad = []

    def cell(r, x, y):
        """The tile at (x, y) of r's grid, in the next room when outside it; None where there is no room."""
        if 0 <= x < r.w and 0 <= y < r.h:
            return r.g[y][x]
        gx, gy = r.map[0] * SQ + x, r.map[1] * SQ + y
        o = at.get((gx // SQ, gy // SQ))
        return o.g[gy - o.map[1] * SQ][gx - o.map[0] * SQ] if o else None

    for r in rooms:  # the owner's rule: below the castle's ground (rows 45 on, but the way in)
        if r.map[1] < 45 and r.id not in ("nch_00", "nch_01", "nch_12"):
            bad.append(f"{r.id} starts at map row {r.map[1]}: keep the stage at row 45 or lower")
        for side, a, b in r.doors:
            for t in range(a, b + 1):
                x = -1 if side == "left" else r.w if side == "right" else t
                y = t if side in ("left", "right") else -1 if side == "top" else r.h
                if cell(r, x, y) == "#":
                    bad.append(f"{r.id} {side} door tile {t}: solid on the other side")
        doors = {(side, t) for side, a, b in r.doors for t in range(a, b + 1)}
        for y in range(r.h):
            for x in range(r.w):
                c = r.g[y][x]
                for side, there, t in (("left", x == 0, y), ("right", x == r.w - 1, y), ("top", y == 0, x), ("bottom", y == r.h - 1, x)):
                    if there and c != "#" and (side, t) not in doors:
                        bad.append(f"{r.id}: open to the {side} at ({x}, {y}) without a doorway")
                if c != "~":
                    continue
                for dx, dy, where in ((-1, 0, "left"), (1, 0, "right"), (0, 1, "below")):
                    n = cell(r, x + dx, y + dy)
                    if n not in ("#", "~", "/", "\\"):
                        bad.append(f"{r.id}: water at ({x}, {y}) has {'nothing' if n is None else 'an open tile'} on its {where}")
                over = cell(r, x, y - 1)
                if over not in ("#", "~") and not r.bells:
                    level = r.map[1] * SQ + y
                    if r.map[1] == 47 or r.h == 64:
                        if level != WATER_ROW:
                            bad.append(f"{r.id}: water surface at ({x}, {y}) is off the table (absolute row {level})")
        for y, row in enumerate(r.g):  # floors that can't be stood on: a slope with nothing under it
            for x, c in enumerate(row):
                if c in "/\\" and r.g[y + 1][x] != "#":
                    bad.append(f"{r.id}: the slope at ({x}, {y}) has no stone under it")
    return bad
