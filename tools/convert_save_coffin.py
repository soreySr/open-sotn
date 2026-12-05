#!/usr/bin/env python3
"""Read the save rooms' coffin from your disc.

    tools/convert_save_coffin.py <disc files dir> <out dir>
    tools/convert_save_coffin.py ~/Documents/Requiem-assets/disc/us \\
                                 ~/Documents/Requiem-assets/content/objects

The original builds the save point in DRA.BIN (decomp src/dra/62DEC.c) from
small 3D models: a floating gem of 12 corners and 20 triangles (tables
0x800A3210 and the corners at 0x800A31B0), the coffin of 14 corners and 24
triangles (0x800A33A0, corners at 0x800A3330), the coffin's 18 glowing edges
(0x800A34C0), the gem-to-coffin morph (0x800A3598 and 0x800A35D0: 14 corners
each) and the lid's texture coordinates (0x800A3728: 6 bytes a triangle,
used with 0x80 added). The triangles are textured from page 0x1B (video
memory x 0x2C0, y 256, which F_GAME.BIN fills) with palette 0x1F1.

Output: save_coffin.txt, text: "gem", "coffin" corner lists (x y z), the
"gem_tris", "coffin_tris", "edges", "morph" index lists, "uv" (24 x 6),
"palette" (16 colours) and "texture 128 128" followed by 128 rows of 128 hex
digits (colour indices of page 0x1B, u 128-255, v 128-255). Keep the output
outside the repository: it comes from your copy of the game.
"""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from convert_player import DRA_BASE, Image, build_vram, texel4  # noqa: E402

GEM, COFFIN = 0x800A31B0, 0x800A3330
GEM_TRIS, COFFIN_TRIS, EDGES = 0x800A3210, 0x800A33A0, 0x800A34C0
MORPH_FROM, MORPH_TO, UV = 0x800A3598, 0x800A35D0, 0x800A3728
GAME_PALETTE_BASE = 0x40000


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    disc, out_dir = os.path.expanduser(sys.argv[1]), os.path.expanduser(sys.argv[2])
    with open(os.path.join(disc, "DRA.BIN"), "rb") as f:
        dra = Image(f.read(), DRA_BASE)
    with open(os.path.join(disc, "BIN", "F_GAME.BIN"), "rb") as f:
        game = f.read()

    def corners(base, n):
        return [struct.unpack_from("<3h", dra.data, base + 8 * i - dra.base) for i in range(n)]

    def rows(table, n, base, count):
        out = []
        for r in range(n):
            idx = []
            for k in range(3):
                p = dra.u32(table + 12 * r + 4 * k)
                i = (p - base) // 8
                if not 0 <= i < count or (p - base) % 8:
                    sys.exit(f"unexpected corner pointer {p:#x} in table {table:#x}")
                idx.append(i)
            out.append(idx)
        return out

    def pointers(table, n, base, count):
        out = []
        for k in range(n):
            p = dra.u32(table + 4 * k)
            out.append((p - base) // 8)
        return out

    gem, coffin = corners(GEM, 12), corners(COFFIN, 14)
    lines = ["# The save coffin (tools/convert_save_coffin.py)"]
    lines.append("gem " + " ".join("%d %d %d" % c for c in gem))
    lines.append("coffin " + " ".join("%d %d %d" % c for c in coffin))
    lines.append("gem_tris " + " ".join("%d %d %d" % tuple(r) for r in rows(GEM_TRIS, 24, GEM, 12)))
    lines.append("coffin_tris " + " ".join("%d %d %d" % tuple(r) for r in rows(COFFIN_TRIS, 24, COFFIN, 14)))
    lines.append("edges " + " ".join("%d %d %d" % tuple(r) for r in rows(EDGES, 18, COFFIN, 14)))
    lines.append("morph_from " + " ".join(str(i) for i in pointers(MORPH_FROM, 14, GEM, 12)))
    lines.append("morph_to " + " ".join(str(i) for i in pointers(MORPH_TO, 14, COFFIN, 14)))
    uv = dra.data[UV - dra.base:UV - dra.base + 144]
    lines.append("uv " + " ".join(str(b + 0x80) for b in uv))
    pal = struct.unpack_from("<16H", game, GAME_PALETTE_BASE + (0x1F1 - 0x100) * 32)
    lines.append("palette " + " ".join("%04x" % c for c in pal))
    vram = build_vram(dra, game)
    lines.append("texture 128 128")
    for v in range(128, 256):
        lines.append("".join("%x" % texel4(vram, 0x1B, u, v) for u in range(128, 256)))
    os.makedirs(out_dir, exist_ok=True)
    path = os.path.join(out_dir, "save_coffin.txt")
    with open(path, "w") as f:
        f.write("\n".join(lines) + "\n")
    print(f"save coffin -> {path}")


if __name__ == "__main__":
    main()
