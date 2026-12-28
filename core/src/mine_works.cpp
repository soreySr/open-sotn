// The Abandoned Mine's moving parts (castle_mechanisms.h, Kinds Mn*). Our
// own implementation of the rules of the original's st/chi entities
// (en_demon_switch_wall.c, en_breakable_wall.c, en_falling_stairs.c; US):
//
// - A switch in the ceiling of room 3 that nothing but the demon familiar
//   can throw (Mechanisms::demon_push), and the wall beside it, which then
//   shudders off to the right, three columns of tiles opening behind it.
// - The cracked wall at the foot of the serpent pillar (room 5): it stands
//   up to 32 damage three times over. Each time five of the stones it is
//   built of come loose and its nearest column opens; the second time it
//   gives up what it was hiding.
// - The overhang in room 3: once he stands on it, it breaks from the rock,
//   turns as it falls until its right end strikes the ledge below, then
//   swings back level and is a stair from then on. He rides it down.
// - The ledge in room 8, that crumbles for good the first time he stands
//   there.
#include <algorithm>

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

// The cracked wall's fifteen stones: picture, place from the wall's (x, y),
// how it is turned (bit 0: mirrored).
const GameTable<int16_t> kStones("chi.wall_stones", 60);

constexpr int kFront = 0xC0;                 // puffs and dust in front of everything
constexpr int kWallHp = 32, kWallRest = 20;  // the cracked wall: damage a layer takes, frames between layers
constexpr int kStonesALayer = 5;
constexpr int kSmallestBlock = 0xC;          // stones from this picture up break in two on landing
constexpr int kHidden[2] = {0x20, 0x188};    // where the wall's find appears
constexpr int kHiddenPrize = 3;
constexpr int kStairsAt[2] = {207, 575};     // the overhang's place in the rock
constexpr int kStairsLedge = 0x29F;          // where its right end strikes
constexpr int kStairsFoot[2] = {0x74, 0x2C0};
constexpr int kStepFloor = 0x3C0;            // below this the fallen ledge is done with
constexpr size_t kDust = 95;

bool standing_in(const Player& p, const Rect& r) {
  const int x = fx_floor(p.x), y = fx_floor(p.y);
  return p.contact.ground && x >= r.x && x < r.right() && y >= r.y && y < r.bottom();
}

Mechanism stone_from(const Mechanism& m, int picture) {
  Mechanism s;
  s.kind = Kind::MnStone;
  s.x = m.x;
  s.y = m.y;
  s.z = 0x69;
  s.frame = picture;
  s.rotating = true;
  s.step = 1;
  return s;
}

}  // namespace

// Dust from (x, y): up to `count` more grains, scattered a little.
void Mechanisms::throw_dust(int count, int x, int y, int spread_x, int spread_y) {
  size_t live = size_t(std::count_if(specks.begin(), specks.end(), [](const DoorSpeck& s) { return s.alive; }));
  for (; count > 0 && live < kDust; --count, ++live) {
    DoorSpeck s;
    s.alive = true;
    s.kind = DoorSpeck::Dust;
    s.z = kFront;
    s.x = fx_from_int(x + spread_x);
    s.y = fx_from_int(y + spread_y);
    const auto spare = std::find_if(specks.begin(), specks.end(), [](const DoorSpeck& o) { return !o.alive; });
    if (spare != specks.end()) *spare = s;
    else specks.push_back(s);
  }
}

void Mechanisms::demon_push(const Rect& box) {
  for (Mechanism& m : list)
    if (m.kind == Kind::MnSwitch && !m.gone && overlaps(box, m.box())) m.pressing = true;
}

bool Mechanisms::spawn_mine(Mechanism& m, Room& room, const CastleFlags& f) {
  m.step = 1;
  switch (m.kind) {
    case Kind::MnSwitch:
      m.frame = f.has(UpperFlag::MineSwitch) ? 4 : 3;
      m.half_w = 6;
      m.half_h = 8;
      break;
    case Kind::MnSwitchWall:
      if (f.has(UpperFlag::MineSwitch)) {
        for (const char* column : {"mine_gate_open0", "mine_gate_open1", "mine_gate_open2"}) room.apply_swap(column);
        return true;
      }
      room.apply_swap("mine_gate_shut");
      m.frame = 1;
      break;
    case Kind::MnWall:
      if (f.has(UpperFlag::MineWall)) {
        for (const char* column : {"mine_wall_open0", "mine_wall_open1", "mine_wall_open2"}) room.apply_swap(column);
        return true;
      }
      room.apply_swap("mine_wall_shut");
      m.z = 0x6A;
      m.half_w = 24;
      m.half_h = 32;
      m.hp = kWallHp;
      m.hit_state = 2;
      for (size_t k = 0; kStones.loaded() && k < kStones.size(); k += 4) {
        Mechanism s = stone_from(m, kStones[k]);
        s.x += fx_from_int(kStones[k + 1]);
        s.y += fx_from_int(kStones[k + 2]);
        s.facing_left = kStones[k + 3] & 1;
        s.rotate = s.facing_left ? kStones[k + 3] & ~0xF : kStones[k + 3];
        s.params = int(k / 4) / kStonesALayer + 1;  // the layer that frees it
        list.push_back(s);
      }
      break;
    case Kind::MnStairs:
      if (f.has(UpperFlag::MineStairs)) return true;
      // Both ends of the room place it; one is enough.
      for (const Mechanism& o : list)
        if (o.kind == Kind::MnStairs) return true;
      room.apply_swap("mine_stairs_up");
      m.x = fx_from_int(kStairsAt[0]);
      m.y = fx_from_int(kStairsAt[1]);
      break;
    case Kind::MnStep:
      if (f.has(UpperFlag::MineStep)) return true;
      room.apply_swap("mine_step_up");
      break;
    default:
      break;
  }
  list.push_back(m);
  return true;
}

void Mechanisms::update_mine(Mechanism& m, bool hit, Room& room, Player& p, int cam_y, CastleFlags& f,
                             const std::function<int()>& random, std::vector<Mechanism>& made) {
  (void)hit;
  const int x = fx_floor(m.x), y = fx_floor(m.y);
  auto puff = [&](int px, int py, int size) { spawned.push_back(make_explosion(px, py, size, kFront)); };
  auto flash = [&](int px, int py) { spawned.push_back(make_intense_explosion(px, py, 0x10 | kFront << 8)); };
  auto dust = [&](int count, int px, int py, int mask_x, int back, int mask_y) {
    for (; count > 0; --count) {
      const int dx = (random() & mask_x) - back;
      throw_dust(1, px, py, dx, random() & mask_y);
    }
  };
  auto fall = [&](fx gravity) {
    m.x += m.vx;
    m.y += m.vy;
    m.vy += gravity;
  };
  switch (m.kind) {
    case Kind::MnSwitch:
      if (!m.pressing || f.has(UpperFlag::MineSwitch)) break;
      sounds.push_back(sfx::ANIME_SWORD_B);
      f.set(UpperFlag::MineSwitch);
      m.frame = 4;
      break;

    case Kind::MnSwitchWall: {
      if (m.step == 1) {
        if (f.has(UpperFlag::MineSwitch)) m.step = 2;
        break;
      }
      // Off to the right, trembling, faster up to a quarter pixel a frame.
      ++m.count;
      m.y += fx_from_int((m.count & 1) ? 1 : -1);
      if (m.count % 8 == 0) sounds.push_back(sfx::WALL_DEBRIS_B);
      m.x += m.vx;
      if (m.vx < FX(0.25)) m.vx += FX(1.0 / 128);
      const int left = fx_floor(m.x);
      DoorSpeck s;
      s.alive = true;
      s.kind = DoorSpeck::Pebble;
      s.z = 0xA0;
      int px = left + (random() & 63) - 24;
      if (px > 0x100) px -= 0x10;
      s.x = fx_from_int(px);
      s.y = fx_from_int(y - 0x20);
      s.vy = fx_from_int(2);
      s.size = uint8_t(1 + (random() & 1));
      s.life = uint8_t((random() & 0x1F) + 0x10);
      const auto spare = std::find_if(specks.begin(), specks.end(), [](const DoorSpeck& o) { return !o.alive; });
      if (spare != specks.end()) *spare = s;
      else if (specks.size() < 16) specks.push_back(s);
      Enemy grey = make_explosion(left - 0x18 + (random() & 0x1F), y + 0x20, random() & 3, 0xA0);
      grey.kind = EnemyKind::GreyPuff;
      spawned.push_back(grey);
      const int clear = std::clamp((left - 0xE8) >> 4, 0, 3);
      for (; m.sub < clear; ++m.sub) room.apply_swap("mine_gate_open" + std::to_string(m.sub));
      if (left > 0x128) m.gone = true;
      break;
    }

    case Kind::MnWall:
      if (m.timer > 0) {
        --m.timer;
        break;
      }
      if (!m.dead) break;
      sounds.push_back(sfx::WALL_DEBRIS_B);
      ++m.count;
      m.dead = false;
      m.hp = kWallHp;
      m.half_w -= 8;
      m.box_dx -= 8;
      room.apply_swap("mine_wall_open" + std::to_string(3 - m.count));
      for (Mechanism& s : list)
        if (s.kind == Kind::MnStone && s.params == m.count) s.params = 0;
      {
        const int front = x + 0x20 - m.count * 0xC;
        puff(front, y + 0x10, 0x13);
        for (int k = 0; k < 3; ++k) flash(front, y + 0x20 - (random() & 3) * 8);
      }
      m.timer = kWallRest;
      if (m.count == 2 && size_t(kHiddenPrize) < prizes.size()) {
        Enemy d = make_drop(prizes[size_t(kHiddenPrize)], kHidden[0], kHidden[1], true, false);
        d.immune_for[2] = 0;
        spawned.push_back(d);
      } else if (m.count == 3) {
        f.set(UpperFlag::MineWall);
        m.gone = true;
      }
      break;

    case Kind::MnStone: {
      if (m.step == 1) {  // held in the wall
        if (m.params) break;
        m.vx = (random() & 0xF) << 12;
        if (m.frame == 0xD) m.vx += FX(0.25);
        m.vy = ((random() & 7) << 11) - FX(0.25);
        if (m.frame < 0xB) m.vy -= FX(1.0);
        m.count = ((random() & 3) + 1) * 0x20;  // its spin
        m.step = 2;
        break;
      }
      m.rotate += m.count;
      fall(FX(0.125));
      const Collider c = classify(room, fx_floor(m.x), fx_floor(m.y) + 6);
      if (!(c.effects & fx_bits::SOLID)) break;
      m.y += fx_from_int(c.top);
      if (m.frame >= kSmallestBlock) {
        for (int k = 0; k < 2; ++k) made.push_back(stone_from(m, 9 + (random() & 3)));
        m.gone = true;
      } else if (m.vy < FX(0.5)) {
        flash(fx_floor(m.x), fx_floor(m.y));
        m.gone = true;
      } else {
        m.vy = -m.vy * 2 / 3;
      }
      break;
    }

    case Kind::MnStairs:
      if (m.step == 1) {
        if (standing_in(p, Rect{0x50, 0x200, 0x70, 0x40})) m.step = 2;
        break;
      }
      if (m.step == 2) {
        m.frame = 0x23;
        m.rotating = true;
        room.apply_swap("mine_stairs_gone");
        shake = 1;
        sounds.push_back(sfx::WALL_DEBRIS_B);
        puff(x, y, 0x13);
        dust(8, x, y - 0x18, 4, 2, 0x1F);
        m.step = 3;
        break;
      }
      if (m.step == 3) {
        m.rotate += 18;
        fall(FX(0.25));
        dust(3, kStairsAt[0], kStairsAt[1] - 0x18, 7, 3, 0x1F);
        if (fx_floor(m.y) > kStairsLedge) {
          m.y = fx_from_int(kStairsLedge);
          sounds.push_back(sfx::EXPLODE_B);
          puff(x, kStairsLedge, 0x11);
          dust(8, x, kStairsLedge, 7, 3, 3);
          m.step = 4;
        }
      } else if (m.step == 4) {
        m.rotate -= m.count++;
        if (m.rotate < 0) {
          m.rotate = 0;
          sounds.push_back(sfx::EXPLODE_B);
          shake = 1;
          flash(kStairsFoot[0], kStairsFoot[1]);
          dust(8, kStairsFoot[0], kStairsFoot[1], 7, 3, 3);
          m.step = 5;
        }
      } else {
        room.apply_swap("mine_stairs_down");
        f.set(UpperFlag::MineStairs);
        m.gone = true;
        break;
      }
      // Its top slopes down to the left from its right end: he is kept on it.
      {
        const int along = fx_floor(m.x) - fx_floor(p.x);
        if (along < 0 || along >= 0x80) break;
        const int top = fx_floor(m.y) - 0x1F + ((along * isin(0x100 - m.rotate)) >> 12);
        const int under = top - (fx_floor(p.y) + sensors::FEET);
        if (under <= 0) {
          p.y += fx_from_int(under + 1);
          p.contact.ground = true;
          p.contact.vram |= 1;
        }
      }
      break;

    case Kind::MnStep: {
      if (m.step == 1) {
        if (!standing_in(p, Rect{0xC8, 0x1D0, 0x18, 0x40})) break;
        f.set(UpperFlag::MineStep);
        m.step = 2;
        break;
      }
      if (m.step == 2) {
        m.frame = 0x24;
        m.rotating = true;
        room.apply_swap("mine_step_gone");
        sounds.push_back(sfx::WALL_DEBRIS_B);
        m.count = 32;  // frames it sheds dust
        m.home_x = x + 8;
        m.rest_y = y - 8;
        m.step = 3;
        break;
      }
      m.rotate -= 32;
      fall(FX(0.25));
      const int nx = fx_floor(m.x), foot = fx_floor(m.y) + 9;
      const Collider c = classify(room, nx, foot);
      if (c.effects & fx_bits::SOLID) {
        if (fx_floor(m.y) > kStepFloor) {
          spawned.push_back(make_intense_explosion(nx, fx_floor(m.y), 0x10));
          m.gone = true;
          break;
        }
        // It bounces off down the rocks to the left, turning back at walls.
        m.y += fx_from_int(c.top);
        m.vy = -m.vy / 3;
        if (m.vx == 0) m.vx = -FX(0.75);
        else if (classify(room, nx + (m.vx > 0 ? 12 : -12), fx_floor(m.y) - 2).effects & fx_bits::SOLID) m.vx = -m.vx;
      }
      if (m.count > 0) {
        --m.count;
        dust(2, m.home_x, m.rest_y, 7, 3, 0xF);
      }
      break;
    }
    default:
      break;
  }
}

}  // namespace rq
