#!/usr/bin/env python3
"""Compares the game's own import (requiem_disc import) with the Python
converters' pack, family by family.

    tools/compare_import.py GAME_PACK PYTHON_PACK

GAME_PACK is <cache>/packs/disc; PYTHON_PACK a pack made by
tools/make_pack.py from the converters' output. Rooms are compared as JSON
values, pictures byte for byte, and pack.json's fields for the stages the
game imports. Prints only names and counts.
"""
import json
import os
import sys


def main():
    game, py = sys.argv[1], sys.argv[2]
    gp, pp = json.load(open(os.path.join(game, "pack.json"))), json.load(open(os.path.join(py, "pack.json")))
    bad = []
    if gp.get("start") != pp.get("start"):
        bad.append(f"start: {gp.get('start')} vs {pp.get('start')}")
    stages = sorted(gp.get("stages", {}))
    for st in stages:
        g, p = gp["stages"][st], pp.get("stages", {}).get(st, {})
        for k in ("tiles", "lit_tiles", "hall_tiles", "pages", "music", "teleports"):
            if (k in g) != (k in p):
                bad.append(f"{st}.{k}: in only one pack")
            elif k in g and k in ("music", "teleports") and g[k] != p[k]:
                bad.append(f"{st}.{k} differs")
            elif k in g and k not in ("music", "teleports"):
                a = open(os.path.join(game, g[k]), "rb").read()
                b = open(os.path.join(py, p[k]), "rb").read()
                if a != b:
                    bad.append(f"{st}.{k}: {g[k]} differs ({len(a)} vs {len(b)} bytes)")
    rooms = 0
    for f in sorted(os.listdir(os.path.join(py, "rooms"))):
        if f.split("_")[0] not in stages:
            continue
        p = json.load(open(os.path.join(py, "rooms", f)))
        gpath = os.path.join(game, "rooms", f)
        if not os.path.exists(gpath):
            bad.append(f"room {f}: missing")
            continue
        g = json.load(open(gpath))
        rooms += 1
        if g != p:
            keys = sorted(k for k in set(g) | set(p) if g.get(k) != p.get(k))
            bad.append(f"room {f}: differs in {', '.join(keys)}")
    extra = [f for f in os.listdir(os.path.join(game, "rooms")) if not os.path.exists(os.path.join(py, "rooms", f))]
    if extra:
        bad.append(f"rooms only in the game's import: {', '.join(sorted(extra))}")
    # Folders of files the game's import writes so far, compared byte for byte
    # with the same files in the Python pack.
    files = 0
    for folder in ("sprites", "objects", "player", "map", "menu"):
        gd = os.path.join(game, folder)
        if not os.path.isdir(gd):
            continue
        for f in sorted(os.listdir(gd)):
            pf = os.path.join(py, folder, f)
            files += 1
            if not os.path.exists(pf):
                bad.append(f"{folder}/{f}: not in the Python pack")
            elif open(os.path.join(gd, f), "rb").read() != open(pf, "rb").read():
                bad.append(f"{folder}/{f}: differs")
    # Single files: the enemy stats and each stage's data tables.
    singles = ["enemies.json"] + [os.path.join("art", f) for f in sorted(os.listdir(os.path.join(game, "art")))
                                  if f.endswith(".stage.json")] if os.path.isdir(os.path.join(game, "art")) else []
    for rel in singles:
        gf, pf = os.path.join(game, rel), os.path.join(py, rel)
        if not os.path.exists(gf):
            continue
        files += 1
        if not os.path.exists(pf):
            bad.append(f"{rel}: not in the Python pack")
        elif open(gf, "rb").read() != open(pf, "rb").read():
            bad.append(f"{rel}: differs")
    for line in bad[:30]:
        print("  " + line)
    print(f"{len(stages)} stages, {rooms} rooms, {files} other files compared: {'identical' if not bad else str(len(bad)) + ' differences'}")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
