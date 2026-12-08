# Baseline (Phase 0, Dec 5 2026)

Headless build (`-DREQUIEM_BUILD_SDL=OFF`), Release, no game assets present.
Core tests: all passed. ctest: 2/2 passed.

`requiem_headless --room <room> --script tests/scripts/tour.txt --check-determinism`

| room | final hash |
|---|---|
| test_hall.txt | 57869c9b031b394b |
| combat_test.txt | 20aeb982dc409fe6 |
| slopes.txt | 74c0a14a2ac5e81f |
| hazards.txt | 74ff06742096b755 |
| `--packs content/packs` | a272415aa8339b1a |

Refactors that only change how assets are found (Phase 1) must keep these hashes.

## Regression scenarios (Phase 1, Dec 5 2026)

`tools/regression.sh <requiem_headless> <disc cache>`, run on the Mac's Linux
VM (headless built with `c++ -O2`). The disc scenarios need a disc cache. Phase 1
(layers, pack media keys, no hard-coded paths) kept every line identical.

Step 5 (Dec 5 2026): the disc cache is now the importer's
(`requiem_disc import CUE ~/Documents/Requiem-assets/disc-cache`), and the
`world` scenario (a folder of the retired converters' `.room` files) is gone.
Every remaining line is unchanged.

Marble Gallery (Dec 6 2026): adding no0's 33 rooms to the world moves every
room's place in the world list ("no0" sorts before "no3"), and the state hash
mixes in that index, so the disc scenarios' hashes change. Nothing else does:
every frame hash is the same, the tour's per-frame player trace (`--csv`) is
identical with and without no0, and a cache imported without no0 still gives
the old lines exactly.

The Center (Dec 7 2026): adding cen's 3 rooms moves every room's place in
the world list again ("cen" sorts first), so the same five state hashes
change. Every frame hash is the same, and a copy of the cache with the
Center's rooms and stage entry taken out gives the previous lines exactly.

The Doppelganger's boss room (Dec 7 2026): adding bo4's room ("bo4" sorts
first) moves every room's place again, so the same five state hashes
change. Every frame hash is the same, and a copy of the cache with bo4's
room, its stage entry and the Outer Wall's two boss teleports taken out
gives the previous lines exactly.

The Long Library (Dec 7 2026): adding lib's 15 rooms ("lib" sorts before
the no stages) moves every room's place again, so the same five state
hashes change. Every frame hash is the same, and a cache imported without
"lib" in rooms.json gives the previous lines exactly.

The Lesser Demon's fight (Dec 8 2026): the game's state hash now takes in
the fight's state, so every state hash changes. Every frame hash is the
same, and the same build without that one term gives the previous lines
exactly.

```
hall: hash 4ec3854fd46d09eb frames:d84f219e7a377bf8 n=22
packs_repo: hash 6a52b999052c2dba frames:0c9f26abbe74bb45 n=22
no_disc: hash 4ec3854fd46d09eb frames:d84f219e7a377bf8 n=22
packs_disc: hash 8acbd774d0bc6a4e frames:705b65cd6d74b83b n=22
packs_disc_r5: hash c6f65e94967a2869 frames:efd1b3da0a3f27c3 n=22
front: hash 357b0b880b7b37e8 frames:a0e5de8ea0d25f22 n=22
layered: hash 5635cec7f248cc6b frames:ea041062ffe67e48 n=22
default_layers: hash 357b0b880b7b37e8 frames:a0e5de8ea0d25f22 n=22
```
