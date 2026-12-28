// The Clock Tower's machinery (castle_mechanisms.h, Kinds Ct*): its gears,
// the bone pendulums and the wall gears that open the secret door. Our own
// implementation of the rules of the original's st/nz1 gear, pendulum and
// secret door entities (sotn-decomp: e_gear_horizontal.c, e_gear_large.c,
// e_gear_vertical.c, e_gear_small.c, e_gear_puzzle.c, e_pendulum.c; US).
//
// Every picture is the stage's animation set 1. Places and speeds are the
// original's in room pixels; where it keeps a thing at a fixed place on
// the screen, that place is the room's (its screen place plus the scroll).
//
// - Conveyor gear (gear_horizontal): stood on, it moves Alucard a quarter
//   pixel a frame right (parameter 0) or left, unless a wall stops him.
// - Large sideways gear: turns 8 a frame (4096 a turn), grinding every 128
//   frames. Its rim is a ledge: of the points 54 px from its middle, the
//   one towards Alucard's feet (when they are above the middle) is an 8 by
//   3 box he can stand on, and standing there the rim carries him round.
//   Bat and mist pass through.
// - Small sideways gear: the same with a 14 px rim turning 64 a frame, and
//   it rides up and down at half a pixel a frame between the two heights
//   its parameter's row of nz1.small_gear_range gives.
// - Upright gear (gear_vertical): a pillar 16 by 64; stood on, its top
//   sinks a pixel a frame with him on it, 32 frames, then it is gone for 32
//   frames; stepped off before, it is gone for 16. Then it is whole again.
// - Wall gears (four in room 6): each struck turns 16 a frame for 16
//   frames (a sixteenth of a turn) and then clicks if it now points the way
//   nz1.wall_gear_goals says for its parameter, else clanks. With all four
//   right the secret door slides open, half a pixel a frame, raising dust;
//   turned wrong again, it slides shut. The turns and the door are kept
//   while the stage is (Mechanisms::ct_gears).
// - Pendulum: an anchor at its parameter's place (nz1.pendulum_places; room
//   3 places three of each, which all hang there, so one is made),
//   seven bone links and a weight. The weight swings 96 * sin(t) (t up 24 a
//   frame), each link leaning an eighth more than the one above; at either
//   end the bones creak. The weight's top is a 24 px wide ledge that
//   carries Alucard with it.
//
// - Cracked walls (breakable_wall; parameter 0 room 3's, 1 room 6's): each
//   hit (32 frames apart) swaps in its next stage of tiles; the third
//   opens it for good (NZ1_LOWER/UPPER_WALL_OPEN) and throws eight pieces
//   of rubble. The small walls (breakable_wall_partial) break at the first
//   hit, throw three pieces and leave their parameter's item
//   (nz1.wall_drops), once for good (NZ1_STATUE_ROOM_BREAKABLE_WALLS).
//
// - The bridge (room 10; bridge_trigger, five sections at the places in
//   nz1.bridge_places): stood on within 48 px of its middle, a section's
//   two ends crack over 12 frames (their tiles), its tiles go, and it falls
//   turning, landing with a burst of smoke where nz1.bridge_fallen says,
//   then stays there faded. What of the two outer ones lies below the edge
//   of the pit isn't drawn (EntityBridgeBackgroundPiece, which draws nothing
//   itself: it narrows the picture round them; render.cpp, CtBridgeDraw). Sections 1 and 2 go together. Kept while the
//   stage is (Mechanisms::ct_bridge).
//
// - Pictures: the wall of gears far behind (background_gears; 128 px
//   squares cut from texture page 0xF, its three pictures turning every 6
//   frames, priority 0x20) and the blue over the pools (water_foreground:
//   a see-through box, colour 0x48 0x40 0xC0, priority 0x9A).
//
// TODO(verify) against the original: where the wall of gears lines up
// (ours with the room's corner; the original's with the screen where it
// was made); the bridge's fall (ours stops at its
// resting place, where the original lands on the floor below, at the same
// place), its smoke (the original's opaque puffs; ours the shared
// explosion); our ledges snap Alucard to their top
// where the original pushes him 3 px (1 px small gear) into the rim and lets
// its collision lift him back; the priority of the secret door (the
// stage's 0x80 assumed).
#include <algorithm>
#include <cstdlib>
#include <string>

#include "requiem/castle_mechanisms.h"
#include "requiem/enemy.h"
#include "requiem/game_tables.h"
#include "requiem/player.h"
#include "requiem/sfx_ids.h"
#include "requiem/trig.h"

namespace rq {

namespace {

using Kind = Mechanism::Kind;

const GameTable<int16_t> kPendulumPlaces("nz1.pendulum_places", 6);
const GameTable<int16_t> kSmallGearRange("nz1.small_gear_range", 4);
const GameTable<int16_t> kWallGearGoals("nz1.wall_gear_goals", 4);
const GameTable<uint8_t> kConveyorAnim("nz1.conveyor_anim", 8);
const GameTable<uint16_t> kUprightAnim("nz1.upright_gear_anim", 4);
const GameTable<uint8_t> kBgGearsAnim("nz1.bg_gears_anim", 8);
const GameTable<int16_t> kWaterBoxes("nz1.water_boxes", 28);
const GameTable<int32_t> kWallDrops("nz1.wall_drops", 4);  // the small walls' items, by parameter

const GameTable<int16_t> kBridgePlaces("nz1.bridge_places", 10);  // x, y by section
const GameTable<int16_t> kBridgeFallen("nz1.bridge_fallen", 15);  // x, y, turn where each comes to rest

// A bridge section's two ends at a stage of cracking (1-3; the room's
// "ct_bridge_<n>_<stage>_<end>" swaps), less the end it shares with a
// section already gone (its parameter's high byte, 1 or 2).
void bridge_tiles(Room& room, const Mechanism& m, int stage) {
  const int kept = (m.params >> 8) - 1;
  for (int end = 0; end < 2; ++end)
    if (end != kept)
      room.apply_swap("ct_bridge_" + std::to_string(m.params & 0xF) + "_" + std::to_string(stage) + "_" + std::to_string(end));
}

// A cracked wall's tiles at a stage (0 whole, 3 open): the room's swap.
std::string wall_swap(int params, int stage) {
  return std::string(params ? "ct_upper_wall_" : "ct_lower_wall_") + std::to_string(stage);
}

constexpr int kRimLarge = 54, kRimSmall = 14;
constexpr int kLinks = 7;
constexpr int kDoorShut = 8, kDoorOpen = -16;  // the secret door's x, room px

// Alucard's feet on a ledge whose top is at `top`, within `half` across of x.
bool standing_on(const Player& p, int x, int top, int half) {
  if (!p.contact.ground) return false;
  const int feet = fx_floor(p.y) + sensors::FEET;
  return feet >= top - 2 && feet <= top + 2 && std::abs(fx_floor(p.x) - x) <= half + 4;
}

bool bat_or_mist(const Player& p) {
  return p.state == PlayerState::Bat || p.state == PlayerState::Mist || p.state == PlayerState::UnmorphBat ||
         p.state == PlayerState::UnmorphMist;
}

// A byte animation (frames, picture pairs, ended by 0): steps the pose.
void play_bytes(Mechanism& m, const GameTable<uint8_t>& t) {
  if (!t.loaded()) return;
  if (m.pose_timer > 0 && --m.pose_timer > 0) return;
  if (size_t(m.pose * 2 + 1) >= t.size() || !t[size_t(m.pose * 2)]) m.pose = 0;
  m.pose_timer = t[size_t(m.pose * 2)];
  m.frame = t[size_t(m.pose * 2 + 1)];
  ++m.pose;
}

// A 16-bit animation (picture << 8 | frames, ended by 0).
void play_words(Mechanism& m, const GameTable<uint16_t>& t) {
  if (!t.loaded()) return;
  if (m.pose_timer > 0 && --m.pose_timer > 0) return;
  if (size_t(m.pose) >= t.size() || !t[size_t(m.pose)]) m.pose = 0;
  m.pose_timer = t[size_t(m.pose)] & 0xFF;
  m.frame = t[size_t(m.pose)] >> 8;
  ++m.pose;
}

// Moves Alucard across, unless a wall that way stops him.
void push_across(Player& p, fx dx) {
  if ((dx > 0 && p.contact.wall_right) || (dx < 0 && p.contact.wall_left)) return;
  p.x += dx;
}

// The rim ledge of a sideways gear: the point `rim` px from its middle
// towards Alucard's feet (`feet_dy` below his centre), if that is on the
// gear's upper half; whether he stands there, and if so carries him by
// `turn` round it.
void rim_ledge(Mechanism& m, Player& p, int rim, int feet_dy, int turn, bool can_stand) {
  const int dx = fx_floor(p.x) - fx_floor(m.x), dy = fx_floor(p.y) + feet_dy - fx_floor(m.y);
  const int a = iatan2(dy, dx);
  m.solid_w = 0;
  if (a > 0 && a < 0x800) return;  // below the middle
  const fx ox = icos(a) * rim * 16, oy = isin(a) * rim * 16;
  m.box_dx = fx_floor(ox);
  m.box_dy = fx_floor(oy) - (rim == kRimLarge ? 1 : 0);
  if (!can_stand) return;
  m.solid_w = rim == kRimLarge ? 8 : 6;
  m.solid_h = rim == kRimLarge ? 3 : 2;
  m.solid_dx = m.box_dx;
  m.solid_dy = m.box_dy;
  if (!standing_on(p, fx_floor(m.x) + m.box_dx, fx_floor(m.y) + m.box_dy - m.solid_h, m.solid_w)) return;
  const fx nx = icos(a + turn) * rim * 16, ny = isin(a + turn) * rim * 16;
  if (rim == kRimLarge) push_across(p, nx - ox);
  else p.x += nx - ox;
  p.y += ny - oy;
}

}  // namespace

bool Mechanisms::spawn_clock_tower(Mechanism& m, const Room::Object& o, Room& room, const CastleFlags& f) {
  switch (m.kind) {
    case Kind::CtWall: {
      // Its tiles as it stands (whole, or open for good).
      const bool open = m.params ? f.nz1_upper_wall : f.nz1_lower_wall;
      room.apply_swap(wall_swap(m.params, open ? 3 : 0));
      if (open) return true;
      m.hit_state = 2;
      m.half_w = 0x10;
      m.half_h = 0x20;
      m.hp = 0x7FFF;
      break;
    }
    case Kind::CtSmallWall: {
      const int k = std::clamp(o.params, 0, 3);
      if (f.nz1_statue_walls & (1 << k)) {
        room.apply_swap("ct_small_wall_" + std::to_string(k));
        return true;
      }
      m.hit_state = 2;
      m.half_w = 8;
      m.half_h = 0x18;
      m.hp = 0x7FFF;
      break;
    }
    case Kind::CtConveyor:
      m.z = 0x6C;
      m.solid_w = 0x20;
      m.solid_h = 8;
      play_bytes(m, kConveyorAnim);
      break;
    case Kind::CtLargeGear:
      m.z = 0x6C;
      m.frame = 3;
      m.rotating = true;
      m.timer = 0x80;
      break;
    case Kind::CtSmallGear:
      m.z = 0x6C;
      m.frame = 0xC;
      m.rotating = true;
      m.vy = FX(0.5);
      break;
    case Kind::CtUprightGear:
      m.z = 0x6C;
      m.rotating = true;
      m.rotate = 0x400;
      m.solid_w = 8;
      m.solid_h = 0x20;
      m.solid_block = true;
      play_words(m, kUprightAnim);
      break;
    case Kind::CtWallGear: {
      const int k = std::clamp(o.params, 0, 3);
      m.z = 0x6C;
      m.frame = 0xC;
      m.rotating = true;
      m.rotate = ct_gear_turn[k] & 0xF00;
      m.hit_state = 2;
      m.half_w = m.half_h = 0x10;
      m.hp = 0x7FFF;
      break;
    }
    case Kind::CtSecretDoor: {
      const bool open = ct_gears == 0xF;
      m.frame = 7;
      m.x = fx_from_int(open ? kDoorOpen : kDoorShut);
      m.step = open ? 2 : 1;
      m.solid_w = 8;
      m.solid_h = 0x20;
      m.solid_block = true;
      break;
    }
    case Kind::CtBridge: {
      // Room 10's five bridge sections, each placed several times: one each.
      const int k = o.params & 0xF;
      if (!kBridgePlaces.loaded() || !kBridgeFallen.loaded() || k > 4) return false;
      for (const Mechanism& other : list)
        if (other.kind == Kind::CtBridge && (other.params & 0xF) == k) return true;
      m.frame = 1;
      m.z = 0x5F;
      m.x = fx_from_int(kBridgePlaces[size_t(k * 2)]);
      m.y = fx_from_int(kBridgePlaces[size_t(k * 2 + 1)]);
      if (ct_bridge & (1 << k)) {  // fallen already: where it came to rest
        bridge_tiles(room, m, 3);
        room.apply_swap("ct_bridge_" + std::to_string(k) + "_drop");
        if (k == 0 || k == 3) m.z = 0x6E;
        m.x = fx_from_int(kBridgeFallen[size_t(k * 3)]);
        m.y = fx_from_int(kBridgeFallen[size_t(k * 3 + 1)]);
        m.rotate = kBridgeFallen[size_t(k * 3 + 2)];
        m.rotating = true;
        m.shade = 0x40;
        m.step = 16;
      }
      break;
    }
    case Kind::CtBgGears:
      // One wall of gears for the room, however many the room places.
      for (const Mechanism& other : list)
        if (other.kind == Kind::CtBgGears) return true;
      m.z = 0x20;
      play_bytes(m, kBgGearsAnim);
      break;
    case Kind::CtClouds:
      // One sky for the room, drawn at 0x16 (the moon at 0x1C).
      for (const Mechanism& other : list)
        if (other.kind == Kind::CtClouds) return true;
      m.z = 0x16;
      break;
    case Kind::CtWater: {
      // A box of see-through blue over a pool (parameter: its row of
      // nz1.water_boxes: x, y, width, height).
      const size_t row = size_t(std::clamp(o.params, 0, 6)) * 4;
      if (!kWaterBoxes.loaded()) return false;
      m.x = fx_from_int(kWaterBoxes[row]);
      m.y = fx_from_int(kWaterBoxes[row + 1]);
      m.half_w = kWaterBoxes[row + 2];  // its width and height (not a hit box: hit_state stays 0)
      m.half_h = kWaterBoxes[row + 3];
      m.z = 0x9A;
      break;
    }
    case Kind::CtPendulum: {
      if (!kPendulumPlaces.loaded()) return false;
      // The room places three of each; all hang from the same two places.
      for (const Mechanism& other : list)
        if (other.kind == Kind::CtPendulum && other.params == m.params) return true;
      const size_t row = o.params ? 3 : 0;
      m.x = fx_from_int(kPendulumPlaces[row]);
      m.y = fx_from_int(kPendulumPlaces[row + 1]);
      m.hand = kPendulumPlaces[row + 2];  // the weight's swing angle
      m.frame = 13;
      list.push_back(m);
      // Its links and weight follow it in the list, each hung from the one before.
      Mechanism part = m;
      part.object = -1;
      part.rotating = true;
      part.kind = Kind::CtPendulumLink;
      part.frame = 0xA;
      for (int i = 0; i < kLinks; ++i) list.push_back(part);
      part.kind = Kind::CtPendulumWeight;
      part.frame = 0xB;
      part.hit_state = 1;
      part.half_w = part.half_h = 0xC;
      part.solid_w = 0xC;
      part.solid_h = 0xC;
      list.push_back(part);
      return true;
    }
    default:
      return false;
  }
  list.push_back(m);
  return true;
}

void Mechanisms::update_clock_tower(size_t i, bool hit, Room& room, Player& p, CastleFlags& f,
                                    const std::function<int()>& random) {
  Mechanism& m = list[i];
  const int sx = fx_floor(m.x), sy = fx_floor(m.y);
  // Rubble from a broken wall (the laboratory's WallDebris; parameter 1
  // throws it to the right).
  auto rubble = [&](int dx, int dy, int params) {
    Enemy d;
    d.kind = EnemyKind::WallDebris;
    d.x = fx_from_int(sx + dx);
    d.y = fx_from_int(sy + dy);
    d.params = params;
    d.z = m.z;
    d.flags = eflag::DESTROY_OFF;
    spawned.push_back(d);
  };
  switch (m.kind) {
    case Kind::CtWall:
      if (m.step == 1 && hit) {
        sounds.push_back(sfx::WALL_DEBRIS_B);
        m.step = 2;
      } else if (m.step == 2) {
        // Each hit opens it a stage further; the third for good.
        ++m.count;
        room.apply_swap(wall_swap(m.params, m.count));
        spawned.push_back(make_explosion(sx, sy, 0x13, m.z + 2));
        m.timer = 0x20;
        m.step = 3;
        if (m.count == 3) {
          (m.params ? f.nz1_upper_wall : f.nz1_lower_wall) = true;
          for (int k = 0; k < 8; ++k) rubble(random() & 0xF, (random() & 0x3F) - 0x20, m.params);
          m.gone = true;
          m.hit_state = 0;
        }
      } else if (m.step == 3 && --m.timer <= 0) {
        m.step = 1;
      }
      break;
    case Kind::CtSmallWall:
      if (m.step == 1 && hit) {
        sounds.push_back(sfx::WALL_DEBRIS_B);
        m.step = 2;
      } else if (m.step == 2) {
        const int k = std::clamp(m.params, 0, 3);
        room.apply_swap("ct_small_wall_" + std::to_string(k));
        m.hit_state = 0;
        spawned.push_back(make_explosion(sx, sy, 0x13, m.z + 2));
        for (int n = 0; n < 3; ++n) rubble(0, (random() & 0x1F) - 0x10, 1);
        f.nz1_statue_walls |= uint8_t(1 << k);
        if (kWallDrops.loaded()) spawned.push_back(make_drop(0x80 + kWallDrops[size_t(k)], sx, sy));
        m.gone = true;
      }
      break;
    case Kind::CtConveyor:
      play_bytes(m, kConveyorAnim);
      if (standing_on(p, fx_floor(m.x), fx_floor(m.y) - m.solid_h, m.solid_w))
        push_across(p, m.params ? -FX(0.25) : FX(0.25));
      break;
    case Kind::CtLargeGear:
      m.rotate = (m.rotate + 8) & 0xFFF;
      if (--m.timer <= 0) {
        m.timer = 0x80;
        sounds.push_back(sfx::CLOCK_TOWER_GEAR);
      }
      rim_ledge(m, p, kRimLarge, 26, 8, !bat_or_mist(p));
      break;
    case Kind::CtSmallGear: {
      // The gear's own rise or fall carries him first.
      const bool riding = m.solid_w && standing_on(p, fx_floor(m.x) + m.box_dx,
                                                   fx_floor(m.y) + m.box_dy - m.solid_h, m.solid_w);
      m.rotate = (m.rotate + 64) & 0xFFF;
      m.y += m.vy;
      if (riding) p.y += m.vy;
      if (kSmallGearRange.loaded()) {
        const size_t row = size_t(std::clamp(m.params, 0, 1)) * 2;
        if (fx_floor(m.y) < kSmallGearRange[row]) m.vy = FX(0.5);
        if (fx_floor(m.y) > kSmallGearRange[row + 1]) m.vy = -FX(0.5);
      }
      rim_ledge(m, p, kRimSmall, 25, 64, true);
      break;
    }
    case Kind::CtUprightGear:
      play_words(m, kUprightAnim);
      // step 1 whole; 2 sinking under him (timer: px left); 3 gone (count: frames left).
      if (m.step == 1) {
        m.solid_w = 8;
        m.solid_h = 0x20;
        m.solid_dy = 0;
        if (standing_on(p, fx_floor(m.x), fx_floor(m.y) - 0x20, 8)) {
          m.timer = 0x20;
          m.step = 2;
        }
      } else if (m.step == 2) {
        const bool on = standing_on(p, fx_floor(m.x), fx_floor(m.y) + m.solid_dy - m.solid_h, 8);
        if (--m.timer <= 0) {
          m.count = 0x20;
          m.step = 3;
          m.solid_w = 0;
        } else if (!on) {
          m.count = 0x10;
          m.step = 3;
          m.solid_w = 0;
        } else {
          // The box shrinks to its middle: its top comes down a pixel.
          m.solid_h = m.timer;
          p.y += FX(1);
        }
      } else if (m.step == 3) {
        m.solid_w = 0;
        if (--m.count <= 0) m.step = 1;
      }
      break;
    case Kind::CtWallGear: {
      const int k = std::clamp(m.params, 0, 3);
      if (m.step == 1) {
        m.hit_state = 2;
        if (hit) {
          m.count = 16;
          m.step = 2;
        }
        ct_gear_turn[k] = m.rotate;
      } else if (m.step == 2) {
        m.hit_state = 0;
        m.rotate += 16;
        if (--m.count <= 0) {
          m.rotate &= 0xFFF;
          if (kWallGearGoals.loaded() && m.rotate == kWallGearGoals[size_t(k)]) {
            ct_gears |= 1 << k;
            sounds.push_back(sfx::SWITCH_CLICK);
          } else {
            ct_gears &= ~(1 << k);
            sounds.push_back(sfx::LEVER_METAL_BANG);
          }
          m.step = 1;
        }
      }
      break;
    }
    case Kind::CtSecretDoor: {
      const bool want_open = ct_gears == 0xF;
      auto dust = [&]() {
        Enemy e = make_intense_explosion(fx_floor(m.x) - (random() & 7), fx_floor(m.y) + 0x20, 0x10, 0x88);
        spawned.push_back(e);
      };
      // step 1 shut (sub 1: opening), 2 open (sub 1: shutting).
      if (m.step == 1) {
        if (m.sub == 0 && want_open) {
          sounds.push_back(sfx::STONE_MOVE_B);
          m.sub = 1;
        } else if (m.sub == 1) {
          m.x -= FX(0.5);
          dust();
          if (fx_floor(m.x) < -15) {
            m.step = 2;
            m.sub = 0;
          }
        }
      } else if (m.step == 2) {
        if (m.sub == 0 && !want_open) {
          sounds.push_back(sfx::STONE_MOVE_B);
          m.sub = 1;
        } else if (m.sub == 1) {
          m.x += FX(0.5);
          dust();
          if (fx_floor(m.x) > 7) {
            m.step = 1;
            m.sub = 0;
          }
        }
      }
      room.apply_swap(want_open ? "ct_door_open" : "ct_door_shut");
      break;
    }
    case Kind::CtBridge: {
      const int k = m.params & 0xF;
      if (m.step == 1) {
        // Stood on near its middle (or its bit set by its neighbour): it goes.
        const int dx = std::abs(sx - fx_floor(p.x)), dy = sy - fx_floor(p.y);
        if (!((dx < 0x30 && dy >= 0 && dy < 0x40 && p.contact.ground) || (ct_bridge & (1 << k)))) break;
        ct_bridge |= 1 << k;
        // Sections 1 and 2 share an end: either takes the other with it,
        // and the second to go keeps the shared end's tiles as they are.
        if (k == 1 || k == 2) {
          const int other = k == 1 ? 2 : 1;
          m.params = (ct_bridge & (1 << other)) ? (k << 8 | k) : k;
          ct_bridge |= 1 << other;
        }
        m.pose = 1;
        m.pose_timer = 1;
        sounds.push_back(sfx::WALL_DEBRIS_B);
        m.step = 2;
      } else if (m.step == 2) {
        // Its ends crack, a stage every 4 frames.
        if (--m.pose_timer <= 0) {
          m.pose_timer = 4;
          bridge_tiles(room, m, m.pose);
          if (++m.pose > 3) m.step = 3;
        }
      } else if (m.step == 3) {
        room.apply_swap("ct_bridge_" + std::to_string(k) + "_drop");
        const int kept = (m.params >> 8) - 1;
        for (int side = 0; side < 2; ++side)
          if (side != kept) spawned.push_back(make_explosion(sx - 64 + side * 128, sy, 0x13, m.z + 2));
        m.vy = FX(2);
        m.rotating = true;
        if (k == 0 || k == 3) m.z = 0x6E;
        m.step = 4;
      } else if (m.step == 4) {
        // Falls, turning, to where it comes to rest below.
        const int side = m.params >> 8;
        m.rotate += side == 1 ? -8 : side == 2 ? 8 : -4;
        m.y += m.vy;
        if (m.vy < FX(6)) m.vy += FX(0.25);
        if (kBridgeFallen.loaded() && fx_floor(m.y) >= kBridgeFallen[size_t(k * 3 + 1)]) {
          m.y = fx_from_int(kBridgeFallen[size_t(k * 3 + 1)]);
          sounds.push_back(sfx::FIREBALL_SHOT_A);
          for (int n = 0; n < 16; ++n)
            spawned.push_back(make_explosion(sx + (random() & 0x7F) - 64, fx_floor(m.y) + (random() & 0xF) + 12, 0x10, 0x72));
          m.shade = 0x40;
          m.step = 16;
        }
      }
      break;
    }
    case Kind::CtBgGears:
      play_bytes(m, kBgGearsAnim);
      break;
    case Kind::CtClouds:
      // The drift (sub: 16.16 px, 1.5 a frame) and the two sways (timer
      // up and down, count side to side), wound back a column at a time.
      m.sub += 0x18000;
      m.timer += 0x30;
      m.count += 0x40;
      if ((m.sub >> 16) > 0x80) {
        m.sub -= 0x800000;
        m.timer -= 0x500;
        m.count -= 0x8C0;
      }
      break;
    case Kind::CtPendulum:
      m.count = isin(m.hand) * 96 >> 12;  // the lean passed down the chain
      m.hand = (m.hand + 0x18) & 0xFFF;
      if ((m.hand & 0x7FF) < 0x18) sounds.push_back(sfx::BONE_CREAK);
      break;
    case Kind::CtPendulumLink: {
      const Mechanism& up = list[i - 1];
      int lean = up.count;
      lean += lean / 8;
      m.count = lean;
      m.rotate = lean;
      m.x = up.x + icos(lean + 0x400) * 16 * 16;
      m.y = up.y + isin(lean + 0x400) * 16 * 16;
      break;
    }
    case Kind::CtPendulumWeight: {
      const Mechanism& up = list[i - 1];
      const fx was_x = m.x, was_y = m.y;
      const bool on = standing_on(p, fx_floor(m.x), fx_floor(m.y) - m.solid_h, m.solid_w);
      m.count = up.count;
      m.rotate = up.count;
      m.x = up.x + icos(up.count + 0x400) * 0x18 * 16;
      m.y = up.y + isin(up.count + 0x400) * 0x18 * 16;
      if (on) {
        p.x += fx_from_int(fx_floor(m.x) - fx_floor(was_x));
        p.y += fx_from_int(fx_floor(m.y) - fx_floor(was_y));
      }
      break;
    }
    default:
      break;
  }
}

}  // namespace rq
