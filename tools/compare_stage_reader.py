#!/usr/bin/env python3
"""Checks the engine's stage reader against the decomp tool's extraction.

    tools/compare_stage_reader.py READER.json EXTRACTED_STAGE_DIR [--names OUT.json]

READER.json is `requiem_disc stage CUE ST/NO3/NO3.BIN READER.json`;
EXTRACTED_STAGE_DIR is the same stage in the decomp tool's output
(assets/st/no3). Compares every room, layer, tilemap, tile set and object
placement, and prints what differs. --names adds the stage's object type
numbers and their names (from the extraction) to OUT.json, for the importer.
Run it where the extraction lives; it prints only counts and differences.
"""
import argparse
import json
import os
import sys


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("reader")
    ap.add_argument("stage_dir")
    ap.add_argument("--names")
    a = ap.parse_args()
    ours = json.load(open(a.reader))
    sd = a.stage_dir
    stage = os.path.basename(os.path.normpath(sd))
    bad = []

    rooms = json.load(open(os.path.join(sd, "rooms.json")))
    if len(rooms) != len(ours["rooms"]):
        bad.append(f"rooms: {len(ours['rooms'])} read, {len(rooms)} extracted")
    for i, (r, o) in enumerate(zip(rooms, ours["rooms"])):
        want = [r["left"], r["top"], r["right"], r["bottom"], r["layerId"], r["tileDefId"] & 0xFF,
                r.get("entityGfxId", 0) & 0xFF, r.get("entityLayoutId", 0) & 0xFF]
        if o != want and r["tileDefId"] not in (-1, 0xFF):
            bad.append(f"room {i}: {o} vs {want}")

    def file_bytes(name):
        return open(os.path.join(sd, name), "rb").read()

    layers = json.load(open(os.path.join(sd, "layers.json")))
    checked_maps = checked_sets = 0
    for i, (L, o) in enumerate(zip(layers, ours["layer_sets"])):
        for side in ("fg", "bg"):
            want, got = L.get(side), o.get(side)
            if not want and not got:
                continue
            if not want or not got:
                bad.append(f"layer set {i} {side}: present in only one")
                continue
            for k, ok in (("left", "left"), ("top", "top"), ("right", "right"), ("bottom", "bottom"),
                          ("scrollMode", "scroll"), ("zPriority", "z"), ("flags", "flags")):
                if want.get(k, 0) != got[ok]:
                    bad.append(f"layer set {i} {side} {k}: {got[ok]} vs {want.get(k)}")
            flags = sum(1 << b for b, k in enumerate(("hideOnMap", "isSaveRoom", "isLoadingRoom", "unusedFlag"))
                        if want.get(k))
            if flags != got["high"]:
                bad.append(f"layer set {i} {side}: room flags {got['high']} vs {flags}")
            tm = ours["tilemaps"].get(str(got["tilemap"]))
            if tm is None or bytes.fromhex(tm) != file_bytes(want["data"]):
                bad.append(f"layer set {i} {side}: tilemap differs")
            checked_maps += 1
            td = json.load(open(os.path.join(sd, want["tiledef"])))
            ts = ours["tile_sets"].get(str(got["tile_set"]))
            for part, key in enumerate(("tiles", "pages", "cluts", "collisions")):
                if ts is None or bytes.fromhex(ts[part]) != file_bytes(td[key]):
                    bad.append(f"layer set {i} {side}: tile set part {key} differs")
            checked_sets += 1
    if len(layers) < len(ours["layer_sets"]):
        bad.append(f"layer sets: {len(ours['layer_sets'])} read, {len(layers)} extracted")

    names = {}
    placements = 0
    path = os.path.join(sd, "entity_layouts.json")
    if os.path.exists(path):
        E = json.load(open(path))
        for i, o in enumerate(ours["layouts"]):
            if i >= len(E["indices"]):
                bad.append(f"layout {i}: not in the extraction")
                continue
            want = [e for e in E["entities"][E["indices"][i]] if not (e["x"] in (-1, -2) and e["y"] in (-1, -2))]
            if len(want) != len(o):
                bad.append(f"layout {i}: {len(o)} placements read, {len(want)} extracted")
                continue
            for e, p in zip(want, o):
                got = [p[0], p[1], p[3], p[4], p[5], p[6]]
                exp = [e["x"], e["y"], e.get("flags", 0), e.get("slot", 0), e.get("spawnId", 0), e.get("params", 0)]
                if got != exp:
                    bad.append(f"layout {i}: {got} vs {exp}")
                prev = names.setdefault(p[2], e["id"])
                if prev != e["id"]:
                    bad.append(f"object type {p[2]} named both {prev} and {e['id']}")
                placements += 1

    for line in bad[:20]:
        print("  " + line)
    print(f"{stage}: {len(ours['rooms'])} rooms, {checked_maps} layers, {placements} placements: "
          f"{'OK' if not bad else str(len(bad)) + ' differences'}")
    if a.names:
        allnames = json.load(open(a.names)) if os.path.exists(a.names) else {}
        allnames[stage] = {str(k): v for k, v in sorted(names.items())}
        with open(a.names, "w") as f:
            json.dump(allnames, f, indent=1, sort_keys=True)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
