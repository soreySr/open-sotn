#!/usr/bin/env python3
"""Convert extracted stage data into Requiem room files.

Reads the output of the decomp's asset extraction for one or more stages
(assets/st/<stage>/rooms.json, layers.json, tilemaps and tile definitions) and
writes one `.room` file per room, holding each tile's original collision code
and map position.

With --disc pointing at your extracted disc files (the folder holding ST/),
it also decodes the stage's tile graphics and palettes and writes
<stage>.tiles next to the rooms, and each room gains its foreground and
background tile layers, so the engine can draw the real rooms. Stages with
background lightning also get <stage>.lit.tiles: the same pictures as shown
during a flash. The Castle Entrance also gets <stage>.hall.tiles: the first
hallway's pictures in its dark, flash and lights-coming-on palettes.

Each room also lists the objects the stage places in it ("object NAME X Y
PARAMS", from entity_layouts.json), and rooms with background lightning are
marked "lightning". With --disc it also writes <stage>.links: the stage's
music (DRA.BIN's stage table) and the map squares that lead to other
stages, with the room each leads to (DRA.BIN's room-teleport table); those
squares are entries of the stage's room table but not rooms, so no room
file is written for them.

    tools/convert_rooms.py [--disc DIR] <extracted assets dir> <output dir> [stage ...]
    tools/convert_rooms.py --disc ~/Documents/Requiem-assets/disc/us \
                           ~/Documents/Requiem-assets/extracted/assets \
                           ~/Documents/Requiem-assets/content/rooms no3

The output is derived from your copy of the game: keep it outside the repo.
"""
import json
import os
import struct
import sys


def tile_codes(stage_dir, layer):
    """Collision code for every tile of a layer, row by row."""
    with open(os.path.join(stage_dir, layer["tiledef"])) as f:
        tiledef = json.load(f)
    with open(os.path.join(stage_dir, tiledef["collisions"]), "rb") as f:
        cols = f.read()
    with open(os.path.join(stage_dir, layer["data"]), "rb") as f:
        raw = f.read()
    w = (layer["right"] - layer["left"] + 1) * 16
    h = (layer["bottom"] - layer["top"] + 1) * 16
    tiles = struct.unpack("<%dH" % (len(raw) // 2), raw)
    if len(tiles) < w * h:
        raise ValueError(f"{layer['data']}: {len(tiles)} tiles, expected {w * h}")
    return w, h, [cols[t] if t < len(cols) else 0 for t in tiles[: w * h]]


OVERLAY_BASE = 0x80180000
PALETTE_DEF = 0x90      # offset of the palette table in a stage overlay (US)
LAYER_CLUT_ALT = 0x200  # layer flag: tiles use palettes 0x100 + n instead of n


class StageGraphics:
    """Decodes a stage's tile pictures from F_<STAGE>.BIN and its palettes.

    The game copies F_<STAGE>.BIN into video memory as 32 blocks of 128x128
    4-bit pixels, four per 256x256 texture page (top-left, top-right,
    bottom-left, bottom-right), filling x 0x200-0x3FF, y 0-0xFF in 16-bit
    units. The strip at x 0x200-0x2FF, y 0xF0-0xFF of that area is not
    pixels but the stage's first 256 palettes: the game reads it back into
    its colour table right after loading. The overlay's palette table
    (destination, length, pointer triples) is then copied over that table.
    A tile definition names a page (0..7), a 16x16 cell on it and a palette
    number n, drawn with palette n (or 0x100 + n on layers flagged
    LAYER_CLUT_ALT).
    """

    def __init__(self, disc_dir, stage):
        st = os.path.join(disc_dir, "ST", stage.upper())
        with open(os.path.join(st, f"F_{stage.upper()}.BIN"), "rb") as f:
            self.gfx = f.read()
        with open(os.path.join(st, f"{stage.upper()}.BIN"), "rb") as f:
            ovl = f.read()
        self.clut = [0] * 0x4000
        for i in range(256):
            for k in range(16):
                self.clut[i * 16 + k] = self.vram16(0x200 + (i % 16) * 16 + k, 0xF0 + i // 16)
        o = PALETTE_DEF
        while o + 12 <= len(ovl):
            dest, length, ptr = struct.unpack_from("<3I", ovl, o)
            if not (OVERLAY_BASE <= ptr < OVERLAY_BASE + len(ovl)) or dest + length > len(self.clut):
                break
            src = ptr - OVERLAY_BASE
            self.clut[dest:dest + length] = struct.unpack_from("<%dH" % length, ovl, src)
            o += 12
        self.cache = {}

    def vram16(self, x, y):
        """A 16-bit word of the area the file fills in video memory."""
        page, hx = (x - 0x200) // 0x40, (x - 0x200) % 0x40
        block = page * 4 + (1 if hx >= 0x20 else 0) + (2 if y >= 0x80 else 0)
        return struct.unpack_from("<H", self.gfx, block * 0x2000 + (y & 0x7F) * 64 + (hx & 0x1F) * 2)[0]

    def pixel_index(self, page, x, y):
        block = page * 4 + (1 if x >= 128 else 0) + (2 if y >= 128 else 0)
        bx, by = x & 127, y & 127
        byte = self.gfx[block * 0x2000 + by * 64 + bx // 2]
        return (byte >> 4) if bx & 1 else (byte & 15)

    def tile_argb(self, page, cell, clut, clut_alt=False):
        """256 ARGB pixels; colour 0x0000 is transparent, as on the PlayStation."""
        key = (page, cell, clut, clut_alt)
        if key in self.cache:
            return self.cache[key]
        base = ((0x100 if clut_alt else 0) + clut) * 16
        out = []
        for y in range(16):
            for x in range(16):
                c = self.clut[base + self.pixel_index(page, (cell & 15) * 16 + x, (cell >> 4) * 16 + y)]
                if c == 0:
                    out.append(0)
                    continue
                r, g, b = c & 31, (c >> 5) & 31, (c >> 10) & 31
                # Alpha marks the PlayStation's per-pixel blend bit: 0x7F =
                # blended when the layer is drawn see-through, 0xFF = solid.
                alpha = 0x7F if c & 0x8000 else 0xFF
                out.append((alpha << 24) | ((r * 255 // 31) << 16) | ((g * 255 // 31) << 8) | (b * 255 // 31))
        self.cache[key] = out
        return out


# Background lightning (outdoor rooms). While a flash is lit, the game shows
# some of the stage's palettes with alternative ones: a table in the stage's
# overlay lists rows of (palette, normal, lit, spare), and palette n is shown
# with palette 0x200 + lit. These are where that table's always-used rows sit
# in each stage's overlay (US); the table is read from your disc.
LIGHTNING_TABLES = {"no3": 0x80180F90, "np3": 0x80180E78}


def lightning_palettes(disc_dir, stage):
    """{palette: lit palette} for a stage with background lightning, else None."""
    addr = LIGHTNING_TABLES.get(stage)
    if addr is None:
        return None
    with open(os.path.join(disc_dir, "ST", stage.upper(), f"{stage.upper()}.BIN"), "rb") as f:
        ovl = f.read()
    o = addr - OVERLAY_BASE
    remap = {}
    while 0 <= o and o + 4 <= len(ovl) and ovl[o] != 0xFF and len(remap) < 64:
        remap[ovl[o]] = 0x200 + ovl[o + 2]
        o += 4
    return remap or None


# The first hallway (the Castle Entrance's bg_lightning with parameter 1):
# until CASTLE_TURNED_ON, twelve of its palettes are shown dark, with a
# brighter set while lightning flashes (the first twelve rows of the
# lightning table, columns 1 and 2); once the player is past x 0x300 they
# fade to the lit set over fifteen steps of eight frames (a table of rows:
# palette, then the palette for steps 1..15). Step 15 is the lit set, which
# is how the tiles are drawn normally. US addresses in the stage overlay.
HALL_TABLES = {"no3": (0x80180F60, 0x80180EA0)}
HALL_ROWS = 12
HALL_STATES = 16  # 0 dark, 1 dark during a flash, 2..15 fade steps 1..14


def hall_palettes(disc_dir, stage):
    """{palette: [palette for each of HALL_STATES]} or None."""
    addrs = HALL_TABLES.get(stage)
    if addrs is None:
        return None
    with open(os.path.join(disc_dir, "ST", stage.upper(), f"{stage.upper()}.BIN"), "rb") as f:
        ovl = f.read()
    light, fade = addrs[0] - OVERLAY_BASE, addrs[1] - OVERLAY_BASE
    out = {}
    for i in range(HALL_ROWS):
        dest, dark, flash, lit = ovl[light + i * 4: light + i * 4 + 4]
        row = ovl[fade + i * 16: fade + i * 16 + 16]
        if row[0] != dest or row[15] != lit:
            sys.exit(f"{stage}: hallway palette tables don't line up (row {i}); check HALL_TABLES")
        out[dest] = [0x200 + dark, 0x200 + flash] + [0x200 + row[f] for f in range(1, 15)]
    return out


class SharedTiles:
    """The loading and save rooms' tiles, which come from the game's shared
    graphics rather than the stage's file: their tile pages run past the
    stage's eight into the area F_GAME.BIN fills (page p is the game's
    texture page 8 + p: the stage's at y 0, F_GAME.BIN's at y 256), and
    their layers use LAYER_CLUT_ALT, palettes 0x100 + n from F_GAME.BIN.
    Part of what they show is put in video memory by DRA.BIN's graphics
    list 4 (loading rooms) or 3 (save rooms), the same lists the rooms'
    foregrounds use (tools/convert_objects.py)."""

    def __init__(self, disc_dir, stage_gfx):
        sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
        from convert_player import DRA_BASE, Image, build_vram
        with open(os.path.join(disc_dir, "DRA.BIN"), "rb") as f:
            self.dra = Image(f.read(), DRA_BASE)
        with open(os.path.join(disc_dir, "BIN", "F_GAME.BIN"), "rb") as f:
            self.game = f.read()
        vram = build_vram(self.dra, self.game)
        for y in range(256):
            for x in range(0x200, 0x400):
                vram[y * 1024 + x] = stage_gfx.vram16(x, y)
        self.base = vram
        self.stage_gfx = stage_gfx
        self.vrams = {}
        self.cache = {}

    def vram(self, gfx_list):
        if gfx_list not in self.vrams:
            from convert_objects import load_gfx_list
            self.vrams[gfx_list] = load_gfx_list(self.dra, self.base, gfx_list) if gfx_list else self.base
        return self.vrams[gfx_list]

    def colour(self, clut, clut_alt, ix):
        if clut_alt:
            n = 0x100 + clut
            if 0x100 <= n < 0x200:
                return struct.unpack_from("<H", self.game, 0x40000 + (n - 0x100) * 32 + ix * 2)[0]
            return 0
        return self.stage_gfx.clut[clut * 16 + ix]

    def tile_argb(self, page, cell, clut, clut_alt, gfx_list):
        from convert_player import texel4
        key = (page, cell, clut, clut_alt, gfx_list)
        if key in self.cache:
            return self.cache[key]
        vram = self.vram(gfx_list)
        out = []
        for y in range(16):
            for x in range(16):
                c = self.colour(clut, clut_alt, texel4(vram, 8 + page, (cell & 15) * 16 + x, (cell >> 4) * 16 + y))
                if c == 0:
                    out.append(0)
                    continue
                r, g, b = c & 31, (c >> 5) & 31, (c >> 10) & 31
                alpha = 0x7F if c & 0x8000 else 0xFF
                out.append((alpha << 24) | ((r * 255 // 31) << 16) | ((g * 255 // 31) << 8) | (b * 255 // 31))
        self.cache[key] = out
        return out


class TileBank:
    """Collects the distinct tile pictures a stage's rooms use; id 0 is empty."""

    def __init__(self, gfx, shared=None):
        self.gfx = gfx
        self.shared = shared
        self.ids = {}
        self.keys = []      # by id - 1 (five-part keys: shared tiles)
        self.pixels = []

    def layer_ids(self, stage_dir, layer):
        with open(os.path.join(stage_dir, layer["tiledef"])) as f:
            tiledef = json.load(f)
        parts = {}
        for k in ("tiles", "pages", "cluts"):
            with open(os.path.join(stage_dir, tiledef[k]), "rb") as f:
                parts[k] = f.read()
        with open(os.path.join(stage_dir, layer["data"]), "rb") as f:
            raw = f.read()
        w = (layer["right"] - layer["left"] + 1) * 16
        h = (layer["bottom"] - layer["top"] + 1) * 16
        tiles = struct.unpack("<%dH" % (w * h), raw[: w * h * 2])
        pages = len(self.gfx.gfx) // 0x8000
        clut_alt = bool(layer.get("flags", 0) & LAYER_CLUT_ALT)
        shared = clut_alt or any(parts["tiles"][t] >= pages for t in tiles if t < len(parts["tiles"]))
        if shared and not self.shared:
            return w, h, None  # without the game's shared graphics: drawn as shapes
        gfx_list = 3 if layer.get("isSaveRoom") else 4 if layer.get("isLoadingRoom") else 0
        out = []
        for t in tiles:
            if t >= len(parts["tiles"]):
                out.append(0)
                continue
            key = (parts["tiles"][t], parts["pages"][t], parts["cluts"][t], clut_alt)
            if shared:
                key += (gfx_list,)
            tid = self.ids.get(key)
            if tid is None:
                px = self.shared.tile_argb(*key) if shared else self.gfx.tile_argb(*key)
                if not any(px):
                    tid = 0  # fully transparent: nothing to draw
                else:
                    self.pixels.append(px)
                    self.keys.append(key)
                    tid = len(self.pixels)
                self.ids[key] = tid
            out.append(tid)
        return w, h, out

    def tile_id(self, stage_dir, tiledef_name, t):
        """(collision code, picture id) of one tile of a tile definition."""
        with open(os.path.join(stage_dir, tiledef_name)) as f:
            tiledef = json.load(f)
        parts = {}
        for k in ("tiles", "pages", "cluts", "collisions"):
            with open(os.path.join(stage_dir, tiledef[k]), "rb") as f:
                parts[k] = f.read()
        key = (parts["tiles"][t], parts["pages"][t], parts["cluts"][t], False)
        tid = self.ids.get(key)
        if tid is None:
            px = self.gfx.tile_argb(*key)
            if not any(px):
                tid = 0
            else:
                self.pixels.append(px)
                self.keys.append(key)
                tid = len(self.pixels)
            self.ids[key] = tid
        return parts["collisions"][t], tid

    def write(self, path, pixels=None):
        pixels = self.pixels if pixels is None else pixels
        with open(path, "wb") as f:
            f.write(b"RQTS")
            f.write(struct.pack("<I", len(pixels)))
            for px in pixels:
                f.write(struct.pack("<256I", *px))

    def write_hall(self, path, hall):
        """RQHT, u32 states, u32 count, then per picture drawn with one of the
        hallway's palettes: u32 picture id and its pixels in every state."""
        entries = []
        for tid, key in enumerate(self.keys, start=1):
            page, cell, clut, alt = key[:4]
            if len(key) > 4 or alt or clut not in hall:
                continue
            entries.append((tid, [self.gfx.tile_argb(page, cell, c, False) for c in hall[clut]]))
        with open(path, "wb") as f:
            f.write(b"RQHT")
            f.write(struct.pack("<II", HALL_STATES, len(entries)))
            for tid, states in entries:
                f.write(struct.pack("<I", tid))
                for px in states:
                    f.write(struct.pack("<256I", *px))
        return len(entries)

    def lit_pixels(self, remap):
        """Every picture again, as shown while a lightning flash is lit."""
        out = []
        for key, px in zip(self.keys, self.pixels):
            page, cell, clut, alt = key[:4]
            shared = len(key) > 4
            out.append(self.gfx.tile_argb(page, cell, remap[clut], False) if not shared and not alt and clut in remap else px)
        return out


# Texture pages that scenery objects draw from, with the palettes they use:
# the Castle Entrance's background bushes and trees and its shutting
# windows (palette 0xD) cut their pictures from the stage's last texture
# page (the game's page 0xF).
# The approach's pine trees draw their crowns from page 6 (the game's 0xE)
# with palettes 0x17 / 0x49, the distant tree line uses palette 0x67, and the
# drawbridge palette 0x66 on both pages.
SCENERY_PAGES = {
    "no3": [(7, [0x0D, 0x14, 0x15, 0x17, 0x3C, 0x41, 0x46, 0x47, 0x48, 0x49, 0x66]), (6, [0x17, 0x49, 0x66, 0x67])],
    "np3": [(7, [0x0D, 0x14, 0x15, 0x17, 0x3C, 0x46, 0x47, 0x48, 0x49, 0x66]), (6, [0x17, 0x49, 0x66, 0x67])],
}


def write_scenery_pages(gfx, remap, stage, path):
    """RQPG, u32 count, then per picture u16 page, u16 palette, u8 lit and
    256 x 256 ARGB pixels: the whole texture page with that palette, and
    again as shown during a lightning flash for palettes lightning swaps."""
    wanted = SCENERY_PAGES.get(stage)
    if not wanted:
        return
    pics = []
    for page, cluts in wanted:
        if page >= len(gfx.gfx) // 0x8000:
            continue
        for clut in cluts:
            for lit in (False, True):
                if lit and clut not in remap:
                    continue
                pal = (remap[clut] if lit else clut) * 16
                px = []
                for y in range(256):
                    for x in range(256):
                        c = gfx.clut[pal + gfx.pixel_index(page, x, y)]
                        if c == 0:
                            px.append(0)
                            continue
                        r, g, b = c & 31, (c >> 5) & 31, (c >> 10) & 31
                        alpha = 0x7F if c & 0x8000 else 0xFF
                        px.append((alpha << 24) | ((r * 255 // 31) << 16) | ((g * 255 // 31) << 8) | (b * 255 // 31))
                pics.append((page, clut, lit, px))
    with open(path, "wb") as f:
        f.write(b"RQPG")
        f.write(struct.pack("<I", len(pics)))
        for page, clut, lit, px in pics:
            f.write(struct.pack("<HHB", page, clut, 1 if lit else 0))
            f.write(struct.pack("<65536I", *px))
    print(f"{stage}: {len(pics)} scenery texture pages")


def room_entities(stage_dir, room):
    """The room's placed objects from the stage's entity layout, as
    (name, x, y, params, slot, spawn mode); empty if the layout isn't there."""
    try:
        with open(os.path.join(stage_dir, "entity_layouts.json")) as f:
            layouts = json.load(f)
        layout = layouts["entities"][layouts["indices"][room["entityLayoutId"]]]
    except (OSError, ValueError, KeyError, IndexError):
        return []
    out = []
    for e in layout:
        name = str(e.get("id", "E_NONE"))
        if name == "E_NONE" or e.get("x", -1) < 0:
            continue
        mode = (e.get("flags", 0) << 8) & 0xE000
        out.append((name[2:].lower() if name.startswith("E_") else name.lower(), e["x"], e["y"], e.get("params", 0),
                    e.get("slot", 0) & 0xFF, mode))
    return out


def tile_lines(w, h, ids):
    return ["".join("%04x" % t for t in ids[ty * w:(ty + 1) * w]) for ty in range(h)]


def is_plain_block(code):
    return code < 0x80 and (code & 1)


# Hand-picked spawn points (tile x, y) where the automatic pick lands somewhere
# wrong. The Castle Entrance's first room has a wall at tile column 5 that
# acts as the map boundary, so Alucard starts inside it, not outside.
# Hand-picked links between rooms that don't touch on the castle map. The
# end of the Castle Entrance approach (room 19) leads to the castle door room
# (room 0): in the original the stage's own code makes that move; here the
# room file says where its right edge leads.
# Tiles that objects swap in and out: the castle door, during the opening,
# opens its doorway (eight tiles down column 5 from row 34 of room 0), then
# shuts it again. The tile lists are read from your disc's NO3.BIN (US).
TILE_SWAPS = {
    ("no3", 0): [("door_open", 5, 34, 0x80181120), ("door_shut", 5, 34, 0x80181130)],
}


def _column(name, tx, ty, tiles):
    """A swap writing `tiles` down one column from (tx, ty)."""
    return (name, [(tx, ty + k, t) for k, t in enumerate(tiles)])


def _pairs(name, tx, ty, block):
    """A swap writing a 2-wide, 3-tall block (left column first, as the
    merman rocks' tables hold them)."""
    return (name, [(tx + c, ty + r, block[c * 3 + r]) for c in range(2) for r in range(3)])


def _grid(name, tx, ty, cols, rows, tiles):
    """A swap writing `cols` columns of `rows` tiles, column by column."""
    return (name, [(tx + c, ty + r, tiles[c * rows + r]) for c in range(cols) for r in range(rows)])


# The Castle Entrance's doors, switches, weights and breakable rocks rewrite
# tiles as they work (decomp: src/st/e_cavern_door.h, e_heartroom.h,
# e_trapdoor.h, entrance_weights.h, e_jewel_sword_puzzle.h, e_stairway.h;
# the tile numbers are their tables'). Each swap: name, then (tx, ty, tile)
# in the room's foreground; names starting "bg_" write the background layer.
# Tile 0 is empty.
_LEFT_ROCK = [0x6B2, 0x0000, 0x6C5, 0x6B3, 0x6D9, 0x6DA, 0x6B2, 0x0000, 0x6C5, 0x6B3, 0x6B4, 0x6B5]
_RIGHT_ROCK = [0x6DB, 0x6DC, 0x6DD, 0x6B7, 0x0000, 0x6C6, 0x6B6, 0x6B8, 0x6B9, 0x6B7, 0x0000, 0x6C6]
_ROCK_BG = [0x332, 0x33A, 0x351, 0x350, 0x32F, 0x34E]
_JEWEL_FG = [0x6BA, 0, 0, 0x6BD, 0x6BF, 0x6BB, 0, 0, 0x6BE, 0x6C0, 0x6BC, 0, 0, 0x6BD, 0x6C1]
_JEWEL_BG = [0x34E, 0x339, 0x350, 0x32F, 0, 0x34F, 0x33A, 0x351, 0x330, 0, 0x350, 0x32F, 0x34E, 0x339, 0]
TILE_SETS = {
    ("no3", 0): [  # the trapdoor in the first room's floor (fg 0x547-0x548)
        ("trap_floor", [(7, 42, 0x129), (8, 42, 0x132)]),
        ("trap_door", [(7, 42, 0x6C8), (8, 42, 0x6C9)]),
    ],
    ("no3", 7): [  # the merman room's rocks (fg 0x1F1, 0x1FD) and the Jewel Sword room's wall (0x420)
        _pairs("bg_rock_l", 17, 10, _ROCK_BG), _pairs("bg_rock_r", 29, 10, _ROCK_BG),
        _pairs("rock_l_1", 17, 10, _LEFT_ROCK[:6]), _pairs("rock_l_2", 17, 10, _LEFT_ROCK[6:]),
        _pairs("rock_r_1", 29, 10, _RIGHT_ROCK[:6]), _pairs("rock_r_2", 29, 10, _RIGHT_ROCK[6:]),
        _grid("jewel_open", 0, 22, 3, 5, _JEWEL_FG), _grid("bg_jewel_open", 0, 22, 3, 5, _JEWEL_BG),
    ],
    ("no3", 9): [  # the stairway piece before Death's room (fg 0x4D9, 0x539)
        _column("stair_intact", 89, 12, [0x408, 0x40D]),
        _column("stair_broken", 89, 12, [0x3EE, 0x3D2]),
        _column("stair_piece_tile", 89, 12, [0x409]),  # only its picture: the piece as it falls
    ],
    ("no3", 10): [  # the cavern door (fg 0x76 down)
        _column("cavern_shut", 6, 7, [0x6D0, 0x4FA, 0x4FA]),
        _column("cavern_open0", 6, 7, [0x551]), _column("cavern_open1", 6, 8, [0]), _column("cavern_open2", 6, 9, [0]),
    ],
    ("no3", 15): [  # the weights: the small one's step (fg 0x159-0x17A), the tall one's column (0x157 up)
        ("small_weight_step", [(25, 11, 0x4FA), (26, 11, 0x4FA), (25, 10, 0x4FA), (26, 10, 0x4FA)]),
    ] + [(f"tall_open{k}", [(23, 10 - k, 0), (24, 10 - k, 0)]) for k in range(8)]
      + [(f"tall_shut{k}", [(23, 10 - k, 0x4FA), (24, 10 - k, 0x4FA)]) for k in range(8)],
    # The Alchemy Laboratory's floor buttons and spikes write their tiles in
    # (decomp: st/nz0/e_nz0_room2.c): the button's at (x, y + 4), the
    # spikes' two at (x - 4, y - 4) and the tile right of it.
    ("nz0", 10): [("lab_button", [(14, 8, 0x5AF)]), ("lab_spikes", [(4, 11, 0x102), (5, 11, 0x103)])],
    ("nz0", 18): [("lab_button", [(20, 29, 0x5AF)]), ("lab_spikes", [(24, 29, 0x102), (25, 29, 0x103)])],
    # The cannon room's wall (decomp: st/nz0/e_cannon.c): six tiles down
    # column 6 from row 4, intact and blown open.
    ("nz0", 4): [_column("cannon_wall_shut", 6, 4, [0x740, 0x748, 0x750, 0x758, 0x741, 0x749]),
                 _column("cannon_wall_open", 6, 4, [0x751, 0x181, 0x185, 0x188, 0x20A, 0x759])],
    # The secret wall and floor (decomp: st/nz0/e_left_secret_room_wall.c):
    # four stages each, closed to open; the wall two columns by four rows
    # from tile (0, 38), the floor two by two from (7, 46).
    ("nz0", 14): [_grid(f"secret_wall_{k}", 0, 38, 2, 4, [
        [0x5C0, 0x5C1, 0x5C8, 0x5C9, 0x5D0, 0x5D1, 0x5D8, 0x5D9],
        [0x5C2, 0x5C3, 0x5CA, 0x5CB, 0x5D2, 0x5D3, 0x5DA, 0x5DB],
        [0x5C4, 0x5C5, 0x5CC, 0x5CD, 0x5D4, 0x5D5, 0x5DC, 0x5DD],
        [0x5C6, 0x5C7, 0x5CE, 0x5CF, 0x5D6, 0x5D7, 0x5DE, 0x5DF]][k][0::2] +
        [[0x5C0, 0x5C1, 0x5C8, 0x5C9, 0x5D0, 0x5D1, 0x5D8, 0x5D9],
         [0x5C2, 0x5C3, 0x5CA, 0x5CB, 0x5D2, 0x5D3, 0x5DA, 0x5DB],
         [0x5C4, 0x5C5, 0x5CC, 0x5CD, 0x5D4, 0x5D5, 0x5DC, 0x5DD],
         [0x5C6, 0x5C7, 0x5CE, 0x5CF, 0x5D6, 0x5D7, 0x5DE, 0x5DF]][k][1::2]) for k in range(4)] +
        [_grid(f"secret_floor_{k}", 7, 46, 2, 2, [
            [0x5B8, 0x5B8, 0x5B9, 0x5B9], [0x5B2, 0x5B3, 0x5BA, 0x5BB],
            [0x5B4, 0x5B5, 0x5BC, 0x5BD], [0x5B6, 0x5B7, 0x5BE, 0x5BF]][k][0::2] +
            [[0x5B8, 0x5B8, 0x5B9, 0x5B9], [0x5B2, 0x5B3, 0x5BA, 0x5BB],
             [0x5B4, 0x5B5, 0x5BC, 0x5BD], [0x5B6, 0x5B7, 0x5BE, 0x5BF]][k][1::2]) for k in range(4)],
    ("no3", 16): [  # the heart room's gold door (fg 0x48 down)
        _column("heart_shut", 8, 4, [0x4FA] * 8),
    ] + [_column(f"heart_open{k}", 8, 4 + k, [0]) for k in range(8)],
}


# The red doors' tiles (the stage's g_RedDoorTiles: two rows of eight; a
# door's parameter's low byte picks the row, whose first four tiles stand in
# its doorway while it is shut and the last four while it is open).
RED_DOOR_TILES = {"no3": 0xDA0, "np3": 0xD78}  # file offsets in NO3.BIN / NP3.BIN, US
# The sealed doors' tiles (e_sealed_door.h g_eBlueDoorTiles, the same layout).
SEALED_DOOR_TILES = {"nz0": 0x26D0}  # file offset in NZ0.BIN, US


def red_door_lines(bank, disc_dir, stage_dir, layer, stage, objects):
    """'swap red_shut_TX_TY ...' and 'swap red_open_TX_TY ...' lines for each
    red door: four tiles down from 24 px above the door, which stands 31 px
    below its object and 4 px in from it (EntityRedDoor)."""
    out = []
    tables = {"red_door": RED_DOOR_TILES.get(stage), "sealed_door": SEALED_DOOR_TILES.get(stage)}
    doors = [o for o in objects if tables.get(o[0])]
    if not bank or not doors:
        return out
    with open(os.path.join(disc_dir, "ST", stage.upper(), f"{stage.upper()}.BIN"), "rb") as f:
        ovl = f.read()
    for kind, x, y, params, _, _ in doors:
        row = struct.unpack_from("<8H", ovl, tables[kind] + 16 * (params & 0xFF))
        dx = x - 4 if params & 0x100 else x + 4
        tx, ty = dx // 16, (y + 31 - 24) // 16
        for name, tiles in (("red_shut", row[:4]), ("red_open", row[4:])):
            for k, t in enumerate(tiles):
                code, pic = bank.tile_id(stage_dir, layer["tiledef"], t)
                out.append(f"swap {name}_{tx}_{ty} {tx} {ty + k} {code:02x} {pic:04x}")
    return out


def tile_set_lines(bank, stage_dir, layer, bg_layer, stage, i):
    """'swap NAME TX TY CODE PIC' lines for the objects' tile sets (TILE_SETS)."""
    out = []
    for name, tiles in TILE_SETS.get((stage, i), []) if bank else []:
        tdef = bg_layer["tiledef"] if name.startswith("bg_") and bg_layer else layer["tiledef"]
        for tx, ty, t in tiles:
            code, pic = bank.tile_id(stage_dir, tdef, t)
            out.append(f"swap {name} {tx} {ty} {code:02x} {pic:04x}")
    return out


def swap_lines(bank, disc_dir, stage_dir, layer, stage, i):
    """'swap NAME TX TY CODE PIC' lines for the room's tile swaps."""
    out = []
    if not bank:
        return out
    swaps = TILE_SWAPS.get((stage, i))
    if not swaps:
        return out
    with open(os.path.join(disc_dir, "ST", stage.upper(), f"{stage.upper()}.BIN"), "rb") as f:
        ovl = f.read()
    for name, tx, ty, addr in swaps:
        tiles = struct.unpack_from("<8H", ovl, addr - OVERLAY_BASE)
        for k, t in enumerate(tiles):
            code, pic = bank.tile_id(stage_dir, layer["tiledef"], t)
            out.append(f"swap {name} {tx} {ty + k} {code:02x} {pic:04x}")
    return out


EXIT_OVERRIDES = {
    ("no3", 19): "no3_00",
}

SPAWN_OVERRIDES = {
    ("no3", 0): (8, 41),
    ("np3", 0): (8, 41),
}


def pick_spawn(w, h, codes):
    """A standing spot near the left: an open 3-tile-tall gap above a floor."""
    for tx in range(1, w - 1):
        for ty in range(h - 2, 2, -1):
            if not is_plain_block(codes[(ty + 1) * w + tx]):
                continue
            if all(codes[(ty - k) * w + tx] == 0 for k in range(3)):
                return tx, ty
    return w // 2, h // 2


# Rooms that lead to another stage. A stage's room table ends with entries
# whose tile definition is 0xFF (-1 in the extracted rooms.json): not rooms
# but map squares where the game changes stage. Their layer field picks an
# entry of DRA.BIN's room-teleport table (the decomp's D_800A245C, 10 bytes
# each: x, y, the destination's room as an offset into its stage's room
# table (8 bytes a room), the stage being left, the destination stage). The
# destination room covers that square on the castle map, and x, y is where
# Alucard stands in it. A stage's file names, and its music, come from
# DRA.BIN's stage table (the decomp's g_StagesLba, 0x2C bytes an entry: the
# music id at 0x18, the overlay's name at 0x20). US addresses.
DRA_ADDR = 0x800A0000
ROOM_TELEPORTS = 0x800A245C
STAGES_LBA = 0x800A3C40


def _dra(disc_dir):
    with open(os.path.join(disc_dir, "DRA.BIN"), "rb") as f:
        return f.read()


def stage_name(dra, stage_id):
    """The overlay's name for a stage id ("NZ0" -> "nz0"), from the stage table."""
    ptr = struct.unpack_from("<I", dra, STAGES_LBA - DRA_ADDR + stage_id * 0x2C + 0x20)[0]
    o = ptr - DRA_ADDR
    if not 0 <= o < len(dra):
        return None
    return dra[o:dra.index(b"\0", o)].decode("ascii").lower()


def stage_music(dra, stage):
    """The music id DRA's stage table gives a stage, or 0."""
    for sid in range(0x80):
        o = STAGES_LBA - DRA_ADDR + sid * 0x2C
        if o + 0x2C > len(dra):
            break
        try:
            if stage_name(dra, sid) == stage:
                return struct.unpack_from("<I", dra, o + 0x18)[0]
        except (ValueError, UnicodeDecodeError):
            continue
    return 0


def is_teleport(room):
    return room.get("tileDefId", 0) in (-1, 0xFF)


def write_links(disc_dir, rooms, stage, path):
    """<stage>.links: 'music ID' and, per square leading to another stage,
    'teleport LEFT TOP RIGHT BOTTOM ROOM X Y' (map squares, destination room
    id, Alucard's place there in pixels)."""
    dra = _dra(disc_dir)
    lines = [f"# {stage}: from DRA.BIN's stage and room-teleport tables (tools/convert_rooms.py)",
             f"music {stage_music(dra, stage):#x}"]
    for room in rooms:
        if not is_teleport(room):
            continue
        x, y, offset, _, dest = struct.unpack_from("<5H", dra, ROOM_TELEPORTS - DRA_ADDR + room["layerId"] * 10)
        name = stage_name(dra, dest)
        if not name:
            continue
        lines.append(f"teleport {room['left']} {room['top']} {room['right']} {room['bottom']} "
                     f"{name}_{offset // 8:02d} {x} {y}")
    with open(path, "w") as f:
        f.write("\n".join(lines) + "\n")
    return len(lines) - 2


def convert_stage(assets_dir, out_dir, stage, disc_dir=None):
    stage_dir = os.path.join(assets_dir, "st", stage)
    with open(os.path.join(stage_dir, "rooms.json")) as f:
        rooms = json.load(f)
    with open(os.path.join(stage_dir, "layers.json")) as f:
        layers = json.load(f)
    os.makedirs(out_dir, exist_ok=True)
    if disc_dir:
        gfx = StageGraphics(disc_dir, stage)
        bank = TileBank(gfx, SharedTiles(disc_dir, gfx))
    else:
        bank = None
    written = 0
    pending = []
    for i, room in enumerate(rooms):
        if is_teleport(room):
            continue  # a square leading to another stage (write_links)
        layer = layers[room["layerId"]]["fg"] if room["layerId"] < len(layers) else None
        if not layer or not layer.get("data") or layer["right"] < layer["left"]:
            continue
        w, h, codes = tile_codes(stage_dir, layer)
        sx, sy = SPAWN_OVERRIDES.get((stage, i)) or pick_spawn(w, h, codes)
        flags = []
        if layer.get("isLoadingRoom"):
            flags.append("loading room")
        if layer.get("isSaveRoom"):
            flags.append("save room")
        name = f"{stage.upper()} room {i}" + (f" ({', '.join(flags)})" if flags else "")
        lines = [
            f"# Converted from {stage} room {i}: map squares x {room['left']}-{room['right']}, y {room['top']}-{room['bottom']}",
            f"name {name}",
            f"size {w} {h}",
            f"spawn {sx} {sy}",
            f"map {room['left']} {room['top']}",
        ]
        fg_z = next((layer[k] for k in ("zPriority", "z_priority", "priority") if k in layer), None)
        bg_def = layers[room["layerId"]].get("bg") or {}
        bg_z = next((bg_def[k] for k in ("zPriority", "z_priority", "priority") if k in bg_def), 0)
        if fg_z is not None:  # CHECK: the key the extractor uses for LayerDef.zPriority
            lines.append(f"layer_z {fg_z} {bg_z}")
        if layer.get("isSaveRoom"):
            lines.append("save_room")  # the save coffin floats here (save_coffin.h)
        lines += swap_lines(bank, disc_dir, stage_dir, layer, stage, i)
        set_at = len(lines)  # where the objects tile sets go (numbered after all rooms)
        if (stage, i) in EXIT_OVERRIDES:
            lines.append(f"exit right {EXIT_OVERRIDES[(stage, i)]}")
        objects = room_entities(stage_dir, room)
        if any(o[0] == "bg_lightning" for o in objects):
            lines.append("lightning")
        lines += [f"object {n} {x} {y} {p} {slot} {mode}" for n, x, y, p, slot, mode in objects]
        lines.append("---codes")
        for ty in range(h):
            lines.append("".join("%02x" % c for c in codes[ty * w:(ty + 1) * w]))
        if bank:
            _, _, fg = bank.layer_ids(stage_dir, layer)
            if fg is not None:
                lines.append(f"---fg {layer.get('flags', 0)}")
                lines += tile_lines(w, h, fg)
                bg_layer = layers[room["layerId"]].get("bg")
                if bg_layer and bg_layer.get("data") and bg_layer["right"] >= bg_layer["left"]:
                    bw, bh, bg = bank.layer_ids(stage_dir, bg_layer)
                    if bg is not None:
                        lines.append(f"---bg {bw} {bh} {bg_layer.get('scrollMode', 0)} {bg_layer.get('flags', 0)}")
                        lines += tile_lines(bw, bh, bg)
        pending.append((os.path.join(out_dir, f"{stage}_{i:02d}.room"), lines, set_at, i, layer,
                        layers[room["layerId"]].get("bg"), objects))
        written += 1
    # The objects' tile sets last, so their new pictures are numbered after
    # every room's own and existing picture numbers stay as they were.
    for path, lines, set_at, i, layer, bg_layer, objects in pending:
        lines[set_at:set_at] = (tile_set_lines(bank, stage_dir, layer, bg_layer, stage, i) +
                                red_door_lines(bank, disc_dir, stage_dir, layer, stage, objects))
        with open(path, "w") as f:
            f.write("\n".join(lines) + "\n")
    if bank:
        bank.write(os.path.join(out_dir, f"{stage}.tiles"))
        print(f"{stage}: {len(bank.pixels)} tile pictures")
        remap = lightning_palettes(disc_dir, stage)
        if remap:
            bank.write(os.path.join(out_dir, f"{stage}.lit.tiles"), bank.lit_pixels(remap))
            print(f"{stage}: lightning palettes {', '.join('%x' % k for k in sorted(remap))}")
        hall = hall_palettes(disc_dir, stage)
        if hall:
            n = bank.write_hall(os.path.join(out_dir, f"{stage}.hall.tiles"), hall)
            print(f"{stage}: {n} hallway tile pictures in {HALL_STATES} palette states")
        write_scenery_pages(bank.gfx, remap or {}, stage, os.path.join(out_dir, f"{stage}.pages"))
    if disc_dir:
        n = write_links(disc_dir, rooms, stage, os.path.join(out_dir, f"{stage}.links"))
        print(f"{stage}: {n} ways to other stages")
    return written, sum(1 for r in rooms if not is_teleport(r))


def main():
    args = sys.argv[1:]
    disc_dir = None
    if args[:1] == ["--disc"] and len(args) >= 2:
        disc_dir = os.path.expanduser(args[1])
        args = args[2:]
    if len(args) < 2:
        sys.exit(__doc__)
    assets_dir, out_dir = os.path.expanduser(args[0]), os.path.expanduser(args[1])
    stages = args[2:] or sorted(os.listdir(os.path.join(assets_dir, "st")))
    for stage in stages:
        try:
            n, total = convert_stage(assets_dir, out_dir, stage, disc_dir)
            print(f"{stage}: {n} of {total} rooms converted")
        except (OSError, ValueError, KeyError) as e:
            print(f"{stage}: skipped ({e})")


if __name__ == "__main__":
    main()
