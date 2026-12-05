# Matching the original's movement

Our movement rules come from the decompilation. To prove they match frame for
frame, record what the original game does and replay the same inputs here.

// All player character sprites and animations are allowed to be imported for the
//test purpose of this project

## 1. Record in BizHawk

1. Install [BizHawk](https://tasvideos.org/BizHawk) and load your own copy of the
   game (US release) with the PlayStation core.
2. Play to a room with a long flat floor and no enemies nearby. The long hallway
   just after the castle entrance works well.
3. Stand still. Open **Tools > Lua Console**, then **Script > Open Script** and pick
   `tools/bizhawk/sotn_trace.lua`. A "REC" counter appears.
4. Do each move from a standstill, and come to a full stop between moves:
   - walk right a few steps, stop; walk left, stop
   - tap jump; full jump held to the top; jump released halfway
   - jump while walking, keep holding the direction until you land
   - jump while walking, let go of the direction in the air
   - walk off a ledge (any drop) and steer while falling
   - walk off a ledge and press jump immediately
   - a long fall (several screens) for the hard landing
   - crouch and stand up; crouch and turn around; backdash
   - with Leap Stone: double jump, then dive kick (down + jump during the second jump)
   - with Gravity Boots: down, up, jump from a standstill
5. Stop the script in the Lua Console. `sotn_trace.csv` is saved next to the script.

Using a frame-advance key (BizHawk: **F** by default) for precise tap timings helps but
isn't required.

## 2. Compare

```sh
cmake --build build                                  # needs the headless runner
tools/compare_trace.py sotn_trace.csv --auto         # every move that starts from a standstill
tools/compare_trace.py sotn_trace.csv --start 300 --end 420   # one slice, by row
```

`--auto` splits the recording at each standstill and replays each move in a long
flat room. It prints `MATCH`, or the first frame that differs with the frames
around it, comparing velocity, distance moved, facing and state, all in exact
16.16 units.

Moves that touch walls, or use abilities the engine doesn't have yet, are skipped.
The comparison room is flat, so slope behaviour can't be compared this way yet; that
needs the real room geometry, which comes with the asset extractor.

# Content packs

`tools/make_pack.py` turns the converted `.room` files into a content pack (see
`docs/CONTENT_PACKS.md`):

```sh
tools/make_pack.py ~/Documents/Requiem-assets/content/rooms \
                   ~/Documents/Requiem-assets/content/packs/castle-entrance
```

# Weapons

`tools/convert_weapons.py` reads the hand equipment table (DRA.BIN) and each
weapon's swing data (WEAPON0.BIN) into `content/player/weapons.txt`, numbers
only. `tools/make_pack.py` copies it into the pack beside `alucard.anim`.

```sh
tools/convert_weapons.py ~/Documents/Requiem-assets/disc/us \
                         ~/Documents/Requiem-assets/content/player/weapons.txt
```

A weapon file can serve several items, each with its own record (its own
hitboxes); weapons are numbered file * 8 + record, and each item names
the one it uses. Shields' files have no swing records: their fourteen
animations (`wanim`: hold, raise, lower) and hitboxes are written instead.
Run `make_pack.py` afterwards so the pack gets the new file.

# Enemies, items, sprite sets and stage tables

All of these write into `~/Documents/Requiem-assets` (never the repository);
`tools/make_pack.py` then copies them into the pack.

```sh
A=~/Documents/Requiem-assets
tools/convert_sprite_sets.py $A/disc/us $A/content/sprites no3   # indexed animation sets + palettes
tools/convert_items.py $A/disc/us $A/content/sprites            # item data, icons, menu font, portrait
tools/convert_enemies.py $A/disc/us $A/content/enemies/no3.json  # enemy stats and drops
tools/convert_stage_data.py $A/disc/us $A/content/rooms no3     # water areas, room-placed items
```

# Weapon pictures and sound scripts

```sh
A=~/Documents/Requiem-assets
tools/convert_weapon_sprites.py $A/disc/us $A/content/sprites    # each weapon's swing pictures and palettes
tools/convert_sounds.py $A/disc/us $A/content/audio SD_COMMON SD_ALK SD_ZKNO3 SD_ZKNP3
```

`convert_weapon_sprites.py` reads `content/player/weapons.txt` (run
`convert_weapons.py` first) to know which frames the swings use.
`convert_sounds.py` also writes `scripts.txt`, the note sequences the
"bank 9" effects play, and each tone's envelope and each sample's loop.
`convert_music.py` cuts only songs it hasn't cut before (delete a WAV to cut
it again).

# Cutscenes (dialogue, portraits, voice, the BIOS font)

```sh
A=~/Documents/Requiem-assets
tools/convert_sprite_sets.py $A/disc/us $A/content/sprites no3   # includes Death's set 8, his glow picture and the swirling sky's texture
tools/convert_cutscene.py $A/disc/us $A/content/sprites no3 [--bios /path/to/your/scph1001.bin]
tools/make_pack.py $A/content/rooms $A/content/packs/castle-entrance
```

`convert_cutscene.py` writes `no3_cutscene.bin` (the script, its event
timeline, the speakers' names and palettes, the box's sweep table and each
spoken line's length) and `no3_portraits.isprites`. The voice lines
themselves are the streamed-audio entries `convert_music.py` already cuts
(sound IDs 0x35F-0x363 are table entries 0x5F-0x63).

The US dialogue's letters aren't on the game disc: the game asks the
PlayStation BIOS for its built-in Shift-JIS font. Give `--bios` the BIOS
file you use with BizHawk (any 512 KB retail BIOS) to convert them into
`dialogue_font.isprites`; until then the menu font's letters stand in.
Re-run CMake after pulling these changes (two new source files).

The Alchemy Laboratory's meeting (room nz0 1, `core/src/maria_scene.cpp`)
needs the stage's script and its visitor's pictures:

```sh
A=~/Documents/Requiem-assets
tools/convert_sprite_sets.py $A/disc/us $A/content/sprites nz0   # includes set 15, the visitor
tools/convert_cutscene.py $A/disc/us $A/content/sprites nz0 [--bios /path/to/your/scph1001.bin]
tools/make_pack.py $A/content/rooms $A/content/packs/castle-entrance
```

`nz0_cutscene.bin` is RQCS version 2: it also holds the visitor's eleven
animations as the overlay has them. Version 1 files (no3's) still load.
The voice lines are streamed-audio entries 0x69-0x6D (sound IDs
0x369-0x36D), which `convert_music.py` cuts like the others.

# Stages and the ways between them (the Alchemy Laboratory)

```sh
A=~/Documents/Requiem-assets
tools/convert_rooms.py --disc $A/disc/us $A/extracted/assets $A/content/rooms no3 np3 nz0
tools/convert_stage_data.py $A/disc/us $A/content/rooms nz0
tools/convert_sounds.py $A/disc/us $A/content/audio SD_ZKNZ0
tools/convert_sprite_sets.py $A/disc/us $A/content/sprites nz0   # nz0.palettes, the laboratory's enemy sets
tools/make_pack.py $A/content/rooms $A/content/packs/castle-entrance
```

`convert_stage_data.py` also writes each stage's breakable table
(`breakables`: per type its animation, hitbox height, explosion, set and
blend mode; read from the stage's e_breakable data, whose start per stage
is taken from the decomp's splat layouts) and, where the search finds
none, the prize table from the layout's `d_prize_drops` (NZ0: 6 entries at
0x801813BC). It also writes each stage's entity set-up table
(`einit`: the decomp's EInit entries, 12 bytes each in the overlay, found
by its first three entries). `convert_sprite_sets.py` writes the shared DRA
sets only when converting no3, so converting another stage leaves them
alone; its `STAGE_SETS["nz0"]` names each set's graphics bank by the
entityGfxId of a room whose bank fills the video memory the set's frames
read (the bone scimitar's set 3: bank 19, room 18; room 10's bank 11 doesn't
hold it).

Each stage's room table ends with squares that lead to other stages (tile
definition 0xFF): `convert_rooms.py` no longer writes room files for them
(they used to come out as copies of other rooms at the wrong place; move any
old `no3_28`-`no3_31` and `nz0_29`-`nz0_31` files out of your rooms folder and
pack). It writes `<stage>.links` instead: `music ID` from DRA.BIN's stage
table (0x800A3C40, 0x2C bytes an entry) and `teleport L T R B ROOM X Y` from
DRA.BIN's room-teleport table (0x800A245C, 10 bytes an entry: x, y, the
destination room as an offset into its stage's room table, the stage left,
the destination stage). `make_pack.py` copies them into the pack's stage
entries.

# The castle's mechanisms (doors, switches, weights, rocks)

```sh
A=~/Documents/Requiem-assets
tools/convert_rooms.py --disc $A/disc/us $A/extracted/assets $A/content/rooms no3   # their tile swaps
tools/convert_sprite_sets.py $A/disc/us $A/content/sprites no3                      # the weights' chain
tools/make_pack.py $A/content/rooms $A/content/packs/castle-entrance
```

`convert_rooms.py` writes each mechanism's tiles as named swaps in its room
(`TILE_SETS`: the cavern and heart room doors, the trapdoor, the weights,
the merman rocks, the Jewel Sword room's wall, the stairway piece); names
starting `bg_` change the background layer. Their new tile pictures are
numbered after every room's own, so existing picture numbers don't move.
Their own pictures are the stage's set 1 (`convert_stage_sprites.py`).

The room foregrounds (the loading rooms' archways, no3 rooms 21-27):

```sh
tools/convert_objects.py $A/disc/us $A/content/objects 3 6 12
```

Sets 6 and 12 cut their pictures from a square of video memory that
F_GAME.BIN leaves empty; the game fills it from DRA.BIN's own graphics lists
(lists 3 and 4), which the converter now unpacks first. `make_pack.py`
copies `dra6.sprites` and `dra12.sprites` beside the candles.

The castle map:

```sh
tools/convert_map.py $A/disc/us $A/content/map
```

writes `castle.rqmap`: the blueprint (F_MAP.BIN, the whole castle at 4 px a
map square), the map's palette and the cursor's picture (from F_GAME.BIN).
`make_pack.py` copies it into the pack as `castle_map`.

The red doors: `convert_rooms.py` also writes each door's doorway tiles as
`red_shut_TX_TY` / `red_open_TX_TY` swaps (the stage's red door tile table,
NO3.BIN 0xDA0, NP3.BIN 0xD78, row by the door's parameter), and
`tools/convert_red_door.py $A/disc/us $A/content/sprites` cuts the leaf's
picture (texture page 0x1F from F_GAME.BIN, drawn with palette 0x198) into
`red_door.isprites`, with the shut door's own picture (DRA.BIN's shared set
7, frame 1: the door edge-on and its glowing outline, palette 0x16D) as frame
2. Run `make_pack.py` after both.

The Alchemy Laboratory's sealed door (room 2) uses the same machinery:
`convert_rooms.py` writes its doorway swaps from NZ0.BIN's sealed door tile
table (0x26D0, `SEALED_DOOR_TILES`), and `convert_sprite_sets.py ... nz0`
cuts its picture (texture page 0x15, graphics bank 2) into
`nz0_sealed_door.isprites`: frame 1 the leaf (palette 0x232), frame 2 the
shut door's glow (palettes 0x233-0x236 in turn).

# Sub-weapons

```sh
A=~/Documents/Requiem-assets
tools/convert_subweapons.py $A/disc/us $A/content/sprites            # the table, the dagger, flames, stopwatch
tools/convert_sprite_sets.py $A/disc/us $A/content/sprites no3       # DRA set 9: the holy water's vial
tools/make_pack.py $A/content/rooms $A/content/packs/castle-entrance
```

`subweapons.txt` is the original's sub-weapon table (attack, hearts,
element, how many at once, invincibility, stun, throwing animation);
`subweapons.isprites` the pictures they cut from video memory.
It also carries the original's spell table as `spell N ATTACK MP ELEMENT INV
STUN HITBOXSTATE HITEFFECT` lines (32 of them); spell 9 is the bat's fireball.

Loading and save rooms: `convert_rooms.py --disc` decodes the shared tile
graphics those rooms use (DRA.BIN's graphics list 3 for save rooms, 4 for
loading rooms, with F_GAME's palettes) alongside the stage's own, so they are
drawn with their real pictures rather than as shapes.

# Title screen and file menu

```sh
A=~/Documents/Requiem-assets
tools/convert_menu.py $A/disc/us $A/content/menu
```

`menu.rqmn` holds the title screen's pictures (from `BIN/F_TITLE0.BIN` and
`F_TITLE1.BIN`: the background, the logo, the "press start button" strips,
the lines below and the logo's shimmer) and the file menus' (from
`ST/SEL/F_SEL.BIN` with `SEL.BIN`'s palettes: the background, the 16 x 16
name-entry font, the 8 x 8 digits, the windows, the blocks and the 16 save
icons), each with its own colours, plus the glowing palettes. The app loads
it from `content/menu` beside your rooms.

# Save rooms' coffin

```sh
A=~/Documents/Requiem-assets
tools/convert_save_coffin.py $A/disc/us $A/content/objects
tools/make_pack.py $A/content/rooms $A/content/packs/castle-entrance
```

`save_coffin.txt` holds the save point's shapes from DRA.BIN (the floating
gem, the coffin, its 18 glowing edges, the gem-to-coffin morph and the lid's
texture coordinates) with the lid's texture (page 0x1B from F_GAME.BIN,
palette 0x1F1); `make_pack.py` copies it into the pack as `save_coffin`.
`convert_rooms.py` marks save rooms with a `save_room` line.

