# Requiem: Project Rules for Agents

Read this first. These rules come from the project owner and apply to every agent and every session that works in this folder.

## What this project is

Requiem is an original engine that recreates the gameplay of Castlevania: Symphony of the Night: its mechanics, physics, AI and systems. The goal is a port we can distribute with no game assets and no game code in it, the same way other clean-room engine recreations work.

The project is split in two:

- **The engine (this folder, distributable).** Original code plus original stand-in art and sound. It must build, boot and be fully playable with no game assets present. It asks for every asset by a stable logical ID and never by a disc path or file offset.
- **The importer (runs on the player's machine).** When the player points Requiem at their own disc image, the importer reads it, decodes the assets into our own formats and writes them to a local cache outside this folder. At startup the engine loads that cache over the stand-ins. Nothing it produces ever enters this folder.

The plan and its phases are in the "sotn" Claude project (`engine-loader-split-plan.md`).

## Game assets from the disc

All original game assets come from the owner's personally owned copy of the game, extracted on this Mac. They live outside the project in `~/Documents/Requiem-assets/` (disc image, extraction tools, extracted output). These are the assets that will be used in the loader that will hook the game itself to the assets when we add the loader. 

- "Use" means working with the files as extracted, for example:
  - loading, decoding and indexing them, including creating new decoding tools needed for further progress
  - lossless format conversion (for example to PNG, WAV or JSON)
  - slicing sprite sheets into frames, building atlases, and recording frame timing, offsets and hitboxes
  - applying the game's own original palettes and palette effects
  - wiring assets to animation, state-machine, collision and audio systems
  - Creating or using game effects that morph the assets for transitions between another
  - Generating or extending textures for scenery that may have been hard-coded or designed to fit the original aspect ratio. This only extends to level tiles, scenery, and other in world objects and never for characters. 
  - displaying or playing them in the game, test scenes and debug viewers
  - viewing them to check that extraction and import worked


AI-generated art for **original** characters, enemies, items and levels is fine and is part of the plan.

### Never distribute assets

- Extracted assets, the disc image and anything derived from them must never be uploaded, committed to a remote repository or sent anywhere outside this computer.
- Keep them in `~/Documents/Requiem-assets/` or in git-ignored folders. The `.gitignore` already excludes disc images and `assets/extracted/`. Add any new asset location to it before using it.
- Screenshots, crops and debug renders that show game art go in `~/Documents/Requiem-assets/screens/`, never in this folder.
- Run `tools/check_clean.py` before every commit. It fails if anything that would be committed looks like game data.

## Decisions (Dec 5 2026)

- **The goal is the full game.** Once a player imports their disc, every stage, character, boss, item and system must work as in the original. Stand-ins exist so the engine can be built and tested without a disc. Playing without a disc is a developer and test mode, not a separate game.
- **Stand-in art is simple shapes, nothing more.** Use boxes, circles and outlines, in a flat color with at most a label or arrow, sized to the real asset and placed at the same anchor. Don't spend time or tokens on detailed or AI-generated replacements. Stand-ins only need to show what something is and where it is. Generating them with code is better than drawing them by hand.
- **Pictures never change gameplay.** Timing, hitboxes and collision come from tables, never from pictures, so a game played with `--standins` must behave exactly like one with art. Run `tools/standin_sweep.sh` after changing how anything is drawn or loaded.
- **Importer:** built into the game in C++. On first launch with no imported data, before the main menu, the game asks for the player's own .cue/.bin dump, checks it is the right disc, and extracts and decodes everything into its per-user folder with a progress screen. Later launches use that cache; the game re-imports only when the disc or the importer version changes. It is the only way assets are extracted: the old Python converters were retired once the importer reproduced all of their output (Dec 5 2026; git history keeps them). Developers make a cache with `requiem_disc import CUE ~/Documents/Requiem-assets/disc-cache`, and `tools/regression.sh` with `docs/BASELINE.md` guards the importer's output from then on. Music is kept in the disc's own compressed form and decoded when it plays.

## Mods and custom content

Mods and original custom content are a core goal, not an add-on. Design every system with them in mind:

- Everything loads through content packs layered in order: the stand-in pack, then the imported disc cache, then mods. A mod can add new assets and rooms, or replace existing ones by asset ID.
- Mods may contain only their creators' own work, including AI-generated original art. A mod refers to game assets by ID and never includes them, so mods stay as shareable as the engine.
- Pack formats are documented (`docs/CONTENT_PACKS.md`), versioned, and readable by people and tools.
- Prefer data over hard-coding. Whatever describes content (rooms, enemies, items, animations, sounds) should be something a pack can provide.

## Code

All code in this project is original, written for this project. Requiem is meant to be distributable, so this rule has no exceptions.

- **Never copy code from the decompilation** (or from any other source of the original game's code). That means no pasting, no line-by-line translation of decomp C into our C++, and no copied data tables, structs or function bodies.
- **The decomp is a reference, not a source.** Read it to understand what the original game does: its rules, timings, formulas, state machines and the order things happen in. Then write our own implementation of that behavior, structured the way our engine works.
- Matching the original's behavior exactly (same frame timings, same 16.16 values, same results) is the goal and is fine. Matching its code is not.
- Short comments that point to where a behavior is documented (for example a decomp function name or file) are fine, so the behavior can be checked later.
- Documentation, videos, recordings and our own BizHawk traces may be used the same way: as references for behavior.
- Values that are game *content* (enemy stats, drops, room layouts, text, sound tables, animation sequences, hitbox tables, geometry) belong in importer output read from the user's disc, not in the engine's source. A number table the game stores as data is declared as a `GameTable` (`core/include/requiem/game_tables.h`) and its place on the disc goes in `content/importer/game_tables.json`. `tools/find_game_tables.py` finds tables that slipped into the source.
- Check new or changed code with `tools/similarity_check.py <decomp dir> --only <file>`. A function that scores near its decomp counterpart (see `docs/CODE_AUDIT.md` for how to read the scores) follows the decomp's code too closely: rewrite it in our own structure.

## Build notes

- The project uses CMake to generate the Xcode project in `build-xcode/`. After adding, removing or moving source files, re-run CMake so that Xcode sees the change.
