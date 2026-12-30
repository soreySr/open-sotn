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

Scylla's rooms (Dec 27 2026): adding bo3's 4 rooms ("bo3" sorts first) moves
every room's place again, so the same five state hashes change. Every frame
hash is the same, and a copy of the cache with bo3's rooms, its stage entry
and the caverns' boss teleport taken out gives the previous lines exactly.

The first meeting with Maria (Dec 27 2026): adding mar's room ("mar" sorts
before the no stages) moves every room's place again, so the disc
scenarios' state hashes change. Every frame hash is the same, and a cache
imported without "mar" in rooms.json gives the previous lines exactly.

The Succubus's nightmare (Dec 27 2026): adding dre's 2 rooms ("dre" sorts
before the lib and no stages) moves every room's place again, so the disc
scenarios' state hashes change. Every frame hash is the same, and a copy of
the cache with dre's rooms and its stage entry taken out gives the previous
lines exactly.

The Royal Chapel, the Castle Keep and their bosses' rooms (Dec 27 2026):
adding dai's 22 rooms, top's 13, bo5's and bo6's moves every room's place
again, so the disc scenarios' state hashes change. Every frame hash is the
same, and the previous cache (without those stages) gives the previous lines
exactly with this build.

The Abandoned Mine, the Catacombs and their bosses' rooms (Dec 27 2026):
adding chi's and cat's rooms and bo7's and bo1's moves every room's place
again, so the disc scenarios' state hashes change. Every frame hash is the
same, and the previous cache (without those stages) gives the previous lines
exactly with this build.

The warp rooms (Dec 27 2026): adding wrp's 10 rooms moves the place of the
rooms packed after the disc's, so the `layered` scenario's state hash
changes. Its frame hash is the same, and the previous cache (without wrp)
gives the previous lines exactly with this build.

Weapons, moves and spells (Dec 27 2026, importer 36): every line is unchanged.

Olrox's Quarters, the Colosseum and their bosses' rooms (Dec 28 2026, importer
37): adding no2's and are's rooms, bo0's and bo2's moves every room's place
again, so the disc scenarios' state hashes change. Every frame hash is the
same, and the previous cache (without those stages) gives the previous lines
exactly with this build.

The castle map's hidden ways and the lift cage's roof (Dec 28 2026, importer
38): every line is unchanged.

The familiars (Dec 28 2026, importer 39): every line is unchanged.

Items, relics and equipment (Dec 28 2026, importer 40): every state hash is
unchanged. The frame hashes of the three scenarios with the disc's Alucard
change, and only on him: his colours are live, so the outline glows red as in
the original (palette program 0x17) and the Twilight Cloak's lining pulses.
In the very first frame, before that program has run, the outline is
see-through. The other pictures are the same pixel for pixel (checked against
a build of the commit before, for packs_disc).

The Doppelganger's look, blades, death and room (Dec 28 2026, importer 41):
every line is unchanged (none of the scenarios goes into his room).

The rough visuals (Dec 28 2026, importer 42): every state hash is unchanged.
The frame hashes of the four scenarios with the disc's Alucard change: the
copies fading behind him, the dust at his feet and the HUD's colours (from what was changed; the
pictures were not compared pixel by pixel this time).

No test relics, his death, being flung (Dec 28 2026): the state hash takes in
which relics have been found, and a new game now has none, so
`tools/regression.sh` runs every scenario with `--relics` (the set they had
before). With it `hall`, `packs_repo` and `no_disc` are unchanged, state and
frames; the five that need a disc cache haven't been run yet. The table at the
top of this file is without `--relics` and older still.

The chapel's glass and bells (Dec 28 2026, importer 43): no scenario goes into
the chapel. `hall`, `packs_repo` and `no_disc` are unchanged; the rest haven't
been run yet.

The castle map (Dec 28 2026, importer 49): `hall`, `packs_repo` and `no_disc`
are unchanged. The disc scenarios haven't been run: those that begin among the
trees (no3_18) should change their state hash only, since that room is no
longer marked on the map.

```
hall: hash ef278c158e382c8b frames:d84f219e7a377bf8 n=22
packs_repo: hash c912051ca8c7ce5a frames:bab9095fe510494e n=22
no_disc: hash ef278c158e382c8b frames:d84f219e7a377bf8 n=22
packs_disc: hash 014e903dd66998c3 frames:9b285b4f8430e745 n=22
packs_disc_r5: hash 062b20b0fc3e7412 frames:52d7ae14d03629e6 n=22
front: hash fb1389fd6a05d5e9 frames:627bb6b0489b9a9c n=22
layered: hash 0a0b4ff4e4f78c25 frames:46a2b8a47a147240 n=22
default_layers: hash fb1389fd6a05d5e9 frames:627bb6b0489b9a9c n=22
```

Black above and below the picture (Dec 29 2026, importer 61): every picture
changes, no state does. With it:

```
hall: hash ef278c158e382c8b frames:e641c2b66f92f7f9 n=22
packs_repo: hash c912051ca8c7ce5a frames:4a79796344da3798 n=22
no_disc: hash ef278c158e382c8b frames:e641c2b66f92f7f9 n=22
```

Bars only where a room ends (Dec 29 2026, importer 61): pictures change, no state
does. With it:

```
hall: hash ef278c158e382c8b frames:718bc542120f1172 n=22
packs_repo: hash c912051ca8c7ce5a frames:6b0b9190f39e963b n=22
no_disc: hash ef278c158e382c8b frames:718bc542120f1172 n=22
```

The numbers of blows and cures (Dec 30 2026, before importer 64): pictures change wherever one
shows (`packs_repo`, and the disc's scenarios), no state does. `hall` and `no_disc` are the same.
