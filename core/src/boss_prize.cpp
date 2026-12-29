// The lights before a boss's Life Max Up; see boss_prize.h.
#include "requiem/boss_prize.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "requiem/sfx_ids.h"
#include "requiem/trig.h"

namespace rq {

namespace boss_prize {

fx ring_radius(int age) {
  // Moved once before it is first seen. Closing in: the speeds of `fast`
  // frames, each 7/32 slower than the one before.
  constexpr fx kFrom = FX(128), kFastest = FX(5), kEases = FX(7.0 / 32), kDrift = FX(3.0 / 16);
  constexpr int kEasing = 22;
  const int moves = age + 1, fast = std::min(moves, kEasing);
  return kFrom - fast * kFastest + kEases * (fast * (fast - 1) / 2) - (moves - fast) * kDrift;
}

int glow_size(int frame) {
  constexpr int kLastGone = ring_starts(RINGS - 1) + RING_LASTS;
  constexpr int kGrows = 4, kFalls = 32;
  int size = 0;
  for (int ring = 0; ring < RINGS; ++ring)
    size += kGrows * std::max(0, std::min(frame, kLastGone) - (ring_starts(ring) + RING_LASTS) + 1);
  if (frame <= kLastGone) return size;
  return frame < LENGTH ? std::max(size - (frame - kLastGone) * kFalls, 8) : 0;
}

void show(FxList& out, int x, int y, int frame, bool pictures) {
  constexpr double kEye = 512, kHalf = 8;
  constexpr int kHoopTilt = 0x540;  // 118.125 degrees
  const FxList::Page light{"fxpages", 1, 0, 80, 16, 16, 0x194};
  // (Plain shapes: reddish squares.)
  const FxColour tint = pictures ? FxColour{} : FxColour{255, 90, 60};
  auto square = [&](double cx, double cy, double half) {
    const int l = int(std::lround(cx - half)), r = int(std::lround(cx + half));
    const int t = int(std::lround(cy - half)), b = int(std::lround(cy + half));
    if (l != r && t != b) out.quad(light, {l, r, l, r}, {t, t, b, b}, tint, blend_mode::QUARTER);
  };
  auto turn = [](int angle) { return std::pair{icos(angle) / 4096.0, isin(angle) / 4096.0}; };
  for (int ring = 0; ring < RINGS; ++ring) {
    const int age = frame - ring_starts(ring);
    if (age < 0 || age >= RING_LASTS) continue;
    const double radius = fx_floor(ring_radius(age)), size = kHalf * (256 - age) / 256;
    const auto [cos_x, sin_x] = turn(age * 0x10);
    for (int hoop = 0; hoop < HOOPS; ++hoop) {
      const auto [cos_y, sin_y] = turn(hoop * kHoopTilt + age * 0x20);
      for (int k = 0; k < LIGHTS; ++k) {
        // From the hoop's own place, turned about z, then y, then x.
        const auto [cos_z, sin_z] = turn(k * 0x1000 / LIGHTS + age * 8);
        const double across = radius * cos_z * cos_y, away = radius * cos_z * sin_y, up = radius * sin_z;
        const double down = up * cos_x + away * sin_x, depth = kEye + up * sin_x - away * cos_x;
        const double near = kEye / depth;
        square(x + across * near * near, y + down * near * near, size * near);
      }
    }
  }
}

}  // namespace boss_prize

Enemy make_boss_prize(int x, int y, int item) {
  Enemy e;
  e.kind = EnemyKind::BossPrize;
  e.item = item;
  e.x = fx_from_int(x);
  e.y = fx_from_int(y);
  e.z = boss_prize::DEPTH;
  e.hitbox_state = 0;
  e.half_w = e.half_h = 0;
  e.flags = eflag::KEEP_ALIVE;
  return e;
}

// timer: the original's frame it shows.
void update_boss_prize(Enemy& e, EnemyContext& c) {
  if (e.step == 0) {
    c.sfx(sfx::BOSS_DEFEATED);
    e.step = 1;
  } else if ((e.timer += boss_prize::pace(e.timer)) == boss_prize::LENGTH) {
    e = make_drop(e.item, fx_floor(e.x), fx_floor(e.y) - boss_prize::RISE, true, false);
  }
}

}  // namespace rq
