# Assets: IDs, layers and where they come from

Requiem's engine contains no game assets. Everything it draws or plays comes
from **content packs** (`docs/CONTENT_PACKS.md`), looked up by a stable
**asset ID**. Several sources can provide the same ID. The one in the highest
layer wins, so the real art from the player's disc replaces a stand-in, and a
mod replaces either one.

The IDs below are the interface that the importer and mods build against.
Treat them like a public API: renaming or removing one breaks packs, so it
needs a new pack `format` number and a note in `CONTENT_PACKS.md`.

## Layers

| Order | Layer | Folder | Holds |
| --- | --- | --- | --- |
| 1 | Stand-ins | built into the engine (`content/standin/` reserved for stand-in data) | Simple shapes and silence for every ID, so the engine runs with nothing else |
| 2 | Disc cache | `<disc cache>/packs/` | What the importer decodes from the player's own disc |
| 3 | Examples | `content/packs/` (in the repo) | Example packs of original content. Loads only when layer 1 or 2 is there |
| 4 | Mods | `<user folder>/mods/` | Players' and creators' own packs |

The **user folder** is the app's per-user folder (on macOS
`~/Library/Application Support/Requiem/Requiem/`). It also holds `saves/`.

The **disc cache** is chosen in this order:

1. `--disc-cache DIR`
2. the `REQUIEM_DISC_CACHE` environment variable
3. `<user folder>/disc-cache`, written by the importer (used once its
   `manifest.json` says this importer version finished it). With none, the
   app shows its import screen before the title screen; a cache from an
   older importer is imported again at once from the `.cue` its manifest's
   `source` names, if that file is still there.

A disc cache folder holds `packs/` (and, from the importer, a `manifest.json`
saying which disc and importer version made it).

## IDs

An asset ID is a pack key, and for keys that name a folder, a file name inside
it. IDs are lowercase letters, digits, `_` and `-`.

### Whole-game assets (top-level keys in `pack.json`)

| ID | What | Format |
| --- | --- | --- |
| `player_anims` | Alucard's animations. `<name>.sprites` beside it holds the pictures, and `weapons.txt` the hand equipment and swings | `.anim`, RQOB, text |
| `sprite_sets/<set>` | Indexed animation sets and palettes, by set name (see below) | `.isprites` (RQIX), `.palettes` (RQPL) |
| `items` | Item names, stats, descriptions, the menu's words, the experience table | JSON |
| `enemy_defs` | Enemy definitions by name (behaviour, stats, drops) | JSON |
| `candle_sprites` | Shared breakable-object set, with `dra6` and `dra12` beside it | RQOB |
| `castle_map` | The map screen | RQMAP |
| `save_coffin` | The save rooms' coffin | text |
| `sounds/<bank>` and `sounds/sfx.txt` | Sound effects, by sound number | WAV and text |
| `sounds/echo.txt` | The echo's setting: the sound chip's 32 registers, from 0x1F801DC0 on | text |
| `sounds/sequences.txt` | Tunes kept as notes, by music number (0x202 the librarian's, 0x204 the confessional's bells) | SEQ and text |
| `music/<id>` | Songs and voice lines, by music number (`music.txt`) | WAV and text |
| `menu` | Title screen and file-menu pictures | RQMN |
| `tables` | The game's number tables, by table id (see below) | JSON |

Set names inside `sprite_sets`: `dra<N>` (shared sets), `<stage>_ovl<N>` (a
stage's own sets), `<stage>_water`, `items`, `menu`, `dialogue_font`,
`weapon<NN>` / `weapon<NN>_front`,
`fam_<bat|ghost|faerie|demon>` and `fam_<name>_page` (`fam_sword_page` only: the
sword is a solid), `familiars.palettes`, `<stage>_cutscene.bin`, `hud.txt`,
`sel_scene` (the endings' backdrop and water), `credits.txt` (their credits),
`end_ws.rqmv` and `tyk_ws.rqmv` (their films: `core/include/requiem/movie.h`),
`logo.rqmv` (the logo's, before the title),
`subweapons.txt`, `weapon_sprites.txt`.

### Per-stage assets (`stages.<stage>.<key>`)

`tiles`, `lit_tiles`, `hall_tiles`, `colours`, `moving_tiles`, `pages`,
`sprites` (a set prefix), `data`, `music`, `teleports`. Stage ids are the original's: `no3`, `np3`,
`nz0`, and so on.

### Game tables

Number tables the original stores as data: animation sequences, per-frame
hitboxes, scenery layouts, geometry, stat tables. Each is a `GameTable` in
the engine (`core/include/requiem/game_tables.h`), named
`<source file>.<table>`, for example `enemy.warg_boxes`.
`content/importer/game_tables.json` lists every id with where it is on the disc,
its number type and its length. The engine fills them from the packs'
`tables` files. Until then every entry is zero, and code that needs real
values checks `loaded()`. For example, without `status.exp_next` there are
no level-ups.

### Rooms

Rooms are IDs too: `<stage>_<nn>` for the original's rooms. Any other valid
id can be used for new rooms. A pack replaces a room by giving its id, or
takes it out with `remove`.

### Numbers that are IDs

Sound numbers (`core/include/requiem/sfx_ids.h`), music numbers, item ids and
enemy names are IDs as well. A pack fills them in; the engine refers to them.

## Stand-ins

Stand-ins are drawn by the engine itself from gameplay data, not loaded
from files. A thing with no pictures is drawn as a flat-coloured outline box
the size of its hitbox or body, at its position, using `draw_standin`
(`core/include/requiem/standin.h`): cyan for the player, red for enemies,
yellow for items and breakables, grey for platforms and mechanisms, green
for people, purple for effects. Text falls back to the built-in debug font,
and the HUD to plain bars and numbers. Missing sounds are silent. Pure
decoration (backgrounds, sky, distant scenery) is simply left out.

`content/standin/` is the first pack layer, kept for any stand-in *data* a
pack might need later. It is empty today.

**`--standins`** (desktop app and headless runner) loads every table, timing
and hitbox but no pictures, so everything draws as its stand-in. It is for
checking that the engine plays without art. `tools/standin_sweep.sh` runs
every room of a disc cache with and without pictures and requires identical
results: **pictures must never change gameplay**. When something does depend
on picture data, as the dialogue's timing depends on the font's letter widths,
that measurement has to be kept as data (`Game::glyph_bank_`).

## Rules

- **The engine never reads a disc path.** Only the importer knows disc file
  names, offsets and formats. The engine reads only the formats above.
- **Every ID has a stand-in.** A missing asset draws as a simple shape or
  plays silence, and is never an error.
- **Pictures never change gameplay.** `tools/standin_sweep.sh` checks it.
- **Stand-ins and imported assets share a format,** so they line up: same
  frame numbers, same anchors, same sizes. The real art drops into the
  stand-in's place.
- **Mods hold only their creators' own work.** A mod refers to the game's
  assets by ID and never includes them.
