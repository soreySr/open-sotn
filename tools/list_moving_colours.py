#!/usr/bin/env python3
"""List the rooms whose scenery colours move, from an imported disc cache.

    python3 tools/list_moving_colours.py ~/Documents/Requiem-assets/disc-cache [STAGE ...]

For every room that names a colour program (docs/IMPORTER.md, "Colour
programs"): the program, what kind it is, and how many of the room's tiles it
changes, with one of them to look at (its place in the room, in tiles from
the top left). Program 0 only puts the stage's own colours back, so rooms
with it are left out. "objects only" means that no tile of the room takes
those colours: look at the things in it.

Then the rooms with an object that starts a program or a sound of the
scenery, or that has no code of ours yet. Prints names and numbers, never
the game's colours or pictures.
"""
import json
import pathlib
import struct
import sys

KINDS = {1: "set once", 2: "fades", 3: "turns about", 4: "glows", 5: "set once"}
OBJECTS = {
    "castle_warp_trigger": "starts programs 1 to 9",
    "ow_sky": "starts the weather's program",
    "ow_lift_lever": "starts program 3 and the lift's hum",
    "ow_weather": "starts the rain's sound",
    "ow_rain_ends": "stops the rain's sound",
    "id_2c": "the Outer Wall's floor switch, not made",
    "id_2d": "the Outer Wall's object 45, not made",
}


def read_programs(path):
    """Program number -> (kind, frames a step, the palettes it changes)."""
    out, now = {}, None
    for line in path.read_text().splitlines():
        words = line.split()
        if not words or words[0].startswith("#"):
            continue
        if words[0] == "anim":
            now = int(words[1])
            out[now] = (int(words[2]) & 0xFF, int(words[3]), set())
        elif words[0] == "set":
            first = int(words[1], 16)
            out[now][2].update(range(first >> 4, (first + len(words) - 3 >> 4) + 1))
    return out


def read_tiles(path):
    """Picture id -> its palette, for the pictures a program may change."""
    b = path.read_bytes()
    if b[:4] != b"RQMT":
        sys.exit(f"{path}: not moving tiles")
    count = struct.unpack_from("<I", b, 4)[0]
    return dict(struct.unpack_from("<HH", b, 8 + 132 * k) for k in range(count))


def tiles_changed(room, tiles, palettes):
    """How many of the room's tiles are in these palettes, and the first."""
    count, first = 0, ""
    for name in ("fg", "bg"):
        for y, row in enumerate(room.get(name, {}).get("rows", [])):
            for x in range(len(row) // 4):
                if tiles.get(int(row[x * 4:x * 4 + 4], 16)) in palettes:
                    count += 1
                    first = first or f"{name} {x},{y}"
    return count, first


def main():
    if len(sys.argv) < 2 or sys.argv[1].startswith("-"):
        sys.exit(__doc__)
    cache, only = pathlib.Path(sys.argv[1]).expanduser(), set(sys.argv[2:])
    pack = next((p.parent for p in sorted(cache.glob("**/pack.json"))), None)
    if not pack:
        sys.exit(f"{cache}: no imported pack in it")
    stages = json.loads((pack / "pack.json").read_text())["stages"]
    rooms = [json.loads(p.read_text()) for p in sorted((pack / "rooms").glob("*.json"))]
    rooms = [r for r in rooms if not only or r["stage"] in only]
    if not any("colours" in s for s in stages.values()):
        sys.exit("this cache was made before colour programs were imported: import the disc again")
    print("Rooms with a colour program of their own")
    read = {}
    for room in rooms:
        stage, number = room["stage"], room.get("colour_program", 0)
        if not number or "colours" not in stages.get(stage, {}):
            continue
        if stage not in read:
            read[stage] = read_programs(pack / stages[stage]["colours"]), read_tiles(pack / stages[stage]["moving_tiles"])
        programs, tiles = read[stage]
        if number not in programs:
            print(f"  {room['id']}: program {number}, which does nothing")
            continue
        kind, freq, palettes = programs[number]
        count, first = tiles_changed(room, tiles, palettes)
        where = f"{count} tiles, the first at {first}" if count else "objects only"
        print(f"  {room['id']}: program {number} {KINDS.get(kind, 'waits')} every {freq} frames, palettes "
              f"{' '.join(f'{p:X}' for p in sorted(palettes))}: {where}")
    print("Objects")
    for name, what in OBJECTS.items():
        for room in rooms:
            at = [f"{o['x']},{o['y']}" for o in room.get("objects", []) if o["name"] == name]
            if at:
                print(f"  {room['id']}: {name} at {' '.join(at)} ({what})")


if __name__ == "__main__":
    main()
