# Content packs (format 1)

A content pack is a folder with a `pack.json` and a `rooms/` folder of room
files in JSON. The game loads every pack it finds, in order, and builds one
world from them. Later packs can add rooms, replace rooms, take rooms out,
and change a stage's tile pictures. A new room placed on the castle map next
to an existing doorway joins it with no change to the existing room, so
hand-made or generated rooms can be added beside the original ones.

Packs made from your disc hold the game's own data. They live in the disc
cache, outside the repository (see `CLAUDE.md`). Packs in the repository
(`content/standin`, `content/packs`) hold only original work. Mods are packs
too, and hold only their creators' own work.

## Where packs are found

Packs load in layers, each a folder of pack folders (see `docs/ASSET_IDS.md`):

1. **Stand-ins** (`content/standin`): ship with the engine.
2. **Disc cache** (`<disc cache>/packs`): the importer's output from your disc.
3. **Examples** (`content/packs`): the engine's example packs. They build on
   the disc's content, so they load only when layer 1 or 2 is there.
4. **Mods** (the `mods` folder in the app's per-user folder, or `--mods DIR`).

Every pack of an earlier layer loads before any pack of a later one, so a mod
always wins over the disc cache, and the disc cache over the stand-ins.

- **Desktop app:** the layers above. `--disc-cache DIR` and `--mods DIR`
  choose those folders. `--rooms DIR` instead loads a plain folder of `.room`
  files instead (a developer tool).
- **Headless runner:** `--disc-cache DIR`, `--mods DIR` or `--layers` load
  the layers. `--packs DIR` (repeatable) loads exactly the folders given, each
  as its own layer. `--room ID` picks the start room; without it, the packs'
  start room is used.

Each folder is scanned for subfolders that contain a `pack.json`.

## pack.json

```json
{
  "format": 1,
  "id": "castle-entrance",
  "name": "Castle Entrance (from your disc)",
  "after": [],
  "start": "no3_00",
  "stages": {
    "no3": {
      "tiles": "art/no3.tiles",
      "lit_tiles": "art/no3.lit.tiles",
      "pages": "art/no3.pages",
      "sprites": "objects/no3_ovl1",
      "data": "art/no3.stage.json"
    }
  },
  "candle_sprites": "objects/dra3.sprites",
  "player_anims": "player/alucard.anim",
  "sprite_sets": "sprites",
  "items": "sprites/items.json",
  "sounds": "audio",
  "music": "music",
  "menu": "menu/menu.rqmn",
  "tables": "tables.json",
  "rooms": "rooms",
  "remove": []
}
```

| Field | Meaning |
| --- | --- |
| `format` | Must be `1`. |
| `id` | Letters, digits, `_` and `-` only. Must be unique. |
| `name` | For people. Optional. |
| `after` | Ids of packs this one loads after. Ids of packs that aren't installed are ignored. |
| `start` | The room the game starts in. The last pack that sets it wins. Default: the first room loaded. |
| `stages` | Per stage, the files its rooms draw from. Each field given replaces what earlier packs set for that stage. `tiles` are tile pictures (RQTS); `lit_tiles` are the same pictures during a lightning flash; `pages` are scenery texture pages (RQPG); `colours` are programs that change colours while the game runs, as text (`core/include/requiem/palette_anims.h`: `anim ID KIND FREQ`, then a `set OFFSET COLOURS...` line per step), and `moving_tiles` the tile pictures they change, as colour numbers (RQMT, `core/src/stage_colours.cpp`); `data` is the stage's tables (`core/src/import_stage_data.cpp`: `water`, the water areas that `alu_water_effect` objects name, and `prize_drops`, the items `persistent_item_drop` objects place); `sprites` is a path prefix for the stage's animation sets (`<prefix>.sprites`, `<prefix>_pXX.sprites`, `<prefix>_tN.sprites`). Only the start room's stage uses its animation sets. `music` is the music id the stage plays (the original's stage table; the Castle Entrance keeps its own rules), and `teleports` lists the map squares that lead to another stage: `{"squares": [left, top, right, bottom], "room": "nz0_10", "x": 752, "y": 132}` (leaving a room into those squares enters that room with Alucard at x, y; `core/src/import_rooms.cpp` writes them from the original's tables). A teleport with `"boss": true` is a boss room's way in: it is taken before the stage's own rooms, and, with `"until": N`, only until time-attack event N (0-31, a boss beaten) is recorded in the save. `add_teleports` is the same list, added to the stage's teleports instead of replacing them (a new stage's way in from an old one). The Castle Entrance is two stages, no3 on the first visit and np3 on every later one: a new stage's teleport to a `no3_` room leads to the same `np3_` room once Alucard has been in np3, and the entrance's edits and teleports must be given for both. `sprites_like` names another stage whose animation sets and colours this one draws its enemies with (a new stage that borrows the Castle Entrance's mermen: `"sprites_like": "no3"`). |
| `candle_sprites` | The shared candle animation set (RQOB). |
| `sprite_sets` | A folder of indexed animation sets (`*.isprites`, RQIX) and palettes (`*.palettes`, RQPL), drawn with the original's palettes so that hit flashes and palette changes work: `dra<N>` are DRA.BIN's shared sets (explosions, candles and prizes, puffs), `<stage>_ovl<N>` a stage's own sets (an entity's `anim_set` 0x8000 \| N), `<stage>_water` the translucent water surface, `items` the item icons, `menu` the menu's font, Alucard's portrait (frames 256, 257) and the Relics page's lamps ON and OFF (258, 259; 47 x 15, palettes 0x1C8-0x1CE as they pulse), `weapon<NN>` / `weapon<NN>_front` each weapon file's pictures with `weapons.palettes` and `weapon_sprites.txt` (`core/src/import_sprites.cpp`, `core/src/import_items.cpp`, `core/src/import_sprites.cpp`). Without it, enemies and drops are drawn as plain boxes. A later pack's `sprite_sets` are laid over the earlier ones: a set or palette of the same name replaces the earlier one. A pack's own enemy draws from the set named after its definition (`sluice_wraith.isprites`), starting in its definition's `palette`; a shared palette file is one whose name isn't a stage's (three characters with a digit, or three characters with the stage's own `<stage>_ovl<N>` sets in the same folder, as `cen`). A room's `gfx_bank` picks `<stage>_ovl<N>_b<bank>` over `<stage>_ovl<N>` where the importer wrote one: the set as that room's graphics bank leaves video memory. |
| `items` | Item data (`core/src/import_items.cpp`): names, descriptions and stats of hand items, armour and relics, the menu's words, the experience table. Without it, built-in basics are used. |
| `relics` | Relics of the pack's own, or other words for one of the game's: a list of `{"number", "name", "description", "sprites", "frame", "palette"}`. `number` is 0 to 29 for the game's; 30 is the Twin Emblem, which the engine knows what to do with; 31 is free. The description has room for 40 letters. The picture is `frame` (default 1) of the set `sprites`, in `palette`; without them, the one the relic had. A room's `relic_orb` object with the number as its `params` places it. |
| `player_anims` | Alucard's animation data. The pictures are read from the `.sprites` file of the same name beside it, and the hand equipment and weapon data from `weapons.txt` in the same folder (`core/src/import_player.cpp`). |
| `enemy_defs` | A JSON file of enemy definitions (see Enemies below). |
| `enemy_book` | The librarian's enemy list: `{"entries": [...]}`, one record per entry in the list's order (`{}` for none), each `{"table_id", "name", "level", "hp", "exp", "strong", "immune", "weak", "absorb", "rare_item", "uncommon_item"}` (`core/src/import_enemies.cpp`). A later pack's file replaces the earlier one. |
| `enemy_pictures` | Each enemy list entry's picture (RQEP: `RQEP`, then width, height and count as 16-bit numbers, then each picture's pixels as 16-bit colours, 0 clear). A later pack's file replaces the earlier one. |
| `sounds` | Folder of sound effects: `sfx.txt`, `scripts.txt` and one folder per sound bank (`core/src/import_sounds.cpp`); `sequences.txt` lists tunes kept as notes (id, a SEQ file, the bank it plays on, volume, echo, and 1 where the original's list has it end, though as a room's music it goes round all the same: `core/include/requiem/sequence.h`); `echo.txt` is the echo's setting (32 numbers: `core/include/requiem/reverb.h`), heard on the instruments a bank's `echo program index` lines name. Without it, the game is silent. |
| `music` | Folder of songs and voice lines with `music.txt` (entry, file, volume, then). Unlike the other files, a later pack's songs are added to the earlier packs': only an entry of the same number is replaced. The music number a stage's `"music"` names is the entry + 768 (0x300), and `then` is 0 to go round, 1 to go on to the next entry, which goes round, 2 to play once. A song that goes round may name two more numbers, in seconds of its file (`1024 song.wav 70 0 58.91 183.405`): it plays from its start up to the second, then round from the first, so one file has an opening heard once and an ending never reached. The turn is blended over 45 ms; pick two places on the same beat. A pack's own songs take numbers from 1792 (0x700, entry 1024) up. A song file is a stereo WAV (your own; 16-bit, or IMA ADPCM at a quarter of the size: `ffmpeg -i song.mp3 -ar 37800 -ac 2 -c:a adpcm_ima_wav song.wav`) or, as the game's importer writes them, `.rqxa`: the disc's compressed streamed audio, decoded when the song starts (`core/include/requiem/xa_audio.h`). |
| `menu` | The title screen and file menu's pictures (RQMN, `core/src/import_menus.cpp`). |
| `tables` | The game's number tables (`core/src/importer.cpp`): `{"id": [numbers...]}`. Each table named replaces what earlier packs set. The ids and lengths are listed in `docs/ASSET_IDS.md`. |
| `rooms` | Folder of room files. Default `rooms`. |
| `remove` | Ids of rooms from earlier packs to take out. |
| `effects` | Sound effects of the pack's own: `[{"id", "file", "volume"}]`. `id` 4096 to 32767 (what the engine asks for is in `sfx_ids.h`), `file` a mono 16-bit .wav, played through once, `volume` 0 to 127 (default 127). They play with or without the disc's sounds; several can sound at once, and one that can't be read is left out. |
| `room_edits` | Changes to rooms already loaded: `{"room", "x", "y", "w", "h", "code", "picture"}` gives a box of tiles (in tiles; `w`, `h` default 1) one collision code and foreground picture (both default 0, empty), for example to cut an opening in an old room's wall without copying the room. `"pictures"` gives a picture for each tile instead (one string a row, four hex digits a tile), `"bg_pictures"` the same for the background. `"add_objects": [{"name", "x", "y", "params"}]` puts objects in the room, with or without a box of tiles. `"objects_from": "room_id"` first gives the room another loaded room's objects instead of its own. `"look_from": "room_id"` gives the room the looks of another loaded room of the same size, of any stage: its tiles and their collision, both layers with their settings and the tiles its doors change, drawn with that stage's pictures (its objects only with `"objects_from"` as well). With no such room loaded it keeps its own. Applied after this pack's rooms load; a room that isn't loaded is passed over. |
| `trapdoor_open` | `"soul_of_bat"`: the Castle Entrance's trapdoor (no3_00, np3_00) is plain floor from above, as in the original, until Alucard has the Soul of Bat; from then on it is open, whichever way he comes, and he is told so once, when he is next in the Outer Wall. `true`: it is open from the start. The last pack that sets it wins. |

All paths are relative to the pack folder and must stay inside it.


Made for original stages (the Northern Channel uses all of them):

- A stage's `"own_map": true` gives it a page of its own on the map screen, for
  squares off the castle's map. It fills in as rooms are visited, is kept in
  the save, and doesn't count towards the castle's percentage.
- `"map_shift": [x, y]` draws such a stage on the castle's map instead, its
  squares moved by so many, once it has been entered. The map is made wider
  as needed; rows above 0 or below 63 aren't shown. On a screen too narrow
  for all of it, the map opens at his square and Left and Right slide it.
- A background's `"flags": 65536` repeats it at its own size rather than the
  room's.
- A stage's own animation sets are `<stage>_ovl<n>.isprites` in its pack's
  sprite folder; they are looked for before the ones of the stage it is like.
- A breakable type's `"drop": -3` drops what its object's parameters name each
  visit, with or without the Cube of Zoe. `-1` gives the prize of the stage's
  `prize_drops` they name, `0` and up that prize, until it has been picked up.
- What else a breakable type may say: `"sound"`, the effect it breaks with (a
  number of `sfx_ids.h`; 0 none; left out, a candle's), `"sound_placed": true`
  to hear it from its place; `"falls"`: `"tall_candelabrum"`,
  `"short_candelabrum"` (the pictures `<stage>_candelabrum_pieces`: top, neck,
  stem), `"brazier"` or `"tall_brazier"` (frames 28 to 34 of the stage's set 1);
  `"burst"`, the effect as a candelabrum's piece meets the floor;
  `"smoky": true`, dull smoke for its explosion; `"name"`, for
  `requiem_headless --list-breakables`.
- The enemy behaviour `water_sheet` is see-through water: parameter bits 0-7
  width and 8-15 height in tiles, bit 16 no open surface, bits 17-22 how many
  tiles under the surface it starts. Its palette's first five colours are the
  shallows, the depths, the light, the crest and its edge.

### Load order

Packs load layer by layer. Within a layer, a pack loads after every pack of
that layer named in its `after` list, and otherwise in order of id. (Names in
`after` from another layer are ignored: an earlier layer's packs have loaded
already, and a later layer's always load after.) Two packs with the same id, or packs that wait for
each other, are an error. For each pack in order:

1. Its stage files, start room and other files replace earlier ones.
2. The rooms in `remove` are taken out.
3. Each `rooms/*.json` file, in order of file name, adds a room. A room whose
   id is already loaded is replaced.

## Rooms

One room per file. A room is either drawn as a character `grid`, for
hand-made and generated rooms, or given as collision `codes` with optional
tile pictures, which is how the importer writes the original rooms.

### Grid rooms

```json
{
  "id": "annex_hall",
  "stage": "no3",
  "name": "Annex hall",
  "map": [22, 37],
  "grid": [
    "################",
    "#..............#",
    "...............#",
    "..P........R...#",
    "################"
  ],
  "objects": [{"name": "breakable", "x": 120, "y": 40, "params": 1}],
  "enemies": [{"kind": "walker", "x": 200, "y": 64}]
}
```

The grid characters are the ones in `core/include/requiem/room.h`:

| Character | Meaning |
| --- | --- |
| `#` | Block |
| `.` or space | Empty |
| `P` | Player spawn (exactly one) |
| `-` | Drop-through ledge |
| `=` | Floor that isn't a wall |
| `^` | Spikes |
| `%` | Grate that mist passes through |
| `~` | Water |
| `/` `\` | 45° floor slopes |
| `ab` `BA` | 22.5° floor slopes |
| `wxyz` `ZYXW` | 11.25° floor slopes |
| `k` `K` `mn` `NM` | Ceiling slopes |
| `E` | Test dummy enemy |
| `R` | Walking test enemy |

A grid room takes its size from the grid and its spawn point from `P`. It has
no tile pictures, so the game draws it from its collision.

### Code rooms

```json
{
  "id": "no3_19",
  "stage": "no3",
  "name": "NO3 room 19",
  "size": [16, 16],
  "spawn": [1, 9],
  "map": [18, 44],
  "layer_z": [2, 0],
  "exit_right": "no3_00",
  "codes": ["0000...", "..."],
  "fg": {"flags": 40, "rows": ["0000...", "..."]},
  "bg": {"width": 16, "height": 16, "scroll": 1, "flags": 0, "rows": ["..."]}
}
```

- `codes`: one string per tile row, two hex digits per tile. These are the
  original game's collision types (`core/include/requiem/collision.h`).
- `fg`: optional foreground tile pictures, four hex digits per tile. Each is an
  index into the stage's `tiles` (0 = none). Same size as the room.
- `bg`: optional background layer of its own size, with its scroll mode and
  layer flags as in the original.

### Fields for both kinds

| Field | Meaning |
| --- | --- |
| `id` | Required. Letters, digits, `_`, `-`. |
| `stage` | Rooms join only with rooms of the same stage. Default: the id up to its first `_`. |
| `name` | Shown in the debug overlay. |
| `map` | Top-left map square `[x, y]`. One square is 256×256 px (16×16 tiles). Optional. |
| `hide_on_map` | `true`: joined by its `map` square, but never marked on the map (the way through the trees at the start). |
| `lightning` | `true` for the outdoor sky with lightning flashes. |
| `colour_program` | The number of the stage's colour program (`stages.<stage>.colours`) that runs while the player is in the room. |
| `exit_right` | Room id entered past the right edge when no room lies there on the map. |
| `backdrop` | What a room without tile pictures shows behind its tiles: `sky` (the default night sky), `wall` (a plain wall) or `arches` (two rows of arches scrolling slower than the room). Stand-ins for scenery. |
| `layer_z` | Draw priorities of the foreground and background layers. |
| `enemies` | `{"kind", "x", "y"}`: the name of an enemy definition; feet position in px. |
| `objects` | The original's objects by decomp entity name: `{"name", "x", "y", "params", "slot", "mode"}`. `slot` and `mode` are optional. Unknown names are kept and ignored. |
| `swaps` | Tiles an object can swap in: `{"name", "x", "y", "code", "picture"}`. |

### Joining rooms

When the player leaves a room's edge, the game looks for a room of the same
stage that covers the spot just beyond it on the map. So a new room joins an
old one when:

1. It has the same `stage`.
2. Its `map` square lies just past an opening in the old room's edge.
3. Its own edge is open at the same height.

The example pack `content/packs/example-annex` adds a room at map square
`[22, 37]`, east of the Castle Entrance's `no3_29`. That room's doorway is tile
rows 22–25, which are rows 6–9 of the square below the room's top square. So
`annex_hall` is open on its left in rows 6–9, with its floor at row 10.

## Enemies

`enemy_defs` names a JSON object of enemy definitions, by name:

```json
{
  "zombie": {"behavior": "zombie", "hp": 1, "attack": 14, "defense": 0, "hitbox": [10, 16], "level": 1, "exp": 5},
  "tough_zombie": {"behavior": "zombie", "hp": 40, "attack": 20}
}
```

- **`behavior`** is how the enemy acts, one the engine has: `dummy`,
  `walker`, `zombie`, `bat`, `warg`, `bone_scimitar`, `merman`, `merman2`,
  `skeleton`, `blood_skeleton`, `bloody_zombie`, `axe_knight`, `spittlebone`,
  `owl`, `owl_knight`, and the giant brothers `gurkha`, `hammer` and `blade`
  (their bodies are built from the disc's rig tables; `shot` is the weapon,
  Blade's `big_shot` his kick), and `sluice_wraith` (the Northern Channel's:
  it floats through walls and throws a chain hook, whose damage, element and
  size are its `shot`), `gargoyle_spout` (its jet is its `shot`; a room's
  enemy may give `"params"`: 0 down, 1 left, 2 right, plus 4 times a delay
  in frames), `silt_leech`, and `waterfall` (scenery: no hitbox; its spawn is its
  top-left corner and its `params` its width in tiles, plus 256 times its
  height, plus 65536 to draw it in front of everything rather than behind
  the room's tiles; pictures: frames 1-8 a 16 x 32 run of water, 9-12 a
  32 x 16 splash, 13 the lip).
- **`table_id`** is its entry in the original's enemy table (the importer
  writes it): striking it counts it in the librarian's enemy list.
- **`hp`** is its hit points (0 means it can't be defeated). **`attack`**
  is the damage it deals on contact, before Alucard's defence; **`element`**
  its attack's element bits.
- **`bite_attack`** is the damage of the warg's lunge (and of any enemy's
  second box, such as a weapon), **`bite_element`** that box's element. **`shot`**
  (`{"attack", "element", "hitbox"}`) is the merman's fireball or blast.
- The twin bosses (`twin_ground`, `twin_flyer`; see the README's twin boss
  fight): the ground fighter's **`bite_attack`** is its weapon and its
  **`shot`** the shot it fires from it; the flyer's **`shot`** is its small
  shot and **`big_shot`** (`{"attack", "element", "hitbox"}`) the big one it
  fires when enraged.
- `diplocephalus`: **`shot`** is its head's fireball, **`big_shot`** its
  feet and **`part`** (`{"attack", "element", "hitbox"}`) its tail.
- `plate_lord`: **`shot`** is its ball (its full attack, reached as it
  whirls and when it slams down).
- `skeleton_ape`: **`shot`** is its barrel, with an optional **`hp`** (the
  hits it takes to burst; at least 1), and **`part`** its punch.
- `sword_lord`: **`part`** is its sword.
- `bone_archer`, `bone_musket`, `axe_knight_blue`: **`shot`** is the arrow,
  the musket's shot and the axe (thrown or held).
- `doppelganger` (the definition `doppelganger10`, made by the room's
  `dop_arena` object; see `core/include/requiem/doppelganger.h`): he moves
  as Alucard does, so `hitbox` is unused (his box is Alucard's for the
  pose). **`part`** is his first blade, **`big_shot`** his second,
  **`shot`** his thrown knife and **`bite_attack`** his wing smash.
- **`defense`**, **`weak`**, **`strong`**, **`immune`** and **`absorb`**
  (element bits) shape the damage it takes (the original's DealDamage).
- **`level`** and **`exp`**: the experience it gives (less for an enemy
  below Alucard's level, more above it).
- **`rare_item`**, **`uncommon_item`**, **`rare_rate`**, **`uncommon_rate`**:
  its drops (ids under 0x80 are prizes, from 0x80 equipment; rates out of
  256, raised by luck). **`flags`**: the original's entity flags (which drop
  chance applies, whether it counts as a kill, blood, off-screen removal).
- **`hitbox`** is `[half-width, half-height]`; **`hitbox_state`** 1 touches
  the player, 2 takes hits.

A later pack's definition of the same name changes only the fields it gives.
The test enemies (`dummy`, `walker`) are built in. So is a stand-in
`zombie`, used if no pack defines one. Rooms name definitions in their
`enemies` list, and the `zombie_spawner` object spawns `zombie`.
The importer writes the original stats from your disc into the disc pack's
`enemies.json`.

## Tools

- `requiem_disc import CUE DIR`: the game's importer from the command line;
  writes a disc cache (`DIR/packs/disc` and `DIR/manifest.json`) as the
  app's first-run screen does.
- `requiem_headless --packs DIR --room ID`: loads and runs packs without a
  window. Add `--check-determinism` to run the same inputs twice and compare.

## Not in format 1 yet

- **New behaviours, items and mechanics.** An enemy definition must use a
  behaviour the engine has, and an object must have a `name` the engine
  knows.
- **Patching part of a room.** A pack replaces whole rooms.
