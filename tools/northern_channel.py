#!/usr/bin/env python3
"""Builds the Northern Channel pack (content/packs/northern-channel).

The Northern Channel is an original stage (stage id "nch"): a gothic aqueduct
under the Castle Entrance, reached through an opening cut in the left wall of
the trapdoor shaft (no3_01). Its layout is tools/nch_rooms.py: edit the plans
there, never rooms/*.json, and run this again:

    python3 tools/northern_channel.py

It checks the plans (every doorway meets an opening, all water is held in by
stone and level with the water it joins, falls start under stone and land in
water), paints the rooms (nch_paint.py), draws the sprites (nch_art.py) and
writes rooms/*.json, stage.json, art/ and sprites/. The design notes are in
docs/NORTHERN_CHANNEL.md.
"""
import json
import os
import sys

import nch_art
import nch_paint
import nch_rooms
import nch_sound

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
PACK = os.path.join(ROOT, "content", "packs", "northern-channel")

# Collision codes (core/include/requiem/collision.h col::): empty, block,
# drop-through ledge, water, 45-degree floors.
CODES = {".": 0x00, "#": 0x03, "-": 0xE7, "~": 0xED, "/": 0x80, "\\": 0x83}
UNDER_SLOPE = 0x81
WRAP_WHOLE = 0x10000  # the far background repeats at its own size

ABOUT = ["The Northern Channel's own tables, written by tools/northern_channel.py. breakables: 1 the hanging lantern, 2 the same",
         "on a stand, 3 the brazier (0 is the game's candle), drawn from this pack's nch_ovl33; drop -3: what a torch holds comes out with or",
         "without the Cube of Zoe. prize_drops: the items lying in its rooms, by persistent_item_drop objects' params."]


def torch_type(first, broken, hit_h, hit_y):
    own = 0x8000 | nch_art.TORCH_SET
    return {"anim": [[5, first + k] for k in range(4)], "set": own, "hitbox_h": hit_h, "hitbox_y": hit_y, "remains": broken, "drop": -3,
            "lamp": {"anim": [[4, 16], [4, 17]], "set": own, "blend": 0x30, "remains": -1}}


def stage_data():
    return {"_about": ABOUT, "breakables": [{}, torch_type(1, 5, 12, 2), torch_type(6, 10, 12, 0), torch_type(11, 15, 14, -4)],
            "prize_drops": [n for _, n in nch_rooms.PRIZES]}


def room_json(r, tiles, far):
    def code(x, y):
        c = r.g[y][x]
        return UNDER_SLOPE if c == "#" and y and r.g[y - 1][x] in "/\\" else CODES[c]

    out = {"id": r.id, "stage": "nch", "name": r.name, "map": r.map, "size": [r.w, r.h], "spawn": list(r.spawn)}
    if r.kind:
        out[r.kind] = True
    out["codes"] = ["".join("%02x" % code(x, y) for x in range(r.w)) for y in range(r.h)]
    pictures = nch_paint.cut(nch_paint.paint(r), tiles)
    out["fg"] = {"flags": 0, "rows": ["".join("%04x" % n for n in row) for row in pictures]}
    if r.kind != "loading_room":
        kind = nch_paint.THEMES[r.theme].far
        if kind not in far:
            far[kind] = ["".join("%04x" % n for n in row) for row in nch_paint.cut(nch_paint.far_background(kind), tiles)]
        out["bg"] = {"width": 32, "height": 16, "scroll": 5, "flags": WRAP_WHOLE, "rows": far[kind]}
    if r.enemies:  # at the middle of their tile; a fall's or a pool's top left corner
        corner = ("nch_waterfall", "nch_water")
        out["enemies"] = [{"kind": k, "x": x * 16 + (0 if k in corner else 8), "y": y * 16 + (0 if k in corner else 8),
                           **({"params": p} if p is not None else {})} for k, x, y, p in r.enemies]
    if r.objects:
        out["objects"] = [{"name": n, "x": x, "y": y, "params": p} for n, x, y, p in r.objects]
    return out


def main():
    rooms = nch_rooms.build()
    nch_rooms.mirror(rooms)
    bad = nch_rooms.check(rooms)
    if bad:
        print("\n".join(bad))
        return 1
    nch_rooms.place(rooms)
    nch_rooms.sheets(rooms)
    tiles, far = nch_art.TileSet(), {}
    out = os.path.join(PACK, "rooms")
    os.makedirs(out, exist_ok=True)
    os.makedirs(os.path.join(PACK, "art"), exist_ok=True)
    for r in rooms:
        with open(os.path.join(out, r.id + ".json"), "w") as f:
            json.dump(room_json(r, tiles, far), f, indent=1)
            f.write("\n")
    tiles.write(os.path.join(PACK, "art", "nch.tiles"))
    nch_art.build_sprites()
    nch_sound.write(os.path.join(PACK, "effects"))
    with open(os.path.join(PACK, "stage.json"), "w") as f:
        json.dump(stage_data(), f, indent=1)
        f.write("\n")
    print(f"{len(rooms)} rooms written, {len(tiles.pics)} tile pictures")
    return 0


if __name__ == "__main__":
    sys.exit(main())
