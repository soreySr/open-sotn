#!/usr/bin/env python3
"""Reads enemy stats from your disc's enemy table (DRA.BIN) and writes enemy
definitions for a content pack (docs/CONTENT_PACKS.md), numbers only.

    tools/convert_enemies.py <disc files dir> <output file>
    tools/convert_enemies.py ~/Documents/Requiem-assets/disc/us \\
                             ~/Documents/Requiem-assets/content/enemies/no3.json

The table: 401 entries of 0x28 bytes from 0x800A8900 (US), laid out as the
decomp's EnemyDef (include/game.h): a name pointer (names stored with
characters moved down by 0x20), hit points, attack, attack element,
defence, hitbox state, weaknesses, strengths, immunities, absorptions,
level, experience, the rare and uncommon item drops and their rates, the
hitbox's half-width and half-height, and flags (0x400/0x800: may drop
something when beaten; 0x1000: counts as a kill). The ids below are the
decomp's (include/enemies.h). Only enemies the engine has a behaviour for
are written.

An enemy's second attacks (the warg's jaws, the mermen's shots) are other
entries of the table; they are written under "shot" (attack, element,
hitbox) and, for the warg, "bite_attack".
"""
import json
import os
import struct
import sys

DRA_BASE = 0x800A0000
ENEMY_TABLE = 0x800A8900
ENTRY = 0x28

# name in packs -> (enemy id, behaviour). Behaviours are the engine's
# (core/include/requiem/enemy.h).
KNOWN = {
    "zombie": (0x06E, "zombie"),
    "bat": (0x040, "bat"),
    "warg": (0x0AF, "warg"),
    "merman": (0x01B, "merman"),
    "merman2": (0x01D, "merman2"),
    "bone_scimitar": (0x069, "bone_scimitar"),
    "skeleton": (0x04B, "skeleton"),          # the Alchemy Laboratory's bone thrower
    "blood_skeleton": (0x046, "blood_skeleton"),
    "bloody_zombie": (0x00D, "bloody_zombie"),
    "axe_knight": (0x0F6, "axe_knight"),
    "spittlebone": (0x051, "spittlebone"),
}

# The warg's jaws use entry 0xB0's attack.
BITES = {"warg": 0x0B0}
# Shots: the merman's fireball (0x1C) and merman 2's water splash (0x1E).
SHOTS = {"merman": 0x01C, "merman2": 0x01E, "skeleton": 0x04C, "axe_knight": 0x18F, "spittlebone": 0x052}  # and the skeleton's thrown bone
# Other entries the engine reads: the candles (breakable objects) and items
# lying on the floor (obtainable).
OTHERS = {"breakable": 0x000, "obtainable": 0x001}


def read_name(dra, addr):
    o = addr - DRA_BASE
    out = []
    while 0 <= o < len(dra) and len(out) < 40:
        c = dra[o]
        o += 1
        if c == 0xFF or (c == 0 and dra[o] == 0):
            break
        out.append(" " if c == 0 else chr(c + 0x20))
    return "".join(out).strip()


def entry(dra, eid):
    o = ENEMY_TABLE - DRA_BASE + eid * ENTRY
    return struct.unpack_from("<IhhHhHHHHHHHHHHHBBi", dra, o)


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    dra = open(os.path.join(sys.argv[1], "DRA.BIN"), "rb").read()
    defs = {}
    for name, (eid, behaviour) in sorted(KNOWN.items()):
        f = entry(dra, eid)
        defs[name] = {
            "behavior": behaviour,
            "title": read_name(dra, f[0]),
            "hp": f[1], "attack": f[2], "element": f[3], "defense": f[4],
            "hitbox_state": f[5],
            "weak": f[6], "strong": f[7], "immune": f[8], "absorb": f[9],
            "level": f[10], "exp": f[11],
            "rare_item": f[12], "uncommon_item": f[13],
            "rare_rate": f[14], "uncommon_rate": f[15],
            "hitbox": [f[16], f[17]],
            "flags": f[18] & 0xFFFFFFFF,
        }
        if name in BITES:
            defs[name]["bite_attack"] = entry(dra, BITES[name])[2]
        if name in SHOTS:
            s = entry(dra, SHOTS[name])
            defs[name]["shot"] = {"attack": s[2], "element": s[3], "hitbox": [s[16], s[17]]}
    for name, eid in OTHERS.items():
        f = entry(dra, eid)
        print(f"{name} (entry {eid:#x}): hitbox {f[16]}x{f[17]}, state {f[5]:#x}, flags {f[18] & 0xFFFFFFFF:#x}")
    os.makedirs(os.path.dirname(os.path.abspath(sys.argv[2])), exist_ok=True)
    with open(sys.argv[2], "w") as out:
        json.dump(defs, out, indent=2)
        out.write("\n")
    for name, d in sorted(defs.items()):
        print(f"{name}: hp {d['hp']} atk {d['attack']} def {d['defense']} lv {d['level']} exp {d['exp']} "
              f"drops {d['rare_item']:#x}@{d['rare_rate']} / {d['uncommon_item']:#x}@{d['uncommon_rate']} "
              f"flags {d['flags']:#x} hitbox {d['hitbox']} shot {d.get('shot')}")
    print("%d enemies -> %s" % (len(defs), sys.argv[2]))


if __name__ == "__main__":
    main()
