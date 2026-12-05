#!/bin/bash
# Checks that pictures never change gameplay: runs every room of the disc
# cache's packs twice, once with art and once with --standins (no pictures),
# and compares the final state hashes. Any DIFF means some gameplay reads
# picture data it should get from tables instead.
#
#   tools/standin_sweep.sh HEADLESS_BINARY DISC_CACHE [SCRIPT]
#
# SCRIPT defaults to tests/scripts/sweep.txt (20 s of running, jumping and
# attacking); tests/scripts/sweep_idle.txt (a minute of mostly standing)
# gives enemies time to attack.
H=${1:?usage: tools/standin_sweep.sh HEADLESS_BINARY DISC_CACHE [SCRIPT]}
A=${2:?usage: tools/standin_sweep.sh HEADLESS_BINARY DISC_CACHE [SCRIPT]}
S=${3:-$(cd "$(dirname "$0")/.." && pwd)/tests/scripts/sweep.txt}
n=0; diffs=0; fails=0
for f in "$A"/packs/*/rooms/*.json; do
  r=$(basename "$f" .json); n=$((n + 1))
  a=$("$H" --packs "$A/packs" --room "$r" --script "$S" 2>&1 | grep -o 'hash [0-9a-f]*' | tail -1)
  b=$("$H" --standins --packs "$A/packs" --room "$r" --script "$S" 2>&1 | grep -o 'hash [0-9a-f]*' | tail -1)
  if [ -z "$a" ]; then fails=$((fails + 1)); echo "FAILED $r"; continue; fi
  [ "$a" != "$b" ] && diffs=$((diffs + 1)) && echo "DIFF $r"
done
echo "rooms: $n, differences: $diffs, failed: $fails"
[ $diffs -eq 0 ] && [ $fails -eq 0 ]
