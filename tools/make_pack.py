#!/usr/bin/env python3
"""Turns converted rooms (the .room files tools/convert_rooms.py writes) into a
content pack (docs/CONTENT_PACKS.md).

    tools/make_pack.py ROOMS_DIR OUT_DIR [--id castle-entrance] [--name "..."]
                       [--start no3_00] [--stage no3 --stage np3]

ROOMS_DIR is a folder of <stage>_<nn>.room files with <stage>.tiles,
<stage>.lit.tiles, <stage>.hall.tiles, <stage>.pages, <stage>.stage.json and
<stage>.links (music, ways to other stages) beside them;
../objects, ../sprites and ../player next to it are copied too (candles,
indexed animation sets, items and the menu's font, the stage's animation sets, Alucard's
animation data), as are ../audio, ../music and ../menu/menu.rqmn (sound
effects, songs and the title screen's pictures). The pack holds data from your disc: keep it outside the
repository (see CLAUDE.md).
"""
import argparse
import glob
import json
import os
import shutil
import sys


def parse_room(path):
    """The room text format (core/include/requiem/room.h) as a pack room dict."""
    lines = open(path, encoding="utf-8").read().split("\n")
    room_id = os.path.splitext(os.path.basename(path))[0]
    r = {"id": room_id, "stage": room_id.split("_")[0]}
    section, rows = None, {"codes": [], "fg": [], "bg": [], "grid": []}
    fg = bg = None
    for raw in lines:
        line = raw.rstrip("\r")
        if section is None:
            line = line.rstrip()
            if not line or line.startswith("#"):
                continue
            if line == "---":
                section = "grid"
                continue
            if line == "---codes":
                section = "codes"
                continue
            word, _, rest = line.partition(" ")
            nums = lambda: [int(x) for x in rest.split()]
            if word == "name":
                r["name"] = rest
            elif word == "size":
                r["size"] = nums()
            elif word == "spawn":
                r["spawn"] = nums()
            elif word == "map":
                r["map"] = nums()
            elif word == "layer_z":
                r["layer_z"] = nums()
            elif word == "lightning":
                r["lightning"] = True
            elif word == "save_room":
                r["save_room"] = True
            elif word == "exit" and rest.startswith("right "):
                r["exit_right"] = rest[6:]
            elif word == "enemy":
                kind, x, y = rest.split()
                r.setdefault("enemies", []).append({"kind": kind, "x": int(x), "y": int(y)})
            elif word == "object":
                p = rest.split()
                o = {"name": p[0], "x": int(p[1]), "y": int(p[2]), "params": int(p[3])}
                if len(p) == 6:
                    o["slot"], o["mode"] = int(p[4]), int(p[5])
                r.setdefault("objects", []).append(o)
            elif word == "swap":
                n, x, y, code, pic = rest.split()
                r.setdefault("swaps", []).append(
                    {"name": n, "x": int(x), "y": int(y), "code": int(code, 16), "picture": int(pic, 16)})
            else:
                sys.exit(f"{path}: unknown header {line!r}")
            continue
        if not line:
            continue
        if section != "grid" and line.startswith("---fg"):
            fg = {"flags": int(line[5:].split()[0])}
            section = "fg"
            continue
        if section != "grid" and line.startswith("---bg"):
            w, h, mode, flags = (int(x) for x in line[5:].split())
            bg = {"width": w, "height": h, "scroll": mode, "flags": flags}
            section = "bg"
            continue
        rows[section].append(line)
    if section == "grid":
        r["grid"] = rows["grid"]
    else:
        r["codes"] = rows["codes"]
        if fg is not None:
            fg["rows"] = rows["fg"]
            r["fg"] = fg
        if bg is not None:
            bg["rows"] = rows["bg"]
            r["bg"] = bg
    return r


def read_links(path):
    """A stage's music and its ways to other stages (<stage>.links, written
    by tools/convert_rooms.py) as pack.json fields."""
    out = {}
    if not os.path.exists(path):
        return out
    for raw in open(path, encoding="utf-8"):
        p = raw.split()
        if not p or p[0].startswith("#"):
            continue
        if p[0] == "music":
            out["music"] = int(p[1], 0)
        elif p[0] == "teleport" and len(p) == 8:
            out.setdefault("teleports", []).append(
                {"squares": [int(v) for v in p[1:5]], "room": p[5], "x": int(p[6]), "y": int(p[7])})
        else:
            sys.exit(f"{path}: unknown line {raw.strip()!r}")
    return out


def dump(value, indent=0):
    """JSON with one row (or one object, enemy, swap) per line."""
    pad = "  " * indent
    if isinstance(value, dict):
        if all(not isinstance(v, (dict, list)) for v in value.values()):
            return json.dumps(value)
        items = [f'{pad}  {json.dumps(k)}: {dump(v, indent + 1)}' for k, v in value.items()]
        return "{\n" + ",\n".join(items) + "\n" + pad + "}"
    if isinstance(value, list):
        if all(isinstance(v, int) for v in value):
            return json.dumps(value)
        items = [f"{pad}  {dump(v, indent + 1)}" for v in value]
        return "[\n" + ",\n".join(items) + "\n" + pad + "]"
    return json.dumps(value)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("rooms_dir")
    ap.add_argument("out_dir")
    ap.add_argument("--id", default="castle-entrance")
    ap.add_argument("--name", default="Dracula's Castle (from your disc)")
    ap.add_argument("--start", default="no3_18")  # the forest run that opens the stage
    ap.add_argument("--stage", action="append", help="only these stages (default: all)")
    a = ap.parse_args()

    src = os.path.abspath(a.rooms_dir)
    parent = os.path.dirname(src)
    out = os.path.abspath(a.out_dir)
    os.makedirs(os.path.join(out, "rooms"), exist_ok=True)
    rooms = sorted(glob.glob(os.path.join(src, "*.room")))
    stages = {}
    for path in rooms:
        r = parse_room(path)
        if a.stage and r["stage"] not in a.stage:
            continue
        stages.setdefault(r["stage"], 0)
        stages[r["stage"]] += 1
        with open(os.path.join(out, "rooms", r["id"] + ".json"), "w", encoding="utf-8") as f:
            f.write(dump(r) + "\n")

    def copy(from_path, dest):
        if not os.path.exists(from_path):
            return None
        rel = dest
        dest = os.path.join(out, dest)
        os.makedirs(os.path.dirname(dest), exist_ok=True)
        shutil.copyfile(from_path, dest)
        return rel

    def link(from_path, dest):
        """Like copy, but a hard link when possible (same disk, no extra space)."""
        if not os.path.exists(from_path):
            return None
        full = os.path.join(out, dest)
        os.makedirs(os.path.dirname(full), exist_ok=True)
        if os.path.exists(full) and os.path.samefile(from_path, full):
            return dest
        try:
            if os.path.exists(full):
                os.remove(full)
            os.link(from_path, full)
        except OSError:
            shutil.copyfile(from_path, full)
        return dest

    def copy_tree(from_dir, to_dir, how):
        """Every file under from_dir, kept in its subfolders. False if there's none."""
        if not os.path.isdir(from_dir):
            return False
        n = 0
        for root, _, files in os.walk(from_dir):
            for name in files:
                src_file = os.path.join(root, name)
                rel = os.path.relpath(os.path.join(to_dir, os.path.relpath(src_file, from_dir)), out)
                if how(src_file, rel):
                    n += 1
        return n > 0

    pack = {"format": 1, "id": a.id, "name": a.name, "start": a.start, "stages": {}}
    for stage in sorted(stages):
        s = {}
        for key, suffix in (("tiles", ".tiles"), ("lit_tiles", ".lit.tiles"), ("hall_tiles", ".hall.tiles"), ("pages", ".pages")):
            rel = copy(os.path.join(src, stage + suffix), f"art/{stage}{suffix}")
            if rel:
                s[key] = rel
        sprites = sorted(glob.glob(os.path.join(parent, "objects", f"{stage}_ovl1*.sprites")))
        for p in sprites:
            copy(p, "objects/" + os.path.basename(p))
        if sprites:
            s["sprites"] = f"objects/{stage}_ovl1"
        rel = copy(os.path.join(src, stage + ".stage.json"), f"art/{stage}.stage.json")  # convert_stage_data.py
        if rel:
            s["data"] = rel
        s.update(read_links(os.path.join(src, stage + ".links")))  # convert_rooms.py
        pack["stages"][stage] = s
    for stage in sorted(stages):  # enemy definitions (tools/convert_enemies.py), one file per stage
        rel = copy(os.path.join(parent, "enemies", stage + ".json"), "enemies.json")
        if rel:
            pack["enemy_defs"] = rel
            break
    if copy(os.path.join(parent, "objects", "dra3.sprites"), "objects/dra3.sprites"):
        pack["candle_sprites"] = "objects/dra3.sprites"
        # The room foregrounds' shared sets, read beside the candles.
        for n in (6, 12):
            copy(os.path.join(parent, "objects", f"dra{n}.sprites"), f"objects/dra{n}.sprites")
    if copy(os.path.join(parent, "map", "castle.rqmap"), "map/castle.rqmap"):
        pack["castle_map"] = "map/castle.rqmap"
    if copy(os.path.join(parent, "objects", "save_coffin.txt"), "objects/save_coffin.txt"):
        pack["save_coffin"] = "objects/save_coffin.txt"  # tools/convert_save_coffin.py
    if copy(os.path.join(parent, "player", "alucard.anim"), "player/alucard.anim"):
        pack["player_anims"] = "player/alucard.anim"
        copy(os.path.join(parent, "player", "alucard.sprites"), "player/alucard.sprites")  # read beside the .anim
        copy(os.path.join(parent, "player", "weapons.txt"), "player/weapons.txt")  # likewise
    # Indexed animation sets, palettes, item data and icons, the menu's font
    # (tools/convert_sprite_sets.py, tools/convert_items.py).
    sets = sorted(glob.glob(os.path.join(parent, "sprites", "*")))
    for p in sets:
        if os.path.isfile(p):
            copy(p, "sprites/" + os.path.basename(p))
    if sets:
        pack["sprite_sets"] = "sprites"
    if os.path.exists(os.path.join(out, "sprites", "items.json")):
        pack["items"] = "sprites/items.json"
    # Sound effects (tools/convert_sounds.py), music (tools/convert_music.py)
    # and the title screen's pictures (tools/convert_menu.py). Music is large,
    # so its files are hard-linked where the file system allows it.
    if copy_tree(os.path.join(parent, "audio"), os.path.join(out, "audio"), copy):
        pack["sounds"] = "audio"
    if copy_tree(os.path.join(parent, "music"), os.path.join(out, "music"), link):
        pack["music"] = "music"
    if copy(os.path.join(parent, "menu", "menu.rqmn"), "menu/menu.rqmn"):
        pack["menu"] = "menu/menu.rqmn"
    # The game's number tables (tools/convert_tables.py).
    if copy(os.path.join(parent, "tables.json"), "tables.json"):
        pack["tables"] = "tables.json"
    with open(os.path.join(out, "pack.json"), "w", encoding="utf-8") as f:
        json.dump(pack, f, indent=2)
        f.write("\n")
    print(f"{a.id}: {sum(stages.values())} rooms ({', '.join(f'{k} {v}' for k, v in sorted(stages.items()))}) -> {out}")


if __name__ == "__main__":
    main()
