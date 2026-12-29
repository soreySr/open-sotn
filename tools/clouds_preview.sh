#!/bin/bash
# The clouds of the opening and of the first castle room in a wide picture, as
# they were widened before and as they are now, side by side in one PNG.
#
#   bash tools/clouds_preview.sh [DISC.cue]
#
# It needs an imported disc: the test play's cache (tools/test_play.sh) or the
# one REQUIEM_DISC_CACHE names; with a .cue it imports the disc there first.
# The picture shows the game's art, so it goes outside this folder:
# ~/Documents/Requiem-assets/screens/clouds-preview.png
set -u
ROOT=$(cd "$(dirname "$0")/.." && pwd)
ASSETS=${REQUIEM_ASSETS:-$HOME/Documents/Requiem-assets}
CACHE=${REQUIEM_DISC_CACHE:-$ASSETS/test-play-cache}
OUT=$ASSETS/screens/clouds-preview.png
BUILD=${REQUIEM_BUILD:-$ROOT/build-play}
JOBS=$( (sysctl -n hw.ncpu || nproc) 2>/dev/null | head -1)

cmake -S "$ROOT" -B "$BUILD" -DCMAKE_BUILD_TYPE=Release -DREQUIEM_BUILD_SDL=OFF > /dev/null || exit 2
cmake --build "$BUILD" -j "${JOBS:-4}" --target requiem_headless requiem_disc 2>&1 | grep -E "error|\*\*\*"
[ "${PIPESTATUS[0]}" -ne 0 ] && { echo "The build failed." >&2; exit 2; }
if [ $# -ge 1 ]; then
  "$BUILD/platform/headless/requiem_disc" import "$1" "$CACHE" || exit 2
fi
if [ ! -d "$CACHE/packs" ]; then
  echo "No imported disc in $CACHE: name your disc's .cue file to import it." >&2
  exit 2
fi
"$BUILD/platform/headless/requiem_headless" --packs "$CACHE/packs" --clouds "$OUT" || exit 1
