#!/usr/bin/env python3
"""Read the red doors' swinging leaf picture from your disc.

    tools/convert_red_door.py <disc files dir> <out dir>
    tools/convert_red_door.py ~/Documents/Requiem-assets/disc/us \\
                              ~/Documents/Requiem-assets/content/sprites

The original (EntityRedDoor) draws the leaf as shaded quads cut from texture
page 0x1F (video memory x 0x3C0, rows 256-511), which F_GAME.BIN fills, with
palette 0x198: the leaf's edge at u 177-183 and its face at u 136-168, both
v 33-95. This cuts the 64 x 64 square around them (u 128-191, v 32-95) as
frame 1 of red_door.isprites (RQIX, see convert_sprite_sets.py; colour
indices only, drawn with palette 0x198 from the sprite bank's palettes).

While the door waits shut the original hides those quads and shows the
entity's own picture instead: DRA.BIN's shared animation set 7, frame 1 (the
door edge-on, palette 0x198, inside a glowing outline drawn with palette
0x16D, one of the game's colour-cycling palettes). That frame's parts are
written as frame 2, with their own palettes.

Keep the output outside the repository: it comes from your copy of the game.
"""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from convert_player import DRA_BASE, Image, build_vram, texel4  # noqa: E402
from convert_sprite_sets import write_set  # noqa: E402

PAGE = 0x1F
U0, V0, SIZE = 128, 32, 64
SPRITE_BANKS = 0x800A3B70  # DRA's shared animation sets, by number
SHUT_SET, SHUT_FRAME = 7, 1


def frame_parts_indexed(dra, vram, ptr):
    """A DRA animation frame's parts as (x, y, w, h, palette, indices), with
    the same flips and trims as tools/convert_objects.py applies."""
    out = []
    count = dra.u16(ptr)
    for k in range(min(count, 32)):
        flags, px, py, w, h, clut, area, left, top, right, bottom = struct.unpack_from(
            "<11h", dra.data, ptr + 2 + 22 * k - dra.base)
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
        if w <= 0 or h <= 0:
            continue
        idx = bytearray()
        for yy in range(h):
            for xx in range(w):
                u = (right - 1 - xx) if flags & 2 else (left + xx)
                v = (bottom - 1 - yy) if flags & 1 else (top + yy)
                idx.append(texel4(vram, page, (u + du) & 0xFF, (v + dv) & 0xFF))
        out.append((px, py, w, h, clut, bytes(idx)))
    return out


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    disc, out_dir = os.path.expanduser(sys.argv[1]), os.path.expanduser(sys.argv[2])
    with open(os.path.join(disc, "DRA.BIN"), "rb") as f:
        dra = Image(f.read(), DRA_BASE)
    with open(os.path.join(disc, "BIN", "F_GAME.BIN"), "rb") as f:
        game = f.read()
    vram = build_vram(dra, game)
    idx = bytes(texel4(vram, PAGE, U0 + u, V0 + v) for v in range(SIZE) for u in range(SIZE))
    lit = sum(1 for b in idx if b)
    if not lit:
        sys.exit("the leaf's texels are empty: is this the US release's F_GAME.BIN?")
    os.makedirs(out_dir, exist_ok=True)
    path = os.path.join(out_dir, "red_door.isprites")
    bank = dra.u32(SPRITE_BANKS + 4 * SHUT_SET)
    shut = frame_parts_indexed(dra, vram, dra.u32(bank + 4 * SHUT_FRAME))
    if not shut:
        sys.exit("the shut door's frame (DRA set 7, frame 1) is empty")
    write_set(path, [[], [(0, 0, SIZE, SIZE, 0, idx)], shut])
    print(f"red door leaf: {lit} of {SIZE * SIZE} texels; shut door: {len(shut)} parts -> {path}")


if __name__ == "__main__":
    main()
