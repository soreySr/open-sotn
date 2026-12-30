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
| Rooms, tile pictures, lightning and hallway variants, scenery pages, music, stage exits | done (no3, np3, nz0, no0, cen, no1, lib) |
| np3's placed objects (147): its object types named (`object_types.json`, by the stage's own entity table), its mechanisms' tile tables (no3's, 0x138 bytes lower in NP3.BIN), its animation sets (`np3_ovl2`-`12`; a set's graphics bank is its room's objGfxId - 1) and its object pictures | done |
| Sprites and palettes: colour tables, animation sets, pictures cut from texture pages, shared sets (`sprites/`) | done |
| Sprites and palettes: object pictures in colour (`objects/`: shared sets 3, 6, 12; stage set 1 and its variants) | done |
| Alucard: animations, frames, pictures, bat and wolf (`player/alucard.anim`, `alucard.sprites`) | done |
| Hand equipment and weapon attack data (`player/weapons.txt`) | done |
| Weapon pictures and palettes (`sprites/weapon*.isprites`, `weapons.palettes`, `weapon_sprites.txt`): the held pictures, `_b` a file's second list (explosions, flames), `_page` its whole sheet for pieces drawn as quads | done |
| How weapons are used: the special-move records (items 170-216) and each item's recipe, limits, moves and pairs (`euse` lines of `player/weapons.txt`); the thrown pieces' tables (`weapon.*` in `game_tables.json`); effect texture pages whole (`fxpages.isprites`) | done |
| Items, relics, menu text, level tables, item icons, menu font, portrait and the Relics page's lamps (`import_items.cpp`, `content/importer/items.json`) | done |
| HUD pictures, layout, sub-weapon icons, MP gauge, announcement text, mist cloud (`import_hud.cpp`, `content/importer/hud.json`) | done |
| The familiars: pictures, their pages, colours and menu portraits (`import_familiars.cpp`, `familiars.json`), their numbers (`fam.*` in `game_tables.json`) and the lengths of their spoken lines (`fam.lines`) | done |
| Alucard's pictures with each pixel's colour number beside its colour (`import_player.cpp`), so his palette can change; the cloaks' colours, the lights and outlines on him and the small words by him (`hero.*` in `game_tables.json`) | done |
| Title screen and file menus (`import_menus.cpp`, `content/importer/menu.json`); castle map (`map.json`) | done |
| Save coffin, red door, sub-weapons and spells (`import_extras.cpp`, `content/importer/extras.json`) | done |
| Enemy stats (`import_enemies.cpp`, `enemies.json`); stage data tables (`import_stage_data.cpp`, `stage_data.json`) | done |
| Cutscenes: scripts, event lists, portraits, speakers, spoken line lengths, actor animations (`import_cutscene.cpp`, `cutscene.json`; no BIOS) | done |
| The endings after Richter's death (`import_ending.cpp`, `ending.json`; the talk is `sel` in `cutscene.json`): the cliff's backdrop, water and foreground, Maria, their palettes and the credits' text (`credits.txt`). Its two films (`END_WS.STR`, `TYK_WS.STR`: `import_movies.cpp`, `movie.cpp`) and the maker's logo before the title (`LOGO15XA.STR`) are copied still compressed, their sound beside the songs. Written without a disc: see `docs/HANDOFF.md` | to check on the Mac |
| pack.json names everything imported (sprite sets, objects, items, menu, map, save coffin, enemies, stage data); the game's import alone plays identically to the Python pack (gameplay hashes and frames, every room with the sweep, idle and tour scripts) | done |
| Sound effects: every sound bank (WAV + bank.txt), sfx.txt, scripts.txt (`import_sounds.cpp`, `sounds.json`) | done |
| Tunes kept as notes: the librarian's and the confessional's bells, copied as they are (`audio/seq_202.seq`, `seq_204.seq`), with their bank, volume and echo in sequences.txt (`sounds.json`, "sequences"; `sequence.h`). Written without a disc: to check | to check |
| The echo: the sound chip's setting from the main program's library table (`audio/echo.txt`) and which instruments go through it (`echo` lines in each `bank.txt`) (`sounds.json`, "echo"; `reverb.h`). Written without a disc: see `docs/HANDOFF.md` | to check |
| Music and spoken lines: 562 songs kept compressed (`music/xa_NNN.rqxa`, ~376 MB instead of ~1.4 GB of WAV) and decoded when a song starts; music.txt (`import_music.cpp`, `music.json`, `xa_audio.cpp`). Every song decoded to the same samples as the retired converter's WAV | done |
| Python converters retired: the importer is the only way assets are extracted; the developer cache, regression scenarios and docs use it | done |
| no0, Marble Gallery: its 33 rooms, 301 placed objects (their types named in `object_types.json`), room items, breakables, door tiles, 14 animation sets with their banks (a set's bank is its rooms' objGfxId - 1) and its stage set 1 | done |
| Stage palettes: the list is found through the stage header's palette pointer (Marble Gallery's starts at 0x90, the Castle Entrance's at 0x8C); `palette_table` is only the fallback | done |
| The giant brothers (Gurkha, Hammer, Blade): each one's floor sensors, body layout, pose lists, poses and pose sequences as one block of NP3.BIN (`enemy.gurkha_rig`, `enemy.hammer_rig`, `enemy.blade_rig`); their stats, weapons and Blade's kick from the enemy table (`enemies.json`, `big_shot` read like `shot`) | done |
| Import screen and first-run flow in the app (`import_screen.h`, `platform/sdl3/main.cpp`): with no imported disc the app asks for the .cue (file dialog or drop on the window), shows progress, explains failures, and imports into `disc-cache.new` before swapping it in; a cache from an older importer version is imported again at start from the `.cue` the manifest's `source` names; Tab plays on stand-ins; `--import`, `--import-from CUE` | done |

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

- **Colour programs.** Scenery whose colours move by themselves does so
  through its stage's list of programs (the header's word 6, read by
  `import_stage_colours.cpp`; no end mark, so it is read until an entry
  isn't one). Each room names the one it runs (its fifth number, less one:
  `colour_program`; 0 only puts the stage's own colours in place), and some
  objects start others. The programs are kept as text
  (`art/<stage>.colours.txt`), and the tiles they touch as colour numbers
  (`art/<stage>.moving.tiles`), coloured again as they are drawn
  (`stage_colours.h`). Pictures the importer colours itself and the engine
  can't colour again stay still: the lightning's tiles, the hallway's and
  lamps' states, and the objects' coloured sets (`.sprites`).
  `tools/list_moving_colours.py CACHE` lists the rooms that use them.

## Open items (must not be dropped)

- **The warp rooms (wrp)** are imported: five rooms and five loading corridors,
  the glow's picture (`warp_disc`), the rocks (set 1, bank 1) and where the
  rooms lie on the map (`wrp.places`). Their ways are in `warp_room.h`.
- **Olrox's Quarters (no2), the Colosseum (are), Olrox's hall (bo0) and the
  arena (bo2).** Imported Dec 28 2026: rooms, sprite sets, prizes, breakables,
  red door tiles, the tiles their doors and gates put in, bo2's two talks, and
  names for every object type they place. What is built and what is left is in
  `docs/HANDOFF.md`.
- **The Abandoned Mine (chi), the Catacombs (cat), Cerberus's room (bo7) and
  Granfaloon's (bo1).** Imported Dec 27 2026. New in `rooms.json`:
  `tile_states`, a stage's tiles recoloured by its palette programs, written
  as `<stage>.hall.tiles`, and `tile_palettes`, the same with each group of
  tiles going by itself (top's lamps) (cat: 0-3 the lava's flicker, 4 the spike room
  dark, 5 lit). What is built and what is left is in `docs/HANDOFF.md`.
- **The Royal Chapel (dai), the Castle Keep (top), the Hippogryph's room
  (bo5) and Richter's (bo6).** Imported Dec 27 2026: rooms, sprite sets,
  prizes, breakables, red door tiles, and names for every object type they
  place (`object_types.json`). The chapel's tower exits work (rooms that
  overlap on the map end where an exit stands, `Game::inner_right`). Next:
  the chapel's sky and scenery, its enemies and mechanisms, the Hippogryph,
  the Keep. Maria's talk in the chapel is done (`chapel_meeting.h`, script
  `cutscene.json` "dai", her pictures overlay set 15 in palette 0x251). `stretched_sets` in
  `sprites.json` (since version 66) names sets whose pictures are only stretched over a
  shape, as the breath of the Bone Pillar and of the caverns' Fishhead: each frame is its
  first part's rectangle, whole, off the page given. Richter's fight is done (`richter.cpp`): its
  pictures are bo6's sets in `sprites.json`, its numbers the `ric.*` game
  tables. `sheet_sets` there names sets kept as a list of pointers to
  records that cut their frames from a sheet (bo6 and top's Richter).
  The Keep's clock tower, moon and clouds are done (`render_keep_sky.cpp`,
  `top.*` game tables, rects `keep_tower`, `keep_moon`, `keep_clouds`).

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
- **Marble Gallery (no0).** Step 1 is done: its rooms, objects, pictures and
  stage data import, and it is joined to the Alchemy Laboratory, np3 and the
  stages beyond. Its axe knights and skeletons already fight. Next:
  - Step 2, mechanisms. Done: the clock pendulums and tick, the switch and
    gates to the Underground Caverns (castle flag NO4_OPEN, saved), and the
    camera locks (the camera now keeps to an area a lock sets; only no0's
    lock table is read so far, `camera_lock.no0_*`), and the background
    blocks (`marble_bg_block`, type 17: Marble Gallery's own block styles,
    not no3's, from the `no0.bg_block_*` tables; no0 set 1 is cut with
    graphics bank 1; block type 0 uses DRA set 6, not imported, and no room
    places it), and the clock room (`clock_room_controller`: the head, its
    hands on the play time, the birdcage doors, the bell, the two statues
    and their gears, and the stone floor the gold and silver rings open,
    castle flag CEN_OPEN, saved; places from `no0.clock_places`, tiles from
    room 9's `statue_*` and `cen_floor_*` swaps), and the lift down to the
    Center (`elevator`, `elevator_part`; see the Center below). The clock room's shadows, glow, returning music and the right
    statue's stopwatch rule were checked against the original's code
    2026-12-28. Room 8's view outside (`sky_strip`,
    `bg_drifter`, `marble_sky.h`) is done: the strip's picture is cut from
    the texture page (`<stage>_sky_strip`, bank 3), the drifter's points
    are `no0.sky_drift_x/y`. TODO(verify) against the original: the pillars
    sliding behind the room's own, and where the drifter shows.
  - Step 3, enemies, simplest first. Done: Slinger (`update_slinger`: its
    rib flies flat; it hops only a wall at a ledge; seven pieces) and
    Skelerang (`update_skelerang`, with its two boomerangs sharing its tag;
    the spot they fly to is kept in its aux_x/aux_y), the ghosts
    (`update_ghost`, made by the room's `ghost_spawner` objects,
    `Game::update_ghost_spawners`, inside `no0.ghost_area` when the
    spawner's params are set), Flea Man (`update_flea_man`), the Ouija
    Table (`update_ouija_table`, with its vase, beaker and chair sharing its
    tag), the Marionette (`update_marionette`) and the Stone Rose (twelve
    `stone_rose` parts sharing a tag, root first; its seeds come from the
    `shot` and `big_shot` entries) and Ctulhu (`update_ctulhu`; its fireball
    is the `shot` entry and its ice wave the `big_shot` one; it turns at the
    camera's limits, `bound_left`/`bound_right`, and gloats while
    `player_dead`) and Diplocephalus (`make_diplocephalus`: the body, four
    feet, four legs and seven tail pieces sharing a tag; the head's
    fireball is the `shot` entry, the feet the `big_shot` one and the tail
    the new `part` one; its back is a one-way ledge that carries Alucard,
    added in `Game` after the mechanisms' solids) and the Plate Lord
    (`make_plate_lord`: the body, two feet, its arm, four armour pieces,
    the chain and the ball sharing a tag; the ball is the `shot` entry;
    its stride and floor offsets are the `enemy.plate_lord_legs` and
    `enemy.plate_lord_floor` tables). `play_frames` plays the 16-bit
    animations the original runs through UpdateAnim. Each gets its
    `enemies.json` entry with its behaviour. TODO(verify) against the original: the skeleton's thrown
    bone starts 8 px in front of it, the original's 8 px behind (the
    slinger follows the original); a skelerang beaten in front of Alucard
    and its eight pieces; the limit of four ghosts at once; Flea Man
    hops back whenever it was hit, where the original chooses by the kind
    of hit; the marionette's pieces (twelve, spread over the body and all
    falling the short way, where the original breaks off each part of its
    last picture and lets the big ones bounce) and its palette while it
    falls apart (the US game reads it from past the end of a table); the
    stone rose's white flash at its root, its bounced seed's blinking, its
    C-library rand() rolls (ours are the game's Random()), and the one
    explosion sound standing for its twelve parts; Ctulhu's fireball glow,
    the ice its wave trails and its shimmer, its burn (its last picture is
    cut off and shaded along the rising line, where the original breaks it
    into strips of polygons), and `player_dead` taken from hp <= 0;
    Diplocephalus's ride (Alucard can be knocked off its back by its own
    touch boxes), the camera
    shake its stomps and bursts use (ours is the long one), and its feet
    left hanging mid-step when it dies (as the original's code reads);
    the Plate Lord's legs, forearm and chain links (textured quads in the
    original, drawn here as lines and boxes), the order its arm's three
    rotations are applied in (the PSX's rotation matrix order is assumed),
    which part a hit lands on (ours: only the body and the ball's touch),
    and the ball touching Alucard as it lies where the room puts it.
  - Its stage-name popup is cut like nz0's (`rects`, from graphics bank 7)
    and shown once (castle flag NO0_STAGE_FLAG, saved).
- **The Center (cen)** is imported: its 3 rooms (room 0 the elevator shaft
  under Marble Gallery's room 21, room 1 Maria's chamber, room 2 an empty
  room), tiles, music and map squares, and its red door tiles.
  - The lift runs between Marble Gallery's room 21 and room 0
    (`castle_mechanisms.h`, kinds Lift and LiftPiece): down pressed in
    room 21's cage (up in room 0's) shuts it and carries Alucard out of
    the room at half a pixel a frame, his buttons held; in the next room a
    cage is around him and carries him to its stop, then opens. Doors from
    `no0.lift_shuts` / `no0.lift_opens`; pictures from overlay set 11
    (cen's from bank 2, the same pictures) and the rope from texture page
    0x12 (`lift_rope` rects), drawn behind Alucard. The cage's roof, 24 px
    over its middle, is solid from above and below. Left out: the Center's
    unplaced moving car (type 28).
  - Maria's chamber (room 1; `core/src/center_chamber.cpp`, kinds
    Chamber*): the platform that carries Alucard up into it, the dark that
    clears, Maria, her talk (the stage's own script, `cutscene.json` "cen")
    and the Holy Glasses, once (MET_MARIA_IN_CEN, saved on the "center"
    line). Pictures from overlay sets 1 (Maria, palette 0x210) and 2, and
    the platform's pole from page 15 (`chamber_pole`); the hole in the
    chamber's floor is the tile set `cen_shaft_open`.
  - The first meeting with Maria (`mar`; `core/include/requiem/clock_meeting.h`):
    a copy of Marble Gallery's clock room (no0 9) kept on the disc as a boss
    area, BOSS/MAR. Marble Gallery's boss teleport (square 32, 26) leads to
    it until time-attack event 26 is recorded, when the script ends; its own
    two teleports lead back out. Its script is `cutscene.json` "mar" (15
    actor animations), Maria is overlay set 2 (bank 1, palette 0x210), and
    the clock is the same `clock_room_controller`, which here takes the left
    statue from the clock alone and doesn't answer the rings. TODO(verify):
    against a recording, the scene's timing.
- **The Long Library (lib)** is imported: its 15 rooms, tiles, music,
  map squares and red door tiles, and overlay sets 1-3, 5-14
  (`sprites.json`). Its set-up table starts with its breakables' entry
  (set 0), not set 3's, so `stage_data.json` names where it starts and
  how long it is (`einit_tables`). Its room items come from
  `prize_tables`. Its breakable table has ten types and its own palette
  column, so `breakable_layouts` says where each column starts; what its
  code adds to some types (the hanging lamps' glowing shades, the bust's
  rubble, the urn, jug and bust's prizes) is in `breakable_extras` and
  goes into each type's record (`lamp`, `remains`, `drop`). Since version 55
  every stage's sounds, falling pieces and names are there too.
  - Enemies with behaviours: Flea Man, Flea Armor, Dhuron, Spellbook,
    Magic Tome, Thornweed, Corpseweed and Ectoplasm (`enemy.cpp`, their
    tables in `game_tables.json`): every enemy its rooms place.
  - The Lesser Demon's fight (`lesser_demon.cpp`, `render_lesser_demon.cpp`,
    `demon.*` and `mudman.*` tables): the arena's controller and walls
    (`lib_wall_*` tile swaps in `rooms.json`), the demon, his spit, blast
    and summons, and the Mudman. The poison column, punch flash, mound and
    glow are rects cut from pages 0x13, 0x14 and 0x1A.
  - The Master Librarian (`librarian.cpp`, `render_librarian.cpp`,
    `librarian.*` tables, set 11 from his room's bank 8): the talk is the
    stage's cutscene script (`cutscene.json`, stage `lib`: a script with
    jump tables, so it is walked to `script_end`, and the variables its
    switches read in `vars`; RQCS 3), the guide that walks Alucard to the
    desk, return visits, his chair's prizes (life vessel, Axe Lord Armor,
    Ring of Arcana, Dracula Tunic; castle flags `met_librarian` and
    `librarian_drops`), and the shop's first menu (its lists and labels
    from LIB.BIN). The shop's screens (`librarian_shop.cpp`,
    `librarian_lists.cpp`): Buy item and Sell gem (the stock, `librarian.shop_*`
    and `librarian.gems` tables), Tactics (bosses met and bought), the Enemy
    list with each enemy's page (`enemy_book.json` and `enemy_pictures.bin`
    from the enemy table and MONSTER.BIN; an enemy counts once struck,
    `enemy.book_lookup`), and the Sound test. The menu leaves Tactics out
    (owner's decision, Dec 28 2026: cut for now): its recorded fights have
    no demo player. Its screen, tables and saved bits stay, so old saves
    load and it can come back; bosses met are only counted when beaten.
    The shop's three spoken lines: their rows of the soundtrack's table
    (`librarian.lines`, from DRA.BIN).
    TODO(verify): the page's picture and notes places.
  - Objects: breakables and candle tables (`lib.candle_table*`), and the
    backdrops (`render_library_bg.cpp`): distant shelves, bookcases,
    furniture and the columns' shadows, cut from texture page 0xF
    (`shelves`, `bookcase`, `furniture` rects) and set back by
    `lib.backdrop_depths`.
  - The background blocks take their picture set, depth, palette, blend and
    animation from `lib.bg_blocks` and `lib.bg_block_anims`, as the Outer
    Wall's do (since version 64; the right pictures since 65).
    TODO(verify): the pictures since 65, with a disc.
  - The stage-name banner uses the `stage_name` rects (from the graphics bank
    of the room its object, type 9, stands in) and castle flag
    `UpperFlag::LibraryName`, saved.
- **The Clock Tower (nz1)** is imported: its 15 rooms (room 0 Karasuman's
  room, room 10 the bridge, room 11 the way in from Marble Gallery), tiles,
  music, map squares and red door tiles, overlay sets 1-12
  (`sprites.json`), its prizes and set-up table (which, like the Long
  Library's, starts with its breakables' entry). Its breakable table has ten
  types and adds a column of hitbox offsets (`hitbox_y`). Its water table
  is found by address (`water_tables`).
  - Machinery (`clock_tower.cpp`, castle_mechanisms.h kinds Ct*): the
    conveyor, large, small and upright gears, the wall gears and the secret
    door they open (`ct_door_*` tile swaps), the bone pendulums, the cracked
    walls (`ct_lower_wall_*`, `ct_upper_wall_*`, `ct_small_wall_*`; castle
    flags NZ1_LOWER/UPPER_WALL_OPEN and the small walls' bits, saved), the
    falling bridge (`ct_bridge_*`), the wall of gears behind (`bg_gears`
    rects from page 0xF) and the blue over the pools. Its Medusa Head
    spawners read its own table (`nz1.medusa_spawners`).
  - The background blocks (`nz1.bg_blocks`, `nz1.bg_block_anims`, pictures
    from set 2; since version 64). TODO(verify): not seen with a disc yet.
  - The sky (Mechanism kind CtClouds, rooms 0, 4, 10-12): columns of
    cloud strips drifting and swaying, textured from the `clouds` rect
    (page 0x15, room 10's bank 3, palette 3), drawn under the background
    layer, with the moon (set 1 frame 2) added faintly over it.
  - The Spike Breaker (body item 0x0E): worn, spikes no longer hurt, and in
    room 7 each spike tile in Alucard's column breaks into the
    `spikes_broken` tile (0x58B), throwing two pieces (EnemyKind
    SpikePiece: set 1 frame 14) off the way it pointed, with dust
    (SpikeDust, DRA set 8 in palette 0x161) and a burst.
  - Enemies (`enemy.cpp`, Clock Tower section): Phantom Skull, Flail Guard
    (and its chained flail), Harpy (kick, daggers, flames, feathers), Skull
    Lord (outline, eye, shards) and Cloaked Knight (cloak, aura, sword).
    Their tables are `nz1.*` entries in game_tables.json.
    The Skull Lord's pupil is the `skull_eye` rect (page 0x13), cut with the
    graphics bank of the room he stands in (since version 67).
  - Karasuman (`karasuman.cpp`): the boss door trigger in room 0 starts the
    fight (KarasumanFight: doors slide in and fill the `ct_boss_door_N`
    tiles, boss music 0x31D), his flights, feather fans, homing orbs and
    ravens, his flinch and fall; once he has burned away the doors open
    (`_open` swaps), the Life Max Up drops and castle flag NZ1_KARASUMAN
    (saved) keeps him gone. The stage-name banner uses the `stage_name`
    rects (bank 5) and castle flag nz1_name.
  - The exits inside rooms 3 and 9 (`room_exit`, `Game::inner_exit`):
    their first screen shares a map square with the room beside (1 and 6),
    and stepping left by the exit leaves for that room. A cracked wall still
    whole on the far side holds Alucard at the edge (`Game::walled_off`).
    TODO(verify): what the original does with him behind such a wall.
  - Room 9's two camera locks (`camera_lock.nz1_*`), and the line the two
    furthest-falling bridge sections are cut off at
    (EntityBridgeBackgroundPiece). (The Sword Lord, Flea Armor and Medusa
    Heads it places use the behaviours other stages share.)
- **The Underground Caverns (no4)** are imported: their 38 rooms, tiles,
  music, map squares and red door tiles, overlay sets 1-4 and 6-11
  (`sprites.json`: 2 Spear Guard, 3 Toad and Frog, 4 Fishhead, 6 Bat,
  7 Frozen Shade, 8 Bone Archer, 9 Killer Fish, 10 Skeleton Ape, 11 the
  breakables), its 37 prizes, its set-up table, its breakables (laid out
  like the Clock Tower's) and its 34 water areas (`water_tables`; two
  rows are blank, so the table's length is given).
  - Alucard in the water (`water_effects.cpp`, the `water.*` game tables,
    every stage): a room's object gives its first area and how many
    (params: count << 8 | first). Splashes going in and out, spray on
    slopes and falls, ripples as he wades, and the current's pull.
  The stage-name banner (castle flag no4_name, saved) and the bats work;
  the Spear Guard, Bone Archer and Skeleton Ape use the behaviours other
  stages share.
  - Its own enemies work (`caverns_enemies.cpp`, `frozen_shade.cpp`, their
    animations and numbers the `no4.*` game tables): the Toad and its
    tongue, the Frog, the Killer Fish, the Fishhead posts (two heads each,
    standable, spitting fireballs or breathing fire up close), and the
    Frozen Shade with its ice crystal and wind, its icicles and its melting
    death. The shade's crystal, flakes and icicles are worked out as shaded
    3-D shapes from the game's own corner and face tables, as the original
    draws them.
  - The Ferryman (`ferry.cpp`, the `no4.ferry_*` game tables): his talk
    on first meeting (`cutscene.json`, the stage's compact box: 8 px
    menu letters in a shaded window), his boat rowing, going over the
    falls and calling the boat lifts (their chains, gears and hangers as
    textured quads from the `ferry` sprite rects), the lifts carrying it
    across, and in room 23 with the Merman Statue the long row past the
    iron gate, which rises (the `ferry_gate_open` tile swap). Saved: met
    him (both places) and the gate.
  - The water scenery (`cavern_scenery.cpp`, `render_caverns.cpp`, the
    `cavern.*` game tables, rects `cavern`): the pools' tint and surface,
    the falls near, far and in front, the great shaft's fall with its mist,
    spray, bubbles and roar, the light and columns behind the cave's gaps,
    and the passage hidden in the dark at its foot. Objects 0x1C-0x2C and
    0x50. The mixer can now change a loop's volume (`Mixer::LOOP_LEVEL`).
  - Its other moving parts (`cavern_works.cpp`, `no4.*` game tables, the
    `cv_*` tile swaps): the box that stops the leak and floods the alcove
    (its four guards are the Spear Guard's trapped kind), the ice
    platforms, the falling water's drag (0x39), room 25's thin ice (0x53,
    0x54), the crystal floor, the cracked wall, and the wooden bridge: the
    block in room 17 (0x5D), the floor there (0x60), the ape (0x5E) and
    bridge (0x5B, 0x5C) in room 15. 0x11 is a rock before the background,
    0x5F the item left once the Succubus is beaten (below).
    Saved: the leak, floor, wall and bridge.
  - Scylla's rooms, bo3 (`scylla.cpp`, `render_scylla.cpp`, `scylla.*` game
    tables, overlay sets 1-3 and 11, rects `cavern`, `water_blade` and
    `wyrm_body`): room 1 the Scylla Wyrm, a root, 11 joints and a head with
    its body a strip of pictures drawn between them; room 2 the passage
    that fills with water once Alucard is in it (`ScyllaFight`); room 0
    Scylla, whose health is hit through the wolf's head, with three Wyrms
    of her own; room 3 the prize. The gates are the `sy_gate_*` tile swaps.
    Saved: both beaten.
  - The Succubus's nightmare, dre (`succubus.cpp` the fight, `dream_scene.cpp`
    the walks and fades of its two talks, `render_dream.cpp` the clouds and
    houses; `suc.*` and `dream.*` game tables, overlay set 1, rects
    `backdrop` and `stage_name`, both scripts in `cutscene.json`). The way in
    is the coffin of no4's save room 37 (`SaveCoffin::start_nightmare`: it
    fills HP and MP but saves nothing); beaten, he wakes in the same room,
    the coffin is gone and the Gold Ring lies there. Her petals curse him
    (`Status::curse`: every weapon fumbles; not saved) and freshly cursed she
    may catch and bite him (`PlayerState::Grabbed`). Saved: the stage's name
    shown and the last talk had (the save's own `dream` line), her defeat as
    time-attack event 9. Room 1 of the stage is empty and isn't reached.
    TODO(verify): how she feels with the equipment a player has by then; the
    sword without disc tables doesn't fumble.
  - A stage's overlay set 1 is read over graphics bank 1 (`"1": [1, ..]` in
    `sprites.json`) for no4 and bo3.
- **The Outer Wall (no1)** is imported: its 19 rooms (room 13 the tall
  tower, room 4 the Armor Lord's room), tiles, music, map squares and its
  red door tiles, and overlay sets 1, 3-15 (`sprites.json`, bank 2 for
  most, the tower's; set 11 the Armor Lord from bank 3). Since version 55 also
  its breakables (table and set 24) and its 7 room items (`prize_tables`),
  which had been left out: none of them lay in its rooms.
  - Medusa Heads fly (kind MedusaHead, `Game::update_medusa_spawners`):
    each spawner's row of `no1.medusa_spawners` gives its camera range,
    delay, how many heads at once and the yellow chance; heads come in at
    Alucard's height just off the picture's edge. The yellow head's touch
    turns him to stone (PlayerState::Stone, PlayerStepStoned): thrown up
    and back, he lands as a statue drawn in the stone palettes (0x19E,
    0x19F, swapped colour by colour from his own 0x100), and taps of a
    direction (8 less his CON's share; a hit counts too and takes an eighth
    of his most HP) rock him free. The stone's dust, cracks and pieces: effect
    blueprints 13, 16, 29-31 and 39 (`hero_effects.h`); left out: 47, a word
    that pops up by him. At 0 HP he crumbles (`player_death.cpp`). TODO(verify): the colour
    while he turns, and the shake's length.
  - The Spear Guard (kinds SpearGuard, SpearGuardBlock, ThrownSpear;
    `spear_guard.*` tables from NO1.BIN): paces, keeps its distance once
    Alucard is level with it, jabs, lunges, plants its feet and pokes high
    or low up close, spins its spear against a thrown sub-weapon, and
    (params 1) throws its spear. The spear is its own hitbox, placed by
    the guard's frame, that clangs when struck while it spins or lunges.
    Beaten, it fades with sixteen small explosions. TODO(verify): the
    original also spins against spells (PLAYER_STATUS_SPELLCAST); ours only
    reacts to sub-weapon throws.
  - The Bone Archer (kinds BoneArcher, BoneArcherArrow, BoneArcherPiece;
    `bone_archer.*` tables from NO1.BIN): waits until Alucard is within
    128 px, then shoots every 64 frames in turn crouching, kneeling and
    standing; backs off when he is within 96 px and closes in past 128,
    hopping up ledges, and shoots twice at the edge of its floor. Its
    arrows stick in Alucard for 32 frames and snap in two when struck.
    Beaten, it bursts into eight bones.
  - The Bone Musket (kinds BoneMusket, MusketShot; `bone_musket.*`
    tables from NO1.BIN): the placed one calls up two more behind it, and
    the three take turns: fire twice, fall back 40 px, reload, step up and
    wait. The shot is a muzzle flash and a grey line out to Alucard; a
    shield held up into it the first frame stops it, otherwise it runs to
    the screen's edge and hits. A beaten one keeps its place in the turn
    so the file never stalls.
  - The Axe Knight here (kinds AxeKnightBlue, AxeKnightReach, FireFlash;
    `axe_knight_blue.*` tables from NO1.BIN) differs from the Castle
    Entrance's: level with Alucard it throws standing or ducking or
    charges with a swing and a slice; below or above him it lobs its axe
    in an arc. It loses its helm under 8 HP. Its axe in hand is a hitbox
    following its picture. Beaten, it either falls to pieces or goes up in
    a flash of fire and a glow.
  - The Skeleton Ape (kinds SkeletonApe, ApePunch, ApeBarrel, BarrelPiece;
    `skeleton_ape.*` tables from NO1.BIN): walks at Alucard, punches ahead
    or kicks behind; with a barrel (params 1) it carries it until he is
    near, params 2 at once, and hurls it rolling and bouncing until it
    bursts into four staves. Shot entries in `enemies.json` now carry the
    shot's `hp` (the barrel's).
  - The Sword Lord (kinds SwordLord, SwordLordReach, SwordLordPiece;
    `sword_lord.*` tables from NO1.BIN): paces 64 to 96 px off, then
    sweeps or lunges and stabs, raising dust; its sword is a hitbox of
    its own. Beaten, it reels, kneels and comes apart in six pieces amid a
    swelling glow (the axe knight's).
  - The Armor Lord (kinds ArmorLord, ArmorLordReach, ArmorLordFlame,
    ArmorLordBurn; `armor_lord.*` tables from NO1.BIN): paces 80 to 112
    px off, then slashes overhead with a lunge, thrusts a wave of six fire
    columns creeping along the floor, or kneels behind a hail of
    fireballs; as Alucard starts an attack it may raise a shield that
    nothing gets through. Its sword and fireballs are a hitbox of their
    own. It never steps past x 144 of its room and, once beaten, stays
    beaten until a restart. Its fire, shield and final burn are drawn in
    `render_armor_lord.cpp`. The flame and the final light are cut with the graphics
    bank of the room he stands in (since version 67).
  - The Skeleton already works here (it is the same bone thrower as in
    the entrance).
  - The Wereskeleton's code is in NO1.BIN, but no Outer Wall room on the
    US disc places one; it is placed in the Catacombs, where it works.
  - Its name banner shows once, as Marble Gallery's does (cut from bank 5,
    kept by a saved castle flag, the original's NO1_STAGE_FLAG).
  - The elevator (`outer_wall_lift.cpp`) runs between its three floors once
    the lever by the stage's start is struck four times (castle flag
    `no1_lift`). Its door tile swaps are `lift_door_<floor>_{open,shut}` in
    `rooms.json`, and its timing tables are the `no1.lift_*` and
    `no1.gear_*` entries in `game_tables.json`. The doors' grates are the
    `lift_grate` rect of `sprites.json` (version 62).
  - The mist door shows its message box when struck; its words are
    `no1.mist_text` (the box's size, then the text).
  - The cracked wall in room 6 (`outer_wall_secret.cpp`, castle flag
    `no1_wall`) and the lift behind it. Their tile swaps are `ow_wall_<n>`
    and `ow_lift_{open,shut}` (room 6) and `ow_lift_hole_{open,shut}`
    (room 5) in `rooms.json`; the chips' and stones' numbers are the
    `no1.chip_*` and `no1.stone_*` tables.
  - Chairs: pressing up at one sits Alucard down; leaning back he nods off
    (a Zzz, and the Outer Wall's snore). The tables and chairs by the save
    room (`ow_furniture`) take their depth and shade from
    `no1.furniture_*` and draw from set 8 as room 10's graphics bank
    (7) leaves it (`no1_ovl8_b7`), in their EInit palette.
  - The rain is heard from a room with `ow_weather` until one with object
    0x3D (`ow_rain_ends`, in most rooms); the lift hums by its lever
    (`game_scenery.cpp`).
  - The tower's bottom-left wall (`ow_tower_tiles`, room 13) puts in its
    shut tiles (`ow_tower_shut`): the floor switch that would open it
    (object 0x2C) isn't placed in this version's rooms.
  - The Doppelganger's boss room, bo4 (the boss areas are read from the
    disc's BOSS folder): its one room covers room 11's squares, and the
    stage's boss teleports (DRA.BIN's table, `dra.boss_teleports` in
    rooms.json) send Alucard there instead until the Doppelganger is beaten
    (time-attack event 2, kept in the save's `time_attack` line).
  - The Doppelganger's fight (`dop_entrance`, `dop_arena`; see
    `core/include/requiem/doppelganger.h`): his stats from the enemy
    table (`doppelganger10` in enemies.json, with his two blades, knife and
    wing smash). His body is drawn with Alucard's own pictures in palette
    0x200; his blades' poses and hitboxes are the `bo4.slash1_*` and
    `bo4.slash2_*` tables, their pictures sets 3 and 4. The door
    (`bo4.door_accel`, `door_spin`, `door_scale`) and the stone blocks are
    set 15; the blocks' tiles are the swaps `dop_shut<n>` and `dop_open<n>`
    in rooms.json. The knife and the disc left in the doorway are cut from
    the shared pages (`dop_knife`, `dop_disc`); the swirl's numbers are the
    `bo4.swirl_*` tables.
  - Room 11's copy of the door (`dop_door_shut`) is only ever shown shut,
    and its copy of the blocks (`dop_blocks_idle`) never falls: their code
    in NO1.BIN waits on a flag nothing sets.
  - The background blocks (`outer_bg_block`) take their picture set,
    depth, palette, blend and animation from `no1.bg_blocks` and
    `no1.bg_block_anims`.
  - The mouse (`ow_mouse`) plays `no1.mouse_anims` and runs at
    `no1.mouse_speeds`.
  - The bird at the foot of the wall (`ow_nest`, `ow_bird`,
    `ow_fledgling`) plays `no1.bird_anims`, picked by visit from
    `no1.nest_anims` and `no1.perch_anims`; the visit count is the saved
    castle flag `no1_birds`.
  - The spyglass (`ow_spyglass`) and the fish seen through it
    (`no1.spyglass_fish`, `no1.fish_delays`, `no1.fish_leaps`). Its view
    is drawn in `render_outer_wall.cpp`.
  - The sky and weather (`ow_sky`, `ow_weather`): where the open sky
    shows comes from `no1.sky_spans`; the rain's slant and length from
    `no1.rain_angles` and `no1.rain_lengths`. The weather (castle flag
    `no1_weather`: rain, clear or fog) is picked again from
    `game.no1_weathers` on every change of stage once it has been seen.
    `no1.sky_looks` has each weather's colour program and the colour behind
    everything.
    Drawn from the disc's pictures; the rain and fog use their own
    random numbers, so they never touch the game's.
- **More stages.** The stage reader handles all 46 stages and boss areas;
  each stage added needs its entry in `content/importer/rooms.json`.
