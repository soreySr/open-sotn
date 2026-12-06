# The importer

The game imports the player's own disc on first launch (CLAUDE.md,
"Decisions"). The C++ importer lives in `core/src/import*.cpp`,
`disc_image.cpp` and `stage_file.cpp`; where things are on the disc, and
per-stage choices, are in `content/importer/*.json`. Each part was checked
byte for byte against the Python converters it replaced, which were then
retired (Dec 5 2026; git history keeps them). From here on
`tools/regression.sh` with `docs/BASELINE.md`, `tools/standin_sweep.sh` and
the core tests guard the importer's output. A developer cache:
`requiem_disc import CUE ~/Documents/Requiem-assets/disc-cache`.

## Families

| Family | Status |
| --- | --- |
| Disc reading, identification, manifest | done |
| Game tables (`tables.json`) | done |
| Rooms, tile pictures, lightning and hallway variants, scenery pages, music, stage exits | done (no3, np3, nz0) |
| np3's placed objects (147): its object types named (`object_types.json`, by the stage's own entity table), its mechanisms' tile tables (no3's, 0x138 bytes lower in NP3.BIN), its animation sets (`np3_ovl2`-`12`; a set's graphics bank is its room's objGfxId - 1) and its object pictures | done |
| Sprites and palettes: colour tables, animation sets, pictures cut from texture pages, shared sets (`sprites/`) | done |
| Sprites and palettes: object pictures in colour (`objects/`: shared sets 3, 6, 12; stage set 1 and its variants) | done |
| Alucard: animations, frames, pictures, bat and wolf (`player/alucard.anim`, `alucard.sprites`) | done |
| Hand equipment and weapon attack data (`player/weapons.txt`) | done |
| Weapon pictures and palettes (`sprites/weapon*.isprites`, `weapons.palettes`, `weapon_sprites.txt`) | done |
| Items, relics, menu text, level tables, item icons, menu font and portrait (`import_items.cpp`, `content/importer/items.json`) | done |
| HUD pictures, layout, sub-weapon icons, MP gauge, announcement text, mist cloud (`import_hud.cpp`, `content/importer/hud.json`) | done |
| Title screen and file menus (`import_menus.cpp`, `content/importer/menu.json`); castle map (`map.json`) | done |
| Save coffin, red door, sub-weapons and spells (`import_extras.cpp`, `content/importer/extras.json`) | done |
| Enemy stats (`import_enemies.cpp`, `enemies.json`); stage data tables (`import_stage_data.cpp`, `stage_data.json`) | done |
| Cutscenes: scripts, event lists, portraits, speakers, spoken line lengths, actor animations (`import_cutscene.cpp`, `cutscene.json`; no BIOS) | done |
| pack.json names everything imported (sprite sets, objects, items, menu, map, save coffin, enemies, stage data); the game's import alone plays identically to the Python pack (gameplay hashes and frames, every room with the sweep, idle and tour scripts) | done |
| Sound effects: every sound bank (WAV + bank.txt), sfx.txt, scripts.txt (`import_sounds.cpp`, `sounds.json`) | done |
| Music and spoken lines: 562 songs kept compressed (`music/xa_NNN.rqxa`, ~376 MB instead of ~1.4 GB of WAV) and decoded when a song starts; music.txt (`import_music.cpp`, `music.json`, `xa_audio.cpp`). Every song decoded to the same samples as the retired converter's WAV | done |
| Python converters retired: the importer is the only way assets are extracted; the developer cache, regression scenarios and docs use it | done |
| The giant brothers (Gurkha, Hammer, Blade): each one's floor sensors, body layout, pose lists, poses and pose sequences as one block of NP3.BIN (`enemy.gurkha_rig`, `enemy.hammer_rig`, `enemy.blade_rig`); their stats, weapons and Blade's kick from the enemy table (`enemies.json`, `big_shot` read like `shot`) | done |
| Import screen and first-run flow in the app (`import_screen.h`, `platform/sdl3/main.cpp`): with no imported disc the app asks for the .cue (file dialog or drop on the window), shows progress, explains failures, and imports into `disc-cache.new` before swapping it in; options → "import disc" opens it again; Tab plays on stand-ins; `--import`, `--import-from CUE` | done |

## Decisions

- **Music stays compressed.** The importer copies each song's streamed audio
  sectors out of the disc as they are (`.rqxa`, about 376 MB) rather than
  decoding to WAV (about 1.4 GB); the engine decodes a song when it starts.
  Mods may still ship WAVs.

- **No BIOS needed.** The US dialogue's letters live in the PlayStation BIOS,
  not on the game disc. The importer doesn't ask for it: cutscenes draw
  their letters with the menu font from the disc, as they always have here
  (the engine falls back to it when there is no `dialogue_font`), so a
  player needs nothing but their disc. (The engine still draws a
  `dialogue_font` if a mod supplies one.)

## Open items (must not be dropped)

- **np3's enemies.** np3's 147 placed objects are imported and every enemy
  among them has its behaviour: Slogra and Gaibon's first meeting
  (`twin_boss.h`), the Owl Knight and his owl (`enemy.cpp`), and Gurkha and
  Blade in room 5 (`giant_brothers.h`; Hammer's behaviour is there too, and
  his data is in NP3.BIN, but np3 places no Hammer: he appears in Olrox's
  Quarters, no2). The Owl Knight melts away as the original does; the
  picture melted is his kneeling frame as Requiem draws it, where the
  original cuts a 40 x 48 window straight from its texture page (TODO(verify)
  in `enemy.cpp`: that the two line up).
- **To verify against the original (giant brothers):** at the foot of room
  5's stairs Blade, finding the slope ahead a wall, steps back, and his back
  foot falls 2 px short of the floor below the last stair, so he keeps
  stepping back until struck. That is what the original's rules give here;
  check it in the original game.
- **More stages.** The stage reader handles all 46 stages and boss areas;
  each stage added needs its entry in `content/importer/rooms.json`.
