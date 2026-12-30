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
needs the real room geometry, which the importer now provides.

# Other developer tools

Assets come only from the game's own importer (`core/src/import*.cpp`,
`docs/IMPORTER.md`); the Python converters that came before it were retired
on Dec 5 2026 (git history keeps them). To make a disc cache for
development (outside the repository):

```sh
requiem_disc import <your .cue> ~/Documents/Requiem-assets/disc-cache
```

- `regression.sh HEADLESS DISC_CACHE`: the regression scenarios; compare
  with `docs/BASELINE.md`.
- `standin_sweep.sh HEADLESS DISC_CACHE [SCRIPT]`: every room with and
  without pictures must play the same.
- `check_clean.py`: nothing from the game, and no decomp code, in the repo.
- `app_icon.py`: draws the iPhone app's icon (original art) into
  `platform/sdl3/ios/Assets.xcassets`.
- `similarity_check.py DECOMP_DIR`: flags functions that read too much like
  the decompilation.
- `find_game_tables.py`: locates the engine's game tables on the disc for
  `content/importer/game_tables.json`.
- `gen_sfx_ids.py` / `check_sfx.py`: sound effect names, and checking them
  against an imported `audio/` folder.
- `compare_trace.py` with `bizhawk/sotn_trace.lua`: movement against the
  original (above).
