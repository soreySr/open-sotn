// The Castle Entrance's mechanisms; see castle_mechanisms.h.
#include "requiem/anim_pairs.h"
#include "requiem/game_tables.h"
#include "requiem/castle_mechanisms.h"
#include "requiem/library_shelf.h"

#include <algorithm>
#include <string>

#include "requiem/collision.h"
#include "requiem/input.h"
#include "requiem/player.h"
#include "requiem/sfx_ids.h"
#include "requiem/trig.h"

namespace rq {

namespace {

using Kind = Mechanism::Kind;

// The cannon's lever: how far below its middle the point it turns about lies
// (4 px up from its lower end, in the middle of its foot), and how far it tips.
constexpr int kLeverFoot = 16, kLeverTips = 0xC0;  // 17 degrees
// The weights by the Marble Gallery's door: where they hang before the switch
// is pressed, and where each comes to rest. The later Entrance's own list has
// the small one somewhere else, and the original moves it here as it appears;
// everything else about them (the tiles, the stops) goes by these places.
constexpr struct { int x, up, rest; } kSmallWeight{416, 64, 175}, kTallWeight{384, 112, -16};
constexpr int kItemDrop = 0x80;          // make_drop: equipment from 0x80
constexpr int ITEM_POT_ROAST = 0x43, ITEM_TURKEY = 0x45;
constexpr int kSpecks = 64;              // each door's prims

// Background blocks of the stages that list their own: rows of 10
// halfwords (picture set, depth, the set's texture page shift, palette, draw
// flags, blend, flags, where its animation is), and the animations they
// point into.
const GameTable<uint16_t> kOwBgRows("no1.bg_blocks", 120);
const GameTable<uint8_t> kOwBgAnims("no1.bg_block_anims", 52);
const GameTable<uint16_t> kLibBgRows("lib.bg_blocks", 80);
const GameTable<uint8_t> kLibBgAnims("lib.bg_block_anims", 48);
const GameTable<uint16_t> kCtBgRows("nz1.bg_blocks", 60);
const GameTable<uint8_t> kCtBgAnims("nz1.bg_block_anims", 24);
struct BlockList {
  const char* stage;
  const GameTable<uint16_t>& rows;
  const GameTable<uint8_t>& anims;
  static constexpr int kRow = 10;
  int count() const { return int(rows.size()) / kRow; }
  int at(int row, int column) const { return rows[size_t(row * kRow + column)]; }
  uint32_t address(int row) const { return uint32_t(at(row, 8)) | uint32_t(at(row, 9)) << 16; }
  // The row's animation; null where it leads outside the list (they start
  // where the lowest address points).
  const uint8_t* anim(int row) const {
    uint32_t first = address(0);
    for (int r = 1; r < count(); ++r) first = std::min(first, address(r));
    const uint32_t skip = address(row) - first;
    return rows.loaded() && anims.loaded() && skip < anims.size() ? anims.data() + skip : nullptr;
  }
};
const BlockList kBlockLists[] = {{"no1", kOwBgRows, kOwBgAnims}, {"lib", kLibBgRows, kLibBgAnims}, {"nz1", kCtBgRows, kCtBgAnims}};
const BlockList* block_list(const std::string& stage) {
  for (const BlockList& l : kBlockLists)
    if (stage == l.stage) return &l;
  return nullptr;
}

// The Outer Wall's furniture pictures: each one's depth and shade.
const GameTable<uint16_t> kFurnitureZ("no1.furniture_z", 10);
const GameTable<uint16_t> kFurnitureShade("no1.furniture_shade", 10);

// The trapdoor swinging open (trapdoor_anim): frames to hold, picture.
const GameTable<uint8_t> kTrapdoorOpens("castle_mechanisms.trapdoor_opens", 10);
// The merman rocks' flying pieces (newRockParams), three per hit.
constexpr int kRockPieces[2][3] = {{1, 2, 1}, {2, 1, 0}};
// How far below a flying piece its feet are (rockYOffsets).
constexpr int kRockFeet[4] = {12, 6, 7, 0};

int animate(Mechanism& m, const uint8_t* f) { return play_pairs(m.pose, m.pose_timer, m.frame, f); }

// The lift's doors (duration, picture pairs): shutting as it sets off,
// opening where it stops.
const GameTable<uint8_t> kLiftShuts("no0.lift_shuts", 22);
const GameTable<uint8_t> kLiftOpens("no0.lift_opens", 22);

constexpr int kLiftRoof = 24;

// The clock room's pieces (clock_room_entities.h): the birdcage doors'
// x (2) and y (2) in the room; each statue's distance from the clock,
// blocking (right, left) then aside (right, left); the gears' (right,
// left); the floor stones', shut (left, right) then parted.
const GameTable<int16_t> kClockPlaces("no0.clock_places", 14);
int cage_at(int n, int axis) { return kClockPlaces[size_t(axis * 2 + n)]; }
int statue_at(int n, bool aside) { return kClockPlaces[size_t(4 + (aside ? 2 : 0) + n)]; }
int gear_at(int n) { return kClockPlaces[size_t(8 + n)]; }
int stone_at(int n, bool open) { return kClockPlaces[size_t(10 + (open ? 2 : 0) + n)]; }

// The play time as the original's status timer counts it.
struct ClockTime { int hours, minutes, seconds, frames; };
ClockTime clock_time(uint32_t f) {
  return ClockTime{int(f / 216000), int(f / 3600 % 60), int(f / 60 % 60), int(f % 60)};
}
// A place on the dial (3600 a turn) as a turn of 4096.
int dial_turn(int hand) { return ((hand % 3600 + 3600) % 3600) * 4096 / 3600; }

bool on_box(const Player& p, const Mechanism& m) {
  if (!m.solid_w || !p.contact.ground) return false;
  const int feet = fx_floor(p.y) + sensors::FEET, top = fx_floor(m.y) + m.solid_dy - m.solid_h;
  return feet >= top - 2 && feet <= top + 2 && std::abs(fx_floor(p.x) - fx_floor(m.x)) <= m.solid_w + 4;
}

// The shared explosion, and the doors' and stairway's intense one.
Enemy explosion(int x, int y, int params, int z, int scale = 0x100) {
  Enemy e = make_explosion(x, y, params, z);
  e.scale_x = e.scale_y = scale;
  return e;
}
Enemy intense_explosion(int x, int y, int params, int z) { return make_intense_explosion(x, y, params, z); }

// The small weight, down: two tiles of floor in its place.
void settle_small_weight(Mechanism& m, Room& room) {
  room.apply_swap("small_weight_step");
  m.solid_w = 0;  // the tiles take over
  m.step = 4;
}

// The tall weight's column: a row of tiles clears for every 16 px it has risen.
void clear_tall_column(Mechanism& m, Room& room) {
  const int cleared = std::clamp((kTallWeight.up - fx_floor(m.y)) / 16, 0, 8);
  if (cleared == m.count && m.timer) return;
  for (int k = 0; k < 8; ++k) room.apply_swap((k < cleared ? "tall_open" : "tall_shut") + std::to_string(k));
  m.count = cleared;
  m.timer = 1;
}

}  // namespace

// Standing over the trapdoor's 32 px, or near enough to be left hanging on its edge.
static bool over_trapdoor(const Mechanism& m, const Player& p) { return std::abs(fx_floor(p.x) - fx_floor(m.x)) < 28; }

bool Mechanisms::spawn(const Room::Object& o, int index, Room& room, const Player& p, int cam_y,
                       const CastleFlags& f) {
  // Olrox's Quarters and the Colosseum have names in common with the rest.
  if ((room.stage == "no2" || room.stage == "bo0") && spawn_olrox(o, index, room, f)) return true;
  if ((room.stage == "are" || room.stage == "bo2") && spawn_colosseum(o, index, room, f)) return true;
  if (room.stage == "dai" && spawn_shortcut(o, index, f)) return true;
  static const struct { const char* name; Kind kind; } kNames[] = {
      {"cavern_door_lever", Kind::Lever}, {"cavern_door", Kind::CavernDoor},
      {"heart_room_switch", Kind::HeartSwitch}, {"heart_room_door", Kind::HeartDoor},
      {"weights_switch", Kind::WeightsSwitch}, {"weight_small", Kind::SmallWeight},
      {"weight_tall", Kind::TallWeight}, {"trapdoor", Kind::Trapdoor}, {"merman_rock_l", Kind::RockLeft},
      {"merman_rock_r", Kind::RockRight}, {"jewel_sword_door", Kind::JewelDoor},
      {"stairway_piece", Kind::Stairway},
      {"floor_button", Kind::LabButton}, {"floor_spikes", Kind::LabSpikes},
      {"bp_floor_button", Kind::PuzzleButton}, {"bp_spikes", Kind::PuzzleSpikes}, {"movable_box", Kind::MovableBox},
      {"left_secret_wall", Kind::SecretWall}, {"bott_secret_floor", Kind::SecretFloor},
      {"cannon_lever", Kind::CannonLever}, {"cannon", Kind::Cannon}, {"cannon_wall", Kind::CannonWall},
      {"blood_skel_elev_button", Kind::ElevButton}, {"elevator_2", Kind::Elevator2},
      {"unk48", Kind::CallButton}, {"unk47", Kind::Elevator},
      {"clock_pendulum", Kind::Pendulum}, {"clock_tick", Kind::ClockTick},
      {"no4_switch", Kind::CavernSwitch}, {"no4_gate", Kind::CavernGate},
      {"clock_room_controller", Kind::ClockRoom},
      {"elevator", Kind::Lift}, {"elevator_stationary_unused", Kind::Lift}, {"elevator_part", Kind::LiftPiece},
      {"ow_lift", Kind::OwLift}, {"ow_lift_door", Kind::OwLiftDoor}, {"ow_lift_lever", Kind::OwLiftLever},
      {"ow_lift_gear", Kind::OwLiftGear}, {"mist_door", Kind::MistDoor},
      {"ow_wall", Kind::OwWall}, {"ow_secret_lift", Kind::OwSecretLift},
      {"chair", Kind::Chair}, {"ow_furniture", Kind::OwFurniture}, {"ow_tower_tiles", Kind::OwTowerTiles},
      {"outer_bg_block", Kind::StageBlock},
      {"ow_mouse", Kind::OwMouse},
      {"ow_nest", Kind::OwNest},
      {"ow_bird", Kind::OwBird},
      {"ow_fledgling", Kind::OwFledgling},
      {"ow_spyglass", Kind::OwSpyglass},
      {"ow_sky", Kind::OwSky},
      {"ow_weather", Kind::OwWeather},
      {"lib_id_1a", Kind::LibShelf},
      {"gear_horizontal", Kind::CtConveyor}, {"gear_sideways_large", Kind::CtLargeGear},
      {"gear_sideways_small", Kind::CtSmallGear}, {"gear_vertical", Kind::CtUprightGear},
      {"wall_gear", Kind::CtWallGear}, {"secret_area_door", Kind::CtSecretDoor},
      {"pendulum_anchor", Kind::CtPendulum}, {"breakable_wall", Kind::CtWall},
      {"breakable_wall_partial", Kind::CtSmallWall}, {"bridge_trigger", Kind::CtBridge},
      {"background_gears", Kind::CtBgGears}, {"water_foreground", Kind::CtWater}, {"clouds", Kind::CtClouds},
      {"platform", Kind::ChamberPlatform}, {"background_block", Kind::ChamberBase},
      {"boss_maria", Kind::ChamberMaria}, {"room_darkness", Kind::ChamberDark},
      {"ferryman_controller", Kind::FerryBoat}, {"ferryman_gate_controller", Kind::FerryGate},
      {"boat_elevator_controller", Kind::BoatLift}, {"boat_elevator_chains", Kind::BoatLiftChains},
      {"waterbox", Kind::CvBox}, {"water_spray", Kind::CvLeak}, {"ice_platform", Kind::CvIce},
      {"water_stream", Kind::CvStream}, {"thin_ice", Kind::CvThinIce}, {"crystal_floor", Kind::CvCrystal},
      {"bridge_block", Kind::CvBlock}, {"trap_floor", Kind::CvTrapFloor}, {"wooden_bridge", Kind::CvBridge},
      {"cavern_front", Kind::CvCaveFront},
      {"bell_spawner", Kind::ChBell}, {"gargoyle_tongue", Kind::ChGargoyle},
      {"castle_wall_1", Kind::ChWall1}, {"castle_wall_2", Kind::ChWall2}, {"staircase", Kind::ChStairShade},
      {"keep_elevator", Kind::KpLift}, {"triangle_elevator", Kind::KpTriLift}, {"lion_lamp", Kind::KpLamp},
      {"lion_lamp_light", Kind::KpLampLight}, {"stair_switch", Kind::KpSwitch},
      {"secret_stairs_drop", Kind::KpTrapdoor}, {"secret_stairs", Kind::KpStairs},
      {"keep_breakable_wall", Kind::KpWall},
      {"demon_switch", Kind::MnSwitch}, {"demon_switch_wall", Kind::MnSwitchWall},
      {"falling_stairs", Kind::MnStairs}, {"falling_step", Kind::MnStep},
      {"secret_wall_left", Kind::CbWall}, {"secret_wall", Kind::CbWall}, {"coffin", Kind::CbCoffin},
      {"spike_room_light_switch", Kind::CbLight},
  };
  const Kind* kind = nullptr;
  for (const auto& n : kNames)
    if (o.name == n.name) kind = &n.kind;
  if (!kind) return false;
  if (o.name == "background_block" && room.stage != "cen") {
    // The stage's own list's, where it has one; a kind it doesn't hold isn't guessed at.
    static constexpr Kind kListed = Kind::StageBlock;
    const BlockList* l = block_list(room.stage);
    if (!l || o.params < 0 || o.params >= l->count() || !l->anim(o.params)) return false;
    kind = &kListed;
  }
  const bool crypt = room.stage == "cat";
  if (crypt && *kind == Kind::Lift) {
    static constexpr Kind kCryptLift = Kind::CbLift;
    kind = &kCryptLift;
  }
  if (*kind >= Kind::CbWall && !crypt) return false;
  // Other stages' objects share the lift's names.
  if ((*kind == Kind::Lift || *kind == Kind::LiftPiece) && room.stage != "no0" && room.stage != "cen") return false;
  if (*kind >= Kind::ChamberPlatform && *kind <= Kind::ChamberDark && room.stage != "cen") return false;
  if (*kind == Kind::CtClouds && room.stage != "nz1") return false;  // the chapel's sky is its own (chapel_sky.h)
  for (const Mechanism& m : list)
    if (m.object == index) return true;  // already here
  Mechanism m;
  m.kind = *kind;
  m.object = index;
  m.params = o.params;
  m.x = fx_from_int(o.x);
  m.y = fx_from_int(o.y);
  m.prev_x = m.x;
  m.step = 1;
  auto doors_specks = [&](int z) { hold_specks(m, z); };
  m.slot = o.slot;
  if (m.kind == Kind::CtWall && room.stage == "no4") m.kind = Kind::CvWall;
  if (m.kind == Kind::CtWall && room.stage == "chi") m.kind = Kind::MnWall;
  if (m.kind == Kind::CbWall) m.params = o.name == "secret_wall_left" ? 0 : o.params ? 2 : 1;
  if (m.kind >= Kind::CbWall) return spawn_catacombs(m, room, f);
  if (m.kind >= Kind::MnSwitch) return spawn_mine(m, room, f);
  if (m.kind >= Kind::KpLift) return spawn_keep(m, room, f);
  if (m.kind >= Kind::ChBell) return spawn_chapel(m, o, room);
  if (m.kind >= Kind::CvBox) return spawn_caverns(m, room, f);
  if (m.kind >= Kind::FerryBoat) return spawn_ferry(m, room, p, f);
  if (m.kind >= Kind::ChamberPlatform) {
    spawn_chamber(m, room, f);
    list.push_back(m);
    return true;
  }
  if (m.kind >= Kind::CtConveyor) return spawn_clock_tower(m, o, room, f);
  switch (m.kind) {
    case Kind::OwLift:
    case Kind::OwLiftDoor:
    case Kind::OwLiftLever:
    case Kind::OwLiftGear:
      spawn_outer_wall(m, o, room, f);
      return true;
    case Kind::OwWall:
    case Kind::OwSecretLift:
      spawn_outer_wall_secret(m, room, p, f);
      return true;
    case Kind::OwMouse:
    case Kind::OwNest:
    case Kind::OwBird:
    case Kind::OwFledgling:
    case Kind::OwSpyglass:
    case Kind::OwSky:
    case Kind::OwWeather:
      spawn_outer_wall_ambient(m, f);
      break;
    case Kind::LibShelf:
      // Turning (hand: its turn; hand_turn: its spin; count: how fast the
      // spin wears off, of 256; timer: leaning frames left), or standing
      // still (step 4) at its parameter's turn, set back (home_x).
      m.hand = shelf::rest_turn(o.params);
      m.home_x = shelf::set_back(o.params);
      m.count = 0x40;
      m.timer = 0x60;
      m.z = 0x70 - o.params;
      if (o.params) m.step = 4;
      break;
    case Kind::ClockRoom: {
      // The ram's head, then its hands, birdcage doors, statues, their
      // gears and the floor's stones, each found again by kind and number;
      // and the room's glow.
      const int cx = o.x, cy = o.y;
      m.frame = 23;
      m.z = 0x40;
      m.shadow_dy = 4;
      list.push_back(m);
      auto piece = [&](Kind k, int n, int x, int y, int frame, int z) -> Mechanism& {
        Mechanism q;
        q.kind = k;
        q.object = index;
        q.params = n;
        q.x = fx_from_int(x);
        q.y = fx_from_int(y);
        q.frame = frame;
        q.z = z;
        q.step = 1;
        list.push_back(q);
        return list.back();
      };
      const ClockTime t = clock_time(play_frames);
      for (int n = 0; n < 2; ++n) {
        Mechanism& h = piece(Kind::ClockHand, n, cx, cy, 25 + n, 0x3F - n);
        h.rotating = true;
        h.shadow_dy = 4;
        h.hand = n ? t.hours * 300 + t.minutes * 5 : t.minutes * 60;
      }
      for (int n = 0; n < 2; ++n) {
        Mechanism& c = piece(Kind::Birdcage, n, cage_at(n, 0), cage_at(n, 1), 21, 0x3C);
        c.open = c.shown_open = n ? (t.minutes >= 30 && t.minutes < 50) : (t.minutes >= 10 && t.minutes < 30);
        c.frame = c.open ? 22 : 21;
      }
      // Entering at the top, by either corner, its statue stands aside.
      statue_aside[0] = false;
      if (fx_floor(p.y) - cam_y < 64) {
        if (fx_floor(p.x) < 64) statue_aside[1] = true;
        else if (fx_floor(p.x) > 0xC0) statue_aside[0] = true;
      }
      if (room.stage == "mar") statue_aside[1] = !(t.minutes & 1);  // the meeting's room goes by the clock alone
      for (int n = 0; n < 2; ++n) {
        const bool aside = statue_aside[n];
        Mechanism& st = piece(Kind::Statue, n, cx + statue_at(n, aside), cy - 58, 10 + n, 0x40);
        st.open = aside;
        st.shadow_dy = 8;
        room.apply_swap(std::string(n ? "statue_l_" : "statue_r_") + (aside ? "open" : "shut"));
      }
      for (int n = 0; n < 2; ++n) piece(Kind::StatueGear, n, cx + gear_at(n), cy - 44, 17, 0x80);
      for (int n = 0; n < 2; ++n) {
        Mechanism& d = piece(Kind::StoneDoor, n, cx + stone_at(n, f.cen_open), cy + 88, 27 + n, 0x40);
        d.open = f.cen_open;
      }
      room.apply_swap(f.cen_open ? "cen_floor_open" : "cen_floor_shut");
      piece(Kind::ClockFlash, 0, 0, 0, 0, 0x1F0);
      flash = 0;
      return true;
    }
    case Kind::LabButton:      // rests on the tile it writes; sinks 4 px under him
      room.apply_swap("lab_button");
      m.rest_y = o.y;
      m.pic = 1;
      m.solid_w = m.solid_h = 8;
      m.z = 0x5F;
      list.push_back(m);
      return true;
    case Kind::LabSpikes:      // 28 px up from its object; lowered to it by the button
      room.apply_swap("lab_spikes");
      m.rest_y = o.y;
      m.y = fx_from_int(o.y - 28);
      m.pic = 2;
      m.z = 0x5F;
      list.push_back(m);
      return true;
    case Kind::PuzzleButton:
      m.pic = 1;
      m.solid_w = m.solid_h = 8;
      m.z = 0x5F;
      list.push_back(m);
      return true;
    case Kind::PuzzleSpikes:
      m.pic = 2;
      m.z = 0x5F;
      m.down = (puzzle_bits & o.params) != 0;
      m.y = fx_from_int(m.down ? 480 : 452);
      list.push_back(m);
      return true;
    case Kind::SecretWall:
    case Kind::SecretFloor: {
      // Already broken: its tiles open, nothing more. Otherwise it takes hits.
      const bool wall = m.kind == Kind::SecretWall;
      const bool open = wall ? f.lab_wall : f.lab_floor;
      room.apply_swap(std::string(wall ? "secret_wall_" : "secret_floor_") + (open ? "3" : "0"));
      if (open) return true;
      m.hit_state = 2;
      m.half_w = 16;
      m.half_h = wall ? 32 : 16;
      list.push_back(m);
      return true;
    }
    case Kind::CannonLever:
      // It takes hits only if Alucard came in on its right (the far side
      // of the wall), and never once the wall is open.
      m.pic = 6;
      m.pic_set = true;
      m.pic_dx = -4;
      m.pic_dy = -20;
      m.rotating = true;
      m.pic_pivot_dy = kLeverFoot;
      m.z = 0x70;
      m.half_w = 4;
      m.half_h = 20;
      m.hit_state = (fx_floor(p.x) < 128 || f.lab_cannon) ? 0 : 2;
      cannon_fired = false;
      list.push_back(m);
      return true;
    case Kind::Cannon: {
      m.pic = 4;
      m.pic_set = true;
      m.pic_dx = -24;
      m.pic_dy = -16;
      m.z = 0x70;
      m.rest_y = o.x - 8;      // its mount's x: the barrel sits 8 px right of it
      if (f.lab_cannon) m.step = 3;
      Mechanism mount;         // drawn behind, at y 120
      mount.kind = Kind::CannonMount;
      mount.object = -1;
      mount.step = 1;
      mount.pic = 5;
      mount.pic_set = true;
      mount.x = fx_from_int(o.x - 8);
      mount.y = fx_from_int(120);
      mount.z = 0x78;
      list.push_back(m);
      list.push_back(mount);
      return true;
    }
    case Kind::Lift: {
      // The cage, doors open, where it was placed; its floor a 24 px ledge
      // 27 px below its centre. Marble Gallery's goes down from here, the
      // Center's up. When Alucard comes in from that way (in the screen's
      // bottom quarter; in the room's top 80 px) it is around him, shut,
      // and carries him in.
      m.count = room.stage == "cen" ? -1 : 1;
      m.rest_y = o.y;
      m.frame = 3;
      m.z = m.count > 0 ? 0xA0 : 0x96;  // just in front of Alucard (0x94)
      m.solid_w = 12;
      m.solid_h = 8;
      m.solid_dy = 35;
      const int py = fx_floor(p.y);
      if (m.count > 0 ? py - cam_y > 0xC0 : py < 80) {
        m.y = fx_from_int(py);
        m.frame = 10;
        m.step = 2;
        m.sub = 0;
      }
      list.push_back(m);
      if (m.step == 2) write_solids(room);  // its floor is under him from the first frame
      return true;
    }
    case Kind::LiftPiece:
      // The pulleys: a still picture (the low four bits) behind the cage.
      if (!(o.params & 0x10)) return true;
      m.frame = o.params & 15;
      m.z = 0x6A;
      list.push_back(m);
      return true;
    case Kind::Pendulum:
      m.frame = 33;
      m.z = 0x50;
      m.shade = 0x60;
      m.rotating = true;
      list.push_back(m);
      return true;
    case Kind::ClockTick:
      list.push_back(m);
      return true;
    case Kind::CavernSwitch:
      m.frame = 0x2D;
      m.z = 0x9E;
      m.solid_w = 16;
      m.solid_h = 8;
      if (f.no4_open) {
        m.y += fx_from_int(4);
        m.step = 3;
      }
      list.push_back(m);
      return true;
    case Kind::CavernGate:
      // Shut: solid tiles; once the switch has been pressed, the open ones.
      room.apply_swap(f.no4_open ? "no4_gate_open" : "no4_gate_shut");
      m.z = 0x9F;
      m.count = f.no4_open ? 1 : 0;
      list.push_back(m);
      return true;
    case Kind::ElevButton:     // room 18: pressed by its skeleton or a touch
    case Kind::CallButton:     // room 22: calls the elevator to its floor
      m.pic = 1;
      m.z = 0x5F;
      m.rest_y = o.y;
      m.hit_state = 1;         // touched (hitbox 6 x 8, 22 px up)
      m.half_w = 6;
      m.half_h = 8;
      m.box_dy = -22;
      if (m.kind == Kind::ElevButton) call_elevator = false;
      list.push_back(m);
      return true;
    case Kind::Elevator2:
    case Kind::Elevator:
      m.pic = 7;
      m.pic_set = true;
      m.pic_dx = -16;
      m.pic_dy = 0;
      m.z = 0x72;
      m.solid_w = 16;
      m.solid_h = 5;
      m.solid_dy = 68;
      m.ropes = m.kind == Kind::Elevator ? 31 : 2;
      if (m.kind == Kind::Elevator) {
        // One elevator for the three floors: it is wherever it was sent last.
        static constexpr int kFloors[] = {0, 0x60, 0x360, 0x660};
        if (elevator_target) m.y = fx_from_int(kFloors[elevator_target]);
        else elevator_target = o.params;
        m.count = elevator_target;
      }
      list.push_back(m);
      return true;
    case Kind::CannonWall:
      room.apply_swap(f.lab_cannon ? "cannon_wall_open" : "cannon_wall_shut");
      if (f.lab_cannon) return true;
      list.push_back(m);
      return true;
    case Kind::MovableBox:
      m.pic = 3;
      m.solid_w = m.solid_h = 16;
      m.solid_block = true;
      m.z = 112;
      list.push_back(m);
      return true;
    case Kind::Lever: {
      m.frame = 18;
      m.rotating = true;
      m.rotate = f.cavern ? 0 : -0x200;  // ROT(-45)
      list.push_back(m);
      Mechanism pl;  // its platform, the next slot
      pl.kind = Kind::Platform;
      pl.object = -1;
      pl.frame = 17;
      pl.step = 1;
      pl.solid_w = 6;
      pl.solid_h = 5;
      pl.x = m.x + fx(icos(m.rotate) * 0x28 << 4);
      pl.y = m.y + fx(isin(m.rotate) * 0x28 << 4);
      pl.prev_x = pl.x;
      list.push_back(pl);
      return true;
    }
    case Kind::CavernDoor:
      m.frame = 10;
      m.z = 0x9F;
      if (f.cavern) {
        m.step = 128;
        m.frame = 0;
        room.apply_swap("cavern_open0");
        room.apply_swap("cavern_open1");
        room.apply_swap("cavern_open2");
      } else {
        room.apply_swap("cavern_shut");
        doors_specks(m.z);
      }
      break;
    case Kind::HeartSwitch:
    case Kind::WeightsSwitch:
      m.frame = 9;
      m.z = 0x5E;
      m.solid_w = 8;
      m.solid_h = 4;
      if (m.kind == Kind::HeartSwitch ? f.heart : f.weights) { m.y += fx_from_int(4); m.step = 2; }
      break;
    case Kind::HeartDoor:
      m.frame = 37;
      m.z = 0x5E;
      if (f.heart) {
        m.step = 128;
        m.frame = 0;
        for (int k = 0; k < 8; ++k) room.apply_swap("heart_open" + std::to_string(k));
      } else {
        room.apply_swap("heart_shut");
        doors_specks(m.z);
      }
      break;
    case Kind::SmallWeight:
      m.frame = 8;
      m.z = 0x5E;
      m.solid_w = m.solid_h = 16;
      m.solid_block = true;
      m.x = m.prev_x = fx_from_int(kSmallWeight.x);
      m.y = fx_from_int(f.weights ? kSmallWeight.rest : kSmallWeight.up);
      if (f.weights) settle_small_weight(m, room);
      break;
    case Kind::TallWeight:
      m.frame = 7;
      m.z = 0x5E;
      m.x = m.prev_x = fx_from_int(kTallWeight.x);
      m.y = fx_from_int(f.weights ? kTallWeight.rest : kTallWeight.up);
      if (f.weights) m.step = 3;
      clear_tall_column(m, room);
      break;
    case Kind::Trapdoor:
      m.frame = 27;
      m.z = 0x6A;
      m.hit_state = 1;
      m.half_w = 16;
      m.half_h = 4;
      if (!f.trapdoor && !trapdoor_open && !(trapdoor_for_bat && can_be_bat)) {
        if (p.y < m.y) {  // from above: plain floor, no trapdoor
          room.apply_swap("trap_floor");
          return true;
        }
        room.apply_swap("trap_door");
      } else if (!f.trapdoor && p.y < m.y && (shoved_in || over_trapdoor(m, p))) {
        room.apply_swap("trap_floor");
        m.frame = 0;
        m.hit_state = 0;
        m.step = 64;
      } else {
        m.frame = 30;
        room.apply_swap("trap_door");
        m.step = 128;
      }
      break;
    case Kind::RockLeft:
    case Kind::RockRight: {
      const bool left = m.kind == Kind::RockLeft;
      m.hit_state = 2;
      m.half_w = 16;
      m.half_h = 24;
      room.apply_swap(left ? "bg_rock_l" : "bg_rock_r");
      if (f.jewel_steps & (left ? 1 : 2)) {
        room.apply_swap(left ? "rock_l_2" : "rock_r_2");
        m.hit_state = 1;
        m.step = 2;
      }
      break;
    }
    case Kind::JewelDoor:
      if (f.jewel_open) m.step = 2;
      break;
    case Kind::Stairway:
      m.half_w = m.half_h = 8;
      m.hp = 16;
      if (f.stairway) {
        m.hit_state = 0;
        room.apply_swap("stair_broken");
        m.step = 32;
        break;
      }
      m.hit_state = 2;
      room.apply_swap("stair_intact");
      break;
    case Kind::OwTowerTiles:
      room.apply_swap("ow_tower_shut");
      break;
    case Kind::StageBlock: {
      const BlockList* l = block_list(room.stage);
      if (!l) l = &kBlockLists[0];
      const int row = std::clamp(m.params, 0, l->count() - 1);
      m.params = row;
      m.hand = int(l - kBlockLists);
      m.set = l->at(row, 0);
      m.z = l->at(row, 1);
      m.palette = l->at(row, 3);
      m.blend = l->at(row, 5);
      m.frame = 0;
      m.pose = m.pose_timer = 0;
      break;
    }
    case Kind::OwFurniture:
      // A picture of the stage's set 8 by its parameter, at its own depth
      // and shade (decomp: st/no1/unk_39028.c).
      m.set = 0x8000 | 8;
      m.frame = m.params + 1;
      m.z = kFurnitureZ[size_t(std::clamp(m.params, 0, 9))];
      m.shade = kFurnitureShade[size_t(std::clamp(m.params, 0, 9))];
      break;
    case Kind::MistDoor:
      // Nothing to see (the grille is the room's tiles): a box 24 x 48
      // that takes hits and never breaks.
      m.hit_state = 2;
      m.half_w = 0xC;
      m.half_h = 0x18;
      break;
    default:
      break;
  }
  (void)cam_y;
  list.push_back(m);
  return true;
}

void Mechanisms::attack(const Rect& box, int damage, int invincible) {
  for (Mechanism& m : list) {
    if (m.gone || !(m.hit_state & 2) || m.immune > 0 || m.dead) continue;
    if (!overlaps(box, m.box())) continue;
    m.hit = true;
    m.immune = invincible;
    if (m.hp > 0) {
      m.hp -= damage;
      if (m.hp <= 0) { m.hp = 0; m.dead = true; }
    }
  }
}

void Mechanisms::touch(const Rect& hurtbox) {
  for (Mechanism& m : list)
    if (!m.gone && (m.hit_state & 1) && overlaps(hurtbox, m.box())) m.touched = true;
}

void Mechanisms::write_solids(Room& room) const {
  room.solids.clear();
  for (const Mechanism& m : list) {
    if (m.gone || !m.solid_w) continue;
    Room::Solid s;
    s.x0 = fx_floor(m.x) + m.solid_dx - m.solid_w;
    s.x1 = fx_floor(m.x) + m.solid_dx + m.solid_w;
    s.y0 = fx_floor(m.y) + m.solid_dy - m.solid_h;
    s.y1 = fx_floor(m.y) + m.solid_dy + m.solid_h;
    s.effects = m.solid_block ? fx_bits::BLOCK : (fx_bits::FROM_ABOVE | fx_bits::SOLID);
    room.solids.push_back(s);
    if (m.kind != Kind::Lift) continue;
    // The cage's roof, 24 px above its middle: solid from above and below,
    // open at the sides, so he can't jump out through the top.
    s.y0 = fx_floor(m.y) - kLiftRoof - m.solid_h;
    s.y1 = fx_floor(m.y) - kLiftRoof + m.solid_h;
    s.effects = fx_bits::SOLID;
    room.solids.push_back(s);
  }
}

void Mechanisms::hold_specks(Mechanism& m, int z) {
  m.specks_at = int(specks.size());
  for (int i = 0; i < kSpecks; ++i) specks.push_back(DoorSpeck{false, 0, 0, 0, 0, z + 0x18});
}

// The doors' specks: one comes free every other frame while they sink.
void Mechanisms::throw_speck(const Mechanism& m, int cam_y, const std::function<int()>& random) {
  if (m.specks_at < 0) return;
  for (size_t k = size_t(m.specks_at); k < size_t(m.specks_at) + kSpecks && k < specks.size(); ++k) {
    DoorSpeck& s = specks[k];
    if (s.alive) continue;
    const int dx = (random() & 0xF) - 8;
    s.alive = true;
    s.x = fx_from_int(fx_floor(m.x) + dx);
    s.y = fx_from_int(0x9C + cam_y);
    s.vx = dx > 0 ? random() * 0x40 : -random() * 0x40;
    s.vy = (random() << 8) - FX(4);
    return;
  }
}

void Mechanisms::update(Room& room, Player& p, int cam_y, CastleFlags& f, uint32_t frame,
                        const std::function<int()>& random) {
  sounds.clear();
  spawned.clear();
  hazards.clear();
  finds.clear();
  shake = 0;
  cam_dy = 0;
  pad_active = hush = false;
  ferry_talk = -1;
  water_marks.clear();
  hold_enemies = false;
  call_ape = false;
  chamber_talk = chamber_gift = false;
  chamber_flags = 0;
  chamber_bottom = 0;
  bool ticked = false;  // the pendulums' tick, once a frame however many swing
  // The clock's tick (LOW_CLOCK_TICK) at a volume (0-127, 0 silent) and pan.
  auto tick = [&](int volume, int pan) {
    if (volume > 0) sounds.push_back(sfx::LOW_CLOCK_TICK | std::min(volume, 127) << 16 | (pan + 9) << 24);
  };
  std::vector<Mechanism> made;  // thrown out this frame (they start next frame)
  for (size_t i = 0; i < list.size(); ++i) {
    Mechanism& m = list[i];
    if (m.gone) continue;
    if (m.immune > 0) --m.immune;
    const bool hit = m.hit, touched = m.touched;
    m.hit = m.touched = false;
    const int sx = fx_floor(m.x);
    auto throw_speck = [&]() { this->throw_speck(m, cam_y, random); };
    switch (m.kind) {
      case Kind::Pendulum: {
        // A sine of the game's clock over two seconds: at its ends the clock
        // ticks; the pendulum leans by three quarters of it over 64.
        const int swing = isin(int((((frame % 120) << 12) + 60) / 120));
        if (swing == 0 && !ticked) {
          sounds.push_back(sfx::LOW_CLOCK_TICK);
          ticked = true;
        }
        m.rotate = (swing >> 6) + (swing >> 7);
        break;
      }
      case Kind::ClockTick:
        if (frame % 60) break;
        if (m.params == 0) {
          sounds.push_back(sfx::LOW_CLOCK_TICK);
        } else if (m.params == 1) {  // the clock on the right: louder from x 448 rightwards
          tick(std::clamp((fx_floor(p.x) - 0x1C0) * 2 / 5, 0, 127), 8);
        } else if (m.params == 2) {  // the clock on the left: louder towards the screen's left
          tick(std::clamp((0x140 - (fx_floor(p.x) - cam_x)) * 2 / 5, 0, 127), -8);
        }
        break;
      case Kind::CavernSwitch:
        m.stood_on = on_box(p, m);
        if (m.step == 1) {
          if (m.stood_on) {
            m.y += FX(0.5);
            p.y += FX(0.5);
            if (++m.timer > 8) {
              sounds.push_back(sfx::LEVER_METAL_BANG);
              f.no4_open = true;
              m.step = 2;
            }
          }
        } else if (m.step == 2) {
          const int t = m.timer++;
          cam_dy = (t & 1) ? 1 : -1;
          if (t > 64) {
            cam_dy = 0;
            m.step = 3;
          }
        }
        break;
      case Kind::CavernGate:
        break;
      case Kind::ClockRoom:
        update_clock(m, p, cam_y, f, frame, room.stage == "mar");
        break;
      case Kind::ClockHand:
        m.rotate = (dial_turn(m.hand) + (m.params ? 0x400 : 0)) & 0xFFF;
        break;
      case Kind::Birdcage:
        // Changing: it shrinks and fades, slides right, swaps its picture
        // and drops back down-left, slides up, then grows: 64 frames each.
        if (m.step == 1) {
          if (m.shown_open == m.open) break;
          m.shown_open = m.open;
          m.timer = 64;
          m.step = 2;
          sounds.push_back(sfx::STONE_MOVE_B);
          break;
        }
        if (m.step == 2) {
          m.scale -= 2;
          --m.shade;
        } else if (m.step == 3) {
          m.x += FX(0.125);
        } else if (m.step == 4) {
          m.y -= FX(0.125);
        } else {
          m.scale += 2;
          ++m.shade;
        }
        if (--m.timer) break;
        m.timer = 64;
        if (m.step == 2) {
          m.z = 0;  // behind the clock's face while it slides
        } else if (m.step == 3) {
          m.frame = m.shown_open ? 22 : 21;
          m.x -= fx_from_int(8);
          m.y += fx_from_int(8);
        } else if (m.step == 4) {
          m.z = 0x3C;
        }
        if (m.step == 5) {
          m.step = 1;
          break;
        }
        ++m.step;
        if (m.step <= 5 && m.step > 2) sounds.push_back(sfx::STONE_MOVE_B);
        break;
      case Kind::Statue: {
        Mechanism* gear = clock_part(m.object, Kind::StatueGear, m.params);
        const char* tiles = m.params ? "statue_l_" : "statue_r_";
        if (m.step == 1) {
          if (m.open == statue_aside[m.params]) break;
          m.open = statue_aside[m.params];
          if (gear) gear->count = m.open ? 1 : 2;
          if (m.open) room.apply_swap(std::string(tiles) + "open");
          m.timer = 96;
          m.step = 2;
          m.solid_w = 16;
          m.solid_h = 32;
          m.solid_block = true;
          sounds.push_back(sfx::STONE_MOVE_C);
          break;
        }
        // Aside is outwards: right for the right statue, left for the left.
        const bool outwards = m.open != (m.params == 1);
        m.x += outwards ? FX(0.5) : -FX(0.5);
        if (--m.timer) break;
        if (!m.open) room.apply_swap(std::string(tiles) + "shut");
        if (gear) gear->count = 0;
        m.solid_w = 0;
        m.step = 1;
        break;
      }
      case Kind::StatueGear:
        // Turning one way as its statue goes aside, the other as it comes back.
        if (!m.count) {
          m.timer = 0;
          break;
        }
        if (++m.timer < 6) break;
        m.timer = 0;
        m.frame = 17 + (m.frame - 17 + (m.count == 1 ? 1 : 3)) % 4;
        break;
      case Kind::StoneDoor:
        if (m.step == 1) {
          if (m.open || !f.cen_open) break;
          m.open = true;
          m.timer = 0;
          m.step = 2;
        }
        if (!(m.timer & 0x1F)) sounds.push_back(sfx::STONE_MOVE_A);
        if (++m.timer & 1) {
          m.x += fx_from_int(m.params ? 1 : -1);
          cam_dy = 1;
        }
        if (m.timer > 96) {
          room.apply_swap("cen_floor_open");
          m.step = 1;
        }
        break;
      case Kind::ClockFlash:
        break;
      case Kind::Lever: {
        Mechanism& pl = list[i + 1];  // its platform
        if (pl.stood_on) {
          m.rotate += 4;
          if (m.rotate > 0) {
            m.rotate = 0;
            if (!f.cavern) sounds.push_back(sfx::LEVER_METAL_BANG);
            f.cavern = true;
          } else if (!(frame & 0xF)) {
            sounds.push_back(sfx::LEVER_METAL_BANG);
          }
        }
        pl.x = m.x + fx(icos(m.rotate) * 0x28 << 4);
        pl.y = m.y + fx(isin(m.rotate) * 0x28 << 4);
        break;
      }
      case Kind::Platform:
        // Standing on it: carried by how far it moved, and pressed 1 px down.
        m.stood_on = on_box(p, m);
        if (m.stood_on) {
          p.x += fx_from_int(fx_floor(m.x) - fx_floor(m.prev_x));
          p.y += fx_from_int(1);
        }
        m.prev_x = m.x;
        break;
      case Kind::CavernDoor:
      case Kind::HeartDoor: {
        const bool cavern = m.kind == Kind::CavernDoor;
        const bool later = room.stage == "np3";  // only there are they heard as they move
        if (m.step == 1) {
          if (cavern ? f.cavern : f.heart) {
            if (!cavern || !later) sounds.push_back(cavern ? sfx::SWITCH_CLICK : sfx::STONE_MOVE_A);
            m.step = 2;
          }
        } else if (m.step == 2) {
          m.y += FX(0.375);
          ++m.count;  // the jiggle
          if (later && !(m.count & 15)) sounds.push_back(cavern ? sfx::STONE_MOVE_C : sfx::STONE_MOVE_A);
          m.x += fx_from_int((m.count & 1) ? 1 : -1);
          // How far it has sunk, measured on the screen as the original does.
          const int sunk = cavern ? (fx_floor(m.y) - cam_y - 136) / 16 : (fx_floor(m.y) - cam_y - 112) / 16;
          const int rows = cavern ? 3 : 8;
          int open = sunk;
          if (open > rows) { open = rows; m.step = 3; }
          for (int k = 0; k < open; ++k)
            room.apply_swap((cavern ? "cavern_open" : "heart_open") + std::to_string(k));
          if (!(frame & 1)) {
            throw_speck();
            if (!(frame & 0xF)) {
              const int ex = sx - 8 + (random() & 15), ey = (cavern ? 156 : 188) + cam_y;
              spawned.push_back(intense_explosion(ex, ey, 0x10, cavern ? m.z + 2 : 0x88));
            }
          }
        }
        break;
      }
      case Kind::LabButton: {
        // Pressed: sinks a pixel a frame (and him with it) to 4 below where it
        // rests, then flips its spikes; let go, it rises again.
        m.stood_on = on_box(p, m);
        if (m.step == 1 && m.stood_on) {
          p.y += fx_from_int(1);
          m.y += fx_from_int(1);
          if (fx_floor(m.y) > m.rest_y + 4) {
            m.y = fx_from_int(m.rest_y + 4);
            m.step = 2;
            for (Mechanism& s : list)
              if (s.kind == Kind::LabSpikes && s.slot == m.slot + 1) { s.down = !s.down; s.count = 1; }
          }
        } else if (m.step == 2 && !m.stood_on) {
          m.y -= fx_from_int(1);
          if (fx_floor(m.y) < m.rest_y) { m.y = fx_from_int(m.rest_y); m.step = 1; }
        }
        break;
      }
      case Kind::LabSpikes: {
        bool sharp = true;
        if (m.down) {
          m.y += fx_from_int(1);
          if (fx_floor(m.y) > m.rest_y) { m.y = fx_from_int(m.rest_y); sharp = false; }
        } else {
          m.y -= fx_from_int(1);
          if (fx_floor(m.y) < m.rest_y - 28) m.y = fx_from_int(m.rest_y - 28);
        }
        if (sharp) hazards.push_back({Rect{sx - 12, fx_floor(m.y) - 12, 24, 24}, 7, 1});
        if (m.count) { sounds.push_back(sfx::MAGIC_SWITCH); m.count = 0; }
        break;
      }
      case Kind::PuzzleButton: {
        m.stood_on = on_box(p, m);
        if (m.step == 1 && m.stood_on) {
          p.y += fx_from_int(1);
          m.y += fx_from_int(1);
          if (fx_floor(m.y) > 468) { m.y = fx_from_int(468); puzzle_bits ^= m.params; m.step = 2; }
        } else if (m.step == 2 && !m.stood_on) {
          m.step = 3;
        } else if (m.step == 3) {
          m.y -= fx_from_int(1);
          if (fx_floor(m.y) < 464) { m.y = fx_from_int(464); m.step = 1; }
        }
        break;
      }
      case Kind::PuzzleSpikes: {
        const bool down = (puzzle_bits & m.params) != 0;
        if (down) { m.y += fx_from_int(1); if (fx_floor(m.y) > 480) m.y = fx_from_int(480); }
        else { m.y -= fx_from_int(1); if (fx_floor(m.y) < 452) m.y = fx_from_int(452); }
        if (down != m.down) { m.down = down; sounds.push_back(sfx::MAGIC_SWITCH); }
        hazards.push_back({Rect{sx - 12, fx_floor(m.y) - 12, 24, 24}, 7, 1});
        // How far it stands up above fully lowered (0..28): the box rides on it.
        const int slot = m.params - 1;
        if (slot >= 0 && slot < 3) puzzle_raised[slot] = 480 - fx_floor(m.y);
        break;
      }
      case Kind::SecretWall:
      case Kind::SecretFloor: {
        // Three hits, 32 frames apart, each opening it a stage further; the
        // third leaves it open for good (and, for the wall, throws rubble).
        const bool wall = m.kind == Kind::SecretWall;
        if (m.step == 1 && hit) {
          sounds.push_back(sfx::WALL_DEBRIS_B);
          ++m.count;
          room.apply_swap(std::string(wall ? "secret_wall_" : "secret_floor_") + std::to_string(m.count));
          spawned.push_back(explosion(sx, fx_floor(m.y), wall ? 0x13 : 0x11, m.z + 2));
          m.timer = 32;
          m.step = 2;
          if (m.count == 3) {
            if (wall) {
              f.lab_wall = true;
              for (int k = 0; k < 8; ++k) {
                Enemy d;
                d.kind = EnemyKind::WallDebris;
                d.x = fx_from_int(sx + (random() & 0xF));
                d.y = fx_from_int(fx_floor(m.y) + (random() & 0x3F) - 0x20);
                d.params = 0;
                d.z = m.z;
                d.flags = eflag::DESTROY_OFF;
                spawned.push_back(d);
              }
            } else {
              f.lab_floor = true;
            }
            m.gone = true;
            m.hit_state = 0;
          }
        } else if (m.step == 2 && --m.timer <= 0) {
          m.step = 1;
        }
        break;
      }
      case Kind::CannonLever:
        if (f.lab_cannon) m.hit_state = 0;
        if (m.step == 1 && hit) m.step = 2;
        else if (m.step == 2) m.step = 3;
        else if (m.step == 3) cannon_fired = true;
        // Struck, it tips to the left about its foot, slowing as it goes.
        // (The original's slides 4 px left whole, off its base; the owner's
        // wish, Dec 29.)
        if (m.step > 1) m.rotate -= (m.rotate + kLeverTips + 1) / 2;
        break;
      case Kind::Cannon:
        if (m.step == 1 && cannon_fired) {
          shake = std::max(shake, 1);
          sounds.push_back(sfx::CANNON_EXPLODE);
          m.vx = FX(8);
          spawned.push_back(explosion(sx, fx_floor(m.y), 0x13, m.z + 2));
          Mechanism shot;
          shot.kind = Kind::CannonShot;
          shot.object = -1;
          shot.step = 1;
          shot.x = m.x;
          shot.y = m.y;
          shot.vx = -FX(8);
          shot.z = 0x6F;
          made.push_back(shot);
          m.step = 2;
        } else if (m.step == 2) {  // the kick: back from its mount, settling
          m.x = fx_from_int(m.rest_y + 8) + m.vx;
          m.vx -= m.vx / 8;
          if (std::abs(m.vx) < FX(0.125)) { m.x = fx_from_int(m.rest_y + 8); m.step = 3; }
        }
        break;
      case Kind::CannonShot:
        m.x += m.vx;
        if (fx_floor(m.x) < 112) {
          shake = std::max(shake, 1);
          spawned.push_back(explosion(sx, fx_floor(m.y), 3, m.z));
          f.lab_cannon = true;
          m.gone = true;
        }
        break;
      case Kind::ElevButton: {
        // Down while its blood skeleton stands within 8 px, or he touches it.
        // A press once begun goes all the way in (ours: the original's
        // stops where it is when he's past it).
        const bool down = touched || std::abs(sx - rider_x) < 8 || (m.pressing && fx_floor(m.y) < 376);
        m.pressing = down;
        if (down) { m.y += fx_from_int(1); if (fx_floor(m.y) > 376) m.y = fx_from_int(376); }
        else { m.y -= fx_from_int(1); if (fx_floor(m.y) < 372) m.y = fx_from_int(372); }
        call_elevator = down;
        break;
      }
      case Kind::CallButton:
        if (m.step == 1 && (touched || m.pressing)) {  // a press once begun goes all the way in (ours)
          m.pressing = true;
          m.y += fx_from_int(1);
          if (fx_floor(m.y) > m.rest_y + 4) {
            m.y = fx_from_int(m.rest_y + 4);
            sounds.push_back(sfx::SWITCH_CLICK);
            elevator_target = m.params;
            m.pressing = false;
            m.step = 2;
          }
        } else if (m.step == 2 && !touched) {
          m.y -= fx_from_int(1);
          if (fx_floor(m.y) < m.rest_y) { m.y = fx_from_int(m.rest_y); m.step = 1; }
        }
        break;
      case Kind::Elevator2: {
        // Up to y 96 while called, down to 216 otherwise, a pixel a frame,
        // carrying him when he stands on it.
        const bool on = on_box(p, m);
        const int y = fx_floor(m.y), to = call_elevator ? 96 : 216;
        if (y != to) {
          const int d = to < y ? -1 : 1;
          m.y += fx_from_int(d);
          if (on) p.y += fx_from_int(d);
        }
        break;
      }
      case Kind::Elevator: {
        static constexpr int kFloors[] = {0, 0x60, 0x360, 0x660};
        // Standing on it (not as a bat or mist): up and down choose the floor.
        const bool on = on_box(p, m) && p.state != PlayerState::Bat && p.state != PlayerState::Mist;
        if (m.step == 1) {
          if (on && (pressed & BTN_UP)) elevator_target = std::max(1, elevator_target - 1);
          if (on && (pressed & BTN_DOWN)) elevator_target = std::min(3, elevator_target + 1);
          if (elevator_target != m.count) {
            m.step = kFloors[elevator_target] < fx_floor(m.y) ? 2 : 3;
            sounds.push_back(sfx::LOW_SYNTH_BUBBLES);
          }
          m.count = elevator_target;
        } else {
          const int d = m.step == 2 ? -1 : 1, to = kFloors[m.count];
          m.y += fx_from_int(d);
          if ((d < 0 && fx_floor(m.y) < to) || (d > 0 && fx_floor(m.y) > to)) { m.y = fx_from_int(to); m.step = 1; }
          else if (on) p.y += fx_from_int(d);
        }
        break;
      }
      case Kind::Lift: {
        // Step 1, open: standing in it, pressing its way (down, or up in
        // the Center) within 8 px of its middle shuts him in. Step 2: comes
        // in carrying him to where it stops, then opens. Step 3: shuts,
        // then carries him on that way and out of the room. Half a pixel a
        // frame, clanking every 16; the doors bang as they pass a point.
        const bool form = p.state != PlayerState::Bat && p.state != PlayerState::Mist;
        if (m.step == 1) {
          const uint16_t way = m.count > 0 ? BTN_DOWN : BTN_UP;
          if (form && on_box(p, m) && (pressed & way) && std::abs(sx - fx_floor(p.x)) < 8) {
            m.step = 3;
            m.sub = 0;
            m.pose = m.pose_timer = 0;
          }
        }
        if (m.step == 1) break;
        auto doors = [&](const uint8_t* pairs) {
          const bool playing = animate(m, pairs) != 0;
          if (m.pose_timer == 0 && m.pose == 4) sounds.push_back(sfx::LEVER_METAL_BANG);
          if (!playing) m.pose = m.pose_timer = 0;
          return playing;
        };
        auto travel = [&](int d) {
          m.y += d * FX(0.5);
          if ((frame & 15) == 0) sounds.push_back(sfx::METAL_CLANG_A);
        };
        if (m.step == 2) {
          if (m.sub == 0) {
            const int d = m.rest_y > fx_floor(m.y) ? 1 : -1;
            travel(d);
            if (fx_floor(m.y) == m.rest_y) m.sub = 1;
          } else if (!doors(kLiftOpens)) {
            m.step = 1;
          }
        } else if (m.sub == 0) {
          if (!doors(kLiftShuts)) m.sub = 1;
        } else {
          travel(m.count);
        }
        if (m.step == 1) break;
        // Inside while it shuts and moves: his buttons are its (none), and
        // he stands on its floor.
        pad = 0;
        pad_active = true;
        p.x = m.x;
        p.y = m.y + fx_from_int(m.solid_dy - m.solid_h - sensors::FEET);
        p.vx = p.vy = 0;
        break;
      }
      case Kind::LiftPiece:
        break;
      case Kind::OwLift:
      case Kind::OwLiftDoor:
      case Kind::OwLiftLever:
      case Kind::OwLiftHandle:
      case Kind::OwLiftGear:
      case Kind::OwLiftNotice:
        update_outer_wall(m, hit, room, p, f, random);
        break;
      case Kind::OwWall:
      case Kind::OwWallPiece:
      case Kind::OwChip:
      case Kind::OwStone:
      case Kind::OwSecretLift:
        update_outer_wall_secret(m, hit, room, p, cam_y, f, random, made);
        break;
      case Kind::OwMouse:
      case Kind::OwNest:
      case Kind::OwBird:
      case Kind::OwFledgling:
      case Kind::OwSpyglass:
      case Kind::OwFish:
      case Kind::OwSky:
      case Kind::OwWeather:
        update_outer_wall_ambient(m, touched, p, cam_y, f, random, made);
        break;
      case Kind::LibShelf:
        update_lib_shelf(m, p, f, frame);
        break;
      case Kind::CtConveyor:
      case Kind::CtLargeGear:
      case Kind::CtSmallGear:
      case Kind::CtUprightGear:
      case Kind::CtWallGear:
      case Kind::CtSecretDoor:
      case Kind::CtPendulum:
      case Kind::CtPendulumLink:
      case Kind::CtPendulumWeight:
      case Kind::CtWall:
      case Kind::CtSmallWall:
      case Kind::CtBridge:
      case Kind::CtBgGears:
      case Kind::CtClouds:
        update_clock_tower(i, hit, room, p, f, random);
        break;
      case Kind::ChamberPlatform:
      case Kind::ChamberBase:
      case Kind::ChamberMaria:
      case Kind::ChamberDark:
        update_chamber(m, p, cam_y, frame);
        break;
      case Kind::FerryGate:
      case Kind::BoatLift:
      case Kind::BoatLiftChains:
        update_ferry(m, room, p, f);
        break;
      case Kind::FerryBoat:  // after the rest (update_boat)
        break;
      case Kind::CvBox:
      case Kind::CvLeak:
      case Kind::CvIce:
      case Kind::CvStream:
      case Kind::CvThinIce:
      case Kind::CvCrystal:
      case Kind::CvWall:
      case Kind::CvBlock:
      case Kind::CvTrapFloor:
      case Kind::CvBridge:
      case Kind::CvCaveFront:
      case Kind::CvGlint:
      case Kind::CvStone:
      case Kind::CvPlank:
        update_caverns(m, hit, room, p, cam_y, f, random, made);
        break;
      case Kind::ChBell:
      case Kind::ChGargoyle:
      case Kind::ChWall1:
      case Kind::ChWall2:
      case Kind::ChStairShade:
        update_chapel(m, p, cam_y);
        break;
      case Kind::ShBlock:
      case Kind::ShLedge:
      case Kind::ShStatue:
        update_shortcut(m, room, p, f, frame);
        break;
      case Kind::KpLift:
      case Kind::KpTriLift:
      case Kind::KpLamp:
      case Kind::KpLampLight:
      case Kind::KpSwitch:
      case Kind::KpCover:
      case Kind::KpTrapdoor:
      case Kind::KpStairs:
      case Kind::KpWall:
        update_keep(m, hit, room, p, cam_y, f, made);
        break;
      case Kind::MnSwitch:
      case Kind::MnSwitchWall:
      case Kind::MnWall:
      case Kind::MnStone:
      case Kind::MnStairs:
      case Kind::MnStep:
        update_mine(m, hit, room, p, cam_y, f, random, made);
        break;
      case Kind::CbWall:
      case Kind::CbHalf:
      case Kind::CbBrick:
      case Kind::CbLift:
      case Kind::CbCoffin:
      case Kind::CbCoffinPiece:
      case Kind::CbLight:
        update_catacombs(m, hit, room, p, cam_y, f, random, made);
        break;
      case Kind::OxWall:
      case Kind::OxCeiling:
      case Kind::OxRubble:
      case Kind::OxChip:
      case Kind::OxSlab:
      case Kind::OxPrisoner:
      case Kind::OxFountain:
      case Kind::OxFlame:
        update_olrox(m, hit, room, p, cam_y, f, random, made);
        break;
      case Kind::ArLift:
      case Kind::ArLiftSwitch:
      case Kind::ArLiftGate:
      case Kind::ArShutter:
      case Kind::ArShutterSwitch:
      case Kind::ArCeiling:
      case Kind::ArBlock:
      case Kind::ArTorch:
      case Kind::ArGate:
      case Kind::ArGateGear:
        update_colosseum(m, hit, room, p, cam_y, f, frame, random);
        break;
      case Kind::OxShelves:
      case Kind::OxBalcony:
      case Kind::OxNight:
      case Kind::OxHouses:
      case Kind::OxMoon:
      case Kind::ArRubble:
      case Kind::ArFountain:
      case Kind::ArGateBase:
        break;
      case Kind::Chair: {
        // Pressing up (only up) within 4 px of it: he holds up for 10
        // frames and is walked a pixel a frame onto its spot, sitting
        // down the way it says; it waits while he stays sitting.
        if (m.count > 0) {
          --m.count;
          pad = BTN_UP;
          pad_active = true;
        }
        const int dx = sx - fx_floor(p.x), dy = fx_floor(m.y) - fx_floor(p.y);
        const int way = m.params & 0xFF;  // (the chapel's chairs say above it which ghost they bring)
        const bool sitting = p.state == PlayerState::Stand && p.sub == sub::CHAIR_SIT;
        switch (m.step) {
          case 1:
            if (pressed == BTN_UP && std::abs(dx) <= 4 && std::abs(dy) <= 4) {
              m.count = 10;
              p.chair = way;
              m.step = 2;
            }
            break;
          case 2:
            p.chair = way;
            if (dx) p.x += fx_from_int(dx > 0 ? 1 : -1);
            else m.step = 3;
            break;
          case 3:
          case 4:
            p.chair = way;
            if (m.step == 3 && p.anim.timer < 0) m.step = 4;
            if (!sitting) m.step = 1;
            break;
        }
        break;
      }
      case Kind::OwFurniture:
      case Kind::OwTowerTiles:
        break;
      case Kind::StageBlock:
        if (const uint8_t* anim = kBlockLists[m.hand].anim(m.params)) animate(m, anim);
        break;
      case Kind::MistDoor:
        if (hit) {
          message = 1;
          m.hit_state = 0;
        }
        break;
      case Kind::CannonWall:
        if (f.lab_cannon) {
          sounds.push_back(sfx::WALL_DEBRIS_B);
          room.apply_swap("cannon_wall_open");
          m.gone = true;
        }
        break;
      case Kind::MovableBox: {
        // Pushed: half a pixel a frame while he walks into its side.
        const int dx = fx_floor(p.x) - sx;
        const bool level = std::abs(fx_floor(p.y) - fx_floor(m.y)) < 24 && p.contact.ground;
        const bool beside = std::abs(dx) <= 16 + 8 && std::abs(dx) >= 14;
        fx vx = 0;
        if (level && beside && !on_box(p, m)) {
          if (dx < 0 && p.vx > 0) vx = FX(0.5);
          if (dx > 0 && p.vx < 0) vx = -FX(0.5);
          if (vx && !(frame & 7)) sounds.push_back(sfx::STONE_MOVE_B);
        }
        m.x += vx;
        // Walls stop it (a sensor 16 px ahead at its middle; on its left, one
        // more, outside its own solid, which is in the room's collision too).
        const int ahead = fx_floor(m.x) + (vx > 0 ? 16 : -17);
        if (vx && (classify(room, ahead, fx_floor(m.y)).effects & fx_bits::SIDE)) m.x -= vx;
        if (m.params == 0) {
          // Over a spike pit (x 192 or 256, within 24 px): it can't slide in
          // while that spike stands up; once in, it sits on the spike.
          const int bx = fx_floor(m.x);
          int pit = std::abs(bx - 192) < 24 ? 1 : std::abs(bx - 256) < 24 ? 2 : 0;
          if (m.count == 0 && pit && puzzle_raised[pit - 1]) {  // its spike is up: no way in
            m.x -= vx;
            pit = 0;
          }
          m.count = pit;
          if (pit) m.y = fx_from_int(0x1C0 - puzzle_raised[pit - 1]);
        }
        break;
      }
      case Kind::HeartSwitch:
      case Kind::WeightsSwitch: {
        const bool heart = m.kind == Kind::HeartSwitch;
        m.stood_on = on_box(p, m);
        if (m.step == 1 && m.stood_on) {
          p.y += fx_from_int(1);
          m.y += heart ? FX(0.25) : FX(0.75);
          const int bottom = heart ? 193 : 160;
          if (fx_floor(m.y) > bottom) {
            m.y = fx_from_int(bottom);
            if (heart) { f.heart = true; sounds.push_back(room.stage == "np3" ? sfx::SWITCH_CLICK : sfx::STONE_MOVE_B); }
            else { f.weights = true; sounds.push_back(sfx::SWITCH_CLICK); }
            m.step = 2;
          }
        }
        break;
      }
      case Kind::SmallWeight:
        if (m.step == 1) {
          if (f.weights) m.step = 2;
        } else if (m.step == 2) {
          m.y += FX(0.5);
          if (fx_floor(m.y) >= kSmallWeight.rest) {
            m.y = fx_from_int(kSmallWeight.rest);
            m.step = 3;
            int volume = 0, pan = 0;  // (only the later Entrance's is heard landing)
            if (room.stage == "np3" && positional_level(sx - cam_x, kSmallWeight.rest - cam_y, volume, pan))
              sounds.push_back(sfx::START_SLAM_B | volume << 16 | (pan + 9) << 24);
          }
        } else if (m.step == 3) {
          settle_small_weight(m, room);
        }
        if (m.step < 3 && on_box(p, m)) p.y += fx_from_int(1);
        break;
      case Kind::TallWeight:
        if (m.step == 1) {
          if (f.weights) m.step = 2;
        } else if (m.step == 2) {
          // Stone grinding as long as it moves: silent in the original, wanted
          // by the owner (Dec 29). Every 8 px, so every 16 frames, as the later
          // Entrance's gold door has it.
          int volume = 0, pan = 0;
          if (!(m.y & (fx_from_int(8) - 1)) && positional_level(sx - cam_x, fx_floor(m.y) - cam_y, volume, pan))
            sounds.push_back(sfx::STONE_MOVE_A | volume << 16 | (pan + 9) << 24);
          m.y -= FX(0.5);
          if (fx_floor(m.y) <= kTallWeight.rest) { m.y = fx_from_int(kTallWeight.rest); m.step = 3; }
          clear_tall_column(m, room);
        }
        break;
      case Kind::Trapdoor:
        if (m.step == 1) {
          if (touched) { f.trapdoor = true; m.step = 2; }
        } else if (m.step == 2) {
          animate(m, kTrapdoorOpens);
        } else if (m.step == 64 && !shoved_in && !over_trapdoor(m, p)) {
          room.apply_swap("trap_door");
          m.frame = 27;
          m.step = 2;
        }
        break;
      case Kind::RockLeft:
      case Kind::RockRight: {
        const bool left = m.kind == Kind::RockLeft;
        if (m.step == 1) {
          if (hit && m.count < 2) {
            room.apply_swap((left ? "rock_l_" : "rock_r_") + std::to_string(m.count + 1));
            sounds.push_back(sfx::WALL_DEBRIS_B);
            spawned.push_back(explosion(sx + (left ? m.count * 16 : -m.count * 16), fx_floor(m.y) + 16, 0x13, 0xA9));
            for (int k = 0; k < 3; ++k) {
              Mechanism r;
              r.kind = Kind::FallingRock2;
              r.params = kRockPieces[m.count][k];
              r.frame = 31 + r.params;
              r.rotating = true;
              r.z = 0x9F;
              r.x = m.x;
              r.y = m.y + fx_from_int(-16 + k * 16);
              r.vx = left ? -(random() << 8) - 0x8000 : (random() << 8) + 0x8000;
              r.vy = -random() * 0x100;
              r.facing_left = !left;
              made.push_back(r);
            }
            ++m.count;
          }
          if (m.count > 1) {
            if (left) spawned.push_back(make_drop(kItemDrop + ITEM_POT_ROAST, sx, fx_floor(m.y)));
            f.jewel_steps |= left ? 1 : 2;
            m.hit_state = 1;
            m.step = 2;
          }
        } else if (m.step == 2 && touched) {
          if (left && p.state == PlayerState::Wolf) f.jewel_steps |= 4;
          if (!left && p.state == PlayerState::Bat) f.jewel_steps |= 8;
        }
        break;
      }
      case Kind::JewelDoor:
        if (m.step == 1) {
          if ((f.jewel_steps & 4) && (f.jewel_steps & 8)) {
            sounds.push_back(sfx::WALL_DEBRIS_B);
            m.step = 2;
          }
        } else if (m.step == 2) {
          room.apply_swap("jewel_open");
          room.apply_swap("bg_jewel_open");
          f.jewel_open = true;
          m.step = 3;
        }
        break;
      case Kind::Stairway:
        if (m.step == 1) {
          if (hit) sounds.push_back(sfx::STOMP_SOFT_A);
          if (m.dead) m.step = 2;
        } else if (m.step == 2) {
          sounds.push_back(sfx::WALL_DEBRIS_B);
          room.apply_swap("stair_broken");
          f.stairway = true;
          m.hit_state = 0;
          spawned.push_back(make_drop(kItemDrop + ITEM_TURKEY, sx, fx_floor(m.y)));
          spawned.push_back(intense_explosion(sx + 8, fx_floor(m.y) + 8, 0x10, m.z + 1));
          // The piece itself falls, turning (its tile picture on a quad).
          Mechanism pc;
          pc.kind = Kind::FallingPiece;
          pc.x = m.x;
          pc.y = m.y;
          pc.vx = -FX(1.0);
          pc.vy = -FX(1.0);
          pc.rotating = true;
          pc.z = m.z;
          for (const Room::TileSwap& t : room.swaps)
            if (t.name == "stair_piece_tile") pc.picture = t.picture;
          made.push_back(pc);
          m.gone = true;
        }
        break;
      case Kind::FallingPiece: {
        m.rotate -= 0x20;
        m.vy += 0x2000;
        m.x += m.vx;
        m.y += m.vy;
        const int cx = fx_floor(m.x), cy = fx_floor(m.y) + 8;
        if (classify(room, cx, cy).effects & fx_bits::SOLID) {
          m.y = fx_from_int(cy - 12);
          sounds.push_back(sfx::WALL_DEBRIS_B);
          spawned.push_back(explosion(cx, fx_floor(m.y), 0x11, m.z + 1));
          for (int k = 0; k < 6; ++k) {
            Mechanism r;
            r.kind = Kind::FallingRock;
            r.params = random() & 3;
            if (r.params == 3) r.params = 0;
            r.frame = 31 + r.params;
            r.rotating = true;
            r.scale = 0x60;
            r.x = m.x;
            r.y = m.y;
            const int speed = (random() & 0x1F) + 16, angle = random() * 6 + 0x900;
            r.vx = speed * icos(angle);
            r.vy = speed * isin(angle);
            r.facing_left = r.vx > 0;
            r.step = 1;
            made.push_back(r);
          }
          m.gone = true;
        }
        break;
      }
      case Kind::FallingRock: {
        m.x += m.vx;
        m.y += m.vy;
        m.vy += FX(0.125);
        m.rotate -= 0x20;
        if (classify(room, fx_floor(m.x), fx_floor(m.y) + 8).effects & fx_bits::SOLID) {
          spawned.push_back(explosion(fx_floor(m.x), fx_floor(m.y), m.params == 0 ? 0x13 : 0x10, m.z));
          m.gone = true;
        }
        break;
      }
      case Kind::FallingRock2: {
        m.x += m.vx;
        m.y += m.vy;
        m.vy += FX(0.25);
        m.rotate -= 0x20;
        const Collider c = classify(room, fx_floor(m.x), fx_floor(m.y) + kRockFeet[m.params & 3]);
        if (c.effects & fx_bits::SOLID) {
          if (m.vy > FX(4.0)) {
            spawned.push_back(explosion(fx_floor(m.x), fx_floor(m.y), m.params == 0 ? 0x13 : 0x11, m.z));
            m.gone = true;
            break;
          }
          m.y += fx_from_int(c.top);  // onto the surface, and bounce
          m.vy = -m.vy;
          m.vy -= m.vy / 8;
        }
        break;
      }
    }
  }
  for (Mechanism& m : list)
    if (m.kind == Kind::FerryBoat && !m.gone) update_boat(m, p, f);
  for (Mechanism& m : made) {
    m.step = std::max(m.step, 1);
    list.push_back(std::move(m));
  }
  list.erase(std::remove_if(list.begin(), list.end(), [](const Mechanism& m) { return m.gone; }), list.end());
  // The specks fly on (DoorCascadePhysics), until they fall faster than 6.
  for (DoorSpeck& s : specks) {
    if (!s.alive) continue;
    if (s.kind == DoorSpeck::Dust && !s.life) {
      s.life = 1;
      s.vx = -((random() & 0x7F) << 9);
    }
    s.x += s.vx;
    s.y += s.vy;
    if (s.kind == DoorSpeck::Dust) {
      s.vy += FX(5.0 / 32);
      if (fx_floor(s.y) - cam_y > 0x140) s.alive = false;
    } else if (s.kind == DoorSpeck::Pebble) {
      if (--s.life == 0 || fx_floor(s.y) > 160) s.alive = false;
    } else if (s.kind == DoorSpeck::Spark) {
      s.vy += FX(0.125);
      if (--s.life == 0) s.alive = false;
    } else if (s.kind == DoorSpeck::Chip) {
      s.vy += FX(0.125);
      if (fx_floor(s.y) - cam_y > 0x140) s.alive = false;
    } else {
      s.vy += FX(0.25);
      if (s.vy > FX(6)) s.alive = false;
    }
  }
  write_solids(room);
}

Mechanism* Mechanisms::clock_part(int object, Kind kind, int n) {
  for (Mechanism& q : list)
    if (q.object == object && q.kind == kind && q.params == n) return &q;
  return nullptr;
}

// The clock room's controller: its bell, the statues' rules, the hands and
// birdcages following the play time, and the gold and silver rings' opening.
void Mechanisms::update_clock(Mechanism& m, Player& p, int cam_y, CastleFlags& f, uint32_t frame, bool meeting) {
  hush = true;
  const ClockTime t = clock_time(play_frames);
  Mechanism* hands[2] = {clock_part(m.object, Kind::ClockHand, 0), clock_part(m.object, Kind::ClockHand, 1)};
  Mechanism* cages[2] = {clock_part(m.object, Kind::Birdcage, 0), clock_part(m.object, Kind::Birdcage, 1)};
  if (!hands[0] || !hands[1] || !cages[0] || !cages[1]) return;
  // Where Alucard is on the original's screen.
  const int ax = fx_floor(p.x) - cam_x, ay = fx_floor(p.y) - cam_y;
  if (m.bells) {
    if (m.bell_gap) {
      --m.bell_gap;
    } else {
      sounds.push_back(sfx::CLOCK_ROOM_BELL);
      if (--m.bells) m.bell_gap = 64;
    }
  }
  // The right statue goes aside as the stopwatch stops time, the left in
  // even minutes; below y 128 Alucard finds them back in place.
  if (time_stopped && !m.was_stopped) statue_aside[0] = true;
  else if (!time_stopped && ay > 128) statue_aside[0] = false;
  m.was_stopped = time_stopped;
  if (meeting) {  // the meeting's room: each minute's start, wherever he is
    if (t.seconds == 0 && t.frames == 0) statue_aside[1] = !(t.minutes & 1);
  } else if (!(t.minutes & 1)) statue_aside[1] = true;
  else if (ay > 128) statue_aside[1] = false;
  auto show_time = [&] {
    hands[0]->hand = t.minutes * 60;
    hands[1]->hand = t.hours * 300 + t.minutes * 5;
  };
  auto show_cages = [&] {
    cages[0]->open = t.minutes >= 10 && t.minutes < 30;
    cages[1]->open = t.minutes >= 30 && t.minutes < 50;
  };
  // The hands turning over 512 frames, the stones grinding every 32.
  auto spin = [&] {
    if (!(m.timer & 0x1F)) sounds.push_back(sfx::STONE_MOVE_A);
    ++m.timer;
    for (Mechanism* h : hands) h->hand = (h->hand_from + h->hand_turn * m.timer / 512) % 3600;
  };
  auto start_spin = [&](int minute_by, int hour_by) {
    hands[0]->hand_from = hands[0]->hand;
    hands[0]->hand_turn = minute_by;
    hands[1]->hand_from = hands[1]->hand;
    hands[1]->hand_turn = hour_by;
    m.timer = 0;
  };
  if (m.step == 1) {
    if (t.frames == 0) sounds.push_back(sfx::CLOCK_ROOM_TICK);
    show_time();
    // On the hour, a stroke for each hour on the dial.
    if (t.minutes == 0 && t.seconds == 0 && t.frames == 0) m.bells = (t.hours + 11) % 12 + 1;
    show_cages();
    if (!meeting && !f.cen_open && rings && ax >= 48 && ax < 209) {
      m.step = 2;
      m.sub = 0;
    }
    return;
  }
  statue_aside[0] = statue_aside[1] = false;
  if (m.step == 3) {
    // The hands go back to the play time: the minute hand on, the hour back.
    if (m.sub == 0) {
      if (--m.timer) return;
      start_spin(t.minutes * 60 + 1800, -(5400 - (t.hours * 300 + t.minutes * 5)));
      m.sub = 1;
    } else {
      spin();
      if (m.timer >= 0x200) m.step = 1;
    }
    return;
  }
  // The opening: Alucard's buttons are the clock's.
  pad = 0;
  pad_active = true;
  const bool transformed = p.state == PlayerState::Bat || p.state == PlayerState::Mist ||
                           p.state == PlayerState::Wolf || p.state == PlayerState::UnmorphBat ||
                           p.state == PlayerState::UnmorphMist || p.state == PlayerState::UnmorphWolf;
  switch (m.sub) {
    case 0:  // back to himself first
      if (!transformed) {
        m.sub = 1;
      } else if (frame & 1) {
        if (p.state == PlayerState::Bat) pad = BTN_BAT;
        else if (p.state == PlayerState::Mist) pad = BTN_MIST;
        else if (p.state == PlayerState::Wolf) pad = BTN_WOLF;
      }
      break;
    case 1:
      if (p.contact.ground) m.sub = 2;
      break;
    case 2:  // jumping off the stones, to the nearer side
      if (ax > 64 && ax < 128) pad = BTN_LEFT | BTN_JUMP;
      else if (ax >= 128 && ax < 192) pad = BTN_RIGHT | BTN_JUMP;
      else if (p.contact.ground) m.sub = 3;
      break;
    case 3:  // facing the clock
      if (ax < 73) {
        if (p.facing_left) pad = BTN_RIGHT;
      } else if (!p.facing_left) {
        pad = BTN_LEFT;
      }
      m.sub = 4;
      break;
    case 4:
      flash += 16;
      if (flash > 192) m.sub = 5;
      break;
    case 5:
      flash -= 4;
      if (flash < 8) {
        flash = 0;
        m.sub = 6;
      }
      break;
    case 6:
      cages[0]->open = cages[1]->open = true;
      m.timer = 1;
      m.sub = 7;
      break;
    case 7:  // both hands to six o'clock: the minute hand on, the hour back
      if (--m.timer) break;
      start_spin(5400 - hands[0]->hand % 3600, -(hands[1]->hand % 3600 + 1800));
      m.sub = 8;
      break;
    case 8:
      spin();
      if (m.timer >= 0x200) {
        m.bells = 13;
        m.timer = 0x380;
        m.sub = 9;
      }
      break;
    default:
      if (--m.timer) break;
      f.cen_open = true;  // the map draws the way down from now on (castle_map.h)
      m.step = 3;
      m.sub = 0;
      m.timer = 0x140;
      break;
  }
}

uint32_t Mechanisms::hash() const {
  uint32_t h = 2166136261u;
  auto mix = [&](uint32_t v) { h = (h ^ v) * 16777619u; };
  for (const Mechanism& m : list) {
    mix(uint32_t(m.kind) | uint32_t(m.step) << 8 | uint32_t(m.count) << 16);
    mix(uint32_t(m.x)); mix(uint32_t(m.y)); mix(uint32_t(m.rotate)); mix(uint32_t(m.frame) | uint32_t(m.hp) << 8);
    if (m.kind >= Kind::OwLift) mix(uint32_t(m.floor) | uint32_t(m.goal) << 8 | uint32_t(m.called) << 16);
    if (m.kind >= Kind::FerryBoat) { mix(uint32_t(m.pull)); mix(uint32_t(m.swing)); mix(uint32_t(m.oar_frame) | uint32_t(m.lifted) << 8 | uint32_t(m.aboard) << 9); }
  }
  for (const DoorSpeck& s : specks) if (s.alive) { mix(uint32_t(s.x)); mix(uint32_t(s.y)); }
  return h;
}

}  // namespace rq
