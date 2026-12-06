# Handoff (Dec 6 2026)

Read `CLAUDE.md` first (the project rules), then this note, then the
"Open items" section of `docs/IMPORTER.md`, which is the running to-do list.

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

## Next (Marble Gallery, the user's chosen order: smaller things first)

1. **Scenery effects in room 8** (`sky_strip`, type 23, and `bg_drifter`,
   type 24; decomp `st/no0/4C750.c`). Display only.
2. **The elevator** (`elevator` 40, `elevator_part` 41; `st/no0/e_elevator.c`).
   It's the Center's elevator: Alucard presses down in it and rides out of
   the room's bottom to the Center (cen, not imported yet). It needs
   simulated input like the clock room, so it's low value until cen exists.
3. **The clock room** (`clock_room_controller`, type 25; `st/no0/clock_room.c`
   and `st/clock_room_entities.h`). It's one session's work on its own; the
   plan is in my last message to the user, summarised:
   - the controller, clock hands showing the play timer, the bells, the
     birdcage doors by minute, and the two statues
   - the Gold and Silver Ring sequence that opens the floor to the Center
     (castle flag CEN_OPEN, also shown on the map)
   - engine needs: a play-timer clock in Status, simulated input to steer
     Alucard, and the US version's branches (`VERSION >= VER_EU` is false
     for US)
4. **Step 3, no0's enemies**, simplest first: Skelerang, Slinger, the ghosts,
   Flea Man; Stone Rose, Marionette, Ouija Table; Plate Lord, Diplocephalus,
   Ctulhu. Each needs its `content/importer/enemies.json` entry once its
   behaviour exists. Their sets and banks are already in `sprites.json`.
5. **The stage-name popup:** Marble Gallery's has no picture yet (nz0's
   comes from `rects`).

## Things to verify against the original game (only the owner can)

- Blade backing down the foot of np3 room 5's stairs: his back foot falls
  2 px short of the floor, so he keeps stepping back until struck.
- The Owl Knight's melt window (we cut his kneeling frame; the original cuts
  straight from its texture page).

## Known issue noted, not fixed

`Game::apply_save` sets the castle flags after the room's objects have
spawned. It's harmless while saves are made only in save rooms.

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
