// Alucard in the water; see water_effects.h.
#include "requiem/water_effects.h"

#include <algorithm>
#include <cmath>

#include "requiem/game_tables.h"
#include "requiem/sfx_ids.h"

namespace rq {
namespace {
const GameTable<int> kSlopes("water.slopes", 8);
const GameTable<std::array<fx, 2>> kSplashRise("water.splash_rise", 4);  // speed, and what slows it
const GameTable<std::array<int, 2>> kPuffSpeed("water.puff_speeds", 8);  // along the slope and across it
const GameTable<int> kPuffAngle("water.puff_angles", 8);

constexpr int kWall = 7;       // an edge the water stands against
constexpr int kEdgeReach = 14; // half a splash: nearer than this it meets the edge
constexpr int kRippleGap = 8;

bool pours(int kind) { return kind > 0 && kind < kWall; }

int surface_rise(int slope, int across) {
  const int d = kSlopes[size_t(slope & 7)];
  return d ? across / d : 0;
}
}  // namespace

WaterReading WaterEffects::read(const std::vector<WaterArea>& areas, int first, int count, int x, int y) {
  WaterReading r;
  for (int i = first; i < first + count && i < int(areas.size()); ++i) {
    const WaterArea& a = areas[size_t(i)];
    const int across = x - a[0], surface = a[3] - surface_rise(a[2], across);
    if (across < 0 || across >= a[1] || y < surface || y >= a[4]) continue;
    r.in = true;
    r.depth = y - surface;
    r.to_left = across;
    r.to_right = a[1] - across;
    r.area = a;
    break;
  }
  return r;
}

void WaterEffects::clear() {
  sheets.clear();
  puffs.clear();
  drops.clear();
  sounds.clear();
  seen_ = false;
  wait_ = 0;
  last_ = WaterReading{};
}

void WaterEffects::shift(int down) {
  for (Sheet& s : sheets) s.base += fx_from_int(down);
}

int WaterEffects::roll(int mask) {
  seed_ ^= seed_ << 13;
  seed_ ^= seed_ >> 17;
  seed_ ^= seed_ << 5;
  return int(seed_ >> 8) & mask;
}

fx WaterEffects::pull(const WaterReading& now, const Wader& w) {
  const int current = now.area[7];
  if (!now.in || w.mist || (w.vy >> 16 && !w.bat) || std::abs(current) <= 0x1000) return 0;
  const int push = now.depth < w.full ? current * now.depth / 0x50 : w.bat ? current * 3 / 4 : current / 2;
  return (push < 0 ? w.wall_left : w.wall_right) ? 0 : push * 16;
}

fx WaterEffects::update(const WaterReading& now, const Wader& w) {
  sounds.clear();
  step_pieces();
  fx push = 0;
  // Rising or falling by a pixel or more a frame (as the original rounds:
  // any rise counts), he breaks the surface; otherwise he wades.
  const int fall = w.vy >> 16;
  if (seen_ && fall != 0 && !w.mist && !w.bat) {
    if (fall < 0 && !now.in && last_.in && last_.depth < 17)
      break_surface(last_, last_x_, last_y_ - last_.depth, w.vy > FX(-4));
    if (fall > 0 && now.in && now.depth < 9 && !last_.in) break_surface(now, w.x, w.y - now.depth, false);
  } else if (seen_ && now.in && !w.mist) {
    const int current = now.area[7];
    const bool moved = w.x != last_x_;
    if (!wait_ && (moved || current) && now.depth <= w.full && now.to_left >= 6 && now.to_right >= 6) {
      ripple(now, w, moved && w.vx ? std::min(4, (w.full - now.depth) >> 3) : 0);
      wait_ = kRippleGap;
    }
    push = pull(now, w);
  }
  if (wait_) --wait_;
  seen_ = true;
  last_ = now;
  last_x_ = w.x;
  last_y_ = w.y;
  return push;
}

void WaterEffects::break_surface(const WaterReading& at, int x, int surface, bool slower) {
  sounds.push_back({sfx::WATER_SPLASH_JUMP, x});
  const bool near_left = at.to_left < kEdgeReach, near_right = !near_left && at.to_right < kEdgeReach;
  const int edge = near_left ? at.area[5] : near_right ? at.area[6] : 0;
  const int slope = pours(at.area[2]) ? at.area[2] : pours(edge) ? edge : 0;
  if (slope) {  // thrown along the slope, and with the current
    if (!kPuffSpeed.loaded()) return;
    const double turn = kPuffAngle[size_t(slope)] * 3.14159265358979 / 2048;
    const int c = int(std::lround(std::cos(turn) * 4096)), s = int(std::lround(std::sin(turn) * 4096));
    for (size_t i = 0; i < kPuffSpeed.size(); ++i) {
      Puff p;
      p.x = fx_from_int(x);
      p.y = fx_from_int(surface);
      p.vx = c * kPuffSpeed[i][0] + s * kPuffSpeed[i][1] + (at.area[7] & ~0xFF) * 4;
      p.vy = c * kPuffSpeed[i][1] - s * kPuffSpeed[i][0];
      puffs.push_back(p);
    }
    return;
  }
  Sheet sheet;
  sheet.left = x - kEdgeReach;
  sheet.right = x + kEdgeReach;
  if (edge == kWall && near_left) {
    sheet.cut_left = kEdgeReach - at.to_left;
    sheet.left += sheet.cut_left;
  } else if (edge == kWall) {
    sheet.right = x + at.to_right;
  }
  throw_up(sheet, x, surface, slower ? 1 : 0);
}

// A sheet of water, already as wide as it is to be, and its drops.
void WaterEffects::throw_up(Sheet sheet, int x, int surface, int strength) {
  if (!kSplashRise.loaded()) return;
  sheet.x = fx_from_int(x);
  sheet.base = fx_from_int(surface);
  sheet.vy = kSplashRise[size_t(strength & 3)][0];
  sheet.slow = kSplashRise[size_t(strength & 3)][1];
  for (int i = 0; i < 32; ++i) {
    Drop d;
    d.vy = sheet.vy + roll(0x7FFF) * 8;
    d.y = fx_from_int(surface + roll(15));
    d.x = fx_from_int(x + roll(31) - 16);
    d.life = 32 + roll(15);
    drops.push_back(d);
  }
  sheets.push_back(sheet);
}

void WaterEffects::mark(const WaterMark& m) {
  Sheet s;
  if (m.wave) {  // a ripple, standing where the bow was
    s.ripple = true;
    s.x = fx_from_int(m.x);
    s.base = fx_from_int(m.surface);
    s.rise = fx_from_int(12 + roll(1));
    sheets.push_back(s);
    return;
  }
  s.left = m.x - kEdgeReach;
  s.right = m.x + kEdgeReach;
  throw_up(s, m.x, m.surface, m.strength);
}

void WaterEffects::ripple(const WaterReading& at, const Wader& w, int size) {
  sounds.push_back({sfx::WATER_SPLASH_MOVE, w.x});
  Sheet r;
  r.ripple = true;
  r.x = fx_from_int(w.x);
  r.base = fx_from_int(w.y - at.depth);
  r.rise = fx_from_int(12 + 2 * size + roll(1));
  r.vx = at.area[7] * 16;
  if (const int slope = kSlopes[size_t(at.area[2] & 7)]) {
    r.lean = 9 / slope;
    r.vy = std::abs(r.vx / slope);
  }
  r.area_left = at.area[0] + 6;
  r.area_right = at.area[0] + at.area[1] - 6;
  sheets.push_back(r);
}

// The pieces already out, a frame on.
void WaterEffects::step_pieces() {
  for (Sheet& s : sheets) {
    if (s.ripple) {
      if (s.age) s.rise -= FX(0.25);
      s.x += s.vx;
      s.base += s.vy;
      s.top -= 8;
      s.foot = std::max(0, s.foot - 4);
      const int x = fx_floor(s.x);
      if ((s.vx < 0 && x < s.area_left) || (s.vx > 0 && x >= s.area_right) || s.top < 9) s.top = 0;
      s.left = x - 9;
      s.right = x + 9;
    } else {
      // Up, slowing, then back down at 2.5 px a frame; its foot dims first,
      // and once that is dark its top.
      if (s.age) {
        s.rise -= s.vy;
        if (s.vy <= FX(2.5)) s.vy += s.slow;
      }
      if (s.glow >= 4) s.glow -= 4;
      if (s.foot >= 8) s.foot -= 4;
      if (s.foot <= 8) s.top = std::max(0, s.top - 8);
      if (s.top < 9) s.top = 0;
    }
    ++s.age;
  }
  std::erase_if(sheets, [](const Sheet& s) { return s.top <= 0; });
  for (Puff& p : puffs) {
    if (p.age++) {
      p.x += p.vx;
      p.y += p.vy;
      p.vy += FX(22.0 / 128);
    }
  }
  std::erase_if(puffs, [](const Puff& p) { return p.age > 42; });
  for (Drop& d : drops) {
    if (!d.age++) continue;
    --d.life;
    d.y += d.vy;
    if (d.vy > FX(0.5)) d.light = std::max(0, d.light - 4);
    else d.vy += FX(28.0 / 128);
  }
  std::erase_if(drops, [](const Drop& d) { return d.life <= 0; });
}

}  // namespace rq
