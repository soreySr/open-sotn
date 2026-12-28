// The Catacombs' scenery; see catacombs_scenery.h.
#include "requiem/catacombs_scenery.h"

#include <algorithm>

#include "requiem/collision.h"
#include "requiem/game_tables.h"
#include "requiem/trig.h"

namespace rq {
namespace {
const GameTable<uint8_t> kWays("cat.lava_ways", 13);    // which way each crest starts,
const GameTable<int16_t> kSways("cat.lava_sways", 12);  // and from where
const GameTable<int16_t> kEchoSway("cat.echo_sway", 17);
const GameTable<uint16_t> kSpikesDark("cat.spikes_dark", 16), kSpikesLit("cat.spikes_lit", 16);
constexpr int kSpikePalette = 0x91;

constexpr int kSwayEnd = 0x10, kSwayEvery = 3;
constexpr int kSwellEvery = 0x102, kSwellRun = 9;  // frames between swells, crests one runs along
constexpr fx kSwellSpeed = FX(0.5), kSwellPull = FX(1.0 / 64);
constexpr int kEmbers = 19, kEmberEvery = 7;
constexpr int kDark = 0x68, kDim = 0x38;           // the dark, and at its thinnest under an echo
constexpr int kEchoLight = 0x300, kEchoLightBehind = 0x500, kEchoOut = 40, kEchoBack = 20;
}  // namespace

int CatacombsScenery::roll(int mask) {
  seed_ = seed_ * 1664525u + 1013904223u;
  return int(seed_ >> 12) & mask;
}

void CatacombsScenery::colour(PaletteTable& palettes) const {
  const auto& now = lit ? kSpikesLit : kSpikesDark;
  if (!spikes || !now.loaded()) return;
  std::copy(now.data(), now.data() + 16, palettes.palettes[kSpikePalette].begin());
}

int CatacombsScenery::tile_state() const {
  if (spikes) return lit ? 5 : 4;
  if (pool) return ticks & 3;
  if (lake) return ticks >> 1 & 1;
  return -1;
}

void CatacombsScenery::enter(const Room& room, bool lights_on) {
  const uint32_t seed = seed_;
  *this = CatacombsScenery{};
  seed_ = seed;
  if (room.stage != "cat") return;
  for (const Room::Object& o : room.objects) {
    if (o.name == "lava") {
      (o.params ? pool : lake) = true;
      surface = o.y;
    }
    if (o.name == "cavern_background_lossoth" || o.name == "cavern_background_discus_lord") cavern = true;
    if (o.name == "spikes") spikes = true;
  }
  if (lake || pool)
    for (auto& row : crests) {
      row.resize(size_t(room.pixel_width() / kCrest + 32));
      for (size_t k = 0; k < row.size(); ++k) {
        if (kSways.loaded()) row[k].sway = kSways[k % kSways.size()];
        if (kWays.loaded()) row[k].growing = kWays[k % kWays.size()];
      }
    }
  lit = lights_on;
  glow = lit ? 0x80 : 0;
}

void CatacombsScenery::cry(bool left) {
  if (!in_the_dark()) return;
  for (const bool behind : {false, true}) {
    Echo e;
    e.left = left;
    e.behind = behind;
    echoes.push_back(e);
  }
}

void CatacombsScenery::update(const Room& room, const Eyes& eyes, bool lights_on) {
  if (!here()) return;
  ++ticks;
  // The lava. A swell starts at the picture's left edge.
  if (lake || pool)
    for (auto& row : crests) {
      if (row.empty()) continue;
      const size_t first = size_t(std::clamp(eyes.cam_x / kCrest + kBefore, 0, int(row.size()) - 1));
      const size_t last = std::min(row.size() - 1, first + size_t(std::max(kSwellRun, eyes.view_w / kCrest)));
      auto swell = [](Crest& c) {
        c.swelling = true;
        c.speed = -kSwellSpeed;
      };
      if (ticks % kSwellEvery == 2 && !row[first].swelling) swell(row[first]);
      for (size_t k = 0; k < row.size(); ++k) {
        Crest& c = row[k];
        if (ticks % kSwayEvery == 0) {
          c.sway += c.growing ? 1 : -1;
          if (std::abs(c.sway) > kSwayEnd) c.growing = c.sway < 0;
        }
        if (!c.swelling) continue;
        c.lift += c.speed;
        c.speed += kSwellPull;
        if (c.speed == 0 && k < last) swell(row[k + 1]);
        if (c.speed > kSwellSpeed) {
          c.swelling = false;
          c.lift = 0;
        }
      }
    }
  if (lake) {
    if (ticks % kEmberEvery == 0 && embers.size() < size_t(kEmbers)) {
      Ember e;
      e.x = roll(0x3FF) * std::max(1, eyes.view_w) / 0x400;
      e.y = 0x100;
      e.fades_at = 0xA0 + roll(0x1F);
      e.slowness = 2 + roll(3);
      e.heat = 0xF0;
      embers.push_back(e);
    }
    for (Ember& e : embers) {
      if (ticks % e.slowness) continue;
      if (--e.y < e.fades_at) e.heat -= 8;
    }
    std::erase_if(embers, [](const Ember& e) { return e.heat < 8; });
  }
  if (!spikes) return;
  if (lights_on && !lit) lit = true;
  if (lit) {
    glow = std::min(0x80, glow + 2);
    echoes.clear();
    return;
  }
  bool crying = false;
  for (Echo& e : echoes) {
    ++e.age;
    if (!e.fading) {
      crying = true;
      e.light += kEchoOut;
      if (const int most = e.behind ? kEchoLightBehind : kEchoLight; e.light > most) {
        e.light = most;
        e.fading = true;
      }
    } else {
      crying = crying || e.light >= kEchoBack;
      e.light -= kEchoBack;
    }
    // Its points spread out from the bat's mouth, further each frame.
    e.stride += FX(0.125);
    fx at = fx_from_int(eyes.player_x + (e.left ? -0x10 : 0x10)), step = e.left ? -e.stride : e.stride;
    bool bounced = false;
    for (int k = 0; k < kPoints; ++k) {
      const size_t i = size_t(k);
      at += step;
      if (!bounced && (classify(room, fx_floor(at), eyes.player_y).effects & fx_bits::SOLID)) {
        step = -step;
        e.swell += 0x10;
        bounced = true;
      }
      const int wave = isin((k * 0x400 + e.age * 0x100) & 0xFFF) >> 4;
      e.x[i] = k ? fx_floor(at) : eyes.player_x + (e.left ? -0x10 : 0x10);
      e.y[i] = eyes.player_y + eyes.tilt + (wave * (kEchoSway.loaded() ? kEchoSway[i] : 0) >> 9);
      e.half[i] = (k * 3 + 1) * e.swell >> 8;
      e.turn[i] = (k * 0x80 - e.age * 0x40) & 0xFFF;
    }
  }
  std::erase_if(echoes, [](const Echo& e) { return e.light < 0; });
  dark = std::clamp(dark + (crying ? -12 : 6), kDim, kDark);
}

}  // namespace rq
