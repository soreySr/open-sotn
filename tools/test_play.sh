#!/bin/bash
# The whole test play in one command: builds, imports the disc if it is named,
# runs the tests, then the test player: a shorter first pass, and the full one.
#
#   bash tools/test_play.sh [DISC.cue]
#
# The import goes to a folder of its own, ~/Documents/Requiem-assets/
# test-play-cache, so that the game's own stays as it is (REQUIEM_DISC_CACHE
# says otherwise), the reports and pictures to
# ~/Documents/Requiem-assets/screens/test-play: outside this folder, since the
# pictures show the game's art. PLAY_QUICK=1 stops after the first pass.
# It can take an hour: set the computer not to sleep meanwhile.
# It ends with 0 when no faults were found, 1 when some were (they are in the
# report), and more when it couldn't run.
set -u
ROOT=$(cd "$(dirname "$0")/.." && pwd)
ASSETS=${REQUIEM_ASSETS:-$HOME/Documents/Requiem-assets}
CACHE=${REQUIEM_DISC_CACHE:-$ASSETS/test-play-cache}
OUT=$ASSETS/screens/test-play
BUILD=${REQUIEM_BUILD:-$ROOT/build-play}
JOBS=$( (sysctl -n hw.ncpu || nproc) 2>/dev/null | head -1)

echo "== Building"
cmake -S "$ROOT" -B "$BUILD" -DCMAKE_BUILD_TYPE=Release -DREQUIEM_BUILD_SDL=OFF > /dev/null || exit 2
cmake --build "$BUILD" -j "${JOBS:-4}" 2>&1 | grep -E "error|\*\*\*"
[ "${PIPESTATUS[0]}" -ne 0 ] && { echo "The build failed." >&2; exit 2; }
H=$BUILD/platform/headless/requiem_headless

# The Northern Channel's pictures aren't kept in git: drawn here if missing.
if [ ! -d "$ROOT/content/packs/northern-channel/sprites" ]; then
  python3 "$ROOT/tools/northern_channel.py" > /dev/null || echo "The Northern Channel's pictures couldn't be drawn: the report will miss them." >&2
fi

if [ $# -ge 1 ]; then
  echo "== Importing the disc into $CACHE"
  "$BUILD/platform/headless/requiem_disc" import "$1" "$CACHE" || exit 2
fi
if [ ! -d "$CACHE/packs" ]; then
  echo "No imported disc in $CACHE: name your disc's .cue file to import it." >&2
  exit 2
fi
mkdir -p "$OUT"

# The Northern Channel's door is cut into the trapdoor shaft of both visits to
# the entrance with the same tiles: this says whether the disc's two agree.
echo "== The trapdoor's rooms, first visit and later"
python3 - "$CACHE/packs" <<'PY' | tee "$OUT/trapdoor.txt"
import json, pathlib, sys
root = pathlib.Path(sys.argv[1])
for n in ("00", "01"):
    a, b = (next(iter(root.glob(f"*/rooms/{s}_{n}.json")), None) for s in ("no3", "np3"))
    if not (a and b):
        print(f"room {n}: missing"); continue
    a, b = json.loads(a.read_text()), json.loads(b.read_text())
    for key, x, y in (("walls", a.get("codes"), b.get("codes")), ("front tiles", a.get("fg", {}).get("rows"), b.get("fg", {}).get("rows")),
                      ("back tiles", a.get("bg", {}).get("rows"), b.get("bg", {}).get("rows"))):
        rows = [i for i, (p, q) in enumerate(zip(x or [], y or [])) if p != q]
        print(f"room {n}: {key} " + ("the same" if x == y else f"differ in rows {rows}"))
    for s, r in (("first", a), ("later", b)):
        names = {t["name"] for t in r.get("swaps", [])}
        print(f"room {n}, {s}: trapdoor " + ("there" if any(o["name"] == "trapdoor" for o in r.get("objects", [])) else "not placed") +
              ", its tiles " + ("there" if {"trap_floor", "trap_door"} <= names else "missing"))
PY

echo "== The tests, with the disc's numbers"
TABLES=$(ls "$CACHE"/packs/*/tables.json 2>/dev/null | head -1)
(cd "$BUILD" && REQUIEM_TABLES="$TABLES" ctest -j "${JOBS:-4}" 2>&1 | tail -8) | tee "$OUT/tests.txt"

echo "== First pass"
"$H" --disc-cache "$CACHE" --play-quick "$OUT/first"
RESULT=$?
[ "$RESULT" -gt 1 ] && exit "$RESULT"
sed -n 1,40p "$OUT/first/report.txt"
[ -n "${PLAY_QUICK:-}" ] && exit "$RESULT"

echo "== Full pass"
"$H" --disc-cache "$CACHE" --play "$OUT/full"
RESULT=$?
echo "The reports: $OUT/first/report.txt and $OUT/full/report.txt"
echo "What the route did, step by step: $OUT/full/route.txt"
exit $RESULT
