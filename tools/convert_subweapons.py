#!/usr/bin/env python3
"""Read the sub-weapons' table and pictures from your disc (DRA.BIN and
BIN/F_GAME.BIN): what each costs and does, and the pictures the dagger,
the holy water's flames and the stopwatch cut from video memory.

    tools/convert_subweapons.py <disc files dir> <out dir>
    tools/convert_subweapons.py ~/Documents/Requiem-assets/disc/us \\
                                ~/Documents/Requiem-assets/content/sprites

Writes into <out dir> (keep it outside the repository: it comes from your
copy of the game):

    subweapons.txt       one line per entry of the table (g_SubwpnDefs,
                         DRA.BIN 0x4A00, 0x14 bytes each; entry 0 is "none",
                         1-9 the dagger, axe, holy water, cross, bible,
                         stopwatch, rebound stone, vibhuti, agunea, 10-12
                         their crash versions):
                         sub N ATTACK HEARTS ELEMENT CHAIN INVINCIBLE STUN ANIM BLUEPRINT HITEFFECT CRASH
    subweapons.isprites  frame 1 the dagger (24x8, facing right, palette
                         0x1AB), 2-9 the holy water's flame (8 cells, 16
                         wide and 28 tall, palette 0x1B2), 10 the stopwatch
                         (16x24, palette 0x17F), 11-20 its digits 0-9 (6x9,
                         palette 0x186)

Where the pictures are (decomp: src/dra/84B88.c, 8A0A4.c, US):
- the dagger: texture page 0x1C, u 0x18-0x20, v 0-0x18, laid on its 24x8
  quad turned a quarter (u across, v along, v reversed).
- the flame: page 0x1A; a cell's strip runs from u texX + 0x80 down 28
  texels (the flame's height, top first) and v texY + 0x80 on 16 (its
  width), for (texX, texY) in D_800B0688.
- the stopwatch: page 0x1E, u 0x98-0xA8, v 0xC0-0xD8; its digits page 0x1A,
  6x9 at v 0x40, 8 apart (digit n at u 8n: CHECK).
Same formats as convert_sprite_sets.py.
"""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from convert_player import DRA_BASE, Image, build_vram, texel4  # noqa: E402
from convert_items import write_set  # noqa: E402

TABLE = 0x4A00
ENTRIES = 13
SPELL_TABLE = 0x8410   # 0x800A8410 in DRA.BIN
SPELLS = 32
FLAME_CELLS = [(28, 0), (28, 16), (28, 32), (28, 48), (60, 0), (60, 16), (60, 32), (60, 48)]


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    disc, out_dir = (os.path.expanduser(a) for a in sys.argv[1:])
    os.makedirs(out_dir, exist_ok=True)
    dra_bytes = open(os.path.join(disc, "DRA.BIN"), "rb").read()
    game = open(os.path.join(disc, "BIN", "F_GAME.BIN"), "rb").read()

    lines = ["# sub N ATTACK HEARTS ELEMENT CHAIN INVINCIBLE STUN ANIM BLUEPRINT HITEFFECT CRASH (g_SubwpnDefs)"]
    for n in range(ENTRIES):
        a, hc, el, chain, inv, stun, anim, bp, _hs, he, crash, _u, _room = struct.unpack_from(
            "<hhHBBHBBHHBBH", dra_bytes, TABLE + n * 0x14)
        lines.append(f"sub {n} {a} {hc} {el:#x} {chain} {inv} {stun} {anim} {bp} {he} {crash}")
    # The spells' table (g_SpellDefs, DRA 0x800A8410, 0x1C an entry: name,
    # combo and description pointers, then MP, invincibility, stun, hitbox
    # state, hit effect, room index, element, attack). The bat's fireball
    # is spell 9; CastSpell checks and spends its MP.
    lines.append("# spell N ATTACK MP ELEMENT INVINCIBLE STUN HITBOXSTATE HITEFFECT (g_SpellDefs)")
    for n in range(SPELLS):
        mp, inv, stun, hs, he, _room, el, atk = struct.unpack_from("<BBHHHHHh", dra_bytes, SPELL_TABLE + n * 0x1C + 12)
        lines.append(f"spell {n} {atk} {mp} {el:#x} {inv} {stun} {hs} {he}")
    with open(os.path.join(out_dir, "subweapons.txt"), "w") as f:
        f.write("\n".join(lines) + "\n")

    vram = build_vram(Image(dra_bytes, DRA_BASE), game)
    frames = [[]]
    # The dagger, as drawn facing right: x along v (reversed), y along u.
    idx = bytes(texel4(vram, 0x1C, 0x18 + y, 0x17 - x) for y in range(8) for x in range(24))
    frames.append([(-12, -4, 24, 8, 0x1AB, idx)])
    for tx, ty in FLAME_CELLS:
        base_u, base_v = tx + 0x80, ty + 0x80
        idx = bytes(texel4(vram, 0x1A, base_u - 1 - y, base_v + x) for y in range(28) for x in range(16))
        frames.append([(-8, -28, 16, 28, 0x1B2, idx)])
    idx = bytes(texel4(vram, 0x1E, 0x98 + x, 0xC0 + y) for y in range(24) for x in range(16))
    frames.append([(-8, -12, 16, 24, 0x17F, idx)])
    for d in range(10):
        idx = bytes(texel4(vram, 0x1A, d * 8 + x, 0x40 + y) for y in range(9) for x in range(6))
        frames.append([(0, 0, 6, 9, 0x186, idx)])
    write_set(os.path.join(out_dir, "subweapons.isprites"), frames)
    lit = [sum(1 for b in fr[0][5] if b) for fr in frames[1:]]
    print(f"subweapons.txt: {ENTRIES} entries; subweapons.isprites: dagger {lit[0]} px, flames {lit[1:9]}, "
          f"stopwatch {lit[9]}, digits {lit[10:]} (non-zero pixels)")


if __name__ == "__main__":
    main()
