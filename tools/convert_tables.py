#!/usr/bin/env python3
"""Reads the game's number tables from your disc into tables.json.

The engine contains no game data tables (core/include/requiem/game_tables.h);
it loads them from a pack's "tables" file. This converter reads each one from
your own disc at the place content/importer/game_tables.json gives and writes them
all as JSON, {"id": [numbers...]}.

    tools/convert_tables.py DISC_DIR OUT_FILE

DISC_DIR is the folder holding your disc's files (BIN/, ST/, BOSS/ ...). The
output is derived from your copy of the game: keep it outside the repository.
tools/make_pack.py copies it into the pack.
"""
import json
import os
import struct
import sys

FORMATS = {"u8": "B", "s8": "b", "u16": "H", "s16": "h", "u32": "I", "s32": "i"}


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    disc, out = sys.argv[1], sys.argv[2]
    here = os.path.dirname(os.path.abspath(__file__))
    tables = json.load(open(os.path.join(here, "..", "content", "importer", "game_tables.json")))["tables"]
    files, result = {}, {}
    for tid, t in tables.items():
        path = os.path.join(disc, t["file"])
        if path not in files:
            if not os.path.exists(path):
                sys.exit(f"{tid}: {t['file']} is not in {disc}")
            files[path] = open(path, "rb").read()
        fmt = "<" + str(t["count"]) + FORMATS[t["type"]]
        size = struct.calcsize(fmt)
        data = files[path][t["offset"]:t["offset"] + size]
        if len(data) != size:
            sys.exit(f"{tid}: {t['file']} is too short")
        result[tid] = list(struct.unpack(fmt, data))
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    with open(out, "w") as f:
        f.write("{\n" + ",\n".join(f' "{k}": {json.dumps(v)}' for k, v in result.items()) + "\n}\n")
    print(f"{len(result)} tables from {len(files)} files -> {out}")


if __name__ == "__main__":
    main()
