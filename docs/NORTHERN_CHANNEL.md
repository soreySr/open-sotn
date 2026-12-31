# The Northern Channel (original stage `nch`)

An original stage, not in the original game: a gothic aqueduct under the
Castle Entrance that carries water through a maze of corridors, shafts and
flooded halls. It is the content pack `content/packs/northern-channel`
(original work only).

## How it is built

| File | What |
| --- | --- |
| `tools/nch_rooms.py` | The plans, water, enemies, falls, torches and items. **Edit here**, never `rooms/*.json` |
| `tools/nch_paint.py` | Paints each room and the far backgrounds, and cuts them into tiles |
| `tools/nch_art.py` | The sprites, torches, falling water, title and palettes |
| `tools/nch_sound.py` | The stage's own sounds: the spout's jet |
| `tools/northern_channel.py` | Checks the plans, then writes `rooms/`, `stage.json` and the git-ignored `art/`, `sprites/` and `effects/` |

`python3 tools/northern_channel.py` does all of it in a few seconds. **The
pictures are git-ignored, so run it once after a fresh clone.** It refuses to
write a room whose doorway meets a wall, or whose water isn't held in by stone.
`python3 tools/nch_art.py --preview DIR` writes the sprites as PNG sheets.

## The way in

The pack opens the Castle Entrance's trapdoor (no3_00, np3_00) once Alucard
has the Soul of Bat (`"trapdoor_open": "soul_of_bat"`, the owner's rule), so
that he can always fly out of the shaft again. Until then it is floor.
The entrance is a stage of its own on every later visit (np3), so the pack
gives np3_01 the same opening, door and teleport as no3_01; the way back
leads to whichever of the two he came from (`Game::entrance_now`).
Below it, the trapdoor shaft (no3_01) drops to the unused save room on its
right. The pack cuts an opening in the shaft's left wall across from it and
puts a red door there (`"room_edits"`). It leads to the stage's loading room
(nch_12), and that to the red door of nch_00, where the area's name shows.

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
42  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  . 00 12
43  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  . 01  .
44  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  .  . 01  .
45  .  .  .  .  .  .  . 14 09 09 09 07 07 07 07 05  .  .  . 03 03 02 02 02 02 02 02 01  .
46 11 11 10 10 10 10 10 10 09 09 09  .  .  . 13 05 04 04 04 03 03  .  .  .  .  .  .  .  .
47  .  .  .  .  .  .  .  . 09 09 09 08 08 08 08 05  .  .  . 03 03  .  .  .  .  .  .  .  .
48  .  .  .  .  .  .  . 15 09 09 09  .  .  .  . 05 06 06 06 03 03  .  .  .  .  .  .  .  .
   (x -26 to 2)
```

| Room | Name | Theme | What it is |
| --- | --- | --- | --- |
| nch_00 | Northern Channel: Sluice Gate | aqueduct | In through the red door; the area name; a hole at the far end drops on |
| nch_01 | Northern Channel: Overflow Shaft | aqueduct | Three squares down, ledges side to side, a pool at the bottom |
| nch_02 | Northern Channel: Upper Aqueduct | aqueduct | A long walkway over the channel, gaps into it, piers overhead |
| nch_03 | Northern Channel: Cistern | drowned | Tall hall, a door halfway down; its bottom flooded, a way on under water. High potion |
| nch_04 | Northern Channel: Falls Gallery | aqueduct | Ledges past four ceiling spouts |
| nch_05 | Northern Channel: Lock Tower | tower | The hub: the save room, two ways in, the high and low routes out |
| nch_06 | Northern Channel: Drowned Passage | drowned | Under water, air pockets in the roof. Heart vessel |
| nch_07 | Northern Channel: High Gallery | tower | The upper route to the reservoir |
| nch_08 | Northern Channel: Lower Conduit | drowned | The lower route: a half-flooded pipe |
| nch_09 | Northern Channel: Reservoir | reservoir | A great flooded hall; both routes in, the way on halfway up, an end room above and one below |
| nch_10 | Northern Channel: Long Channel | reservoir | Along the channel, pits into the water |
| nch_11 | Northern Channel: Channel's End | reservoir | The west end: a raised hall between two statues (the way on is left for later). Luminus, Life vessel, the Twin Emblem |
| nch_12 | Northern Channel: Water Door | loading | The loading room between the two red doors. Looks like the castle's own (`"look_from": "no3_24"`), whose doorways are rows 6-9: nch_00's door stands there too, up a small ramp |
| nch_13 | Northern Channel: Lock Keeper's Rest | save | The save room |
| nch_14 | Northern Channel: Keeper's Loft | tower | End room over the reservoir. Elven cloak |
| nch_15 | Northern Channel: Drowned Vault | drowned | End room under the water. Coral circlet |

The stage is drawn on the castle's own map (`"map_shift"`, the owner's word of
2026-12-28), left of the entrance, once he has been in it. The picture is made
27 squares wider for that. The shift is one square: the loading room and the
shaft beside it both stand at x 2, so on the map the channel moves one to the
left and the two meet at the red door. It counts for nothing in the
castle's percentage: the owner's decision, since it is a modded level.

## Water

All standing water shares one level (`WATER_ROW` in `nch_rooms.py`), except
closed basins higher up. Water is always held by stone at its sides and
underneath, also across doorways: `check()` enforces it. Falls start under
stone and land in water. The water is drawn see-through over whoever is in it
(`nch_water`, `core/src/render_channel.cpp`). Deep water hurts without the
Holy Symbol; the way to the end of the stage doesn't need it, the flooded
passage and the vault do.

## Music

"Dripping Motif", the owner's own song (Dec 30 2026), in place of the original's
0x301: `music/dripping_motif.wav`, music number 0x700, volume 70 in
`music/music.txt` (the one number to change if it is too loud or too soft beside
the castle's songs). It plays from its start to 183.405 s, then goes round from
58.91 s (the last two numbers of that line; 3:03.5 and 0:59 of the owner's MP3, whose
0.14 s of silence is cut). The owner chose this loop by ear out of three; the ending
after it is in the file but isn't heard. Made from the owner's
MP3 (kept out of git), cut to where its sound starts and has faded out, 1 dB down:

```
ffmpeg -i "Dripping Motif.mp3" -map 0:a -map_metadata -1 -af "atrim=0.14:205.9,asetpts=N/SR/TB,volume=-1dB,afade=t=out:st=205.26:d=0.5,aresample=37800" -c:a pcm_s16le cut.wav
ffmpeg -i cut.wav -map_metadata -1 -c:a adpcm_ima_wav -trellis 8 -block_size 2048 dripping_motif.wav
```

## Torches and items

Three torches of the stage's own (`stage.json`, set `nch_ovl33`): a caged
lantern (it needs the tile under its own free, which `place()` enforces), the same
lantern on a stand, a standing brazier. What one holds (hearts, money or a
sub-weapon) comes out every time, with or without the Cube of Zoe. The items
lie in the end rooms and off the path; none of the equipment is placed
anywhere else in the castle.

The **Twin Emblem** (the owner's own relic, number 30) floats at the far end
of nch_11 (`RELICS` in `nch_rooms.py`; its name and picture are in `pack.json`'s
`"relics"`, drawn by `tools/twin_emblem.py`). With it he holds two sub-weapons.

## Enemies

The original game's merman and three of the stage's own. Where each stands is
the `ENEMIES` table in `nch_rooms.py`. Strength is set in the pack's
`enemies.json`, about the Underground Caverns' (raised 2026-12-28).

### Merman (the original's)

Lives in the flooded rooms: rises out of the water, spits a fireball at
the walkways, sinks back. Its behaviour and pictures are the original's
(`merman`, `merman2`), so it needs only places. It is placed by where the water is.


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
- **Stats:** HP 144, attack 20 (touch) / 18 (hook), weak to fire and holy,
  resists water. Not stunned by ordinary hits; it flinches and drifts
  back briefly.
- **Death:** collapses with an explosion's sound, the chains falling to the floor.

**Built (2026-12-06)** as the `sluice_wraith` behaviour (`enemy.cpp`,
namespace `wraith`), defined in this pack's `enemies.json` and drawn by
`nch_art.py`. It drifts after Alucard through walls, staying about 6
tiles off; every 3 seconds, with him within 8 tiles across and 4 up or
down, it rattles, winds up for half a second and throws the hook. A hook
that catches him knocks him toward the wraith instead of away (about 27 px
in a test). Struck in flight, the hook is knocked back. Beaten, it falls in on itself
and its chains drop.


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
- **Stats:** attack 15 (the jet), no touch damage, no experience; a small
  chance of a heart when broken.


**Built (2026-12-07)** as `gargoyle_spout` (a spawn's `params`: 0 down, 1
left, 2 right, plus 4 times a delay in frames). Wall spouts sit one tile
higher than first planned, at sword and chest height over their ledges.
Tested: jets on their beat, the warning trickle, the push off a ledge, 10
hits break it for the visit. A broken spout drops a heart one time in four.
Since Dec 30 2026 the jet is a tight, twisting beam with a white core and colours
of its own (0x6008), unlike the falls, and has its own sound: `sfx::CHANNEL_JET`,
`effects/spout_jet.wav`, its volume in `pack.json`'s `"effects"`.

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
- **Stats:** HP 8, attack 13, no resistances; dies in one or two hits.
  Common item drop: a heart; rare: a small item to be decided.


**Built (2026-12-07)** as `silt_leech`. Tested: hangs, drops when Alucard
passes under, crawls after him, bites, burrows after about 3 seconds. In the
Drowned Passage the leeches dart through the water after him, bite, and
stay in the water. Their darts make no sound (owner's request, 2026-12-30: it
was too like the sound of Alucard hurt by the water).

### Spread through the level

The first rooms stay quiet, then each kind is introduced on its own before
they mix: leeches in the shaft, wraiths on the aqueduct, the merman in the
cistern, spouts in the falls gallery, then all of them in the lock tower, the
lower conduit and the reservoir. The end rooms are for rewards.

## Not done yet

- The way on from nch_11, and a boss. (Its locked great gate was taken out on Dec 30 2026, the owner's word.)
- Fights were watched with scripted buttons, not yet played by a person.
