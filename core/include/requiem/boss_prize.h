#pragma once
// What is seen where a boss's Life Max Up is about to appear, following the
// original's EntityLifeUpSpawn (sotn-decomp: src/st/e_life_up.h); every boss
// that leaves one goes through it. Our own implementation of its rules.
//
// - Eight rings of 24 small lights each set out from 128 px round the place:
//   the first two at once, another every other frame. A ring closes in fast
//   (5 px a frame, 7/32 less each frame) for 22 frames, then drifts in by 3/16
//   px a frame; but its place loses a whole px more after every frame that left
//   it half a px or more past the last (RingPath). So it falls in little
//   steps, some three frames still and three or four in, about 2/3 px a
//   frame, and is under 8 px, and gone, on its 97th frame.
// - A ring's lights stand in three hoops, tilted 118 degrees from one to the
//   next, 45 degrees apart, and turn about all three axes as they come. They
//   are seen in depth (the eye 512 px off, both for where a light is and for
//   its size, and once more for its place), and shrink from 16 px to 10.
// - For each ring gone a glow at the centre grows by 4 px a frame either way;
//   with the last it is 248 px, then falls by 32 a frame, and the Life Max Up
//   drops from 4 px above the place, 119 frames after the start.
// - The sound (BOSS_DEFEATED) is heard as it begins.
//
// 119 frames are 2 seconds. (Until Dec 30 2026 the extra px was missed: the
// rings took 344 frames, and the long middle was hurried through instead,
// which also turned them up to five times too fast.)
//
// Pictures: the lights and the glow are pieces of texture page 0x1A, which
// the importer keeps whole (sprites/fxpages); plain shapes without it.
#include "requiem/enemy.h"
#include "requiem/fx_draw.h"

namespace rq {

namespace boss_prize {
constexpr int RINGS = 8, HOOPS = 3, LIGHTS = 8;  // lights: to a hoop
// How far a ring's lights are from the centre, frame by frame.
struct RingPath {
  fx radius = FX(128), speed = FX(-5);
  constexpr void move() {
    // The original keeps the part of a px in a signed half word, so half a px
    // or more reads back as that much less than nothing.
    const bool past_half = (radius & 0xFFFF) >= 0x8000;
    radius += speed - (past_half ? FX(1) : 0);
    if (speed < FX(-0.25)) speed += FX(7.0 / 32);
  }
};
constexpr fx ring_radius(int age) {  // age: frames since it was first seen
  RingPath ring;
  for (int k = 0; k <= age; ++k) ring.move();
  return ring.radius;
}
constexpr int RING_LASTS = [] {  // frames a ring is seen
  int age = 0;
  for (; fx_floor(ring_radius(age)) >= 8; ++age) {}
  return age;
}();
// The frame a ring is first seen on (the first is 1).
constexpr int ring_starts(int ring) { return ring < 2 ? 1 : 2 * ring - 1; }
constexpr int LAST_GONE = ring_starts(RINGS - 1) + RING_LASTS;
constexpr int LENGTH = LAST_GONE + 10;           // the frame on which the prize is there
constexpr int RISE = 4;                          // px above the place it drops from
constexpr int DEPTH = 0xC0;                      // draw priority: in front of him
int glow_size(int frame);  // half its width, px (0: none)
// The rings as they look on a frame, about (x, y), room px (the glow is drawn
// apart: render_boss_prize.cpp).
void show(FxList& out, int x, int y, int frame, bool pictures);
}  // namespace boss_prize

// The effect at (x, y), room px, that becomes a drop of `item` in the end.
Enemy make_boss_prize(int x, int y, int item = prize::LIFE_VESSEL);
void update_boss_prize(Enemy& e, EnemyContext& c);

}  // namespace rq
