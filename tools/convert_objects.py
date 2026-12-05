#!/usr/bin/env python3
"""Read the pictures of shared objects (candles and the like) from your disc.

Objects in the original are drawn from "animation sets": lists of frames,
each frame a few rectangles cut from video memory with a palette. The sets
shared by every stage live in DRA.BIN and cut their rectangles from the
fixed graphics F_GAME.BIN puts in video memory (see convert_player.py).
This writes each requested set as <out dir>/dra<N>.sprites, which the engine
loads from content/objects/ beside your rooms.

    tools/convert_objects.py <disc files dir> <out dir> [set ...]
    tools/convert_objects.py ~/Documents/Requiem-assets/disc/us \\
                             ~/Documents/Requiem-assets/content/objects 3

Sets: 3 holds the candles; 6 and 12 the Castle Entrance's room foregrounds
(the loading rooms' archways). Those two cut texture page 0x1C at u 128-255,
v 0-127 (video memory x 0x320, y 0x100), which F_GAME.BIN leaves empty: the
game fills that 128 x 128 square while it runs from one of DRA.BIN's own
graphics lists (a table at 0x800A3B5C, entries like the stages' graphics
banks: kind 4, compressed, then destination, size and data). Lists 3 and 4
both fill that square; set 12 is drawn over list 3 and set 6 over list 4
(SET_GFX_LIST). Keep the output outside the repository: it comes from your
copy of the game.

TODO(verify): which code loads those lists, and when (the pairing above was
found by fitting: with the right picture the pieces of each frame join
seamlessly, with the other they don't).

File format (little-endian): "RQOB", u32 frame count; per frame a u16 part
count; per part i16 x, i16 y (relative to the object, facing right), u16
width, u16 height, then width x height ARGB pixels, already flipped as drawn.
Alpha 0 is see-through, 0x7F marks pixels with the PlayStation's blend bit
(mixed when the object is drawn see-through), 0xFF solid.
"""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from convert_player import DRA_BASE, Image, build_vram, texel4  # noqa: E402

SPRITE_BANKS = 0x800A3B70   # DRA's shared animation sets, by number
GAME_PALETTE_BASE = 0x40000  # F_GAME.BIN: palettes 0x100-0x1FF follow the pixels
MAX_FRAMES = 64
DRA_GFX_LISTS = 0x800A3B5C   # DRA's own graphics lists, by number (0-4)
SET_GFX_LIST = {6: 4, 12: 3}  # which list fills video memory for a set


def load_gfx_list(dra, vram, number):
    """Unpack DRA graphics list `number` into a copy of `vram`: each entry
    (destination x in the high half of its first word, y in the low; width
    in 4-bit pixels and height likewise; compressed data) as the stages'
    graphics banks are loaded."""
    from convert_stage_sprites import decompress  # here: that module imports this one
    out = list(vram)
    lst = dra.u32(DRA_GFX_LISTS + 4 * number)
    if not dra.ok(lst, 4) or dra.u32(lst) == 0xFFFFFFFF:
        return out
    kind, e = dra.u32(lst), lst + 4
    while dra.ok(e, 12) and dra.u32(e) != 0xFFFFFFFF:
        xy, wh, data = dra.u32(e), dra.u32(e + 4), dra.u32(e + 8)
        x, y, w, h = xy >> 16, xy & 0xFFFF, wh >> 16, wh & 0xFFFF
        if kind == 4 and dra.ok(data, 8):
            pix = decompress(dra.data, data - dra.base)
            words = w // 4
            for r in range(h):
                for k in range(words):
                    o = (r * words + k) * 2
                    if o + 2 <= len(pix) and y + r < 512 and x + k < 1024:
                        out[(y + r) * 1024 + x + k] = pix[o] | (pix[o + 1] << 8)
        e += 12
    return out


def colour(c):
    if c == 0:
        return 0
    r, g, b = c & 31, (c >> 5) & 31, (c >> 10) & 31
    alpha = 0x7F if c & 0x8000 else 0xFF
    return (alpha << 24) | ((r * 255 // 31) << 16) | ((g * 255 // 31) << 8) | (b * 255 // 31)


def palette(game, n):
    """A 16-colour palette by its global number (0x100-0x1FF from F_GAME.BIN)."""
    if not 0x100 <= n < 0x200:
        return None
    return struct.unpack_from("<16H", game, GAME_PALETTE_BASE + (n - 0x100) * 32)


def frame_parts(dra, vram, game, ptr, pal_get=None):
    """A frame's rectangles as (x, y, w, h, pixels). Same layout as the
    wolf's frames: flags (1 flip vertically, 2 flip horizontally, 4/8/0x10/
    0x20 trim right/bottom/left/top), position, size, palette, texture area
    and the texture rectangle."""
    out = []
    count = dra.u16(ptr)
    if count > 32:
        return out
    for k in range(count):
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
        pal = pal_get(clut) if pal_get else palette(game, clut)
        if w <= 0 or h <= 0 or pal is None:
            continue
        pixels = []
        for yy in range(h):
            for xx in range(w):
                u = (right - 1 - xx) if flags & 2 else (left + xx)
                v = (bottom - 1 - yy) if flags & 1 else (top + yy)
                pixels.append(colour(pal[texel4(vram, page, (u + du) & 0xFF, (v + dv) & 0xFF)]))
        out.append((px, py, w, h, pixels))
    return out


def convert_set(dra, vram, game, number, pal_get=None):
    bank = dra.u32(SPRITE_BANKS + 4 * number)
    frames = []
    for i in range(MAX_FRAMES):
        if not dra.ok(bank + 4 * i, 4):
            break
        p = dra.u32(bank + 4 * i)
        if i > 0 and not dra.ok(p, 2):
            break  # end of the frame list
        frames.append(frame_parts(dra, vram, game, p, pal_get) if dra.ok(p, 2) else [])
    return frames


def write(path, frames):
    with open(path, "wb") as f:
        f.write(b"RQOB")
        f.write(struct.pack("<I", len(frames)))
        for parts in frames:
            f.write(struct.pack("<H", len(parts)))
            for x, y, w, h, px in parts:
                f.write(struct.pack("<hhHH", x, y, w, h))
                f.write(struct.pack("<%dI" % len(px), *px))


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    disc, out_dir = os.path.expanduser(sys.argv[1]), os.path.expanduser(sys.argv[2])
    sets = [int(s, 0) for s in sys.argv[3:]] or [3]
    with open(os.path.join(disc, "DRA.BIN"), "rb") as f:
        dra = Image(f.read(), DRA_BASE)
    with open(os.path.join(disc, "BIN", "F_GAME.BIN"), "rb") as f:
        game = f.read()
    vram = build_vram(dra, game)
    pal_get = None
    os.makedirs(out_dir, exist_ok=True)
    for n in sets:
        set_vram = load_gfx_list(dra, vram, SET_GFX_LIST[n]) if n in SET_GFX_LIST else vram
        frames = convert_set(dra, set_vram, game, n, pal_get)
        path = os.path.join(out_dir, f"dra{n}.sprites")
        write(path, frames)
        print(f"set {n}: {len(frames)} frames, {sum(len(p) for p in frames)} parts -> {path}")


if __name__ == "__main__":
    main()
