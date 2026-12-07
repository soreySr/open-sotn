# The Northern Channel (original stage `nch`)

An original stage, not in the original game: a gothic aqueduct under the
Castle Entrance that carries water through a maze of corridors, shafts and
flooded halls. It is the content pack `content/packs/northern-channel`
(original work only). Its rooms are built by `tools/northern_channel.py`:
edit the plans there and run it again (it also checks that every doorway
meets an opening on the other side).

## The way in

The pack makes the Castle Entrance's trapdoor (no3_00) open from the start
(`"trapdoor_open"`). Below it, the trapdoor shaft (no3_01) drops to the
unused save room on its right. The pack cuts an opening in the shaft's left
wall across from it (`"room_edits"`: tiles 0-4, rows 24-27), and leaving
through it enters the Northern Channel (a teleport added to no3's,
`"add_teleports"`). Its first room leads back the same way.

## Height

The owner's rule: the stage stays low, since the castle's ground level
(the Castle Entrance's rooms at map rows 38-40) is close above it. Only the
way in reaches row 42 (level with the unused save room); everything else is
at row 45 or below, under the entrance's underground passage (row 44).
Keep new rooms at row 45 or lower.

## Map (map squares; T0 the trapdoor room, S1 the shaft, SV the save room)

The stage runs west from the shaft (the owner's choice: other stages will
take the ground to the east), past the left edge of the original castle
map, so most of its squares have negative x. `tools/northern_channel.py`
draws the plans running east and turns them round (`mirror`).

```
38  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  . T0 T0
41  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  . S1  .
42  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  . 00 S1 SV
43  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  . 01  .  .
44  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  . 01  .  .
45  .  .  .  .  .  .  . 09 09 09 07 07 07 07 05  .  .  . 03 03 02 02 02 02 02 02 01  .  .
46 11 10 10 10 10 10 10 09 09 09  .  .  .  . 05 04 04 04 03 03  .  .  .  .  .  .  .  .  .
47  .  .  .  .  .  .  . 09 09 09 08 08 08 08 05 06 06 06 03 03  .  .  .  .  .  .  .  .  .
   -25-24-23-22-21-20-19-18-17-16-15-14-13-12-11-10 -9 -8 -7 -6 -5 -4 -3 -2 -1  0  1  2  3
```

| Room | Name | Backdrop | What it is |
| --- | --- | --- | --- |
| nch_00 | Sluice Gate | wall | In from the shaft; a hole at the far end drops on |
| nch_01 | Overflow Shaft | wall | Three squares down, ledges side to side, a pool at the bottom |
| nch_02 | Upper Aqueduct | arches | A long walkway over the water channel, gaps into it, piers overhead |
| nch_03 | Cistern | arches | Tall hall, ledges down to a door halfway; its bottom square flooded, with a way on under the water |
| nch_04 | Falls Gallery | arches | Platforms over a deep pit (where the waterfalls will go) |
| nch_05 | Lock Tower | wall | The hub: two ways in on the left, the high and low routes out on the right |
| nch_06 | Drowned Passage | wall | Under water from the cistern to the tower, air pockets in the roof |
| nch_07 | High Gallery | arches | The upper route to the reservoir |
| nch_08 | Lower Conduit | wall | The lower route: a half-flooded pipe, a low beam to duck under |
| nch_09 | Reservoir | arches | A great flooded hall, ledges across; in from both routes, out halfway up |
| nch_10 | Long Channel | arches | East along the channel, pits into the water |
| nch_11 | Channel's End | wall | Dead end at the west end for now: the way on is left for later |

## Enemies (all four placed; the three new ones drawn as stand-in shapes)

Four enemies: the original game's merman and three of the stage's own, to
be made new (their art generated, their behaviour written for this
engine). Places are given in each room's tiles (x from the room's left,
y from its top; one tile is 16 px), for the rooms as they are now (running
west). Stats are first guesses, around the Castle Entrance's strength,
to tune in play.

### Merman (the original's)

Lives in the flooded rooms: rises out of the water, spits a fireball at
the walkways, sinks back. Its behaviour and pictures are the original's
(`merman`, `merman2`), so it needs only places. It needs water areas for
the stage first (`alu_water_effect` and the stage's water table), since
it is placed by where the water is.

| Room | Where |
| --- | --- |
| nch_03 Cistern | two in the flooded bottom, under the ledges they leap for: (7, 40) and (15, 36) |
| nch_06 Drowned Passage | one at (30, 9), between the pillars |
| nch_09 Reservoir | three under the surface: (10, 38), (21, 40), (38, 38) |
| nch_08 Lower Conduit | one in the sunken middle at (32, 12) |

### Sluice Wraith

A drowned gatekeeper: a tall, ragged shape of dark water bound in rusted
chains, a lantern-like glow where its face should be.

- **Moves** slowly (about a third of Alucard's walk), floating, and passes
  through walls and floors. It drifts toward Alucard when he is within
  about a screen, and keeps its distance at the edge of its hook's reach.
- **Chain hook:** every 3 seconds or so it raises its arm (a clear half
  second wind-up with a chain rattle), then throws a hook in a straight
  line up to about 8 tiles. If the hook catches Alucard it deals damage
  and pulls him a few tiles toward the wraith over about a third of a
  second, which can drag him off a ledge. Hitting the hook mid-flight
  knocks it back.
- **Touch** hurts, and its body is cold water: no blood, a splash when hit.
- **Stats:** HP 40, attack 14 (touch) / 12 (hook), weak to fire and holy,
  resists water. Not stunned by ordinary hits; it flinches and drifts
  back briefly.
- **Death:** collapses into a splash, the chains clattering to the floor.

**Built (2026-12-06)** as the `sluice_wraith` behaviour (`enemy.cpp`,
namespace `wraith`), defined in this pack's `enemies.json` and drawn as a
stand-in (a dark-blue box with a pale face square; the hook a grey square
on a dotted chain). It drifts after Alucard through walls, staying about 6
tiles off; every 3 seconds, with him within 8 tiles across and 4 up or
down, it rattles, winds up for half a second and throws the hook. A hook
that catches him knocks him toward the wraith instead of away (about 27 px
in a test). Still to do: the hook can't be hit back yet, there is no
chain clatter on death (only a splash and a burst), and the hook's damage
against a starting Alucard is low (1 in a test), so its stats want tuning.

| Room | Where |
| --- | --- |
| nch_02 Upper Aqueduct | two over the walkway: (60, 7) and (24, 7) |
| nch_07 High Gallery | one at (32, 6), between the ledges |
| nch_10 Long Channel | three on the stretches between pits: (73, 7), (41, 7), (25, 7) |

### Gargoyle Spout

A stone gargoyle's head built into the masonry, water streaming from its
mouth. Part of the room more than a creature.

- **Jets:** on a fixed rhythm (on for about 1.5 seconds, off for 2) it
  blasts a jet straight out of its mouth, as far as the next wall or
  floor. The jet hurts and pushes Alucard along it (hard enough to knock
  him off a platform). Before each jet the trickle from its mouth thickens
  for half a second, a warning. Spouts in one room can be set out of step
  with each other (a delay each) so that the way through is a timing
  puzzle.
- **Can't be killed, only broken:** it takes 10 hits (any damage counts as
  one), cracking at 5. Broken, it falls silent for good in that visit and
  the waterfall it fed stops.
- **Facing:** down from a ceiling, or sideways from a wall.
- **Stats:** attack 10 (the jet), no touch damage, no experience; a small
  chance of a heart when broken.

| Room | Where | Facing |
| --- | --- | --- |
| nch_04 Falls Gallery | in the ceiling over the gaps between platforms: (13, 2), (19, 2), (26, 2), (33, 2), each 0.5 s after the one before | down |
| nch_05 Lock Tower | in the walls by the ledges: left wall (1, 18) and (1, 34), right wall (14, 14) and (14, 30) | sideways |
| nch_03 Cistern | one in the left wall at (0, 16), over the ledges | sideways |

**Built (2026-12-07)** as `gargoyle_spout` (a spawn's `params`: 0 down, 1
left, 2 right, plus 4 times a delay in frames). Wall spouts sit one tile
higher than first planned, at sword and chest height over their ledges.
Tested: jets on their beat, the warning trickle, the push off a ledge, 10
hits break it for the visit. A broken spout drops a heart one time in four. Not done: the fed
waterfall.

### Silt Leech

A pale, eel-like crawler the length of Alucard's forearm, slick and
segmented, a round mouth of small teeth. The stage's common enemy.

- **On ceilings and the undersides of ledges** it clings and waits,
  hanging still. When Alucard passes underneath (within about a tile
  either side) it lets go and drops; on the ground it wriggles toward him
  for a few seconds, then burrows into the silt (gone).
- **In water** it swims in short fast darts toward Alucard (a dart, a
  pause, a dart), turning between darts.
- **Bite** on touch.
- **Stats:** HP 8, attack 8, no resistances; dies in one or two hits.
  Common item drop: a heart; rare: a small item to be decided.

| Room | Where |
| --- | --- |
| nch_01 Overflow Shaft | under four of the ledges: (4, 11), (10, 15), (4, 27), (10, 31) |
| nch_05 Lock Tower | under two ledges: (5, 21), (5, 37) |
| nch_08 Lower Conduit | three in the water: (20, 11), (28, 11), (44, 11); two on the beam's underside at (37, 9) and (38, 9) |
| nch_09 Reservoir | under ledges: (11, 19), (27, 19), (11, 26); two in the water at (16, 38) and (34, 38) |
| nch_06 Drowned Passage | three in the water: (16, 9), (22, 9), (40, 9) |

**Built (2026-12-07)** as `silt_leech`. Tested: hangs, drops when Alucard
passes under, crawls after him, bites, burrows after about 3 seconds. In the
Drowned Passage the leeches dart through the water after him, bite, and
stay in the water.

### Spread through the level

The first rooms stay quiet (the sluice gate has nothing), then each kind
is introduced on its own before they mix: leeches in the shaft, wraiths on
the aqueduct, the merman in the cistern, spouts in the falls gallery, and
all four together in the lock tower, the lower conduit and the reservoir.

## Not done yet

- **Tile art.** First pass done (2026-12-07): `tools/nch_art.py` draws the
  stage's tiles (ashlar walls, slab ledges, water) and two repeating
  backgrounds (far arches, a buttressed wall), all original; the generator
  writes the rooms as code rooms using them. The pictures are git-ignored:
  run `tools/northern_channel.py` to draw them. With `--standins` the
  rooms fall back to their collision and the stand-in backdrops. The
  backdrops (`"backdrop"`: a plain wall, or two rows of far arches scrolling
  at a quarter and half of the room's speed) are stand-ins for the scenery.
- **Waterfalls**: done (2026-12-07) as `waterfall` scenery: animated falls
  behind the tiles (drawn darker) and a few in front of everything, in the
  falls gallery, the cistern and the reservoir. Still to add: other details
  (chains, grates, pipes).
- **Under water.** The `~` tiles are water to look at only: Alucard walks
  through them. Decided (2026-12-07): deep water hurts until Alucard has
  the Holy Symbol. Done: a stage with no water table of its own (a pack's)
  takes its water from the `~` tiles, for that rule, his splash and the
  mermen's surface.
- **Enemy art**: first pass done (2026-12-07), original pixel art drawn by
  `tools/nch_art.py`: the leech (24 frames), the wraith (16 frames, its hook
  and chain), the spout (sideways and downward, cracked and broken; its jet
  from the waterfall's set). Each behaviour picks frames by step and adds
  idle variety (the leech's mouth working, the wraith's glow flaring). The
  mermen are the disc's. Polish still to do: more shading and detail on the
  wraith, a death animation for each, the sideways jet's end against walls., **items, a save room**, the music (none yet), and the stage on
  the map screen. Its map squares are its own; room 01 shares square (1, 44)
  with the Castle Entrance's underground passage (no3_18) on the castle map.
