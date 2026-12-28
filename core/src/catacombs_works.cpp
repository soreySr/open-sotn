// The Catacombs' moving parts (castle_mechanisms.h, Kinds Cb*). Our own
// implementation of the rules of the original's st/cat entities (e_secrets.c,
// e_coffin.c, e_elevator.c, e_spike_room_light_switch.c; US):
//
// - Three cracked walls, two tiles of stone one above the other. Each half
//   takes 8 damage; hits chip the wall and crack its picture further, and a
//   half worn through blows out, throwing four bricks. With both gone the way
//   is open for good; two of them leave an item where they stood.
// - The coffins: two hits' worth of damage breaks one, and out comes a Blood
//   Skeleton or an item. Their six pieces fly off away from him.
// - The stone lifts: most hang still; one rides up and down without rest.
//   They dip under him as he lands.
// - The spike room's switch: standing on it for half a second lets the light
//   in, a beam that opens, narrows, and after a pause sweeps out both ways
//   until the whole room flashes white; it stays lit for good.
#include <algorithm>
#include <cstdlib>
#include <string>

#include "requiem/anim_pairs.h"
#include "requiem/castle_mechanisms.h"
#include "requiem/collision.h"
#include "requiem/game_tables.h"
#include "requiem/player.h"
#include "requiem/room.h"
#include "requiem/sfx_ids.h"

namespace rq {

namespace {

using Kind = Mechanism::Kind;

const GameTable<int32_t> kThrows("cat.wall_throws", 8);        // the chips' four bursts (x, y speeds)
const GameTable<int32_t> kSpecks("cat.wall_specks", 16);       // and the eight chips in each
const GameTable<uint8_t> kCoffinBreak("cat.coffin_break", 10);
const GameTable<int16_t> kPieceAt("cat.coffin_at", 12);        // the coffin's six pieces: where from (x, y),
const GameTable<int32_t> kPieceThrows("cat.coffin_throws", 12);  // their speeds,
const GameTable<int16_t> kPieceFeet("cat.coffin_feet", 6);     // how far below them the ground is felt,
const GameTable<int16_t> kPieceFalls("cat.coffin_falls", 6);   // their weight and spin
const GameTable<int16_t> kPieceSpins("cat.coffin_spins", 6);
const GameTable<int16_t> kDip("top.lift_bob", 8);              // a lift's dip as he lands (the Keep's lifts' own)

constexpr UpperFlag kWallFlags[3] = {UpperFlag::CryptWall0, UpperFlag::CryptWall1, UpperFlag::CryptWall2};
constexpr int kWallPictures[3] = {4, 0xA, 0xA};  // each wall's first picture: whole, three cracks, top gone, bottom gone
constexpr int kWallFinds[3] = {-1, 0, 4};        // the stage's prize each leaves
constexpr int kCracks = 3, kTopGone = 4, kBottomGone = 5;
constexpr int kHalfHp = 8, kCrackEvery = 2;      // a half's strength; damage it shrugs off before cracking
constexpr int kTop = 1, kBottom = 2;

constexpr int kLiftTop = 0x98, kLiftBottom = 0x148;
constexpr int kPressTime = 0x20;                 // frames on the switch before it gives

bool stands_on(const Player& p, const Mechanism& m) {
  if (!m.solid_w || !p.contact.ground || p.vy < 0) return false;
  const int feet = fx_floor(p.y) + sensors::FEET, top = fx_floor(m.y) + m.solid_dy - m.solid_h;
  return std::abs(feet - top) <= 2 && std::abs(fx_floor(p.x) - fx_floor(m.x) - m.solid_dx) <= m.solid_w + 4;
}

// The wall's tiles, named after what is left of it.
void lay_wall(Room& room, const Mechanism& m) {
  const int left = !m.frame ? 0 : m.frame - kWallPictures[m.params] <= kCracks ? 1 : m.frame - kWallPictures[m.params] + 1;
  room.apply_swap("crypt_wall" + std::to_string(m.params) + "_" + std::to_string(left));
}

}  // namespace

bool Mechanisms::spawn_catacombs(Mechanism& m, Room& room, const CastleFlags& f) {
  switch (m.kind) {
    case Kind::CbWall: {
      m.z = 0xA8;
      const bool open = f.has(kWallFlags[m.params]);
      m.frame = open ? 0 : kWallPictures[m.params];
      m.step = open ? 2 : 1;
      lay_wall(room, m);
      list.push_back(m);
      if (open) break;
      const bool left = m.params == 0;
      for (const int half : {kTop, kBottom}) {
        Mechanism h = m;
        h.kind = Kind::CbHalf;
        h.sub = half;
        h.frame = 0;
        h.x += fx_from_int(left ? 0x10 : 4);
        h.y += fx_from_int((left ? 0x20 : 0x10) + (half == kBottom ? 0x20 : 0));
        h.hp = h.timer = kHalfHp;
        h.hit_state = 2;
        h.half_w = 0x10;
        h.half_h = 0xC;
        h.box_dy = -0xC;
        list.push_back(h);
      }
      break;
    }
    case Kind::CbLift:
      m.frame = 3;
      m.solid_w = 16;
      m.solid_h = 7;
      list.push_back(m);
      break;
    case Kind::CbCoffin:
      m.frame = 0x13;
      m.z = 0x70;
      m.facing_left = m.params >> 8;
      m.params &= 0xFF;
      m.hit_state = 2;
      m.hp = 2;
      m.half_w = 8;
      m.half_h = 0x14;
      list.push_back(m);
      break;
    case Kind::CbLight: {
      const bool lit = f.has(UpperFlag::SpikesLit);
      m.z = 0xC0;
      m.solid_w = m.solid_dx = 0x28;
      m.solid_dy = 0xC;
      m.solid_h = lit ? 8 : 10;
      m.frame = lit ? 2 : 1;
      m.palette = 0x8000 | (lit ? 0x9B : 0x9A);
      m.step = lit ? 7 : 1;
      m.timer = kPressTime;
      list.push_back(m);
      break;
    }
    default:
      break;
  }
  return true;
}

// Four bursts of eight chips off the wall's face.
void Mechanisms::chip_wall(const Mechanism& wall) {
  for (size_t burst = 0; burst < 4; ++burst)
    for (size_t k = 0; k < 8; ++k) {
      DoorSpeck s;
      s.alive = true;
      s.kind = DoorSpeck::Chip;
      s.z = wall.z;
      s.x = wall.x + fx_from_int(wall.params ? 8 : 0x20);
      s.y = wall.y + fx_from_int(0x20);
      s.vx = kThrows[burst * 2] + kSpecks[k * 2];
      s.vy = kThrows[burst * 2 + 1] + kSpecks[k * 2 + 1];
      const auto spare = std::find_if(specks.begin(), specks.end(), [](const DoorSpeck& o) { return !o.alive; });
      if (spare != specks.end()) *spare = s;
      else specks.push_back(s);
    }
}

void Mechanisms::update_catacombs(Mechanism& m, bool hit, Room& room, Player& p, int cam_y, CastleFlags& f,
                                  const std::function<int()>& random, std::vector<Mechanism>& made) {
  (void)hit, (void)cam_y;
  const int x = fx_floor(m.x), y = fx_floor(m.y);
  auto puff = [&](int px, int py) { spawned.push_back(make_intense_explosion(px, py, 0x10, 0xC0)); };
  switch (m.kind) {
    case Kind::CbWall: {
      // `count` is the damage its halves passed on, `sub` which are gone.
      if (m.step == 1) {
        const int was = m.frame, first = kWallPictures[m.params];
        if (m.count > kCrackEvery) {
          m.count = 0;
          sounds.push_back(sfx::WALL_DEBRIS_B);
          chip_wall(m);
          if (!m.sub) m.frame = std::min(m.frame + 1, first + kCracks);
        }
        if (m.sub == (kTop | kBottom)) {
          if (m.params == 0) sounds.push_back(sfx::WALL_DEBRIS_B);
          f.set(kWallFlags[m.params]);
          m.frame = 0;
          m.step = 2;
        } else if (m.sub) {
          m.frame = first + (m.sub == kTop ? kTopGone : kBottomGone);
        }
        if (m.frame != was) lay_wall(room, m);
      } else {
        if (const int prize = kWallFinds[m.params]; prize >= 0) finds.push_back({prize, x + 8, y, m.object});
        m.gone = true;
      }
      break;
    }

    case Kind::CbHalf: {
      const auto wall = std::find_if(list.begin(), list.end(),
                                     [&](const Mechanism& w) { return w.kind == Kind::CbWall && w.object == m.object; });
      if (wall != list.end()) {
        wall->count += m.timer - m.hp;
        if (m.dead) wall->sub |= m.sub;
      }
      m.timer = m.hp;
      if (!m.dead) break;
      spawned.push_back(make_explosion(x, y - 8, 0x13, 0xC0));
      for (int k = -1; k <= 1; ++k) puff(x + k * 0x10, y);
      for (int k = 0; k < 4; ++k) {
        Mechanism b;
        b.kind = Kind::CbBrick;
        b.params = k;
        b.z = m.z;
        b.x = m.x + fx_from_int(k * 8 - 0x10 + (random() & 3));
        b.y = m.y - fx_from_int((random() & 7) + (m.sub == kBottom ? 0x18 : 0));
        made.push_back(b);
      }
      m.gone = true;
      break;
    }

    case Kind::CbBrick:
      // Down, one low bounce that sets it turning, and to dust.
      m.x += m.vx;
      m.y += m.vy;
      m.vy += FX(0.125);
      if (m.sub) m.rotate += m.params > 1 ? 0x10 : -0x10;
      if (!classify(room, fx_floor(m.x), fx_floor(m.y) + 2).effects) break;
      if (m.sub++) {
        puff(fx_floor(m.x), fx_floor(m.y));
        m.gone = true;
      }
      m.vy = -FX(1.75);
      break;

    case Kind::CbLift: {
      if (m.params) {
        if (y > kLiftBottom) m.open = true;  // going up
        if (y < kLiftTop) m.open = false;
        m.y += m.open ? -FX(0.5) : FX(0.5);
      }
      const bool on = stands_on(p, m);
      const int moved = fx_floor(m.y) - y;
      if (on && moved) p.y += fx_from_int(moved);
      if (on && !m.stood_on && m.timer == 0) m.timer = 8;
      if (m.timer > 0) {
        const int d = kDip.loaded() ? kDip[size_t(--m.timer)] : (--m.timer, 0);
        m.y += fx_from_int(d);
        if (on) p.y += fx_from_int(d);
      }
      m.stood_on = on;
      break;
    }

    case Kind::CbCoffin:
      if (m.step == 1) {
        if (!m.dead) break;
        sounds.push_back(sfx::WALL_DEBRIS_B);
        m.hit_state = 0;
        m.step = 2;
        break;
      }
      if (kCoffinBreak.loaded() && play_pairs(m.pose, m.pose_timer, m.frame, kCoffinBreak.data())) break;
      sounds.push_back(sfx::FM_EXPLODE_B);
      for (int k = 0; k < 6; ++k) {
        const size_t at = size_t(k) * 2;
        Mechanism c;
        c.kind = Kind::CbCoffinPiece;
        c.params = k;
        c.frame = 0x15 + k;
        c.z = m.z;
        c.facing_left = m.facing_left;
        c.rotating = true;
        c.open = p.x < m.x;  // he is to its left: off to the right
        const int side = m.facing_left ? -1 : 1;
        c.x = m.x + fx_from_int(side * (kPieceAt[at] + 8));
        c.y = m.y + fx_from_int(kPieceAt[at + 1] + 0xE);
        c.vx = c.open ? -kPieceThrows[at] : kPieceThrows[at];
        c.vy = kPieceThrows[at + 1];
        made.push_back(c);
      }
      spawned.push_back(make_explosion(x, y, 0x11, m.z + 2));
      for (Enemy& e : make_fire_burst(x, y, random)) spawned.push_back(std::move(e));
      finds.push_back({m.params ? m.params : -1, x, y, m.object});
      m.gone = true;
      break;

    case Kind::CbCoffinPiece: {
      const size_t k = size_t(m.params);
      m.x += m.vx;
      m.y += m.vy;
      m.vy += kPieceFalls[k];
      m.rotate += m.open != m.facing_left ? -kPieceSpins[k] : kPieceSpins[k];
      const Collider c = classify(room, fx_floor(m.x), fx_floor(m.y) + kPieceFeet[k]);
      if (fx_floor(m.y) > room.pixel_height()) m.gone = true;
      if (!c.effects) break;
      m.y += fx_from_int(c.top);
      m.vy = -m.vy / 2;
      if (-m.vy >= kPieceFalls[k] * 2) break;
      puff(fx_floor(m.x), fx_floor(m.y));
      m.gone = true;
      break;
    }

    case Kind::CbLight: {
      // Steps 2 (the beam opens), 3 (narrows), 4 (dark), 5 (sweeps), 6 (the
      // flash fades), 7 done; `timer` the frames into each.
      m.stood_on = stands_on(p, m);
      auto next = [&]() { ++m.step; m.timer = 0; };
      ++m.timer;
      if (m.step == 1) {
        m.timer = m.stood_on ? m.timer - 2 : kPressTime;
        if (m.timer) break;
        sounds.push_back(sfx::LEVER_METAL_BANG);
        m.palette = 0x8000 | 0x94;
        m.frame = 2;
        m.solid_h = 8;
        p.y += fx_from_int(2);
        next();
      } else if (m.step == 2) {
        if (m.timer == 0x20) next();
      } else if (m.step == 3) {
        if (m.timer == 0x13) next();
      } else if (m.step == 4) {
        if (m.timer < 0x20) break;
        sounds.push_back(sfx::WEAPON_APPEAR);
        next();
      } else if (m.step == 5) {
        // Ever faster out to both sides, until it is past the picture's edges.
        m.count += m.sub;
        m.sub += m.bells;
        m.bells += 8;
        const int middle = x + kBeamMiddle - cam_x, reach = m.count >> 4;
        if (middle - reach >= 0 || middle + reach < 0x100) break;
        f.set(UpperFlag::SpikesLit);
        m.palette = 0x8000 | 0x9B;
        next();
      } else if (m.step == 6) {
        if (m.timer * 7 >= 0xC0) m.step = 7;
      }
      break;
    }
    default:
      break;
  }
}

}  // namespace rq
