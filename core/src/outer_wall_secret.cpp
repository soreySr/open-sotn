// The Outer Wall's cracked wall and the lift hidden behind it; see
// castle_mechanisms.h.
//
// Room 6 has a wall two tiles wide that two blocks above its foot take
// hits for. Every 9 points of damage they take between them chips stones
// off it and cracks it further (its picture); each block, worn through,
// blows apart and opens its half of the wall. With both gone the wall is
// open for good (castle flag no1_wall) and a pot roast drops out.
//
// Behind it is a lift. Standing on it without moving for 1024 frames sends
// it down through the floor, carrying Alucard into the room below, where it
// stops on the ground. Stepping onto it there again carries him back up to
// where it started.
//
// Behaviour from the decomp: st/no1/e_secrets.c. This is our own
// implementation of it.
#include <algorithm>
#include <cstdlib>
#include <string>

#include "requiem/castle_mechanisms.h"
#include "requiem/collision.h"
#include "requiem/enemy.h"
#include "requiem/game_tables.h"
#include "requiem/player.h"
#include "requiem/sfx_ids.h"

namespace rq {

namespace {

using Kind = Mechanism::Kind;

constexpr int kItemDrop = 0x80;  // make_drop: equipment from 0x80
constexpr int kPotRoast = 0x43;

// The chips thrown at each crack (x, y speeds, 16.16), the stones a
// broken block throws (the same) and their sizes and turning speeds, and
// where a falling chip feels for the floor.
const GameTable<int32_t> kChipSpeeds("no1.chip_speeds", 12);
const GameTable<int32_t> kStoneSpeeds("no1.stone_speeds", 10);
const GameTable<int16_t> kStoneSizes("no1.stone_sizes", 6);
const GameTable<int16_t> kStoneSpins("no1.stone_spins", 6);
const GameTable<int16_t> kChipFeet("no1.chip_feet", 2);

// The wall's pictures run from its first (whole) to its last (open); the
// tile swaps of room 6 are named after them: "ow_wall_0".."ow_wall_5".
constexpr int kWallFirst = 0x4B, kWallLast = 0x50;
constexpr int kCracksMax = kWallFirst + 2;

// The floor the lift goes through, in its two rooms: from the top of the
// tiles "ow_lift_open" changes down, and to the foot of "ow_lift_hole_open"'s.
constexpr int kFloorTop = 12 * 16, kCeilingFoot = 4 * 16;
constexpr int kShaftHalf = 16;  // the way through is two tiles wide

std::string wall_swap(int frame) { return "ow_wall_" + std::to_string(frame - kWallFirst); }

bool in_form(const Player& p) {
  return p.state == PlayerState::Bat || p.state == PlayerState::Mist || p.state == PlayerState::Wolf;
}

// Alucard standing on top of the lift (the original's
// GetPlayerCollisionWith, its "standing" answer).
bool riding(const Player& p, const Mechanism& m) {
  if (!m.solid_w) return false;
  const int feet = fx_floor(p.y) + sensors::FEET, top = fx_floor(m.y) - m.solid_h;
  return p.vy >= 0 && feet >= top - 2 && feet <= top + 2 && std::abs(fx_floor(p.x) - fx_floor(m.x)) <= m.solid_w;
}

// The demo hold: no buttons this frame.
void still(Mechanisms& ms) {
  ms.pad = 0;
  ms.pad_active = true;
}

}  // namespace

Mechanisms::Rows Mechanisms::rows_hiding(const Player& p) const {
  constexpr int kFar = 0x4000;
  for (const Mechanism& m : list)
    if (m.kind == Kind::OwSecretLift && m.open && std::abs(fx_floor(p.x) - fx_floor(m.x)) <= kShaftHalf)
      return m.params ? Rows{-kFar, kCeilingFoot} : Rows{kFloorTop, kFar};
  return {};
}

void Mechanisms::spawn_outer_wall_secret(Mechanism& m, Room& room, const Player& p, const CastleFlags& f) {
  switch (m.kind) {
    case Kind::OwWall: {
      m.z = 0x70;
      m.frame = f.no1_wall ? kWallLast : kWallFirst;
      m.step = f.no1_wall ? 5 : 1;
      room.apply_swap(wall_swap(m.frame));
      list.push_back(m);
      if (f.no1_wall) break;
      // The two blocks that take its hits: the top one (1) 48 px up, the
      // lower (2) 24 px up, each a box 32 x 24 centred 12 px above that.
      for (const int part : {1, 2}) {
        Mechanism b = m;
        b.kind = Kind::OwWallPiece;
        b.params = part;
        b.y -= fx_from_int(part == 1 ? 0x30 : 0x18);
        b.frame = 0;
        b.hp = b.timer = 0x18;
        b.hit_state = 2;
        b.half_w = 0x10;
        b.half_h = 0xC;
        b.box_dy = -0xC;
        list.push_back(b);
      }
      break;
    }
    case Kind::OwSecretLift: {
      m.z = 0x6A;
      m.frame = 0x66;
      m.solid_w = 16;
      m.solid_h = 8 - m.params;
      m.timer = 0;
      // Carried here from the other room. The original finds him standing
      // on it where it comes in (y 48 below, 0xEE above); our room change
      // leaves him higher or lower than that, so he is put back on it on
      // its first frame, behind the fade. TODO(verify) against the original.
      const bool arriving = lift_rider && std::abs(fx_floor(p.x) - fx_floor(m.x)) < 16;
      if (arriving && !m.params) m.y = fx_from_int(0xEE);
      m.count = arriving;
      const bool on = arriving || (!in_form(p) && riding(p, m));
      if (m.params) {
        // The lower room's: carrying him on down if he came in on it.
        m.open = on;
        room.apply_swap(on ? "ow_lift_hole_open" : "ow_lift_hole_shut");
        m.step = on ? 3 : 5;
      } else {
        room.apply_swap("ow_lift_shut");
        if (f.no1_rising) {
          m.y = fx_from_int(0xEE);  // coming back up from below
          if (on) {
            room.apply_swap("ow_lift_open");
            m.open = true;
            m.step = 6;
          }
        }
      }
      list.push_back(m);
      break;
    }
    default:
      break;
  }
}

void Mechanisms::update_outer_wall_secret(Mechanism& m, bool hit, Room& room, Player& p, int cam_y, CastleFlags& f,
                                          const std::function<int()>& random, std::vector<Mechanism>& made) {
  const int sx = fx_floor(m.x), sy = fx_floor(m.y);
  auto wall = [&]() -> Mechanism* {
    for (Mechanism& w : list)
      if (w.kind == Kind::OwWall && w.object == m.object) return &w;
    return nullptr;
  };
  switch (m.kind) {
    case Kind::OwWall: {
      if (m.step == 1) {
        if (m.count > 8) {  // the damage the blocks took since the last crack
          m.count = 0;
          for (int k = 0; k < 5; ++k) {
            Mechanism c;
            c.kind = Kind::OwChip;
            c.object = -1;
            c.step = 1;
            c.params = k;
            c.x = fx_from_int(sx + 0x10);
            c.y = fx_from_int(sy - 0x30);
            c.vx = kChipSpeeds[size_t(k * 2)];
            c.vy = kChipSpeeds[size_t(k * 2 + 1)];
            c.count = 8;
            c.z = m.z;
            made.push_back(c);
          }
          if (m.frame < kCracksMax) ++m.frame;
        }
        if (m.sub) {  // a block worn through: open its half
          sounds.push_back(sfx::WALL_DEBRIS_B);
          m.step = m.sub == 3 ? 2 : m.sub + 1;
        }
      } else if (m.step == 2 || m.step == 3) {
        // The top half open (2) waits for the lower block, or the other way.
        m.frame = m.step == 2 ? kWallLast - 1 : kWallLast - 2;
        if (m.sub & (m.step == 2 ? 2 : 1)) {
          sounds.push_back(sfx::WALL_DEBRIS_B);
          m.step = 4;
        }
      } else if (m.step == 4) {
        m.frame = kWallLast;
        f.no1_wall = true;
        spawned.push_back(make_drop(kItemDrop + kPotRoast, sx, sy - 0x30));
        m.step = 5;
      } else {
        m.frame = kWallLast;
      }
      room.apply_swap(wall_swap(m.frame));
      break;
    }
    case Kind::OwWallPiece: {
      if (hit) sounds.push_back(sfx::EXPLODE_FAST_B);
      Mechanism* w = wall();
      if (m.step == 1) {
        if (m.hp != m.timer) {
          if (w) w->count += m.timer - m.hp;
          m.timer = m.hp;
        }
        if (m.dead) {
          if (w) w->sub |= m.params;
          m.hit_state = 0;
          m.step = 2;
        }
      } else if (m.step == 2) {
        // Blown apart: a puff, three bursts in a row and five stones.
        spawned.push_back(make_explosion(sx, sy - 8, 0x13, m.z + 2));
        for (int k = 0; k < 3; ++k) spawned.push_back(make_intense_explosion(sx + k * 0x10 - 0x10, sy, 0x10, m.z + 2));
        for (int k = 0; k < 5; ++k) {
          Mechanism s;
          s.kind = Kind::OwStone;
          s.object = -1;
          s.step = 1;
          s.params = k;
          const int dx = random() & 3;
          const int dy = random() & 7;
          s.x = fx_from_int(sx + k * 8 - 0x10 + dx);
          s.y = fx_from_int(sy - dy - 0x14);
          s.vx = kStoneSpeeds[size_t(k * 2)];
          s.vy = kStoneSpeeds[size_t(k * 2 + 1)];
          s.count = kStoneSizes[size_t(k)];
          s.z = m.z;
          made.push_back(s);
        }
        m.gone = true;
      }
      break;
    }
    case Kind::OwChip: {
      // Falls (a little lighter than most things) and is gone once it
      // lands without much bounce.
      if (m.vy < FX(6)) m.vy += FX(0.25);
      m.x += m.vx;
      m.y += m.vy;
      m.rotate = (m.rotate + 0x180) & 0xFFF;
      if (m.vy >= 0) {
        const Collider c = classify(room, fx_floor(m.x) + kChipFeet[0], fx_floor(m.y) + kChipFeet[1]);
        if (c.effects & fx_bits::SOLID) {
          m.y += fx_from_int(c.top);
          m.vy = -m.vy / 2;
          if (m.vy > -FX(1)) { m.gone = true; break; }
        }
      }
      m.vy -= FX(0.0625);
      break;
    }
    case Kind::OwStone: {
      m.rotate = (m.rotate + kStoneSpins[size_t(m.params)]) & 0xFFF;
      m.x += m.vx;
      m.y += m.vy;
      m.vy += FX(0.125);
      if (m.vy < 0) break;
      const Collider c = classify(room, fx_floor(m.x), fx_floor(m.y) + m.count / 2 - 2);
      if (c.effects & fx_bits::SOLID) {
        m.y += fx_from_int(c.top);
        m.vx += FX(0.25);
        m.vy = -m.vy / 2;
        if (m.vy > -FX(0.25)) {
          if (m.count > 6) spawned.push_back(make_intense_explosion(fx_floor(m.x), fx_floor(m.y), 0x10, m.z + 2));
          m.gone = true;
        }
      }
      break;
    }
    case Kind::OwSecretLift: {
      const bool form = in_form(p);
      m.solid_w = form ? 0 : 16;  // not there for the bat, mist or wolf
      if (m.count) {  // just carried in: onto it
        p.y = m.y - fx_from_int(sensors::FEET + m.solid_h);
        p.vy = 0;
        m.count = 0;
      }
      const bool on = !form && riding(p, m);
      const bool centred = std::abs(sx - fx_floor(p.x)) < 6;
      auto carry = [&](int d) {
        m.y += fx_from_int(d);
        if (on) p.y += fx_from_int(d);
        lift_rider = on;
      };
      lift_rider = false;
      switch (m.step) {
        case 1:  // waiting for him to stand still on it
          if (on && centred) {
            m.timer = (m.timer - 1) & 0xFFFF;
            if (!m.timer) { still(*this); m.step = 2; }
          } else {
            m.timer = 0x400;
          }
          break;
        case 2:
          if (!m.params) {
            room.apply_swap(wall_swap(kWallLast));
            room.apply_swap("ow_lift_open");
          }
          m.open = true;
          still(*this);
          f.no1_rising = true;
          sounds.push_back(sfx::BAD_LUCK_JINGLE);
          m.step = 3;
          break;
        case 3:  // going down
          still(*this);
          carry(1);
          if (m.params && (classify(room, sx, fx_floor(m.y) + 8).effects & fx_bits::SOLID)) {
            pad_active = false;
            m.step = 4;
          }
          break;
        case 4:  // down: the hole above shuts, and it waits for him to step off
          room.apply_swap("ow_lift_hole_shut");
          m.open = false;
          if (!on) m.step = 5;
          break;
        case 5:  // stepping on carries him up
          if (on && centred) {
            still(*this);
            carry(-1);
            room.apply_swap("ow_lift_hole_open");
            m.open = true;
          } else if (f.no1_rising) {
            m.y = fx_from_int(0xB4 + cam_y);
          }
          break;
        case 6:  // coming back up to its place behind the wall
          still(*this);
          carry(-1);
          if (fx_floor(m.y) < 0xC7) {
            m.y = fx_from_int(0xC7);
            f.no1_rising = false;
            room.apply_swap("ow_lift_shut");
            m.open = false;
            m.step = 1;
          }
          break;
      }
      // TODO(verify): the original also nudges the camera with the lift
      // (shoveY), and keeps the whole of Alucard behind the tiles while he
      // rides it (ours only where he is in the floor: rows_hiding).
      break;
    }
    default:
      break;
  }
}

}  // namespace rq
