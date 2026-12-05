#!/usr/bin/env python3
"""Compare a movement trace recorded from the original game against our engine.

Takes a CSV from tools/bizhawk/sotn_trace.lua, replays its button presses in
our engine on a long flat floor, and checks every frame: velocity, movement
since the start, facing and state. Prints the first frame where they differ,
with the surrounding frames, so the rule that's off can be tracked down.

    tools/compare_trace.py sotn_trace.csv
    tools/compare_trace.py sotn_trace.csv --start 120 --end 400   # a slice, by row
    tools/compare_trace.py sotn_trace.csv --auto                  # find standing segments

The recorded segment must start with Alucard standing still on flat ground,
and should stay on flat ground with no walls (the comparison room is flat).
"""
import argparse
import csv
import pathlib
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent

# PlayStation pad bits (as stored in the game's padPressed) -> our button names.
PAD = {0x8000: "LEFT", 0x2000: "RIGHT", 0x1000: "UP", 0x4000: "DOWN",
       0x0040: "JUMP", 0x0080: "ATTACK", 0x0010: "BACKDASH", 0x0800: "START"}
STEPS = {0: "STAND", 1: "WALK", 2: "CROUCH", 3: "FALL", 4: "JUMP", 8: "HIGHJUMP"}
MODELLED_STEPS = set(STEPS)
SETTLE = 10  # frames our engine needs to land after spawning


def fx(v):
    return f"{v / 65536:+.4f}"


def buttons(pad):
    names = [name for bit, name in PAD.items() if pad & bit]
    return "+".join(names) if names else "NONE"


def load_original(path):
    with open(path, newline="") as f:
        rows = [{k: int(v) for k, v in r.items()} for r in csv.DictReader(f)]
    if not rows:
        sys.exit(f"{path} has no frames")
    return rows


def standing_segments(rows, min_len=30):
    """Ranges that start standing still on the ground and stay away from walls
    and from moves our engine doesn't model yet (steps above jump)."""
    def still(r):
        return r["step"] == 0 and r["vx"] == 0 and r["vy"] == 0 and r["vram_flag"] & 1

    out, i = [], 0
    while i < len(rows):
        if not still(rows[i]):
            i += 1
            continue
        j, moved = i, False
        while j + 1 < len(rows):
            r = rows[j + 1]
            if r["step"] not in MODELLED_STEPS or r["vram_flag"] & 0xC:  # other moves, or touching a wall
                break
            if moved and still(r):
                break
            moved |= not still(r)
            j += 1
        if moved and j - i >= min_len:
            out.append((i, j))
        i = j + 1
    return out


def run_engine(script_lines, headless, workdir):
    script = pathlib.Path(workdir) / "replay.txt"
    script.write_text("\n".join(script_lines) + "\n")
    out_csv = pathlib.Path(workdir) / "ours.csv"
    subprocess.run([str(headless), "--content", str(ROOT / "content"), "--room", "flat_compare.txt",
                    "--script", str(script), "--csv", str(out_csv)], check=True, stdout=subprocess.DEVNULL)
    with open(out_csv, newline="") as f:
        return list(csv.DictReader(f))


def compare(orig, headless, show=6):
    # Start our engine standing still, facing the same way.
    # Buttons already held at the start (e.g. jump still down from an earlier
    # jump) are held through the settle frames too, so they don't count as
    # fresh presses. Directions are left out: holding one would start a walk.
    first = orig[0]
    hold = [n for n in buttons(first["pad"] & ~0xA000).split("+") if n != "NONE"]
    def with_hold(names):
        names = [n for n in names if n != "NONE"] + hold
        return "+".join(dict.fromkeys(names)) or "NONE"
    lines = [f"{SETTLE} {with_hold([])}"]
    if first["facing_left"]:
        # turn around in place, then settle
        lines = [f"{SETTLE - 1} {with_hold([])}", f"1 {with_hold(['LEFT'])}", f"2 {with_hold([])}"]
    settle = sum(int(l.split()[0]) for l in lines)
    # Run-length encode the recorded buttons from frame 1 on (frame 0 is the reference pose).
    seq = [buttons(r["pad"]) for r in orig[1:]]
    i = 0
    while i < len(seq):
        j = i
        while j < len(seq) and seq[j] == seq[i]:
            j += 1
        lines.append(f"{j - i} {seq[i]}")
        i = j

    with tempfile.TemporaryDirectory() as tmp:
        ours = run_engine(lines, headless, tmp)
    ours = ours[settle - 1:]  # row matching the original's frame 0

    ox0, oy0 = orig[0]["x"], orig[0]["y"]
    ux0, uy0 = int(ours[0]["x"]), int(ours[0]["y"])
    bad = None
    for k in range(1, min(len(orig), len(ours))):
        o, u = orig[k], ours[k]
        checks = {
            "vx": (o["vx"], int(u["vx"])),
            "vy": (o["vy"], int(u["vy"])),
            "dx": (o["x"] - ox0, int(u["x"]) - ux0),
            "dy": (o["y"] - oy0, int(u["y"]) - uy0),
            "facing": (o["facing_left"], int(u["facing_left"])),
            "state": (STEPS.get(o["step"], f"step{o['step']}"), u["state"]),
            # Sub-state numbers match the original's, except the purely visual
            # "looking up" stand (1), which we don't model.
            "sub": (0 if (o["step"] == 0 and o["step_s"] == 1) else o["step_s"], int(u["sub"])),
        }
        diffs = [name for name, (a, b) in checks.items() if a != b]
        if diffs:
            bad = (k, diffs)
            break

    n = min(len(orig), len(ours))
    if bad is None:
        print(f"MATCH: {n - 1} frames identical (velocity, position, facing, state).")
        return True

    k, diffs = bad
    print(f"DIFFERENT at frame {k} of {n - 1}: {', '.join(diffs)}\n")
    print(f"{'frame':>5}  {'buttons':<14} {'':>4} {'vx':>9} {'vy':>9} {'dx':>10} {'dy':>10}  state")
    for j in range(max(1, k - show), min(n, k + 3)):
        o, u = orig[j], ours[j]
        mark = ">>" if j == k else "  "
        print(f"{mark}{j:>3}  {buttons(o['pad']):<14} orig {fx(o['vx']):>9} {fx(o['vy']):>9} "
              f"{fx(o['x'] - ox0):>10} {fx(o['y'] - oy0):>10}  {STEPS.get(o['step'], o['step'])}/{o['step_s']}")
        print(f"{'':>5}  {'':<14} ours {fx(int(u['vx'])):>9} {fx(int(u['vy'])):>9} "
              f"{fx(int(u['x']) - ux0):>10} {fx(int(u['y']) - uy0):>10}  {u['state']}")
    return False


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("trace")
    ap.add_argument("--start", type=int, default=0, help="first row to use (must be standing still)")
    ap.add_argument("--end", type=int, default=None, help="last row to use")
    ap.add_argument("--auto", action="store_true", help="list segments that start standing still, and compare each")
    ap.add_argument("--headless", default=str(ROOT / "build/platform/headless/requiem_headless"))
    a = ap.parse_args()

    rows = load_original(a.trace)
    if a.auto:
        segs = standing_segments(rows)
        print(f"{len(segs)} segment(s) starting from a standstill")
        ok = True
        for s, e in segs:
            print(f"\n--- rows {s}..{e}")
            ok &= compare(rows[s:e + 1], a.headless)
        sys.exit(0 if ok else 1)

    seg = rows[a.start:(a.end + 1) if a.end is not None else None]
    r0 = seg[0]
    if not (r0["step"] == 0 and r0["vx"] == 0 and r0["vy"] == 0):
        print("warning: the segment doesn't start standing still; results may be offset", file=sys.stderr)
    sys.exit(0 if compare(seg, a.headless) else 1)


if __name__ == "__main__":
    main()
