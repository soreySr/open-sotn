#!/usr/bin/env python3
"""Reads the hand equipment table and each weapon's attack data from your
disc and writes them as numbers the engine loads (core/include/requiem/weapons.h).

    tools/convert_weapons.py <disc files dir> <output file>
    tools/convert_weapons.py ~/Documents/Requiem-assets/disc/us \\
                             ~/Documents/Requiem-assets/content/player/weapons.txt

<disc files dir> holds DRA.BIN and BIN/WEAPON0.BIN. Only numbers are written
(stats, timing, hitboxes), no pictures. Keep the output outside the
repository anyway: it comes from your copy of the game.

Where things are (US release):
- The equipment table: DRA.BIN, 0x34 bytes per item from 0x800A4B04. Each
  entry starts with pointers to its name and description; names are stored
  with every character moved down by 0x20, and a 0x00 for a space.
- WEAPON0.BIN holds one 0x7000-byte block per weapon file. A block's
  program and data are loaded so that block offset 0 is 0x80176000. Each
  weapon has a table of three 16-byte animation records (frames pointer,
  hitbox pointer, palette, sound, first player animation, sound pose,
  zero); this script finds it by that shape. The frames pointer leads to
  seven per-variant pose lists (u16 each: frame in the low 9 bits, hitbox
  index above; 0xFFFF ends a list); the hitbox table (4 signed bytes each:
  x, y, half-width, half-height) runs from the hitbox pointer up to the
  first pose list or the frames pointer, whichever is nearer.
- Shields (kind 128) have no such records: their program plays its own
  animations, a table of fourteen pointers (hold by the player's pose 0-9,
  raise 10-11, lower 12-13), each a list of (u16 duration, u16 frame in the
  low 9 bits and hitbox above); duration 0 loops, 0xFFFF holds the last.
  Their hitbox table (same 4-byte entries) sits just before the pointers.
Weapons whose program doesn't use either shape are skipped and listed.
"""
import os
import struct
import sys

DRA_BASE = 0x800A0000
EQUIP_TABLE = 0x800A4B04
EQUIP_SIZE = 0x34
WEAPON_BLOCK = 0x7000
WEAPON_BASE = 0x80176000


def read_name(dra, addr):
    o = addr - DRA_BASE
    out = []
    while 0 <= o < len(dra) and len(out) < 40:
        c = dra[o]
        o += 1
        if c == 0xFF or (c == 0 and (o >= len(dra) or dra[o] == 0)):
            break
        out.append(" " if c == 0 else chr(c + 0x20))
    return "".join(out).strip()


def equipment(dra):
    items = []
    i = 0
    while True:
        o = EQUIP_TABLE - DRA_BASE + i * EQUIP_SIZE
        name_ptr, desc_ptr = struct.unpack_from("<II", dra, o)
        if not (DRA_BASE <= name_ptr < DRA_BASE + len(dra)) or not (DRA_BASE <= desc_ptr < DRA_BASE + len(dra)):
            break
        f = struct.unpack_from("<hhHBBBBBBBBBBBBBBIIHHHHHHH", dra, o + 8)
        attack, defense, element, category, weapon, _pal, kind, anim, _13, record, lock = f[:11]
        invincible = f[15]
        mp, stun = f[19], f[20]
        name = read_name(dra, name_ptr)
        if not name:
            break
        items.append(dict(id=i, name=name, attack=attack, defense=defense, element=element,
                          category=category, weapon=-1 if weapon == 0xFF else weapon, kind=kind,
                          record=record & 0x7F, palette=_pal,
                          anim=anim, lock=lock, invincible=invincible, stun=stun, mp=mp))
        i += 1
    return items


def weapon(block, n):
    """The animation records of one weapon block, or None: a list (one per
    record index) of dicts with the first player animation, sound, sound
    pose, pose lists and hitboxes. A weapon file is shared by several items
    (w_037: Short sword, Jewel sword, Stone sword); each item picks its
    record by its own index (the equipment's byte 0x14), and the records
    share the pose lists but each has its own hitbox table."""
    def ptr_ok(p):
        return WEAPON_BASE <= p < WEAPON_BASE + len(block)

    for o in range(0, len(block) - 48, 4):
        frames, boxes, _pal, sound, first, sound_pose, zero = struct.unpack_from("<IIHHBBh", block, o)
        if zero != 0 or not ptr_ok(frames) or not ptr_ok(boxes) or first < 0x20:
            continue
        recs = []
        for k in range(16):
            if o + 16 * (k + 1) > len(block):
                break
            r = struct.unpack_from("<IIHHBBh", block, o + 16 * k)
            if r[0] != frames or r[6] != 0 or not ptr_ok(r[1]) or r[4] < 0x20:
                break
            recs.append(r)
        if len(recs) < 1:
            continue
        groups = [struct.unpack_from("<I", block, frames - WEAPON_BASE + 4 * v)[0] for v in range(7)]
        if not all(ptr_ok(g) for g in groups):
            continue
        poses, pose_frames = [], []
        for g in groups:
            out, fr, p = [], [], g - WEAPON_BASE
            while len(out) < 64:
                w = struct.unpack_from("<H", block, p)[0]
                p += 2
                if w == 0xFFFF:
                    break
                out.append(w >> 9)
                fr.append(w & 0x1FF)
            else:
                break
            poses.append(out)
            pose_frames.append(fr)
        if len(poses) != 7:
            continue
        tables = sorted({r[1] for r in recs})
        result = []
        ok = True
        for r in recs:
            b = r[1]
            ends = [a for a in groups + [frames] + tables if a > b]
            count = (min(ends) - b) // 4 if ends else 0
            if count <= 0 or count > 128 or max(max(p, default=0) for p in poses) >= count:
                ok = False
                break
            box_list = [struct.unpack_from("<bbbb", block, b - WEAPON_BASE + 4 * k) for k in range(count)]
            result.append(dict(first=r[4], sound=r[3], sound_pose=r[5], poses=poses, frames=pose_frames,
                               palette=r[2], boxes=box_list))
        if ok and result:
            return result
    return None


SHIELD_ANIMS = 14


def shield(block):
    """A shield file's animations and hitboxes, or None: a list holding one
    dict like weapon()'s, with "anims" (per index: hold flag and a list of
    (duration, frame, box)) in place of pose lists."""
    def ptr_ok(p):
        return WEAPON_BASE <= p < WEAPON_BASE + len(block)

    def ptr_at(o):
        return struct.unpack_from("<I", block, o)[0] if 0 <= o <= len(block) - 4 else 0

    def anim_at(p):
        steps, o = [], p - WEAPON_BASE
        while len(steps) < 40 and o + 4 <= len(block):
            dur, pose = struct.unpack_from("<HH", block, o)
            o += 4
            if dur in (0, 0xFFFF):
                return dur == 0xFFFF, steps
            if dur > 255:
                return None
            steps.append((dur, pose & 0x1FF, pose >> 9))
        return None

    for o in range(4, len(block) - 4 * SHIELD_ANIMS - 4, 4):
        ptrs = [ptr_at(o + 4 * k) for k in range(SHIELD_ANIMS)]
        if not all(ptr_ok(p) and p % 4 == 0 for p in ptrs) or ptr_ok(ptr_at(o - 4)) or ptr_ok(ptr_at(o + 4 * SHIELD_ANIMS)):
            continue
        anims = [anim_at(p) for p in ptrs]
        if any(a is None or not a[1] for a in anims):
            continue
        count = max(b for _, steps in anims for _, _, b in steps) + 1
        start = o - 4 * count
        if start < 0:
            continue
        boxes = [struct.unpack_from("<bbbb", block, start + 4 * k) for k in range(count)]
        if boxes[0] != (0, 0, 0, 0) or any(w < 0 or h < 0 for _, _, w, h in boxes):
            continue
        return [dict(first=0, sound=0, sound_pose=0, poses=[[] for _ in range(7)], frames=[[] for _ in range(7)],
                     palette=0, boxes=boxes, anims=anims)]
    return None


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    disc, out_path = sys.argv[1], sys.argv[2]
    dra = open(os.path.join(disc, "DRA.BIN"), "rb").read()
    wep = open(os.path.join(disc, "BIN", "WEAPON0.BIN"), "rb").read()
    items = equipment(dra)
    lines = ["# Hand equipment and weapon attack data, read from your disc (numbers only).",
             "# equip ID ATTACK DEFENSE ELEMENT CATEGORY WEAPON KIND ANIM LOCK INVINCIBLE STUN MP NAME",
             "#   (WEAPON: weapon file * 8 + the item's record in it; -1 none)",
             "# weapon N FIRST_ANIM SOUND SOUND_POSE (hex)   wposes N VARIANT HITBOX...   wbox N X Y W H",
             "# wframes N VARIANT FRAME... (the weapon's picture per pose)   wpal N PALETTE (added to the",
             "#   weapon's palettes)   epal ID CLUT (which set of weapon palettes an item loads)",
             "# wanim N INDEX HOLD (DURATION FRAME HITBOX)... (shields' own animations; HOLD 1 stops on",
             "#   the last step, 0 loops)"]
    # Weapon numbers in the output: file * 8 + record (the item's own record
    # in a file several items share).
    files = {}
    found, skipped = 0, []
    shield_files = {it["weapon"] for it in items if it["kind"] == 128 and it["weapon"] >= 0}
    for n in sorted({it["weapon"] for it in items if it["weapon"] >= 0}):
        block = wep[n * WEAPON_BLOCK:(n + 1) * WEAPON_BLOCK]
        if len(block) != WEAPON_BLOCK:
            files[n] = None
        elif n in shield_files:
            files[n] = shield(block)
        else:
            files[n] = weapon(block, n)
        if files[n]:
            found += 1
        else:
            skipped.append(n)
    out_items = []
    for it in items:
        recs = files.get(it["weapon"])
        wid = -1
        if it["weapon"] >= 0:
            r = it["record"] if recs and it["record"] < len(recs) else 0
            wid = it["weapon"] * 8 + r
        out_items.append(wid)
    for idx, it in enumerate(items):
        lines.append("equip %d %d %d %d %d %d %d %d %d %d %d %d %s" % (
            it["id"], it["attack"], it["defense"], it["element"], it["category"], out_items[idx], it["kind"],
            it["anim"], it["lock"], it["invincible"], it["stun"], it["mp"], it["name"]))
        if out_items[idx] >= 0:
            lines.append("epal %d %d" % (it["id"], it["palette"]))
    for n, recs in sorted(files.items()):
        if not recs:
            continue
        for r, w in enumerate(recs):
            wid = n * 8 + r
            lines.append("weapon %d %x %x %d" % (wid, w["first"], w["sound"], w["sound_pose"]))
            for v, p in enumerate(w["poses"]):
                if not p and w.get("anims"):
                    continue
                lines.append("wposes %d %d %s" % (wid, v, " ".join(str(b) for b in p)))
            for v, p in enumerate(w["frames"]):
                if not p and w.get("anims"):
                    continue
                lines.append("wframes %d %d %s" % (wid, v, " ".join(str(b) for b in p)))
            lines.append("wpal %d %d" % (wid, w["palette"]))
            for i, (hold, steps) in enumerate(w.get("anims", [])):
                lines.append("wanim %d %d %d %s" % (wid, i, 1 if hold else 0,
                                                     " ".join("%d %d %d" % st for st in steps)))
            for b in w["boxes"]:
                lines.append("wbox %d %d %d %d %d" % ((wid,) + b))
    os.makedirs(os.path.dirname(os.path.abspath(out_path)), exist_ok=True)
    with open(out_path, "w") as f:
        f.write("\n".join(lines) + "\n")
    print("%d items, %d of %d weapon files -> %s" % (len(items), found, len(files), out_path))
    if skipped:
        print("skipped weapon files (other layout):", " ".join(map(str, skipped)))


if __name__ == "__main__":
    main()
