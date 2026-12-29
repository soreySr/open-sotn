#pragma once
// What is seen where a boss's Life Max Up is about to appear, following the
// original's EntityLifeUpSpawn (sotn-decomp: src/st/e_life_up.h); every boss
// that leaves one goes through it. Our own implementation of its rules.
//
// - Eight rings of 24 small lights each set out from 128 px round the place:
//   the first two at once, another every other frame. A ring closes in fast
//   (5 px a frame, 7/32 less each frame) to 68 px in 22 frames, then by 3/16
//   px a frame, and goes out under 8 px, on its 345th frame.
// - A ring's lights stand in three hoops, tilted 118 degrees from one to the
//   next, 45 degrees apart, and turn about all three axes as they come. They
//   are seen in depth (the eye 512 px off, both for where a light is and for
//   its size, and once more for its place), and shrink from 16 px to nothing
//   in 256 frames, then grow again a little, upside down.
// - For each ring gone a glow at the centre grows by 4 px a frame either way;
//   with the last it is 248 px, then falls by 32 a frame, and the Life Max Up
//   drops from 4 px above the place, 367 frames after the start.
// - The sound (BOSS_DEFEATED) is heard as it begins.
//
// All that is counted in the original's frames, 367 of them: 6.1 seconds.
// The owner finds it too slow (Dec 29 2026), so ours hurries through the long
// middle, where the rings only drift: it gathers speed once the last has
// closed in, to five frames in one, and goes at the original's pace again as
// they go out and the glow swells. It lasts 2 seconds (pace(), LASTS).
//
// Pictures: the lights and the glow are pieces of texture page 0x1A, which
// the importer keeps whole (sprites/fxpages); plain shapes without it.
#include <algorithm>

#include "requiem/enemy.h"
#include "requiem/fx_draw.h"

namespace rq {

namespace boss_prize {
constexpr int RINGS = 8, HOOPS = 3, LIGHTS = 8;  // lights: to a hoop
constexpr int RING_LASTS = 344;                  // frames a ring is seen
constexpr int LENGTH = 367;                      // the original's frame on which the prize is there
// The frame a ring is first seen on (the first is 1).
constexpr int ring_starts(int ring) { return ring < 2 ? 1 : 2 * ring - 1; }
// The frame of the original's to show after `frame`: how many further on.
constexpr int pace(int frame) {
  constexpr int kClosedIn = ring_starts(RINGS - 1) + 22, kGoingOut = 1 + RING_LASTS;
  constexpr int kFastest = 5, kGathers = 4;  // one more for every so many frames
  if (frame < kClosedIn || frame >= kGoingOut) return 1;
  const int fast = 1 + (frame - kClosedIn) / kGathers;
  return std::min({fast, kFastest, kGoingOut - frame});
}
constexpr int LASTS = [] {  // frames of ours
  int n = 0;
  for (int frame = 0; frame < LENGTH; frame += pace(frame)) ++n;
  return n;
}();
constexpr int RISE = 4;                          // px above the place it drops from
constexpr int DEPTH = 0xC0;                      // draw priority: in front of him
fx ring_radius(int age);  // age: frames since it was first seen
int glow_size(int frame);  // half its width, px (0: none)
// The rings as they look on a frame, about (x, y), room px (the glow is drawn
// apart: render_boss_prize.cpp).
void show(FxList& out, int x, int y, int frame, bool pictures);
}  // namespace boss_prize

// The effect at (x, y), room px, that becomes a drop of `item` in the end.
Enemy make_boss_prize(int x, int y, int item = prize::LIFE_VESSEL);
void update_boss_prize(Enemy& e, EnemyContext& c);

}  // namespace rq
