#!/usr/bin/env python3
"""Read the castle map's blueprint and the map screen's colours from your disc.

    tools/convert_map.py <disc files dir> <out dir>
    tools/convert_map.py ~/Documents/Requiem-assets/disc/us \\
                         ~/Documents/Requiem-assets/content/map

F_MAP.BIN (in the disc's root) is the whole castle's map as one 256 x 256
picture of 4-bit colour indices, 4 px a map square (each square's 5 x 5
area shares its edges with its neighbours). The game never shows it as it
is: as squares are explored it copies each square's area, recoloured, into
the map picture it keeps in video memory (core/include/requiem/castle_map.h).
That picture is drawn with palette 0x1C0, and the cursor marking Alucard is
a 32 x 32 soft disc on texture page 0x1A (u 0-31, v 0-31) with palette
0x170; all three come from F_GAME.BIN.

Writes <out dir>/castle.rqmap (little-endian): "RQMP", u32 version 1, the
32768 blueprint bytes as on the disc (two pixels a byte, low nibble first),
16 u16 colours of the map's palette, 1024 cursor indices (one a byte), 16
u16 colours of the cursor's palette.

Keep the output outside the repository: it comes from your copy of the game.
"""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from convert_player import DRA_BASE, Image, build_vram, texel4  # noqa: E402

GAME_PALETTE_BASE = 0x40000
MAP_PALETTE, CURSOR_PALETTE, CURSOR_PAGE = 0x1C0, 0x170, 0x1A


def palette(game, n):
    return struct.unpack_from("<16H", game, GAME_PALETTE_BASE + (n - 0x100) * 32)


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    disc, out_dir = os.path.expanduser(sys.argv[1]), os.path.expanduser(sys.argv[2])
    with open(os.path.join(disc, "F_MAP.BIN"), "rb") as f:
        blueprint = f.read()
    if len(blueprint) != 0x8000:
        sys.exit(f"F_MAP.BIN is {len(blueprint)} bytes, not 32768: is this the US release?")
    with open(os.path.join(disc, "DRA.BIN"), "rb") as f:
        dra = Image(f.read(), DRA_BASE)
    with open(os.path.join(disc, "BIN", "F_GAME.BIN"), "rb") as f:
        game = f.read()
    vram = build_vram(dra, game)
    cursor = bytes(texel4(vram, CURSOR_PAGE, u, v) for v in range(32) for u in range(32))
    os.makedirs(out_dir, exist_ok=True)
    path = os.path.join(out_dir, "castle.rqmap")
    with open(path, "wb") as f:
        f.write(b"RQMP" + struct.pack("<I", 1))
        f.write(blueprint)
        f.write(struct.pack("<16H", *palette(game, MAP_PALETTE)))
        f.write(cursor)
        f.write(struct.pack("<16H", *palette(game, CURSOR_PALETTE)))
    print(f"castle map: blueprint, palette {MAP_PALETTE:#x}, cursor ({sum(1 for c in cursor if c)} px) -> {path}")


if __name__ == "__main__":
    main()
