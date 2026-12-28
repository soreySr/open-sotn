#!/usr/bin/env python3
"""List every sound effect the engine plays, by name, with what your disc's
effect table makes of it, to check that the right sounds are wired up.

    tools/check_sfx.py <audio dir>
    tools/check_sfx.py ~/Documents/Requiem-assets/disc-cache/packs/disc/audio

It reads the names the engine uses (sfx::NAME in core/) and their numbers
(core/include/requiem/sfx_ids.h, from tools/gen_sfx_ids.py), then for each:
the bank, program, note, tone and volume it plays, or the script's notes
for "bank 9" effects, and whether the bank it needs was converted. A name
used in the engine but missing from sfx_ids.h is an error; so is an effect
whose bank or script isn't there.
"""
import glob
import json
import os
import re
import sys

BANKS = {0: "SD_COMMON", 1: "SD_ALK", 3: "SD_ZK<stage>"}


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    audio = os.path.expanduser(sys.argv[1])
    root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
    ids = {}
    for m in re.finditer(r"^\s*([A-Z0-9_]+) = (0x[0-9a-fA-F]+),", open(os.path.join(root, "core", "include", "requiem",
                                                                                     "sfx_ids.h")).read(), re.M):
        ids[m.group(1)] = int(m.group(2), 16)
    used = {}
    for path in glob.glob(os.path.join(root, "core", "**", "*.*"), recursive=True):
        if not path.endswith((".cpp", ".h")) or path.endswith("sfx_ids.h"):
            continue
        for m in re.finditer(r"sfx::([A-Z0-9_]+)", open(path, encoding="utf-8").read()):
            used.setdefault(m.group(1), set()).add(os.path.relpath(path, root))
    # And those each stage's breakables break with, by number.
    names = {number: name for name, number in ids.items()}
    extras = json.load(open(os.path.join(root, "content", "importer", "stage_data.json")))["breakable_extras"]
    for stage, kinds in extras.items():
        for kind in kinds.values():
            for number in (int(str(kind[k]), 0) for k in ("sound", "burst") if k in kind):
                if number:
                    used.setdefault(names.get(number, hex(number)), set()).add(f"stage_data.json ({stage})")
    table = {e["id"]: e for e in json.load(open(os.path.join(audio, "sfx.json")))}
    scripts = {}
    if os.path.exists(os.path.join(audio, "scripts.txt")):
        for line in open(os.path.join(audio, "scripts.txt")):
            w = line.split()
            if w and w[0] == "script":
                scripts[int(w[1])] = [tuple(int(x) for x in w[2 + 6 * k:8 + 6 * k]) for k in range((len(w) - 2) // 6)]
    banks = {os.path.basename(d) for d in glob.glob(os.path.join(audio, "SD_*"))}
    errors = 0
    for name in sorted(used, key=lambda n: ids.get(n, 0)):
        if name not in ids:
            print(f"{name}: not an effect name (sfx_ids.h)")
            errors += 1
            continue
        e = table.get(ids[name])
        where = ", ".join(sorted(used[name]))
        if not e:
            print(f"{ids[name]:#x} {name}: not in the table ({where})")
            errors += 1
            continue
        if e["bank"] == 9:
            steps = scripts.get(e["program"] + 1)
            desc = ("script %d: " % (e["program"] + 1)) + (
                " | ".join("b%d p%d n%d t%d v%d w%d" % s for s in steps) if steps else "MISSING")
            if not steps:
                errors += 1
        else:
            bank = BANKS.get(e["bank"], f"bank {e['bank']}")
            ok = bank.startswith("SD_ZK") or bank in banks
            desc = f"{bank} program {e['program']} tone {e['tone']} note {e['note']}" + ("" if ok else " (bank not converted)")
            errors += not ok
        print(f"{ids[name]:#x} {name:28s} vol {e['volume']:3d} mode {e['mode']} pri {e['extra']:3d}  {desc}   [{where}]")
    print(f"{len(used)} effects used, {errors} problem(s)")
    sys.exit(1 if errors else 0)


if __name__ == "__main__":
    main()
