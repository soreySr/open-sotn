#!/usr/bin/env python3
"""Read animation sets (enemies, effects, item drops) from your disc with
their palette indices kept, so the engine can draw each frame in any of the
palettes the original switches between (colour variants, hit flashes, the
mermen's death fade, the zombies' three shades).

How the original draws an entity (decomp: dra/4B758.c, RenderEntities): its
animation set is a list of frames, each a few rectangles cut from video
memory. A rectangle's texture page is the part's own plus the entity's
unk5A; its palette is the part's own plus the entity's palette, or, when
the entity's palette has the 0x8000 flag, the entity's palette alone.
Palettes are global numbers into the colour table the stage fills (the
stage's F_<STAGE>.BIN strip and overlay palette table, with the shared
palettes 0x100-0x1FF from F_GAME.BIN).

Video memory is rebuilt the way the game fills it: F_GAME.BIN at boot, the
stage's tile pages when the stage loads, then the overlay's graphics bank
for the room (each enemy's pictures come with the rooms it lives in).

Writes into <out dir>:

    <stage>.palettes          the stage's whole colour table (RQPL)
    <stage>_ovlN.isprites     overlay animation set N (RQIX)
    dra<N>.isprites           shared animation set N from DRA.BIN (RQIX)

    tools/convert_sprite_sets.py <disc files dir> <out dir> [stage]
    tools/convert_sprite_sets.py ~/Documents/Requiem-assets/disc/us \\
                                 ~/Documents/Requiem-assets/content/sprites no3

Keep the output outside the repository: it comes from your copy of the game.

Formats (little-endian):
  RQPL: "RQPL", u32 count; per palette: u16 number, 16 x u16 PlayStation
        colours (0x0000 see-through, bit 15 the blend bit).
  RQIX: "RQIX", u32 frame count; per frame: u16 part count; per part:
        i16 x, i16 y (relative to the entity as stored: sets face left),
        u16 width, u16 height, u16 palette (the part's own, before the
        entity's palette is added), then width x height bytes of colour
        indices, row by row (4-bit; an 8-bit picture's index n is colour
        n & 15 of palette + n / 16).
"""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from convert_player import DRA_BASE, Image, build_vram as build_game_vram, texel4  # noqa: E402
from convert_rooms import OVERLAY_BASE, StageGraphics  # noqa: E402
from convert_stage_sprites import Overlay, build_vram as add_stage_vram, HEADER_SPRITE_BANKS  # noqa: E402

DRA_SPRITE_BANKS = 0x800A3B70
GAME_PALETTE_BASE = 0x40000

# Per stage: overlay animation set -> (graphics bank loaded with it, the
# entity's unk5A). The graphics banks were matched to the enemies whose
# pictures they hold (rooms place zombies with wargs, mermen with bats,
# the sword skeletons alone); unk5A comes from the stage's EInit table
# (decomp: src/st/no3/e_init.c).
STAGE_SETS = {
    "no3": {
        2: (3, 0x48),   # bone scimitar and its flying bones
        3: (2, 0x48),   # merman 2, the water splashes and drops
        4: (2, 0x4A),   # merman, its fireball
        5: (2, 0x4C),   # bat
        6: (6, 0x48),   # warg
        7: (6, 0x4D),   # zombie
        8: (1, 0x44),   # Death, his scythe and its after-images (the Death encounter; bank 1 lights them)
        9: (2, 0x53),   # the opaque explosion puff's second kind (merman 2's death)
    },
    # The Alchemy Laboratory: banks are the rooms' entityGfxId (rooms.json)
    # of a room the enemy lives in; unk5A from the stage's EInit table
    # (tools/convert_stage_data.py writes it to nz0.stage.json).
    # bank None: the first graphics bank that fills every video memory
    # block the set's frames read (find_bank).
    "nz0": {
        1: (6, 0),      # breakable type 1 (frames 4-6; room 5), unk5A from E_BREAKABLE's set-up
        2: (None, 0x4C),  # blood skeleton
        3: (19, 0x4D),  # bone scimitar and its flying bones (room 18)
        4: (None, 0x48),  # axe knight and its axe
        5: (None, 0x4A),  # bloody zombie
        6: (None, 0x4E),  # skeleton, its thrown bone and its pieces
        7: (None, 0x50),  # spittle bone and its spit
        8: (3, 0x4B),   # breakable type 2 (frames 14-17; room 2): its set-up gives unk5A 0x4B, palette 0x219
        9: (None, 0x4F), 10: (None, 0x53), 12: (None, 0x4C),  # the stage's other effects
        # The twin bosses: graphics bank 16, the only bank that fills every
        # video memory block both sets read (Slogra 0x80/0xA0,0x100 and
        # 0x80,0x180; Gaibon 0xC0/0xE0,0x100). find_bank counts those
        # lower-half blocks as F_GAME.BIN's and settled on banks 1 and 7,
        # which hold other pictures there.
        13: (16, 0x48),  # Slogra, his spear and its shot
        14: (16, 0x4C),  # Gaibon and his far leg
        15: (None, 0x48),  # the cutscene's other actor (decomp: st/nz0/maria.c, EntityMariaNZ0: unk5A 0x48)
    },
}
# Pictures cut straight from the stage's texture pages: name -> list of
# frames (texture page, u, v, width, height, palette). The Castle Entrance's
# see-through water surface (decomp: src/st/e_transparent_water.h).
STAGE_RECTS = {
    "no3": {"water": [(0xF, 0xA1, 0x01, 0x26, 0x3E, 0x18), (0xF, 0xC9, 0x01, 0x26, 0x3E, 0x18),
                      (0xF, 0xA1, 0x41, 0x26, 0x3E, 0x18)],
            # The picture Death's two quads show as he appears (decomp: no3
            # e_death.c, EntityDeath step 0: texture page unk5A / 4 = 0x11,
            # u 0x10-0x38, v 0xB0-0xFF, palette 0x2D6).
            "death_rise": [(0x11, 0x10, 0xB0, 0x28, 0x50, 0x2D6)],
            # The swirling sky over Death's room (decomp: no3
            # e_death_sky_swirl.c: texture page 0x12, u 0-0xFF, v 0x80-0xFF,
            # palette 0x1F), mapped onto a turning plane by the engine.
            "death_sky": [(0x12, 0x00, 0x80, 0x100, 0x80, 0x1F)],
            # The weights' chain links (decomp: src/st/entrance_weights.h:
            # texture page 0xF, u 0xE0-0xF0, v 0x54-0x74, palette 0x22).
            "chain": [(0xF, 0xE0, 0x54, 0x10, 0x20, 0x22)]},
    # The area name banner's two halves (decomp: st/e_stage_name_us.h:
    # texture page 17, u 4-120 v 0-40 and u 8-124 v 64-104; the engine
    # draws them with palettes 0x19D, the outline, and 0x19F, the fill).
    "nz0": {"stage_name": [(0x11, 4, 0, 116, 40, 0x19F), (0x11, 8, 64, 116, 40, 0x19F)],
            # The wall torches' glow behind each flame (decomp: st/nz0/
            # e_breakable.c, type 2: texture page 0x12, u 0xC8-0xF8, v 0x80-
            # 0xA0; drawn with palettes 0x21B and 0x21C in turn).
            "torch_glow": [(0x12, 0xC8, 0x80, 0x30, 0x20, 0x21B)],
            # The floor buttons, spikes and the movable box (decomp: st/nz0/
            # e_nz0_room2.c, e_puzzle.c: texture page 0xF, palette 9).
            "lab": [(0xF, 72, 200, 16, 16, 9), (0xF, 40, 200, 32, 32, 9), (0xF, 8, 200, 32, 32, 9),
                    # the cannon, its mount and its lever (e_cannon.c)
                    (0xF, 0x28, 0xA8, 0x38, 0x20, 9), (0xF, 0x28, 0x80, 0x40, 0x28, 9),
                    (0xF, 0x68, 0x80, 8, 0x28, 9),
                    # the elevators' cage and rope (e_elevator.c, e_elevator2.c)
                    (0xF, 8, 0x80, 0x20, 0x48, 9), (0xF, 0, 0x80, 8, 0x40, 9),
                    # the purple brick background (e_purple_brick.c: palette 4)
                    (0xF, 0x80, 0x80, 0x80, 0x40, 4)],
            # The sealed door (decomp: st/e_sealed_door.h): frame 1 the leaf's
            # texture (edge u 3-13, faces u 0x13-0x3D, v 3-0x45; palette
            # 0x232), frame 2 the shut door's glow (u 0x40-0x50, v 0-0x48,
            # palette 0x233, drawn additively).
            "sealed_door": [(0x15, 0, 0, 0x50, 0x48, 0x232), (0x15, 0x40, 0, 0x10, 0x48, 0x233)]},
}
# The graphics bank each picture group is cut with (2 unless named here).
STAGE_RECT_BANKS = {"death_rise": 1, "death_sky": 1, "stage_name": 10, "torch_glow": 3}
# Shared sets from DRA.BIN: 2 explosions, 3 candles and prizes, 5 and 8
# effects, 9 sub-weapons (the holy water's vial), 14 the dust puffs. unk5A each is drawn with (0 unless noted).
DRA_SETS = {2: 0, 3: 0, 5: 0, 8: 0, 9: 0, 14: 0x79}  # 9: the holy water's vial (frame 0x1D)
MAX_FRAMES = 256


def read_frame(img, ptr, vram, shift):
    """A frame's parts as (x, y, w, h, palette, indices)."""
    out = []
    count = img.u16(ptr)
    if count > 32:
        return out
    for k in range(count):
        flags, px, py, w, h, clut, area, left, top, right, bottom = struct.unpack_from(
            "<11h", img.data, ptr + 2 + 22 * k - img.base)
        area = (area + shift) & 0xFFFF
        page, quarter = area >> 2, area & 3
        du, dv = (128 if quarter & 1 else 0), (128 if quarter & 2 else 0)
        if flags & 4:
            w -= 1; right -= 1
            if flags & 2: px += 1
        if flags & 8:
            h -= 1; bottom -= 1
            if flags & 1: py += 1
        if flags & 0x10:
            w -= 1; left += 1
            if not flags & 2: px += 1
        if flags & 0x20:
            h -= 1; top += 1
            if not flags & 1: py += 1
        if w <= 0 or h <= 0 or w > 256 or h > 256:
            continue
        idx = bytearray()
        for yy in range(h):
            for xx in range(w):
                u = (right - 1 - xx) if flags & 2 else (left + xx)
                v = (bottom - 1 - yy) if flags & 1 else (top + yy)
                idx.append(texel4(vram, page, (u + du) & 0xFF, (v + dv) & 0xFF))
        out.append((px, py, w, h, clut & 0xFFFF, bytes(idx)))
    return out


def read_set(img, bank, vram, shift):
    frames = []
    for i in range(MAX_FRAMES):
        if not img.ok(bank + 4 * i, 4):
            break
        p = img.u32(bank + 4 * i)
        if i > 0 and p and not img.ok(p, 2):
            break  # past the end of the frame list
        if i > 0 and p == 0 and frames and not frames[-1]:
            pass
        frames.append(read_frame(img, p, vram, shift) if p and img.ok(p, 2) else [])
    while frames and not frames[-1]:
        frames.pop()
    return frames


class Wrap:
    """Overlay as an Image (base address, u16/u32 readers)."""
    def __init__(self, ovl):
        self.data, self.base = ovl.data, OVERLAY_BASE
        self.ovl = ovl
    def ok(self, a, n=1): return self.ovl.ok(a, n)
    def u16(self, a): return self.ovl.u16(a)
    def u32(self, a): return self.ovl.u32(a)


def find_bank(ovl, set_ptr, shift):
    """The first of the overlay's graphics banks (0..63) that writes every
    128 x 128 video memory block the set's frames read; None if none does."""
    from convert_stage_sprites import HEADER_GFX_BANKS
    need = set()
    for i in range(MAX_FRAMES):
        if not ovl.ok(set_ptr + 4 * i, 4):
            break
        fp = ovl.u32(set_ptr + 4 * i)
        if i > 0 and fp and not ovl.ok(fp, 2):
            break
        if not fp or not ovl.ok(fp, 2):
            continue
        n = ovl.u16(fp)
        if n > 32:
            continue
        for k in range(n):
            area = (struct.unpack_from("<h", ovl.data, ovl.at(fp) + 2 + 22 * k + 12)[0] + shift) & 0xFFFF
            page, q = area >> 2, area & 3
            need.add(((page % 16) * 64 + (0x20 if q & 1 else 0), (page // 16) * 256 + (0x80 if q & 2 else 0)))
    gb = ovl.u32(OVERLAY_BASE + HEADER_GFX_BANKS)
    for g in range(64):
        if not ovl.ok(gb + 4 * g, 4):
            break
        b = ovl.u32(gb + 4 * g)
        if not ovl.ok(b, 4):
            continue
        got, e = set(), b + 4
        while ovl.ok(e, 12) and ovl.u32(e) != 0xFFFFFFFF:
            xy = ovl.u32(e)
            got.add((xy >> 16, xy & 0xFFFF))
            e += 12
        # Blocks from F_GAME.BIN or the stage's tile pages need no bank.
        if all((x, y) in got or (y >= 256 and x < 0x200) or (y < 256 and x >= 0x200) for x, y in need):
            if any(b in got for b in need) or not need:
                return g
    return None


def write_set(path, frames):
    with open(path, "wb") as f:
        f.write(b"RQIX")
        f.write(struct.pack("<I", len(frames)))
        for parts in frames:
            f.write(struct.pack("<H", len(parts)))
            for x, y, w, h, clut, idx in parts:
                f.write(struct.pack("<hhHHH", x, y, w, h, clut))
                f.write(idx)


def write_palettes(path, gfx, game):
    pals = []
    for n in range(0x400):
        p = gfx.clut[n * 16:n * 16 + 16]
        if not any(p) and game and 0x100 <= n < 0x200:
            p = list(struct.unpack_from("<16H", game, GAME_PALETTE_BASE + (n - 0x100) * 32))
        if any(p):
            pals.append((n, p))
    with open(path, "wb") as f:
        f.write(b"RQPL")
        f.write(struct.pack("<I", len(pals)))
        for n, p in pals:
            f.write(struct.pack("<H16H", n, *p))
    return len(pals)


def stats(frames):
    parts = sum(len(f) for f in frames)
    px = sum(len(p[5]) for f in frames for p in f)
    clear = sum(p[5].count(0) for f in frames for p in f)
    cluts = sorted({p[4] for f in frames for p in f})
    return parts, px, clear, cluts


def convert(disc, out_dir, stage):
    os.makedirs(out_dir, exist_ok=True)
    with open(os.path.join(disc, "DRA.BIN"), "rb") as f:
        dra = Image(f.read(), DRA_BASE)
    with open(os.path.join(disc, "BIN", "F_GAME.BIN"), "rb") as f:
        game = f.read()
    st = os.path.join(disc, "ST", stage.upper())
    with open(os.path.join(st, f"{stage.upper()}.BIN"), "rb") as f:
        ovl = Overlay(f.read())
    gfx = StageGraphics(disc, stage)
    n = write_palettes(os.path.join(out_dir, f"{stage}.palettes"), gfx, game)
    print(f"{stage}.palettes: {n} palettes")

    game_vram = build_game_vram(dra, game)

    def stage_vram(bank):
        v = list(game_vram)
        staged = add_stage_vram(gfx, ovl, bank)
        # add_stage_vram starts from zero: copy over what it filled (the tile
        # pages and the bank), keeping F_GAME.BIN's blocks elsewhere.
        for i, w in enumerate(staged):
            if w:
                v[i] = w
        return v

    banks = ovl.u32(OVERLAY_BASE + HEADER_SPRITE_BANKS)
    vram_cache = {}
    for number, (bank, shift) in sorted(STAGE_SETS.get(stage, {}).items()):
        ptr = ovl.u32(banks + 4 * number) if ovl.ok(banks + 4 * number, 4) else 0
        if not ovl.ok(ptr, 4):
            print(f"{stage} set {number}: not in the overlay, skipped")
            continue
        if bank is None:
            bank = find_bank(ovl, ptr, shift)
            if bank is None:
                print(f"{stage} set {number}: no graphics bank fills its pictures, skipped")
                continue
        if bank not in vram_cache:
            vram_cache[bank] = stage_vram(bank)
        frames = read_set(Wrap(ovl), ptr, vram_cache[bank], shift)
        path = os.path.join(out_dir, f"{stage}_ovl{number}.isprites")
        write_set(path, frames)
        parts, px, clear, cluts = stats(frames)
        print(f"{stage} set {number} (bank {bank}, shift {shift:#x}): {len(frames)} frames, {parts} parts, "
              f"{clear}/{px} pixels index 0, part palettes {[hex(c) for c in cluts][:8]} -> {path}")

    for name, rects in STAGE_RECTS.get(stage, {}).items():
        rb = STAGE_RECT_BANKS.get(name, 2)
        if rb not in vram_cache:
            vram_cache[rb] = stage_vram(rb)
        v = vram_cache[rb]
        frames = [[]]
        for page, u0, v0, w, h, pal in rects:
            idx = bytes(texel4(v, page, (u0 + u) & 0xFF, (v0 + y) & 0xFF) for y in range(h) for u in range(w))
            frames.append([(0, 0, w, h, pal, idx)])
        path = os.path.join(out_dir, f"{stage}_{name}.isprites")
        write_set(path, frames)
        print(f"{stage} {name}: {len(frames) - 1} frames cut from the texture pages -> {path}")

    # The shared sets, drawn over the stage's video memory with the room
    # graphics of the Castle Entrance's first enemy rooms: written with the
    # Castle Entrance only, so converting another stage leaves them as they are.
    if stage != "no3":
        return
    shared = vram_cache.get(6) or stage_vram(6)
    for number, shift in sorted(DRA_SETS.items()):
        bank = dra.u32(DRA_SPRITE_BANKS + 4 * number)
        if not dra.ok(bank, 4):
            print(f"dra set {number}: not found")
            continue
        frames = read_set(dra, bank, shared, shift)
        path = os.path.join(out_dir, f"dra{number}.isprites")
        write_set(path, frames)
        parts, px, clear, cluts = stats(frames)
        print(f"dra set {number}: {len(frames)} frames, {parts} parts, {clear}/{px} index 0, "
              f"part palettes {[hex(c) for c in cluts][:8]} -> {path}")


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    disc, out_dir = os.path.expanduser(sys.argv[1]), os.path.expanduser(sys.argv[2])
    for stage in sys.argv[3:] or ["no3"]:
        convert(disc, out_dir, stage)


if __name__ == "__main__":
    main()
