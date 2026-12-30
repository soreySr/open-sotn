#pragma once
// The Castle Entrance's mechanisms: the doors, switches, the weights and
// the breakable rocks that open its shortcuts and secrets. Our own
// implementation of the rules of the original's EntityCavernDoorLever,
// EntityCavernDoorPlatform, EntityCavernDoor, EntityHeartRoomSwitch,
// EntityHeartRoomGoldDoor, EntityWeightsSwitch, EntityPathBlockSmallWeight,
// EntityPathBlockTallWeight, EntityTrapDoor, EntityMermanRockLeftSide and
// RightSide, EntityJewelSwordDoor, EntityStairwayPiece, EntityFallingRock,
// EntityFallingRock2 and DoorCascadePhysics (sotn-decomp: src/st/
// e_cavern_door.h, e_heartroom.h, entrance_weights.h, e_trapdoor.h,
// e_jewel_sword_puzzle.h, e_stairway.h, door_cascade_physics.h; US).
//
// Their pictures are the stage's animation set 1 (content/objects/
// no3_ovl1.sprites); the tiles they rewrite are the room file's named swaps
// (import_rooms.cpp, TILE_SETS: "cavern_shut", "heart_open3", ...;
// "bg_" swaps the background layer). What stays done is in CastleFlags,
// which the game keeps across rooms (and, with saving, across sessions).
//
// - Cavern door (room 10): standing on the platform at the end of the lever
//   pushes the lever down (4 a frame from -45 degrees; a clank every 16
//   frames) and carries Alucard with it; at the bottom the shortcut flag is
//   set and the door sinks 0.375 px a frame, jiggling, its three tiles
//   opening as it goes (a row per 16 px), throwing blue specks and dust. In
//   the later Entrance (np3) stone grinds every 16 frames meanwhile.
// - Heart room (room 16): a switch that sinks 0.25 px a frame under Alucard
//   to y 193; the gold door then sinks the same way, opening eight tiles
//   (and is heard in the same way).
// - Weights (room 15): a switch sinking 0.75 px a frame to y 160; the small
//   weight then lowers 0.5 px a frame to y 175 and becomes a two-tile step,
//   the tall one rises 0.5 px a frame to y -16, clearing its column of
//   tiles as it goes, with stone grinding every 16 frames until it stops
//   (ours: the original's is silent); both hang from chains of 32 px links. They hang at
//   (416, 64) and (384, 112) whatever the room's list says: the later
//   Entrance's has the small one elsewhere.
// - Trapdoor (room 0's floor): from above it's floor; from below it's a
//   hole with the trapdoor in it, which swings open when Alucard touches it
//   and stays open until the stage is left.
// - Merman room rocks (room 7): each breaks in two hits (debris, rocks
//   flying, the left one leaves a Pot Roast); then touching the left one as
//   the wolf and the right one as the bat opens the Jewel Sword room's wall.
// - Stairway piece (room 9): 16 HP; broken, it leaves a Turkey and falls,
//   turning, until it lands and shatters into six rocks.
//
// Marble Gallery (st/no0/42A34.c):
// - Clock pendulums: swing to and fro every two seconds (their angle a sine
//   of the game's clock), drawn at three quarters' brightness; at either end
//   of the swing the clock ticks.
// - Clock tick: a tick every second, heard everywhere (parameter 0), or
//   louder the nearer Alucard is to the clock on the right (1) or left (2).
// - Caverns switch (room 12): Alucard standing on it pushes it down 0.5 px a
//   frame; after 9 frames it clanks, opens the way to the Underground
//   Caverns (NO4_OPEN) and the camera wobbles a pixel up and down until
//   its count (carrying on from the 9) passes 64: 56 frames. Open, it rests
//   4 px lower.
// - Caverns gates (rooms 7 and 18): shut (four by three solid tiles behind
//   three stone pieces) until the switch is pressed; entering afterwards,
//   the tiles are the open ones and the pieces stand aside.
// - Clock room (room 9; st/no0/clock_room.c): the ram's head at the
//   clock's middle, its two hands showing the play time (the hour hand
//   from the hours unwrapped, as the US game has it), two birdcage doors
//   (the first open from minute 10 to 29 of each hour, the second from 30
//   to 49; changing, a door shrinks and fades, slides 8 px across, swaps
//   its picture, slides back up and grows, 64 frames each), a tick each
//   second and, on the hour, the bell once for each hour (1-12, 64 frames
//   apart). The music stops in the room.
//   Two statues block the ways up: the left stands aside in even minutes,
//   the right once the stopwatch has stopped time; each is put back once
//   Alucard is below y 128 (one entering from above, at either top corner,
//   finds its statue aside). Moving, a statue slides 48 px over 96 frames,
//   pushing Alucard, its gear turning; its two columns of tiles open as it
//   starts and close as it ends.
//   Standing between x 48 and 208 wearing two of the gold and silver
//   rings opens the way down (CEN_OPEN): Alucard is walked off the stone
//   floor and turned to the clock, the room glows white (up 16 a frame
//   past 192, down 4), the birdcages open, the hands spin to six o'clock
//   over 512 frames, the bell rings 13 times and 896 frames later the
//   floor's two stones part, 48 px in 96 frames, the camera trembling.
//   The hands then spin back to the time.
////
// Positions and speeds as the original's, in room pixels (16.16). Where the
// original measures from the screen (the doors: how far they have sunk,
// where their dust and specks start) we do the same with the camera's y.
//
// The doors and the stairway make the original's intense explosion
// (make_intense_explosion: DRA set 5, rising and fading).
// TODO(verify): that those are the calls the original makes intense (the
// cavern's scale-192 puffs among them); the priority of the lever and its
// platform (0x80 assumed);
// that touching (not only hitting) the broken rocks counts, as the
// original's hitFlags do for hitboxState 1.
#include <array>
#include <cstdint>
#include <functional>
#include <vector>

#include "requiem/enemy.h"
#include "requiem/fixed.h"
#include "requiem/room.h"
#include "requiem/water_effects.h"

namespace rq {

struct Player;

// Where the spike room's beam of light stands, right of its switch's x.
constexpr int kBeamMiddle = 0x27;

// What the castle remembers (the original's g_CastleFlags, and the stage's
// own trapdoor flag).
// The upper castle's flags (CastleFlags::upper), by bit.
enum class UpperFlag : uint8_t {
  ChapelName,  // DAI's STAGE_FLAG: the Royal Chapel's name has been shown
  KeepName,    // TOP's STAGE_FLAG: the Castle Keep's name has been shown
  Hippogryph,  // HIPPOGRYPH_DEFEATED (hippogryph.h)
  SavedRichter,     // TIMEATTACK_EVENT_SAVE_RICHTER: Richter has been set free (richter_scene.h)
  KeepLiftLit,      // TOP_LION_LIGHTS bit 0: the Keep's lift has been woken and the lamps lit
  KeepLamps,        // and bits 2-9 (the lamps lit one by one) follow from here
  KeepStairs = KeepLamps + 8,  // TOP_SECRET_STAIRS: the hidden stairway is down
  KeepWall1,        // TOP_SECRET_WALL_1_BROKEN
  KeepWall2,        // TOP_SECRET_WALL_2_BROKEN
  MetMariaHip,      // MET_MARIA_AFTER_HIPPOGRYPH (hip_meeting.h)
  InvertedOpen,     // INVERTED_CASTLE_UNLOCKED, as saves keep it: the talk in the throne room is over
  MineName,         // CHI's STAGE_FLAG: the Abandoned Mine's name has been shown
  CatacombsName,    // CAT's STAGE_FLAG: the Catacombs' name has been shown
  MineSwitch,       // CHI_DEMON_SWITCH: the demon has thrown the switch and its wall has slid away
  MineWall,         // CHI_SECRET_WALL_OPEN: the cracked wall at the foot of the serpent pillar
  MineStairs,       // CHI_LARGE_STEPS_FALLEN: the overhang has come down and made a stair
  MineStep,         // CHI_TINY_STEPS_FALLEN: the little ledge has crumbled
  CryptWall0,       // CAT_LEFT_SECRET_WALL_OPEN: the Catacombs' cracked walls: room 11's,
  CryptWall1,       // CAT_RIGHT_SECRET_WALL_OPEN: room 13's, that held the Cat's Eye Circlet,
  CryptWall2,       // SPIKE_BREAKER_SECRET: and room 27's, behind the Spike Breaker
  SpikesLit,        // CAT_SPIKE_ROOM_LIT: the switch has lit the spike room
  OlroxName,        // NO2's STAGE_FLAG: Olrox's Quarters' name has been shown
  ColosseumName,    // ARE's STAGE_FLAG: and the Colosseum's
  OlroxWall,        // NO2_SECRET_WALL_OPEN: the cracked wall at the end of the hall of bookcases
  OlroxCeiling,     // NO2_SECRET_CEILING_OPEN: the cracked ceiling over the long gallery's spikes
  ColosseumLift,    // ARE_ELEVATOR_ACTIVATED: the switch by the shaft has woken the lift
  ColosseumCeiling, // ARE_SECRET_CEILING_OPEN: the blade masters' cracked ceiling
  ColosseumShutter, // ARE_TO_DAI_SHORTCUT: the shutter door to the Royal Chapel is down
  ArenaLastWord,    // RICHTER_CS_AFTER_M_AND_W: what Alucard says once the arena's two are beaten (arena_scene.h)
  SwordGiven,       // SWORD_FAMILIAR past 0: the sword familiar has given him the weapon (familiar_sword.cpp)
  SwordBack,        // and 4: it has been called again since
  ChannelName,      // the Northern Channel's name has been shown (an original stage)
  MetMariaDai,      // MET_MARIA_IN_DAI: Maria's talk in the Royal Chapel (chapel_meeting.h)
  ChapelShortcut,   // NO2_TO_DAI_SHORTCUT: the statue between Olrox's Quarters and the chapel is broken (chapel_shortcut.cpp)
  LaterEntrance,    // he has come back to the Castle Entrance (np3), so its earlier self (no3) is behind him (Game::entrance_now)
  LibraryName,      // LIB's STAGE_FLAG: the Long Library's name has been shown
  PassageTold,      // he has been told that the Entrance's trapdoor is open (not the original's: Game::tell_of_passage)
};

struct CastleFlags {
  bool cavern = false;        // NO4_TO_NP3_SHORTCUT: the cavern door opened by its lever
  bool heart = false;         // WRP_TO_NP3_SHORTCUT: the heart room's gold door opened
  bool weights = false;       // NO0_TO_NP3_SHORTCUT: the weights moved
  int jewel_steps = 0;        // JEWEL_SWORD_ROOM_STEPS: 1, 2 the rocks broken; 4 the wolf, 8 the bat
  bool jewel_open = false;    // JEWEL_SWORD_ROOM_OPEN
  bool stairway = false;      // DEATH_STAIRWAY_BROKEN
  bool trapdoor = false;      // the stage's g_TrapDoorFlag (forgotten when the stage is left)
  bool lab_name = false;      // NZ0's STAGE_FLAG: the Alchemy Laboratory's name banner has been shown
  bool lab_wall = false;      // NZ0_SECRET_WALL_OPEN
  bool lab_floor = false;     // NZ0_SECRET_FLOOR_OPEN
  bool lab_cannon = false;    // NZ0_CANNON_WALL_SHORTCUT
  bool lab_twins = false;     // the laboratory's twin boss fight has been won (twin_boss.h)
  bool met_maria = false;     // MET_MARIA_IN_NZ0: the laboratory's meeting has played (maria_scene.h)
  bool met_maria_cen = false; // MET_MARIA_IN_CEN: Maria has given the Holy Glasses in the Center (center_chamber.cpp)
  bool np3_twins = false;     // SLO_GAI_RETREATED: the twins' first meeting in the second Castle Entrance is over (twin_boss.h)
  bool no4_open = false;      // NO4_OPEN: Marble Gallery's floor switch has opened the way to the Underground Caverns
  bool cen_open = false;      // CEN_OPEN: the clock room's stone floor has opened the way down to the Center
  bool no0_name = false;      // NO0_STAGE_FLAG: Marble Gallery's name banner has been shown
  bool no1_name = false;      // NO1_STAGE_FLAG: the Outer Wall's name banner has been shown
  bool no1_lift = false;      // NO1_ELEVATOR_ACTIVATED: the Outer Wall's lift has been set going
  bool no1_wall = false;      // NO1_SECRET_WALL_BROKEN: the Outer Wall's cracked wall is open
  bool no1_rising = false;    // the hidden lift has gone down and not yet come back (forgotten when the stage is left)
  int no1_birds = 0;          // NO1_BIRD_CYCLE: how many times the Outer Wall's bird has left its nest (0-8)
  int no1_weather = 0;        // NO1_WEATHER: 0x80 + 0 rain, 1 clear, 2 fog (0: never chosen yet: rain)
  bool lib_shelf = false;     // LIB_BOOKSHELF_SECRET: the Long Library's turning bookcase has given way once
  bool lib_demon = false;     // the Long Library's Lesser Demon has been beaten (lesser_demon.h)
  bool met_librarian = false; // MET_LIBRARIAN: the Master Librarian's first talk has been had (librarian.h)
  uint8_t librarian_drops = 0;  // LIBRARIAN_DROPS: the prizes his chair has given (librarian.h)
  bool inverted_open = false;   // INVERTED_CASTLE_UNLOCKED: the talk in the throne room is over (richter_scene.h)
  bool bought_map = false;      // BOUGHT_CASTLE_MAP: the librarian's castle map (librarian_shop.h)
  bool nz1_lower_wall = false;  // NZ1_LOWER_WALL_OPEN: the Clock Tower's cracked wall in room 3 (clock_tower.cpp)
  bool nz1_upper_wall = false;  // NZ1_UPPER_WALL_OPEN: and the one in room 6
  uint8_t nz1_statue_walls = 0; // NZ1_STATUE_ROOM_BREAKABLE_WALLS: the small walls broken (bit by parameter)
  bool nz1_karasuman = false;   // Karasuman has been beaten (karasuman.h)
  bool nz1_name = false;        // NZ1_STAGE_FLAG: the Clock Tower's name has been shown
  bool no4_name = false;        // NO4_STAGE_FLAG: the Underground Caverns' name has been shown
  bool met_ferryman_1 = false;  // MET_FERRYMAN_1: the Ferryman's talk at the boat lifts (ferry.cpp)
  bool met_ferryman_2 = false;  // MET_FERRYMAN_2: and at the gate
  bool ferry_gate = false;      // FERRYMAN_GATE_OPEN: the boat has raised the gate in the caverns' room 23
  int no4_water = 0;            // NO4_WATER_BLOCKED: the caverns' leak stopped (1), its alcove filling (2), full (3) (cavern_works.cpp)
  bool no4_floor = false;       // NO4_SECRET_FLOOR_OPEN: the caverns' crystal floor
  bool no4_wall = false;        // NO4_SECRET_WALL_OPEN: and cracked wall
  bool scylla = false;          // SCYLLA_DEFEATED (scylla.h)
  bool scylla_wyrm = false;     // SCYLLA_WYRM_DEFEATED: and the Wyrm before her
  int no4_bridge = 0;           // NO4_SKELETON_APE_AND_BRIDGE: the block pushed (1), the wooden bridge gone (3)
  bool dream_name = false;      // DRE's STAGE_FLAG: the Nightmare's name has been shown
  bool succubus_talk = false;   // SUCCUBUS_CS: the Succubus's last talk has been had (succubus.h)
  // The Royal Chapel's, the Castle Keep's and their bosses' flags, a bit each
  // (UpperFlag), saved as one number.
  uint64_t upper = 0;
  uint8_t warps = 0;  // WRP_UNLOCKS: the warp rooms he has been in, a bit each (warp_room.h)
  bool has(UpperFlag f) const { return (upper >> unsigned(f)) & 1; }
  void set(UpperFlag f, bool on = true) {
    if (on) upper |= uint64_t(1) << unsigned(f);
    else upper &= ~(uint64_t(1) << unsigned(f));
  }
  uint32_t bits() const {
    return uint32_t(cavern) | uint32_t(heart) << 1 | uint32_t(weights) << 2 | uint32_t(jewel_steps) << 3 | uint32_t(lib_demon) << 7 |
           uint32_t(jewel_open) << 8 | uint32_t(stairway) << 9 | uint32_t(trapdoor) << 10 | uint32_t(lab_name) << 11 |
           uint32_t(lab_wall) << 12 | uint32_t(lab_floor) << 13 | uint32_t(lab_cannon) << 14 |
           uint32_t(lab_twins) << 15 | uint32_t(met_maria) << 16 | uint32_t(np3_twins) << 17 |
           uint32_t(no4_open) << 18 | uint32_t(cen_open) << 19 | uint32_t(no0_name) << 20 |
           uint32_t(no1_name) << 21 | uint32_t(no1_lift) << 22 | uint32_t(no1_wall) << 23 |
           uint32_t(no1_rising) << 24 | uint32_t(no1_birds & 0xF) << 25 | uint32_t(no1_weather & 3) << 29 |
           uint32_t(lib_shelf) << 31;
  }
};

struct Mechanism;
// A chapel bell's rope as it hangs this frame: its edges, two points a
// piece from the top, and where the bell hangs from, turned how far.
struct BellShape {
  struct Point { int x = 0, y = 0; };
  std::vector<Point> edge;
  int end_x = 0, end_y = 0, turn = 0, length = 0;
};
BellShape bell_shape(const Mechanism& m);

struct Mechanism {
  enum class Kind : uint8_t {
    Lever, Platform, CavernDoor, HeartSwitch, HeartDoor, WeightsSwitch, SmallWeight, TallWeight, Trapdoor,
    RockLeft, RockRight, JewelDoor, Stairway, FallingPiece, FallingRock, FallingRock2,
    // The Alchemy Laboratory (decomp: st/nz0/e_nz0_room2.c, e_puzzle.c).
    LabButton, LabSpikes, PuzzleButton, PuzzleSpikes, MovableBox, SecretWall, SecretFloor,
    CannonLever, Cannon, CannonMount, CannonShot, CannonWall,
    ElevButton, Elevator2, CallButton, Elevator,
    // Marble Gallery (decomp: st/no0/42A34.c).
    Pendulum, ClockTick, CavernSwitch, CavernGate,
    // Its clock room (decomp: st/no0/clock_room.c, st/clock_room_entities.h).
    ClockRoom, ClockHand, Birdcage, Statue, StatueGear, StoneDoor, ClockFlash,
    // The lift between Marble Gallery and the Center (decomp: st/no0 and
    // st/cen e_elevator.c): its cage and the pulleys it hangs from.
    Lift, LiftPiece,
    // The Outer Wall's lift (decomp: st/no1 unk_3B5E0.c, unk_38F50.c,
    // unk_39184.c, unk_40E98.c): its cage, the doors at its three floors,
    // the lever that sets it going (its base and handle), the gears that
    // turn once it does, and the notice shown then.
    OwLift, OwLiftDoor, OwLiftLever, OwLiftHandle, OwLiftGear, OwLiftNotice,
    // A wall that only mist passes (decomp: st/e_mist_door.h): struck, it
    // says so, once while the room is.
    MistDoor,
    // The Outer Wall's cracked wall (decomp: st/no1/e_secrets.c): the wall,
    // the two blocks that take its hits, the chips and stones it throws,
    // and the lift hidden behind it.
    OwWall, OwWallPiece, OwChip, OwStone, OwSecretLift,
    // A chair Alucard can sit in (decomp: st/e_chair.h), and the Outer
    // Wall's tables and chairs drawn by the save room (st/no1/unk_39028.c).
    Chair, OwFurniture,
    // A stretch of the Outer Wall's tower wall (st/no1/unk_3FA34.c) that a
    // floor switch would open; that switch isn't placed in this version's
    // rooms, so it puts its shut tiles in.
    OwTowerTiles,
    // The pictures over the background of the stages that keep a list of
    // their own (st/e_room_bg.h), each a row of it by its parameter: the
    // Outer Wall's hanging skeleton, stone tiles, rain on the walls, the mist
    // door's grille and the like; the Long Library's; the Clock Tower's.
    // `hand` says whose list.
    StageBlock,
    // The mouse by the Doppelganger's exit (st/no1/e_mouse.c).
    OwMouse,
    // The bird's nest at the foot of the Outer Wall, the bird that comes
    // home to it and, once the chicks are grown, the two that fly off
    // (st/no1/unk_381E8.c).
    OwNest,
    OwBird,
    OwFledgling,
    // The spyglass at the foot of the wall and the fish seen through it
    // (st/no1/unk_3A290.c).
    OwSpyglass,
    OwFish,
    // The Outer Wall's sky where the wall opens onto it, and its weather:
    // rain, a clear night or fog (st/no1/unk_36490.c). Pictures only.
    OwSky,
    OwWeather,
    // The Long Library's turning bookcases (library_shelf.h).
    LibShelf,
    // The Clock Tower's machinery (clock_tower.cpp): its gears, the wall
    // gears and the secret door they open, and the bone pendulums.
    CtConveyor, CtLargeGear, CtSmallGear, CtUprightGear, CtWallGear, CtSecretDoor,
    CtPendulum, CtPendulumLink, CtPendulumWeight,
    // Its cracked walls: two that take three hits (rooms 3 and 6), and four
    // small ones that break at once and leave an item.
    CtWall, CtSmallWall,
    // The bridge's sections (room 10), that fall once stood on.
    CtBridge,
    // Pictures only: the gears turning far behind (a wall of 128 px
    // squares), and the blue over its pools.
    CtBgGears, CtWater,
    // Pictures only: the clouds rolling past behind the tower (screen
    // columns of four strips, swaying), with the faint moon.
    CtClouds,
    // Maria's chamber in the Center (center_chamber.cpp): the platform that
    // rises into it, the stone it stands on, Maria, and the dark over it.
    ChamberPlatform, ChamberBase, ChamberMaria, ChamberDark,
    // The Underground Caverns' ferry (ferry.cpp): the Ferryman's boat (he
    // rows it; his picture goes with it), the gate it raises, the two boat
    // lifts and the chains and gears that turn as they climb.
    FerryBoat, FerryGate, BoatLift, BoatLiftChains,
    // The caverns' other moving parts (cavern_works.cpp): the box that stops
    // the leak and the alcove it floods, ice platforms, falling water's
    // drag, ice that breaks underfoot, the crystal floor and cracked wall,
    // the wooden bridge's block, floor and bridge, a rock in front of the
    // background, and the pieces they throw.
    CvBox, CvLeak, CvIce, CvStream, CvThinIce, CvCrystal, CvWall, CvBlock, CvTrapFloor, CvBridge, CvCaveFront,
    CvGlint, CvStone, CvPlank,
    // The Royal Chapel's (chapel_works.cpp): the towers' bells, and the
    // gargoyle statues' tongues and blocks (pictures only); and pictures
    // only: the castle's walls seen beyond the towers, and the shade under
    // the long staircase.
    ChBell, ChGargoyle, ChWall1, ChWall2, ChStairShade,
    // The Castle Keep's (keep_works.cpp): the lamp shaft's lift and the two
    // that ride without rest, the lion lamps and their lights, the hidden
    // stairway's switch, the cover knocked off it, the ceiling's trapdoor and
    // the stairway's pieces, and the two cracked walls.
    KpLift, KpTriLift, KpLamp, KpLampLight, KpSwitch, KpCover, KpTrapdoor, KpStairs, KpWall,
    // The Abandoned Mine's (mine_works.cpp): the switch only the demon
    // familiar can throw and the wall it slides away, the cracked wall and
    // the stones it is made of, the overhang that falls to make a stair and
    // the ledge that crumbles.
    MnSwitch, MnSwitchWall, MnWall, MnStone, MnStairs, MnStep,
    // The Catacombs' (catacombs_works.cpp): the cracked walls, the two halves
    // of each that take its hits and the bricks they throw, the lifts, the
    // coffins and their pieces, and the switch that lights the spike room.
    CbWall, CbHalf, CbBrick, CbLift, CbCoffin, CbCoffinPiece, CbLight,
    // Olrox's Quarters' (olrox_works.cpp): the cracked wall and ceiling, the
    // chips and slabs they throw and those lying beyond the wall, and the
    // prisoners; and pictures only: the far bookcases, the fountain's
    // running water, the balcony before the path, the night outside, the street of houses,
    // the glow of the moon, and the flames on the torches along the path.
    OxWall, OxCeiling, OxRubble, OxChip, OxSlab, OxPrisoner, OxShelves, OxFountain, OxBalcony, OxNight, OxHouses, OxMoon,
    OxFlame,
    // The Colosseum's (colosseum_works.cpp): its lift, the switch that wakes
    // it and the gates by its shaft, the shutter door to the chapel and its
    // switch, the cracked ceiling; and pictures only: the background's
    // blocks, the broken doorways, the fountain, the arena's torches and gates.
    ArLift, ArLiftSwitch, ArLiftGate, ArShutter, ArShutterSwitch, ArCeiling, ArBlock, ArRubble, ArFountain, ArTorch,
    ArGate, ArGateGear, ArGateBase,
    // The Royal Chapel's short cut to Olrox's Quarters (chapel_shortcut.cpp):
    // the block that closes it, the ledge that juts from the block (no
    // picture of its own) and the statue that holds the block up.
    ShBlock, ShLedge, ShStatue,
  };
  Kind kind = Kind::Lever;
  int object = -1;              // the room object it came from (-1: thrown out by another)
  bool gone = false;
  fx x = 0, y = 0, vx = 0, vy = 0;
  int step = 0, timer = 0, count = 0;
  int frame = 0;                // its picture in the stage's set 1 (0: none)
  int pose = 0, pose_timer = 0;
  int rotate = 0;               // 4096 a turn
  bool rotating = false;
  int scale = 0x100;
  int shade = 0x80;             // its picture's brightness (the original's opacity; 0x80 as is)
  bool facing_left = false;     // the original's facingLeft (the set is stored facing left)
  int z = 0x80;                 // draw priority
  int params = 0;
  int picture = 0;              // a tile picture (the falling stairway piece)
  // Hits: a box (half sizes) that takes attacks (state 2) or notes being
  // touched (state 1); what happened since its last update.
  int hit_state = 0, half_w = 0, half_h = 0;
  int hp = 0, immune = 0;
  bool hit = false, touched = false;
  bool pressing = false;  // an elevator button on its way in
  bool dead = false;            // its HP ran out (the original's FLAG_DEAD)
  // Standing on it (GetPlayerCollisionWith): the box's half sizes, whether
  // its sides and underside are solid too, and whether Alucard stood on it.
  int solid_w = 0, solid_h = 0;
  int solid_dx = 0;             // the standing box's centre right of x (the Clock Tower's gear rims)
  bool solid_block = false;
  bool stood_on = false;
  fx prev_x = 0;                // where it was (the platform carries him by the difference)
  int specks_at = -1;           // a door's 64 specks start here in Mechanisms::specks (-1: none)
  int slot = -1;                // the room object's slot (a floor button drives the spikes in the next)
  int rest_y = 0;               // where it rests (room px)
  bool down = false;            // the floor spikes lowered
  int set = 0, palette = 0, blend = 0;  // a background block's picture set (0x8000 | n the stage's, n DRA's), palette, blend
  int pic = 0;                  // a frame of <stage>_lab (the laboratory's pictures), drawn with its own palette
  int pic_dx = 0, pic_dy = 0;   // where its picture's corner is (0, 0: centred)
  bool pic_set = false;         // pic_dx/pic_dy given
  int pic_pivot_dy = 0;         // it turns (`rotate`) about the point this far below (x, y)
  int home_x = 0;               // where it settles (room px; the Outer Wall's bird)
  int solid_dy = 0;             // the standing box's centre below (x, y) (the elevators: 68)
  int ropes = 0;                // rope pieces drawn above it (the elevators)
  int shadow_dy = 0;            // a dark see-through copy of its picture drawn this far below it first (0: none)
  // The clock room: a hand's place on the dial (3600 a turn) and the spin
  // it is making (from, by how much); a birdcage door's state and the one
  // it shows.
  int hand = 0, hand_from = 0, hand_turn = 0;
  bool open = false, shown_open = false;
  // The clock itself: the step within its opening, bells still to ring and
  // the frames to the next, whether time stood still last frame.
  int sub = 0, bells = 0, bell_gap = 0;
  bool was_stopped = false;
  // The lift: its way out from here (1 down, -1 up; count) and where it
  // stops (rest_y), its doors' animation (pose, pose_timer, frame).
  // The Outer Wall's lift: the floor it is at and the one it is going to
  // (0 the lowest), whether a door called it (it goes without him), and
  // where its box is from (x, y) (the lever's moves as it turns).
  int floor = 0, goal = 0;
  int raised = 0, sunk = 0;     // that lift's grate: how far its upper part is up and its lower part down, px (a picture)
  int wave_wait = 0;            // the ferry: frames until its next bow wave
  bool called = false;
  int box_dx = 0, box_dy = 0;
  // The ferry (ferry.cpp). The boat: its push along (16.16, the original's
  // accelerationX: below 0 while the oars pull), the Ferryman's picture,
  // whether a lift holds it this frame and where (lift_x, lift_y, room px),
  // whether Alucard was aboard last frame. A lift: the point it hangs from
  // (lift_x, lift_y), its swing (16.16 of the 4096 circle; its speed and
  // pull), whether it is swinging, its floor open, frames it ignores him
  // after he steps off, its rattle's count. The chains: which way they turn
  // (1, -1; 0 still); their links' phase is `count` (0-15).
  fx pull = 0;
  int oar_frame = 0;
  bool lifted = false, aboard = false;
  int lift_x = 0, lift_y = 0;
  int swing = 0, swing_v = 0, swing_a = 0;
  bool swinging = false, floor_open = false;
  int ignore = 0, turning = 0, rattle = 0;
  Rect box() const {
    return Rect{fx_floor(x) + box_dx - half_w, fx_floor(y) + box_dy - half_h, half_w * 2, half_h * 2};
  }
};

// A blue speck thrown from a door as it sinks (DoorCascadePhysics).
// The mine's falling rock throws two more kinds: dust, that drifts left as
// it falls, and pebbles, that drop straight and are soon gone; the
// Catacombs' walls chips, that fall under half its weight; the cracked
// ceiling of Olrox's Quarters sparks, that live half a second.
struct DoorSpeck {
  bool alive = false;
  fx x = 0, y = 0, vx = 0, vy = 0;
  int z = 0;
  enum Kind : uint8_t { Door, Dust, Pebble, Chip, Spark } kind = Door;
  uint8_t size = 1, life = 0;
};

// A picture on four corners (0 1 / 2 3, room px): piece `piece` of the
// stage's ferry pictures (<stage>_ferry, frame piece + 1), drawn at
// priority z.
struct MechQuad { int x[4] = {}, y[4] = {}; int piece = 0, z = 0; };
// The ferry's quads (a lift's hangers and cradle, the chains and gears):
// how many it wrote to `out`.
int ferry_quads(const Mechanism& m, MechQuad* out, int max);

// A box that hurts Alucard on contact this frame (the floor spikes).
struct Hazard { Rect box; int attack = 0, element = 0; };

class Mechanisms {
 public:
  std::vector<Mechanism> list;
  std::vector<DoorSpeck> specks;
  std::vector<Hazard> hazards;
  // The box puzzle's state, kept while the stage is (the original's static
  // D_80180EB4 and the spikes' heights, D_801CB738): which spikes are down
  // (bits by the spikes' parameter) and how far each stands up (0..28).
  int shake = 0;            // frames of camera shake asked for this frame (ShakeCamera)
  int cam_dy = 0;           // the camera nudged this many px down this frame (g_cameraOffsetY)
  int cam_x = 0;            // the original screen's left, room px (set by the game before update)
  // The elevators: the shaft's chosen floor (1-3, kept while the stage is;
  // 0: none yet), room 18's call (its button down), where the blood skeleton
  // on that button stands (set by the game each frame), and the buttons
  // pressed this frame (up and down choose the shaft's floor).
  int elevator_target = 0;
  bool call_elevator = false;
  int rider_x = -100000;
  uint16_t pressed = 0;
  bool cannon_fired = false;  // the lever has stopped: the cannon fires (D_80180ED0)
  int puzzle_bits = 0;
  int puzzle_raised[3] = {0, 0, 0};
  // The Clock Tower's wall gears, kept while the stage is (the original's
  // statics D_us_80180FD0, D_us_801C1680): which point the right way (bit
  // by parameter; all four open the secret door) and each one's turn.
  int ct_gears = 0;
  int ct_gear_turn[4] = {0, 0, 0, 0};
  // Where the Colosseum's lift is bound (0 the top, 2 the bottom) and where
  // it stands (its upper room's px), kept while the stage is.
  int arena_lift_stop = 1, arena_lift_y = 385;
  int arena_gates = 0;     // the arena's: 0 up, 1 to be shut, 2 to be opened again
  // The fountain's water turns to blood once he comes to it: how far (0-31).
  int reddened = 0;
  int olrox_dust = 0;  // frames the cracked wall's rubble is still falling (it falls beyond the wall as well)
  int ct_bridge = 0;  // the bridge's sections fallen (bit by section; the original's D_us_80180EDC)
  // The clock room. Set by the game before update: the play time (frames),
  // both accessories a gold or silver ring, the stopwatch holding time.
  // Asked of the game: Alucard's buttons while it walks him (pad_active),
  // no music, a white glow over the screen (0-255). Which statue stands
  // aside (0 the right, 1 the left; the original's g_Statues).
  uint32_t play_frames = 0;
  bool rings = false, time_stopped = false;
  uint16_t pad = 0;
  bool pad_active = false, hush = false;
  int flash = 0;
  bool statue_aside[2] = {false, false};
  // A pack's "trapdoor_open": the Castle Entrance's trapdoor is open from
  // the start, whichever way Alucard comes (kept across rooms; not the
  // original's). It waits for him to have come in: shoved through the castle
  // door at the start of a game he comes to rest right on it, and it gives
  // way once he has stepped off.
  bool trapdoor_open = false;
  // The same, but only once the Soul of Bat is his ("trapdoor_open":
  // "soul_of_bat"), so that he can always fly out again; until then the
  // original's rule stands.
  bool trapdoor_for_bat = false;
  bool can_be_bat = false;  // the relic is his, switched on or not
  bool shoved_in = false;  // he is being pushed through the castle door
  // The Outer Wall's hidden lift was carrying Alucard on the last frame (kept
  // across the room change, so the next room's lift picks him up).
  bool lift_rider = false;
  // While that lift's way through the floor is open and Alucard is in line
  // with it: the rows (room px, bottom not counted) in which the room's tiles
  // hide him. Above the floor, or below the ceiling, he is in front of them
  // as everywhere. top == bottom: none.
  struct Rows { int top = 0, bottom = 0; };
  Rows rows_hiding(const Player& p) const;
  // A message box asked for this frame (0: none; 1: the mist door's; 2: the caverns' bridge's).
  int message = 0;
  // The ferry (ferry.cpp). Set by the game: the cutscene's flags (bit 7:
  // the Ferryman has had his say) and whether the Merman Statue is on.
  // Asked of it: the Ferryman's talk to start this frame (the boat's
  // parameter; -1 none), and the enemies held still while he talks.
  uint32_t cutscene_flags = 0;
  bool merman_statue = false;
  int ferry_talk = -1;
  std::vector<WaterMark> water_marks;  // the boat's splashes and bow waves this frame
  bool hold_enemies = false;
  // The caverns' bridges (cavern_works.cpp). Set by the game: a Skeleton
  // Ape's barrel bursting, and where. Asked of it: an ape to drop in.
  bool barrel_burst = false;
  int barrel_x = 0, barrel_y = 0;
  bool call_ape = false;
  int ape_x = 0, ape_y = 0;
  // How far the water in the caverns' alcove has risen (0-64 px).
  int alcove_water(const CastleFlags& f) const;
  bool leaking() const;  // and whether the leak that would fill it still runs
  // Maria's chamber (center_chamber.cpp). Asked of the game: her talk to
  // start this frame, flags to raise for the script, the Holy Glasses to
  // give, and the bottom of the camera's area (room px; 0 no change).
  bool chamber_talk = false, chamber_gift = false;
  uint32_t chamber_flags = 0;
  int chamber_bottom = 0;
  // Things they make this frame: sounds, explosions and item drops.
  std::vector<int> sounds;
  std::vector<Enemy> spawned;
  // The stage's item table (PrizeDrops): what a broken wall leaves.
  std::vector<int> prizes;
  // The Keep's lamp shaft lift's room y: the lamp lights catch as it passes
  // (0 once it rests at the top; 0 in rooms without it).
  // The palette state of each group of the lamp shaft's tiles (ShadeTiles::group; -1: their own).
  std::array<int, 8> keep_tile_looks(const Room& room, const CastleFlags& f) const;
  int keep_lift_y = 0;

  // Looking through the Outer Wall's spyglass: the view, drawn over the
  // screen (render.cpp), and Alucard hidden and the pause menu shut while
  // it is up.
  struct SpyglassView {
    int phase = 0;        // 0 none; 1 darkening; 2 the view; 3 shutting; 4 parting
    int dark = 0;         // the screen darkening (0-0xF4)
    int rim = 0, lens = 0;  // the eyepiece's rim and lens brightening (0-0x30, 0-0x20)
    int distance = 0;     // how far off the sea is (0xB80 down to 0x380)
    int shut = 0;         // the eyepiece closing (0-0x40)
    int part = 0;         // the black halves drawing apart (0-0x88)
    int ticks = 0, drift = 0;  // frames the view has been up; the boat's way left, px
    bool ship = false;    // the ferryman's boat on the sea
    bool clear = false;   // clear weather (the view's colours)
  } spyglass;
  bool hide_player = false, no_pause = false;
  // The Outer Wall's weather (one per room, whichever object comes first):
  // which (-1 none here; 0 rain, 1 clear, 2 fog), the sky object the rain
  // keeps to (its parameter), the rain's streaks and the fog's drift. It
  // only makes pictures, so it has its own random numbers and leaves the
  // game's alone.
  struct Weather {
    struct Streak { fx x = 0, y = 0, vx = 0, vy = 0; int dx = 0, dy = 0; };
    int kind = -1;
    int sky = -1;  // its parameter; -1 none yet
    std::vector<Streak> rain;
    int fog_x[5] = {}, fog_y[5] = {};
    int tick = 0;
    int ticks = 0;  // frames the sky has been out: its ripples and sway
    uint32_t seed = 0x2545F491u;
    int next() { seed = seed * 1103515245u + 12345u; return int(seed >> 16) & 0x7FFF; }
  } weather;
  // The colour program and the colour behind everything for a weather (no1_weather).
  struct SkyLook { int program = 0; uint8_t r = 0, g = 0, b = 0; };
  static SkyLook sky_look(int no1_weather);
  // The stretches of the room where a sky object (by its parameter) is open
  // to the sky, for scenery's camera (Game::scenery_x): from, to, both within.
  static constexpr int SKY_NO_END = 0x7000;
  struct SkyStretch { int from = 0, to = 0; };
  static std::vector<SkyStretch> open_sky(int params, int sx, int sy);
  // Another game: nothing of the last one, but for what the packs asked for.
  void new_game() {
    Mechanisms fresh;
    fresh.trapdoor_open = trapdoor_open;
    fresh.trapdoor_for_bat = trapdoor_for_bat;
    *this = std::move(fresh);
  }
  void clear() {
    list.clear(); specks.clear(); sounds.clear(); spawned.clear(); hazards.clear();
    keep_lift_y = 0;
    reddened = 0;
    pad_active = hush = false;
    spyglass = SpyglassView{};
    hide_player = no_pause = false;
    weather = Weather{};
    flash = 0;
  }
  // A room object, if it's one of these: true when it was taken.
  bool spawn(const Room::Object& o, int index, Room& room, const Player& p, int cam_y, const CastleFlags& f);
  // One frame, after the player: the rules, then the solids they put in the
  // room for the next frame's collision. `random` returns 0-255 (Random()).
  void update(Room& room, Player& p, int cam_y, CastleFlags& f, uint32_t frame,
              const std::function<int()>& random);
  // The player's attack (damage, frames before it can hit the same thing
  // again) or a fireball landing on what takes hits; his body touching.
  void attack(const Rect& box, int damage, int invincible);
  void touch(const Rect& hurtbox);
  // What the Catacombs' walls and coffins gave up this frame: the stage's
  // prize `prize` for the room object it was hidden in, or (-1) a Blood Skeleton.
  struct Find { int prize = 0, x = 0, y = 0, object = -1; };
  std::vector<Find> finds;
  // The demon familiar's push (hit effect 7), which alone throws the mine's switch.
  void demon_push(const Rect& box);
  // Puts the solids into the room's collision (Room::solids).
  void write_solids(Room& room) const;
  uint32_t hash() const;

 private:
  // The Outer Wall's lift and its parts (outer_wall_lift.cpp).
  void spawn_outer_wall(Mechanism& m, const Room::Object& o, Room& room, const CastleFlags& f);
  void update_outer_wall(Mechanism& m, bool hit, Room& room, Player& p, CastleFlags& f,
                         const std::function<int()>& random);
  // Its cracked wall and hidden lift (outer_wall_secret.cpp).
  void spawn_outer_wall_secret(Mechanism& m, Room& room, const Player& p, const CastleFlags& f);
  void update_outer_wall_secret(Mechanism& m, bool hit, Room& room, Player& p, int cam_y, CastleFlags& f,
                                const std::function<int()>& random, std::vector<Mechanism>& made);
  // Its small living things (outer_wall_ambient.cpp).
  void spawn_outer_wall_ambient(Mechanism& m, const CastleFlags& f);
  void update_outer_wall_ambient(Mechanism& m, bool touched, Player& p, int cam_y, CastleFlags& f,
                                 const std::function<int()>& random, std::vector<Mechanism>& made);
  void update_weather(Mechanism& m);
  void update_spyglass(Mechanism& m, bool touched, const Player& p, const CastleFlags& f,
                       const std::function<int()>& random, std::vector<Mechanism>& made);
  // The clock room's piece of a kind and number, from the same object.
  Mechanism* clock_part(int object, Mechanism::Kind kind, int n);
  void update_clock(Mechanism& m, Player& p, int cam_y, CastleFlags& f, uint32_t frame, bool meeting);
  void update_lib_shelf(Mechanism& m, Player& p, CastleFlags& f, uint32_t frame);
  // The Clock Tower's machinery (clock_tower.cpp); m is list[i].
  bool spawn_clock_tower(Mechanism& m, const Room::Object& o, Room& room, const CastleFlags& f);
  void update_clock_tower(size_t i, bool hit, Room& room, Player& p, CastleFlags& f, const std::function<int()>& random);
  // Maria's chamber in the Center (center_chamber.cpp).
  void spawn_chamber(Mechanism& m, Room& room, const CastleFlags& f);
  void update_chamber(Mechanism& m, Player& p, int cam_y, uint32_t frame);
  // The Underground Caverns' ferry (ferry.cpp). The boats run after every
  // other mechanism, as the original's boat comes after the lifts in its
  // slots.
  bool spawn_ferry(Mechanism& m, Room& room, const Player& p, const CastleFlags& f);
  void update_ferry(Mechanism& m, Room& room, Player& p, CastleFlags& f);
  void update_boat(Mechanism& m, Player& p, CastleFlags& f);
  // The caverns' other moving parts (cavern_works.cpp).
  bool spawn_caverns(Mechanism& m, Room& room, const CastleFlags& f);
  void update_caverns(Mechanism& m, bool hit, Room& room, Player& p, int cam_y, CastleFlags& f,
                      const std::function<int()>& random, std::vector<Mechanism>& made);
  Mechanism* ferry_part(Mechanism::Kind kind, int params);
  // The Royal Chapel's moving parts (chapel_works.cpp).
  bool spawn_chapel(Mechanism& m, const Room::Object& o, Room& room);
  void update_chapel(Mechanism& m, Player& p, int cam_y);
  // Its short cut to Olrox's Quarters (chapel_shortcut.cpp).
  bool spawn_shortcut(const Room::Object& o, int index, const CastleFlags& f);
  void update_shortcut(Mechanism& m, const Room& room, const Player& p, CastleFlags& f, uint32_t frame);
  // The Castle Keep's (keep_works.cpp).
  bool spawn_keep(Mechanism& m, Room& room, const CastleFlags& f);
  void update_keep(Mechanism& m, bool hit, Room& room, Player& p, int cam_y, CastleFlags& f,
                   std::vector<Mechanism>& made);
  // The Abandoned Mine's (mine_works.cpp).
  bool spawn_mine(Mechanism& m, Room& room, const CastleFlags& f);
  void update_mine(Mechanism& m, bool hit, Room& room, Player& p, int cam_y, CastleFlags& f,
                   const std::function<int()>& random, std::vector<Mechanism>& made);
  void throw_dust(int count, int x, int y, int spread_x, int spread_y);
  // The Catacombs' (catacombs_works.cpp).
  bool spawn_catacombs(Mechanism& m, Room& room, const CastleFlags& f);
  void update_catacombs(Mechanism& m, bool hit, Room& room, Player& p, int cam_y, CastleFlags& f,
                        const std::function<int()>& random, std::vector<Mechanism>& made);
  void chip_wall(const Mechanism& wall);
  // Olrox's Quarters' and the Colosseum's (olrox_works.cpp, colosseum_works.cpp):
  // spawn_* take a room object of theirs (true when it was one).
  bool spawn_olrox(const Room::Object& o, int index, Room& room, const CastleFlags& f);
  void update_olrox(Mechanism& m, bool hit, Room& room, const Player& p, int cam_y, CastleFlags& f,
                    const std::function<int()>& random, std::vector<Mechanism>& made);
  bool spawn_colosseum(const Room::Object& o, int index, Room& room, const CastleFlags& f);
  void update_colosseum(Mechanism& m, bool hit, Room& room, Player& p, int cam_y, CastleFlags& f, uint32_t frame,
                        const std::function<int()>& random);
  void hold_specks(Mechanism& m, int z);  // a door's own specks, none thrown yet
  void throw_speck(const Mechanism& m, int cam_y, const std::function<int()>& random);
};

}  // namespace rq
