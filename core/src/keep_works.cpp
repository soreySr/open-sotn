// The Castle Keep's moving parts (castle_mechanisms.h, Kinds Kp*). Our own
// implementation of the rules of the original's st/top entities
// (e_elevator.c, e_lion_lamp.c, e_secret_stairs.c, e_breakable_wall.c; US):
//
// - The lift in the lamp shaft: asleep at the bottom until he first stands
//   on it, when the lamps' glow wakes and it starts up. From then on it rests
//   at the top or the bottom, setting off when he stands on it, or when he has
//   stood on the other floor for a while. The lamp lights catch as it passes
//   them (all of them once it is at the top).
// - The two little lifts that ride up and down without rest.
//   Both kinds dip under him as he lands on them.
// - The lion lamps' flames, and their lights.
// - The hidden stairway: a switch in the wall, struck once to knock its cover
//   off and again to throw it; then the ceiling's trapdoor rises away and the
//   stairway's four pieces swing down and slide into place one after another.
// - The two cracked walls (one behind the Leap Stone, one behind the Form of
//   Mist): three blows break one, leaving an item where it stood.
#include <algorithm>
#include <cstdlib>

#include "requiem/anim_pairs.h"
#include "requiem/castle_mechanisms.h"
#include "requiem/collision.h"
#include "requiem/game_tables.h"
#include "requiem/player.h"
#include "requiem/room.h"
#include "requiem/sfx_ids.h"
#include "requiem/trig.h"

namespace rq {

namespace {

using Kind = Mechanism::Kind;

const GameTable<int16_t> kBob("top.lift_bob", 8);          // a lift's dip as he lands, by frame
const GameTable<int16_t> kStairsAt("top.stairs_at", 8);    // where each stairway piece settles (x, y)
const GameTable<int16_t> kCoverFeet("top.switch_feet", 8);  // the switch cover's ground probe
const GameTable<uint8_t> kFlame("top.lion_lamp", 12);      // the lamps' flame

// Room y bounds of the lifts' travel.
constexpr int kTriTop = 0xC7, kTriBottom = 0x197;
constexpr int kLiftTop = 0xAF, kLiftBottom = 0x1AF;
constexpr int kUpperFloor = 0x100;   // above this he is on the shaft's top floor
constexpr int kCallWait = 0x40;      // frames standing on the other floor before it comes
constexpr fx kLiftSpeed = FX(0.5);

int lamp_bit(int params) { return int(UpperFlag::KeepLamps) + std::clamp(params, 0, 7); }

bool standing_on(const Player& p, const Mechanism& m) {
  if (!m.solid_w || !p.contact.ground || p.vy < 0) return false;
  const int feet = fx_floor(p.y) + sensors::FEET, top = fx_floor(m.y) + m.solid_dy - m.solid_h;
  return std::abs(feet - top) <= 2 && std::abs(fx_floor(p.x) - fx_floor(m.x)) <= m.solid_w + 4;
}

}  // namespace

bool Mechanisms::spawn_keep(Mechanism& m, Room& room, const CastleFlags& f) {
  if (room.stage != "top") return false;
  m.step = 0;
  switch (m.kind) {
    case Kind::KpTriLift:
      m.frame = 0xD;
      m.solid_w = 16;
      m.solid_h = 7;
      m.open = m.params & 1;  // going up
      break;
    case Kind::KpLift:
      m.frame = 0xC;
      m.solid_w = 16;
      m.solid_h = 7;
      m.y = fx_from_int(kLiftBottom);
      m.open = m.params & 1;
      if (f.has(UpperFlag::KeepLiftLit)) {
        m.step = 2;
        m.sub = 1;
        m.count = kCallWait;
      } else {
        m.step = 1;
      }
      break;
    case Kind::KpLamp:
      m.z = 0x58;
      break;
    case Kind::KpLampLight:
      m.z = 0x70;
      m.step = f.has(UpperFlag(lamp_bit(m.params))) ? 3 : 1;
      if (m.step == 1) m.z = 0x5C;  // unlit: a black shape on the wall
      break;
    case Kind::KpSwitch:
      m.half_w = m.half_h = 6;
      if (f.has(UpperFlag::KeepStairs)) {
        m.frame = 4;
        m.palette = 1;
        m.step = 3;
        room.apply_swap("keep_switch_1");
      } else {
        m.frame = 5;
        m.step = 1;
        m.hit_state = 2;
        m.hp = 0x7FFF;
        room.apply_swap("keep_switch_0");
      }
      break;
    case Kind::KpTrapdoor:
      m.z += 2;
      if (f.has(UpperFlag::KeepStairs)) {
        m.step = 3;
        room.apply_swap("keep_drop_1");
      } else {
        m.frame = 3;
        m.step = 1;
        room.apply_swap("keep_drop_0");
      }
      break;
    case Kind::KpStairs: {
      // The first piece brings the other three; the last carries the
      // stairway's tiles.
      const bool down = f.has(UpperFlag::KeepStairs);
      room.apply_swap(down ? "keep_stairs_open" : "keep_stairs_shut");
      for (int k = 0; k < 4; ++k) {
        Mechanism s = m;
        if (k) s.object = -1;
        s.params = k;
        s.frame = k == 3 ? 2 : 1;
        s.z = m.z + (k == 3 ? 1 : -k);
        s.count = k == 0;  // free to move
        if (down && kStairsAt.loaded()) {
          s.x = fx_from_int(kStairsAt[size_t(k * 2)]);
          s.y = fx_from_int(kStairsAt[size_t(k * 2 + 1)]);
          s.step = 5;
        } else {
          s.rotating = true;
          s.rotate = -512;  // an eighth of a turn back
          s.step = 1;
          if (k == 3) {
            s.x += fx_from_int(16);
            s.y += fx_from_int(16);
          }
        }
        list.push_back(s);
      }
      return true;
    }
    case Kind::KpWall: {
      const bool broken = f.has(m.params ? UpperFlag::KeepWall2 : UpperFlag::KeepWall1);
      const std::string tiles = m.params ? "keep_wall2_" : "keep_wall1_";
      room.apply_swap(tiles + (broken ? "3" : "0"));
      if (broken) return true;
      m.z = 0x6A;
      m.frame = 0xF;
      m.half_w = 8;
      m.half_h = 0x18;
      m.box_dx = 8;
      m.hit_state = 2;
      m.hp = 0x7FFF;
      m.step = 1;
      break;
    }
    default:
      break;
  }
  list.push_back(m);
  return true;
}

std::array<int, 8> Mechanisms::keep_tile_looks(const Room& room, const CastleFlags& f) const {
  constexpr int LAMPS = 4, REST = 4, LIT = 1, FLICKER = 2, HOLD = 5;
  std::array<int, 8> looks;
  looks.fill(-1);
  if (room.stage != "top") return looks;
  for (int g = 0; g <= REST; ++g) looks[size_t(g)] = f.has(UpperFlag::KeepLiftLit) ? LIT : -1;
  for (const Mechanism& m : list) {
    if (m.kind == Kind::KpLift && m.step == 1 && m.sub >= 3)
      for (int g = 0; g <= REST; ++g) looks[size_t(g)] = 0;
    // A burning lamp: three looks in turn, the last held twice as long.
    if (m.kind == Kind::KpLampLight && m.step == 3 && m.params >= 0 && m.params < LAMPS && m.count >= HOLD)
      looks[size_t(m.params)] = FLICKER + std::min((m.count / HOLD + 3) % 4, 2);
  }
  return looks;
}

void Mechanisms::update_keep(Mechanism& m, bool hit, Room& room, Player& p, int cam_y, CastleFlags& f,
                             std::vector<Mechanism>& made) {
  const int x = fx_floor(m.x), y = fx_floor(m.y);
  // A lift's ride: carrying him by how far it moved, and dipping as he lands.
  auto ride = [&](int was_y) {
    const bool on = standing_on(p, m);
    const int moved = fx_floor(m.y) - was_y;
    if (on && moved) p.y += fx_from_int(moved);
    if (on && !m.stood_on && m.timer == 0) m.timer = 8;
    if (m.timer > 0 && kBob.loaded()) {
      const int d = kBob[size_t(m.timer - 1)];
      m.y += fx_from_int(d);
      if (on) p.y += fx_from_int(d);
      --m.timer;
    }
    m.stood_on = on;
  };
  switch (m.kind) {
    case Kind::KpTriLift: {
      if (y > kTriBottom) m.open = true;
      if (y < kTriTop) m.open = false;
      m.y += m.open ? -kLiftSpeed : kLiftSpeed;
      ride(y);
      break;
    }
    case Kind::KpLift: {
      // Its colours run through nine palettes, faster under his feet.
      if (++m.pose % (standing_on(p, m) ? 6 : 8) == 0) m.palette = (m.palette + 1) % 9;
      if (m.step == 1) {
        // Asleep: his first step on it wakes the lamps' glow (two steps,
        // six frames each), then it sets off up.
        if (m.sub == 0 && standing_on(p, m)) { m.sub = 1; m.pose_timer = 4; }
        if (m.sub > 0 && ++m.pose_timer >= 6) {
          m.pose_timer = 0;
          if (++m.sub > 3) {
            f.set(UpperFlag::KeepLiftLit);
            m.vy = -kLiftSpeed;
            m.step = 2;
            m.sub = 0;
          }
        }
        keep_lift_y = y;
        m.stood_on = standing_on(p, m);
        break;
      }
      keep_lift_y = y;
      if (m.sub == 0) {
        // On its way: it stops just past either end.
        if (y > kLiftBottom || y < kLiftTop) {
          m.open = y > kLiftBottom;
          m.vy = 0;
          m.sub = 1;
          m.count = kCallWait;
          if (y < kLiftTop) keep_lift_y = 0;
        }
      } else {
        // Resting: called by his standing on it, or on the other floor.
        const bool upper = fx_floor(p.y) < kUpperFloor;
        const bool elsewhere = p.contact.ground && (upper == m.open);
        m.count = elsewhere ? m.count - 1 : kCallWait;
        if (m.count <= 0 || m.stood_on) {
          m.vy = m.open ? -kLiftSpeed : kLiftSpeed;
          m.sub = 0;
        }
        if (!m.open) keep_lift_y = 0;
      }
      m.y += m.vy;
      ride(y);
      break;
    }
    case Kind::KpLamp:
      if (kFlame.loaded() && !play_pairs(m.pose, m.pose_timer, m.frame, kFlame.data())) m.pose = m.pose_timer = 0;
      m.palette = (m.count++ & 1) ? 0 : 1;
      break;
    case Kind::KpLampLight:
      if (m.step == 1 && f.has(UpperFlag::KeepLiftLit) && y + 0x20 > keep_lift_y) {
        f.set(UpperFlag(lamp_bit(m.params)));
        sounds.push_back(sfx::SMALL_FLAME_IGNITE);
        m.step = 3;
      }
      if (m.step == 3) {
        m.frame = 0xB;
        m.z = 0x70;
        m.blend = 0x30;  // added
        m.shade = 0x80;
        m.palette = (m.count++ & 2) ? 0 : 1;
      }
      break;
    case Kind::KpSwitch:
      if (m.step == 1 && hit) {
        // Its cover knocked off: it falls away turning, and bursts.
        room.apply_swap("keep_switch_1");
        m.frame = 4;
        sounds.push_back(sfx::WALL_DEBRIS_B);
        Mechanism cover = m;
        cover.object = -1;
        cover.kind = Kind::KpCover;
        cover.hit_state = 0;
        cover.frame = 5;
        cover.z = m.z + 2;
        cover.shade = 0x60;
        cover.rotating = true;
        cover.vx = cover.vy = 0;
        made.push_back(cover);
        m.step = 2;
      } else if (m.step == 2 && hit) {
        sounds.push_back(sfx::ANIME_SWORD_B);
        m.hit_state = 0;
        m.palette = 1;
        f.set(UpperFlag::KeepStairs);
        m.step = 3;
      }
      break;
    case Kind::KpCover: {
      // Up a little each frame against its fall, until its probe finds the floor.
      m.rotate += 64;
      m.y += m.vy;
      bool landed = false;
      if (kCoverFeet.loaded())
        for (int k = 0; k < 4 && !landed; ++k)
          landed = classify(room, x + kCoverFeet[size_t(k * 2)], y + kCoverFeet[size_t(k * 2 + 1)]).effects & fx_bits::SOLID;
      if (landed) {
        sounds.push_back(sfx::EXPLODE_FAST_A);
        spawned.push_back(make_explosion(x, y, 0x11, m.z));
        m.gone = true;
      } else {
        m.vy += FX(0.125);
      }
      break;
    }
    case Kind::KpTrapdoor:
      if (m.step == 1 && f.has(UpperFlag::KeepStairs)) {
        sounds.push_back(sfx::WALL_DEBRIS_B);
        room.apply_swap("keep_drop_1");
        m.step = 2;
      } else if (m.step == 2) {
        m.y -= FX(0.25);
        if (fx_floor(m.y) - cam_y < -16) {
          m.frame = 0;
          m.step = 3;
        }
      }
      break;
    case Kind::KpStairs: {
      // Find the piece before this one (it follows it until it is free).
      Mechanism* before = nullptr;
      for (Mechanism& o : list)
        if (o.kind == Kind::KpStairs && o.params == m.params - 1) before = &o;
      if (m.step == 1 && f.has(UpperFlag::KeepStairs)) {
        sounds.push_back(sfx::DOOR_OPEN);
        m.step = 2;
      } else if (m.step == 2) {
        m.rotate += 16;
        if (m.rotate >= 0) {
          m.rotate = 0;
          m.rotating = false;
          m.step = 3;
        }
      } else if (m.step == 3) {
        if (m.count) {
          sounds.push_back(sfx::DOOR_OPEN);
          m.step = 4;
          m.sub = 0;
        } else if (before) {
          m.x = before->x;
          m.y = before->y;
          if (m.params == 3) {
            m.x += fx_from_int(16);
            m.y += fx_from_int(16);
          }
        }
      } else if (m.step == 4 && kStairsAt.loaded()) {
        const int tx = kStairsAt[size_t(m.params * 2)], ty = kStairsAt[size_t(m.params * 2 + 1)];
        if (m.sub == 0) {
          const int heading = iatan2(ty - y, tx - x);
          m.vx = icos(heading) * 12;
          m.vy = isin(heading) * 12;
          m.sub = 1;
        } else {
          m.x += m.vx;
          m.y += m.vy;
          if (fx_floor(m.x) == tx) {
            sounds.push_back(sfx::DOOR_CLOSE_A);
            m.x = fx_from_int(tx);
            m.y = fx_from_int(ty);
            for (Mechanism& o : list)
              if (o.kind == Kind::KpStairs && o.params == m.params + 1) o.count = 1;
            if (m.params == 3) room.apply_swap("keep_stairs_open");
            m.step = 5;
          }
        }
      }
      break;
    }
    case Kind::KpWall:
      if (m.step == 1) {
        if (hit) {
          sounds.push_back(sfx::WALL_DEBRIS_B);
          m.step = 2;
        }
      } else if (m.step == 2) {
        ++m.count;
        ++m.frame;
        spawned.push_back(make_explosion(x, y, 0x13, m.z + 1));
        m.timer = 0x20;
        m.step = 3;
        if (m.count == 3) {
          // Broken: its tiles open, and an item is left where it stood.
          f.set(m.params ? UpperFlag::KeepWall2 : UpperFlag::KeepWall1);
          room.apply_swap(m.params ? "keep_wall2_3" : "keep_wall1_3");
          const size_t which = m.params ? 1 : 2;
          if (which < prizes.size()) {
            Enemy d = make_drop(prizes[which], x, y, true, false);
            d.immune_for[2] = 0;
            spawned.push_back(d);
          }
          m.gone = true;
          m.hit_state = 0;
        }
      } else if (--m.timer <= 0) {
        m.step = 1;
      }
      break;
    default:
      break;
  }
}

}  // namespace rq
