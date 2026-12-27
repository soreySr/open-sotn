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
# gives enemies time to attack. Rooms run side by side, JOBS at once (half
# the machine's cores unless set).
if [ "$1" = --one ]; then  # one room: HEADLESS_BINARY DISC_CACHE SCRIPT ROOM_FILE
  r=$(basename "$5" .json)
  a=$("$2" --packs "$3/packs" --room "$r" --script "$4" 2>&1 | grep -o 'hash [0-9a-f]*' | tail -1)
  b=$("$2" --standins --packs "$3/packs" --room "$r" --script "$4" 2>&1 | grep -o 'hash [0-9a-f]*' | tail -1)
  if [ -z "$a" ]; then echo "FAILED $r"; elif [ "$a" != "$b" ]; then echo "DIFF $r"; else echo "ok $r"; fi
  exit 0
fi
H=${1:?usage: tools/standin_sweep.sh HEADLESS_BINARY DISC_CACHE [SCRIPT]}
A=${2:?usage: tools/standin_sweep.sh HEADLESS_BINARY DISC_CACHE [SCRIPT]}
S=${3:-$(cd "$(dirname "$0")/.." && pwd)/tests/scripts/sweep.txt}
cores=$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 2)
JOBS=${JOBS:-$(((cores + 1) / 2))}
out=$(printf '%s\0' "$A"/packs/*/rooms/*.json | xargs -0 -n 1 -P "$JOBS" bash "$0" --one "$H" "$A" "$S")
printf '%s\n' "$out" | grep -v '^ok ' | sort
n=$(printf '%s\n' "$out" | grep -c .)
diffs=$(printf '%s\n' "$out" | grep -c '^DIFF ')
fails=$(printf '%s\n' "$out" | grep -c '^FAILED ')
echo "rooms: $n, differences: $diffs, failed: $fails"
[ "$diffs" -eq 0 ] && [ "$fails" -eq 0 ]
