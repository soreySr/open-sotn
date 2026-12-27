// The Underground Caverns' water scenery; see cavern_scenery.h.
#include "requiem/cavern_scenery.h"

#include <algorithm>
#include <map>
#include <string>

#include "requiem/game_tables.h"

namespace rq {
namespace {
const GameTable<uint16_t> kPoolSpots("cavern.pool_spray_spots", 13);
const GameTable<uint16_t> kPourSpots("cavern.pour_spray_spots", 9);
struct FoamRow { int x, width, y, height, speed; };
}  // namespace
template <> struct detail::TableEntry<FoamRow> : detail::IntFields<FoamRow, 5> {};
namespace {
const GameTable<FoamRow> kFoam("cavern.foam", 2);
struct RoarRow { int from, slope, base, pan; };  // volume = (x - from) * slope / 4096 + base
}  // namespace
template <> struct detail::TableEntry<RoarRow> : detail::IntFields<RoarRow, 4> {};
namespace {
const GameTable<RoarRow> kRoar("cavern.roar", 4);

constexpr int kPoolY = 0x5B0, kPoolX = 0xBF, kPourY = 0x120;
constexpr double k16 = 65536.0;
}  // namespace

CavernScenery::Kind CavernScenery::kind_of(const std::string& name) {
  static const std::map<std::string, Kind> kNames = {
      {"water_surface", Surface},      {"water_tint", Tint},          {"cavern_window", Window},
      {"bg_column_parallax", Columns}, {"far_falls", Threads},        {"near_fall", NearFall},
      {"great_fall", GreatFall},       {"great_fall_mist", Mist},     {"great_fall_bubbles", PoolBubbles},
      {"great_fall_spray", PoolSpray}, {"great_fall_lip", Lip},       {"current_foam", Foam},
      {"pouring_water", Pouring},      {"pour_bubbles", PourBubbles}, {"pour_spray", PourSpray},
      {"front_falls", FrontFalls},     {"dark_passage", DarkPassage}, {"waterfall_roar", Roar}};
  const auto it = kNames.find(name);
  return it == kNames.end() ? None : it->second;
}

bool CavernScenery::has(Kind k) const {
  return std::any_of(pieces.begin(), pieces.end(), [k](const Piece& p) { return p.kind == k; });
}

// A wide room places most of them once at each end, so that one is always
// awake; both are the same thing.
void CavernScenery::enter(const Room& room) {
  pieces.clear();
  specks.clear();
  puffs.clear();
  ticks = flutter = alcove = 0;
  for (const Room::Object& o : room.objects) {
    Piece p{kind_of(o.name), o.x, o.y, o.params};
    if (p.kind == None) continue;
    const bool placed = p.kind == NearFall || p.kind == PourBubbles || p.kind == PourSpray;
    if (!placed && has(p.kind)) continue;
    pieces.push_back(p);
  }
}

void CavernScenery::set_alcove(bool leaking, int height) {
  alcove = height;
  auto leak = [](const Piece& p) { return (p.kind == Lip || p.kind == Foam) && p.params == 1; };
  const bool on = std::any_of(pieces.begin(), pieces.end(), leak);
  if (on && !leaking) std::erase_if(pieces, leak);
  if (!on && leaking) {
    pieces.push_back({Lip, 0, 0, 1});
    pieces.push_back({Foam, 0, 0, 1});
  }
}

int CavernScenery::roll(int below) {
  seed_ = seed_ * 1664525u + 1013904223u;
  return int((seed_ >> 12) % uint32_t(below));
}

// Air driven under by falling water: down fast, slowing, and up again.
void CavernScenery::bubbles(int count, int x, int width, int step, int y) {
  for (int i = 0; i < count; ++i) {
    Speck s;
    s.z = 0x6C;
    s.life = 32;
    s.x = x + roll(width) * step + i;
    s.y = y - 4 + roll(8);
    s.vy = 4;
    s.ay = -(0x4000 - (roll(256) << 4)) / k16;
    s.ax = -((roll(32) << 8) - 0xF80) / k16;
    specks.push_back(s);
  }
}

void CavernScenery::spray(int x, int y) { puffs.push_back({x + roll(4), y, y}); }

void CavernScenery::update() {
  if (pieces.empty()) return;
  ++ticks;
  flutter = roll(32) - 16;
  for (const Piece& p : pieces) {
    switch (p.kind) {
      case PoolBubbles: bubbles(4, kPoolX, 11, 4, kPoolY); break;
      case PourBubbles: bubbles(2, p.x, 16, 2, kPourY); break;
      case PoolSpray: spray(kPoolX - 13 + kPoolSpots[size_t(ticks) % kPoolSpots.size()] * 4, kPoolY); break;
      case PourSpray: spray(p.x - 25 + kPourSpots[size_t(ticks) % kPourSpots.size()] * 4, kPourY); break;
      case Lip:  // drops thrown out where the river goes over the edge
        for (int i = 0; i < (p.params ? 1 : 4); ++i) {
          Speck s;
          s.z = 0x6C;
          s.fade = 8;
          s.ay = 0.25;
          if (p.params) {  // the leak beside the water box
            s.size = 1;
            s.life = 8;
            s.x = 0x70E + roll(4);
            s.y = 0xD6 + roll(4);
            s.vx = 1.25;
            s.vy = roll(32) / 32.0;
          } else {
            const int down = roll(32);
            s.life = 16;
            s.x = 0x100 - roll(40) - down;
            s.y = 0xB0 + down;
            s.vx = -2;
          }
          specks.push_back(s);
        }
        break;
      case Foam: {
        const FoamRow& f = kFoam[size_t(p.params) % kFoam.size()];
        if (!f.width || !f.height) break;
        Speck s;
        s.z = 0x9B;
        s.fade = 8;
        s.life = 16;
        s.x = f.x + roll(f.width);
        s.y = f.y + roll(f.height);
        s.vx = f.speed;
        specks.push_back(s);
        break;
      }
      default: break;
    }
  }
  for (Speck& s : specks) {
    s.x += s.vx;
    s.y += s.vy;
    s.vx += s.ax;
    s.vy += s.ay;
    s.shade -= s.fade;
    --s.life;
  }
  std::erase_if(specks, [](const Speck& s) { return s.life <= 0 || s.shade < 8; });
  const int hang = has(PourSpray) ? 4 : 8;  // it rises a pixel less one frame in so many
  for (Puff& p : puffs) {
    p.top -= roll(hang) ? 2 : 1;
    p.lit_top -= 16;
    p.lit_foot -= 8;
  }
  std::erase_if(puffs, [](const Puff& p) { return p.lit_top < 0x11; });
}

bool CavernScenery::roar(int player_x, int cam_y, int& volume, int& pan) const {
  for (const Piece& p : pieces) {
    if (p.kind == GreatFall) {  // beside it: louder further down, from the side it is on
      volume = std::min(127, cam_y / 24 + 77);
      const int d = player_x - 0xD8;
      pan = std::abs(d) <= 32 ? 0 : d > 0 ? std::max(-8, -(d - 32) / 24) : std::min(8, (-d - 32) / 16);
      return true;
    }
    if (p.kind == Roar) {
      const RoarRow& r = kRoar[size_t(p.params) % kRoar.size()];
      volume = std::clamp((player_x - r.from) * r.slope / 4096 + r.base, 0, 127);
      pan = r.pan;
      return true;
    }
  }
  return false;
}

}  // namespace rq
