#!/usr/bin/env python3
"""Read a stage's own data tables from your disc (the stage overlay,
ST/<STAGE>/<STAGE>.BIN), numbers only, into <out dir>/<stage>.stage.json:

- "water": the stage's water areas (the original's g_WaterXTbl), 8 numbers
  each: left, width, splash aspect, surface y, bottom y, two splash
  palettes and the current's push. The alu_water_effect objects in rooms
  name which entries they watch (parameters: first entry | count << 8).
- "einit": the stage's entity set-ups (the decomp's EInit table): per entry
  animation set, first frame, unk5A, palette and enemy id. Enemies take
  their pictures and palettes from it, so the same enemy draws right in
  every stage.
- "breakables": per breakable type (the parameter's top four bits) its
  animation ([frames, picture] pairs), hitbox height, explosion kind,
  animation set (3: DRA's candles; 0x8000 | n: the stage's set n) and blend
  mode, from the stage's e_breakable data.
- "prize_drops": the items placed in rooms (PrizeDrops: persistent_item_drop
  objects name an index); under 0x80 prizes (hearts, vessels...), from 0x80
  equipment.

    tools/convert_stage_data.py <disc files dir> <out dir> [stage]
    tools/convert_stage_data.py ~/Documents/Requiem-assets/disc/us \\
                                ~/Documents/Requiem-assets/content/rooms no3

The tables are found by their contents (decomp: src/st/no3/d_water_data.c,
d_prize_drops.c): the water table by its first entry, the prize table by
its heart and life vessels.
"""
import json
import os
import struct
import sys

OVERLAY_BASE = 0x80180000


def find_water(ovl):
    i = ovl.find(struct.pack("<8h", 0, 768, 0, 440, 512, 7, 7, 0))
    if i < 0:
        return [], None
    out = []
    o = i
    while o + 16 <= len(ovl) and len(out) < 16:
        e = list(struct.unpack_from("<8h", ovl, o))
        # Entries have a surface above the bottom and splash palettes 0-7.
        if not (0 <= e[3] < e[4] <= 0x1000 and 0 <= e[5] <= 7 and 0 <= e[6] <= 7 and e[1] > 0):
            break
        out.append(e)
        o += 16
    return out, i + OVERLAY_BASE


def find_prizes(ovl):
    for k in range(0, len(ovl) - 20, 2):
        v = struct.unpack_from("<10H", ovl, k)
        if v[0] == 12 and v[1] == 23 and v[3] == 12 and v[6] == 23 and v[7] == 12 and v[8] == 23:
            return list(v), k + OVERLAY_BASE
    return [], None


def find_einit(ovl):
    """The stage's entity set-up table (the decomp's EInit entries, 12 bytes
    each: animation set, first frame, unk5A, palette, enemy id, padding). It
    starts with three entries for animation set 3 (DRA's candles and prizes)
    and enemy ids 0, 1, 2; it runs while entries look like set-ups."""
    head = b"".join(struct.pack("<6H", 3, 0, 0, 0, k, 0) for k in range(3))
    i = ovl.find(head)
    if i < 0:
        return [], None
    out = []
    o = i
    while o + 12 <= len(ovl):
        a, frame, unk5a, pal, enemy, pad = struct.unpack_from("<6H", ovl, o)
        if pad or frame >= 0x100 or unk5a >= 0x100 or pal >= 0x400 or enemy >= 0x1A0 or \
                not (a < 32 or (a & 0x8000 and (a & 0x7FFF) < 48)):
            break
        out.append([a, frame, unk5a, pal, enemy])
        o += 12
    return out, i + OVERLAY_BASE


# Where each stage's breakable data and prize table start (US; the decomp's
# splat layouts, config/splat.us.st<stage>.yaml: e_breakable .data and
# d_prize_drops). The breakable data is the animations, then a table of
# eight animation pointers, eight hitbox heights (bytes), eight explosion
# kinds (bytes), eight animation sets (u16) and eight blend modes (bytes).
BREAKABLE_DATA = {"no3": 0x80180E40, "np3": 0x80180E18, "nz0": 0x80180DE4}
# NZ0's table holds 11 items (decomp: st/nz0/d_prize_drops.c); on the US
# disc it starts 12 bytes before where the splat layout puts the segment.
PRIZE_TABLES = {"nz0": (0x801813B0, 11)}


def read_breakables(ovl, stage):
    """Per breakable type (the parameter's top four bits): its animation as
    [[frames, picture], ...], hitbox height, explosion kind, animation set
    and blend mode; empty if the stage's data isn't known."""
    start = BREAKABLE_DATA.get(stage)
    if start is None:
        return []
    o = start - OVERLAY_BASE
    # The pointer table is the first word that points at the start.
    p = o
    while p + 4 <= len(ovl) and struct.unpack_from("<I", ovl, p)[0] != start:
        p += 4
        if p - o > 0x100:
            return []
    ptrs = struct.unpack_from("<8I", ovl, p)
    heights = ovl[p + 32:p + 40]
    explosions = ovl[p + 40:p + 48]
    sets = struct.unpack_from("<8H", ovl, p + 48)
    blends = ovl[p + 64:p + 72]
    out = []
    for k in range(8):
        if not ptrs[k]:
            break
        a = ptrs[k] - OVERLAY_BASE
        anim = []
        while a + 2 <= len(ovl) and ovl[a] and len(anim) < 32:
            anim.append([ovl[a], ovl[a + 1]])
            a += 2
        out.append({"anim": anim, "hitbox_h": heights[k], "explosion": explosions[k], "set": sets[k],
                    "blend": blends[k]})
    return out


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    disc, out_dir = os.path.expanduser(sys.argv[1]), os.path.expanduser(sys.argv[2])
    os.makedirs(out_dir, exist_ok=True)
    for stage in sys.argv[3:] or ["no3"]:
        with open(os.path.join(disc, "ST", stage.upper(), f"{stage.upper()}.BIN"), "rb") as f:
            ovl = f.read()
        water, wa = find_water(ovl)
        prizes, pa = find_prizes(ovl)
        if not prizes and stage in PRIZE_TABLES:
            pa, count = PRIZE_TABLES[stage]
            prizes = list(struct.unpack_from(f"<{count}H", ovl, pa - OVERLAY_BASE))
        breakables = read_breakables(ovl, stage)
        einit, ea = find_einit(ovl)
        path = os.path.join(out_dir, f"{stage}.stage.json")
        with open(path, "w") as f:
            json.dump({"water": water, "prize_drops": prizes, "einit": einit, "breakables": breakables}, f, indent=1)
        print(f"{stage}: {len(water)} water areas (at {wa:#x})" if wa else f"{stage}: no water table found")
        print(f"{stage}: {len(prizes)} room prizes (at {pa:#x})" if pa else f"{stage}: no prize table found")
        print(f"{stage}: {len(einit)} entity set-ups (at {ea:#x})" if ea else f"{stage}: no set-up table found")
        print(f"{stage}: {len(breakables)} breakable types")
        print(f"  -> {path}")


if __name__ == "__main__":
    main()
