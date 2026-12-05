#!/usr/bin/env python3
"""Read the weapons' own pictures (the sword's blade and its swing) from your
disc, with their palettes, for the engine to draw over Alucard's swing.

    tools/convert_weapon_sprites.py <disc files dir> <out dir>
    tools/convert_weapon_sprites.py ~/Documents/Requiem-assets/disc/us \\
                                    ~/Documents/Requiem-assets/content/sprites

Keep the output outside the repository: it comes from your copy of the game.

How the original does it (decomp: src/weapon/w_0NN.c, shared.h; dra/cd.c,
47BB8.c): each weapon file is a 0x7000-byte block of BIN/WEAPON0.BIN. Its
first 0x4000 bytes are pictures, loaded into video memory at x 0x240,
y 0x100 (the left hand's copy at y 0x180), 256 x 128 4-bit texels; the rest
is the program, loaded at 0x8017A000, beginning with a table of function
pointers. The attack entity uses the file's own animation set (the frame
lists name its frames in the low 9 bits of each pose) with unk5A 0x64 (0x66
for some files), palette 0x110 (+0x18 for some) plus the attack record's
palette, and the weapon's palette set, which LoadWeaponPalette (the table's
eighth pointer) copies from g_WeaponCluts[the item's palette byte]: 24
palettes from there to 0x110.

This script finds g_WeaponCluts by reading LoadWeaponPalette's machine code
(the address it loads from), and the animation set by its shape (a list of
frame pointers starting with an empty frame 0, each frame a count and 22-byte
rectangles).

Writes into <out dir>:
    weapon<NN>.isprites   weapon file NN's frames (RQIX, see convert_sprite_sets.py):
                          the rectangles drawn just behind Alucard
    weapon<NN>_front.isprites  those drawn in front of him (part flag 0x100)
    weapons.palettes      every item's weapon palettes (RQPL), numbered
                          0x2000 + file * 0x100 + set * 0x20 + n
    weapon_sprites.txt    per file: "wset FILE UNK5A BLEND PALETTE_OFFSET"
"""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from convert_player import Image  # noqa: E402
from convert_sprite_sets import read_frame, write_set  # noqa: E402
from convert_weapons import equipment  # noqa: E402

BLOCK = 0x7000
CHR_SIZE = 0x4000
PRG_BASE = 0x8017A000
PRG_END = PRG_BASE + BLOCK - CHR_SIZE
PALETTE_BASE = 0x2000

# How each weapon file's attack entity draws (decomp: each w_0NN.c's
# EntityWeaponAttack): blend mode, unk5A and its palette's offset from 0x110.
BLEND = {0x30: [0, 1, 3, 4, 5, 6, 7, 18, 19, 20, 36, 40, 41, 42, 43, 47, 48, 49, 50, 51, 53, 54, 55, 56, 57],
         0x10: [11, 15, 16, 34, 35], 0x70: [30]}
UNK5A = {0x66: [8, 9, 10, 11, 23, 24, 25, 26, 27, 28, 29, 45, 52, 58], 0x65: [47]}
PAL_OFFSET = {0x18: [8, 9, 10, 11, 23, 24, 25, 26, 27, 28, 29, 52, 58], 0xC: [14], 0xA: [16]}


def lookup(table, n, default):
    for value, files in table.items():
        if n in files:
            return value
    return default


def cluts_address(prg):
    """g_WeaponCluts, from LoadWeaponPalette's code: the first table in the
    program it indexes (a load through lui's register plus the index)."""
    fn = prg.u32(PRG_BASE + 0x1C)
    if not prg.ok(fn, 4):
        return None
    hi, indexed = {}, set()
    for k in range(80):
        w = prg.u32(fn + 4 * k)
        op, rs, rt = w >> 26, (w >> 21) & 31, (w >> 16) & 31
        simm = struct.unpack("<h", struct.pack("<H", w & 0xFFFF))[0]
        if op == 0x0F:  # lui
            hi[rt] = (w & 0xFFFF) << 16
        elif op == 0 and (w & 0x3F) == 0x21:  # addu rd, rs, rt
            rd = (w >> 11) & 31
            base = hi.get(rs, hi.get(rt))
            if base is not None:
                hi[rd] = base
                indexed.add(rd)
            else:
                hi.pop(rd, None)
        elif op in (0x23, 0x09, 0x25, 0x21) and rs in hi:  # lw, addiu, lhu, lh
            a = (hi[rs] + simm) & 0xFFFFFFFF
            if op == 0x23 and rs in indexed and PRG_BASE <= a < PRG_END:
                return a
            if op == 0x09:
                hi[rt] = (hi[rs] + simm) & 0xFFFF0000
        elif op == 0 and (w & 0x3F) == 0x08:  # jr
            break
    return None


def frame_ok(prg, p):
    if not prg.ok(p, 2) or p & 1:
        return False
    n = prg.u16(p)
    if not 1 <= n <= 32 or not prg.ok(p + 2, 22 * n):
        return False
    for k in range(n):
        flags, px, py, w, h, clut, area, left, top, right, bottom = struct.unpack_from(
            "<11h", prg.data, p + 2 + 22 * k - prg.base)
        if not (0 <= flags < 0x400 and 0 < w <= 256 and 0 < h <= 256 and 0 <= clut < 0x40 and 0 <= area < 16):
            return False
        if not (0 <= left < right <= 256 and 0 <= top < bottom <= 256):
            return False
        if abs((right - left) - w) > 1 or abs((bottom - top) - h) > 1:
            return False
    return True


def find_animset(prg, needed):
    """The frame list: starts with a null frame 0, then frame pointers; every
    frame the poses use must be there."""
    best = None
    for a in range(PRG_BASE, PRG_END - 8, 4):
        if prg.u32(a) != 0:
            continue
        n = 1
        while prg.ok(a + 4 * n, 4) and n < 512:
            p = prg.u32(a + 4 * n)
            if p == 0 or frame_ok(prg, p):
                n += 1
            else:
                break
        if n <= max(needed, default=0):
            continue
        if all(prg.u32(a + 4 * f) for f in needed if f):
            return a, n
        if best is None:
            best = (a, n)
    return best


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    disc, out = (os.path.expanduser(a) for a in sys.argv[1:])
    dra = open(os.path.join(disc, "DRA.BIN"), "rb").read()
    wep = open(os.path.join(disc, "BIN", "WEAPON0.BIN"), "rb").read()
    # Which frames each file's poses use, from the weapon data already
    # converted next to the player (tools/convert_weapons.py).
    items = equipment(dra)
    sets = {}
    for it in items:
        if it["weapon"] >= 0:
            sets.setdefault(it["weapon"], set()).add(it["palette"])
    weapons_txt = os.path.join(os.path.dirname(out.rstrip("/")), "player", "weapons.txt")
    needed = {}
    if os.path.exists(weapons_txt):
        for line in open(weapons_txt):
            w = line.split()
            if w and w[0] == "wframes":
                needed.setdefault(int(w[1]) // 8, set()).update(int(x) for x in w[3:])
    os.makedirs(out, exist_ok=True)
    palettes, info, done = [], [], []
    for n in sorted(sets):
        block = wep[n * BLOCK:(n + 1) * BLOCK]
        if len(block) < BLOCK:
            continue
        prg = Image(block[CHR_SIZE:], PRG_BASE)
        # Video memory with the file's pictures where both hands' copies go.
        vram = [0] * (1024 * 512)
        for y0 in (0x100, 0x180):
            for r in range(128):
                row = struct.unpack_from("<64H", block, r * 128)
                base = (y0 + r) * 1024 + 0x240
                vram[base:base + 64] = row
        unk5a = lookup(UNK5A, n, 0x64)
        found = find_animset(prg, needed.get(n, set()))
        if not found:
            print(f"weapon file {n}: no animation set found")
            continue
        a, count = found
        # Rectangles flagged 0x100 draw 4 priority steps up (RenderEntities):
        # in front of Alucard, the rest just behind him. They go in two sets.
        frames, front = [[]], [[]]
        for f in range(1, count):
            p = prg.u32(a + 4 * f)
            back_parts, front_parts = [], []
            if p:
                for k in range(prg.u16(p)):
                    # One rectangle at a time, so each keeps its own flags.
                    one = bytearray(struct.pack("<H", 1)) + prg.data[p + 2 + 22 * k - PRG_BASE:p + 24 + 22 * k - PRG_BASE]
                    part = read_frame(Image(bytes(one), 0), 0, vram, unk5a)
                    flags = prg.u16(p + 2 + 22 * k)
                    (front_parts if flags & 0x100 else back_parts).extend(part)
            frames.append(back_parts)
            front.append(front_parts)
        write_set(os.path.join(out, f"weapon{n:02d}.isprites"), frames)
        write_set(os.path.join(out, f"weapon{n:02d}_front.isprites"), front)
        cl = cluts_address(prg)
        for c in sorted(sets[n]):
            src = prg.u32(cl + 4 * c) if cl and prg.ok(cl + 4 * c, 4) else 0
            if not (PRG_BASE <= src < PRG_END):
                continue
            for k in range(24):
                if not prg.ok(src + 32 * k, 32):
                    break
                cols = struct.unpack_from("<16H", prg.data, src + 32 * k - PRG_BASE)
                palettes.append((PALETTE_BASE + n * 0x100 + c * 0x20 + k, cols))
        info.append("wset %d %d %d %d" % (n, unk5a, lookup(BLEND, n, 0), lookup(PAL_OFFSET, n, 0)))
        used = needed.get(n, set())
        missing = [f for f in used if f and (f >= len(frames) or not frames[f])]
        done.append(n)
        print(f"weapon file {n}: {len(frames) - 1} frames at {a:#x}, palettes at {cl or 0:#x} "
              f"(sets {sorted(sets[n])}), {len(missing)} of the poses' {len(used)} frames missing")
    with open(os.path.join(out, "weapons.palettes"), "wb") as f:
        f.write(b"RQPL" + struct.pack("<I", len(palettes)))
        for num, cols in palettes:
            f.write(struct.pack("<H16H", num, *cols))
    with open(os.path.join(out, "weapon_sprites.txt"), "w") as f:
        f.write("# wset FILE UNK5A BLEND PALETTE_OFFSET  (palettes: 0x2000 + file * 0x100 + set * 0x20 + n)\n")
        f.write("\n".join(info) + "\n")
    print(f"{len(done)} weapon files, {len(palettes)} palettes -> {out}")


if __name__ == "__main__":
    main()
