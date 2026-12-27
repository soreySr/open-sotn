// The Underground Caverns' moving parts (castle_mechanisms.h, Kinds Cv*).
// Our own implementation of the rules of the original's st/no4 entities
// (sotn-decomp: first_c_file.c, e_secrets.c, water_slow_zone.h,
// cavern_bg_effects.h's water box; US). Tiles are the rooms' cv_* swaps.
//
// - Water box (room 22): pushed a pixel every fourth frame by Alucard
//   walking into its side, between x 0x720 and 0x7A0. At 0x720 it stops the
//   leak beside it for good, and the water backs up into the alcove
//   (CvLeak): a pixel every 8 frames up to 64. The guards in there panic
//   once it is 20 deep and drown at 52 (CastleFlags::no4_water 2, 3; the
//   Spear Guard's trapped kind in enemy.cpp).
// - Ice platforms (room 22): stood on, one sinks a pixel a frame to 4 deep
//   and leans towards him; left alone it comes back up.
// - Falling water (rooms 25 and 26, CvStream): inside a box of
//   no4.stream_boxes, rising through the fall costs an eighth of the speed
//   each frame, and going down with it the water no longer slows him.
// - Thin ice (room 25): the ledges' icy tiles break as he walks over them,
//   each leaving a glint (CvGlint) that turns and fades as it sinks.
// - The crystal floor (room 1) and the cracked wall (room 8): three hits,
//   each a further stage of their tiles; the third opens them for good, the
//   wall throwing sixteen bouncing stones (CvStone).
// - The wooden bridge. Room 17: a block in the wall, pushed in 8 px, brings
//   a Skeleton Ape whose barrel breaks that room's floor (CvTrapFloor); as
//   he goes back across a message says that something is by the bridge.
//   Room 15: from then on an ape waits there, and its barrel bursting on the
//   bridge brings that down too (CvBridge), its planks tumbling away.
//   CastleFlags::no4_bridge: 1 the block pushed, 3 the bridge gone.
//
// TODO(verify) against the original: the box's and block's underside (solid
// here); the map square the broken floor and wall reveal (not drawn).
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

const GameTable<uint16_t> kIceSizes("no4.ice_sizes", 6);         // half width, half height by parameter
const GameTable<int16_t> kStreamBoxes("no4.stream_boxes", 12);   // x, width, y, height by parameter
const GameTable<int16_t> kPlankX("no4.plank_x", 8);
const GameTable<int16_t> kPlankY("no4.plank_y", 8);
const GameTable<uint16_t> kPlankFrame("no4.plank_frames", 8);
const GameTable<uint16_t> kPlankFlip("no4.plank_flips", 8);
const GameTable<int16_t> kPlankSpin("no4.plank_spins", 8);
const GameTable<int32_t> kPlankLift("no4.plank_speeds", 8);

constexpr int kDefaultZ = 0x88;
constexpr int kBoxStart = 0x760, kBoxHome = 0x720, kBoxEnd = 0x7A0;
constexpr int kLeakX = 0x711, kAlcoveFull = 0x40, kPanicDepth = 0x14, kDrownDepth = 0x34;
constexpr int kBlockOut = 52, kBlockIn = 44;
constexpr int kBridgeX = 0x380;
constexpr int kIceSink = 4;
constexpr int kIceRow = 11;  // the tiles of room 25's ledges

bool flying(const Player& p) { return p.state == PlayerState::Bat || p.state == PlayerState::Mist; }

// Which way Alucard is walking into the side of a solid (1 right, -1 left, 0 not).
int leaning_on(const Player& p, const Mechanism& m) {
  if (p.state != PlayerState::Walk || !p.contact.ground) return 0;
  const int dx = fx_floor(m.x) - fx_floor(p.x), dy = fx_floor(m.y) - fx_floor(p.y);
  if (std::abs(dy) >= m.solid_h + sensors::FEET - 1) return 0;
  if (std::abs(dx) > m.solid_w + sensors::WALL_X + 1 || std::abs(dx) < m.solid_w) return 0;
  if (dx > 0) return p.vx > 0 ? 1 : 0;
  return p.vx < 0 ? -1 : 0;
}

bool standing_on(const Player& p, const Mechanism& m) {
  if (!p.contact.ground || flying(p)) return false;
  const int top = fx_floor(m.y) + m.solid_dy - m.solid_h, feet = fx_floor(p.y) + sensors::FEET;
  return std::abs(feet - top) <= 2 && std::abs(fx_floor(p.x) - fx_floor(m.x)) <= m.solid_w + sensors::WALL_X;
}

// Places an ice platform's picture and box from how deep it is (count) and
// where the weight is (0 at its middle).
void settle_ice(Mechanism& m, int weight) {
  const int lean = std::abs(weight) * m.count * 0x100 / 56;
  m.y = fx_from_int(m.rest_y + m.count - lean / 0x100);
  m.solid_dy = m.rest_y + m.count - fx_floor(m.y);
  const int turn = iatan2(lean, 0x3800);
  m.rotate = (weight > 0 ? turn : -turn) & 0xFFF;
}

const Room::TileSwap* tile_named(const Room& room, const char* name) {
  for (const Room::TileSwap& t : room.swaps)
    if (t.name == name) return &t;
  return nullptr;
}

}  // namespace

bool Mechanisms::spawn_caverns(Mechanism& m, Room& room, const CastleFlags& f) {
  m.z = kDefaultZ;
  switch (m.kind) {
    case Kind::CvBox:
      m.frame = 6;
      m.x = fx_from_int(f.no4_water ? kBoxHome : kBoxStart);
      m.solid_w = m.half_w = 16;
      m.solid_h = m.half_h = 17;
      m.solid_block = true;
      break;
    case Kind::CvLeak:
      // Placed at both sides of the alcove; there is one.
      for (const Mechanism& other : list)
        if (other.kind == Kind::CvLeak) return true;
      m.x = fx_from_int(kLeakX);
      m.palette = 0x44;
      m.frame = f.no4_water ? 0 : 7;
      m.count = f.no4_water ? kAlcoveFull : 0;
      break;
    case Kind::CvIce:
      m.params = std::clamp(m.params, 0, 2);
      m.frame = 25 + m.params;
      m.rotating = true;
      m.rest_y = fx_floor(m.y);
      m.solid_w = m.half_w = kIceSizes.loaded() ? kIceSizes[size_t(m.params * 2)] : 32;
      m.solid_h = m.half_h = kIceSizes.loaded() ? kIceSizes[size_t(m.params * 2 + 1)] : 15;
      break;
    case Kind::CvStream:
    case Kind::CvThinIce:
      break;
    case Kind::CvCrystal:
    case Kind::CvWall: {
      const bool floor = m.kind == Kind::CvCrystal, open = floor ? f.no4_floor : f.no4_wall;
      const std::string tiles = floor ? "cv_crystal_" : "cv_wall_";
      if (floor) room.apply_swap("bg_cv_crystal_cave");  // the rock seen once it is open
      room.apply_swap(tiles + (open ? "3" : "0"));
      if (open) return true;
      m.hit_state = 2;
      m.half_w = floor ? 16 : 8;
      m.half_h = floor ? 16 : 32;
      m.hp = 0x7FFF;
      break;
    }
    case Kind::CvBlock:
      m.frame = 40;
      m.x = fx_from_int(f.no4_bridge ? kBlockIn : kBlockOut);
      m.solid_w = m.half_w = 8;
      m.solid_h = m.half_h = 16;
      m.solid_block = true;
      break;
    case Kind::CvTrapFloor:
      if (f.no4_bridge) {
        room.apply_swap("cv_floor_gone");
        return true;
      }
      break;
    case Kind::CvBridge:
      // Placed at each end, for either way in.
      for (const Mechanism& other : list)
        if (other.kind == Kind::CvBridge) return true;
      if (f.no4_bridge > 1) {
        room.apply_swap("cv_bridge_gone");
        return true;
      }
      m.x = fx_from_int(kBridgeX);
      break;
    case Kind::CvCaveFront:
      m.z = 0x68;
      m.frame = 0x22;
      break;
    default:
      return false;
  }
  list.push_back(m);
  return true;
}

void Mechanisms::update_caverns(Mechanism& m, bool hit, Room& room, Player& p, int cam_y, CastleFlags& f,
                                const std::function<int()>& random, std::vector<Mechanism>& made) {
  const int x = fx_floor(m.x), y = fx_floor(m.y);
  auto heard = [&](int id) {  // from where it is on the screen
    int volume = 0, pan = 0;
    if (positional_level(x - cam_x, y - cam_y, volume, pan)) sounds.push_back(id | volume << 16 | (pan + 9) << 24);
  };
  auto piece = [&](Kind kind, int px, int py) {
    Mechanism q;
    q.kind = kind;
    q.x = fx_from_int(px);
    q.y = fx_from_int(py);
    q.z = kDefaultZ;
    q.rotating = true;
    return q;
  };
  // A wooden floor going up: three planks and a row of blasts.
  auto blow_up = [&] {
    heard(sfx::WOODEN_BRIDGE_EXPLODE);
    for (int k = 1; kPlankX.loaded() && k < 4; ++k) {
      Mechanism plank = piece(Kind::CvPlank, x + kPlankX[size_t(k)], y + kPlankY[size_t(k)]);
      plank.params = k;
      plank.frame = kPlankFrame[size_t(k)];
      plank.facing_left = kPlankFlip[size_t(k)] != 0;
      plank.vy = kPlankLift[size_t(k)];
      made.push_back(plank);
    }
    for (int k = 0; k < 10; ++k) {
      const int across = (random() & 7) * 2, down = (random() & 7) * 4;
      spawned.push_back(make_explosion(x - 79 + k * 16 + across, y - 7 + down, 0x11, m.z + 2));
    }
  };
  switch (m.kind) {
    case Kind::CvBox: {
      const int way = leaning_on(p, m);
      if (!way) break;
      if (m.timer) {
        --m.timer;
        break;
      }
      m.timer = 3;
      if (way > 0 ? x >= kBoxEnd : x <= kBoxHome) break;
      m.x += fx_from_int(way);
      p.x += fx_from_int(way);
      if (x + way == kBoxHome) f.no4_water = 1;
      break;
    }
    case Kind::CvLeak:
      if (!f.no4_water) {
        m.frame = 7 + (m.frame - 6) % 3;
        break;
      }
      m.frame = 0;
      if (m.count >= kAlcoveFull) break;
      if (m.timer++ % 8) break;
      if (!m.count) sounds.push_back(sfx::WATER_BUBBLE);
      ++m.count;
      if (m.count == kPanicDepth || m.count == kDrownDepth) ++f.no4_water;
      break;
    case Kind::CvIce: {
      const int before = m.count;
      m.stood_on = standing_on(p, m);
      m.count = m.stood_on ? std::min(before + 1, kIceSink) : std::max(before - 1, 0);
      if (m.stood_on) p.y += fx_from_int(m.count - before);
      settle_ice(m, fx_floor(p.x) - x);
      break;
    }
    case Kind::CvStream: {
      if (!kStreamBoxes.loaded()) break;
      const size_t row = size_t(std::clamp(m.params, 0, 2)) * 4;
      const int dx = fx_floor(p.x) - kStreamBoxes[row], dy = fx_floor(p.y) - kStreamBoxes[row + 2];
      if (dx < 0 || dx > kStreamBoxes[row + 1] || dy < 0 || dy > kStreamBoxes[row + 3]) break;
      if (p.vy < 0) p.vy = p.vy * 7 / 8;
      else if (p.vy > 0) p.with_the_fall = true;
      break;
    }
    case Kind::CvThinIce: {
      const bool wolf = p.state == PlayerState::Wolf;
      const int at = fx_floor(p.x), height = fx_floor(p.y), reach = wolf ? 12 : 8;
      if (flying(p) || height <= 0x97 || height >= (wolf ? 0xAB : 0xC7) || room.fg.empty()) break;
      static const char* const kThin[][2] = {
          {"cv_ice_a", "cv_ice_broken"}, {"cv_ice_b", "cv_ice_broken"}, {"cv_ice_c", "cv_ice_bare"}};
      for (int foot = at - reach; foot <= at + reach; foot += 8) {
        if (!((foot >= 0xA40 && foot < 0xAE0) || (foot >= 0xB80 && foot < 0xBE0))) continue;
        const size_t cell = size_t(kIceRow) * size_t(room.width) + size_t(foot >> 4);
        if (cell >= room.fg.size()) continue;
        for (const auto& [whole, broken] : kThin) {
          const Room::TileSwap *was = tile_named(room, whole), *now = tile_named(room, broken);
          if (!was || !now || room.fg[cell] != was->picture) continue;
          room.fg[cell] = now->picture;
          room.codes[cell] = now->code;
          Mechanism glint = piece(Kind::CvGlint, (foot & ~15) + 8, 0xB2);
          glint.z = 0x9F;
          glint.frame = 12;
          glint.blend = 0x30;
          glint.vx = 0;
          glint.params = at > (foot & ~15) + 8;
          made.push_back(glint);
          int volume = 0, pan = 0;
          if (positional_level((foot & ~15) + 8 - cam_x, 0xB2 - cam_y, volume, pan))
            sounds.push_back(sfx::UNK_NO4_7BE | volume << 16 | (pan + 9) << 24);
          break;
        }
      }
      break;
    }
    case Kind::CvGlint:
      m.rotate = (m.rotate + (m.params ? 0x20 : -0x20)) & 0xFFF;
      m.y += FX(0.5);
      m.shade -= 4;
      m.gone = m.shade < 8;
      break;
    case Kind::CvCrystal:
    case Kind::CvWall: {
      const bool floor = m.kind == Kind::CvCrystal;
      if (m.step == 1) {
        if (hit) m.step = 2;
      } else if (m.step == 2) {
        ++m.count;
        room.apply_swap((floor ? "cv_crystal_" : "cv_wall_") + std::to_string(m.count));
        spawned.push_back(make_explosion(x, y, 0x11, m.z + 2));
        m.timer = floor ? 32 : 20;
        m.step = 3;
        if (m.count < 3) break;
        sounds.push_back(sfx::WALL_DEBRIS_B);
        m.gone = true;
        m.hit_state = 0;
        if (floor) {
          spawned.push_back(make_explosion(x, y, 0x13, m.z + 2));
          f.no4_floor = true;
          break;
        }
        f.no4_wall = true;
        for (int k = 0; k < 16; ++k) {
          Mechanism stone = piece(Kind::CvStone, x + (random() & 0xF) - 4, y - 31 + k * 4);
          stone.vx = (random() << 8) + FX(0.5);
          stone.frame = (random() & 1) ? 0x26 : 0x27;
          made.push_back(stone);
        }
      } else if (--m.timer <= 0) {
        m.step = 1;
      }
      break;
    }
    case Kind::CvStone: {
      m.x += m.vx;
      m.y += m.vy;
      m.rotate = (m.rotate + 0x20) & 0xFFF;
      m.vy += FX(0.125);
      const Collider under = classify(room, fx_floor(m.x), fx_floor(m.y) + 6);
      if (under.effects & fx_bits::SOLID) {
        m.y += fx_from_int(under.top);
        if (m.vy < FX(0.5)) {
          spawned.push_back(make_intense_explosion(fx_floor(m.x), fx_floor(m.y), 0x10, m.z));
          m.gone = true;
        } else {
          m.vy = -m.vy * 2 / 3;
        }
      }
      if (fx_floor(m.y) > room.pixel_height() + 64) m.gone = true;
      break;
    }
    case Kind::CvBlock:
      // Pushed in: a pixel every third frame.
      if (leaning_on(p, m) < 0) {
        if (m.timer) {
          --m.timer;
        } else {
          m.timer = 2;
          if (x > kBlockIn) {
            m.x -= fx_from_int(1);
            p.x -= fx_from_int(1);
            if (x - 1 == kBlockIn) {
              f.no4_bridge = 1;
              heard(sfx::SWITCH_CLICK);
              m.step = 2;
            }
          }
        }
      }
      if (m.step == 2 && fx_floor(p.x) > 0x80) {
        sounds.push_back(sfx::WALL_DEBRIS_A | 0x7F << 16 | (8 + 9) << 24);
        message = 2;
        m.step = 3;
      }
      break;
    case Kind::CvTrapFloor:
      if (m.step == 1 && f.no4_bridge) {
        call_ape = true;
        ape_x = x + 0x60;
        ape_y = y - 0x60;
        m.step = 2;
      } else if (m.step == 2 && barrel_burst) {
        room.apply_swap("cv_floor_gone");
        blow_up();
        m.gone = true;
      }
      break;
    case Kind::CvBridge:
      if (f.no4_bridge == 1 && barrel_burst && barrel_y > 128 && barrel_x > 0x328 && barrel_x < 0x3D8) {
        f.no4_bridge = 3;
        room.apply_swap("cv_bridge_gone");
        blow_up();
        m.gone = true;
      }
      break;
    case Kind::CvPlank:
      if (m.vy < FX(8)) m.vy += FX(0.25);
      m.y += m.vy;
      if (kPlankSpin.loaded()) m.rotate = (m.rotate + kPlankSpin[size_t(m.params & 7)]) & 0xFFF;
      if (fx_floor(m.y) > room.pixel_height() + 64) m.gone = true;
      break;
    default:
      break;
  }
}

int Mechanisms::alcove_water(const CastleFlags& f) const {
  for (const Mechanism& m : list)
    if (m.kind == Kind::CvLeak) return m.count;
  return f.no4_water ? kAlcoveFull : 0;
}

bool Mechanisms::leaking() const {
  return std::any_of(list.begin(), list.end(), [](const Mechanism& m) { return m.kind == Kind::CvLeak && m.frame; });
}

}  // namespace rq
