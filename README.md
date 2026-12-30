# Requiem

A from-scratch engine for a personal, 1:1 rebuild of a classic 2D action
game, designed to load AI-generated content packs for new levels.

// All player character sprites and animations are allowed to be imported for the
//test purpose of this project

This milestone: the project skeleton, and an original placeholder character
that moves by the original game's rules, in fixed-point, fixed-timestep physics. The repository holds no
original game data. Extracted assets will be read from your own disc and
never committed (see `.gitignore`).

## Layout

```
core/                 The whole game. Plain C++20, no dependencies, no OS calls.
  include/requiem/      Public headers: fixed.h, input.h, room.h, player.h, game.h ...
  src/                  Simulation, room loader, software renderer, debug font
platform/sdl3/        Desktop/mobile app: window, input, 60 Hz loop (SDL3)
platform/headless/    Scripted runner: PNG frame dumps, contact sheets, determinism check
platform/web/         Browser build: WebAssembly entry points, runtime shim, HTML shell
content/rooms/        Room files (text format v0)
tests/                Core unit tests + input scripts
```

The rule that keeps this portable: **only `platform/` talks to the OS.** The core
draws into a framebuffer 240 px tall and as wide as the aspect ratio asks (16:9 =
426 by default; `--aspect 4:3`, `--aspect original` for the original's 256), and
platforms just display it. The game's rules still use the original's 256-wide
screen, so play is the same at any width. Scenery (parallax rows, the
background layer, background blocks, owls, lightning) scrolls with the picture
itself (`Game::scenery_x`), so it only moves when the picture does, at any width.

## Building

Requires CMake 3.21+ and a C++20 compiler (Xcode 14+, Visual Studio 2022, GCC 11+, Clang 14+).
The first build of the app downloads SDL3 automatically, so it needs internet once.

### macOS / Xcode

```sh
cmake -S . -B build-xcode -G Xcode
open build-xcode/Requiem.xcodeproj
```

Pick the `requiem` scheme and press Run. Content is copied into
`Requiem.app/Contents/Resources/content` on every build.

### Command line (macOS, Linux, Windows)

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/platform/sdl3/requiem          # Windows: build\platform\sdl3\Release\requiem.exe
```

### Headless only (no SDL, no window, no internet)

```sh
cmake -S . -B build -DREQUIEM_BUILD_SDL=OFF
cmake --build build
ctest --test-dir build
./build/platform/headless/requiem_headless --script tests/scripts/tour.txt \
    --dump-every 40 --out out --sheet out/sheet.png
```

### Browser (WebAssembly)

```sh
cmake -S . -B build -DREQUIEM_BUILD_SDL=OFF && cmake --build build   # optional: lets the page verify its demo hash
platform/web/build_wasm.sh
open build-web/play.html
```

This uses plain clang + wasm-ld on Linux (no Emscripten), with `platform/web/wasm_runtime.cpp`
supplying the small runtime the core needs. `play.html` is self-contained: the wasm, the test
room and the demo script are embedded. Its "Play demo run" button replays `tests/scripts/tour.txt`
and checks the final state hash against the native build's.

## Controls

| Action  | Keyboard               | Gamepad              |
|---------|------------------------|----------------------|
| Move    | Arrows / WASD          | D-pad / left stick   |
| Jump    | Z / Space              | South (A / Cross)    |
| Backdash | C / Shift             | North (Y / Triangle) |
| Bat form | V                     | R1 (right shoulder)  |
| Mist form | B                    | L1 (left shoulder)   |
| Wolf form | N                    | R2 (right trigger)   |
| Swap sub-weapons (with the Twin Emblem) | G | L2 (left trigger) |
| Attack / bat fireball | X        | West (X / Square)    |
| Attack  | X                      | West (X / Square)    |
| Debug info (also in the pause menu: System, "Debug Info") / restart the room (progress kept) / fullscreen / quit | F1 / F5 / F11 / Esc | |
| Aspect ratio (16:9, 16:10, 21:9, 4:3, original 256 x 240) | F9 | |
| Previous / next room (when your rooms are loaded; progress kept) | PageUp / PageDown, or [ / ] | |
| Show collision instead of artwork | F2 | |

The pause menu (Enter / Start), System, "Button settings" says what each
button of the controller does in play: Left and Right move an action to another
button, L2 among them. Its last row, "Swap Subweapon", shows "???" until the
Twin Emblem is found; whichever button is left over swaps the sub-weapons. The keys above stand for the controller's
buttons and never change, so a key does whatever its button has been given. The
menus and the map keep their own buttons, the touch screen's buttons always do
what they show, and each save file has its own settings.

In the title screen and file menu: Z / Space or Enter (Cross or Start) to
decide, C / Shift (Triangle) to go back; while naming a file the keyboard's
letters type the name (Backspace rubs out, Enter finishes), and on a gamepad
R1 / L1 move along the name (on the cards, a shoulder button goes to the other
card). `--skip-menu` starts straight in the game.
A new game has no relics; for trying things out, `--skip-menu --relics` starts
with those that move Alucard about.

## How the simulation works

- **16.16 fixed point** for all positions and velocities (`core/include/requiem/fixed.h`),
  matching how the original stores them. No floats in the simulation.
- **Exactly 60 ticks per second**, decoupled from the display refresh rate.
- **Each frame runs in the original's order**: count down timers, run the current
  state's rules (which read last frame's collision results), then move and collide.
- **Movement rules and constants come from the decompilation** (sotn-decomp,
  `src/dra`). Every constant in `core/include/requiem/player.h` names the function it
  came from. The code itself is our own implementation, not a copy.
- **Collision uses sensor points** around the body centre, like the original: four
  floor points, four ceiling points, and seven wall points per side.
- **Inputs are logical buttons**, so scripts, replays and real controllers are interchangeable.
- **`Game::state_hash()`** fingerprints every frame for determinism checks.

Implemented: standing, walking, turning; jumping (apex hang while jump is held,
early-release cutoff); air steering and drag; ledge drops (straight-down drop,
half-speed steering, late-jump window); landings (into a walk, sliding, hard landing,
dive-kick landing); crouching (crouch-down, crouch-turn, stand-up, all with the
original's animation timing); backdash; drop-through ledges; ceilings and walls;
slopes at 45, 22.5 and 11.25 degrees with uphill slowdown; Leap Stone double jump;
dive kick; Gravity Boots high jump with ceiling crunch; getting hit (ground
stagger, crouch stagger, airborne knockback that lands in a crouch); spikes;
sloped ceilings; bat form (flight speeds, hover, wing smash, fireball with its
recoil and recovery, sonar, the shrink-and-grow of the collision sensors, and the
unsteerable hop when turning back); mist form (drift speeds, Power of Mist,
passing through grates, drifting out of a grate while re-forming); wolf form
(walk, double-tap dash with Power of Wolf acceleration, skid, turn, crouch,
jumps and high jumps, dash jumps off slopes, wolf charge, wall crashes, the
entry hop and changing back). With your disc's animation data loaded, the
bat and the wolf draw from their own frame sets as in the original. The wolf
is built from fifteen pieces (front and hind legs, body, hip, head, chest and
a nine-link tail) that follow the ground behind it, tilt on slopes, bark on
attack, sit down after standing still, and leave glowing after-images at a
dash. Fast
movement is resolved in eight small collision steps, as in the original.

Combat groundwork: a sword swing (standing, crouching, in the air) that
stops you on the ground until it ends, with an attack box and a hurtbox (the
original's per-pose box from your disc's data); test enemies (a dummy and a
walker, plain shapes) that are knocked back when hit and knock you back on
contact; the bat's fireball hits them too. No health yet. Enemies go in room
files as `E` (dummy) and `R` (walker), or `enemy KIND X Y` lines; try
`content/rooms/combat_test.txt`.

Castle Entrance scenery: candles, background lightning, the parallax bushes and trees, the
shutting windows, and the background blocks (bushes along the path, the big foreground trees,
the distant trees and the castle wall) with the objects that place them as the view scrolls.
Their pictures come from your disc (`core/src/import_sprites.cpp`).

Cutscenes: the stages' scripts run as the original's (`core/include/requiem/cutscene.h`):
the box sweeping in, portraits opening, speakers' names, text typed at each
script's own pace, the voice lines streamed on cue (each page waits for its
line), flags traded with the scene's actors, and Start to skip. Death's
encounter in the Castle Entrance uses it, with Death, his scythe, its
after-images, the stolen gear and the swirling sky over his room drawn from
your disc (`core/src/import_cutscene.cpp`, `tools/README.md`). As the scene
opens, the music playing fades out and stays off (only the scene's ambience,
voices and effects are heard) until the end. When Death takes the gear,
Alucard reels (his animation 0x33) and cries "What?!". It ends as the
original's does: the background brightens to a glare behind Alucard, the sky
gives way to the room's own background, the castle's music starts, the glare
fades and the room's lightning begins.

The Castle Entrance's mechanisms work as the original's
(`core/include/requiem/castle_mechanisms.h`): the lever that opens the cavern
door, the heart room's switch and gold door, the weights' switch and the two
weights, the trapdoor, the merman room's breakable rocks and the Jewel Sword
room's wall (touch the broken rocks as the wolf and the bat), and the
breakable stairway piece. Switches, the lever's platform and the small
weight are things to stand on (`Room::solids`); what they open is kept in
`CastleFlags` across rooms.

Sub-weapons (`core/include/requiem/subweapons.h`): Up + attack throws the
one carried for its hearts, no more at once than the original's table
allows, with Alucard's throwing animation: the dagger, holy water (its
glass and four flames) and the stopwatch (time held about 514 frames, its
countdown and ring). The axe, cross, bible, rebound stone, vibhuti and agunea
are in `core/include/requiem/hand_shots.h`.

Weapons, moves and spells (`hand_shots.h`): each weapon swings or is thrown
with its own pictures and reach; the special moves (a quarter circle or back
and forward, then attack), the spells typed on the buttons (they then appear
on the menu's Spells page), the Shield Rod with each shield (both attack
buttons), the Heaven Sword pair and Heart Refresh.

Food and drinks (`core/include/requiem/hand_items.h`): a hand's attack
button uses the food or drink it holds (the next comes out of the bag, the
hand empties after the last). Food is tossed and eaten by walking into it,
giving back the item's own amount (Pot Roast 50, Turkey 80); the Potion,
High Potion, Elixir and Manna Prism restore HP or MP. The other potions raise
a number or halve an element for 68 seconds, Antivenom and Uncurse cure, and
the Library Card takes him to the Long Library.

What he wears (`core/src/game_items.cpp`, `status.cpp`): special pieces do what
they do in the original, each cloak has its colours (the Reverse Cloak's
lining and Joseph's Cloak's colours are set in the System menu), and the Axe
Lord armor (`player_armor.cpp`) turns him into an Axe Lord that walks, jumps
and strikes with its axe.

Shields (`core/include/requiem/shield.h`): holding the shield hand's attack
button guards. The shield plays its own animations from its weapon file
(raised, held, following his walk and jumps, lowered); standing or
crouching he takes the guard pose. As in the original, the raised shield
hits for 1, so a fireball or water blast that meets it is destroyed. New in
Requiem: a blow whose box lies more on the shield than on Alucard's body is
stopped (no damage, a short slide back); one that lands mostly on his body
hurts as usual, and any hit taken while guarding knocks the shield out of
his hand, to fly up spinning and blink away before he can guard again. The
melee block's tuning is a first guess (see `shield_tuning`).

Getting hit as the bat or the wolf ends the form, as the original's damage
handling does (its ordinary hit doesn't look at the form); the mist can't be
touched. Turning back into Alucard in a gap he can't stand in leaves him stuck
(the "What?!" pose and cry; a tapped direction struggles), using the original's
four ceiling levels (probes 0, 8, 16 and 22 px above the centre). The same
level is worked out every frame: under a low ceiling the jump button gives
nothing (a jump becomes a fall), standing up stops partway at the ceiling, a
crouching swing stays a crouching swing, and in a very low gap a tapped
direction shuffles him along (0.75 px a frame) instead of walking.

Water: deep water costs 1 HP every 10 frames without the Holy Symbol, slows
falls to a quarter, and throws a splash where you enter. The wolf can't stay a
wolf in deep water without the Holy Symbol; with it and the Skill of Wolf,
holding the backdash button in the air more than 12 px below the deep mark
swims (half a pixel a frame each way, rising while deep). The wolf idling or
crouching with its hind legs over nothing backs off the ledge at a pixel a
frame, then drops.

Not yet: the mist's real look. (Without a disc, `attacks::BASIC_SWORD` stands in for every swing.)
Red doors between areas work as in the original (`core/include/requiem/red_door.h`):
solid while shut; walking into one facing its way swings it open (input locked)
and walks you through to the next room; arriving through one, it walks you clear
and swings shut. Their doorway tiles come from the stage's red door tile table (as room
swaps) and the swinging leaf is drawn as the original's shaded quads from
your disc (`core/src/import_extras.cpp`), behind Alucard, turning out to face
you over 32 frames as it opens. While it waits shut, the door's own picture
shows instead, as in the original: the door edge-on inside a red outline whose
colour-cycling palette turns, so the glow runs round it.
A room's foreground layer is drawn at its own priority: in most rooms behind
Alucard, but in the merman rooms and the caverns (priority 0xA0) in front of
him, so he passes behind the rock of a broken merman rock's passage.
Changing to and from the bat and the wolf plays the original's transformation
effect (`core/include/requiem/transform_fx.h`): the current picture is cut
into eight strips that sway as a travelling wave, the form changes at the
wave's peak, the sway dies away, and a faint shimmering white light passes
over the new form. Its timing is what the player code waits for, and a unit
test keeps the two in step. The mist form keeps its own cloud.
The sonar follows the original's shape and timing. The bat's fireball is the
original's spell 9 (read from your disc into `subweapons.txt`: attack 10, MP 8,
fire): it leaves 3.5 px a frame from just ahead of the bat, grows to its full
size, and its attack adds a share of INT, as the original's does. The time the bat transformation takes is worked
out from the original's transformation effect and still needs confirming.
The post-hit invincibility length is a stand-in until the damage system exists.

Wider views: a background that stays still and doesn't repeat (the outdoor
rooms' cloudy sky) is one original screen wide, so in a wider picture it
would leave bare strips at the sides. Requiem fills them from the layer
itself (`render.cpp`, `bg_extension`): each strip begins as the layer's edge
reflected, so the join is seamless, and fades over 48 px into the layer
repeated. The original 256 px are drawn untouched. Plain repeating isn't
used because the sky's right edge doesn't meet its left.

The castle map (`core/include/requiem/castle_map.h`): the square Alucard is
in is marked explored every frame, and Select (Tab or M on the keyboard,
Back on a gamepad) opens the map screen as the original does: the world
darkens, the map fades in over 8 frames with the explored squares drawn
from the castle's blueprint (`core/src/import_menus.cpp`), and a pulsing cursor
marks his square; Start or Select closes it. The game stands still
meanwhile.

To verify against the original frame by frame, see `tools/README.md`.

## Title screen, file menu and saves

The app starts at the original's title screen (512 px wide, its background,
logo, shimmer and blinking "press start button"; no music). Start leads to
Requiem's own file menu, in the original's look (384 px wide, its background
and windows) and lettered in the name-entry screen's font, with "Prayer"
playing and the original's sounds for moving, deciding, typing and errors:

- **new file**: the original's memory-card screen (two cards of 15 blocks).
  Pick an empty block, then type a name on the original's letter grid (or
  the keyboard); the file gets one of the 16 memory-card icons at random,
  and the game starts.
- **load file** (greyed until a file exists): the same screen with every
  save; pick one to carry on.
- **rename file**, **copy file**, **erase file** (greyed likewise): pick a save
  on the same screen. A copy over another file and an erasure ask first. A block
  whose file can't be read shows as used, and nothing is written over it.
- **options**: music and sound volume (ten steps each) and the aspect ratio
  (fit to screen, the default: as wide as the window, a narrower room in
  the middle with black at its sides; or 16:9 or 4:3), kept between runs.

Saves are text files (`core/include/requiem/save.h`), 30 of them (two cards
of 15), in SDL's per-user folder for the app (`saves` inside it; `--saves DIR`
to choose another). Each keeps the name and icon, Alucard's status,
equipment, inventory and play time, the relics, what the castle's mechanisms
have opened, the map's explored squares, the pause menu's settings, whether Death has taken the gear,
and where it was saved. A file is written as soon as it is made; saving in
the save rooms comes later (`Game::save_game`). The pictures come from your
disc (`core/src/import_menus.cpp`, into `content/menu`); without them plain
stand-ins are drawn. The name-entry font has only lowercase letters, a few
marks and a space, so the menus are lowercase, as the original's are; "16:9"
and "4:3" use the menu's own digits, enlarged.

The headless runner can start there too: `--front-end DIR` (saves in DIR)
and `--menu content/menu/menu.rqmn`.

### Save rooms

The save rooms work as the original's: a gem floats in the middle, turning
and pulsing with a heartbeat. Stand in the middle and press up: HP and MP are
filled, Alucard is walked to the centre, the gem spins up and bursts while a
glowing wireframe coffin forms round him, its panels close in with the lid's
picture, the game is saved to its file (this room and the middle of it),
"Data saved." shows, and the coffin spins up again and flies apart. The point
is spent until you come back into the room. A game loaded from the file menu
starts in its save room with the coffin opening round Alucard. The shapes,
their morph and the lid's texture come from your disc
(`core/src/import_extras.cpp`); the rules are in
`core/include/requiem/save_coffin.h`. Started with `--skip-menu` there is no
file, so the coffin says "Not saved." and turns back into the gem.

## More than one stage: the Alchemy Laboratory

The pack can hold several stages, joined the way the original joins them. A
stage's room table ends with a few entries that aren't rooms but map squares
where the game changes stage; DRA.BIN's room-teleport table says which room
of which stage each one leads to and where Alucard lands in it.
`core/src/import_rooms.cpp` writes them, with the stage's music from DRA.BIN's
stage table, to `<stage>.links`, and `core/src/importer.cpp` puts them in the
pack's stage entry (`"music"`, `"teleports"`). Walking out of the Castle
Entrance's loading room into such a square fades to black and comes back in
the Alchemy Laboratory (stage NZ0, room 10, Alucard 16 px inside its right
edge, through its red door), with the laboratory's music (0x32E) and its
sound bank (SD_ZKNZ0). Leaving the laboratory the same way leads to NP3, the
Castle Entrance as the original shows it after the first visit.

So far the laboratory has its 29 rooms with their tiles, collision, map
places, the room foregrounds, red doors and candles. Enemies set themselves
up from their stage's own table (the original's EInit, written into
`<stage>.stage.json` by `core/src/import_stage_data.cpp`: animation set, first
frame, unk5A, palette, enemy id), and the sprite bank keeps each stage's
colour table apart (`<stage>.palettes`), switching with the room's stage. So
the bone scimitar, the only laboratory enemy that already behaves, draws
with the laboratory's own pictures (overlay set 3, palette 0x204).
Breakables of the stage's other types (the parameter's top four bits) come
from its breakable table (`breakables` in `<stage>.stage.json`): the
laboratory's lamps (type 1, its set 1) and wall torches (type 2, its set 8,
drawn added) animate, can be hit and drop their items like candles.

Entering the laboratory the first time shows its name banner (the original's
US EntityStageNamePopup: the box opens, the name's outline and fill come
in, it holds, then breaks apart in drifting rows; its picture is cut from
the stage's graphics bank 10 by `import_sprites.cpp`), remembered in
the castle flags and the save. Each stage has its own scenery set. The
skeleton (bone thrower), the blood skeleton (falls apart and rebuilds
itself) and the bloody zombie (chases when Alucard's back is turned, flinches
and bleeds when hit) behave as the original's; the wall torches glow behind
their flames (the decomp's NZ0 breakable code); `import_sprites.cpp` now finds each
enemy set's graphics bank by itself (`STAGE_SETS` bank `None`). Also in:
the axe knight and spittlebone; the puzzle room's buttons, spikes and box;
the secret wall and floor; the cannon; both elevators; the tables, tank,
containers, busts, purple bricks and cloches; and the sealed door, shut
until the Jewel of Open is on. The meeting in the room past the entrance
(room 1) plays once, for Alucard only (`core/src/maria_scene.cpp`): the
stage's own script, portraits and voice lines, its visitor drawn from set 15
with the animations read from the overlay, the left red door opened and shut
for her, and the castle flag kept in the save.

The first meeting with Maria, in Marble Gallery's clock room
(`core/src/clock_meeting.cpp`): the first time Alucard comes to the room by
either side he is walked in and turned to her, the script plays with its
portraits and voice lines, and she runs off over the right ledge. It has its
own copy of the room on the disc; after it, the ordinary clock room is there.

Maria in the Royal Chapel, in the Silver Ring's room
(`core/src/chapel_meeting.cpp`): once, the first time Alucard reaches it. He is
walked in as himself, they talk, and she runs past him and out.

Maria's gift, in the Center under Marble Gallery's clock room
(`core/src/center_chamber.cpp`): standing on the platform carries Alucard
up into her chamber, the dark clears, the stage's own script plays, and she
gives him the Holy Glasses; then it takes him back down. Once only.

### The twin boss fight

The laboratory's boss room (room 16) holds a twin boss fight
(`core/include/requiem/twin_boss.h`, `core/src/twin_boss.cpp`,
`core/src/twin_enemies.cpp`), Requiem's own design. Slogra and Gaibon are
drawn from your disc: the laboratory's overlay sets 13 and 14 (palettes
0x227 and 0x22A), cut from graphics bank 16, the only bank that fills every
video memory block both sets read (`STAGE_SETS` in
`core/src/import_sprites.cpp`; the automatic bank search picked banks
holding other pictures there). Their shots use DRA's explosion sets, and the
sealing blocks are set 1's frame 8, as the original's EntityBossRoomBlock.
Without those pictures the fight falls back to plain stand-in shapes. Their
numbers come from the pack's `twin_ground` and `twin_flyer` definitions (or
built-in stand-in numbers).

- Walking in shuts the room: stone blocks slide 16 px out of the doorways
  and stand as solids, and the music stops. Walking past the middle, or
  striking either boss, starts the fight and the boss theme (0x31D).
- The ground fighter paces between 72 and 112 px from Alucard and takes
  turns closing in to thrust its weapon (the weapon is its own hitbox, live
  only while thrust out or pointed down) and backing off to fire a shot
  from it. A hit knocks it up into the air. Below a quarter of its HP its
  weapon spins away and it fights bare-handed with a lunging claw.
- The flyer swoops at Alucard, strafes from above with small shots, lands
  and fires along the floor. When the ground fighter is knocked high, the
  flyer may catch it, lift it to the ceiling, follow Alucard for 96 frames
  and drop it: it plunges weapon-first and stomps, shaking the room. Below
  half its HP the flyer crashes, rises enraged (faster, shorter phases,
  big shots that leave a trail) and ends each strafe with a big shot.
- Beaten, the ground fighter bursts in explosions and the flyer crumbles.
  With both gone the blocks slide back, the theme stops and the stage's
  music returns, a Life Max Up appears, and the win is kept in the castle
  flags (`lab_twins`) and the save, so the room stays open.

Every number is in `twin_tuning` and `TwinArena`; `tests/core_tests.cpp`
(`test_twin_*`) checks the manager, both bosses' attacks, the carry and
stomp, the disarm and the rage, and the defeat.

## Your own disc

The game imports your own copy on first launch (`docs/IMPORTER.md`): pick
your .cue (with its .bin files) on the first-run screen and the importer
(`core/src/import*.cpp`) reads the rooms, tile pictures, sprites, sound and
music into a per-user disc cache. Nothing extracted ever becomes part of
this repository or the browser build. Developers can make a cache from the
command line:

```
requiem_disc import <your .cue> ~/Documents/Requiem-assets/disc-cache
```

Rooms come with each tile's original collision code, their map position,
and foreground and background tile layers drawn with their real artwork;
loading and save rooms are drawn from the shared graphics the original loads
for them (DRA.BIN's graphics lists 3 and 4, with the palettes from F_GAME).
The background currently scrolls so its edges line up with the room's; the
original's per-layer scroll modes are still to be matched.

The app loads the disc cache in layers with the stand-ins and mods
(`docs/ASSET_IDS.md`); `--rooms DIR` loads a plain folder of `.room` files
instead, for testing. Rooms of
the same stage are joined by their map positions: walking out of a room's edge
enters the room on the other side, keeping your speed and state. Where nothing
lies beyond an edge the player is held there, and falling out of the bottom
returns you to the room's spawn point. The headless runner does the same with
`--world DIR --room no3_00`, and its CSV trace gains a `room` column.

Not matched to the original yet: the exact edge threshold, the loading pause
and where the camera starts in the new room.

Outdoor rooms with the original's background lightning are marked
`lightning`: the night sky colour shows behind the layers, and each flash
flickers (4 frames lit, then dark/lit/dark/lit/dark for 2 each) and swaps in
the lit tile pictures from `<stage>.lit.tiles`, with a random 64-191 frame
wait between flashes. The thunderbolt and cloud sprites aren't drawn yet.
Each room also lists the objects the original places in it (`object NAME X Y
PARAMS`: candles, doors, background trees, the drawbridge...), ready for the
systems that bring them to life.

Candles (the original's breakable objects of type 0) now appear where the
rooms place them, flicker as in the original (picture 1 for 4 frames, then
picture 2 for 4) with their glow added in at a quarter, and break when your
swing or a fireball touches them. Their pictures come from the shared
animation set 3 in your disc's DRA.BIN.

The pack names them as `candle_sprites`; without them a
small stand-in flame is drawn. A broken candle plays the original's explosion
and drops its item (hearts and the like, as the room's parameters say). The
heavier "intense explosion" (the doors' puffs and the stairway piece) has its
own picture set and timing. A relic lying in a room shows its own icon in a
bobbing, sparkling orb; picking it up opens the "Obtained" box. Not yet: the
candle's exact hitbox width.

The outdoor rooms' background bushes and trees scroll in parallax as in the
original: rows of pictures from the stage's last texture page, each row at
its own depth, so nearer rows slide past faster (bushes move only sideways,
trees also vertically), between the background and foreground layers, and
lit by the lightning like the tiles. The importer writes their texture
pages as `<stage>.pages`.

Objects appear the way the original spawns them: when they scroll within 64
px of the screen's left or top edge, or 320 px right of / 288 px below the
camera, and straight away on entering a room. Each has a slot; objects
sharing one replace each other or wait for it to be free, so a hallway's two
bush objects never draw at once. Candles go once they leave that window and
come back when you scroll to them again.

The hallway's shutting windows swing as in the original: two shutters,
each hinged on one side and turned in perspective, swing open (8 a frame to
0x300 of a full turn, 97 frames), slam shut speeding up (21 frames), rest
32 frames, and repeat. Their picture is on the stage's last texture page
(palette 0xD, included in `<stage>.pages`). There's no sound system yet, so
the slam is silent.

## Room format v0

```
name Test Hall
---
#####
#P..#
#.--#
#####
```

`#` solid, `-` one-way platform, `.` empty, `P` spawn. This is temporary: the
JSON content-pack format (tilesets, entities, connections) replaces it, and that
format is what the AI generation pipeline will write.

## Input scripts

```
30 NONE
40 RIGHT
12 RIGHT+JUMP
```

Buttons: `LEFT RIGHT UP DOWN JUMP ATTACK START`, combined with `+`.

## Roadmap

1. ~~Skeleton, fixed-point movement, headless testing~~
2. ~~Original movement: walk, jump, fall, crouch, backdash, slopes, Leap Stone, Gravity Boots~~ (verify with recorded traces)
3. ~~Asset importer, built into the game: reads your own disc image into a per-user cache on first launch~~
4. Remaining player states: attacks, getting hit, transformations
5. Content-pack format (JSON) + tileset/sprite rendering from extracted assets
6. Room transitions, camera behaviour, entities and enemies
7. Reachability solver (proves generated levels are completable)
8. AI generation pipeline: layouts, then variants, then new tilesets and enemies
