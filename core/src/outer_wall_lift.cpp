// The Outer Wall's lift; see castle_mechanisms.h.
//
// One cage runs up and down the shaft in the tower (room 13) between three
// floors. Until the lever at the top of the tower is struck round, the
// doors onto the shaft stay shut. Once it is: standing in the cage and
// pressing up or down sends it a floor that way, carrying Alucard crouched
// inside; waiting a moment by a shut door outside calls it to that floor.
// It sets off slowly and speeds up, bangs past a middle floor and settles
// back onto it, or crashes into the shaft's top or bottom and bounces.
// The doors open while it stands at their floor.
//
// Behaviour from the decomp: st/no1/unk_3B5E0.c (the doors, the cage and
// its rope), unk_38F50.c (the gears), unk_39184.c (the lever) and
// unk_40E98.c (the notice). This is our own implementation of it.
#include <algorithm>
#include <cstdlib>
#include <string>

#include "requiem/anim_pairs.h"
#include "requiem/castle_mechanisms.h"
#include "requiem/collision.h"
#include "requiem/enemy.h"
#include "requiem/game_tables.h"
#include "requiem/input.h"
#include "requiem/player.h"
#include "requiem/sfx_ids.h"
#include "requiem/trig.h"

namespace rq {

namespace {

using Kind = Mechanism::Kind;

// The floors' heights in the room (the cage's y at each, lowest first),
// the cage's doors shutting as it sets off and opening where it stops,
// and the nine gears' first pictures and their turning (each animation in
// turn, four-byte aligned, in one table).
const GameTable<int16_t> kLiftFloors("no1.lift_floors", 4);
const GameTable<uint8_t> kLiftShut("no1.lift_shut", 10);
const GameTable<uint8_t> kLiftOpen("no1.lift_open", 10);
const GameTable<uint8_t> kGearFrames("no1.gear_frames", 9);
const GameTable<uint8_t> kGearTurns("no1.gear_turns", 80);

constexpr int kFloors = 3;
constexpr int kCallWait = 0x20;     // frames by a door before it calls the cage
constexpr int kGrateRises = 20, kGrateSinks = 14;  // px its upper and lower parts go
constexpr int kLeverStop = 0x20;    // the lever's turn when it has gone over (4096 a turn)
constexpr int kLeverStart = -0x80;
constexpr int kNoticeFrames = 0x1E0;

int animate(Mechanism& m, const uint8_t* f) { return play_pairs(m.pose, m.pose_timer, m.frame, f); }

// Gear k's turning: the k-th animation in the table.
const uint8_t* gear_turn(int k) {
  if (!kGearTurns.loaded()) return nullptr;
  size_t at = 0;
  for (int n = 0; n < k; ++n) {
    while (at + 1 < kGearTurns.size() && kGearTurns[at] != 0) at += 2;
    at = (at + 2 + 3) & ~size_t(3);  // past its end, to the next word
    if (at >= kGearTurns.size()) return nullptr;
  }
  return kGearTurns.data() + at;
}

std::string door_swap(int floor, bool open) {
  return "lift_door_" + std::to_string(floor) + (open ? "_open" : "_shut");
}

// Alucard held still in the cage: his buttons are its own (down while it
// runs, so he crouches), and nothing hurts him.
void hold(Mechanisms& ms, Player& p, uint16_t pad) {
  ms.pad = pad;
  ms.pad_active = true;
  p.vx = p.vy = 0;
  p.invincible_timer = std::max(p.invincible_timer, 0x20);
}

}  // namespace

void Mechanisms::spawn_outer_wall(Mechanism& m, const Room::Object& o, Room& room, const CastleFlags& f) {
  switch (m.kind) {
    case Kind::OwLift:
      // The cage: at the floor of the object that brought it in.
      m.floor = m.goal = std::clamp(o.params, 0, kFloors - 1);
      m.frame = 0x40;
      m.z = 0xA4;
      m.step = 2;
      list.push_back(m);
      break;
    case Kind::OwLiftDoor:
      m.floor = std::clamp(o.params, 0, kFloors - 1);
      m.open = false;
      room.apply_swap(door_swap(m.floor, false));
      m.timer = 0;
      m.z = 0x69;
      list.push_back(m);
      break;
    case Kind::OwLiftLever: {
      // Its base, and the handle 16 px below that turns about its end;
      // struck three times it goes over. Already over: it stays there.
      m.frame = 28;
      m.z = 0x6C;
      m.step = 0;
      list.push_back(m);
      Mechanism h = m;
      h.kind = Kind::OwLiftHandle;
      h.y += fx_from_int(0x10);
      h.frame = 29;
      h.rotating = true;
      h.rotate = f.no1_lift ? kLeverStop : kLeverStart;
      h.hit_state = f.no1_lift ? 0 : 2;
      h.half_w = 6;
      h.half_h = 18;
      h.step = f.no1_lift ? 2 : 1;
      h.sub = 0;
      list.push_back(h);
      break;
    }
    case Kind::OwLiftGear:
      m.frame = kGearFrames.loaded() ? kGearFrames[size_t(std::clamp(o.params, 0, 8))] : 0;
      m.z = 0x6A;
      list.push_back(m);
      break;
    default:
      break;
  }
}

void Mechanisms::update_outer_wall(Mechanism& m, bool hit, Room& room, Player& p, CastleFlags& f,
                                   const std::function<int()>& random) {
  const int sx = fx_floor(m.x);
  switch (m.kind) {
    case Kind::OwLiftGear:
      if (f.no1_lift)
        if (const uint8_t* turn = gear_turn(std::clamp(m.params, 0, 8))) animate(m, turn);
      break;

    case Kind::OwLiftLever:
      break;  // moved by its handle

    case Kind::OwLiftHandle: {
      if (m.timer > 0) --m.timer;  // the notice
      if (m.step == 1) {
        if (m.sub == 0) {
          if (hit) {
            sounds.push_back(sfx::DOOR_OPEN);
            m.count = 16;
            m.sub = 1;
          }
        } else {
          m.rotate += 4;
          if (!--m.count) m.sub = 0;
          if (m.rotate >= kLeverStop) {
            m.hit_state = 0;
            m.timer = kNoticeFrames;
            shake = std::max(shake, 1);
            sounds.push_back(sfx::WEAPON_APPEAR);
            f.no1_lift = true;
            m.step = 2;
          }
        }
      } else {
        m.rotate = kLeverStop;
      }
      // The box it is struck on, 32 px out along it; its base 18 px the
      // other way.
      m.box_dx = -(isin(m.rotate) * 32 >> 12);
      m.box_dy = icos(m.rotate) * 32 >> 12;
      for (Mechanism& b : list)
        if (b.kind == Kind::OwLiftLever && b.object == m.object) {
          b.x = m.x + fx_from_int(isin(m.rotate) * 18 >> 12);
          b.y = m.y - fx_from_int(icos(m.rotate) * 18 >> 12);
        }
      break;
    }

    case Kind::OwLiftDoor: {
      const Mechanism* cage = nullptr;
      for (const Mechanism& c : list)
        if (c.kind == Kind::OwLift && !c.gone) cage = &c;
      const int at = cage ? cage->floor : 0, going = cage ? cage->goal : 0;
      switch (m.step) {
        case 1:  // shut
          if (!f.no1_lift) break;
          if (at == m.floor && going == m.floor) m.step = 2;
          {
            // Waiting just outside (left of it, on its level) calls the cage.
            const int dx = sx - fx_floor(p.x);
            if (dx < 0) {
              m.timer = kCallWait;
            } else if (dx < 0x20 && std::abs(fx_floor(m.y) - fx_floor(p.y)) < 0x10) {
              m.timer = (m.timer - 1) & 0xFF;
              if (!m.timer) { m.step = 4; m.sub = 0; }
            } else {
              m.timer = kCallWait;
            }
          }
          break;
        case 2:  // open while the cage is here
          m.open = true;
          if (going != m.floor) m.step = 1, m.open = false;
          break;
        case 4:  // calling it
          for (Mechanism& c : list)
            if (c.kind == Kind::OwLift && !c.gone && m.sub == 0) { c.called = true; c.goal = m.floor; }
          m.sub = 1;
          if (at == m.floor) m.step = 2;
          break;
      }
      if (m.open != m.shown_open) {
        sounds.push_back(sfx::ELEVATOR_DOOR);
        room.apply_swap(door_swap(m.floor, m.open));
        m.shown_open = m.open;
      }
      // Its grate is only a picture (render_outer_wall.cpp): the tiles stop
      // him at once, its two parts draw apart and together a pixel a frame.
      m.raised = std::clamp(m.raised + (m.open ? 1 : -1), 0, kGrateRises);
      m.sunk = std::clamp(m.sunk + (m.open ? 1 : -1), 0, kGrateSinks);
      break;
    }

    case Kind::OwLift: {
      if (!kLiftFloors.loaded()) break;
      const auto stop = [&] { return int(kLiftFloors[size_t(std::clamp(m.goal, 0, kFloors))]); };
      const auto crash = [&](int dy) {  // three bright bursts where it hits
        for (int i = 0; i < 3; ++i) {
          Enemy b = make_intense_explosion(sx + i * 8 - 8, fx_floor(m.y) + dy, 0x10, m.z);
          b.rotate = 0x400 - (i << 10);
          spawned.push_back(b);
        }
      };
      const int ride = m.step == 4 || m.step == 5;
      // Settling onto the floor a pixel a frame (the speed's whole part
      // only: its fraction stays).
      const auto settle = [&](int y) {
        if (y == stop()) {
          m.sub = 0;
          m.step = 6;
        } else {
          m.vy = fx_from_int(y > stop() ? -1 : 1) | (m.vy & 0xFFFF);
        }
      };
      if (ride) {
        // Carrying him: he crouches 4 px above its middle (for its first
        // 24 frames a frame behind it).
        if (!m.called) {
          if (m.timer) { p.y = m.y - fx_from_int(4); m.y += m.vy; --m.timer; }
          else { m.y += m.vy; p.y = m.y - fx_from_int(4); }
          p.x = m.count;  // where he stepped in: the shaft's walls never push him
          hold(*this, p, BTN_DOWN);
        } else {
          m.y += m.vy;
        }
      }
      const int y = fx_floor(m.y);
      switch (m.step) {
        case 2: {  // standing
          m.vy = 0;
          const bool standing = p.state == PlayerState::Stand || p.state == PlayerState::Walk ||
                                p.state == PlayerState::Crouch;  // the down press crouches first
          if (std::abs(sx - fx_floor(p.x)) < 6 && std::abs(y - fx_floor(p.y)) < 16 && standing) {
            const int way = (pressed & BTN_UP) ? 1 : (pressed & BTN_DOWN) ? -1 : 0;
            const int to = m.floor + way;
            if (way && to >= 0 && to < kFloors) {
              hold(*this, p, 0);
              m.count = p.x;
              m.goal = to;
              m.pose = m.pose_timer = 0;
              m.sub = 0;
              m.step = 3;
              break;
            }
          }
          if (m.called) {
            m.pose = m.pose_timer = 0;
            m.sub = 1;
            m.step = 3;
          }
          break;
        }
        case 3:  // its doors shut
          if (!m.called) hold(*this, p, 0);
          if (!animate(m, kLiftShut)) {
            sounds.push_back(sfx::ELEVATOR_START);
            m.timer = 0x18;
            m.sub = 0;
            m.pose = m.pose_timer = 0;
            m.step = m.goal > m.floor ? 4 : 5;
            if (m.step == 5 && !m.called) sounds.push_back(sfx::VO_ALU_YELL);
          }
          break;
        case 4:  // going up
          switch (m.sub) {
            case 0:
              m.vy -= FX(0.125);
              (void)random();  // a spark thrown from it one time in ten (a picture)
              if (y < stop()) {
                if (m.goal == kFloors - 1) {  // into the shaft's top
                  sounds.push_back(sfx::ELEVATOR_SLAM);
                  m.y += fx_from_int(classify(room, sx, y - 0x18).bottom);
                  m.vy = -m.vy;
                  m.sub = 2;
                  crash(-0x18);
                } else {
                  sounds.push_back(sfx::LEVER_METAL_BANG);
                  m.vy /= 2;
                  m.sub = 1;
                }
              }
              break;
            case 1:
              m.vy += FX(1.0);
              if (y > stop() + 8) { m.vy = 0; m.sub = 3; }
              break;
            case 2:
              m.vy -= FX(2.0);
              if (m.vy < 0) { m.vy = 0; m.sub = 3; }
              break;
            case 3:
              settle(y);
              break;
          }
          break;
        case 5:  // going down
          switch (m.sub) {
            case 0:
              m.vy += FX(0.25);
              (void)random();
              if (y > stop()) {
                if (m.goal == 0) {  // onto the shaft's bottom
                  sounds.push_back(sfx::ELEVATOR_SLAM);
                  m.vy = -m.vy / 2;
                  m.y += fx_from_int(classify(room, sx, y + 0x24).top);
                  m.sub = 2;
                  crash(0x24);
                } else {
                  sounds.push_back(sfx::LEVER_METAL_BANG);
                  m.vy /= 2;
                  m.sub = 1;
                }
              }
              break;
            case 1:
              m.vy -= FX(1.5);
              if (y < stop()) { m.vy = 0; m.sub = 3; }
              break;
            case 2:
              m.vy += FX(1.0);
              if (m.vy > 0) {
                m.vy -= FX(0.75);
                if (y > stop()) {
                  m.y += fx_from_int(classify(room, sx, y + 0x24).top);
                  m.vy = 0;
                  m.sub = 3;
                  crash(0x24);
                }
              }
              break;
            case 3:
              settle(y);
              break;
          }
          break;
        case 6:  // arrived: its doors open, then he is free
          if (m.sub == 0) {
            if (!m.called) p.y = m.y - fx_from_int(8);
            m.vy = 0;
            m.sub = 1;
          } else if (m.sub == 1) {
            if (!m.called) hold(*this, p, 0);
            if (!animate(m, kLiftOpen)) { m.pose = m.pose_timer = 0; m.sub = 2; }
          } else {
            m.floor = m.goal;
            m.called = false;
            m.sub = 0;
            m.step = 2;
          }
          break;
      }
      break;
    }
    default:
      break;
  }
}

}  // namespace rq
