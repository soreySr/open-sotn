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

```
38  .  . T0 T0
41  .  . S1
42  . 00 S1 SV
43  . 01
44  . 01
45  . 01 02 02 02 02 02 02 03 03  .  .  . 05 07 07 07 07 09 09 09
46  .  .  .  .  .  .  .  . 03 03 04 04 04 05  .  .  .  . 09 09 09 10 10 10 10 10 10 11
47  .  .  .  .  .  .  .  . 03 03 06 06 06 05 08 08 08 08 09 09 09
    0  1  2  3  4  5  6  7  8  9 10 11 12 13 14 15 16 17 18 19 20 21 22 23 24 25 26 27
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
| nch_11 | Channel's End | wall | Dead end for now: the way on is left for later |

## Not done yet

- **Tile art.** The rooms are grid rooms drawn from their collision. The
  backdrops (`"backdrop"`: a plain wall, or two rows of far arches scrolling
  at a quarter and half of the room's speed) are stand-ins for the scenery.
- **Waterfalls** in front of and behind the rooms (the falls gallery, the
  cistern, the reservoir), and other details.
- **Under water.** The `~` tiles are water to look at only: Alucard walks
  through them. Swimming or walking under water (as in Aria of Sorrow), and
  whether the original's deep-water rule applies, are still to decide.
- **Enemies, items, a save room**, the music (none yet), and the stage on
  the map screen. Its map squares are its own; room 01 shares square (1, 44)
  with the Castle Entrance's underground passage (no3_18) on the castle map.
