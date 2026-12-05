#!/usr/bin/env python3
"""Finds which of the engine's built-in number tables also exist on the disc.

A table written into our source whose exact values are stored in one of the
game's files is game content: it should come from the importer, read from
the player's disc, rather than be compiled into the engine (CLAUDE.md, Phase
3 of the plan). This tool lists every numeric array in core/, encodes it the
ways the game might store it (8, 16 or 32 bits, signed or not, little-endian),
and searches the disc's program and data files for it.

    tools/find_game_tables.py DISC_DIR [--json OUT]

DISC_DIR is the folder holding the disc's files (BIN/, ST/, BOSS/ ...). The
output names our tables, where each was found (file and offset) and in which
encoding; nothing from the disc is printed. --json writes the same list for
the importer's table map.
"""
import argparse
import glob
import json
import os
import re
import struct
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
DECL = re.compile(r"^[ \t]*(?:static\s+)?(?:constexpr|const)\s+([^=;(]+?)\s+(\w+)\s*((?:\[[^\]]*\]\s*)+)=\s*\{",
                  re.M)
NUM = re.compile(r"(?<![\w.])(-?)(0[xX][0-9A-Fa-f]+|\d+)(?![\w.])")
COMMENT = re.compile(r"//[^\n]*|/\*.*?\*/", re.S)
FILE_TYPES = (".BIN", ".bin", ".EXE", ".exe")


def our_tables():
    out = []
    files = sorted(glob.glob(os.path.join(ROOT, "core", "src", "*.cpp")) +
                   glob.glob(os.path.join(ROOT, "core", "include", "requiem", "*.h")))
    for path in files:
        src = open(path, encoding="utf-8").read()
        code = COMMENT.sub(lambda m: re.sub(r"[^\n]", " ", m.group(0)), src)
        for m in DECL.finditer(code):
            i, depth = m.end() - 1, 0
            while i < len(code):
                if code[i] == "{":
                    depth += 1
                elif code[i] == "}":
                    depth -= 1
                    if depth == 0:
                        break
                i += 1
            body = code[m.end() - 1:i + 1]
            # Only tables made of plain numbers (and braces): skip names, strings, maths.
            rest = NUM.sub(" ", body)
            if re.search(r"[A-Za-z_\"'.]", rest):
                continue
            vals = [(-1 if sign else 1) * (int(n, 16) if n[:2].lower() == "0x" else int(n, 10))
                    for sign, n in NUM.findall(body)]
            if len(vals) < 6 or len(set(vals)) < 3:
                continue  # too short or too plain to identify
            out.append({
                "file": os.path.relpath(path, ROOT),
                "line": code[:m.start()].count("\n") + 1,
                "name": m.group(2),
                "type": m.group(1).strip(),
                "values": vals,
            })
    return out


def encodings(vals):
    lo, hi = min(vals), max(vals)
    if 0 <= lo and hi <= 0xFF:
        yield "u8", bytes(vals)
    if -0x80 <= lo and hi <= 0x7F and lo < 0:
        yield "s8", struct.pack(f"<{len(vals)}b", *vals)
    if -0x8000 <= lo and hi <= 0xFFFF:
        yield "16", struct.pack(f"<{len(vals)}H", *[v & 0xFFFF for v in vals])
    if -0x80000000 <= lo and hi <= 0xFFFFFFFF:
        yield "32", struct.pack(f"<{len(vals)}I", *[v & 0xFFFFFFFF for v in vals])


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("disc")
    ap.add_argument("--json")
    a = ap.parse_args()
    blobs = []
    for root, _, files in os.walk(a.disc):
        for f in files:
            if f.endswith(FILE_TYPES) or f.startswith("SLUS"):
                p = os.path.join(root, f)
                blobs.append((os.path.relpath(p, a.disc), open(p, "rb").read()))
    if not blobs:
        sys.exit("no program or data files found in " + a.disc)
    tables = our_tables()
    found = 0
    for t in tables:
        hits = []
        for enc, pattern in encodings(t["values"]):
            if len(pattern) < 8:
                continue
            for name, data in blobs:
                at = data.find(pattern)
                while at >= 0 and len(hits) < 6:
                    hits.append({"disc_file": name, "offset": at, "encoding": enc})
                    at = data.find(pattern, at + 1)
            if hits:
                break  # the narrowest encoding that matches
        t["found"] = hits
        found += bool(hits)
        where = ", ".join(f'{h["disc_file"]}@0x{h["offset"]:X}' for h in hits[:3]) + (" ..." if len(hits) > 3 else "")
        print(f'{"FOUND" if hits else "     "}  {t["file"]}:{t["line"]} {t["name"]} '
              f'({len(t["values"])} values{", " + hits[0]["encoding"] if hits else ""}) {where}')
    print(f"\n{found} of {len(tables)} numeric tables found on the disc")
    if a.json:
        for t in tables:
            del t["values"]
        with open(a.json, "w") as f:
            json.dump(tables, f, indent=1)


if __name__ == "__main__":
    main()
