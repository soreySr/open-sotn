#!/bin/bash
# Runs the headless regression scenarios and prints, for each, the final
# state hash and a hash of every 25th rendered frame. Compare the output with
# docs/BASELINE.md (Alucard has the testing relics, --relics, as when those
# lines were made): a change that only moves where assets are found must not
# change any line. The debug info is drawn over the pictures (--debug-info), as
# it was when they were made; the game itself has it off since Dec 29 2026.
#
#   tools/regression.sh HEADLESS_BINARY [DISC_CACHE]
#
# DISC_CACHE (default $REQUIEM_DISC_CACHE) is a disc cache folder (holding
# packs/), as the importer makes it (requiem_disc import CUE DIR). Without one, only the no-asset scenarios run. Frames go to a
# temporary folder outside the project, since they may show game art.
H=${1:?usage: tools/regression.sh HEADLESS_BINARY [DISC_CACHE]}
A=${2:-$REQUIEM_DISC_CACHE}
R=$(cd "$(dirname "$0")/.." && pwd)
S=$R/tests/scripts/tour.txt
T=$(mktemp -d)
run() {
  name=$1; shift; d=$T/$name; mkdir -p $d
  h=$("$H" "$@" --relics --debug-info --script $S --dump-every 25 --out $d 2>&1 | grep -o 'hash [0-9a-f]*' | tail -1)
  f=$(cat $d/*.png 2>/dev/null | md5sum | cut -c1-16)
  echo "$name: $h frames:$f n=$(ls $d | wc -l | tr -d ' ')"
}
run hall --room test_hall.txt
run packs_repo --packs $R/content/packs
run no_disc --layers
if [ -n "$A" ]; then
  mkdir -p $T/saves1 $T/saves2
  run packs_disc --packs $A/packs
  run packs_disc_r5 --packs $A/packs --room no3_05
  run front --packs $A/packs --front-end $T/saves1 --menu $(ls $A/packs/*/menu/menu.rqmn | head -1)
  run layered --packs $A/packs --packs $R/content/packs --room annex_hall
  run default_layers --disc-cache $A --front-end $T/saves2
fi
rm -rf $T
