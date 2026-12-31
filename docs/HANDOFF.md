# Handoff (Dec 6 2026)

Read `CLAUDE.md` first (the project rules), then this note, then the
"Open items" section of `docs/IMPORTER.md`, which is the running to-do list.

## Done 2026-12-30: damage numbers, the Valhalla Knight's noise, the library's bars, the way to the Channel

From the owner's list. Importer unchanged.

- **Damage numbers** show only when a blow takes HP (`Game::hit_enemy`): none on the immune, on what drinks the blow,
  or on a shield, weapon or limb without HP. The original's "GUARD" and blue number are gone on purpose (the owner's rule).
- **The Valhalla Knight's death** could be heard until he left the room: what is off the screen is only removed once its
  `step` isn't 0, and the pieces stayed at 0, falling for ever, the first bursting every 8 frames. The Wereskeleton's
  pieces and the Paranthropus' skull had the same fault. **A piece with DESTROY_OFF must leave step 0.** `fallen_pieces_tests`.
- **Black bars in lib_05 and lib_12** (and lib_08's bottom): their outermost row is one flat olive tile, which counted as
  filled. `painted_over` in `room_edges.cpp`: a row of one bright colour, one tile deep, over nine tenths of the width.
- **nch_12 looks like the castle's loading rooms** (all 48 are one design) by a new `room_edits` field, `look_from`:
  another room's tiles, drawn with its stage's pictures (`Room::art_stage`). Nothing of the disc's is in the pack.

## Done 2026-12-30: the owner's Northern Channel list

Importer unchanged: no new import. Run `python3 tools/northern_channel.py` and CMake again.

- **Names**: the channel's enemies have titles (`enemies.json`); a definition without one gets
  its id as words with capitals (`title_of` in `enemy.cpp`).
- **The hurt sound in deep water** going on after he has left it was never reproduced, with the
  disc's sounds either (1,400 dips; the game stops asking for it at once, and its samples don't loop).
  Its last scrape and cry did run on for up to 0.7 s: now `Mixer::HUSH_WATER` stops both as he
  leaves the deep, whatever holds them. Also, each group has two channels, as on the console, so
  `Mixer::key_on` ends what is on them first.
- **Standing on the bottom** of a pack room's water counted as dry (`Game::water_round` measured from
  the floor tile), so deep water hurt and slowed him only while he swam or jumped. Now it does both
  there too, as in the castle's own water (the owner's word). One tile of water still doesn't hurt.
- **The spout's jet** has its own pictures and sound (`docs/NORTHERN_CHANNEL.md`). Packs can now
  bring sound effects (`"effects"`, `docs/CONTENT_PACKS.md`).
- **The second sub-weapon** shows to the right of the first in the same holder, all of it
  faded (`HUD_RESERVE`, `HUD_RESERVE_SHOWS` in `hud.h`).
- **nch_01** has a roof but for the hole; its lower lantern hangs clear of the ledge; chains under
  a ledge reach it. **nch_11**'s great gate is gone.
- **The save room under the grate** (np3_22): on later visits the disc puts the loading rooms'
  statues in it. The pack's `"objects_from"` gives it its first-visit twin's arch and carpet.

Tests: `tests/channel_fixes_tests.cpp`, `tests/twin_emblem_tests.cpp`.

## Done 2026-12-30: the Northern Channel has a song of its own

Asked for by the owner, whose song it is. Importer unchanged: no new import for this.
Written and tested in the cloud, without a disc or a Mac.

- `docs/NORTHERN_CHANNEL.md`, "Music", has the file, its number (0x700) and its volume.
- **A pack's songs now add to the disc's.** A later pack's `"music"` folder used to
  replace the earlier one whole, which would have silenced the castle
  (`PackMedia::music` is a list; `load_music_library` lays them over each other).
- **One file, with a loop point**: `music.txt` may say where a song goes back to and from
  (`set_loop` in `sound_io.cpp`), as the castle's songs do with two files. This one goes round
  from 0:59 to 3:03, as the owner chose.
- WAV songs may be IMA ADPCM (`ima_adpcm.cpp`), a quarter of the size.
- `tools/check_clean.py` lets the one file through by name (`OWN_SONGS`).

To do on the Mac: run CMake again (a new source file and test), build, and hear it: its
loudness beside the castle's songs was set by measuring, not by ear.

## Done 2026-12-30: the Twin Emblem and eight fixes in one version

The next nine entries were each written alone on top of `main` (2f221a2) and joined here.
**Importer 67: one new disc import is needed**, for the Hunting Girl's spirit, the Armor
Lord's fire and the other effects cut like it. Where an entry says "Importer unchanged
(66)", that is of its own change. All tests run together in the cloud, without a disc or a Mac.

- No fault came of joining them. Only two lines clashed, the `rect_banks` of `are` and `dai`
  in `sprites.json`: the Hunting Girl's effect and the others' name their objects in both now.
  Still by "set N", with no such fault known: `merman_leap`, `ctulhu_*`, `keep_*`, `balloons`
  and the `candelabrum_pieces`.
- `game.cpp` and `render.cpp` were changed by more than one, in places apart.
- State hashes change after a boss that leaves a Life Max Up, in the arena from its fire on,
  and in a game that holds a second sub-weapon.

To do on the Mac: **`python3 tools/northern_channel.py` first** (it draws the Twin Emblem's
icon), run CMake again (new tests), build, `ctest`, `requiem_disc import`, then
`tools/standin_sweep.sh`, `tools/regression.sh` (it will report the importer's new and
changed files) and `tools/similarity_check.py`. What to look at is under each entry.

## Done 2026-12-30: Alucard's last word in the arena is heard, and the fire is over the two

On top of `main` (2f221a2). Importer unchanged (66): no new import for this. Asked for by
the owner. Written and tested without a disc.

- **The last word** (boss/bo2): once both are beaten the fight keeps the music silent, and
  `Game::music_id` gave that silence out before it looked for a spoken line. A line comes
  first now, in any fight of `lair_fight.h`. Richter's lines before the fight were heard
  already. A line that outlasts its script is said to its end, then the music comes back
  (its count stood still, in any scene).
- **The fire they come in** was behind them (0x81; they are at 0x88 and 0x90). It is at
  0xA0 and 0xA4, as the original's, so over Alucard too. The flames lean and turn either
  way from both halves; they all leaned in, unturned, and hung to one side.
- The Minotaur's fire was 16 px nearer the middle than he is. INFERRED to be the original's
  (that code isn't in the decomp to check), as his place is at the edge of its screen. The owner wants it in line, so it is at his place now.
- Seen, not changed: the original's fire (func_us_801A460C) has no dark column behind it:
  what we took for one is the area its flames are cut to. Ours still has it.
- State hashes change from the arena's fire on.

Test: `tests/arena_scene_tests.cpp`, the old code fails it for each. To see with the disc:
the last word after the fight; both of them coming, by the talk and without it.

## Done 2026-12-30: the Agunea's shot is purple, with no white line

On top of `main` (2f221a2). Importer unchanged (66): no new import for this. Asked for by the
owner. Written without a disc; the original's drawing read in the decomp (`dra/84B88.c`).

- **The shot** is one thread from where it left him to its tip. His end should be black
  (nothing, as it is added in); it was `{}`, which is `FxColour`'s middle grey, and stayed
  lit after the tip had faded. Its tip is purple, its red going out first, and all of it
  after 31 frames. **`{}` is never black in an `FxColour`: write `grey(0)`.** The sparks
  of the Rebound Stone and of a thrown weapon ended in the same grey.
- **The strokes on a foe** are solid, as the original's; they were added in. Still three
  with each blow, white for one frame, then darkening.
- The whole screen no longer lights up for a frame with each blow: the original's doesn't.
- No state changes.

Test: `tests/agunea_tests.cpp`, the old code fails it. To see with the disc: the strokes' look.

## Done 2026-12-30: the Armor Lord's fire is no longer green squares

On top of `main` (2f221a2). **Importer 67: a new disc import is needed.** Asked for by the
owner ("the great armor"). Written and tested without a disc.

- His wave's and his end's flame (`lord_flame`) and the light he ends in (`lord_light`) were
  cut from the graphics bank of his set. `find_bank` takes the first bank that loads any
  one of a set's blocks when the rest lie over F_GAME's, and in the Colosseum the shutter door
  (0x53) and the Hunting Girl (0x54) share his. So squares of something else came
  out, in colours his palette leaves as the placeholder green.
- They are cut from the bank of the room he stands in now ("object 54", and "object 74" in
  the Outer Wall, which named its bank and should come out the same). His own pictures were
  right: each room's bank has a set of its own (`_b<bank>`).
- The rest of his fire was held against `st/e_armor_lord.h` (palettes, places, light, blend,
  order, times): the same, left alone. There too a column's green wraps round to full for its last 17
  frames as it sinks.
- INFERRED: that this is what the owner saw, from the code; which bank was taken isn't known here.
- **Others cut the same way**, by the owner's word: `lossoth_fire`, `disc_flash`, `ark_side`, both
  `weed`s, `venus_plant`, `spike_ring`, `curtain`, `skull_eye`, `beam` and `laser` name their object
  too. Not known to have been wrong; where they were right they come out the same. "object 34 &
  0xFF00": only a chair whose parameter brings a ghost (`bank_with_object`).

Test: `tests/lord_fire_tests.cpp`; the old list fails it for every effect but the Outer Wall's.
To see with the disc: the import should name a graphics bank for each of these, none with "(a guess".

## Done 2026-12-30: the chapel's forest goes on behind its walls

On top of `main` (2f221a2). Importer unchanged (66): no new import for this. Asked for by
the owner, with a picture. Written and tested without a disc.

- The picture is of another room than the porch: stairs go down to the right in it, and he
  stands at a wall some way inside the room. The forest's layer has bare columns at its near
  end, which the original's screen never reaches from there. A wide picture sees them over
  the wall (23 px of clouds). `longer_layer` only went on past a layer's end.
- `mended_rows` (longer_layer.cpp): in any room of `dai` with a half-speed background, rows
  of tiles that stop with a straight, solid side, and that repeat, go on with their own
  tiles: as far as the wide picture can see past the original's, no further. Outlines and
  things that come but once stay. At the original's width nothing changes.
- The pale specks inside the trees are see-through dots of the forest's own tiles, the
  same every 64 px, with the clouds behind them. INFERRED to show in the original too. Left.

Test: `tests/chapel_forest_tests.cpp`, the old code fails it. To see with the disc: that
room, at its left wall, and the other rooms with trees behind them: no clouds beside the
trees with a straight edge, and no trees where the sky was open before.

## Done 2026-12-30: the tall vases and the busts are struck standing

On top of `main` (2f221a2). Importer unchanged (66): no new import for this. The owner's own
rule, not the original's: don't take it out in a comparison. Written and tested without a disc.

- In the original their hitboxes are 16 px (up to 32 in the Castle Keep) round their spot, and a
  standing swing passes over: its low edge is 34 or 35 px over the floor.
- `standing_reach` (scenery.h) raises the top only (`Prop::hitbox_up`): to 48 px over the floor
  for the golden jug, 46 for the bust, 40 for the red urn, whose picture is 32 px tall. Bottom,
  width, place, prizes, sounds and stumps are as they were.
- Which: `urn`, `jug` and `bust` in every area. Busts stand in the Long Library (two) and the
  Castle Keep (four, added at his word).
- One on a table, or so high up that the original's box is above that already, is unchanged.
- INFERRED: the pictures' heights, from a public map of the original; the spots' places on them
  aren't known, so the height is counted from the floor under each.

Test: `tests/standing_reach_tests.cpp`, the old code fails it. To see with the disc: the room past
the library's demon (two busts, a red urn), and the golden jugs and busts in the Castle Keep.

## Done 2026-12-30: the Hunting Girl's spirit

On top of `main` (2f221a2). **Importer 67: a new disc import is needed.** Asked for by the
owner: her glow and her hit picture were broken. Written without a disc. Both are one
thing: her spirit, five pictures added in over her (decomp: `st/e_hunting_girl.h`).

- **Where from.** It was cut from the bank her set was read from, which is the first that
  fills her quarter of page 21. The chapel's sealed door and the Colosseum's Armor Lord
  use that quarter too. Her body has a copy for each room's bank, a rect hasn't. The rects
  go by her object now (`"object 61"` in `dai`, `"object 58"` in `are`).
- **Colours.** For the 15 frames of a blow's flash the spirit took the flash's palette less
  one. It keeps its own now, as in the original; only her body flashes. It is drawn as a
  sprite, so a colour without the blend bit covers, as on the console.
- **Streaks.** A blow in the middle of a cut left that cut's streak in the air for good.
  A blow or her death puts them all out now.
- INFERRED: that the first bank isn't hers. The import should say "dai girl_spirit from
  graphics bank N" and the same for `are`, neither with "a guess". Other rects that go by
  "set N" could have the same fault.

Test: `tests/girl_spirit_tests.cpp`, the old code fails it for each of the three. To see
with the disc: her glow as she waits, both hit pictures, and a hit in the middle of her cuts.

## Done 2026-12-30: the Lesser Demon's light stays where he hangs

On top of `main` (2f221a2). Importer unchanged (66): no new import for this. Asked for by
the owner. Written and tested without a disc.

- The light he calls minions up in was kept in screen px, so it slid with the view as
  Alucard walked. The original does the same (`func_us_801BD268` never moves it with the
  scroll); standing still is the owner's choice. In a wide picture it was also off from the
  start, by as much as the picture is held at the arena's edge.
- Its pieces are in room px now, up and down too (`beam` in `lesser_demon.cpp`).
- It opened 16 px from where the minion comes, on the wrong side of him. Both are 8 px
  behind his middle, as in the original.
- His other lights (spit, punch, blast, the poison) were in room px already. No state changes.

Test: `tests/demon_beam_tests.cpp`, the old code fails it. To see with the disc: walk and
jump about while he calls one up; the light stays under him and the minion comes in it.

## Done 2026-12-30: the lights before a boss's Life Max Up move as the original's

On top of `main` (2f221a2). Importer unchanged (66): no new import for this. Asked for by the
owner: they began like the original's, then moved differently.

- Our 367 frames were never the original's. It keeps a ring's part of a px in a signed half
  word, so a place half a px or more past the last loses a whole px more (`RingPath`). A ring
  lasts 96 frames, not 344, and the prize is there after 119: 2 seconds, the pace the owner knew.
- The hurrying of Dec 29 (`pace`) is gone. It made up for that, and turned the rings up to five
  times too fast, with their lights shrinking to nothing on the way.
- Places and sizes are rounded down at each step as the console does. Against a model of its
  arithmetic, all 18,432 squares are within 2 px, 98 in 100 exact. The glow's last frame is 16 px.

Test: `test_boss_prize` in `tests/play_fault_tests.cpp`, the old code fails it. State hashes
change after a boss. To see with the disc: any boss that leaves a Life Max Up, beside the original.

## Done 2026-12-30: the Twin Emblem, a relic of our own

On top of `main` (2f221a2). Importer unchanged (66): no new import for this. The owner's own
addition, not the original's. Written and tested without a disc. **Run
`python3 tools/northern_channel.py` before building**: it draws the relic's icon (git-ignored,
as all the channel's pictures); without it a plain glow floats there.

- Relic 30, at the end of the Northern Channel (nch_11, past the great gate). Its icon is
  `tools/twin_emblem.py`'s, the owner's choice of three; name, words and picture are in the
  pack (`"relics"`, new: `docs/CONTENT_PACKS.md`).
- With it he holds two sub-weapons: `Status::subweapon` in his hand, `second_subweapon` in
  reserve. A new one comes to his hand and the old one goes to the reserve; both full, the one
  in his hand is thrown out as ever. Either of the two again is a big heart.
- L2 changes them over (`Game::swap_subweapons`). It goes by `ButtonSetup::spare()`, the one
  button the seven deeds leave over, so the save needs no more than those seven. The settings
  page has a row for it, "Swap Subweapon", "???" and out of reach until the relic is found; the
  window is wider and a row taller for that.
- The touch screen gets a button beside the mist's, only while the relic is on.
- Listed on the Relics page once found, as a 15th line. Switched off, the second stays his,
  out of reach. Should he then pick up that very one, the two change places.
- The reserve shows in a small frame under the health display's sub-weapon box, dimmer.
- Without the relic nothing changes: play, state hashes and saves (`second_subweapon` is a line
  of its own, only when there is one).
- Mended on the way: the Relics page, opened again on one of its last five places (Vlad's
  relics), showed the words of another relic.

Test: `tests/twin_emblem_tests.cpp`. `platform/sdl3/main.cpp` was only checked for syntax
(against SDL's headers, as for iOS too), never built or run.

To see with the disc: the reserve's place under the box and how bright it is, the swap's
sound (the menu cursor's), the icon beside the disc's own, "Swap Subweapon" and "???" in the
menu's font, and the new button under the thumb.

## Done 2026-12-30: "A passage opened at the castle entrance."

On top of `main` (a2a37b9). Importer unchanged (66): no new import for this. The owner's own
addition, not the original's. Written and tested without a disc.

- What opens: the Entrance's trapdoor, by the Northern Channel pack's `"trapdoor_open":
  "soul_of_bat"`. Only with that rule and the relic is the message shown (`Game::tell_of_passage`).
- When: he is in the Outer Wall (`no1`) with the relic, wherever he came from; not in its
  corridors or save rooms. It waits for scenes, the Doppelganger, the area's name and other boxes.
- The box is the cavern bridge's (`MessageBox`), the owner's choice over the relics' blue one; two
  lines, 256 frames. It goes on into the next room.
- Once a game: `UpperFlag::PassageTold`, set when it has been up for its whole time. Older
  saves read as not told. State hashes change from there on in a game with the relic.

Test: `tests/passage_told_tests.cpp`. To see with the disc: the two lines in the menu's font.

## Done 2026-12-30: the eight fixes below in one version

The next eight entries were each written alone on top of `main` (79eb8e7) and joined here.
**Importer 66: one new disc import is needed**, for the flames of the Bone Pillar and the
Fishhead. Where an entry says "Importer unchanged (65)", that is of its own change. All
tests run together in the cloud, without a disc or a Mac.

- No fault came of joining them. The halls' outsides and the brown under the stairs changed
  the same function, `draw_chapel_scenery`: it does both now, each in a function of its own.
- Looked at where they share a picture: a hall goes on through the place of the loose strip,
  which would have stopped it, because the strip's tiles go as he comes in; the clouds are
  behind the halls and the brown, and reach every edge over them.
- State hashes change where spikes strike him.

Test: `tests/chapel_together_tests.cpp`.

To do on the Mac: build, `ctest`, `requiem_disc import`, then `tools/standin_sweep.sh`,
`tools/regression.sh` (it will report the importer's new and changed files) and
`tools/similarity_check.py`. What to look at is under each entry.

## Done 2026-12-30: the flames of the Bone Pillar and of the Fishhead

On top of `main` (79eb8e7). **Importer 66: a new disc import is needed.** Asked for by the
owner, with a picture of the pillar's: a solid wedge of coloured blocks. Written without a disc.

- Each flame has a list of pictures of its own, which was never imported: the original
  takes only the corners of each picture there and stretches it over a shape (decomp:
  `st/dai/e_bone_pillar.c`, `st/no4/e_fishhead.c`). The importer does so for any set named
  in a stage's `stretched_sets` (`read_stretched_set` in `import_sprites.cpp`), and
  `draw_stretched_picture` draws it.
- **Bone Pillar:** the frames came from the pillar's set 5, where 1 to 11 are the skulls.
  Its flame is set 6, off page 19. For one frame between flame and embers nothing showed;
  the last picture stays now.
- **Fishhead:** its breath wasn't drawn: a plain box stood over its hit box, and stayed
  through the embers. Its flame is set 5, off the shared flames on page 30. The embers are
  added in now, as the pillar's (`draw_embers`), not solid dots.
- No state changes.
- INFERRED: the sets' numbers. The decomp names each list by its place among the stage's
  sets, one after the creature's own. The import should say "dai set 6, stretched: 11
  pictures" and "no4 set 5, stretched: 11 pictures"; with 0 the flame is a plain orange wedge.
- **The Fishhead's bubbles** were solid dots too, dark ones as they faded. They are added
  in now, and lose as much of each colour a frame as the original's.

Test: `tests/fire_breath_tests.cpp`, the old code fails it for both.

To see with the disc: a pillar on the chapel's stairs, both skulls, and a Fishhead from
close by (within 72 px), facing each way: the flame grows and dies away in eleven
pictures, with ragged edges, then a few sparks rise. Idle, blue bubbles drift up from
its mouth and fade.

## Done 2026-12-30: spikes strike as in the original, and are heard

On top of `main` (79eb8e7). Importer unchanged (65): no new import for this. Asked for
by the owner. Written and tested without a disc.

- Spike tiles hurt him by a way of their own, with a stand-in number and no sound. They
  now go through `player_takes_hit` like a foe's cut, as the original's do (e_spikes.h):
  one of his two cries for a hard blow, the stab under it, an eighth of his most HP
  whatever he wears, and he is thrown up. In the Axe Lord armor too, with the yell.
- Which way he is thrown goes by the stage (`damage::spikes_kind`): right in the
  Clock Tower and the chapel, left in the Catacombs, away from the spike elsewhere.
- When: his middle is in a spike's column and the spike's middle 8 px are in his hurtbox
  (`Player::spike_in_him`), not as soon as a foot or side touches one. Mist passes.
- `contact.spikes` is gone; the test player (`planner.cpp`) asks `spike_in_him` too.
- The laboratory's moving spikes, deep water and his crashes had their voices already.

Test: `tests/spike_cry_tests.cpp`, the old code fails it. State hashes change where
spikes strike him. To see with the disc: the chapel's hall of spikes and the Catacombs'
spike room; with the Spike Breaker and as mist, unhurt.

## Done 2026-12-30: the Hippogryph's gates slide behind the stone

On top of `main` (79eb8e7). Importer unchanged (65): no new import for this. Asked for
by the owner, with a picture. Written and tested without a disc.

- The gates (e_rbo3door.c) are at priority 0x5C, deeper than the room's tiles, so the
  stone over and under each doorway hides them as they slide into it. We drew them with
  the enemies, over the tiles. `behind_tiles` (render.cpp) has them now, at both ends,
  before, during and after the fight. The chapel's own gallery was right already.
- The upper piece is taller than the stone over the doorway. Its top still shows above the
  wall, in front of the open sky, where the statue holds it. INFERRED to be the original's
  look: its picture holds the statue's arm, and the gallery has the same piece as decoration.
- No other boss room has this fault: Granfaloon's gates (0x5F) went behind the tiles
  already, the others' are in front of them (0x69 and up).

Test: `tests/hippogryph_gate_tests.cpp`, the old code fails it.

To see with the disc: the gates shut in the doorways during the fight, no piece on the stone.

## Done 2026-12-30: the sky round the Royal Chapel's towers

On top of `main` (79eb8e7). Importer unchanged (65): no new import for this. Asked for by
the owner, with two recordings. Written and tested without a disc.

- **The clouds** (`draw_chapel_sky`; the Hippogryph's room too). Cells of the cloud planes
  were left out once their near edge was outside the picture, though their far edge was in
  it: straight-edged holes at the far left and right, high up. Now and then the topmost
  rows had none at all, being nearer than the first row of cells (the original never shows
  rows 0 to 19). Each dot now looks up its place on the plane, so no edge is bare.
- **Unlike the original**: it lays a cell as two flat triangles, which bends the nearest
  clouds and makes their dots up to 7 px large at the top. Ours are 4 at most there now.
  The clouds' places, drift and light are the same.
- **The stray wall** is in the original's own room: a strip of stone two tiles wide and some
  eighteen high in the open sky beside the tall tower (a ripped map of the chapel shows it).
  At most its first 9 px or so came into the original's screen; the phone shows all of it.
  `clear_loose_stones` takes its pictures out as he comes in, and only in a room of `dai` with
  tower exits and clouds, for tiles that touch no others, two across at most, eight high at
  least. Collision stays. It is no part of the halls' outsides (`castle_wall_1`, `_2`).
- Seen, not changed: in the original a clouds object with a parameter leaves out the lower
  layer (`e_clouds.h`); ours always draws all three.

Test: `tests/tower_sky_tests.cpp`, the old code fails it.

To see with the disc: the tall tower, climbing along its right wall (no strip in the sky),
and any tower's roof for half a minute (clouds to both corners and the top).

## Done 2026-12-30: the Winged Guards and the prizes in glass stay right side up

On top of `main` (79eb8e7). Importer unchanged (65): no new import for this. Asked for by
the owner, with pictures and a recording. Written and tested without a disc.

- The guard kept its place in its bob in `rotate`, which is also the angle its picture is
  drawn at, so it went head over heels once in 256 frames. It counts in `cycle` now. Its
  flight is the same to the last fraction, and its skull still tumbles once it is beaten.
- The sub-weapon floating in a glass cloche (`update_prize_drop`, `held`) did the same, once
  in 128 frames, and then lay at whatever slant it had when the glass broke. Same change.
- That the original doesn't turn the guard is the owner's word. The prize was changed on the
  same ground, with the owner's yes. Neither was checked in the decomp.

Test: `tests/upright_tests.cpp`, the old code fails it.

## Done 2026-12-30: the confessional's ghosts

On top of `main` (79eb8e7). Importer unchanged (65): no new import for this. Asked for by
the owner. Written and tested without a disc.

- **The ghost that came back**: got up from while it came in, it faded by 4 a frame past 0.
  The original's shade is a byte and wraps round, which ends the fade; ours is an int, and
  below 0 means "not shaded", so it stood there at full brightness for good. A wicked one
  flashed up the same way as its curtain drew back (`faded_out` in `chapel_enemies.cpp`).
- **The curtain** was drawn with its ghost, behind Alucard and the blades. It now hangs at
  the original's priority, 159, one over the blades and splinters (`CURTAIN_Z`), so it is
  in front of Alucard too where they meet.
- Found on the way: he sat in both chairs the same way, upright and facing left. The
  chairs' parameter has the ghost in its high byte; only the low one says how he sits.
- As in the original, not changed: a wicked ghost that has reached its seat goes through
  with its blades though he gets up, and each chair brings one ghost a visit.

Test: `tests/confessional_tests.cpp`, the old code fails it.

To see with the disc: both chairs, up at once, half way and while it prays; wait for a
wicked one (half of them) and see the blades come from behind the curtain; which way he sits.

## Done 2026-12-30: under the Royal Chapel's long staircase

On top of `main` (79eb8e7). Importer unchanged (65): no new import for this. Asked for by
the owner, with two pictures. Written and tested without a disc.

- The room's tiles end in 16 px steps some way under the stairs. The original covers the
  rest with a flat brown wedge fixed on its 256 px screen (e_staircase.h). A wider picture
  saw past the wedge's right edge, and its last rows past the wedge's foot (the original
  showed no row below 227). `draw_stair_shade` goes on from it: right, as steep as the
  stairs and never over the ground, and down to the picture's bottom.
- It stands where the original's camera is (`view_offset`), not in the picture's middle,
  which differs at the room's two ends.
- Its brown is the tiles' (65 57 49); it was one step darker, so its edges showed.
- The night sky and longer trees of the porch's fix play no part; they only showed there.

Test: `tests/stair_shade_tests.cpp`, the old code fails it.

To see with the disc: up and down the staircase, brown to the right edge and the bottom,
with no sky and no squares in it; at its foot and its top, no brown over the walls or sky.

## Done 2026-12-30: the outsides of the halls beside the chapel's towers

On top of `main` (79eb8e7). Importer unchanged (65): no new import for this. Asked for by
the owner, with two pictures. Written and tested without a disc.

- The Royal Chapel's `castle_wall_1` and `castle_wall_2` objects are the outside of the hall
  or building a tower's door leads to. The original's panels end 144 and 183 px out, past the
  side of its own screen; a wider picture saw them end in mid-air. They go on now, in the same
  picture, to the picture's side (`hall_end`, `render_chapel.cpp`), but not over the room's
  own tiles or panels that come the other way. An end the original's screen shows stays.
- The dark line down the wall right of a tower: its picture was read one column off there.
- Not known without a disc: where `castle_wall_2` stands. The stepped stone under a hall is
  the room's own tiles, alike on both sides of the tower, and is left as it is.

Test: `tests/hall_outside_tests.cpp`, the old code fails it.

To see with the disc: every tower door, left and right. The rooms:
`grep -l castle_wall_ CACHE/packs/*/rooms/*.json`.

## Done 2026-12-30: the eleven fixes below in one version

The next eleven entries were each written alone on top of `main` (f4c95d1) and joined here.
**Importer 65: one new disc import is needed**, for the librarian's table and ladder, the
chapel's torches and the Skull Lord's pupil. Where an entry says "Importer unchanged (64)",
that is of its own change. All tests run together in the cloud, without a disc or a Mac.

- No fault came of joining them. Looked through for it: the burst of a blow goes under its
  number and under the box with a name; the gloves' streak follows him from the crouch
  after a blow to his feet; the hidden lift's floor hides it too; the order that
  `draw_shared_frame` turned round is only that of sets 6 and 12, and right for a background
  block from them too; the stages' own sets were drawn first part on top already.
- Not known without a disc: the library's set 1 is cut with one named bank (7), as before,
  not in parts as the chapel's now is. Should the table show scrambled while the ladder is
  right, that is where to look.
- State hashes change where he is struck and gets up sooner.
- Seen on the way, on `main` before these too, not changed: an AddressSanitizer build stops
  in `first_look_tests`, whose made-up objects have parameters past the end of Olrox's
  furniture table (`update_furniture`, `olrox.cpp`) and of `scylla->gates`. The other tests
  are clean in it.

Tests: `test_after_a_blow` and `test_what_is_over_the_burst` in `tests/glove_tests.cpp`.

To do on the Mac: build, `ctest`, `requiem_disc import`, then `tools/standin_sweep.sh`,
`tools/regression.sh` (it will report the importer's new and changed files) and
`tools/similarity_check.py`. What to look at is under each entry.

## Done 2026-12-30: the save rooms' ornament hangs in front of their arch

On top of `main` (f4c95d1). Importer unchanged (64): no new import for this. Asked for
by the owner, with a photo. Written and tested without a disc.

- The ornament and the arch are parts of the shared pictures that `room_foreground`
  objects show (sets 6 and 12). `draw_shared_frame` laid each part over the ones before
  it; the original's first part is on top (sprites.cpp has it so). It goes that way now.
- Two pieces at one priority went by the room's order. The lower slot is on top now.
- INFERRED: that both are parts of set 12, from the photo (the ornament shows above the
  arch and through the 2 px between its halves) and a map sheet of the original's room.
- Seen, not changed: background blocks, the candles, the lightning, Marble Gallery's sky
  and the entrance's wildlife still draw their parts the old way round, which only
  shows where parts overlap.

Test: `tests/save_room_arch_tests.cpp`, the old code fails it.

To see with the disc: any save room, the ornament whole at the top; and the corridors
between areas (set 6), which draw the same way.

## Done 2026-12-30: the room above the Royal Chapel's entrance

On top of `main` (f4c95d1). **Importer 65: a new disc import is needed**, for the torches.
Asked for by the owner, with a picture. Written and tested without a disc.

- **The square** was the box that stands in for a missing picture: the torch in the
  statue's hand. The chapel's torches and its short cut's block are in overlay set 1, and
  no graphics bank loads all of that set, so the importer left it out, everywhere in the
  chapel. Such a set is now cut from the rooms' bank with the most of it, and again for
  each other bank that has some (`whole_pictures`, `fullest_bank` in
  `import_sprites.cpp`). The import says so: "dai set 1 in parts, ...". Any other set
  left out until now comes in the same way.
- **The trees** scroll at half speed and are as long as the original's 256 px screen
  needs. At a room's end a wider picture saw past them, by half its extra width on that
  side (21 px on the owner's phone). `longer_layer` puts the background's own tiles there,
  going on from where its rows repeat. It holds for every background at half speed.
- **The sky.** The clouds belong here: a map put together from the original's screens
  shows them above the trees at the foot of the stairs and at the top. But behind them it
  is a deep blue, 10 08 38, which the staircase's shade sets (e_staircase.h), not the
  towers' purple (`ChapelSky::night`).
- Not sure: we draw the far land along the picture's bottom wherever there are clouds; in
  the original it is an object of its own (`background_sky_land`).

Test: `tests/chapel_porch_tests.cpp`, which the old code fails (a made-up disc for the torch).

To see with the disc: `requiem_disc import`, then into the chapel by its foot: the torch
in the statue's hand burns and breaks; trees to the picture's left edge, with no seam that
stands out; dark blue sky and clouds over the trees further up. Then the other torches,
and the short cut's block and statue (they were boxes too).

## Done 2026-12-30: Alucard gets up quickly after a blow

On top of `main` (f4c95d1). Importer unchanged: no new import for this. Asked for by the
owner, whose Alucard now and then stayed crouched far too long after a hit. Written and
tested without a disc; which of these paths he met isn't known.

- Down from a blow he was safe for 12 frames, and getting up takes 11. Anything that
  delayed the rise (the shield raised, a weapon thrown, a stand-in swing) let a foe still on him
  strike him crouching: 31 frames more on his knees, and so on. `Player::hit_landing` now
  lasts until he is up, after a crouching stagger too, and not while Down is held.
- A throw or a guard begun as he rose put him back down each time. They find him on his
  feet now, as a swing did already (`Player::finish_rising`).
- A swing begun as he landed left him in the landing, which waits for its animation to end:
  with the button held it never did. It is an ordinary crouching swing now.
- Left alone he takes as long as before: 31 frames down and about 12 to rise.

Test: `tests/crouch_after_hit_tests.cpp`, the old code fails it.

To see with the disc: be hit in the air, or crouching, with an enemy close, while
attacking, throwing or raising the shield. He should be up within a second.

## Done 2026-12-30: the Skull Lord's red pupil

On top of `main` (f4c95d1). **Importer 65: a new disc import is needed.** Asked for by
the owner, who saw the black of his eye in front and no red. Written without a disc.

- The pupil was drawn before the eye's own picture, whose black hid it. As in the
  original (decomp: `st/e_skull_lord.h`) it now goes over that and under the skull, and
  is 6 px square, not 8 (`draw_skull_pupil` in `render.cpp`).
- Its picture had no graphics bank named, so it was cut from bank 2, a guess that may
  hold other things on that page. It is now cut from his own pictures' bank.
- No state changes; pictures change only where he shows.

Test: `tests/skull_lord_tests.cpp`, the old code fails it.

To see with the disc: a Skull Lord in the Clock Tower. The red moves in the black toward
Alucard, jaw open or shut.

## Done 2026-12-30: the light of the Jewel Knuckles, and the burst of a blow

On top of `main` (f4c95d1). Importer unchanged (64): no new import for this. Asked for
by the owner, who remembered a sprite and a sparkle on the Jewel Knuckles' attack.
Written and tested without a disc; what the original does was read in the decomp.

- **What the original shows** (`src/weapon/w_001.c`): no picture of the knuckles, but a
  streak of light at the fist while the arm is out, its tail a new length every frame.
  Knuckle Duster, Iron Fist and Fist of Tulkas have it too, each in its own colours.
- `light_strips` drew it already, but `Game::render` took the hands' pictures only while a
  shot of theirs was out, and a punch makes none. It goes by the pictures now.
- **The burst** (`HitDetection` in `st/collision.h`): every blow that meets something with
  HP left, from any weapon, spell or familiar, shows a burst for six frames. It was
  missing altogether: `HitNumbers::burst`, drawn by `draw_bursts`. Where it scatters
  isn't taken from the game's own chance, so no state hash changes.
- Not done: a burst on candles and other breakable things (not looked into).
- Seen on the way, not changed: `step_flurry` (Iron Fist's move) blends its fists HALF,
  where the original's flags say QUARTER.

Tests: `tests/glove_tests.cpp`; the old code fails it.

To see with the disc: punch with the Jewel Knuckles standing, crouching and falling, both
ways: the streak at the fist, in its colours. Then strike an enemy with them and with a
sword: a small burst where the blow lands.

## Done 2026-12-30: no dotted line in the spyglass's view

On top of `main` (f4c95d1). Importer unchanged (64): no new import for this. Asked for by
the owner, with a picture from the phone. Written and tested without a disc.

- The line was the seam between the two triangles of the eyepiece's light. `shade_quad`
  (`render_lesser_demon.cpp`) told the inside of a triangle by three shares that should
  add up to one; right on the seam, rounding put every third pixel outside both halves.
  It asks which side of each edge a pixel is on instead, the same way for all who share
  that edge. Everything else drawn with `shade_quad` gains by it too.
- An even shade came out a step darker at some pixels, faint specks: also rounding, gone.

Test: `tests/spyglass_tests.cpp`, which the old code fails.

To see with the disc: look through the spyglass at the foot of the Outer Wall, from the
light coming up to the shutter closing.

## Done 2026-12-30: behind the floor on the Outer Wall's hidden lift

On top of `main` (f4c95d1). Importer unchanged (64): no new import. Asked for by the
owner, who saw Alucard ride the lift behind the cracked wall in front of the floor it
goes through. Written and tested without a disc.

- While the lift's way through is open and he is in line with it, the tiles hide him in
  the floor's rows: from row 12 down in the upper room, down to row 3 in the lower
  (`Mechanisms::rows_hiding`; `KeptRows` in `render.cpp`). Where a tile there is
  see-through he shows. Above that floor and below that ceiling he is drawn as always.
- The original keeps the whole of him behind the tiles while he rides. Ours goes by rows,
  so that tiles drawn where there is only air can't hide him.
- The lift's own picture is as it was: over the tiles (priority 0x6A).

Test: `tests/hidden_lift_tests.cpp`, there and back in two picture widths; the old code
fails it. State hashes don't change.

To see with the disc: stand still on the lift for 17 seconds, ride down, then jump onto
it below and ride up.

## Done 2026-12-30: the name box stays in the room it was shown in

On top of `main` (f4c95d1). Importer unchanged (64): no new import for this. Asked for by
the owner, who saw money's name come back on leaving the librarian. Written and tested
without a disc.

- The box at the top right hides, its time stopped, while the librarian has the screen,
  and nothing took it away at a door: outside it went on with the time it had left.
- `Game::start_room_scenery`, which every way into a room goes through, clears it now.
  So a name also ends at any other door, where it used to go along into the next room.
- A talk within one room still only holds it back, so what is given in a talk is named.

Tests: `test_other_rooms` in `tests/enemy_name_tests.cpp` and `test_his_own_door` in
`tests/librarian_door_tests.cpp`; the old code fails both.

To see with the disc: pick up money just outside the librarian's door, go in and out.

## Done 2026-12-30: the librarian's menu stands in the middle of its card

On top of `main` (f4c95d1). Importer unchanged: no new import for this. Asked for by the
owner. Written and tested without a disc.

- Each entry (Buy item, Sell gem, Enemy list, Sound test, Exit) started where the disc's
  own indent says. That indent centres the original's lettering, 8 px a letter; ours is
  set closer, so every entry sat to the left. `card_face` now goes by the label's own
  width (`set_label`), which also centres it once the card folds to a screen's title.
- The shop's lists of goods, songs and enemies are columns and stay as they were.

Test: `tests/librarian_menu_tests.cpp`, the old code fails it.

## Done 2026-12-30: the librarian's tune goes round

On top of `main` (f4c95d1). Importer unchanged (64): no new import for this. Asked for
by the owner: the music in his room ended when the song was over. Written and tested
without a disc.

- His tune is kept as notes (0x202), and the disc's list has it end; what makes it go on
  is a passage marked to repeat in the notes. `SequenceReader` took the passage's count
  from controller 98. It comes with controller 6 (98 only names an instrument's setting),
  so no passage was ever repeated and the tune ran out.
- The Mixer goes round any tune at its end as well, whatever the list's last number says
  (`Mixer::play_sequence`): it is a room's music, should its notes hold no repeat.
- The only other tune, the confessional's bells, went round already. The recorded songs
  don't go through this: those played once still are.

Tests: `test_reader` and `test_librarian` in `tests/chapel_tests.cpp`, which the old code
fails (3 notes in two minutes); `test_his_tune` in `tests/librarian_door_tests.cpp`.

To hear with the disc: stay with him past the tune's end, at the desk and in the shop. It
goes on, and stops as he walks out. Not run: `tools/similarity_check.py` (no decomp here).

## Done 2026-12-30: the librarian's table, lamp and ladder where they belong

On top of `main` (f4c95d1). **Importer 65: a new disc import is needed.** Asked for by the
owner, who saw no table, the ladder with the books on the left, and a candle too many.
Written and tested without a disc.

- `lib.bg_block_anims` was read from one animation too far on (0x9FC; it starts at
  0x9F8, eight animations up to the rows at 0xA28), and `lib.bg_blocks` one row short
  (eight, up to 0xAC8). A row finds its animation by how far its address lies from the
  lowest, so each spot showed the next one's picture and the last spot none.
- The Clock Tower's and the Outer Wall's lists were checked the same way: right as they are.
- From the reference: the list's place and end, the animations' lengths. Which piece is
  the table, the lamp or the ladder is worked out from what the owner saw.

Test: `test_library_list_from_a_disc` in `tests/block_kinds_tests.cpp`, through the
importer's own map from a made-up disc; the old map and tables fail it.

To see with the disc: the librarian's room has his table with one lit lamp on it, the
ladder with books right of the fireplace, and nothing else new.

## Done 2026-12-30: the librarian's talk starts only at his own door

On top of `main` (6599891). Importer unchanged (64): no new import for this. Asked for
by the owner, whose Alucard set the talk off from the room below him. Written and tested
without a disc.

- His room and the one below are one room in the game's data, two floors high with a
  door on each. The trigger by his door (`LibrarianScene::update`) went by how high
  Alucard was on the screen, which is the same on both floors. Coming in below, the chair
  is out of view and nothing starts, but a jump brings it near, and from then on
  standing by the door down there began the talk.
- It goes by his height in the room now, 0x60 up to 0xA0, as the original's does.
  `View::y` (screen) had no other use and is gone.
- The other scenes that start by where he stands were looked through: none takes a
  height off the screen.

Tests: `tests/librarian_door_tests.cpp`, the old code fails it: all about the floor below
in four picture widths; his own door on foot and jumping, three visits each, to his menu
and out again.

To see with the disc: in the Long Library, go into the room below him and jump by the
door and under his chair: no talk, and his chair can still be struck from there. Then in
by his own door: the talk the first time, his greeting later, and the shop.

## Done 2026-12-30: the five fixes below in one version

The next five entries were each written alone on top of `main` (759a866) and joined here.
**Importer 64: a new disc import is needed**, for the librarian's room and the Clock
Tower; where an entry says "Importer unchanged (63)", that is of its own change. All
tests run together in the cloud, without a disc or a Mac.

- One fault came of joining them: the box with an enemy's or a find's name is drawn last,
  so it hid the number that flies from Alucard to the health display. `Game::render` now
  lays his numbers over that box (`draw_his_numbers`, only within the box); everywhere
  else they stay under the display. The numbers of his own blows go under the box.
- State hashes change where the Dhuron, the library and the Clock Tower entries say so.

Test: `test_over_the_name_box` in `tests/hit_numbers_tests.cpp`, narrow and wide pictures;
the five only put together fail it.

To see on the phone, upright, with the Faerie Scroll on: strike something new and be hit
while its name shows. The number passes over the box, and lands under the HP.

## Done 2026-12-30: the Ectoplasm keeps to its spot in the room

Branch `claude/ectoplasm-movement-9vq3iy`, on top of `main` (759a866). Importer
unchanged (63): no new import. Asked for by the owner, who could never get near one.
Written and tested without a disc or the decomp at hand.

- It held the middle of its circle as a spot on the screen and added the camera back
  every frame, so it went wherever the camera took Alucard. The middle is now in room
  px (`ecto::place` in `enemy.cpp`), where the room placed it, or where the Lesser
  Demon called it up. The circle, bob, speeds and its swelling when he swings are as
  they were.
- **It was written that way as the original's behaviour.** The owner's word goes over
  it here; don't put it back on the screen.
- A circle in the room can dip out of the window that enemies live in while its middle
  is still inside, and one let go there wouldn't come back until its spot had left and
  re-entered. So it is let go by its middle, not by the blob (`leaving_point`).
- No other enemy keeps a spot on the screen this way (looked for `cam_x`/`cam_y` added
  to a place across `core/src`; the rest only appear or are aimed there once).

Tests: `tests/ectoplasm_tests.cpp`, which the old code fails.

To see with the disc: in the Long Library, walk past one: it stays circling where it
is, and can be reached and struck. The one the Lesser Demon calls up stays where it
came out.

## Done 2026-12-30: the Dhuron's lightning and the flames it ends in

Branch `claude/dhuron-flame-c209on`, on top of `main` (759a866). Importer unchanged
(63): no new import. Asked for by the owner, who saw its flame and explosion glitch.
Written and tested without a disc.

- **The flames.** Beaten, it falls into seven pieces that each turn into a small
  explosion. On the frame a piece turned, it was drawn upright in palette 0, and on the
  next as whatever the explosion's set has under the piece's number: two wrong pictures
  for each piece. Now a piece keeps its look to its last frame and `burst_into_flame`
  (`enemy.cpp`) leaves nothing of it. Each flame starts on the same frame as before.
- **The lightning** it calls into its sword. `iatan2` counts from 0 to a full turn, but
  the turn toward the sword was worked out as if from half a turn back to half a turn on,
  so a bolt that had passed its mark could turn away from it and curl about. It turns the
  short way now (`turn_between`, `trig.h`; the agunea's bolt already did). The dots where
  its triangles meet were added in twice, a bright line across each piece; it is drawn
  with `shade_quad` now, which draws each once.
- **Others with the same faults**: a beaten Bone Scimitar's bones
  (`update_bone_part`) and the Discus's pieces as they flare (one wrong picture each), and
  the threads of lightning about the Lesser Demon's blast when it flies right.
- Not changed: `draw_pic_quad` (`render.cpp`) still adds the dots on its seam twice.

Fewer random numbers are drawn by a bolt that doesn't curl, so the state hash of a run
in which a Dhuron calls lightning, or the demon blasts to the right, changes.

Tests: `tests/dhuron_tests.cpp`; the old code fails all four.

To see with the disc: beat a Dhuron in the Long Library, facing it both ways; each piece
goes up in a clean flame. Let one call its lightning (stay over 80 px off): it comes down
to the sword, and the glow rises off it.

## Done 2026-12-30: names of enemies and finds at the top right

Branch `claude/enemy-name-top-right-9eynqj`, on top of `main` (759a866). Importer
unchanged (63): no new import. Asked for by the owner: the names the Faerie Scroll gives
were at the bottom right and those of money and items at the bottom left, as in the
original, under the phone's controls. Written and tested without a disc or a phone.

- `Game::draw_notice` puts the box in the picture's top right corner, `HUD_EDGE` in like
  the health display on the left; in a picture too narrow for both (about 270 px for the
  longest names) it goes under that display. Enemies' names are green, all else blue
  ("Magically sealed." too). There is one box: a new line takes the last one's place.
- `SafeMargins` has a `right` now (rounded corners, a camera on that side).
- It is drawn after the room's black bars, which would else cover it, and not while
  someone talks or the librarian's card, shop or lists are up: those are up there too.
  Its frames wait meanwhile, so the glasses Maria gives are named after her talk.

Tests: `tests/enemy_name_tests.cpp`, on eleven screens with the buttons' real places; the
old drawing fails it.

To see on the phone, held sideways and upright: strike something new with the relic on,
and pick up money and an item; the box's frame is whole over a room with a bar and one
without.

## Done 2026-12-30: no entrance trees in the librarian's room, and its own pieces

Branch `claude/librarian-room-trees-6mp3y2`, on top of `main` (759a866). **Importer 64: a
new disc import is needed** (the app does it by itself where the manifest's .cue is still
there; else choose the disc again). Asked for by the owner, whose screenshot shows two of
the Castle Entrance's front trees over the librarian's room. **Written without a disc: the
new pieces have never been seen.**

- Object 17, `background_block`, picks a kind from a table, and each stage has a table
  of its own. `bg_blocks.cpp` has only the entrance's, and read every stage's numbers
  with it. The library has no pictures of its own for those blocks either (it isn't in
  `object_sets` of `sprites.json`), so it fell back to the first room's stage's: the
  entrance's trees, in the entrance's colours. The Clock Tower (nz1) had the same mix-up,
  with pictures from its own set 1 where the original uses its set 2.
- `has_own_block_kinds` names the game's stages with other tables, and the entrance's
  kinds stay at the entrance (no3, np3). A mod's own stage may still use them.
- The library's and the Clock Tower's blocks are now drawn by their own lists,
  `lib.bg_blocks` and `nz1.bg_blocks` with their `bg_block_anims`, read from LIB.BIN and
  NZ1.BIN: the way the Outer Wall's already were, in one kind for all three
  (`Kind::StageBlock`, was `OwBgBlock`). The librarian's room takes pieces from his own
  set (11). The Clock Tower's need its set 2, which the importer now cuts.
- A row that isn't in the list, or a list that isn't loaded, draws nothing and the play
  check lists the object. A row that uses DRA.BIN's set 6 or 12 is drawn as the room
  foregrounds are (`draw_shared_frame`).
- The lists' places on the disc come from the decomp's addresses, and fit between the
  tables around them; they weren't read from a disc here. The reversed stages
  have lists too, to add with those stages.

Tests: `tests/block_kinds_tests.cpp`. It goes through `object_types.json` for the
entrance's trees (the old code fails it), and plays both lists with made-up rows.

To see with the disc: `requiem_disc import`, then the librarian's room: no trees, and what
its two blocks show, in the right place and colours, one of them probably moving. The
Clock Tower's blocks, in front of Alucard. The entrance's trees as before. Wrong or
missing pieces would mean an offset in `game_tables.json` (LIB.BIN 0x9FC and 0xA28,
NZ1.BIN 0xCF0 and 0xD08), or set 2's page shift. State hashes of runs through either stage
change, and `regression.sh` will report the importer's new files.

## Done 2026-12-30: the numbers of blows and cures, as in the original

Branch `claude/damage-numbers-a1fya9`, on top of `main` (759a866). Importer unchanged
(63): no new import; the figures and their colours were in the cache already (`fxpages`
page 1, palettes 0x1B0-0x1B8). Asked for by the owner. Written and tested without a disc.

They were the debug font, rising for 40 frames. Now `hit_numbers.h` has the original's two:

- **What he loses or is given** swells twice as it rises from him, waits, and at its 44th
  frame flies to the health display in 16, small, with a loop and dropping specks. It lands
  at the 60th, right under the HP; the HP shown starts to count at the 64th (`HudState::hold`,
  which was there already). It swells twice there, rests, and is pulled apart: 107 frames.
  Red; a cure green; a blow that takes nothing a blue 0. It stands on the screen.
- **What his blows do** (Spirit Orb) shows half way between the two boxes that met, rises
  half a pixel a frame for 63 frames and flickers between two colours. A plain number falls
  together out of a flat smear; a critical one swells under "CRITICAL!!"; new: "GUARD" on
  what is immune, and in blue what an enemy drinks.
- **Drawing only.** His HP, death, saves and cures go by `status_.hp`, which changes at
  once as before; state hashes are unchanged.
- While "LEVEL UP" shows, his own go on and the others wait. A new room has none (they
  used to keep the last room's place).

From the decomp's code: the figures' places, every size, time and way, the palettes' numbers,
who gets which. Ours or worked out: that the numbers on others move with the room (their
flags are the disc's); that the landing place moved along with the display, which stands
higher here (`kPlaceX`, `kPlaceY`: its distance is the original's); the way there by straight
fractions, within a pixel of the original's. The original has a fourth, violet kind for him
that we found nothing making.

Tests: `tests/hit_numbers_tests.cpp`, which the old code fails.

To see with the disc: be hit (number to the display, then the count), drink a potion, and
with the Spirit Orb strike something plainly and critically. The original shows no number on
enemies whose table flags have 0x04000000; ours goes by the disc's flags too, so if some
boss shows none, that is where to look (`Game::hit_enemy`).

## Done 2026-12-30: the ending never reads a closed game's lights

Branch `claude/fix-ending-lights-loop-663yrj`, on top of `main` (32a0406). Importer
unchanged (63): no new import. Asked for by the owner, whose Mac ran `core_tests`
without end in `test_ending`. Written and tested without a disc or a Mac.

- `render.cpp` keeps pointers to parts of the Game being drawn (the `set_` functions of
  `render.h`), set by `Game::render` as it draws the world. The ending draws Alucard
  without setting them, so he was drawn with those of the last world drawn, even from a
  Game destroyed since: a ring of light with a size read from freed memory is the
  endless loop. An AddressSanitizer build shows the read (`TransformFx::active` first,
  then the lights) with the closed Game on the heap; on the stack, as in `core_tests`,
  it can't see it, and there it was luck whether the test ended.
- Now `Game::render` holds a `LentForOnePicture`, which takes all of them back when the
  picture is done. **A new `set_` function that is given a pointer into the Game goes in
  its destructor too.** The ending sets the one thing it needs, the sprite bank his
  cloak's colours are looked up in.
- Seen in play: a light, a change's ripple or his being hidden in the last picture
  before the ending no longer stays on him, frozen, on the cliff.

Tests: `test_ending` in `tests/hit_glow_tests.cpp` (the old code fails it in any build),
`test_ending_colours` in `tests/hero_drawing_tests.cpp`.

To do on the Mac: `ctest` in the Debug build; `core_tests` should end within seconds.
With the disc: `tools/regression.sh` unchanged, and the ending after Richter's death
shows Alucard in his cloak's colours.

## Done 2026-12-30: an icon for the iPhone app

Branch `claude/ios-bat-icon-jo964d`, on top of `main` (24272e6). Importer unchanged
(63): no new import. Asked for by the owner, who chose the picture. **Never built in
Xcode**: written where there is none.

- A pixel bat in front of the moon, original art drawn by `tools/app_icon.py`, in the
  new `platform/sdl3/ios/Assets.xcassets`. One 1024 x 1024 picture; iOS makes the rest.
- `platform/sdl3/CMakeLists.txt` (iOS only) gives the target the catalog as a resource
  and names the icon (`ASSETCATALOG_COMPILER_APPICON_NAME`). Bundle id, team and
  `Info.plist.in` are as they were; Xcode adds the icon's own keys to the plist.
- It is the only binary picture in the repo. `tools/check_clean.py` lets it through by
  its whole path (`OWN_PICTURES`); any other picture there is still reported.
- The Mac app has no icon yet.

To do on the Mac: `cmake build-ios` (`docs/IOS.md`), then build and run over the
installed app, never deleting it, as its saves would go. The build log should have a
`CompileAssetCatalog` step and the Home Screen the bat. No such step would mean that
CMake didn't pass the catalog on as a resource: look for it under the target's Build
Phases > Copy Bundle Resources.

## Done 2026-12-30: the Long Library's name on the way in

Branch `claude/library-area-name-1tmjut`, on top of `main` (ce7503d). **Importer 63: a
new disc import is needed** (the app does it by itself where the manifest's .cue is
still there; else choose the disc again). Asked for by the owner, who saw no name on
first entering. Written and tested without a disc.

- The library's rooms place the name's object (`stage_name_popup`, type 9) like the
  other areas', but `Game::stage_name_state` knew no flag for stage lib, so it took the
  stage for one without a name; and the importer never cut its letters. It now has
  `UpperFlag::LibraryName` (saved in the `upper` line, last in the list, so older saves
  read as before) and the `stage_name` rects, cut where every other stage's are, with the
  bank of the room its object stands in (`"object 9"`).
- Shown once, as elsewhere: a game saved before this shows it on the next way in.
- Every other stage whose rooms place the object already had both. The new test goes
  through `object_types.json`, so a stage added without its flag or letters fails it.
- The name's rows draw random numbers as they drift apart, so the state hash of a run
  into the library changes (`BASELINE.md`'s scenarios don't go there).

Tests: `tests/area_name_tests.cpp`, which the old code fails for lib alone.

To see with the disc: the import prints `sprites: lib stage_name from graphics bank N`
without "(a guess ...)"; coming in from the Outer Wall, the box opens and the library's
name is whole and in the other names' colours; it doesn't come again on a second visit.
Wrong letters would mean the bank or the page 0x11 rects differ for this stage. Which
rooms hold the object is the disc's: `grep -l stage_name_popup CACHE/packs/*/rooms/lib_*`.
## Done 2026-12-29: no throw without the hearts for it

Branch `claude/subweapon-hearts-cws920`, on top of `main` (ce7503d). Importer
unchanged (62): no new import. Asked for by the owner; written without a disc.

- Up and an attack with too few hearts used to fall through to the ordinary attack of
  that button's hand, with its swish and one of his cries, which looked and sounded
  like a throw that failed. Now nothing comes of the press: no pose, no swing, no sound,
  and he goes on walking or jumping (`Game::decide_attack` in `game_hands.cpp`).
- **Not as in the original**, which does attack with the hand's weapon there. So with a
  sub-weapon and too few hearts, a weapon only swings without Up (Up and a side too).
- As before: spells and their commands, the shield (its button still raises it), Up and
  an attack with no sub-weapon, and a throw refused for another reason (as many out as
  there may be, time already stopped), which still attacks with the hand.

Tests: `tests/no_hearts_tests.cpp`, which the old code fails.

To see with the disc: spend the hearts, then press Up and an attack standing, walking
and in the air: nothing seen or heard. Take a heart or two, and it throws again.
## Done 2026-12-29: the name being typed sits on its line

Branch `claude/name-entry-letters-d7xzmo`, on top of `main` (ce7503d). Importer
unchanged: no new import. Asked for by the owner; written and tested without a disc.

- **The letters** of the name (new file and rename share the screen) were drawn 8 px
  above their row: `72 - 8` in `FrontEnd::draw_menus`. They are at 72 now, and the
  disc's own blinking cursor with them (`kNameX`, `kNameY` in `front_end.cpp`). The
  grid of letters below hasn't moved.
- **The gold line** under the letter to come is gone. It was ours, not the original's.
  The blinking cursor still shows the place; the gold frame round the chosen letter
  of the grid, and in the other menus, stays.

Test: `test_the_name_on_its_line` in `tests/menu_tests.cpp`, which the old code fails.

To see with the disc: the name in the middle of its line. The 8 px come from the
code's numbers, not from the window's picture, which wasn't at hand; if it is a pixel
or two off, `kNameY` is the one number to change.
## Done 2026-12-29: the wolf level as he changes, and whole as he changes back

Branch `claude/wolf-changes-oc7zrn`, on top of `main` (ce7503d). Importer unchanged
(61): no new import. From the owner's own play; written without a disc.

- **The back end that went up.** Facing left and off the ground, the wolf's tilt was
  turned over every frame (`place_hind_legs`, `wolf_body.cpp`: 0x800 became 0, then
  0x200). So in the hop that ends the change his hind legs went up 8 px and his body
  turned over, until he landed. It now keeps its tilt in the air. Changing in the air
  and every jump and fall to the left had the same fault; facing right had none.
- **The wolf that broke up.** His pieces are placed only while he is the wolf. Turning
  back at a dash he slides on (some 35 px, more with the Power of Wolf) while the ripple
  still shows the wolf, and only the front legs went along. The pieces now remember where
  he stood when they were placed (`WolfBody::from_x`, `from_y`) and are drawn as far from
  him as they were then. So they also keep up with what moves him after his own step:
  a lift, running water, the next room.
- While he turns back the wolf keeps the pose he had; sliding from the flat onto a slope
  he isn't tilted anew. The copies behind a dash still go at once. TODO(verify): the
  original on both.
- Only pictures: nothing he can do has changed.

Tests: `tests/wolf_tests.cpp` (the change on the ground and in the air, both ways; slopes,
ledges and jumps against their mirror image; turning back at a dash and out of a leap,
with and without the Power of Wolf). The old code fails all three.

To see with the disc: change on flat ground facing left, then right: level through the
hop and down. Jump as the wolf to the left. Dash and change back, both ways, on the
ground and in a leap: one whole wolf sways and becomes Alucard. If the back end still
rises facing right, it is the pose held during the change (animation 0xE8, pose 4), which
only the disc's pictures show.

## Done 2026-12-29: the Doppelganger's stones in line with the floor

Branch `doppel-stones`, on top of `main-castle` (2a11a01). Importer unchanged (61):
no new import. From the owner's own play and picture; written without a disc.

- The blocks that shut both doorways (`DopBlock`, `doppelganger.cpp`) rested 8 px too
  high. The original keeps a block's middle and draws the picture about it; ours took
  the same number for its top. They now rest with their middles at 152, 136, 120 and
  104, each filling its row of tiles from the floor (160) up to the ceiling (96).
- What stops him was right and hasn't moved, nor have the tiles changed under them.
  Each block falls 8 px further than before, as far as in the original, and slides out
  level with its row when the fight is over.
- Stones that shut other fights don't have this fault. The Lesser Demon's walls
  (`DemonWall`) rest where the original's do. Slogra and Gaibon's (`TwinBlock`) are
  drawn and stand by the same middle, in whole tile rows; their heights are the
  disc's, not looked at here. Richter's room has none.

Tests: `test_doppelganger` in `tests/core_tests.cpp`, which the old code fails.

To see with the disc: come in from the left and from the right; both stacks should
stand on the floor and meet the ceiling, with no line of the doorway left showing.

## Done 2026-12-29: the grates of the Outer Wall's lift, and its notice's light

Branch `outer-lift`, on top of `main-castle` (2a11a01). **Importer 62: a new disc
import is needed** (the app does it by itself where the manifest's .cue is still
there; else choose the disc again). Written and tested without a disc.

- **Grates.** The three doors onto the lift's shaft (room 13, tile column 21, rows
  49, 97 and 129) stopped him and made their sound, but nothing drew them. In the
  original (`func_us_801BB984`) each is a 13 x 48 px grate, its corner 12 px left of
  and 24 px above the object, in two parts that meet along a slope, at priority 0x69.
  Open, the upper part has gone up 20 px and the lower down 14, a pixel a frame, and
  a corner of each still shows. Ours do the same: `Mechanism::raised` and `sunk`,
  `draw_lift_grate` in `render_outer_wall.cpp`. Only pictures: the tiles still stop
  him from the first frame, and neither number is in the state hash. The picture is
  the new rect `lift_grate` (page 0x12, palette 0x209, bank 2, the tower's own);
  without it, plain bars. The secret lift behind the cracked wall has no grate in
  the original.
- **Notice** ("Elevator activated."). Its band of coloured light was a plain box.
  The original lets it through only where the letters' shadow has been drawn, so on
  the letters alone; ours is now cut to the same shapes (`draw_lift_notice`).

Tests: `tests/lift_tests.cpp` (shut, sliding, open, the cage called to another
floor, no picture, every frame of the notice).

To see with the disc: a grate across the way in at all three floors before the
lever is struck, in the right colours and standing in its opening with no gap; it
opens where the cage stands and shuts as it leaves; the notice's colours stay on
the letters, with no box or halo about them.

## Done 2026-12-29: a television or monitor, by cable or AirPlay (iOS)

Branch `ios-external-display`, on top of `main-castle` (2a11a01). Importer
unchanged (61). Asked for by the owner. **Nothing of it was compiled for iOS or
seen on a display yet**: see "To check on the Mac" below.

- **What it does.** The game fills the display in its own shape; the phone or iPad
  keeps the touch controls and a line of text ("PLAYING ON THE SECOND SCREEN", or
  "TAP TO START" at the title). During an import both show the picture.
- **How iOS gives it** (`platform/sdl3/ios/external_display.mm`). The display is a
  window scene of its own, "external display, non-interactive"; a window on it
  replaces the mirroring. Up to iOS 26 it comes by itself, to the delegate that
  Info.plist names. Built with the iOS 27 SDK an app only gets it on iOS 27 after
  `registerSceneAccessory:` on a view controller (Apple: "Presenting content on a
  connected display"); we use SDL's. Overscan compensation is off, or iOS leaves a
  black edge on some televisions; what those cut off moves the health display in.
- **Info.plist:** the display's role, and `UIApplicationSupportsMultipleScenes` is now
  true. Sources differ on whether the display's scene comes without it. It lets an
  iPad open a second window of the app, which SDL can't fill: it is closed again.
- **The window** is SDL's own (`BigScreen` in `main.cpp`), with a second renderer. SDL
  allows one window a display, so it waits until SDL lists the display.
  `Canvas` is the old drawing code, now once per window; the Mac's pictures are the
  same pixel for pixel.
- **What is decided** is in the core, without any OS code: `display_out.h`. A window is
  opened only while the app is in front (Control Center, where AirPlay is started,
  puts it behind), closed before anything more is drawn, and tried five times.
- **The pace.** The loop waits for the display alone. The phone's own picture is drawn
  only when it changes (`PhoneRedraw`), so its rate is not in the way, and
  `FramePacer` starts afresh when the screen changes. At 50 Hz, as at any rate
  that doesn't go with 60, the clock decides.
- "Fit to screen" takes the display's shape. On a display the picture is never cut
  down to a whole number of times its size. The file menu keeps black at its sides
  on a wide screen, as on the phone.
- Not the dual screen feature for other systems: that one waits for the owner.

Tests: `tests/display_out_tests.cpp`. The loop itself was run here on Linux with a
pretend display (SDL's dummy driver) coming and going, also behind the app.

**To check on the Mac.** Two source files and Info.plist changed, so the project must be
made again; Xcode does that by itself on the next build, or by hand:

1. `grep -E "REQUIEM_IOS_(TEAM|BUNDLE_ID)" build-ios/CMakeCache.txt` and
   `grep -m2 -E "DEVELOPMENT_TEAM|PRODUCT_BUNDLE_IDENTIFIER" build-ios/Requiem.xcodeproj/project.pbxproj`.
   If the team or the app's ID stands only in the project, give it to CMake in the next
   step (`-DREQUIEM_IOS_TEAM=... -DREQUIEM_IOS_BUNDLE_ID=...`), or it is lost. Both must
   be the same afterwards: another ID would be another app, without the saves.
2. `cmake -S . -B build-ios`, then compare step 1's lines again.
3. `xcodebuild -project build-ios/Requiem.xcodeproj -scheme requiem -configuration Debug
   -destination 'generic/platform=iOS' CODE_SIGNING_ALLOWED=NO build`
4. `plutil -p` on the built app's Info.plist: it names `RQExternalDisplayScene`.
5. Build and test the Mac app as always.
6. In the Simulator, if its I/O menu has External Displays (one report says that the iOS 27
   ones never pass it to an app): choose 1920x1080, start the game, choose Disabled
   and again, and look at the log for "external display: 1920 x 1080" and "gone".

**Only a real display shows** (install over the app, don't delete it): whether the scene
comes, by cable and by AirPlay; no black edge; an even pace (Debug Info's lines are on
the display); sound there; a gamepad and the touch controls; pulling the cable in
play; stopping AirPlay; locking the phone and coming back; joined before the start; an
iPad. If the display only repeats the phone, Debug Info's third line says how far it got.

## Done 2026-12-29: the warp rooms and their corridors silent

Branch `quiet-warps`, on top of `main-castle` (d957227). Importer unchanged (61).

- The owner's last word on it (Dec 29, replacing the half volume asked for that
  morning): no music in the warp rooms, nor in the corridors that lead to them, as in
  the original. `Game::quiet_room` is every loading room and all of stage wrp; the
  song fades with the picture on the way in, as at any red door, and the area's own
  starts as he comes out. `warp_area`, `corridor_area` and `WarpRoom::area` are gone.
- Save rooms and the map screen keep their half volume.

Tests: `test_to_the_warp_room_and_back` in `tests/quiet_door_tests.cpp` listens at the
speakers; `test_warp_music` and `test_warp_ride` in `tests/pace_tests.cpp`.

## Done 2026-12-29: his fists' reach, a still shield, no flash after a hit

Branch `alucard-body`, on top of `main-castle` (24b4500). Importer unchanged (61):
no new import. From the owner's own play; written and tested without a disc.

- **Fists** (`fist_weapon` and `attack_box` in `player.cpp`). The empty hand's
  boxes were a guess: 25 px in front at chest height, whatever the stance. The
  original's go to 35 standing, 28 crouching, 37 in the air, and strike low from a
  crouch and in a falling punch. Ours are now a pixel roomier than those, on the
  same poses, and go on to the front edge of the pose's frame (`frame` in
  `alucard.anim`, at most 44 px): as far as the fist is drawn, as the owner asked.
  The gloves' own boxes, from the disc, go on to it as well. Enemies, candles and
  walls all meet this one box; theirs were not the cause. The original's exact
  boxes sit in DRA.BIN after his own hitboxes (0x800B0188), not imported.
- **Shield** (`ShieldState::hold`). A held shield played its walking steps by its
  own clock, out of step with him, and each step draws it elsewhere: the shaking.
  In the original it never plays by itself, its step is his pose. In the air ours
  does that now. On the ground it is held still, walking too, with the standing
  picture and guard: the owner's wish, where the original swings it with his arm.
- **Flash.** The original doesn't blink him while he can't be hurt; that was ours
  (`Game::blink_hidden`), and it is gone, with `Player::unblinking`. How long he
  is safe hasn't changed. The red or element colours of the blow itself and the
  lights of poison, curse and the like are the original's and stay.

Tests: `tests/alucard_body_tests.cpp`, which the old code fails in every part.

To see with the disc: punch a candle from the fist's end, standing, crouching and
in the air; walk about with each shield out, and stop and turn (is the standing
picture right on the walking body?); take a hit.

## Done 2026-12-29: no music in the corridors between areas, and the rock heard

Branch `quiet-doors`, on top of `main-castle` (24b4500). Importer unchanged
(61). From the owner's own play; written and tested without a disc.

- **The music in the corridors** (loading rooms, behind the red doors). There were
  two faults, one after the other:
  - The song was meant to fade out over 16 frames once he was inside. But the game
    asks for silence as the corridor is loaded, so the song was dropped, and when
    play went on the fade asked for it again: it started over and was heard for a
    quarter of a second. How much was heard hung on how fast it was read.
  - The app read "no song" on its worker thread like any other, a frame or more,
    with the volume already back up: the end of a fade could be followed by a
    moment of the old song in full. A scene that stops the music had this too.
- **Now** the song fades with the picture as he leaves for the corridor and is out
  before the room changes (`Game::music_leaving`), and in there no song and no tune
  is asked for and the volume is 0. The app's side is `song_feed.h`: silence is set
  at once, together with the volume. Save rooms, warp rooms and the corridors to
  them were left as they were (the last two are silent since: `quiet-warps`, above);
  a familiar still finishes what it is saying, but the
  faerie's song stops at the door. The original does fade the song inside (its
  SET_UNK_80); the owner wants none there.
- **The rock by the gallery door** (`weight_tall`) moves without a sound in the
  original, in both Entrances. The owner wants it heard: STONE_MOVE_A, the sound of
  the Entrance's gold door, every 16 frames while it moves, from where it stands on
  the screen. It is one sound for the two weights.
- **Also, as in the original's later Entrance:** the gold door and the caverns' door
  grind as they sink (STONE_MOVE_A and _C every 16 frames), the caverns' door starts
  without a click and the gold door's switch clicks. We had the first Entrance's
  sounds in both. In the first Entrance the two doors sink silently, as there.
- **Seen, not changed:** the clock room's hands grind at volume 0x40 in the original
  (`func_us_801CCAAC`), at full in ours.
- The state hash (`BASELINE.md`) of a run that goes through a corridor may change:
  the fade's counter is part of it and no longer runs there.

Tests: `tests/quiet_door_tests.cpp` plays through the doors with the real mixer and
listens to what comes out, with songs that are read fast and slowly, turning back,
and straight through; `test_weights`, `test_weight_heard_only_moving` and
`test_sinking_doors` in `tests/gate_tests.cpp`. All fail on the old code.

To hear with the disc: any red door, both ways, slowly and at a run; the rock from
the switch to the top; then leave and come back.

## Done 2026-12-29: dying while time is held, and the axe in the axe armor's hand

Branch `stopwatch-axe`, on top of `main-castle` (24b4500). Importer unchanged (61):
no new import. Two faults from the owner's play.

- **The stopwatch** (`stopped_time.cpp`, used by `Game::update_entities`). Every
  enemy but drops and the shared explosions stood still, the beaten too, so a death
  waited for time to run again. Now, as the original's `st_update.h` has it, a beaten
  one runs its death at once. With it goes what belonged to it (weapon, limbs) and
  everything its death throws out (`Enemy::loose`, set on what a dying one makes, so
  a new enemy's pieces need nothing more). An enemy with a life of its own is never
  set loose: a new one goes into `lives_by_itself`. Experience, the kill and the drop
  came at the blow already.
- **Also as the original**: the living stand still, but their hit flash and stun run
  out, they are removed when far off screen, and one that comes into view gets its
  picture. Flags in the disc's enemy table let some go on (0x2000), or go on at a
  quarter of their pace (0x200); which ones only the disc tells. By hand the original
  lets Richter, the Mudmen, the ape called by a button and a few glows go on.
- Not as closely followed: a part moves with its owner here, where the original has
  flags for each; Richter's thrown weapons may stand still there.
- A spell that holds the world and the talks still hold everything, as before.
- **The axe** (`draw_enemy_body`). The knight's own picture has the axe. Over it lay
  the plain box that stands in for a missing picture, drawn for `AxeKnightReach`, the
  unseen hitbox of that axe. With the disc's pictures in, whatever shows no picture
  (frame 0) now draws nothing. The same box was there for the Sword Lord's sword, the
  spear guard's spear, the owl knight's sword, the ape's fist and others without a
  case of their own. A set that is asked for and missing would still show as a box: the
  test player reports those, but passes over `dra0`, which is why it never told of this.

Tests in `tests/stopwatch_tests.cpp`: every enemy that can be placed without a disc,
beaten with and without the watch; a neighbour, the owl and the living wait; the
flags; the axe knight with its axe; no kind draws a box for no picture. The Skull
Lord is left out: its outline loops for ever without the disc's tables (older).

To see with the disc: an axe armor of the Outer Wall or Colosseum walking and
swinging; the stopwatch, then killing a few kinds, one of them made of parts; a boss
under the stopwatch, which may go on slowly.

## Done 2026-12-29: the Outer Wall's sky at every camera, and the relic box's one blue

Branch `outer-sky-relic`, on top of `main-castle` (24b4500). Importer unchanged
(61): no new import. From the owner's play and video. Written and tested without
the disc.

- **The dark strip beside the tower** (`draw_outer_wall_weather`, `sky_columns`).
  Where the sky begins was worked out on the original's 256 px screen by the
  game's camera, then moved into the picture by scenery's offset. Near a room's
  end the two part: the picture stops there while the game's camera goes on, by
  up to half the extra width (42 px on the owner's phone, twice that at 16:9), so
  the sky began that much too far right; and when its beginning lay past the
  original's right edge there was none at all. Its openings are now places in the
  room (`Mechanisms::open_sky`), found again each frame from the picture itself.
- **The rain** fell over the original's screen alone. In a wider picture it is
  repeated every 256 px, as thick everywhere. The fog now drifts with the
  picture, not with the game's camera.
- **The Clock Tower's clouds** left the sides bare from 384 px of width on, as
  they drifted: columns are added each side. The chapel towers, the Keep, the
  Marble Gallery, Olrox's Quarters and the Entrance go by scenery's camera and
  reach both sides (read, nothing changed).
- **The "Obtained" box** (`Game::draw_relic_message`) was a blue half over a
  green-blue half, both see-through, so over many rooms it read as two blues. It
  is one dark blue now (0, 0, 64), at every moment of its opening, and solid once
  open: the floor's edge often lies right behind it. The original lays two
  see-through gradients there, blue from below and green from above; the one blue
  is the owner's word. Its rows are the original's, 155 to 179 (they were 150 to
  170). The corner's box for items and the message boxes have code of their own
  and one colour each: unchanged.

Tests: `tests/open_sky_tests.cpp` (its own program): a tower like the video's,
walked in and out 3 px a frame at ten widths from 256 to 1024, in rain and on a
clear night; the rain's spread; openings in two parts; the clouds; the box over
plain, brick and mixed rooms. 52 of its checks fail on 24b4500.

**To see with the disc:** the Outer Wall's rooms with a red door at the left, from
the door to the edge, in each weather, and the rooms further down whose sky begins
elsewhere (objects `ow_sky` 1, 2 and 4: where both of their openings are on the
original's screen the space between is sky too, as the original draws it).

## Done 2026-12-29: no box on a floor opens a hole in it

Branch `gate-platform-2`, on top of `gate-platform` (b035f8b). Importer unchanged.
The same hole was there for every other solid object on a floor: `gate-platform`
closed it for the one-way ones (switches, lifts, ledges), this for the full boxes
(movable boxes, the Fishhead, stone doors, ice). With him inside one, the floor
under it holds him, and its sides push him out as before. The ceiling check has no
such hole.

Tests in `tests/gate_tests.cpp`: `test_floor_under_any_box` (every kind, 1 to 48 px
high, from 0 to 15 px up) and `test_in_the_whole_room`, the gallery door's room in
its real shape, in both Entrances and at three widths: on foot and as the wolf from
the door, bat and mist on the switch, and what is kept through leaving, saving and
loading, by the door and up from the far side below.

## Done 2026-12-29: falling through the ledge by the gallery door

Branch `gate-platform`, on top of `main-castle` (7cc891c). Importer unchanged
(61): no new import. The owner fell through the ledge the weights' switch stands
on (no3_15 and np3_15), so the switch couldn't be pressed.

- **The cause** was in `Player::collide_pass`, not the room: the ledge's tiles are
  solid (0x03 at 432-511, 160). The switch is a one-way solid 8 px high standing
  on them. Walking into it, his feet found the ledge but the switch right above
  it, which counted as "no open floor here", so nothing held him. A hop that
  came down into it did the same; only landing on its top worked.
- **Now** a one-way solid never blocks the floor under it, and one no more than
  8 px high lifts him on top as he walks into it, as the original's
  `GetPlayerCollisionWith` does. This goes for every switch of the kind.
- The weights stay as left through rooms, saves and both Entrances, as before.

Test: `test_ledge_with_the_switch` in `tests/gate_tests.cpp` walks and hops onto
the switch from 30 places in both stages; the old code fails it. The older tests
dropped him from above, which hid this.

To see with the disc: out of the gallery door, walk left onto the switch.

## Done 2026-12-29: enemies unhurt by a shield, and how often holy water burns

Branch `shield-holy-water`, on top of `main-castle` (fc913b0). No importer
change, nothing new from the disc. From the user's own play; written and tested
without a disc.

- **Shields** (`game.cpp`, `resolve_combat`). A raised shield struck whatever it
  met for 1: the enemy flashed, froze for the shield's stun, cried or was knocked
  back, a blow was heard, and one with 1 HP left died. In the original a shield
  meets only what is marked as stopped by one, so an enemy's body is passed over.
  Now it strikes only shots (`breaks_on_shield` in `shield.cpp`, a list of kinds:
  add a new enemy's shot there). An enemy, a part of it, a weapon in its hand, a
  boss or a jar is left as it is; a blow that is stopped gives the clang alone.
  As before: the Alucard Shield with its power on strikes, the Shield Rod's
  spells, and what the Iron, Herald and Fire Shields do (the lightning still
  answers every blow the Iron Shield stops).
- **Holy water** (`subweapons.cpp`). The vial, its four flames and the daggers all
  hit through one of an enemy's waits, so with the table's 32 frames only one of
  them could burn it at a time. In the original each piece takes one of four
  numbers, the least used (`func_80118894`), and an enemy waits out each number
  apart. Ours do so now (`SubShot::slot`, shared with the axe and the others,
  which had it already). Hits on an enemy that stands in it: 3 before, 9 now, and
  9 by the original's rules (each flame 2, the vial 1).
- **Also as in the original, found on the way:** the four flames burn on the spot
  where the vial broke (they stood in a row, 12 px apart: a guess of ours); the
  broken vial still hits for its last 20 frames; it lands on the floor's surface,
  not up to 4 px into it; a flame hits from its first frame, 16 times.
- **The same cause elsewhere:** three daggers thrown quickly could lose a hit; mended
  with it. The axe, cross, bible, stone, vibhuti and agunea never had it. Nor
  does Richter's holy water, which hurts Alucard: his own safe moment decides.

Tests: `test_holy_water_hits` in `tests/core_tests.cpp`, `test_enemies_unhurt` in
`tests/shield_tests.cpp`. Both fail on the code before.

Not settled without the disc: whether some shot is missing from the list (it would
be stopped with a clang, and not broken).

To look at on the phone:
1. Hold a shield against a skeleton, an axe knight and a boss: the clang, no flash,
   no stagger. Bones, axes and fireballs still break on it.
2. Holy water under a big enemy, with the Spirit Orb on: about nine numbers.
3. The flames: one fire of four, on the floor, where the vial broke.

## Done 2026-12-29: green fire, the light of poison, quicker lights after a boss

Branch `lights-fire-poison`, on top of `main-castle` (fc913b0). Three of the
owner's faults from playing on the iPhone. The importer's version is unchanged
(61): no new import. Written and tested without a disc.

- **Green fire** (`update_puff_opaque` in `enemy.cpp`, the original's
  EntityExplosionPuffOpaque). Every stage used the Castle Entrance's flames. Their
  colours lie at palette 0xD0 there but at 0x2E0 in the other stages, where 0xD0
  holds the scenery's colours. `flame_look` now dresses them by stage, and they
  move as the stage has them: in the Laboratory (nz0) and Clock Tower (nz1) they
  rise where ours sank. All who use them: the axe knight and the dying Gaibon in
  the Laboratory, Karasuman burning away (his flames also fade and fly off
  faster), and the second Entrance (np3), whose merman burst was cut from the
  Bloody Zombie's set.
- **An axe knight beaten** lets out six flames that fly apart
  (`create_explosion_puff`); ours let out one that sank. In Marble Gallery the
  original names no picture for them, so nothing of them is seen there. His other
  explosions and the pieces of his armour were right already.
- The Laboratory's six-flame pictures are its overlay set 11 (page shift 0x57),
  which the importer doesn't cut. The Entrance's set 9 stands in
  (`ENTRANCE_BURSTS`), in the Laboratory's own colours. The decomp calls both
  `e_explosion_g`; that they are the same picture is not proved without a disc.
- **Poison** turns him purple. A shimmer's way of mixing was read from the wrong
  bits of its row (`hero_light_look`): poison's green light was added instead of
  taken away. A curse and a dark blow had the same fault. All the other lights
  on him (healing, burning, a level gained...) and the outlines were added at a
  quarter and are now added whole, as in the original: **four times as strong**.
  Being turned to stone doesn't go this way.
- (Wrong, undone Dec 30: see the top.) **The lights before a boss's Life Max Up** matched the original, 367 frames (6.1
  seconds). **The owner finds that too slow, and that goes first**: ours takes
  125 (2.1 seconds). `boss_prize::pace` runs up to five frames in one while the
  rings only drift; the closing in and the glow keep the original's pace.

Tests, in `tests/play_fault_tests.cpp`, each failing without its fix:
`test_boss_prize`, `test_flames_of_each_stage`, `test_axe_knight_bursts`,
`test_poison_is_purple`. State hashes of runs that beat an axe knight, Gaibon,
Karasuman or a boss change; pictures change wherever a light is on him.

To look at on the phone: the six flames of an axe armor in the Laboratory (their
picture and colour), the purple of poison, whether the light of a potion or a
level gained is now too strong, and the pace of the lights after a boss.

## Done 2026-12-29: the weights by the gallery door, the lever's base, the coffin's foot

Branch `gate-lever-coffin`, on top of `main-castle` (fc913b0). Three faults the
owner met on the iPhone. Importer unchanged (61): no new import. Written and
tested without a disc (`tests/gate_tests.cpp`; every test there fails on the old
code).

- **The weights** (no3_15 and np3_15, the Entrance's room on the Marble Gallery's
  other side). np3's own list has the small weight in another place; the original
  moves it to (416, 64) as it appears (`entrance_weights.h`, `STAGE_IS_NO3`),
  which ours didn't. Its stops are fixed heights, so from the wrong one it jumped
  on the switch, came back 111 px below where it began, and its picture and the
  solid tiles it leaves lay in different places. This is an engine fault, not the
  importer's. Both weights now take the original's places whatever the list says.
  The tall one is the wall: up 0.5 px a frame, and gone. The small one comes
  **down** as slowly and becomes the platform outside the door (x 400-431, top at
  160); that is the original's way, though the owner spoke of it going up.
- With the switch pressed before, both and their tiles are in place as the room
  is made, not a frame later, from either side and after a load. The small one is
  heard landing in np3 (START_SLAM_B), as in the original.
- **The cannon's lever** is drawn just before the room's tiles, whose base it
  stands in (`g_lever_z` in render.cpp); the original draws it over them. If the
  tiles are wall all the way up behind it, it stays in front and only those at
  its foot go over it. It still tips about its foot.
- **The save coffin** stood 12 px too low, the gem too: the height was taken from
  a view 16 px down the room, but a room one screen high is seen from 4
  (`kRoomY` 140, was 152). All save rooms of the disc are that high with the
  floor at 192, as is the Northern Channel's, and one constant serves them all.

To see with the disc: where np3's list has the small weight was worked out from
the original's code, not read; that the lever's base is in the room's front tiles
and not its background; the coffin in any save room.
Seen on the way, not changed: np3's heart room switch has another sound in the
original than no3's (`e_heartroom.h`).

## Done 2026-12-29: the health display at the top, and hits that count down

Branch `health-display`, on top of `main-castle` (fc913b0). No importer change (61),
nothing new from the disc. From the owner's play on the iPhone; written and tested
without a disc.

- **Its place** (`hud_shift` in `hud.cpp`). The disc's places put it right under the
  original's 20 black rows. Now that a bar only shows where a room ends, it stands in
  the picture's own corner instead: `HUD_EDGE` (2) px from the left and the top, all
  its pieces moved together. The game's own simple bars (no disc) stand there too.
- **Clear of the phone's corners** (`safe_margins`, `Game::set_safe_margins`). The app
  tells the game how much of the picture's left and top the rounded corners and the
  camera hide, whenever that changes: with "fit to screen" on an iPhone held
  sideways about 36 px on the left and nothing at the top.
- **Its size** is still the original's, 32 of the picture's 240 rows: it grows and
  shrinks with the picture on every screen, each of its pixels as large as the
  room's. A scale of its own would have made uneven pixels.
- **On a bar.** The bars are painted last, over everything; the display's own pixels
  are kept (`on_bar` in `Game::render`), so a bar slides in behind it.
- **Debug Info's lines** begin under it now (row 36), no longer at row 4.
- **The number waits** (`HudState::hold`). It ran after the real HP already, but the
  original first lets it stand for 64 frames (`func_800FE8F0`, `D_8013B5E8`), and that
  was missing. Only what is shown waits: the HP itself is gone at once, as before.

What the original counts how, and ours now too:

| | |
|---|---|
| a blow he survives, a blow while stone, thrown into a wall | 64 frames, then a tenth of the gap a frame, at least 1 |
| cures, blood, absorbed blows, the Healing Mail, a shield's gift | the same, upwards |
| another blow during the wait | no longer a wait, both counted together |
| another blow while it runs | it stops where it is and waits 64 again |
| the blow that kills him, water without the Holy Symbol, a level, a Life Max Up, the faerie's rescue | no wait, it runs at once |
| a save room | 16 frames, then up |
| loading, a new stage | shown at once |

Poison takes no HP in the original (it doubles blows and halves his attack). The
colour of the digits goes by the number shown. The prologue's Richter has his own
display there, one a frame with no wait; it isn't built, as the prologue is skipped.
In the fight against Richter it is Alucard's display.

Tests: `tests/health_display_tests.cpp`. `bar_tests` now looks beside the display.

To look at on the phone: whether it sits well beside the rounded corner and over
bright rooms, with the real pictures.

## Done 2026-12-29: what the cursor is on, in the file menus

Branch `file-cursor`, on top of `main-castle` (4da6f8d). The importer's version
is unchanged: no new import. Asked for by the owner after playing on the iPhone:
the chosen option was barely visible. Written and tested without a disc.

- **The cause, on the cards:** the chosen block swung between 96 and 160 (128 is
  as it is) while all the others stood at 128, so it was at times the dimmer one.
  The original draws the others at half (64) and swings the chosen one from 128
  to 248 (`func_801ADF94` in `sel/select.c`). Ours does so now.
- **In the title's menu** only the letters' colours swung, between two sets of
  the disc's, as in the original; and with no files yet, a greyed row under the
  cursor showed nothing at all.
- **Ours alone, by the owner's wish:** a glowing gold frame round what is chosen
  (`Pen::frame`, `Pen::plate` in `front_end.cpp`), with the rest dimmer, in the
  title's menu, the cards (new, load, rename, copy, erase, and while a question
  is asked), the letters and the options. (The line it also had under the name's next
  letter is gone again: see above.) It is drawn, not a picture, so it shows whatever the
  disc's colours are. Yes and No have no cursor: each is a button of its own.

Test: `test_the_chosen_one_shows` in `tests/menu_tests.cpp`: every row, block,
letter and option, on stand-ins and on made-up pictures as pale as the font, at
every moment of the glow. The old drawing fails it.

To look at on the phone: the frames against the real pictures, above all round a
letter in the name entry, where the original's own letter cursor is drawn too.

## Done 2026-12-29: how high Slogra and Gaibon fly

Branch `twin-flight`, on top of `main-castle` (4da6f8d). No importer change,
nothing new from the disc. From the user's own play (they flew up far out of the
picture before the drop); written and tested without a disc.

- **The climb** (`twin_enemies.cpp`, `FS_PICKUP`). Gaibon carries Slogra up until
  he is above row 16. In the original (st/nz0/gaibon.c) an entity's place is its
  place on the SCREEN, and so is that 16; ours was compared with a place in the
  room, which is 512 rows high: with the player on the floor they went about 260
  rows too far. It is a row of the screen now (`LIFT_TOP`), and `ceiling_y` is gone.
  The speeds, the 96 frames of aiming and the drop were right already.
- **Never over the top** (`keep_twins_in_view`, after the camera has moved). Ours,
  not the original's: there Gaibon can pass the top of the screen, in his own
  flights (each goes a set time, not to a place) and while he aims, when the player
  comes down from a jump and the camera with him. He now stops at the row where the
  climb ends, and what he carries stays under him. The end of the first meeting is
  left out: there they leave for good.
- **The weapon before the drop.** Slogra points it down (and it hurts) from the
  moment the climb is over, as in the original, not only once he is let go.
- At the top, Gaibon's middle is at row 14 or 15, as in the original: Slogra shows
  whole, Gaibon mostly from the waist down while the rows above 20 are black.
- The first meeting (Castle Entrance) has no lift: its mistake would have been the
  same, but nothing there can start one.

Tests: `tests/twin_flight_tests.cpp` plays the fight through `Game` in a made-up
room of the same size: four picture shapes, the player at the left, middle and
right, standing and jumping, both bosses or either alone, before and after
Gaibon's rage. Both must have rows on show between `PLAY_TOP` and `PLAY_BOTTOM`
whenever they are in the air. It fails without either of the first two parts.

To look at on the Mac: the Alchemy Laboratory's fight, striking Slogra with Gaibon
in the air, with the real pictures.

## Done 2026-12-29: black bars only where a room ends

Branch `bars-where-needed`, on top of `main-castle` (4da6f8d). No importer change
(61). From the owner's play: "The black bars on the top and bottom are good but
they should not show if the room itself can be drawn fully". Their word replaces
the bars in every room ("black above and below a room", below). Written and tested without the disc.

- **The rule** (`room_edges.h`). The original's camera stops 4 px short of a
  room's top and 12 short of its bottom and its picture is rows 20 to 226, so of a
  room's own rows it never shows the first 24 and the last 25; every other row it
  does show at some height of the camera. A bar covers those unseen rows and
  nothing else. It belongs to the room: in a high room there is none in between,
  and it slides in with the room, pixel for pixel, as the view nears the end.
- **Rooms whose tiles fill the unseen rows** have no bar at that end, a room one
  screen high included. From wall to wall, every pixel: rock in front, or a
  background that moves with the room (scroll mode 1) behind it, unless trees or a
  sky stand between. One see-through dot keeps the bar. Looked up as he comes in
  (`Game::room_ends_`), so that no bar comes or goes while he is there. Top and
  bottom each for itself.
- **Scenery that stays with the screen** was made for rows 20 to 226 and now shows
  outside them in high rooms. Carried on, mirrored: the Outer Wall's sea (ended at
  227) and its night glow (began at 20), the chapel towers' far land (228), the
  Clock Tower's clouds (16), and a background's own first and last row of tiles
  where it has none (`mirrored_tile`, `draw_background_ends`, `flat_background`).
  Nothing inside the original's rows changes. Read and found to reach both edges:
  the fog, the rain, the Keep's sky, Death's sky, the library, the caverns.
- Play knows nothing of it: state hashes are unchanged.

Slogra and Gaibon's room in the Laboratory is two screens high by our numbers
(doorways down to 408, the floor under 416): with him on the floor the camera is at
260 and there is no bar at the top. One comes in only as he climbs above y 160.

Tests: `tests/bar_tests.cpp` (its own program; `test_bars` of `camera_tests` is gone).

**To see with the disc:**

    build/platform/headless/requiem_headless --packs CACHE/packs --list-bars

lists every room: bars at both ends, one, or none. Whether tiles that fill the
unseen rows also look right there only the eye can tell: look at the ceiling of the
rooms it lists without a bar at the top. If one shows junk, `rows_filled` is the
place. Then a shaft from end to end, the Outer Wall by day and by night, the chapel
towers, the Clock Tower's open rooms and the trees of the opening (bars as before).

## Done 2026-12-29: the red rim, Death's flicker and the copies behind him

Branch `hero-death-drawing`, on top of `main-castle` (7cf45a1). No importer
change, nothing new from the disc. From the user's own play; written and tested
without a disc.

- **The red rim round him.** Colour 10 of palette 0x100 is a rim round his
  picture, and program 0x17 glows it all the time, between two colours that the
  original rewrites as play begins (`func_801092E8`): both clear, or black and red
  while Dark Metamorphosis lasts. The engine kept the two that lie in the file,
  dark red and red. `Game::update_red_rim` sets them now, by
  `status_.metamorphosis` (so for two Muramasas too).
- **Death flickering** (`death_encounter.cpp`). Each new step emptied his picture
  until the next animation gave one: a frame without him at every change of pose,
  and all 32 of his glow. The original's `SetStep` leaves the picture. And the
  scythe with pictures of its own went on after a gesture, though his floating
  pictures and those of the taking have one: two, out of step. He now asks for it
  frame by frame, as `ext.deathScythe.extStep` works. It also lies behind him, not
  over him, and his shadows begin at full light.
- **The copies on the wrong side.** They lie in the room, and kept the last
  room's places when he entered the next. `Game::bring_followers` moves them as
  far as he is moved (the original: `DRAW_UNK_100`, `FLAG_UNK_20000` in
  `Engine_3`), and with them the wolf's copies, the mist's cloud and the lights
  thrown off him; dust, hearts and a broken statue stay behind. Into another
  stage (`enter_teleport`, `link_to_room`: the warps' and Library Card's way too)
  or on a restart nothing comes along (`leave_followers`). The Doppelganger never
  leaves his room, and his copies go with his fight.

Play is unchanged but for this: the gas of a mist with the Gas Cloud goes with him
through a door, and the state hash of Death's scene changes (it holds his picture).

Tests: `tests/hero_drawing_tests.cpp` (its own program); each part fails without
its fix.

To run on the Mac:
1. ctest, `tools/regression.sh` and both stand-in sweeps. Pictures change wherever
   he is on them (the rim).
2. Stand, walk, jump: no red round him. Cast Dark Metamorphosis: it glows black to
   red, and is gone with the spell or a blow.
3. A new game up to Death: whole from his landing to his leaving, one scythe.
4. Run and jump through doors both ways, up and down shafts, as wolf and as mist:
   copies only behind him.

Seen, not done:
- Death's first bob turns after 63 frames and the later ones after 127; the
  original's take 64 and 128. A pixel or two of height by the end.
- A damage number on show as he changes rooms keeps the last room's place. (Done Dec 30.)

## Done 2026-12-29: the clouds in a wide picture, widened anew

Branch `edges-clouds-preview`, on top of `edges-clouds-scenery`. Joined on the
owner's word ("I can just check it in game actually"): they judge it while playing. The importer is as it was (61): this is drawing only.

- **Cause.** The clouds of the opening and of the first castle room are one still
  picture of 256 px. Beside it we drew its edge reflected and faded it over 48 px into
  the picture's other side. Where cloud met see-through sky that fade was a pattern of
  4 x 4 checks: the dithering out of place. The rest was two clouds mixed.
- **Now** (`widen.h`, `widen.cpp`): blocks of the picture itself are laid on beside it
  and joined where they differ least. No pixel is made up, mixed or dithered. The
  outer 40 px of the picture at each side take part in the join, the rest is untouched;
  at the original's width nothing changes. The same plan serves the lightning's flash,
  moving colours and the dark hall (whose sides were bare before). Planned once a
  picture (about a quarter of a second), by the app ahead of time
  (`Game::prepare_backgrounds`). It goes for every still background narrower than the
  view, not only the clouds.
- **To see it**, on the computer with the disc:

      bash tools/clouds_preview.sh

  makes `~/Documents/Requiem-assets/screens/clouds-preview.png`: each still background of
  the Castle Entrance, before on the left and now on the right, as played and alone, at
  16:9 and at an iPhone's shape (522 px). It lists the backgrounds it found.
- `widen_tests`: on made-up dithered clouds, stray dots at the sides are as rare as in the
  middle (the old way: dozens of times as many) and no join stands out.
- **After a yes:** take out the old way (`BgExtension`, `set_old_widening`, `--clouds`,
  the script) and join. After a no: `edges-clouds-scenery` stands by itself.

## Done 2026-12-29: black above and below a room, and its objects from the first picture

Branch `edges-clouds-scenery`, on top of `main-castle` (7cf45a1). The importer is
as it was (61). From the owner's play on an iPhone.

- **Black above and below.** The original's drawing area while playing is rows 20
  to 226 of its 240 (dra/42398.c, func_800E34DC): what lies above and below was
  never seen, and its rooms and scenery have gaps there (above the trees of the
  opening). We drew all 240. (**Since changed**: see "black bars only where a room
  ends" above.) `Game::render` blacked out the other 33 rows
  (`PLAY_TOP`, `PLAY_BOTTOM` in `framebuffer.h`), in every room, at every width,
  after everything the original clips too (HUD, talks, message boxes) and before
  the debug text, the map and the menus' fade. Not in the pause menu, the title,
  the game over or the endings, which have areas of their own.
- **Objects late by the length of the fade.** Objects came alive behind the black
  but took their first step, in which most get their picture, only once play went
  on: 11 frames without them. The original steps them twice before it fades in
  (dra/5087C.c, Engine_3). Stepping them early would have moved every enemy's
  timing and random numbers, so the room takes those two steps for the picture
  alone and everything is put back (`game_first_look.cpp`; `FirstLookParts` lists
  what is drawn and what is put back: **a new member that a room's step changes
  belongs in one of the two lists**). `first_look_tests` walks into a room with
  each kind of object of `object_types.json`, at 256 and 520 px: 70 kinds were
  late before, none is now, and the state hash is the same as before in all 4160
  tries. `step()` now comes in three parts: `step`, `step_room`, `step_rest`.
- A camera lock that moves the view on the way in: what the settled view shows is
  brought in at once, as in the original, and not a frame into play.
- Candles that share a slot (the original's window never holds both) are both there
  in a wider picture; the second used to be missing.
- `hall`, `packs_repo` and `no_disc`: state hashes unchanged, pictures changed (the
  bars). The disc scenarios haven't been run; their pictures change too.

**To see with the disc:** the opening above the trees, any room come into with
candles, trees or machinery, and the HUD (all of it inside the bars).

## Done 2026-12-29: poison drops, sealed doors, boss endings, the cannon's lever

Branch `poison-doors-boss-lever`, on top of `main-castle` (7cf45a1). Four of the
faults the owner met while playing. Importer version unchanged (61): no new
import. Written and tested without a disc (`tests/play_fault_tests.cpp`).

- **The Spittle Bone's drop** falls from the moment it is there, swelling to its
  full size over its first 8 frames. It used to hang for 17 while it swelled, and
  only when the body was quite upside down ("sometimes"), besides staying behind
  as the bone crawled on. The hanging is the original's own (its drop follows the
  mouth meanwhile); **the owner's wish goes before it here**.
- **The blue sealed doors** (Laboratory, Marble Gallery, Chapel): shut, only the
  glow was drawn, at a quarter, so one saw through them. The original shows the
  door's solid edge with the glow added whole over it; so does this now, and the
  blend bit of each glow colour is heeded. Olrox's has no glow and was solid
  already. Shut, a door that opens to the right is lit evenly (the original's
  is half dark on one side; the red doors' picture isn't).
- **Before a boss's Life Max Up** (`boss_prize.h`, the original's
  EntityLifeUpSpawn): eight rings of lights close in, a glow grows and shrinks,
  and the prize drops after 119 frames (367 here until Dec 30), with the sound BOSS_DEFEATED. All eight
  places that give one go through `make_boss_prize`: Slogra and Gaibon, the
  Doppelganger, the Lesser Demon, Karasuman, the Hippogryph, Scylla, and the
  fights of `lair_fight.h` (Cerberus, Granfaloon, Olrox, the arena's two). The
  Succubus's prize lies in the save room without it, as in the original; Richter
  and Death leave none. Its pictures come from the effect page already imported.
- **The cannon's lever** tips 17 degrees to the left about its foot
  (`Mechanism::pic_pivot_dy`). The original's slides 4 px left whole; the owner's
  wish again. When the cannon fires is unchanged. The other levers (the cavern
  door's, the Outer Wall lift's) already turn about their ends.

To look at with a disc: the colours of the sealed doors' glow and of the lights;
the glow over the whole view as the lights go out; that the lever's foot sits in
its base; a drop leaving the mouth.

## Done 2026-12-29: Debug Info, music in the warp rooms, a steady pace

Branch `debug-warp-speed`, on `main-castle` (7cf45a1); from the owner's list after
playing on the iPhone. Importer unchanged. Checks: `tests/pace_tests.cpp`.

- **Debug Info.** The boxes and figures were the debug overlay, which was on from the
  start. It is off now, and a row of our own at the end of the pause menu's System page
  switches it (`MenuSettings::debug_info`, kept in the save file like the others there).
  F1 changes the same setting. F2 (collision in place of the pictures) stays a
  developer's key. `requiem_headless --debug-info` draws it; `regression.sh` does, so
  the lines in `BASELINE.md` still hold.
- (Taken out again the same day: `quiet-warps`, above.) **The warp rooms play the
  area's song at half volume**, unlike the original, where
  they are silent. `Game::warp_area()`: the stage a warp room belongs to
  (`WarpRoom::area`), and for a corridor of stage wrp the warp room it ends at. In the
  corridor the song goes on in full, so nothing starts over on the way in or out; the
  next area's starts as he is set down there. Corridors between areas still fall silent.
- **The pace.** Measured without a disc, on a 2.6 GHz server, 426 px wide, in the
  Northern Channel's painted rooms:
  - *The Debug build*, which Xcode's Run uses: a picture took 4.0 ms on average and 9.8
    at worst, against 0.63 and 1.5 in Release; one full wall like the Laboratory's
    purple bricks adds 3.8 ms against 1.1. The core is optimised in Debug as well now
    (`REQUIEM_FAST_DEBUG`): 0.65 and 1.7.
  - *The touch controls*: each way of pressing each control was drawn the first time it
    was pressed, on the game's own thread: up to 112 ms on a large phone's screen in
    Release, 464 in Debug, each a dropped handful of pictures. All are made on a worker
    thread when the controls are laid out (`TouchControls::pictures`); same pixels.
  - *The clock*: with 60 pictures and 60 ticks a second, a picture seen a moment early or
    late got none and the next one two. Simulated with 2 ms of unevenness: 2273 jerks a
    minute at worst, none now (`frame_pacer.h`). A screen within 1.5% of 30, 60, 120 or
    240 Hz sets the pace; at others the clock does, as before.
  - On a 120 Hz screen each picture was drawn twice; now once a tick.
  - Files, saves and rooms: no spikes found. Everything but songs is read at the start,
    songs load on their own thread, and a room change took 0.1 ms.
- **To see what a slow moment was:** Debug Info shows two yellow lines (`frame_times.h`):
  pictures a second and what each part takes, then how many came late and, for the last
  one, how long, in which room, and what took it (GAME, SOUND, DRAW, TOUCH, SCREEN, or
  the screen or system itself). "SLOW BUILD" means an unoptimised core.
- **Not known:** how it runs on the phone, and with the disc's own rooms. A still
  background narrower than the picture whose colours move is widened again at each
  change (`bg_extension`); not measured with real colours.

## Done 2026-12-28: the test play: the camera, the disc's tables and a test player

Branch `test-player`, on top of `main-castle` (61fc0b4). Importer version 61:
pictures added (below). Written and tested without a disc.

**To run it, one command on a computer with the disc:**

    bash tools/test_play.sh "<disc>.cue"

It builds (in `build-play`), imports into a cache of its own
(`~/Documents/Requiem-assets/test-play-cache`; the game's stays as it is), runs
ctest with the disc's numbers, then the test player twice: a shorter first pass
and the full one. The reports are `report.txt` in `first` and `full` under
`~/Documents/Requiem-assets/screens/test-play`, with a picture of each fault
beside them and the route step by step in `route.txt`. Later runs need no .cue;
`PLAY_QUICK=1` stops after the first pass. Text may be passed on; pictures show
the game's art and stay on that computer.

- **After the first run with a disc** (Dec 28: 365 rooms, 599 faults told, the
  route stopped in the Castle Entrance). Most came from the test player: one
  room's checks left the game changed for the next (each has a process of its
  own now, and goes back to the start of a game for each thing); it tried the
  edges of the emptiness between walls (`Reach` finds what hangs together with
  the start); and the music number 0x2FF is the original's own for none. Real,
  and mended: the blue doors of the Marble Gallery and the Royal Chapel had no
  picture (their rects in `sprites.json`, a leaf in each stage's own colours);
  the sky by the Hippogryph (bo5's `sky_land`, `sky_clouds`); the Hunting
  Girl's spirit in the Colosseum; the Corpseweed's stalk in the Abandoned Mine
  and the Catacombs (the Mine's page and colours are its own); the Northern
  Channel's water and mermen were silent (`Game::sound_stage()`: a stage with
  "sprites_like" plays from that stage's bank); half a move put in, and the
  Clock Tower's gears, lived through a load. Two of `core_tests`' checks took
  for granted that no tables were loaded.
- **After the second run** (Dec 28: 365 rooms, 367 faults told). Real, and
  mended: **a swing begun while falling off a ledge was cut short or lost**
  (`Player::step_fall` put the falling pose over it once the late-jump window
  had closed; pressed again it worked, which hid it); a new game with the
  Northern Channel on dropped Alucard down the open trapdoor, since the shove
  through the castle door ends right on it (it holds until he has stepped off,
  `Mechanisms::shoved_in`); the warp rooms' rocks, the clock room's statues and
  hands, a relic's sparkles and the count of stopped blows lived through a load.
  The test player's own: it swung on the frame it was set down, when a landing
  left over from before ends the swing (nearly 300 of the 367); Start in the
  librarian's room opens the pause menu, not a skip, so shop and way out
  never worked; once he can fly it never tried a jump, so low places looked
  like traps. The route now goes over a room a second time more closely before
  it asks for help, and helps itself through a door between areas it can't
  reach, so that the rest of the castle gets tried. Taken
  for the disc's own and told no longer, or only to look at: openings high in a
  wall that meet rock in the next room, pictures that are in the import but
  empty (some of the Alucard Sword's strike), and the Lesser Demon's arena
  taking the camera at once (the original's lock 6 does).
  From the trapdoor's shaft he can't get back up into the Entrance without a
  relic: see the next entry.
- **After the third run** (Dec 28: 365 rooms, 46 faults; the route got through
  the Alchemy Laboratory, the Marble Gallery and the Outer Wall, 116 minutes of
  play, and crashed in np3_05). Mended: **a giant brother whose sword had flown
  out of the picture before he was done crashed the game** (`Giant::at`; proven
  on a made-up body, and very likely the route's crash, which left no trace);
  a relic's "Obtained" words, a raised shield and a few counts of the game
  before lived through a load. `core_tests`' new trapdoor checks failed there
  for want of a start point in their made-up rooms, and hadn't run here at all,
  being among those that wait for the disc's tables: they have their own test
  now and run everywhere. The shut floor itself held on the disc.
  The test player's own: up through a hole in the next room's floor it let go
  and hung in the hole ("33 places" in the notes), which was half the route's
  helps; it told of holes and doors in the emptiness behind walls that he can't
  get to (now looked at by `Walks`, and a fault only where he gets by himself);
  it tried high candles only from beside them; it couldn't get up the steps to
  the librarian's door. A crash is now told with the signal, the place and the
  functions, and the route goes again, minding that room (twice at most).
  Open: no1_12 and dai_17 played twice differ (the report now says in what);
  no3_15, np3_15 and nz1_11 have places he can't leave with every relic.
- **After the twelfth run** (Dec 29, 9:34: no crash, 27 of 27 with the disc,
  **0 faults** in both passes again, 344 rooms, 16 relics, 17 helps). The full pass
  reached the reversed castle; the short one ran out of its eight minutes before
  the Chapel (it has eleven now, and says so when time is up). The seven low-way
  helps are gone. Still open: cat_11's left wall was not broken by the test player
  in the real room, though it breaks in a made-up copy of it, from below and with a
  Discus Lord by it; not known why (the report now says whether it got there and
  struck). To try by hand: strike it standing and crouching, both halves must go.
  nch_09's left end and cen_02 as before. No further run is needed for the route.
- **After the eleventh run** (Dec 29, 8:09: no crash, 27 of 27 with the disc,
  **0 faults** in both passes, 342 rooms, 16 relics; both passes reached the
  reversed castle; nz1_11, no3_12 and np3_12 no longer trap him; Granfaloon and the
  18 rooms seen again). Helps went up, 17 to 26; what was found is the test
  player's own, and nothing in the game was changed for it:
  - Seven helps (nch_03, no2_11, cat_00, 06, 07, 15, 16): come in low as the bat, he
    was set down again as himself 17 px inside the floor and hung there. A player
    can't get there: turned back or struck out of bat, mist or wolf, low and on both
    sides of a doorway, he always gets up (`test_up_from_the_floor_again`).
    `to_port` now tries the next spot (`in_the_floor`).
  - cat_11's left wall: down and attack pressed in the same frame strike standing,
    so its low half was never hit. It crouches first now
    (`test_wall_in_two_halves`).
  - The Long Library's demon met twice in the tenth run: the test player gave the
    killing blow from the door, before the fight is on, and its end only counts with
    Alucard in the arena (as in the original's code). He goes in first now
    (`test_boss_in_its_arena`).
  The other helps: with what he has or the Leap Stone he gets through by the
  planner's word; the doors of no3_16 and no0_09 open from elsewhere; the
  librarian's relic costs gold; nch_09's left end is the owner's own room (nothing
  found that opens it). cen_02 wasn't entered.
- **After the tenth run** (Dec 29, 1:20: no crash, 27 of 27 with the disc, 5
  faults, 324 rooms, 16 relics, 17 helps; both passes reached the reversed castle;
  the arena, both of Maria's talks and the Soul of Bat went by themselves). All
  five faults are one thing: thrown through a floor in a single frame, still in
  the Clock Tower (nz1_11) and, found by the longer looks, in the entrance's shaft
  (no3_12, np3_12). Cause, proven on made-up rooms: where a sloped ceiling meets
  another shape, the ceiling's push can be up to 31 px, more than a tile, and it
  isn't only while he turns back: mist, a bat or the hop afterwards do it as well.
  `Player::undo_throw` now looks at every frame and steps in only when he'd go
  through something or end inside it; being pushed clear of a floor's edge stays
  as in the original. In some 600 made-up rooms nobody gets behind a wall any more
  (`test_no_way_through_walls`). To be seen in the three rooms themselves.
  The test player's own: coming in low as a bat, right at the edge, it couldn't be
  put back there as himself, so cat_04 and nch_03 were never looked at, and with
  them Granfaloon and 18 rooms; it never went up to the Catacombs' left secret
  wall (it breaks here, blows high and low); a way out was called shut with
  everything open because what stands there is only set up once it has been in the
  picture. **To do: an eleventh run.** Read first: "traps", cat_11, cat_04,
  Granfaloon, cen_02.
- **After the ninth run** (Dec 28, near midnight: no crash, 27 of 27 with the
  disc, 6 faults, 344 rooms, 17 relics, 31 helps; both passes reached the reversed
  castle; the Chapel right after the Jewel, the Leap Stone taken by itself,
  Granfaloon and the Nightmare met). Four of the six came from the new "talks"
  check. The game's: **the arena from the right**: its right gate shut in front of
  him while he was being walked in, and the talk held him for good
  (`ArenaScene::kInsideRight`). **The Laboratory's talk by Maria's own door**: he
  stood in the doorway she comes through; the door now walks him clear and shuts,
  and she opens it again. **The Clock Tower's trap (nz1_11)**: turning back from
  mist or bat in a tight place, the growing body could be moved more than a tile
  in one frame, through the floor (the original's rules do it too, as far as the
  code shows); `Player::undo_throw` sets him at the nearest spot in sight that
  holds him. It was seen in made-up rooms, not yet in nz1_11 itself. **The
  Chapel's talk** began while he was up at 422,39, walled off from his place:
  after five seconds without a step it goes on where he is
  (`ChapelMeeting::kGiveUp`). Whether a player can be up there isn't known; the
  report now says how one is thought to come to such a place ("one comes here").
  The arena's other fault was the check's own: that talk waits for him to walk in.
  The test player's own: it didn't know what the short mist (without the Power of
  Mist) is good for, so it never took the Soul of Bat or passed a grate by itself
  (`MistLeft`, `MistRight`; the game lets him through, given the MP); it never
  struck the Catacombs' left secret wall (it stood too far from the wall's own
  spot); ways in behind the walls counted as ways in; of two openings in one wall
  it was put through the upper one. New: what is shut between him and a way out
  that nothing opens. The tenth run followed.
- **After the eighth run** (Dec 28: no crash, 27 of 27 with the disc, 1 fault,
  318 rooms, 37 helps; the reversed castle reached, up to the throne by itself;
  no1_12 gone, the bouncing at side doors gone). In every run he came into nz0_01
  (the Laboratory's room by the Royal Chapel, where Maria comes in) and was never
  seen to go on, so the early way Laboratory to Chapel to Keep to the Leap Stone
  was never played, and many helps came before their relic. Two faults in the
  talks (`cutscene.cpp`): order 24 waits until its flag is *set* and leaves it (all
  the original's copies do; ours waited while it was set, so a flag already set
  held the talk for good, which Start could bring about: shown with a made-up
  script, likely nz0_01, not proven with the disc); and Start skipped before the
  box had opened, when the actors aren't in place yet (the original asks for the
  box, in every stage). The test player's own: its trial with every relic and
  everything open was written down as if it had happened (28 relics); a room he
  could not be put back into was passed over without a word. New: the check
  "talks" (each talk that begins at a door, without Start and with Start at ten
  moments, must let him go), "HELD" in the route with what holds him, the places
  that what he has would do for are helped first, and a trap tells where he was
  moved too far in one frame. nz1_11's trap: likely him turning back into a wall
  and being pushed through it, as made-up rooms show the original's own rules can
  do; the next report says. The ninth run followed. Read first: "talks", "HELD",
  "could not be put back", whether the Chapel comes right after the Jewel.
- **After the seventh run** (Dec 28: no crash, 27 of 27 with the disc, 2 faults,
  330 rooms, 14 relics, 45 helps; the reversed castle reached again, this time
  up to the throne by itself). Two real faults in the game. **Memory:** a blow
  that beat an enemy which dropped something could make the list of enemies move
  in memory, and `hit_enemy` then wrote the rest of the blow to where the enemy
  had been: seen as no1_12's axe knight not flashing the same twice, and it could
  have crashed the game anywhere (likely the third run's crash in np3_05, not
  proven). `Game::keep_room_for_more` now keeps room for a frame's newcomers.
  **The bat in a doorway:** turning back within about 14 px of an edge that leads
  on, he was pushed out of the floor sideways, into the next room: what lies past
  a room's edge counted as open air. The rest is the test player's own: up through
  a hole it tries another place or another shape when it comes straight back (and
  no longer crosses while turning back); past a door in the same room was taken
  for out of the room (nz0_02, no0_12); a door met before its jewel wasn't come
  back to; a relic in a room too great to look through whole (the Keep's Leap
  Stone) is looked for on its own. New in the report: what a helped door or relic
  would take too, and whether everything that opens standing open would let him
  through; a trap tells his way in. The eighth run followed.
- **After the sixth run** (Dec 28: no crash, 27 of 27 with the disc, 3 faults,
  329 rooms, 14 relics, 43 helps; the arena's two and Olrox met and beaten, the
  Form of Mist and the librarian's Jewel had by itself; it never went back to
  the throne). Two real faults in the game, found from the help list, and likely
  why the Royal Chapel, the Keep and the Leap Stone came so late: a magically
  sealed door in the middle of its room (Marble Gallery, Alchemy Laboratory,
  Royal Chapel) opened only from the side it leads from; now from either, he is
  walked past it and it shuts behind him (`RedDoor::both_ways`). And the one to
  Olrox asked for the Jewel of Open after all: it was let open as the room was
  made and shut to him again every frame. The test player's own: it planned as if
  lifts, gears, gates and crumbling walls stood still. `SearchOptions::moving`
  now plays the room's workings ahead with him (`Game::works`, `Game::work`),
  used where he strayed from his plan and on closer looks where something moves.
  The throne was only ever found by luck (its trigger is no way out): the route
  goes there on purpose, last of all (`finale`), with 8 minutes kept for it.
  Walls that take many blows are struck until they go. New in the report: every
  help says which relics would take him through, and from where ("what it takes");
  a way out he comes straight back from tells the rooms he passed ("went"); a
  trap tells how far he gets and what is there; "same twice" gives every number
  of the enemy that differs. Open: nz1_11 at 138,439, no1_12 from frame 182, ways
  he takes as the bat and comes straight back from (np3_11, top_07, nz1_00 and
  others). cat_25's prize was a false alarm (he had walked out of the room).
- **After the fifth run** (Dec 28: no crash, 27 of 27 with the disc, 16 faults,
  327 rooms, 15 relics; the route reached the way into the reversed castle for
  the first time, with 44 places it was helped past, and the Form of Mist and
  the Soul of Bat put into its hands). Mended in the game: "LEVEL UP" and the
  like were still up after F5 or a room-jump key set a room anew, and held the
  game still until they were over (`reset` clears `announcements_`; after a
  death they were cleared already, so normal play never met it): likely the four
  rooms that didn't play the same twice. The test player's own: it planned
  as if water were air (`Game::soak`, the same reading and pull as
  `update_water`), so every jump in a flooded room failed; it didn't jump from
  past an edge at the last moment (`Leap...` in `planner.cpp`); it hung in the
  hole after going up through a floor; it waited at the arena's door for a talk
  that waits for him; it was set down at the librarian's desk, not at his door.
  nz1_06 to nz1_05 was a false alarm: the door behind the four gears was shut
  (`open_gear_door`). A candle by the room's edge is tried from its other side
  too. New in the report: rooms where he leaves his plan with nothing in the way
  (`route.txt`, "off his plan"), and which enemy parts when two goes differ.
  Open: nz1_11 at 138,439 (can't get away again), which of the helped places
  only want a relic he hasn't got yet, and the bosses not fought yet: the
  arena's two, Granfaloon and Olrox.
- **After the fourth run** (Dec 28: no crash, 27 of 27 tests with the disc, 28
  faults; the route saw 289 rooms and took 9 relics before its 40 minutes were
  up, but not the Soul of Bat). Mended: Granfaloon's defeat is kept from the
  moment it starts to come apart, as the original does, not from its prize; a
  new or loaded game starts with all of `Mechanisms` as new
  (`Mechanisms::new_game`), and the last attack and the shots' and enemies'
  numbers with it. The test player's own: "Granfaloon comes back" was the route
  leaving before the ten seconds of its end were over (it waits for the end
  now); it didn't know the Colosseum's `arena_fight` for a boss and left before
  the two stepped out, so no Form of Mist and no way to the Soul of Bat; the
  librarian's talk held it at his door, so his shop was never used and it could
  not leave again; after every change it went over the whole castle anew (now
  only what new relics or something done in that area can have opened, and a way
  that failed from two places waits for that too). It has 60 minutes, and
  `route.txt` ends with where the real time went. Gaps no higher than the bat
  are looked at a few px at a time (`SearchOptions::tight`): likely what no3_15,
  np3_15 and nz1_11 were told for. A corridor between areas counts only its
  doors. Open, with more said about them in the next report: candles of kinds 5
  and 7 that no swing reaches (cat_25, dai_11, no2_07, no4_00, no4_07: the swing
  itself doesn't start), nz1_06 to nz1_05 behind the gears' door, and whether
  are_12, dai_17, top_01 and no1_12 now play the same twice.
- **The trapdoor waits for the Soul of Bat** (the owner's rule, Dec 28). The
  Northern Channel's pack now says `"trapdoor_open": "soul_of_bat"`: from above
  it is plain floor, as the original's always is, until he has the relic
  (switched on or not), then open whenever he comes, so he can always fly out.
  It goes by the relic, so saves need nothing new. (The original opens it only
  from below, by his touch; that still works.) By then the Entrance is np3, not
  no3, so the pack also cuts the opening into np3_01 and gives np3 the teleport,
  and the way back leads to the one he came from (`Game::entrance_now`,
  `UpperFlag::LaterEntrance`). `tools/test_play.sh` tells whether the disc's two
  shafts have the same tiles: they do. The test player's route comes back
  to the trapdoor once he has the relic, and is never put through it before.
- **Building on a Mac**: a name in `familiar_faerie.cpp` was a macro of
  Apple's math.h (now `SING_POSE`). Everything was compiled here with clang and
  libc++ and Apple's macro names defined; no other clash. That showed one more
  fault: pictures made from a set were kept by its address, so a set read again
  could show the old ones (`SpriteSet::id` now).
- **The test player** (`platform/headless/play`, `requiem_headless --play DIR`,
  `--play-quick`, `--play-only ROOM_OR_STAGE`, `--play-route`, `--workers N`)
  works on whatever is loaded. A process for each processor, so a crash costs
  one room and is told. Per room: the camera in four picture shapes, with the
  castle as new and as all done (`sweep.cpp`); every way out and back; places he
  can't leave again; every enemy, item, relic, candle, save room, warp room and
  the shop (`things.cpp`); the same buttons twice. Then what was asked for and
  isn't in the import: tables, pictures, sounds, songs, scripts, objects nothing
  brings to life (`content_check.cpp`).
- **The route** (`route.cpp`) is told nothing of the castle. `planner.cpp` plays
  `Player::update` ahead to find where he can get to with his relics and by which
  buttons; the buttons are then played in the real game. Every help it is given
  is a line in the report: health kept full, a killing blow after a minute's
  fight, gold at the librarian's, being set down past a place it found no way to.
  A HELP line is where to look: a real gap, or something the test player can't do.
- Its tests are `tests/play_tests.cpp`: made-up rooms with planted faults (a view
  that stays behind, a door into a wall, a hole over nothing, an item that never
  comes, an unknown object, a pit), and a small castle from a new game past a
  switch, Karasuman and Richter to the way up.

**The camera** (`game_camera.cpp`, `camera_shake.h`, tests in `camera_tests.cpp`),
each fault proved on both sides:
- It keeps up with him on the Outer Wall's lift, as the wolf and in the bat's
  charge; it used to follow at 4 px a frame at most.
- The Castle Keep's hidden stairway: climbing out of the lower corridor lets go of
  its camera lock and enters the room above (it held the view down there).
- Camera locks pan to their area; those in reach act before a new room is shown;
  a wide picture keeps to their area too. Death's hall has its upper limit while
  he speaks. Shakes have the original's lengths, and a charge into a wall shakes.
- Left as they are: the Armor Lord's shake is the small one here; the original
  glides on some room entries where ours is there at once.

**The disc's tables**: 1,504 places compared with where the decompilation's own
data ends up: about 1,100 confirmed, the rest are in files that can't be laid out
from it. Two (the forest's owls) were read from the Hippogryph's program, where
the same numbers happen to stand; they now name the Castle Entrance's.

**Smaller**: the Medusa Heads of one kind of spawner pass in front of him (its
table's last number); he no longer stays stuck crawling under a low ceiling when
the disc's animations aren't loaded; a chip of the Wyrm's wall that misses the
floor goes away. All tests ran with address and overflow checks on.

## Joined 2026-12-28: one version of the day's 23 branches

Branch `main-castle`. The first sixteen: no test relics, his death and being
flung, the dust, the Talisman's ghosts, the game over screen, Maria in the
chapel, the chapel's glass and bells, the endings with their films, dust on hard
landings, what stands behind the Castle Keep, the statue and block of the short
cut to Olrox's Quarters, the echo, the librarian's tune, the castle map, the last
details with the faerie's song, the red flash as Death robs him, and the small
words by him. Then the seven from the comparison with the original: what is heard
and seen as he is struck, four shields, things that break, the living scenery,
finished files and boss times with Richter's three ends, the missing voices, and
the file and pause menus.
**Importer version 60**, above the 43 to 59 the sections below name, so the disc
is imported again. The steps "To run on the Mac" in each section still stand; one
import does for all.

Mended after the join: the librarian's stock counts all five milestones of the
castle (`stock_level`: Maria after the Hippogryph and the last word in the
Colosseum were left out), and what a blow does to Richter goes by its elements
(`blow_of` in `richter.cpp`): fire used to fling him as lightning should, and a
blade burnt him. Tests: `stock_grows` and `richter_struck` in `finish_tests.cpp`.

Nobody has played it through from a new file yet: the test player above is for that.

## Done 2026-12-28: finished files, the lost times, two names and the logo

Branch `cleared-save`, on top of `main-castle` (620dbb2). **Importer version
57**: the disc is imported again, for the logo's film. Written and tested
without a disc.

- **Six times that were never kept** are, from now on: Slogra and Gaibon (6),
  the Hippogryph (7), Karasuman (10), the Lesser Demon (17), meeting Death (23)
  and the librarian (25), at the moments the original keeps them (`time_event`
  in `status.h`). A file from before loads as it was; what it lacks stays blank.
  The Hippogryph's also ends the way into its fight's room (the room table's
  `until`): from then on that door leads to the chapel's own gallery, as it does
  in the original.
- **The mark of a finished game** (`SaveData::mark`, a line `mark N` in the file,
  left out while 0): 1 finished, 2 a new file made while there is a marked one,
  as in the original. Either opens the time attack in the pause menu, the
  librarian's sound test and his whole stock, and the file menu says "Clear" or
  "Replay". It is put on the file as last saved.
- **Which endings give it: all three of Richter's**, by the owner's word, until
  there is an inverted castle (`Ending::finishes`, `Game::finish_game`). In the
  original none of them does: only the two after Dracula mark the file
  (`HandleEnding` in `dra/game_handlers.c`, ENDING_GOOD and ENDING_BEST).
- **Richter freed now ends too.** After the throne room's talk Alucard walks
  left, jumps, stops at the way up to the inverted castle (x 320 of top_02, 8000,
  2127 on the castle's map) and looks up, as in the original; the pillar of light
  (the Library Card's, `LibraryCard::up`) takes him off, and once the picture is
  white the file is marked and the title screen comes (`RichterScene::kThrone`,
  `Game::check_way_up`). The spot works by hand too once Richter is free: for a
  file whose talk is over, and in the Axe Lord armor, which can't look up, so
  the scene lets him go on the way, as the original's does.
  Ours alone: before Richter is free the spot does nothing (the original asks
  nothing); a shape he is in is left first; if he isn't there after 720 frames he
  is taken off from where he stands; and the orb and Richter struck down in the
  same moment, whichever came first decides.
  **When the inverted castle is built**: go on to it in `step_library_card` where
  `finish_game` is called, and take Richter's endings out of `Ending::finishes`.
- **The time attack's window** (`PauseMenu::time_lines`): 27 lines, 12 at once,
  in the order he came to them.
- **Two names for a new file** (`Status::name_bonus`): X-X!V''Q gives 99 luck,
  hardly any of the rest and the Lapis Lazuli; AXEARMOR gives the Axe Lord armor
  once any file is marked.
- **The logo's film** (LOGO15XA.STR, `sprites/logo.rqmv`, sound 0x602) before the
  title as the app starts and after an ending's credits, not after a game over.
  It isn't shown after Alucard is taken up: that goes straight to the title.
  Start, Cross or Circle, or a tap, ends it. `Game::show_logo`; the headless
  runner plays it only with `--logo`, so the front end's scripts keep their
  timing.

Not done: the opening film OPN_WS.STR, by the owner's word; the name RICHTER
(playing as him is later work). Dracula's own time (0) comes with the prologue.

Tests: `tests/finish_tests.cpp`, and the logo in `test_films`. The app's own
file (`platform/sdl3/main.cpp`, one line) wasn't compiled here.

To run on the Mac:
1. Import the disc: `film LOGO15XA.STR: 143 pictures and their sound`. ctest,
   `tools/regression.sh` (no line should change) and both stand-in sweeps.
2. Start the app: the logo, in step with its sound, then the title. A button
   cuts it short.
3. A new file up to the Hippogryph and past it: leave its room and go back in.
   It should be the plain gallery, with nothing missing and a way on.
4. To see what a finished file opens, quit, copy a save as a spare, and add the
   line `mark 1` to the other (the folder is in the log, "saves: ..."). The file
   menu says "Clear"; Start, System, the last row opens the times: do the names
   fit, and do the times line up under each other? The librarian has a fourth
   row, the sound test: every song by name, silence as it opens.
5. New files named X-X!V''Q, and AXEARMOR while the marked file is there.
6. Richter's three ends, each from the same save: killed without having met Maria
   in the Center, killed after it, and freed with the Holy Glasses on. Each must
   come to the title, and the file say "Clear". Freed: after the talk, does he
   reach the way up by himself (one jump on the way) and does the pillar rise on
   its platform? If he is taken off anywhere else, his walk got stuck: say where.
## Done 2026-12-28: what is heard and seen on him as he is struck

Branch `hit-glows`, on top of `main-castle` (620dbb2). **No importer change**:
version 52 stands, nothing is imported again (53, kept for this, is unused).
Written and tested without a disc: nobody has seen or heard any of it yet.
It is section 1 of the check of the normal castle, and its small glows.

Heard now:

| When | Sound |
|---|---|
| Fire hits him | a burst, under his cry |
| Lightning hits him | a crackle and thunder with each bolt |
| Ice hits him | a crackle as it freezes, glass as it breaks |
| A blade hits him | a stab |
| His MP is full again | a chime, once he is himself and on his feet |
| Backdash | a scrape |
| The bat's sonar | its call |
| A heart from the Blood Cloak or the Alucard Shield | the heart's own sound |

None of the first four with a curse, poison, the Axe Lord armor or a last blow.

Seen now (`hero_lights.h` for lights and outlines, `hero_effects.h` the rest):

- Lights on him: levelling up, under water that hurts him, coming out of mist,
  the Agunea, a wing smash, the bat's fireball, Summon Spirit, and a Shield Rod
  spell as it stops the world (not in the check; found on the way).
- Outlines: MP full, "LEVEL UP" opening, Dark Metamorphosis, Soul Steal, Sword
  Brothers, each stroke of the Agunea, and both ends of a sword's dash.
- The stopwatch leaves a white shape of him where he stood.
- The small heart that rises from him. Its Alucard Shield *light* is left to
  the shields' branch.
- The lights go on moving while "LEVEL UP" holds the game.

**The Doppelganger** (`doppelganger.cpp`): fire is heard on him and a curse
leaves its light. His colours when struck went by the wrong numbers for the
elements; they now go by the blow's element. He never turned to stone at all:
a stone blow now does it. He taps his way out in eight, blows on the statue
count as taps, and beaten as one he falls to pieces. **This changes play in his
fight.** Whether he is immune is in the disc's enemy table.

The check was wrong in one place: the bat's fireball is light 5, not outline 5.

Tests: `tests/hit_glow_tests.cpp` (its own program): each sound and light by its
cause, how long it lasts, the hash with and without the tables.

To run on the Mac:

1. ctest, the core tests with `REQUIEM_TABLES`, `tools/regression.sh` and both
   stand-in sweeps. No state hash should change, unless a run has a stone
   blow on the Doppelganger. Pictures change wherever a light above shows.
2. Take a hit from fire, lightning, ice and a blade. Is the second sound clear
   under his cry, and not too loud?
3. Spend MP and wait: one chime and one ring, not one for each point.
4. Level up, use the stopwatch, wing smash, spit fire as the bat, leave mist,
   stand in water without the Holy Symbol, and cast each spell above. The light
   should fit his shape, turn with him and be gone after.
5. The small heart (Blood Cloak): a heart, not a piece of another picture (set
   "dra3", frame 14).
6. The Doppelganger: hit him with fire, ice, lightning and a stone weapon.

Seen, not done:

- A stone blow gives no hearts with the Blood Cloak; in the original it does.
## Done 2026-12-28: what four of the shields do beyond guarding

Branch `shield-effects`, on top of `main-castle`. No importer change: the three
tables it reads were in the cache already. Written and tested without a disc;
nothing here has been seen or heard with the real art.

- **Iron Shield:** what it stops brings thunder (0x664), a bolt over him (12
  frames), the white light (0x15 of `hero.lights`), and 110 frames in which
  nothing hurts him: 96, then the few the original adds as they end.
- **Herald Shield:** a heart for a shot it breaks, at most one every 32 frames.
  Only for shots: a blow that is merely turned away gives none, as in the
  original (`hitFlags == 3`), so the list this came from said a little too much.
- **Fire Shield:** its five palettes in turn, two frames each, and a copy left
  in the room every fifth frame, 20 frames long, sinking to dark red.
- **Alucard Shield with its power on:** the same white light. Its safety now
  lasts as long as the Iron Shield's (110 frames, it was 96), since the original
  uses one function for both, and he no longer flickers meanwhile.

Where: `game_shields.cpp` (what they give, part of the state), `shield_fx.cpp`
(what shows, not in the hash), `ShieldState::stop`. The hash changes only with
an Iron or Herald Shield that has stopped something. `EnemyContext::meets_guard`
is for attacks that feel for the shield themselves (the musket's shot,
Richter's weapons).

Our own choice, kept by the owner's word (2026-12-28): Requiem's shields also stop
blows, which the original's don't, and the Iron Shield answers those too, so
holding it up against an enemy keeps him safe most of the time.

Not done, and not settled without the disc:
- How many bolts may stand at once: in the original a table limits it.
- Whether any shot is marked as breaking on a shield but not as something that
  can be hit. Ours would then turn it away (and give the heart), not destroy it.

Tests: `tests/shield_tests.cpp`.

To look at on the Mac (no new import needed for this branch):
1. Iron Shield, let a skeleton's bone hit it: thunder, the bolt on him and in
   front, facing his way, a white shimmer, no flicker.
2. Herald Shield, block bones or fireballs: hearts go up by one, not two at once.
3. Fire Shield, hold it, walk and jump: glowing colours, copies behind. They are
   drawn in front of him, as the original orders them.
4. Shield Rod with the Alucard Shield, then touch an enemy with it: white light.
## Done 2026-12-28: the shop's voices and the enemies' cries

Branch `voices`, on top of `main-castle` (620dbb2). **Importer version 58** (53
to 57 and 59 are other branches'): the disc is imported again. Written and
tested without a disc: nobody has heard any of it.

The librarian's shop (`ShopVoice` in `librarian.h`):
- Alucard's line as a screen is chosen (not the sound test, which wants quiet),
  the librarian's thanks at each purchase or sale, his farewell as the shop is
  left. Music ids 0x3A9, 0x3AD, 0x3B2, over the tune. A new line cuts the one
  before it, after 4 frames of quiet. Their lengths come from `librarian.lines`,
  ten rows of the soundtrack's table in DRA.BIN; without it nobody speaks.
- **Mended:** since the librarian's tune came in, the spoken lines of the talk
  itself were never asked for (`Game::music_id` answered "tune" first). They
  play over the tune now.

Slogra, Gaibon (`twin_enemies.cpp`) and the Venus Weed (`mine_enemies.cpp`):
- Slogra roars as he draws the spear back to poke; the engine played the shot's
  swish there. Knocked up in the laboratory he cries out (0x70C), where a
  crash was played. The second wasn't on the list of gaps.
- Gaibon cries (0x70B) as he hits the floor near death and again as he gets up;
  beaten, once. Two other sounds stood there. At the first meeting, in the
  second Castle Entrance, the original's fall is silent, so ours is too.
- The Venus Weed's low burst belongs to one case only: cut down while still
  disguised as a Thornweed. The original bursts her there and then, and ours
  let her wilt first, so this changes play as well as sound. Grown, she wilts
  as before.

Not done: the original holds the nod, the shop's opening and the farewell back
for the few frames a line before them takes to die away. Ours doesn't wait, so
that nothing in play depends on a voice.

Outside the state hash, but for the Venus Weed's death in disguise. Tests:
`tests/voice_tests.cpp`. The no-disc lines of `tools/regression.sh` are unchanged.

To run on the Mac:
1. Import the disc. In the cache's `tables.json`, `librarian.lines` should have
   a length above 0 (each row's second number) in rows 1, 5 and 10.
2. ctest, `tools/regression.sh` (no state hash should change) and both sweeps.
3. The librarian: his talk and his greeting on a later visit should be heard
   over the tune. Open Buy item (Alucard speaks), buy twice quickly (the
   second thanks cuts the first), leave (farewell, whole, while Alucard walks).
4. The Alchemy Laboratory's bosses: Slogra's roar before each poke, his cry when
   struck; Gaibon's two cries at half his HP.
5. The Abandoned Mine: strike a Venus Weed from afar, before she grows: a low
   burst and she is gone.
## Done 2026-12-28: the living scenery

Branch `living-scenery`, on top of `main-castle` (620dbb2). **Importer version
56**: the disc is imported again. Written and tested without a disc, so nobody
has seen or heard any of it. Gaps 16 to 20 of the comparison with the original;
each was found on both sides. Pictures and sound only, outside the state hash.

- **The rain** on the Outer Wall is heard (0x7AF) from a room that shows it
  until a room with `ow_rain_ends` (object 0x3D, was `id_3d`), a loading room or
  another stage. Clear and foggy nights are silent.
- **The lift hums** (0x7AA) once its lever is thrown: heard within 160 px up or
  down and 320 across, from the lever's side. As in the original, how loud it
  last was stays if he leaves by a door near the lever.
- **The sky** has the colour behind it that its weather brings, and the
  weather's colour program runs (`no1.sky_looks`). The rope's program runs from
  when the lever is near. The gears turn, as before, but have no program: the
  comparison was wrong there.
- **Every room's own colour program** runs (`colour_program`, all 26 stages),
  and the Castle Keep's nine that `castle_warp_trigger` starts: `stage_colours.h`
  and docs/IMPORTER.md, "Colour programs". Tiles, and pictures drawn in a stage
  palette, take the colours as they change.
- **The pause menu** silences the long loops and brings them back after it, as
  the original does. The caverns' great fall too.
- `Mixer::LOOP_LEVEL` now counts on top of the sound's own volume in the effect
  table, as the original's does; it counted as if that were full. So the great
  fall may be quieter than it was.

Not done: pictures the importer colours itself can't change (the objects' `.sprites`
sets, the lightning's tiles). The Outer Wall's object 45 (`id_2d`) is still not
made: it waits for a flag that only the floor switch 0x2C sets, and that switch
isn't placed (docs/IMPORTER.md); the list below says whether 45 is.

Tests: `tests/scenery_tests.cpp`, with a made-up stage program, rooms and sounds.

To run on the Mac:
1. Import the disc, then `python3 tools/list_moving_colours.py CACHE` (add
   stage names to see only those). It lists every room with moving colours, how
   many of its tiles change and where the first is, and where the objects above
   stand. "objects only" rooms are the ones to look at for a coloured set that
   should move and doesn't.
2. ctest, `tools/regression.sh` (no state hash should change; pictures do in
   rooms on the list) and both stand-in sweeps.
3. Rain: enter the Outer Wall until it rains (it is picked again each time he
   comes in from another area). Is it heard, does it stop indoors, does it stop
   in the pause menu and come back?
4. The lift: throw its lever, walk away and back. Leave by the nearest door:
   does the hum stay on?
5. The sky in each weather, the rope, then the Clock Tower, Colosseum, Library
   and the Castle Keep's room with `castle_warp_trigger`, beside the original.
6. The caverns' great fall: how loud it is from each side.
## Done 2026-12-28: things that break

Branch `breakables`, on top of `main-castle` (620dbb2). **Importer version 55**:
the disc is imported again. Written and tested without a disc: nobody has seen
or heard any of it with the real pictures and sounds.

Section 3 of the comparison (`audit/normal-castle-check.md`), checked again on
both sides first. In:

- **Sounds.** Each kind has the original's own: glass lamps and lanterns, urns,
  jugs and busts, the Mine's and the Colosseum's fires, candelabra. Three are
  silent there and now here: the Clock Tower's wall sconces, the Caverns'
  candelabra, the Library's candle tables. The Library's lamps sound from where
  they hang. All of it is data: `breakable_extras` in `stage_data.json`.
- **Pieces** (`break_pieces.h`). Candelabra drop into three or four, which roll
  away from him and burst on the floor. The Mine's braziers leap into four, or
  six and a foot that stays, bounce, and go up in dull smoke. Drawing and sound
  only: outside the state hash, with dice of their own.
- **Prizes.** Urns, jugs, and the busts of the Keep and Catacombs give one of the
  stage's own without the Cube of Zoe, once: `Game::prize_given` reads it from
  the things taken, so saves are unchanged and old ones load.
- **The Outer Wall**: its table and pictures (set 24).
- `requiem_headless --list-breakables` lists every kind but the plain candle by
  room, what it gives, and marks (`<-`) what is missing.

Found on the way, and mended:

- **The Outer Wall's seven room items were never imported** (Jewel Knuckles,
  Mirror Cuirass, Garnet, Gladius, Zircon, both vessels): `prize_tables` had no
  row for it, so nothing lay there.
- Kinds with no picture of their own (kind 1 in most stages) were never made.
  They are struck but not seen. Where the disc has them a room's state hash
  changes. The flames in Olrox's Quarters look for a breakable to go out with.

Where the comparison was wrong:

- Urns do not stay broken. The original sets the same mark as for a candle: they
  are whole again on the next visit, but empty once the prize was picked up. The
  Library's used to vanish for good, prize and all if it was left lying.
- Busts of the Outer Wall, Olrox's Quarters, Chapel, Clock Tower, Colosseum and
  Caverns have no prize of their own: a stump, and what they hold with the Cube.
- The Catacombs' and Caverns' candelabra do not come apart.

Not done, or not known:

- The Clock Tower's wall sconces lack the glow behind the flame that the
  laboratory's torches have (`st/nz1/e_breakable.c`). Not asked for; left out.
- The Colosseum's code has candelabra, urns and a bust, but its disc files hold
  no pictures for them (their set is the Hunting Girl's): most likely never
  placed. The Clock Tower's and Colosseum's urns and jugs name prizes 40 and 41,
  which their tables haven't got; here they give nothing.
- Cerberus's room: its breakables' code isn't public, so it follows the Mine.
- How fast a piece leaves the screen follows the explosions' rule, a guess.

Tests: `tests/break_tests.cpp` reads the real `stage_data.json` through a
made-up disc, then breaks each kind of 17 stages.

To run on the Mac:
1. Import the disc. The Outer Wall's line should say 7 prizes, 10 breakable types.
2. `requiem_headless --list-breakables --disc-cache CACHE > breakables.txt`: it
   should end with 0 missing. Keep the list out of the repo.
3. `tools/check_sfx.py`, ctest, `tools/regression.sh`, the stand-in sweep. Hashes
   may change only in rooms with unseen breakables, the Outer Wall's items or the
   Library's urns.
4. From the list, break one of each and compare with the original: candelabra
   (Outer Wall, Chapel, Keep, Clock Tower, Olrox's Quarters), an urn, jug and
   bust, a brazier in the Mine. Look at the pieces' pictures and colours first.
5. Leave an urn's prize lying, go out and in: it is there again. Pick it up, go
   out and in: the urn is whole and empty.
6. Collect the Outer Wall's items; the Jewel Knuckles are among them.
## Done 2026-12-28: the file menu's and the pause menu's missing parts

Branch `file-menus`, on top of `main-castle` (620dbb2). **Importer version 59**
(53 to 58 belong to branches made at the same time): the disc is imported
again, for two small pictures. Written and tested without a disc.

- **Rename, copy and erase file** in the title's menu (`front_end_files.cpp`;
  the work on the files is `save_files.cpp`). As the original's: a name left
  blank changes nothing; a copy over another file and every erasure ask first.
  The file's text is carried over as it stands, and a failure half way leaves
  the old file whole. A block whose file can't be read now shows as "used", and
  neither a copy nor a new file goes over it (a new file used to).
- **Button settings** (`button_setup.h`): each of the seven actions can go on
  any of the eight buttons; the page can't be left while two share one. How it
  sits with the app's own controls: the keys and the controller stay as they
  are, each standing for one button of the original's controller, and the
  setting only says what that button does in play. Menus, map, shop and talks
  keep their buttons. It is kept in the save file (a `buttons` line, left out
  while nothing is changed; older saves load with the usual ones), and a new
  file starts with the usual ones, as in the original. L2, the eighth, is new:
  the left trigger, or G. The touch screen's buttons go round it
  (`InputFrame::direct`), since each shows what it does.
- **The other System settings** (window colour, stereo or mono) and the order the
  hand items are sorted by are kept in the save too, asked for by the owner the
  same day. They were lost whenever the game was quit. Like the buttons they
  belong to the file: written by a save, usual again for a new file.
- **The status page and the spells** show the buttons now set for the hands. The
  status page asked the font for characters 0xCA and 0xC8, where the original
  has 0xEA and 0xE8 (as the spells page did): mended.
- **The Relics page's lamps** (menu frames 258 and 259, palettes 0x1C8 to
  0x1CE): every place has one, half as bright away from the cursor, pulsing
  over 72 frames under it. It scrolls 120 px over 14 lines, as the US version.

The four shoulder buttons go to the same block of the other card, wherever the
cards are shown (asked for by the owner). Our own words stand for the original's
messages.

Tests: `tests/menu_tests.cpp`.

To run on the Mac:
1. Build the app: `platform/sdl3/main.cpp` changed, and was only checked against
   SDL's headers here, never run.
2. Import the disc, then ctest, `tools/regression.sh` (no state hash should
   change; the menu's pictures may) and both stand-in sweeps.
3. Copy the saves folder somewhere safe. Then rename, copy and erase a file.
4. Pause, Relics: lamps on every line, the one under the cursor pulsing; go to
   the last line. If they are garbled, look at "lamps" in `items.json`.
5. Pause: right pictures beside ATT. System, Button settings: put jump on
   Square and the right hand on Cross, change the window colour and the sound,
   save at a coffin, quit, start again and load: all as you left it.

## Done 2026-12-28: the castle map, checked as a whole

Branch `map-tracking`, on top of `main-castle`. **Importer version 49** (48 is
left to the librarian's tune): the disc is imported again. Asked for because
squares seemed to vanish after a save was loaded. Saving and loading the map
were sound, and are now tested everywhere. What took squares away:

- **The room keys and the restart key** (PageUp, PageDown, [, ], F5) began a
  fresh game without saying so: the map, items and flags were wiped, and the
  next save wrote that over the file. They now keep everything
  (`Game::jump_to_room`, `restart_room`). `enter_room` and `reset` still start
  fresh, for tests and tools.
- Before f290f43 (Dec 8) a death wiped the map too. Already mended.
- Not known: which of these the owner met, or whether it was either.

Also mended:

- Rooms the disc hides from the map (the trees at the start, the nightmare)
  were marked and counted. The importer now writes `hide_on_map`.
- Stepping out over an edge could mark a square where there is no room.
- The librarian's castle map did nothing. It now partly shows the squares in
  the disc's table `map.bought`, also for a save that already has it.
- A hidden way opened from its far side shows at once, and after a load. (The
  original loses that gap until the near square is explored.) All 15 are tested.
- Six Caverns squares drawn only for the inverted castle are blanked, as the
  original does.
- The count of squares is taken from the squares when a save is read.

As the original, so left alone: quitting without saving, or a game over, goes
back to the last save's map.

The Northern Channel is part of the castle's map (asked for the same day):
`join_stage` and `map_place` in `stage_map.cpp`, `"map_shift"` in its pack. All
of it fits at 16:9 and wider; at 16:10 too; at 4:3 and the original's width
Left and Right slide the map. Until he has been in the channel the map is the
original's. Saves are unchanged. It isn't counted in ROOMS or the percentage,
which also feed the Walk Armor and spell damage. The owner's decision
(2026-12-28): it stays out, since the channel counts as a modded level, to be
switched on and off once there is a mod manager. Switched off, its squares stay
in the save. For the mod manager: a save made inside the channel, loaded with
it off, names a room that isn't there, and `apply_save` then puts him in the
start room.

Tests: `tests/map_tests.cpp`: made-up rooms for all 26 stages, the Channel's
own rooms (60 squares), two sessions from the title screen, the hidden ways,
the bought map. `requiem_headless --check-map DIR` (`map_check.h`) stands
Alucard in every square of every loaded room, then saves and loads in each.

To run on the Mac:
1. Import the disc. A line `note: ROOM stands at ... in the room table but ...`
   means that room's place on the map may be wrong.
2. `requiem_headless --check-map /tmp/map --disc-cache CACHE`: it should end
   `map OK`. This is the check of the real castle's rooms. "nothing drawn there"
   and "no open space" are notes to look at, not faults.
3. In the cache's `tables.json`, `map.bought` begins 0, 6, 8, 38 and ends 255.
4. ctest, `tools/regression.sh` (see `docs/BASELINE.md`) and the stand-in sweep.
5. From the channel and from the entrance, press Select: the channel should
   meet the entrance's shaft at the red door, over none of the castle's rooms.
6. Buy the castle map and look at it; open a hidden way and press Select.

## Done 2026-12-28: the red flash as Death robs him

Branch `death-flash`, on top of `last-details`. No importer change, nothing new
from the disc. Written and tested without a disc.

- As he starts to reel (`PlayerStepUnk48`) he takes the red colours (palette
  0x166) and the light that also runs over him when the Talisman turns a blow
  away (0x58, `hero_light::DODGE`, a row of `hero.lights`). Both were in the
  engine already; `Game` now starts them at the robbery, beside the dust.
- The timer is 6 but red shows for five frames: the original gives his own
  colours back on the frame it runs out.
- Pictures only, outside the state hash. Test: `test_robbed_flash` in
  `tests/detail_tests.cpp`.

To run on the Mac:
1. ctest, `tools/regression.sh` (no state hash should change; pictures only
   where Death's robbery is played) and both stand-in sweeps.
2. A new game up to Death: as his gear flies off he turns red for a moment, then
   a light swells over him and fades as he reels.
## Done 2026-12-28: the small words by him

Branch `status-words`, on top of `last-details` (b7256b5). **Importer version
51**: the disc is imported again. Written and tested without a disc, so nobody
has seen the words yet.

`status_words.h` (the original's maker 47, `EntityGuardText`). Pictures and one
sound only, outside the state hash. Each word's place on texture page 0x1A
(already in the cache whole, `fxpages`), its palette and layout come from
`hero.words`; which one a buff gets from `hero.buff_words`.

| Cause | Word |
|---|---|
| A blow he is immune to (nothing when it heals him) | GUARD |
| A blow that poisons him, or the Toadstool | POISON |
| A blow that curses him (with both, only this one) | CURSE |
| Turned to stone, also when that kills him | STONE |
| Shield, Attack, Luck, Smart, Str. potion | DEF, ATTACK, LCK, INT, STR, each with "up" after it |
| Resist Fire, Ice, Thunder, Holy, Stone, Dark | the element, with "resist" before it |
| Shield Rod: defence, attack, INT, fire then thunder, dark | as the potion of the same buff |
| The faerie giving him a resist potion | as the potion |

Buff 8 (half the hurt of curses) has a word too, but no drink gives it. Potions
that heal or cure have none. Rows 4 and 7 of the table are never asked for.
The causes are the original's code. How the words are spelled is worked out
from them, from the pictures' widths, and from CURSE and STONE being used
twice: it has to be looked at.

- **How one goes:** it waits for the ground, opens 32 px below his middle, holds
  56 frames, thins into a line and shoots off to the right. GUARD ends there.
  The others come back along the top, dropping specks, stop with a clink
  (`GUARD_TINK`) near the middle, stay 96 frames and leave to the left.
- A wider picture keeps the original's 256 px in the middle; a word turns back
  that much further out, so it isn't seen to jump.
- A word goes on over "LEVEL UP" and through a door, not into another stage.
- With `--standins`: boxes of the same size with a short label. Without the
  disc's tables there are none, as with all that flies off him.
- **Play changes in one place:** the faerie's resist potion now has the potion's
  own show, as in the original, so he can't drink until it is over. The potion
  itself works from the same frame as before.

Tests: `tests/word_tests.cpp` (its own program): every cause, the course frame
by frame, the drawing, the hash with and without.

To run on the Mac:
1. `requiem_disc import CUE CACHE`. In the cache's `tables.json`, `hero.words`
   begins 67, 74, 89, 82, 133, 1, 1, 0 and `hero.buff_words` is 8 to 19, then 18
   four times. Row 47 of `hero.effect_makers` (six numbers from the 283rd)
   must begin with 37. Anything else: the offsets in `game_tables.json` are off.
2. ctest, the core tests with `REQUIEM_TABLES`, `tools/regression.sh` (no state
   hash should change; pictures only where he is poisoned, cursed or such) and
   both stand-in sweeps.
3. Look at each word against the table above: that the right one shows for each
   cause, whole, with nothing of its neighbour, and in good colours (palettes
   0x185, 0x1B1, 0x1B4, 0x1B8). Quickest: the Toadstool (POISON), a yellow
   Medusa Head (STONE), then each potion from the librarian.
4. "Up" and "resist" stand close to their word, on the right side of it.
5. Listen for the one clink as a word stops at the top.

Seen, not done: in the Axe Lord armor a curse or poison takes hold of him here;
in the original it doesn't, he is only knocked over. No word shows for it.

## Done 2026-12-28: the normal castle's last details

Branch `last-details`, on top of `main-castle`. **Importer version 50** (48 and
49 are kept for the librarian's tune and the map): the disc is imported again.
Written and tested without a disc.

- **The talk after the Hippogryph** (`hip_meeting.h`): as he walks in the view
  goes ahead of him, a pixel a frame, until he stands at 64 px across the
  original's screen and Maria is in the picture. Once she is gone it comes back,
  and only then is he let go (up to 64 frames later than before). The Belmonts'
  balloons (entities 0x2D, 0x2E) open and close over the talk.
- **Breaking out of stone** (`HeroEffects::Statue`). Most of its dust was in
  already. New: each wriggle runs a line of eight dots of cracks through the
  stone, and as he breaks out the stone stays where he stood and falls apart in
  36 pieces over 72 frames (maker 39, `EntityPlayerDissolves`). The cracks also
  show as he crumbles at 0 HP. Two corrections: all three statues burst in the
  same dust, because the original changes his pose before it asks which one he
  was, so maker 32 is never used; and the stone is heard moving under his cry.
- **Landings:** the hard stomp's sound on every fall after a blow, as stone too.
- **Death's robbery:** the hard landing's dust as he reels.
- **The castle door:** sixteen puffs at his feet as his push through it runs
  down.
- **Was in already:** the piece behind the Clock Tower's bridge. It draws
  nothing itself: it cuts the two outer sections off at the pit's edge, which
  c839300 did. Only the comment in `clock_tower.cpp` still called it missing.
- **An addition, asked for by the owner: the faerie's song.** The US faerie
  never sings. The code is in her program (`tt_002/faerie.c`, `func_800F27F4`),
  but only for familiar 6, the Sprite, whose card the Japanese release alone
  has. Ours sits down by him in a chair, and 2400 frames later (not in a save
  room, a scene, or with an enemy about) the area's music fades out over 16
  frames, Nocturne (0x33F) plays once and the area's music comes back; when he
  gets up it fades out. The waits and poses are the Sprite's. The Sprite also
  has to be at level 50, and below 90 sings one time in eight; ours sings
  every time, at any level. The song's length is the table `fam.song`, the
  entry for 0x33F in the disc's own song list: were it 0, she would not sing.
  Written without the disc, so whether the US disc holds the whole song is
  still to be heard.

All of it but the talk's view, the time he is held there and how the faerie
sits in a chair is picture and sound, outside the state hash. Tests: `tests/detail_tests.cpp` (its own
program).

To run on the Mac:
1. `requiem_disc import CUE CACHE`. In the cache's `tables.json`,
   `bo5.balloon_places` begins 172, 120 and ends 106, 154; `hero.stone_cracks` begins 0, 17, 33, 34 and ends
   221, 238, 239. Anything else: the offsets in `game_tables.json` are off.
2. ctest, the core tests with `REQUIEM_TABLES`, `tools/regression.sh` (no state
   hash should change; pictures only in a scenario that goes in through the
   castle's door) and both
   stand-in sweeps.
3. The talk after the Hippogryph: Maria in the picture through all of it, the
   balloons' pictures and colours (page 20 of the bank her own set comes from,
   palettes 0x221 and 0x222), and that he can move once the view is back.
4. Be turned to stone by a yellow Medusa Head: the cracks spreading at each tap
   (in the stone's darkest colour), the pieces falling where he stood, the dust.
5. Listen: a blow in the air should end in the hard stomp; as stone, stomp and
   thud together.
6. A new game: the dust as he is carried in through the castle's door, and as
   Death robs him.
7. The faerie's song: `fam.song` in `tables.json` has a length above 0 as its
   second number, and `music.txt` a line for entry 63. With her card on, sit in
   a chair outside a save room: she joins him after about 30 s, and sings about
   40 s later. Get up in the middle: it fades out and the area's song returns.

## Done 2026-12-28: the librarian's tune

Branch `librarian-tune`, on top of `main-castle`. **Importer version 48**: the
disc is imported again. Written and tested without a disc: nobody has heard it.

- His room plays its own tune (0x202), kept as notes and played as the bells
  are. It starts as the guide comes in, on the first visit and every later
  one, with the stage's song silent under it, and ends as he walks out. The
  sound test stops it, and it starts over as that shuts (`LibrarianScene::tune`,
  `Game::tune_id`; decomp: st/lib/e_shop.c).
- It plays on the shared effects bank (SD_COMMON), by the tune table's own row.
  That row also says it ends rather than going round; see "the librarian's tune
  goes round" above.
- **The echo**: it brings depth 48, which stays after it. So from the first
  visit to him on, marked effects echo wherever an area's song has gone round
  once, as in the original (the echo's section).
- The sound test's song now stops as he backs out, as in the original, and not
  when the window has shut. No tune plays under the game over screen.

To run on the Mac:
1. `requiem_disc import CUE CACHE`. It should print `audio: tune 0x202: N bytes,
   volume 98, echo 48, once`. "left out" gives the reason: the file is
   `ST/LIB/SEQ_LIB.SEQ`, its row DRA.BIN 0x800BD1E6 (`sounds.json`).
2. ctest, the core tests with `REQUIEM_TABLES`, `tools/regression.sh` (no line
   should change).
3. Visit the librarian: the tune should start as the talk does, go on through
   the shop's screens, and give way to the library's song outside. (The menu
   offers no sound test in a new game.) Stay a few minutes: it should go round, not run out. Then hit
   things in the library: a light echo.

## Done 2026-12-28: what stands behind the Castle Keep

Branch `keep-backdrop`, on top of `main-castle`. **Importer version 46**: the
disc is imported again. Written and tested without a disc.

- `core/src/render_keep_sky.cpp` draws both of the Keep's objects, pictures
  only, outside the state hash. `keep_clouds` (top type 26): a dark violet
  sky, the moon fixed to the screen, and two sheets of clouds, overhead and
  below, that slide and roll in. `clock_tower_3d` (type 25): the tower as a
  solid, 25 textured faces. It doesn't turn by itself; the camera passing
  shows more of one side. (That the 101 x 123 picture is the moon is read off
  its shape and place, not seen.)
- A wider view keeps the original's 256 px in the middle and fills the sides.
- From the disc: eight `top.*` tables (TOP.BIN 0x1C64 to 0x20AC) and the rects
  `keep_tower`, `keep_moon`, `keep_clouds` (page 15). `rect_banks` takes a new
  form, "object N": the graphics bank of the room that object stands in.
- Moon and clouds change palette every frame, as in the original. The original
  also keeps only the low byte of a cloud's light, so the nearest row
  overhead turns dark at its front edge for a moment as it rolls in, seen only
  with the camera near the top of the room. `light()` does the same; to have it
  stay bright instead, clamp there.
- Tests: `tests/keep_sky_tests.cpp` (its own program).

To run on the Mac:
1. `requiem_disc import CUE CACHE` should print `sprites: top keep_tower from
   graphics bank N`, and the same for `keep_moon` and `keep_clouds`, none with
   "(a guess ...)": that would mean no room of the Keep has the object.
2. In the cache's `tables.json`: `top.tower_roof` begins 128, 1 and ends 255;
   `top.tower_walls` begins 128, 0 and ends 255; `top.tower_parts` begins
   -2145903296; `top.cloud_sheets` is 7268, -32744, -320, 24, 7332, -32744,
   320, 28. Anything else: the offsets in `game_tables.json` are off.
3. ctest, the core tests with `REQUIEM_TABLES`, `tools/regression.sh` (no line
   should change: no scenario enters the Keep) and both stand-in sweeps.
4. `grep -l clock_tower_3d CACHE/packs/*/rooms/top_*` names the rooms. Look at
   them against the original: the tower's place and size, its clock face and
   roof, the moon, which way the clouds roll, the flicker, the top of the
   highest screen, and a wide window. Wrong pictures: page 15's bank (step 1).
   Wrong colours: palettes 0x46 to 0x4B (moon, clouds) or those in
   `top.tower_*_cuts`.

## Done 2026-12-28: the echo on sounds

**Importer version 46: the disc has to be imported again.** Written and tested
without a disc, so nobody has heard it yet.

- **The unit** (`reverb.h`, `reverb.cpp`): the sound chip's reverb, written from
  its published formula and tested against it. One for all voices, at half the
  output's rate, asleep when nothing echoes. The game uses one setting all
  through ("Studio B" in the console's library, "Studio Medium" in psx-spx).
  At depth 64 its energy is 8 dB under the sound that made it; the first of it
  comes after 41 ms, and it is 30 dB down half a second later.
- **What echoes**: a voice whose instrument is marked for it on the disc (the 4
  in its play mode), effect or tune. The recorded music, the spoken lines and
  the films never do.
- **How deep** (`EchoDepth`, 0-127; decomp: dra/sound.c): it does not go by
  stage or room but by what has happened:
  - 10 as the console starts, so the title and the file menu have a little;
  - 0 after each fade of all sound: a game starting, a corridor to another
    stage, his death (`Mixer::FADE_OUT`, sent by the game as sounds are);
  - a tune kept as notes brings its own (the bells 64), which stays after it;
  - when a song goes back to where it loops: 127 while the disc is sought, then
    the last tune's depth, or 0 if there has been none since the game was
    switched on.
  So in a new game the effects have **no** echo to speak of until a tune has
  played. That is the original's doing, not a fault here.
- The mark, the setting and the depth of each tune come from the disc. Nothing
  of it is in the game's state: the hashes are unchanged.

To run on the Mac:
1. `requiem_disc import CUE CACHE`. It should print `audio: echo setting 3`, and
   the line of totals ends in `N instruments with echo`. "echo left out" means
   the table isn't at 0x23DB8 in SLUS_000.67 (`sounds.json`, "echo"). With N at
   0 nothing will echo; `grep -c "^echo" CACHE/packs/disc/audio/*/bank.txt`
   shows where they are, and SD_ZKDAI must have some if the bells are to.
2. ctest, the core tests with `REQUIEM_TABLES`, `tools/regression.sh` (no line
   should change).
3. Listen to the confessional's bells, which should ring on in the hall, then
   fight in the chapel (marked effects at 64), take a corridor to another area (none),
   and stay there until its song has gone round once (64 again).

**The effects' tails, in a commit of its own** ("Effects die away as the
console has them"), so that it can be left out: decays and releases took their
shift four times over, because the documents give the same rate both as a shift
and as four times it. The tunes had it right already. Measured on a looping
sound let go, at shifts 8, 10, 12 and 14: gone after 60, 160, 510 and 2020 ms
now, never before. Effects that don't loop lose level sooner after their first
moment. To judge by ear, with and without: the waterfall as he leaves it, the
sword, the candles, the menu. If it sounds wrong, `git revert` that commit.

Left:
- How long the disc is sought at a loop is an estimate, a third of a second
  (`EchoDepth::kSeek`); the original's music is silent for it, ours is not.
- (The song that `func_800F27F4` starts, which also fades all sound out, is the
  Sprite's; ours gives it to the faerie: see "the normal castle's last
  details". The demon has none.)

## Done 2026-12-28: the statue and block of the chapel's short cut

Engine only: the importer's version stays 45 and no new import is needed.
Written and tested without a disc.

- **What it does** (`chapel_shortcut.cpp`, after `st/e_dai_no2_shortcut.h`):
  the way between the Royal Chapel and Olrox's Quarters is shut by a tall
  block at the head of a slope, held there by a small statue under its ledge
  (4 HP). Once the statue breaks, the block grinds 32 px down and across in
  about two seconds, and he can jump over it. The castle remembers it
  (`UpperFlag::ChapelShortcut`, the last flag now: a new one goes after it);
  later visits find it open, even if he left while it slid.
- **It opens from one side only, as in the original.** The statue takes no
  hits if he is in the left half of the original's screen when it appears,
  and it stands right of the block. So it is broken coming from Olrox's
  Quarters; from the chapel the way is shut until then.
- Nobody is shut in: each side keeps the way he came by, and the block pushes
  him along as it slides. The map shows nothing of it: the original's table of
  hidden ways (`map.passages`) has no line for this flag.
- Older saves load, with the statue in place.
- One difference: should the block meet a wall it stops, where the original
  would go on grinding.
- Tests: `tests/shortcut_tests.cpp` (its own program), in a made-up room.
- The program that walked every way in and out of Olrox's Quarters did so with
  this one open. Its walk from the chapel now needs the flag: in a save, add
  1099511627776 (bit 40) to the number on the `upper` line.

To run on the Mac (none of it could be run here):
1. The build, ctest, the core tests with `REQUIEM_TABLES`, and
   `tools/regression.sh` (no line should change).
2. `grep -l '"name": "block"' CACHE/packs/*/rooms/dai_*` names the room. One
   file, with one such object, is expected. None means that object type 25 of
   dai isn't placed, and then nothing shuts the way.
3. Go there from Olrox's Quarters. The pictures should be the block (frame 1)
   and the statue (frame 2) of the chapel's own objects (`dai_ovl1`), the
   block's foot on the slope's head. A wrong picture there means the room's
   graphics bank differs from the one the set was cut with (`sprites.json`,
   dai, set 1).
4. Try to pass, break the statue, watch the block come to rest on the level
   floor, and jump over it. Leave and come back: it must stand in the same
   place. If it jumps to another, it stopped early on the slope: compare the
   collision codes under it with `on_slope`.
5. Save, load, and pass from the chapel. With another file whose statue is
   whole, come from the chapel: no way through, and no blow reaches the statue.

## Done 2026-12-28: the Talisman's ghosts (the "Axe Lord armor's burst")

Engine only: the importer's version stays 42. Written and tested without a
disc.

- **What it was.** The light once noted as the Axe Lord armor's, at his death
  or at each blow, is the Talisman's. `func_80123B40` is effect 46; only
  blueprint 115 makes it, two at once, and that is asked for in one place:
  when the Talisman turns a blow away (`HandleDamage` giving 2). In the armor
  the effect removes itself at once, so the armor has no burst at all. A blow
  in the armor asks for blueprint 85, which makes its feet as he lies knocked
  over (`UnknownEntId49`); `Game::draw_armor` already drew those.
- **How that is known without the disc.** The decomp's Saturn source has its
  whole blueprint table: 115 makes 46 there, and its other rows agree with what
  is known of the PlayStation's (its code's comments, this engine). For 85 it
  is a deduction, as the Saturn numbers the armor's two effects otherwise: 49
  shows only while he is knocked over in the armor.
- **The ghosts** (`HeroEffects::Ghost`, `draw_hero_ghost`): his picture 0x9F
  twice, thrown up and back where he stood, one in red light, one in his own
  colours. His own dims from the start, the red once they fall; after 39
  frames they sway in eight strips and at 64 are gone. No after-images
  meanwhile. Which effect a maker makes and the red one's palette are read
  from the disc's tables (`hero.effect_makers`, `hero.lights`).
- **Behaviour**: a blow the Talisman turns away in the armor no longer knocks
  him over, as in the original. Nor does any shimmer show on the armor.

To run on the Mac: the core tests with `REQUIEM_TABLES`
(`test_ghost_makers_on_disc` checks 115 and 85 against the disc),
`tools/regression.sh` (no line should change), and a look at the ghosts.

Left:
- To compare with the original: the ripple of a change of shape
  (`TransformFx::edge_shift`) runs down him, while by the original's code the
  same sway runs up, as the ghosts' does here. Not touched.
- Maker 32 makes effect 24 by the Saturn's table, which `HeroEffects::make`
  doesn't draw. Nothing asks for it (see "the normal castle's last details").

## Done 2026-12-28: the game over screen

Importer version 43 (two pictures and one number more): the disc is imported
again on the next start. Other branches may raise the version too; when they
meet, it must end up higher than any of them.

- `game_over.h` / `.cpp`: after his death the last picture stands for 64
  frames while the music dies away, then runs down the screen in columns; the
  words light up and flash; "Land of Benediction" plays; after 512 frames
  (Start cuts it short) and the song's end it goes dark in 128, and the title
  screen follows. As in the original, a death costs all since the last save.
- Ours: the menu then opens on "load file", on the file he was playing. A file
  never saved in a save room starts from the beginning. With "fit to screen"
  the background is zoomed to fill the picture, as the title's.
- Only a game begun at the title screen does this. Without one (tests, the
  headless runner without `--front-end`, `--skip-menu`) the picture fades and
  the room starts over, as before.
- Saves now keep which placed items were taken (`taken`, in save.cpp).
  Without it they came back on loading, to be had again after every death.
  Older saves load; what was taken before them isn't known, so it is there.
- The pictures: BIN/F_GO.BIN, `flat_pictures` in menu.json. The song's length:
  game table `game.game_over_song` (the music table's entry 0x3E).

To run on the Mac (needs the disc; none of it could be run here):
- `requiem_disc import`, then the core tests with `REQUIEM_TABLES` and
  `tools/regression.sh`. State hashes should hold, except `front` and
  `default_layers` if Alucard dies in them.
- Look at the screen: the words readable and in place (their colours are taken
  to be palette 0), the background whole, the zoom not cutting off anything
  that matters, the song playing once to its end before it goes dark.

## Done 2026-12-28: the chapel's stained glass and bells

**Importer version 43: the disc has to be imported again.** Written and tested
without a disc: the pictures and the tune have never been seen or heard.

- **The halls of stained glass** (`render_chapel_glass.cpp`; objects
  `stained_glass` and `stained_glass_background`): two rows of windows in
  perspective, daylight through the right one with its colours on the floor
  and a haze in the air, ceiling arches sinking into the gloom, the end wall
  and the path. They turn as the camera passes. Pictures only: not in the
  state hash. A view wider than the original's gets one more pair of windows
  nearer the front, ours, where the rows would stop short of its sides.
- **The confessional's bells**: `Game::tune_id` asks for tune 0x204 in place
  of the stage's music as the penitent's chair (parameter 0x200) appears;
  `end_confessional_chime`, in the rooms beside it, stops it and the stage's
  music starts over.
- **Sequenced music**, new to the engine (`sequence.h`, `sequence.cpp`,
  `Mixer::play_sequence`): reads the console's SEQ files and plays them on a
  sound bank beside the music and the effects. The pause menu holds it and the
  music volume sets it. While one plays, effects share one channel group, as
  in the original.
- New from the disc: `dai.glass_*` tables, `dai_glass`, `dai_glass_arch`,
  `dai_glass_end`, `audio/sequences.txt`, `audio/seq_204.seq`, and `bend` lines
  in `SD_ZKDAI/bank.txt`. Tests: `tests/chapel_tests.cpp` (its own program).

To run on the Mac:
1. `requiem_disc import CUE CACHE`. It should print a line like `audio: tune
   0x204: N bytes, volume 112, echo 64, round and round`. "left out" gives the
   reason: the file is `ST/DAI/SEQ_DAI.SEQ`, its settings row DRA.BIN
   0x800BD1EC (`sounds.json`, "sequence_table").
2. In the cache's `tables.json`, `dai.glass_turns` should be six times 1024,
   then six times -1024. Anything else: the block at DAI.BIN 0x2564 to 0x2784
   isn't where `game_tables.json` says.
3. ctest, the core tests with `REQUIEM_TABLES`, `tools/regression.sh` (no line
   should change: no scenario enters the chapel) and both stand-in sweeps.
4. `grep -l stained_glass CACHE/packs/*/rooms/dai_*` names the rooms with
   glass, `grep -l end_confessional_chime` those that stop the bells. Look at
   the first against the original. If the windows, arches or end wall show the
   wrong picture, page 15 isn't filled by graphics bank 3 (`sprites.json`,
   dai, `rect_banks` "glass", "glass_arch", "glass_end"); wrong colours,
   palettes 0xE, 0x204, 0xF or 5.
5. Listen in the confessional, leave by both sides, open the pause menu there.

Left:
- `block` (dai type 25) isn't part of the windows: it bars the short cut to
  Olrox's Quarters (built since, section "the statue and block" above).

## Done 2026-12-28: the endings after Richter's death

Importer version 45 (game-over and chapel-glass-bells have 43, chapel-maria
44: when they are joined it must stay above all of them). The owner asked for them, which replaces "Richter killed
fades to the title screen". Written and tested without a disc.

What the original does (decomp: `boss/bo6/e_cutscene_actors.c`,
`dra/game_handlers.c` HandleEnding, `st/sel/ending.c`, `cutscene.c`,
`credits.c`):

| Richter | Which | What follows |
| --- | --- | --- |
| killed, Maria not met in the Center | worst | video END_WS.STR; Alucard alone on the cliff; credits; title |
| killed, she was met there | bad | the same, with Maria on the cliff |
| freed | none | video TYK_WS.STR, then the throne room and the way up to the inverted castle (first section) |

Here now: white sinks to black, the film, the cliff with its talk, the
credits, and the title screen; freed, the film and then the throne room out of
black. Start, Cross or Circle ends a film (the PSP version's buttons; the
PlayStation's `PlayMovie` isn't decompiled); nothing else can be cut short, as
in the original. The file is only marked as finished (first section). Without the films all goes on as if they
weren't there.

- `ending.h` / `ending.cpp` (the course of it, Alucard's and Maria's moves, the
  credits' roll), `render_ending.cpp`, `import_ending.cpp` with `ending.json`;
  the talk is `sel` in `cutscene.json`. `Game::start_ending`, `step_ending`;
  `finish_richter_scene` picks which.
- The films: `movie.h` / `movie.cpp` (cutting one out of the disc's sectors,
  the picture decoder, which picture is on), `import_movies.cpp` ("films" in
  `ending.json`), `Ending::Phase::Film`, `Ending::Kind::Freed`. The pack keeps
  them as the disc has them: `sprites/end_ws.rqmv`, `tyk_ws.rqmv` (some 10 to
  15 MB each), read when one starts; their sound is two songs past the game's
  own table (`music/movie_*.rqxa`, music IDs 0x600 and 0x601). The pace comes
  from the sectors: 150 a second. The decoder was held against ffmpeg's on
  made-up films using every code of the tables, versions 2 and 3: colours
  within rounding (4 of 255; where numbers overflow, ours are cut as the
  console's are), sound identical.
- The dialogue has a third box, "open" (`CutsceneData::style` 2). A script's
  jump tables can be measured by the importer (`"switch_cases": "auto"`).
- `requiem_headless --ending worst|bad|freed` plays one straight away.
- `apply_stage_bank` moved from `import_sprites.cpp` to `import_gfx.cpp`.
- Tests: `test_ending` and `test_films` write a made-up disc and import it;
  ctest `no_assets_ending_worst`, `_bad` and `_freed`.

To run on the Mac:
- `requiem_disc import CUE DIR`. The offsets in `ending.json` and `sel` come
  from the decomp's file maps, not from a disc. Look for
  `sel_cutscene.bin: 1 script(s) ... 3 portraits ... 8 actor animations`
  and `the endings: N palettes, N credits lines`. A wrong place stops the
  import with a message naming it. Then `film END_WS.STR: 740 pictures and
  their sound` and `film TYK_WS.STR: 545 pictures and their sound`: fewer (or
  "no pictures found") means the sectors aren't laid out as expected.
- The core tests with `REQUIEM_TABLES` (`test_richter` now goes on into the
  ending), `tools/regression.sh` (no line should change), both stand-in sweeps.
- `requiem_headless --disc-cache DIR --ending worst --frames 12000
  --dump-every 120 --sheet FILE` (outside the project), `bad` and `freed`; then
  build the app (re-run CMake for Xcode: there are new files), which wasn't
  compiled here.

To look at against the original game:
- The films: the picture whole and in the right colours, the sound in step
  with it (it is read in the background when the film starts, so it may come a
  few frames late) and as loud as the songs, and whether the original lets
  a button end them.
- Which song plays under the credits, and that it does: the talk's script has
  to start it, as nothing in the original's credits code does.
- He and she stop dead at the left (x 64 or 32) while the picture darkens, as
  the decomp's code reads.
- The backdrop's 224 rows, the glitter on the water, the cliff's place.
- The talk's pace, the letters in the box (menu font).

Left:
- The credits' letters are the console's own in the original (12 x 16, not on
  the disc); here they are the menu's 8 x 8 letters in the same places.
- The good endings (with Richter) wait for the inverted castle; their talk is
  imported with the rest.
- Seen in passing: opcode 24 of the cutscene scripts waits until a flag is SET
  in the original, in every stage; `cutscene.cpp` waits until it is clear. The
  open box follows the original; the other stages were left as they are, since
  their scenes were checked with the disc.

## Done 2026-12-28: no test relics, his death, being flung

Engine only: the importer's version stays 42, so no new import. Written and
tested without a disc; see "To run on the Mac" below.

- **Relics.** A new game starts with none (`Relics` in `player.h`; "new file"
  clears what the last game found). `Relics::for_testing()` is the old set of
  nine, for the tests, the headless runner's `--relics` and the app's
  `--skip-menu --relics`. `tools/regression.sh` passes `--relics`, so its
  baseline holds. Older saves still load and keep the nine they were made
  with: play from a new file. The Doppelganger's own set is as it was.
- **His death** (`player_death.cpp`, `PlayerState::Dying`,
  `render_hero_death.cpp`, which the Doppelganger shares): thrown up and back,
  he sinks slowly, tips over and changes colour by what killed him (red for a
  blow, dark for fire and lightning, blue and see-through for ice and water),
  then dissolves in 64 frames. As a statue he rocks for 80 frames and falls to
  pieces. Only then comes the game over screen (above). The Life Apple holds him where he is and sets him on his feet.
- **Flung** (`player_flung.cpp`): a blow that takes half his most HP (kind 4),
  or one marked 5, throws him level at 8 px a frame until he meets something:
  a wall (feet against it for 48 frames, then he drops off it free to act; or,
  kind 5, dashed against it and hurt again for half as much less his
  defence), a low step or a slope's end (he trips over it), a ceiling (along
  it for 24 frames). With its dust, sounds and a sideways shake. Kinds 7 and
  16 to 18 used to fling him too; they throw him up as kind 3 does.
- The warp rooms are silent in the original. The owner first kept that (Dec 28),
  then asked for music in them and, later that day, for none after all (Dec 29).
- Two missing standard includes added, so it builds with GCC on Linux.

To run on the Mac (needs the disc cache; none of it could be run here):
- the core tests with `REQUIEM_TABLES`, `tools/regression.sh` (every state
  hash should hold; frame hashes only change if someone dies or is flung in
  the tour), both stand-in sweeps. `standin_sweep.sh` now walks the rooms
  without relics, and compares each room only with itself.
- `find_game_tables.py` isn't needed: there are no new tables.

Left:
- Nobody has seen either with the game's own pictures: his falling pose
  (0xC0), drowning pose (0xC1), feet on the wall (0x2C, turned a quarter) and
  the dust. Whether every relic can be reached in a new game hasn't been
  walked either.
- The Axe Lord armor's burst of light turned out to be the Talisman's, and is
  in (first section). It isn't blueprint 85. The plan here had been to
  confirm with the disc's blueprint table, then draw.
- The dust of two of his swings (done 2026-12-28, `Player::raise_dash_dust`,
  engine only): the dash (kind 23, the back, forward + attack move of four
  great swords) and the lunge (kind 27, the Estoc) scuff up a puff every other
  frame, on the ground, until six poses before the lock ends. The slope's dust
  was already in: it is his being flung into one (`step_flung`, the only place
  the original makes it). He skims a slope more than he slides on it, so it is
  rare and brief, a puff at most in our test rooms. Tests for both. With the
  disc: the core tests with `REQUIEM_TABLES`, and a look at both.
  `awk '$1=="equip" && ($8==23||$8==27)'` on the cache's `player/weapons.txt`
  lists the records; column 10, the lock, has to be over 6 for any dust.
- The dust of a hard landing (done 2026-12-28, engine only): maker 0, as in
  `func_8010FDF8`, wherever `Player::land` plays the hard stomp (a fall past
  6.875 px a frame, or touching down at over 2 px a frame sideways unless in
  a swing or into a walk), and on every fall after a blow, turned to stone
  included. The Doppelganger's too, as he moves by the same code. The wolf's
  was in already. `test_landing_dust`. With the disc: the core tests with
  `REQUIEM_TABLES`, and `tools/regression.sh`: no state hash should change,
  frame hashes only where he lands hard.
  The four things seen beside it are done since ("the normal castle's last
  details").

## Done 2026-12-28: Maria in the Royal Chapel

Importer version 44 (`cutscene.json` "dai"), so the game imports the disc
again. (The game over branch took 43: keep the higher number when merging, and
raise it once more if either was imported on its own.) Written and tested
without a disc.

- `chapel_meeting.h` / `.cpp`: in the Silver Ring's room Alucard is turned
  back into himself and walked to room x 368, the view slides over to take in
  both, they talk, and Maria runs past him, up two steps and out. He is let go
  once she is past. Start skips the talk from its first box on, not her run.
- Once only: `UpperFlag::MetMariaDai` (MET_MARIA_IN_DAI), set as the script
  ends and saved in the "upper" number. Older saves load with it unset. It is
  the last `UpperFlag`: a branch that adds another must put it after, never
  before, or saves read the wrong one.
- It starts where the original's 256-wide screen would start it, however wide
  the picture, so he isn't turned back too early among the spikes.
- Tested here: the actors, and the whole scene in a made-up room with a
  made-up script (walking in as mist, both with and without a skip, out, back
  in, saved); the importer on a made-up disc laid out as below.

To run on the Mac:
- **The places in DAI.BIN.** They come from the decompilation's file map: its
  dialogue tables start at 0xEE0 and its script at 0x3A94, and the tables'
  sizes fill the space up to the next file (0x1050) exactly. The import's log
  should read `dai_cutscene.bin: 1 script(s), 2 segments, 2 portraits, ...,
  3 actor animations`. Then, with the disc's files extracted outside this
  folder (`requiem_disc extract CUE DIR`):

  ```sh
  python3 -c 'import struct,sys;b=open(sys.argv[1],"rb").read();u=lambda o,n:[hex(x) for x in struct.unpack_from("<%dH"%n,b,o)];print(u(0xEE8,2),u(0xEF4,2),b[0x1024:0x102E].hex(),[bytes(c+32 for c in b[p-0x80180000:p-0x80180000+7] if c<96) for p in struct.unpack_from("<2I",b,0xF8C)])' DIR/ST/DAI/DAI.BIN
  ```

  It should print 0x258 and 0x260, 0x1a1 twice, `041c041d041e041fff00`, then
  names starting Alucard and Maria. Anything else: the places in
  `cutscene.json` "dai" are off.
- The core tests with `REQUIEM_TABLES`, `tools/regression.sh` (no line should
  change) and both stand-in sweeps.
- By hand, with Form of Mist and the Spike Breaker: into the ring's room as
  mist (does he turn back clear of the grille and the spikes?), the talk,
  Maria's feet on the two steps, the ring, out and in again; then once more
  from an older save, pressing Start.

Also corrected: `cutscene.json` "bo5" (Maria after the Hippogryph) had its
sweep, names and actor_anims 4 bytes too far on (now 0xB8C, 0xC1C, 0xC24). Every
other stage's tables lie end to end, which a core test now checks. Worked out
without the disc; to confirm on the Mac:

```sh
python3 -c 'import struct,sys;b=open(sys.argv[1],"rb").read();print(b[0xC24:0xC2A].hex(),[bytes(c+32 for c in b[p-0x80180000:p-0x80180000+7] if c<96) for p in struct.unpack_from("<2I",b,0xC1C)])' DIR/BOSS/BO5/BO5.BIN
```

It should print `300208030804`, then names starting Alucard and Maria. By hand: his
box is headed Alucard and hers Maria.

## Done 2026-12-28: the rough visuals

Importer version 42. Pictures only, but for what is named under "Behaviour".

- `after_images.h` / `.cpp`: the fading copies behind Alucard (and behind the
  Doppelganger); forced on during the opening run.
- `hero_effects.h` / `.cpp`, `render_hero_effects.cpp`: dust, smoke, sparks,
  blood, fire, lightning, ice, holy and dark marks. The player asks for them
  with `Player::cue_effect`; `HeroEffects::struck` is a hit by element. The
  makers' numbers are the `hero.*` game tables. It has its own random numbers
  and stays out of the state hash.
- His body takes the colour of what struck him (`Game::show_struck`).
- The mist: his own picture dissolves into the cloud and gathers out of it.
- The HUD's colours; the pickup notice's frame; the relics' sparkle; the
  buttons' symbols in the menu.
- `render_armor_lord.cpp`, `render_outer_wall.cpp`, `render_enemy_lights.cpp`,
  `render_keep.cpp`: Armor Lord; spyglass view, fog, rope, lift notice, wall
  stones; the stone rose, Ctulhu, Diplocephalus, mermen, wargs; the Keep's
  lifts, lamps and switch.
- Tiles can now change palette by group (`ShadeTiles::group`, `tile_palettes`
  in rooms.json, file kind RQHG): the lamp shaft wakes and each lamp flickers.

Behaviour: the music falls silent while the stopwatch holds time; the Keep's
lift sets off 13 frames after his first step on it, as in the original (it
was 18).

Left (being flung and his own death came after, above):
- ATT, DEF and some long names are in the 8x8 font: the original's 12x16
  letters are the console's own, not on the disc.
- Ctulhu's burning end is close, not exact.
- Bubbles under water, the dust off a ceiling, and the sparks of a glancing
  knife and of the vanishing stopwatch are written but weren't seen on screen.
- Only the owner can compare the look with the original game.

Probes: `~/Documents/Requiem-assets/_probe/rough/` (`mv.sh NAME COLS SCRIPT`,
`imp.sh`, `checks.sh CACHE`).

## Done 2026-12-28: the Doppelganger

Importer version 41. `doppelganger.cpp` (his mind, blades, death, the room's
steps) and `render_doppelganger.cpp` (all of his drawing and his room's).

- He looks like Alucard in his own palette (0x200), changes form with the
  same ripple and has his own mist cloud (`DopFight::change`, `cloud`).
- He never punches: he swings two blades of light (`dop_blades`, a private
  WeaponData). With Up held, either attack button throws a knife instead.
- His falling pose lasts as long as animation 0xC0 (120 frames); he reddens,
  tips over, is drawn to the middle and dissolves in 64 more.
- The original has attack shouts for him that nothing plays; nor do we.

Left:
- The door's pieces stop being drawn once 64 px out, behind the wall; one of
  each of the original's pairs goes on flying out of sight.
- Only the owner can check the swirl and the light against the original game.

Probes: `~/Documents/Requiem-assets/_probe/dop/` (`dop CACHE CONTENT OUT
fight|keep|mist [ZOOM]` saves sheets of every move; `same` plays the fight
with and without pictures; `checks.sh CACHE` runs every check).

## Done 2026-12-28: items, relics and special equipment

Importer version 40. Where it is:

- `game_items.cpp`: the game's side of all of it (drinks, foods, healing, the
  Library Card, cloak colours, equipment that works by itself, the mist's
  gas, the Axe Lord armor's blows and pictures).
- `hero_lights.h` / `.cpp`: the rings, sparks, shimmers and outlines on him
  (drinks, blessings, blows turned away).
- `library_card.h` / `.cpp`: the pillar of light and its journey to `lib_05`.
- `player_armor.cpp`: the Axe Lord armor's steps (`PlayerState::Armor*`).
- `status.cpp`: poison, the effects on a hit (`handle_player_damage`) and on
  his numbers. `Status::poison` and `curse` are never saved.
- The menu's cloak pages; `cloak_lining` and `cloak_colours` in saves, only
  when changed.
- Alucard's pictures keep each pixel's colour number, and his palette (0x100)
  is live: his outline glows red as in the original (while Dark Metamorphosis
  is on; see the red rim, Dec 29).

Done: every potion, resist drink and cure; Peanuts, Toadstool, Meal Ticket;
the Library Card; poison; the Faerie Scroll and Gas Cloud; what each special
piece of armour, cloak and accessory does, Secret Boots, the relics of Vlad's
numbers; all cloaks; the Axe Lord armor.

Left:
- The Talisman, Blood Cloak, Fury Plate, Cat-eye Circlet and Ballroom Mask are
  checked by tests, not seen in play.

Probes: `~/Documents/Requiem-assets/_probe/items/` (`mv.sh`, `cmenu`).

## Done 2026-12-28: the familiars

Importer version 39. All five: the bat, the ghost, the faerie, the demon and
the sword. Where it is:

- `familiar.h` / `familiar.cpp`: what they share (following, targets, flight,
  the rooms' events, spoken lines with the music faded). A familiar sees the
  game through a `FamiliarContext` and asks for things through it.
- `familiar_bat.cpp`, `familiar_ghost.cpp`, `familiar_faerie.cpp`,
  `familiar_demon.cpp`, `familiar_sword.cpp`: one file each.
- `game_familiar.cpp`: the game's side (who is out, what they are told, what
  comes of what they ask, their blows). `Enemy::immune_for` 14-17 are theirs.
- `player.h` `Relics::cards`, `status.h` `FamiliarGrowth` (saved on the
  `familiars` line), the menu's Relics and Familiars pages.
- `import_familiars.cpp` with `content/importer/familiars.json`: `fam_*`
  sprite sets and pages, `familiars.palettes`; their numbers are the `fam.*`
  game tables.

Done: the cards, levels and saves; the bat's friends and fireballs in bat
form; the ghost's bites and soul steal; the faerie's medicines, hammer, Life
Apple, hints and seat on his shoulder; the demon's spear and magic and the
Mine's switch (rooms 4, 5 and 6 can now be reached in play); the sword's two
ways of attacking, its gift at level 50 and Sword Brothers.

Left:
- `TODO(verify)`: how long he can't be hurt after the Life Apple.

Probes: `~/Documents/Requiem-assets/_probe/fam/` (`fam`, `fmenu`).

## Done 2026-12-27: sub-weapons, weapons, special moves and spells

Importer version 36. Where it is:

- `core/include/requiem/hand_shots.h`: every piece that leaves his hands
  (`HandShots`, one `HandShot` per piece, `ShotKind`). `blocking` holds the
  world still, `pinned` goes with the camera, `loose` doesn't count towards
  an item's limit.
- `core/src/hand_shots.cpp` (sub-weapons, spells, the update),
  `hand_shots_thrown.cpp` (thrown and used-up weapons, `start_thrown`),
  `hand_shots_moves.cpp` (what swings and moves throw off, `start_move`),
  `hand_shots_dawn.cpp` (the Sword of Dawn's warriors), `hand_shots_rod.cpp`
  (the 13 Shield Rod spells, Heart Refresh, the blessings); helpers in
  `hand_shots_internal.h`. `game_hands.cpp` joins them to the game (limits,
  pairs, costs, fumbles, damage). `hand_commands.cpp` reads the button commands.
- `fx_draw.h` / `render_fx.cpp`: the display list they draw with.
- `status.h`: `buffs` (0x1000 frames of more DEF, attack or INT, or of an
  element halved) and `shield_power` (the Alucard Shield's: it strikes, gives
  8 HP and a heart a touch, and costs 1 MP every 16 frames). The potions and
  resist items can use the same `buffs`.
- The menu's Spells page: `spells` / `spell_order`; a spell is learnt by casting it.

Done: the six sub-weapons, the thrown, used-up and swung weapons, the 24
special moves, five spells and the Spells page, the 13 Shield Rod
spells, the Heaven Sword pair, Heart Refresh, the Gurthang under Dark
Metamorphosis, the Muramasa once it has drunk blood. The moves and rod
spells were looked at in a room, and every weapon that strikes was seen to
hurt an enemy, thrown standing from the right hand. Crouched, in the air and
from the left hand the thrown ones were seen to leave his hand, not to hit.

Left:
- Nothing known. (The blessings' outline and the potions came with the items, above.)

## Where things stand

The last commits, newest first. Nothing has been pushed.

| Commit | What |
|---|---|
| f699067 | no0: clock pendulums and tick, the Caverns switch and gates (castle flag `no4_open`, saved), camera locks (the camera now keeps to an area; the room by default) |
| f362c3f | no0, Marble Gallery: its 33 rooms, 301 objects, pictures and stage data imported. The importer now finds stage palettes through the header's palette pointer. Fixes the Alchemy Lab's axe knight graphics bank. The regression baseline was updated (see `docs/BASELINE.md` for why only state hashes moved) |
| 8b3cb58 | Wolf body: the core tests no longer abort without disc tables |
| 0d0acef | np3: the Owl Knight melts away |
| 283bde9 | np3: the giant brothers, Gurkha, Hammer and Blade (`core/src/giant_brothers.cpp`) |

## Marble Gallery's background blocks (committed Dec 6, after this note; all checks passed)

These are the decorations over the background (angel statues, the lamp
brazier, clock faces, window highlights, the red floor). Object type 17
in no0 is named `marble_bg_block`, kept apart from no3's
`background_block`, whose styles are no3's.

- `core/src/game.cpp`: `spawn_object` makes each one a still `Ornament` enemy.
  Its set, priority, blend and facing come from six new game tables
  (`no0.bg_block_*`, declared just above `kSubweapons`). Its picture is the
  second byte of the animation the pointer table names, resolved against
  pointer [0].
- `content/importer/game_tables.json`: the six tables (NO0.BIN offsets
  0xC8C, 0xCB4, 0xCE8, 0xD88, 0xDFC, 0xE48).
- `content/importer/sprites.json`: no0 set 1 is now cut with graphics bank 1.
  The automatic choice produced nothing; with bank 1 the frames are right
  (33 pendulum, 34-36 clock faces, 37-40 window highlights, 42 red floor,
  45 the switch, 47 brazier).

It builds. The dev cache has been re-imported with it, and a look at room
no0_10 shows the clock faces drawn on the grandfather clocks. Not yet done:
- the stand-in sweeps (`tools/standin_sweep.sh`, both scripts)
- the regression (`tools/regression.sh`; it must still match `docs/BASELINE.md`)
- the core tests, with and without tables
- the similarity check on game.cpp
- `tools/check_clean.py`

Then update `docs/IMPORTER.md` (step 2 list) and commit. Block type 0 uses
DRA set 6, which isn't imported. No room places type 0, so that's fine for now.

## Current: the Outer Wall (no1)

Imported (rooms, tiles, music, map, red doors, sprite sets; see
IMPORTER.md). Its enemies and objects have no behaviours yet. To build,
by where Alucard meets them: room 13 the tower (Axe Knight, Skeleton Ape,
Bone Musket, Sword Lord, Bone Archer, Spear Guard, Skeleton, Medusa
Heads, the relic orb), room 4 (Armor Lord, Medusa Heads, mist door),
room 9 (Axe Knights), the chairs, the stage-name popup, and the stage's
secrets (`id_*`, decomp `st/no1/e_secrets.c`, `unk_*.c`).

## The Northern Channel (original stage, docs/NORTHERN_CHANNEL.md)

Fleshed out 2026-12-28 into a full area: 16 rooms, new art throughout, one
water level held in by stone, see-through water (`render_channel.cpp`), a
loading room with red doors, the area name, its own torches, items, a save
room, music and a map page (`stage_map.cpp`). Run `tools/northern_channel.py`
after a fresh clone to draw its pictures. Left: the way on past the gate in
nch_11 and a boss, both for the owner to decide; nobody has played it by hand.

## Done 2026-12-27: the Underground Caverns (no4) and Scylla (bo3)

The Clock Tower's leftovers were finished first. One guess there: a cracked
wall still whole keeps Alucard from coming out inside it from the next room
(`Game::walled_off`); what the original does isn't known.

Done: the rooms and sprite sets, the stage's own enemies (Toad, Frog,
Killer Fish, Fishhead, Frozen Shade) and the Ferryman (`core/src/ferry.cpp`:
his talk in the stage's compact dialogue box, the boat, the drop over the
falls, the boat lifts, and in room 23 with the Merman Statue the long row
past the iron gate). In room 23 a standing Alucard hits the low ceiling and
has to crouch, as in the original.

The list it was picked up for, now done:
1. Done 2026-12-27: water effects and the current
   (`core/src/water_effects.cpp`).
2. Done 2026-12-27: the falls, pools and backgrounds
   (`core/src/cavern_scenery.cpp`, `render_caverns.cpp`).
3. Done 2026-12-27: ice platforms, the crystal floor, the breakable wall,
   the water box and its alcove, the wooden bridge and the unknown objects
   (`core/src/cavern_works.cpp`). Not tried by hand: breaking the crystal
   floor with a real weapon (a crouching stab doesn't reach it) and room
   15's ape bringing the bridge down (both pass in the tests).
4. Done 2026-12-27: Scylla and the Scylla Wyrm (`core/src/scylla.cpp`,
   `render_scylla.cpp`, stage bo3): both fights, the gates, the passage that
   floods and drains, the music and the prize. The headless runs use
   Alucard's opening equipment, so how hard she is with what a player really
   has by then hasn't been felt out by hand.

5. Done 2026-12-27: the Succubus (`core/src/succubus.cpp`,
   `dream_scene.cpp`, `render_dream.cpp`, stage dre): the nightmare coffin in
   room 37, both talks, the fight, the curse, and the Gold Ring. Start
   skips the talks. To see it: `--room no4_37 --place 128,170` and press up,
   or `--room dre_00 --place 16,180`. Not listened to or played by hand yet.

Headless runs can start anywhere in a room with `--place X,Y`.

## Back burner (2026-12-07): Marble Gallery and the Center

The owner put these on the back burner: they come later in the game. Next
is the Outer Wall (no1). Marble Gallery's list below is done
(last commit: the lift, 8a9bf3d). What's left when it's picked up again:

1. Done 2026-12-27: **the Center (cen)**, Maria's chamber: the platform,
   the dark, the meeting and the Holy Glasses (`core/src/center_chamber.cpp`).
   Also done 2026-12-27: **the first meeting with Maria**, in the clock
   room's own copy (stage `mar`, `core/src/clock_meeting.cpp`). It had been
   skipped silently: the boss teleport named a room that wasn't imported.
2. Done 2026-12-28 (importer 38): the lift cage's roof, the clock room's
   open questions, and the castle map's 15 hidden ways. See "The Castle
   Center's last pieces" below.
3. **To check against the original** (TODO(verify) in IMPORTER.md): room
   8's pillars sliding and where the drifter shows.

## Next (Marble Gallery, the user's chosen order: smaller things first)

1. **Scenery effects in room 8** (`sky_strip`, type 23, and `bg_drifter`,
   type 24; decomp `st/no0/4C750.c`). Display only.
2. **The elevator** is done (castle_mechanisms.h, Lift): room 21 down to
   the Center's room 0 and back up. Probe: `_probe/lift/lift`.
3. **The clock room** is done (`castle_mechanisms.h`), and the Center below it.
4. **Step 3, no0's enemies** are all done.
5. **The stage-name popup** is done (graphics bank 7).

## Things to verify against the original game (only the owner can)

- Blade backing down the foot of np3 room 5's stairs: his back foot falls
  2 px short of the floor, so he keeps stepping back until struck.
- The Owl Knight's melt window (we cut his kneeling frame; the original cuts
  straight from its texture page).

## How to work here (things that cost time to find out)

- **Build:** `cmake --build build-xcode --config Debug --target requiem_headless requiem_core_tests requiem_disc`.
  Re-run CMake after adding source files.
- **Re-import the dev cache after any importer or table-map change:**
  `build-xcode/platform/headless/Debug/requiem_disc import "<cue>" ~/Documents/Requiem-assets/disc-cache`
  (about 12 s). Import into a fresh folder when testing removals, because
  old room files stay behind.
- **Core content tests need**
  `REQUIEM_TABLES=~/Documents/Requiem-assets/disc-cache/packs/disc/tables.json`.
- **Headless input scripts join buttons with `+`** (`6 RIGHT+ATTACK`). A space
  silently drops the second button.
- **Developer probes live outside the repo** in
  `~/Documents/Requiem-assets/_probe/giants/`. They link
  `build-xcode/core/Debug/librequiem_core.a`:
  - `trace`, `ktrace`, `etrace`, `mtrace`, `camtrace`: per-frame state of
    enemies, the knight, mechanisms and the camera
  - `setview`: draws a sprite set's frames to a PNG
  - `pals`: palette coverage
  - `gfx`: each room's graphics id; a set's bank is its rooms' objGfxId - 1
  - `layout.py`: maps decomp data arrays to file offsets
  - `sheet.py`: contact sheets
- **Screenshots** go to `~/Documents/Requiem-assets/screens/`, never into the repo.
- **Finding a table's place on the disc:** search the stage BIN for the
  decomp's values. The stage loads at 0x80180000, so file offset = address
  - 0x80180000. Every table the engine reads must be a `GameTable`.
- **The state hash mixes in the room's index in the world list.** Adding a
  stage that sorts before others changes every disc scenario's hash without
  changing gameplay; prove it with frames and `--csv` traces, as in
  `docs/BASELINE.md`.
- `Claude outputs/import_screen_preview.png` is an untracked file from an
  earlier session that `check_clean.py` flags. Don't commit it.

## Royal Chapel and Castle Keep (2026-12-27)

Done and committed: chapel enemies and works (chapel_enemies.cpp, chapel_works.cpp, render_chapel.cpp); the Hippogryph
(hippogryph.cpp) with Maria's talk after it (hip_meeting.cpp, cutscene.json "bo5"); the Keep's Flea Riders
(keep_enemies.cpp), camera locks (camera_lock.top_*), lamp shaft lift, riding lifts, lion lamps, hidden stairway and
switch, cracked walls (keep_works.cpp, rooms.json per_stage.top tile_sets). The Silver Ring (dai prize 2, dai_00) sits
past the mist door and spikes: it takes Form of Mist and the Spike Breaker. Maria's talk there has its own section above.

Left for later:
- The lifts' bump-from-below dip. (The trapdoor's camera rebase is done: `Game::climb_out_of_corridor`.)

## The Richter fight (2026-12-28)

Done: the walk to the throne (`Game::check_throne_trigger`), the fight, both endings and the talk in the throne room.

- `richter.cpp`: his body (stand, walk, jump, slide, slide kick, blade dash, backflip, hurt, fall) and the mind that
  picks his plans and answers what Alucard does. At half strength he laughs, calls the flame whip and plays rougher.
- `richter_weapons.cpp`: the whip's links, cross, axe, holy water and its flames, the crashes (cross, storm, book,
  agunea) and Shaft's orb. `render_richter.cpp` draws what isn't a plain sprite.
- `richter_scene.cpp`: who holds Alucard's buttons in the talks, the white outs, Richter and Maria at the throne.
- Endings: Richter killed leads to the cliff and the credits (`ending.h`, first section); the orb broken (seen and struck only with the
  Holy Glasses on) frees him, records event 14 and UpperFlag::SavedRichter, plays the throne talk and sends
  Alucard to the way up (first section). The end of that talk sets `inverted_open`.
- Alucard dying in the room starts the room over, talk included, as in the other bosses' rooms.
- A blow that throws Alucard at a room edge with nothing beyond it now stops him there (`Game::check_room_exit`); before,
  he hung at the edge for good.
- Tests: `test_richter`. Probes: `~/Documents/Requiem-assets/_probe/richter/` (`ricprobe` runs the fight, either ending
  or the throne and makes a sheet; `soak2.cpp` plays many fights with random buttons).

Left out or simplified:
- The inverted castle isn't built: Alucard is taken up to it, and the game ends there (first section).
- His high jump, dagger and button-triggered flame whip crash: his mind never uses them.
- The exact palette tables of his blinking, afterimages and power-up rings are our own approximations.
- His answers to Alucard's spells wait for spells to exist.
- Not yet played by a person: difficulty and feel are checked only by scripted and random play.

## The Abandoned Mine and the Catacombs (2026-12-27)

Done: both stages with their bosses, chi and cat with bo7 (Cerberus) and bo1 (Granfaloon).

- Mine: the demon switch and its wall, the cracked wall, the falling stairs and step (`mine_works.cpp`); Gremlin, Salem
  Witch, Venus Weed (`mine_enemies.cpp`, `render_mine.cpp`).
- Catacombs: cracked walls, coffins, stone lifts, the spike room's switch (`catacombs_works.cpp`); lava, cavern, the
  dark spike room and the bat's echo in it (`catacombs_scenery.cpp`); the slimes, Wereskeleton, Grave Keeper
  (`catacombs_enemies.cpp`); Bone Ark, Lossoth, Discus Lord, Hellfire Beast (`catacombs_beasts.cpp`, `render_beasts.cpp`).
- Both bosses share `lair_fight.h` (gates, music, prize, the recorded win) and `Game::place_lair` / `update_lair`:
  `cerberus.cpp`, `granfaloon.cpp`, `render_granfaloon.cpp`. Cerberus's code isn't in the decomp; his behaviour was read
  from a machine-code listing. Once beaten, the way in leads to the stage's own empty room instead.
- Granfaloon and his gates are drawn behind the room's tiles when their depth is below them (`draw_behind_tiles` in
  `render.cpp`); every other enemy still goes over the tiles. `SpriteDraw::swap_from` / `swap_to` run his glow.
- `enemy_tools.h` holds small helpers these enemies share. A GameTable must be declared at file scope: one inside a
  function registers too late and never loads.
- Every doorway of the four stages was tried by a program (`links.cpp`), and the ways between the Caverns, the Mine and
  the Catacombs, both beaten bosses' rooms and the lit spike room were re-entered. Probes:
  `~/Documents/Requiem-assets/_probe/mine/` (`probe`, `links`, `col`, `tools/checks.sh`).

Left for later:
- The echo's light in the spike room ignores the bat's lean.
- The Grave Keeper at a ledge: TODO(verify) in `catacombs_enemies.cpp`.
- Kicked up past the top of his room, Granfaloon jumps to the left limit: the original's own slip, kept on purpose.
- Bosses' fights were watched with scripted buttons, not yet played by a person: difficulty and feel are unchecked.

## The warp rooms (2026-12-27)

Done: the normal castle's five warp rooms and their loading corridors (stage wrp; IMPORTER_VERSION 33).

- `warp_room.h/.cpp`: the dais, its light, the white, the rocks and the order of the rooms; `render_warp.cpp` draws
  them. `Game::update_warp_room` starts it (up on the middle of the dais, standing or walking) and changes the room,
  staying white (`Transition::white`). The rooms he has been in are `CastleFlags::warps`, saved as "warps N".
- While the light takes him he is drawn behind the room's tiles (`g_hero_deep` in `render.cpp`).
- The Outer Wall's red door to its warp room (no1_13, parameter bit 0x10) stands a screen inside its room:
  `RedDoor::inner`. It opens the wall's column beside it, he passes behind the scenery, and `Game::inner_exit` ends the
  room there while he is let through. The importer leaves the bit out of the door's tile row.
- Walked both ways: Castle Entrance (both versions of it, in), Abandoned Mine, Outer Wall, Castle Keep, Olrox's Quarters. Probes:
  `~/Documents/Requiem-assets/_probe/warp/` (`probe` with WARPS=bits, `links`, `checks.sh`).

Left for later:
- (Silent in the original; ours play the area's song at half volume: the owner, Dec 29.)
- Whether he can start a warp in mid-air in the original isn't known; here he must be on the ground.
- Not played by a person or listened to yet.
- The inverted castle's warp rooms (rwrp) wait for that castle.

## Olrox's Quarters and the Colosseum (2026-12-28)

Done: both stages with their bosses, no2 and are with bo0 (Olrox) and bo2 (the Minotaur and the Werewolf). Importer 37.

- Olrox's Quarters: bookcases, balcony, night sky with its houses, the cracked wall and ceiling, prisoners
  (`olrox_works.cpp`, `render_olrox.cpp`); the magically sealed door.
- Colosseum: the lift between its floors, the shutter to the Royal Chapel, the cracked ceiling, fountain, torches,
  gates (`colosseum_works.cpp`, Mechanism kinds Ar*).
- Enemies of both (`colosseum_enemies.cpp`): Valhalla Knight, Blade Master, Blade Soldier, Paranthropus.
- Olrox: `olrox.cpp` is the man, his hall and the change; `olrox_demon.cpp` what he turns into, `olrox_figure.cpp` how
  its body is put together; `render_olrox_fight.cpp` draws both. The demon's code isn't in the decomp: its behaviour was
  read from a machine-code listing.
- The arena: `arena.cpp` (the master who orders the two in pairs of moves, the dark columns), `minotaur.cpp`,
  `werewolf.cpp`, `render_arena.cpp`; `arena_fight.h` explains how they work together. The talks with Richter before it
  and Alucard's words after are `arena_scene.cpp`. That the first has been heard isn't saved (`Game::arena_talk_heard_`);
  the second is a castle flag (`UpperFlag::ArenaLastWord`).
- Both use `lair_fight.h`. Once beaten, the ways in lead to the stage's own plain room.
- `CastleFlags::upper` is 64 bits now; older saves still load.
- Every way in and out was walked by a program: Marble Gallery, the Royal Chapel (two ways), the warp room, and each
  stage to the other. Tests: `test_arena`. Probes: `~/Documents/Requiem-assets/_probe/olrox/` (`probe`, `links`,
  `showset`, `checks.sh`; BEATEN=event starts with a boss beaten).

Left for later:
- Coming into the arena from the right for the first time, Alucard walks over to the left end for the talk; the original
  seems to put him there at once: TODO(verify) in `arena_scene.h`.
- The smoke in the dark columns burns out to white where it is thickest: TODO(verify) against the original.
- The flames the Werewolf melts in use the Minotaur's pictures and our own swirl, not the original's own page.
- Bosses' fights were watched with scripted buttons, not yet played by a person or listened to: difficulty and feel are unchecked.

## The Castle Center's last pieces (2026-12-28)

The Center itself was finished 2026-12-27. Done now (importer 38, only `tables.json` changed):

- The castle map draws the 15 hidden ways once they are open (`open_passages`, `CastleMap::draw_passage` in
  `castle_map.cpp`; the places and flag numbers are the disc's table `map.passages`). The inverted castle's flags are in the table's last column, unread.
  A way opened from its far side shows too (see "the castle map, checked as a whole").
- The lift cage has its roof (`Mechanisms::write_solids`), at both ends: Alucard dropping from the clock room lands on
  it and has to step off. Only the room's own tiles keep a crouching Alucard down now (`Player::ceiling_level`), as in
  the original; objects used to count too, which would have held him down in the cage for good.
- The lift's floor holds him from its first frame in a room (he used to fall for two frames).
- The clock room was compared with the original's code and the disc's palettes: the shadows come out as our halving, the
  glow is added, the stage's music starts again on leaving, and the right statue follows the stopwatch. The last was
  also tried in play.
- Walked by a program in one run: both rings on, the floor opening, the lift, Maria's scene, and back up to the clock room
  as the bat. Probes: `~/Documents/Requiem-assets/_probe/center/` (`full`, `cage`, `watch`, `ways`, `mapall`; `build.sh NAME`).

Left for later:
- Not played by a person or listened to.
- The Center's moving car (type 28) is in the original's code but no room places it: left out.
