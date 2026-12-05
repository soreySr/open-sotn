#!/usr/bin/env python3
"""Read Alucard's animation data and frame pictures from your disc's files.
// All player character sprites and animations are allowed to be imported for the
//test purpose of this project
Writes the original's animation timing, hitboxes and each frame's box size
to a text file the engine loads, so every animation plays and times out
exactly like the game. Beside it (same name, .sprites) it writes each
frame's picture, decoded from the sprite sheet with Alucard's palette, so
the engine draws the real frames; without that file it draws a stand-in.

The bat and the wolf have frame sets of their own. The bat's frames are
drawn like Alucard's, from a second sprite sheet in ARC_F.BIN. The wolf is
built from several pieces, each made of a few rectangles cut from the
fixed graphics F_GAME.BIN puts in video memory; those are written as
"wolfpart" boxes, one picture per rectangle.

    tools/convert_player.py <disc files dir> <output file>
    tools/convert_player.py ~/Documents/Requiem-assets/disc/us \\
                            ~/Documents/Requiem-assets/content/player/alucard.anim

<disc files dir> holds DRA.BIN, BIN/ARC_F.BIN and BIN/F_GAME.BIN. Keep the
output outside the repository: it comes from your copy of the game.
"""
import os
import struct
import sys

DRA_BASE = 0x800A0000
ARC_BASE = 0x8013C000          # where the game loads ARC_F.BIN
ANIMS = 0x800B01B8             # animation list, by animation number
SHARED = 0x800B0594            # shared pose runs some animations splice in
HITBOXES = 0x800B0130          # 4 signed bytes each: x, y, w, h
FRAMES = 0x800CF324            # per frame: sprite number, pivot x, pivot y
SPLICE, LOOP, END, CHAIN = 0xFFFD, 0x0000, 0xFFFF, 0xFFFE
# F_GAME.BIN is 256 KB of pixels followed by palettes 0x100-0x1FF; Alucard
# draws with palette 0x100 (PAL_ALUCARD), the first of them.
PLAYER_PALETTES = 0x40000
BAT_FRAMES = 0x800CFE48        # the bat's frame list (animation set 13)
BAT_FRAME_COUNT = 18
WOLF_FRAMES = 0x800D5868       # the wolf's frame list (animation set 15)
WOLF_FRAME_COUNT = 92
WOLF_TEXTURE_BASE = 0x7E       # texture area the wolf's pieces are cut from
GAME_PALETTES = 0x800DB1F4     # palettes 0x100-0x10D as the game loads them
WOLF_PALETTE = 0x104
GAME_BLOCK_X = 0x800AC958      # where each 8 KB block of F_GAME.BIN goes in VRAM


class Image:
    def __init__(self, data, base):
        self.data, self.base = data, base

    def ok(self, addr, size=1):
        return self.base <= addr and addr + size <= self.base + len(self.data)

    def u16(self, a): return struct.unpack_from("<H", self.data, a - self.base)[0]
    def s16(self, a): return struct.unpack_from("<h", self.data, a - self.base)[0]
    def u32(self, a): return struct.unpack_from("<I", self.data, a - self.base)[0]
    def s8(self, a): return struct.unpack_from("<b", self.data, a - self.base)[0]
    def u8(self, a): return self.data[a - self.base]


def read_anim(dra, addr):
    """The animation's poses with shared runs spliced in, up to its end marker."""
    out = []
    for _ in range(512):
        duration, pose = dra.u16(addr), dra.u16(addr + 2)
        if duration == SPLICE:
            run = dra.u32(SHARED + 4 * (pose & 0xFF))
            while dra.ok(run, 4) and dra.u16(run) != END:
                out.append((dra.u16(run), dra.u16(run + 2)))
                run += 4
            addr += 4
            continue
        out.append((duration, pose))
        if duration in (LOOP, END, CHAIN):
            break
        addr += 4
    return out


def sprite_argb(arc, sp, palette):
    """A sprite's pixels as ARGB, row by row. After the 4-byte header (width,
    height, offset x, y) come width x height 4-bit palette indices, left
    pixel in the low half of each byte. Colour 0x0000 is transparent."""
    w, h = arc.u8(sp), arc.u8(sp + 1)
    if not arc.ok(sp + 4, (w * h + 1) // 2):
        return None
    out = []
    for i in range(w * h):
        byte = arc.u8(sp + 4 + i // 2)
        c = palette[(byte >> 4) if i & 1 else (byte & 15)]
        if c == 0:
            out.append(0)
            continue
        r, g, b = c & 31, (c >> 5) & 31, (c >> 10) & 31
        out.append(0xFF000000 | ((r * 255 // 31) << 16) | ((g * 255 // 31) << 8) | (b * 255 // 31))
    return out


def argb(c):
    if c == 0:
        return 0
    r, g, b = c & 31, (c >> 5) & 31, (c >> 10) & 31
    return 0xFF000000 | ((r * 255 // 31) << 16) | ((g * 255 // 31) << 8) | (b * 255 // 31)


def build_vram(dra, game):
    """Video memory (1024 x 512 halfwords) holding F_GAME.BIN's pixels where
    the game puts them: 32 blocks of 32 x 128 halfwords, the x of each from a
    table in DRA.BIN, alternating between rows 256 and 384 in pairs."""
    vram = [0] * (1024 * 512)
    for i in range(32):
        x = dra.u16(GAME_BLOCK_X + 2 * i)
        y = 256 + ((i << 6) & 0x80)
        rows = 128
        if i == 26:   # this block's first row holds a palette instead
            y, rows = 0x181, 0x7F
        src = i * 0x2000
        for r in range(rows):
            row = struct.unpack_from("<32H", game, src + r * 64)
            base = (y + r) * 1024 + x
            vram[base:base + 32] = row
    return vram


def texel4(vram, page, u, v):
    """A 4-bit texel from a texture page (64 halfwords wide, 256 rows)."""
    x = (page & 15) * 64 + (u >> 2)
    y = ((page >> 4) & 1) * 256 + v
    if not (0 <= x < 1024 and 0 <= y < 512):
        return 0
    return (vram[y * 1024 + x] >> ((u & 3) * 4)) & 15


def wolf_parts(dra, vram, palettes, ptr):
    """One wolf frame's rectangles as (x, y, w, h, raised, pixels), each as
    drawn facing right: flips and the one-pixel trims baked in."""
    out = []
    count = dra.u16(ptr)
    for k in range(count):
        flags, px, py, w, h, clut, area, left, top, right, bottom = struct.unpack_from(
            "<11h", dra.data, ptr + 2 + 22 * k - dra.base)
        area += WOLF_TEXTURE_BASE
        page, quarter = area >> 2, area & 3
        du, dv = (128 if quarter & 1 else 0), (128 if quarter & 2 else 0)
        # Trimmed edges: 4 right, 8 bottom, 0x10 left, 0x20 top.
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
        pal = palettes[(WOLF_PALETTE - 0x100) + clut]
        px_out = []
        for yy in range(h):
            for xx in range(w):
                u = (right - 1 - xx) if flags & 2 else (left + xx)
                v = (bottom - 1 - yy) if flags & 1 else (top + yy)
                px_out.append(argb(pal[texel4(vram, page, (u + du) & 0xFF, (v + dv) & 0xFF)]))
        out.append((px, py, w, h, 1 if flags & 0x100 else 0, px_out))
    return out


def write_sprites(path, pictures, bat_pictures=(), wolf_pictures=()):
    """RQSP, frame count, then per frame: u16 width, u16 height, ARGB pixels
    (width 0: no picture). Then optional sections, each a 4-letter tag and a
    count followed by pictures the same way: "BAT " by bat frame, "WOLF" one
    per wolfpart line, in order."""
    def pics(f, items):
        f.write(struct.pack("<I", len(items)))
        for pic in items:
            if pic is None:
                f.write(struct.pack("<HH", 0, 0))
                continue
            w, h, px = pic
            f.write(struct.pack("<HH", w, h))
            f.write(struct.pack("<%dI" % len(px), *px))
    with open(path, "wb") as f:
        f.write(b"RQSP")
        pics(f, pictures)
        if bat_pictures:
            f.write(b"BAT ")
            pics(f, bat_pictures)
        if wolf_pictures:
            f.write(b"WOLF")
            pics(f, wolf_pictures)


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    disc, out_path = os.path.expanduser(sys.argv[1]), os.path.expanduser(sys.argv[2])
    with open(os.path.join(disc, "DRA.BIN"), "rb") as f:
        dra = Image(f.read(), DRA_BASE)
    with open(os.path.join(disc, "BIN", "ARC_F.BIN"), "rb") as f:
        arc = Image(f.read(), ARC_BASE)
    with open(os.path.join(disc, "BIN", "F_GAME.BIN"), "rb") as f:
        game = f.read()
    palette = struct.unpack_from("<16H", game, PLAYER_PALETTES)
    palettes = [struct.unpack_from("<16H", dra.data, GAME_PALETTES - DRA_BASE + 32 * k) for k in range(14)]

    anims = []
    for i in range(256):
        p = dra.u32(ANIMS + 4 * i)
        anims.append(read_anim(dra, p) if dra.ok(p, 4) else [])

    used_hitboxes = max(((pose >> 9) & 0x7F for a in anims for d, pose in a if d not in (LOOP, END, CHAIN)), default=0)
    hitboxes = [tuple(dra.s8(HITBOXES + 4 * i + k) for k in range(4)) for i in range(used_hitboxes + 1)]

    used_frames = max((pose & 0x1FF for a in anims for d, pose in a if d not in (LOOP, END, CHAIN)), default=0)
    sprite_table = ARC_BASE + 32  # the sprite pointer table follows an 8-word header
    frames, pictures = [], []
    for i in range(used_frames + 1):
        p = dra.u32(FRAMES + 4 * i)
        pictures.append(None)
        if not dra.ok(p, 6):
            frames.append(None)
            continue
        sprite = dra.u16(p) & 0x7FFF
        pivot_x, pivot_y = dra.s16(p + 2), dra.s16(p + 4)
        sp = arc.u32(sprite_table + 4 * sprite) if arc.ok(sprite_table + 4 * sprite, 4) else 0
        if not arc.ok(sp, 4):
            frames.append(None)
            continue
        w, h, ox, oy = arc.u8(sp), arc.u8(sp + 1), arc.u8(sp + 2), arc.u8(sp + 3)
        frames.append((pivot_x + ox, pivot_y + oy, w, h))
        px = sprite_argb(arc, sp, palette)
        if px is not None and any(px):
            pictures[i] = (w, h, px)

    # The bat: same layout as Alucard's frames, from the second sprite sheet
    # (its address is the second word of ARC_F.BIN's header).
    bat_sheet = arc.u32(ARC_BASE + 4)
    bat_frames, bat_pictures = [], []
    for i in range(BAT_FRAME_COUNT):
        p = dra.u32(BAT_FRAMES + 4 * i)
        bat_pictures.append(None)
        bat_frames.append(None)
        if not dra.ok(p, 6) or not dra.u16(p) & 0x8000:
            continue
        sprite = dra.u16(p) & 0x7FFF
        sp = arc.u32(bat_sheet + 4 * sprite) if arc.ok(bat_sheet + 4 * sprite, 4) else 0
        if not arc.ok(sp, 4):
            continue
        w, h, ox, oy = arc.u8(sp), arc.u8(sp + 1), arc.u8(sp + 2), arc.u8(sp + 3)
        bat_frames[i] = (dra.s16(p + 2) + ox, dra.s16(p + 4) + oy, w, h)
        px = sprite_argb(arc, sp, palette)
        if px is not None and any(px):
            bat_pictures[i] = (w, h, px)

    # The wolf: rectangles cut from video memory.
    vram = build_vram(dra, game)
    wolf = []
    for i in range(WOLF_FRAME_COUNT):
        p = dra.u32(WOLF_FRAMES + 4 * i)
        wolf.append(wolf_parts(dra, vram, palettes, p) if dra.ok(p, 2) else [])

    os.makedirs(os.path.dirname(out_path) or ".", exist_ok=True)
    with open(out_path, "w") as f:
        f.write("# Alucard's animation data, read from your disc (numbers only).\n")
        f.write("# anim N duration:pose ... (hex)   hitbox N x y w h   frame N x y w h\n")
        f.write("# batframe N x y w h   wolfpart N x y w h raised (several per wolf frame)\n")
        for i, a in enumerate(anims):
            if a:
                f.write("anim %x %s\n" % (i, " ".join("%x:%x" % e for e in a)))
        for i, b in enumerate(hitboxes):
            f.write("hitbox %d %d %d %d %d\n" % ((i,) + b))
        for i, fr in enumerate(frames):
            if fr:
                f.write("frame %d %d %d %d %d\n" % ((i,) + fr))
        for i, fr in enumerate(bat_frames):
            if fr:
                f.write("batframe %d %d %d %d %d\n" % ((i,) + fr))
        for i, parts in enumerate(wolf):
            for x, y, w, h, raised, _ in parts:
                f.write("wolfpart %d %d %d %d %d %d\n" % (i, x, y, w, h, raised))
    sprites_path = os.path.splitext(out_path)[0] + ".sprites"
    wolf_pictures = [(w, h, px) for parts in wolf for _, _, w, h, _, px in parts]
    write_sprites(sprites_path, pictures, bat_pictures, wolf_pictures)
    print(f"{sum(1 for a in anims if a)} animations, {len(hitboxes)} hitboxes, "
          f"{sum(1 for x in frames if x)} frames -> {out_path}")
    print(f"{sum(1 for x in pictures if x)} frame pictures, {sum(1 for x in bat_pictures if x)} bat, "
          f"{len(wolf_pictures)} wolf pieces -> {sprites_path}")


if __name__ == "__main__":
    main()
