// The moving parts of Olrox's Quarters (castle_mechanisms.h, Kinds Ox*). Our
// own implementation of the rules of the original's e_secrets_no2.h,
// e_prisoner.h, no2_bg.h and e_background_house.h (US):
//
// - A cracked wall at the end of the hall of bookcases: three blows bring it
//   down, slabs first and the rest half a second later. What it throws lies
//   beyond it too, for the first visit.
// - A cracked ceiling over the long gallery: it wears 128 damage, sparking,
//   and never shows a crack.
// - The prisoners behind the bars: one who hears him close by may come to the
//   light, rattle the bars while he stays, and go back into the dark after.
// - Pictures: the far bookcases, the fountain's water, the balcony, the
//   houses outside, the moon's glow, the torches' flames.
#include <algorithm>
#include <cstdlib>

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

const GameTable<int32_t> kThrows("no2.chip_throws", 32);  // the chips' speeds (x, y), by which chip
const GameTable<int16_t> kSpins("no2.chip_spins", 18);
const GameTable<uint8_t> kStepsOut("no2.prisoner_steps_out", 18);
const GameTable<uint8_t> kRattles("no2.prisoner_rattles", 6);
const GameTable<uint8_t> kTurns("no2.prisoner_turns", 18);
const GameTable<uint8_t> kLooksBack("no2.prisoner_looks_back", 8);
const GameTable<uint8_t> kGivesUp("no2.prisoner_gives_up", 6);
const GameTable<uint8_t> kReturns("no2.prisoner_returns", 6);
const GameTable<uint8_t> kStepsBack("no2.prisoner_steps_back", 18);

constexpr int kWallBlows = 3, kBetweenBlows = 0x10, kSlabTime = 0x20, kDustTime = 0x180;
constexpr int kFirstCrack = 12;       // the wall's cracked pictures (set 2)
constexpr int kCeilingHp = 0x80, kSparks = 16, kMostSparks = 29;
constexpr int kFirstLoose = 12;       // of the chips' kinds: 8-11 lie beyond the wall, 12-15 fall from the ceiling
constexpr int kEarshot = 0x40;        // how near he must be for a prisoner to come
constexpr int kDarkZ = 0x1E, kHandsZ = 0x6A;
constexpr int kReddenFrom = 0x304, kReddenEvery = 0x10, kReddest = 31;
constexpr int kFlameOut = 10;         // a torch's stump (set 2)

// A chip's life: falling whole, then as splinters that bounce once and go.
enum ChipStep { Whole = 1, Splinter };

// A prisoner's steps.
enum PrisonerStep { Waiting = 1, Coming, Rattling, Turning, LookingBack, Returning, GivingUp, Leaving, Shy };

Mechanism chip(int kind, int x, int y) {
  Mechanism c;
  c.kind = Kind::OxChip;
  c.params = kind;
  c.x = fx_from_int(x);
  c.y = fx_from_int(y);
  c.z = 0x68;
  c.step = Whole;
  c.count = 16;  // its size
  if (kThrows.loaded()) {
    c.vx = kThrows[size_t(kind) * 2];
    c.vy = kThrows[size_t(kind) * 2 + 1];
  }
  if (kind >= 8 && kind < kFirstLoose) {
    c.count = 8;
    c.step = Splinter;
  }
  return c;
}

int spin(const Mechanism& c) {
  if (c.step == Splinter && !c.params) return -0x40;
  return kSpins.loaded() ? kSpins[size_t(std::clamp(c.params, 0, 17))] : 0;
}

}  // namespace

bool Mechanisms::spawn_olrox(const Room::Object& o, int index, Room& room, const CastleFlags& f) {
  static const struct { const char* name; Kind kind; int z; } kOurs[] = {
      {"secret_wall", Kind::OxWall, 0xA8},    {"secret_ceiling", Kind::OxCeiling, 0x68}, {"secret_wall_debris", Kind::OxRubble, 0x68},
      {"prisoner", Kind::OxPrisoner, kDarkZ}, {"unk_19", Kind::OxShelves, 0x10},         {"unk_1a", Kind::OxFountain, 0x80},
      {"unk_1b", Kind::OxBalcony, 0xA0},       {"unk_1c", Kind::OxNight, 0},              {"unk_1d", Kind::OxFlame, 0x80},
      {"3d_house_spawner", Kind::OxHouses, 0x58}, {"unk_20", Kind::OxMoon, 0x142},
  };
  const auto* it = std::find_if(std::begin(kOurs), std::end(kOurs), [&](const auto& k) { return o.name == k.name; });
  if (it == std::end(kOurs)) return false;
  // One of each of the pictures that fill the screen, however often it is placed.
  const bool whole_screen = it->kind == Kind::OxShelves || it->kind == Kind::OxNight || it->kind == Kind::OxHouses || it->kind == Kind::OxMoon;
  for (const Mechanism& m : list)
    if (m.object == index || (whole_screen && m.kind == it->kind)) return true;
  Mechanism m;
  m.kind = it->kind;
  m.object = index;
  m.slot = o.slot;
  m.params = o.params;
  m.x = m.prev_x = fx_from_int(o.x);
  m.y = fx_from_int(o.y);
  m.z = it->z;
  m.set = 2;
  m.step = 1;
  switch (m.kind) {
    case Kind::OxWall:
      if (f.has(UpperFlag::OlroxWall)) {
        room.apply_swap("olrox_wall_open");
        return true;
      }
      m.hit_state = 2;
      m.half_w = 16;
      m.half_h = 40;
      break;
    case Kind::OxCeiling:
      room.apply_swap(f.has(UpperFlag::OlroxCeiling) ? "olrox_ceiling_open" : "olrox_ceiling_shut");
      if (f.has(UpperFlag::OlroxCeiling)) return true;
      m.hit_state = 2;
      m.hp = kCeilingHp;
      m.half_w = 16;
      m.half_h = 40;
      break;
    case Kind::OxRubble:
      if (!olrox_dust) return true;
      break;
    case Kind::OxPrisoner:
      m.set = 3;
      m.palette = 0x203 + (m.params & 1);
      m.shade = 0x80;  // of the dark over him
      break;
    case Kind::OxFountain:
      m.frame = 3;
      m.timer = 2;
      break;
    case Kind::OxBalcony:
      m.frame = 1;
      break;
    case Kind::OxFlame:
      // It burns on a torch he can break: the one just above its own place.
      m.home_x = -1;
      for (size_t k = 0; k < room.objects.size(); ++k)
        if (room.objects[k].name == "breakable" && room.objects[k].x == o.x && std::abs(room.objects[k].y - o.y) <= 16) m.home_x = int(k);
      break;
    default:
      break;
  }
  list.push_back(m);
  return true;
}

void Mechanisms::update_olrox(Mechanism& m, bool hit, Room& room, const Player& p, int cam_y, CastleFlags& f,
                              const std::function<int()>& random, std::vector<Mechanism>& made) {
  const int x = fx_floor(m.x), y = fx_floor(m.y);
  const int away = std::abs(fx_floor(p.x) - x);
  auto puff = [&](int px, int py) { spawned.push_back(make_intense_explosion(px, py, 0x10, 0xAA)); };
  auto play = [&](const GameTable<uint8_t>& t) { return t.loaded() ? play_pairs(m.pose, m.pose_timer, m.frame, t.data()) : 0; };
  auto go = [&](int step) { m.step = step; m.pose = m.pose_timer = 0; };
  switch (m.kind) {
    case Kind::OxWall: {
      if (m.step == 1) {
        if (hit) {
          sounds.push_back(sfx::WALL_DEBRIS_B);
          m.timer = kBetweenBlows;
          ++m.count;
          m.step = 2;
        }
        if (m.count == kWallBlows) {
          // Two slabs come away over it, and half a second later it falls.
          m.hit_state = 0;
          for (int k = 0; k < 2; ++k) {
            Mechanism slab;
            slab.kind = Kind::OxSlab;
            slab.object = m.object;
            slab.x = fx_from_int(x - 17);
            slab.y = fx_from_int(y + (k ? 8 : -24));
            slab.z = m.z;
            made.push_back(slab);
          }
          m.timer = kSlabTime;
          m.step = 3;
        }
      } else if (m.step == 2) {
        m.frame = kFirstCrack + m.count - 1;
        if (--m.timer == 0) m.step = 1;
      } else if (m.step == 4) {
        olrox_dust = --m.timer;
        m.gone = !m.timer;
      } else if (--m.timer == 0) {
        f.set(UpperFlag::OlroxWall);
        room.apply_swap("olrox_wall_open");
        for (Mechanism& s : list)
          if (s.kind == Kind::OxSlab) s.gone = true;
        for (int k = 0; k < 8; ++k) made.push_back(chip(k, x - 8 + (k & 1) * 16, y - 24 + (k / 2) * 16));
        spawned.push_back(make_explosion(x, y + 32, 0x13, 0xAA));
        for (int k = 0; k < 8; ++k) {
          const int dx = 15 - (random() & 31), dy = 15 - (random() & 31);
          puff(x + dx, y + dy);
        }
        sounds.push_back(sfx::WALL_DEBRIS_B);
        m.frame = 0;
        m.timer = olrox_dust = kDustTime;
        m.step = 4;
      }
      break;
    }

    case Kind::OxCeiling: {
      if (hit) {
        const auto live = std::count_if(specks.begin(), specks.end(), [](const DoorSpeck& s) { return s.alive; });
        for (int k = 0; k < std::min(kSparks, kMostSparks - int(live)); ++k) {
          DoorSpeck s;
          s.alive = true;
          s.kind = DoorSpeck::Spark;
          s.z = m.z;
          s.life = 0x20;
          s.x = m.x;
          s.y = m.y + fx_from_int(8);
          s.vx = 0x7000 - ((random() & 7) << 13);
          s.vy = 0x7000 - ((random() & 7) << 13);
          const auto spare = std::find_if(specks.begin(), specks.end(), [](const DoorSpeck& d) { return !d.alive; });
          if (spare != specks.end()) *spare = s;
          else specks.push_back(s);
        }
      }
      if (!m.dead) break;
      f.set(UpperFlag::OlroxCeiling);
      room.apply_swap("olrox_ceiling_open");
      for (int k = 0; k < 4; ++k) made.push_back(chip(kFirstLoose + k, x - 8 + (k & 1) * 16, y + (k / 2) * 16));
      spawned.push_back(make_explosion(x, y + 32, 0x13, 0xAA));
      for (int k = 0; k < 8; ++k) {
        const int dx = 15 - (random() & 31), dy = random() & 31;
        puff(x + dx, y + dy);
      }
      sounds.push_back(sfx::WALL_DEBRIS_B);
      m.gone = true;
      break;
    }

    case Kind::OxRubble:
      olrox_dust = 0;
      for (int k = 0; k < 4; ++k) made.push_back(chip(8 + k, x, y));
      m.gone = true;
      break;

    case Kind::OxChip: {
      m.vy += m.step == Splinter ? FX(0.125) : m.params >= kFirstLoose ? 0x1800 : 0x800;
      m.rotate += spin(m);
      const int foot = y + (m.step == Splinter ? m.count / 2 : 4);
      const Collider c = classify(room, x, foot);
      if (y > room.pixel_height() + 32) m.gone = true;
      if (!(c.effects & fx_bits::SOLID)) {
        m.x += m.vx;
        m.y += m.vy;
        break;
      }
      if (m.step == Splinter) {
        m.y += fx_from_int(c.top);
        m.vy = -m.vy / 2;
        if (m.vy > -FX(0.25)) {
          spawned.push_back(make_intense_explosion(x, foot, 0x10, m.z));
          m.gone = true;
        }
        m.x += m.vx;
        m.y += m.vy;
        break;
      }
      // Down: three splinters where it was.
      for (int k = 0; k < 3; ++k) {
        Mechanism s = chip(0, x, foot + c.top - 8);
        s.step = Splinter;
        s.z = kHandsZ;
        if (m.params < kFirstLoose) {
          s.x += fx_from_int(k * 4);
          s.vx = -(random() & 7) * 0x2800;
        } else {
          s.vx = 0xE000 - ((random() & 7) << 14);
          s.params = s.vx > 0 ? 16 : 17;
        }
        s.vy = -FX(1.5) - ((random() & 7) << 13);
        s.count = (random() & 3) * 2 + 8;
        made.push_back(s);
      }
      m.gone = true;
      break;
    }

    case Kind::OxPrisoner:
      // `count`: he has come out before; `home_x`: how far to a side this time.
      switch (m.step) {
        case Waiting:
          m.frame = 0;
          if (away >= kEarshot) break;
          if (random() & (m.count ? 15 : 1)) {
            m.step = Shy;
            break;
          }
          m.count = 1;
          m.home_x = (random() & 3) * 7;
          if (random() & 1) m.home_x = -m.home_x;
          m.x += fx_from_int(m.home_x);
          go(Coming);
          break;
        case Coming:
          play(kStepsOut);
          if (--m.shade == 0) go(Rattling);
          break;
        case Rattling:
          if (!play(kRattles)) sounds.push_back(sfx::DUNGEON_PRISONER_RATTLE);
          if (away > kEarshot) go(Turning);
          break;
        case Turning:
          if (!play(kTurns)) go(random() & 1 ? Leaving : LookingBack);
          break;
        case LookingBack:
          if (!play(kLooksBack)) go(away < kEarshot ? Returning : GivingUp);
          break;
        case Returning:
          if (!play(kReturns)) go(Rattling);
          break;
        case GivingUp:
          if (!play(kGivesUp)) go(Leaving);
          break;
        case Leaving:
          play(kStepsBack);
          if (++m.shade > 0x80) {
            m.shade = 0x80;
            m.x -= fx_from_int(m.home_x);
            go(Waiting);
          }
          break;
        case Shy:
          m.frame = 0;
          if (away > kEarshot) m.step = Waiting;
          break;
      }
      break;

    case Kind::OxFountain:
      // Its water runs through seven palettes. Once he comes before it, down
      // on the path, it turns bit by bit to blood.
      if (m.step == 1 && cam_y >= kReddenFrom && away < 0x80) {
        m.step = 2;
        m.count = kReddenEvery;
      } else if (m.step == 2 && --m.count == 0) {
        m.count = kReddenEvery;
        reddened = std::min(reddened + 1, kReddest);
      }
      if (--m.timer == 0) {
        m.timer = 2;
        m.sub = (m.sub + 1) % 7;
      }
      m.palette = 0x8000 | (m.sub ? 0x47 + m.sub : 0x44);
      break;

    case Kind::OxFlame:
      if (!m.open) {
        m.frame = 4 + (m.timer++ / 10) % 5;
      } else if (m.step == 1) {
        for (int k = 0; k < 5; ++k) {
          const int dx = (random() & 15) - 8, dy = (random() & 15) - 8;
          spawned.push_back(make_intense_explosion(x + dx, y + dy, 0x10));
        }
        m.frame = kFlameOut;
        m.step = 2;
      }
      break;

    default:
      break;
  }
}

}  // namespace rq
