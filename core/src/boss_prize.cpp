// The lights before a boss's Life Max Up; see boss_prize.h.
#include "requiem/boss_prize.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "requiem/sfx_ids.h"
#include "requiem/trig.h"

namespace rq {

namespace boss_prize {

int glow_size(int frame) {
  constexpr int kGrows = 4, kFalls = 32, kLeast = 8;
  if (frame >= LENGTH) return 0;
  int size = 0;
  for (int ring = 0; ring < RINGS; ++ring)
    size += kGrows * std::max(0, std::min(frame, LAST_GONE) - (ring_starts(ring) + RING_LASTS) + 1);
  if (frame <= LAST_GONE) return size;
  if (frame == LENGTH - 1) return 2 * kLeast;  // a last flicker
  return std::max(size - (frame - LAST_GONE) * kFalls, kLeast);
}

void show(FxList& out, int x, int y, int frame, bool pictures) {
  constexpr int kEye = 512, kHalf = 8;
  constexpr int kHoopTilt = 0x540;  // 118.125 degrees
  const FxList::Page light{"fxpages", 1, 0, 80, 16, 16, 0x194};
  // (Plain shapes: reddish squares.)
  const FxColour tint = pictures ? FxColour{} : FxColour{255, 90, 60};
  // The console works in whole px at each step, always rounding down.
  auto whole = [](double v) { return int(std::floor(v)); };
  auto turn = [](int angle) { return std::pair{icos(angle) / 4096.0, isin(angle) / 4096.0}; };
  for (int ring = 0; ring < RINGS; ++ring) {
    const int age = frame - ring_starts(ring);
    if (age < 0 || age >= RING_LASTS) continue;
    const int radius = fx_floor(ring_radius(age));
    const double size = kHalf * (256 - age) / 256.0;
    const auto [cos_x, sin_x] = turn(age * 0x10);
    for (int hoop = 0; hoop < HOOPS; ++hoop) {
      const auto [cos_y, sin_y] = turn(hoop * kHoopTilt + age * 0x20);
      for (int k = 0; k < LIGHTS; ++k) {
        // From the hoop's own place, turned about z, then y, then x.
        const auto [cos_z, sin_z] = turn(k * 0x1000 / LIGHTS + age * 8);
        const double across = radius * cos_z * cos_y, away = radius * cos_z * sin_y, up = radius * sin_z;
        const double down = up * cos_x + away * sin_x;
        const int depth = kEye + whole(up * sin_x - away * cos_x);
        // Where it is seen; then a square about there, seen in depth again
        // (the depth to the nearest 4 px).
        const int cx = whole(double(whole(across)) * kEye / depth), cy = whole(double(whole(down)) * kEye / depth);
        const double near = double(kEye) / (depth & ~3);
        const auto edge = [&](int centre, double off) { return whole((centre + whole(off)) * near); };
        const int l = x + edge(cx, -size), r = x + edge(cx, size), t = y + edge(cy, -size), b = y + edge(cy, size);
        out.quad(light, {l, r, l, r}, {t, t, b, b}, tint, blend_mode::QUARTER);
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

// timer: the frame it shows.
void update_boss_prize(Enemy& e, EnemyContext& c) {
  if (e.step == 0) {
    c.sfx(sfx::BOSS_DEFEATED);
    e.step = 1;
  } else if (++e.timer == boss_prize::LENGTH) {
    e = make_drop(e.item, fx_floor(e.x), fx_floor(e.y) - boss_prize::RISE, true, false);
  }
}

}  // namespace rq
