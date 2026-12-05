#!/usr/bin/env python3
"""Read a stage's own animation set (the Castle Entrance's bushes, trees and
castle wall) from your disc.

Stage objects such as the Castle Entrance's background blocks draw from the
stage's animation set 1 (the original's 0x8001): a list of frames in the
stage overlay (NO3.BIN), each a few rectangles cut from video memory. That
memory holds the stage's tile pages (F_NO3.BIN, x 0x200-0x3FF) and the
pictures the overlay's graphics bank 1 unpacks into it. This rebuilds that
video memory, then writes, into <out dir>:

    <stage>_ovl1.sprites          every frame, each part in its own palette
    <stage>_ovl1_pXX.sprites      every frame with every part in palette XX
    <stage>_ovl1_t1.sprites       ... with the texture area moved on by one
                                  (objects with the original's unk5A = 1)

in the same format as convert_objects.py (RQOB). The engine loads them from
content/objects/ beside your rooms.

    tools/convert_stage_sprites.py <disc files dir> <out dir> [stage]
    tools/convert_stage_sprites.py ~/Documents/Requiem-assets/disc/us \\
                                   ~/Documents/Requiem-assets/content/objects no3

Keep the output outside the repository: it comes from your copy of the game.

NOT YET RUN AGAINST A DISC. It prints what it finds (bank addresses, where
each graphics entry goes, which texture areas and palettes the frames use,
how many pixels came out see-through) so a wrong guess shows up at once.
Points to confirm are marked CHECK.
"""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from convert_player import texel4  # noqa: E402
from convert_rooms import OVERLAY_BASE, StageGraphics  # noqa: E402
from convert_objects import colour, write  # noqa: E402

# The overlay starts with its header (decomp: include/game.h, Overlay):
# Update, HitDetection, UpdateRoomPosition, InitRoomEntities, rooms,
# spriteBanks (+0x14), cluts, objLayoutHorizontal, tileLayers, gfxBanks (+0x24).
HEADER_SPRITE_BANKS = 0x14
HEADER_GFX_BANKS = 0x24
GFX_BANK_COMPRESSED = 4   # CHECK: GfxBankKind order NONE, 4BPP, 8BPP, 16BPP, COMPRESSED
MAX_FRAMES = 128

# Palette overrides and texture-area shifts the Castle Entrance's block
# kinds use (core/src/bg_blocks.cpp).
VARIANTS = {"no3": [(0, 0), (0x68, 0), (0x69, 0), (0x49, 0), (0, 1)],
            "np3": [(0, 0), (0x68, 0), (0x69, 0), (0x49, 0), (0, 1)]}
GAME_PALETTE_BASE = 0x40000  # F_GAME.BIN: palettes 0x100-0x1FF follow its pixels


class Overlay:
    def __init__(self, data):
        self.data = data

    def ok(self, addr, size=1):
        return OVERLAY_BASE <= addr and addr + size <= OVERLAY_BASE + len(self.data)

    def u32(self, a): return struct.unpack_from("<I", self.data, a - OVERLAY_BASE)[0]
    def u16(self, a): return struct.unpack_from("<H", self.data, a - OVERLAY_BASE)[0]
    def at(self, a): return a - OVERLAY_BASE


def decompress(src, start):
    """The original's graphics decompression (decomp: dra/4AEA4.c,
    DecompressData), re-implemented: 8 bytes of dictionary, then a stream
    of 4-bit commands writing 4-bit pixels, low nibble first; command 15
    ends it. Returns the unpacked bytes."""
    table = list(src[start:start + 8])
    pos = start + 8
    high = False
    out = bytearray()
    pending = None

    def read():
        nonlocal pos, high
        b = src[pos]
        if not high:
            high = True
            return b >> 4
        high = False
        pos += 1
        return b & 0xF

    def put(n):
        nonlocal pending
        if pending is None:
            pending = n
        else:
            out.append(pending | (n << 4))
            pending = None

    while True:
        op = read()
        if op == 0:
            count = read() * 16 + read() + 0x13
            for _ in range(count): put(0)
        elif op == 1:
            put(read())
        elif op == 2:
            c = read(); put(c); put(c)
        elif op == 3:
            put(read()); put(read())
        elif op == 4:
            put(read()); put(read()); put(read())
        elif op == 5:
            c = read(); n = read() + 3
            for _ in range(n): put(c)
        elif op == 6:
            n = read() + 3
            for _ in range(n): put(0)
        elif op == 15:
            if pending is not None:
                out.append(pending)
            return bytes(out)
        else:
            ch = table[op - 7]
            kind = ch & 0xF0
            if kind == 0x20:
                put(ch & 0xF); put(ch & 0xF)
            elif kind == 0x10:
                put(ch & 0xF)
            elif kind == 0x60:
                for _ in range((ch & 0xF) + 3): put(0)


def build_vram(gfx, ovl, bank_index):
    """Video memory (1024 x 512 halfwords): the stage's tile pages, then the
    overlay's graphics bank on top, as the game loads them."""
    vram = [0] * (1024 * 512)
    for y in range(256):
        for x in range(0x200, 0x400):
            vram[y * 1024 + x] = gfx.vram16(x, y)
    banks = ovl.u32(OVERLAY_BASE + HEADER_GFX_BANKS)
    if not ovl.ok(banks, 4 * (bank_index + 1)):
        print(f"  graphics banks at {banks:08x}: not in the overlay, skipped")
        return vram
    bank = ovl.u32(banks + 4 * bank_index)
    kind = ovl.u32(bank) if ovl.ok(bank, 4) else -1
    print(f"  graphics bank {bank_index} at {bank:08x}, kind {kind}")
    e = bank + 4
    while ovl.ok(e, 12) and ovl.u32(e) != 0xFFFFFFFF:
        xy, wh, data = ovl.u32(e), ovl.u32(e + 4), ovl.u32(e + 8)
        x, y, w, h = xy >> 16, xy & 0xFFFF, wh >> 16, wh & 0xFFFF   # CHECK: x in the high half
        if x >= 1024 or y >= 512:
            x, y, w, h = xy & 0xFFFF, xy >> 16, wh & 0xFFFF, wh >> 16
        if kind == GFX_BANK_COMPRESSED:
            pix = decompress(ovl.data, ovl.at(data))
            words = w // 4                       # 4-bit pixels: w texels = w / 4 halfwords
        else:
            bits = {1: 4, 2: 8, 3: 16}.get(kind, 4)
            words = w * bits // 16
            pix = ovl.data[ovl.at(data):ovl.at(data) + words * h * 2]
        print(f"    -> vram x {x:#x} y {y:#x}, {w}x{h} ({words} halfwords wide), {len(pix)} bytes")
        for r in range(h):
            for k in range(words):
                o = (r * words + k) * 2
                if o + 2 <= len(pix) and y + r < 512 and x + k < 1024:
                    vram[(y + r) * 1024 + x + k] = pix[o] | (pix[o + 1] << 8)
        e += 12
    return vram


def palettes(gfx, game):
    """Palette lookup by global number: the stage's (from StageGraphics), with
    0x100-0x1FF from F_GAME.BIN where the stage doesn't set them."""
    def get(n):
        base = n * 16
        if base + 16 <= len(gfx.clut) and any(gfx.clut[base:base + 16]):
            return gfx.clut[base:base + 16]
        if game and 0x100 <= n < 0x200:
            return list(struct.unpack_from("<16H", game, GAME_PALETTE_BASE + (n - 0x100) * 32))
        return None
    return get


def frame_parts(ovl, vram, pal, ptr, override, shift, seen):
    """Same rectangle layout as convert_objects.frame_parts: flags, offset,
    size, palette, texture area, texture rectangle. `override` replaces each
    part's palette; `shift` moves the texture area on (CHECK: what the
    original's unk5A does)."""
    out = []
    count = ovl.u16(ptr)
    if count > 32:
        return out
    for k in range(count):
        flags, px, py, w, h, clut, area, left, top, right, bottom = struct.unpack_from(
            "<11h", ovl.data, ovl.at(ptr) + 2 + 22 * k)
        area += shift
        if override:
            clut = override
        seen.add((area, clut))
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
        p = pal(clut)
        if w <= 0 or h <= 0 or p is None:
            continue
        if shift:
            # The shifted area (the upper castle wall, kind 0xC) sits against
            # a foreground tree trunk and a bush, and its rectangles take in a
            # few of their texels. Those use palette entries that this palette
            # leaves as the placeholder green 0x03E0 (13-15 of palette 0x46);
            # the wall's own bricks use 1-12. Shown as see-through here.
            # CHECK against the original: they may instead be hidden behind
            # the room's tiles there.
            p = [0 if c == 0x03E0 else c for c in p]
        pixels = []
        for yy in range(h):
            for xx in range(w):
                u = (right - 1 - xx) if flags & 2 else (left + xx)
                v = (bottom - 1 - yy) if flags & 1 else (top + yy)
                pixels.append(colour(p[texel4(vram, page, (u + du) & 0xFF, (v + dv) & 0xFF)]))
        out.append((px, py, w, h, pixels))
    return out


def convert(disc, out_dir, stage):
    st = os.path.join(disc, "ST", stage.upper())
    with open(os.path.join(st, f"{stage.upper()}.BIN"), "rb") as f:
        ovl = Overlay(f.read())
    game = None
    game_path = os.path.join(disc, "BIN", "F_GAME.BIN")
    if os.path.exists(game_path):
        with open(game_path, "rb") as f:
            game = f.read()
    gfx = StageGraphics(disc, stage)
    vram = build_vram(gfx, ovl, 1)
    pal = palettes(gfx, game)
    banks = ovl.u32(OVERLAY_BASE + HEADER_SPRITE_BANKS)
    bank = ovl.u32(banks + 4) if ovl.ok(banks + 4, 4) else 0
    print(f"  sprite banks at {banks:08x}; set 1 at {bank:08x}")
    if not ovl.ok(bank, 4):
        sys.exit(f"{stage}: animation set 1 not found")
    pointers = []
    for i in range(MAX_FRAMES):
        if not ovl.ok(bank + 4 * i, 4):
            break
        p = ovl.u32(bank + 4 * i)
        if p and not ovl.ok(p, 2):
            break  # past the end of the frame list
        pointers.append(p)
    os.makedirs(out_dir, exist_ok=True)
    for override, shift in VARIANTS.get(stage, [(0, 0)]):
        seen = set()
        frames = [frame_parts(ovl, vram, pal, p, override, shift, seen) if p else [] for p in pointers]
        name = f"{stage}_ovl1" + (f"_p{override:02x}" if override else "") + (f"_t{shift}" if shift else "")
        path = os.path.join(out_dir, name + ".sprites")
        write(path, frames)
        parts = sum(len(f) for f in frames)
        clear = sum(sum(1 for c in px if c == 0) for f in frames for _, _, _, _, px in f)
        total = sum(len(px) for f in frames for _, _, _, _, px in f)
        areas = ", ".join(f"{a:#x}/{c:#x}" for a, c in sorted(seen))
        print(f"{name}: {len(frames)} frames, {parts} parts, {clear}/{total} pixels see-through -> {path}")
        print(f"    texture areas/palettes used: {areas}")


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    disc, out_dir = os.path.expanduser(sys.argv[1]), os.path.expanduser(sys.argv[2])
    for stage in sys.argv[3:] or ["no3"]:
        convert(disc, out_dir, stage)


if __name__ == "__main__":
    main()
