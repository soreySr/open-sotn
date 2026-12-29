#pragma once
// The mist form's cloud, re-implemented from the decomp (src/dra/7E4BC.c
// EntityMist), drawn from your disc's cloud texture (import_hud.cpp).
//
// - On changing to mist, a ring of 16 points is laid on the outline of the
//   current frame's box (its corners and the middles of its sides, in the
//   order of the disc's tables), around the box's middle.
// - The cloud's middle chases a spot fixed to the player: half a pixel a
//   frame while more than 10 px away, faster further off (x2 past 35, x4
//   past 60). Each ring point heads 2 px a frame for its place on an oval
//   around the middle, shaped by the direction of travel (the disc's 32-step
//   table) and stretched by how far the middle lags behind; points on the
//   trailing side also drift with half the player's speed. The points sway
//   (2 px for the first 16 frames, then 6) and their reach grows to 40.
// - It is drawn as 64 pieces of the cloud texture (four rings of sixteen
//   sectors, 8 px of texture each), added to the screen, brightest near the
//   middle with four slowly wavering levels, fading in at 8 a frame.
// - Turning back: the points are pulled toward their places on the frame's
//   outline again while the cloud fades out at 16 a frame; 25 frames later
//   the effect is over and the player may finish changing back.
//
// - His own picture, as it was when the change began, is stretched over the
//   ring in the cloud's colours: sixteen pieces from the rim (dark) to the
//   middle, as bright as the cloud is faint, so that he dissolves into it
//   and gathers out of it.
#include <array>
#include <cstdint>

#include "requiem/fixed.h"
#include "requiem/framebuffer.h"
#include "requiem/sprites.h"

namespace rq {

struct Player;
struct HudLayout;

struct MistCloud {
  enum Step { OFF = 0, GATHER = 1, STEADY = 2, DISPERSE = 4, DONE = 5 };
  struct Point {
    fx x = 0, y = 0;                 // room position, 16.16
    int angle1 = 0, angle2 = 0;      // the point's direction from the middle; its sway
    int size = 0;                    // reach
    int u = 0, v = 0;                // its place on his picture
    int home_x = 0, home_y = 0;      // turning back: its place relative to the player
  };
  int step = OFF, timer = 0;
  std::array<Point, 16> ring{};
  fx mid_x = 0, mid_y = 0;           // the cloud's middle (room, 16.16)
  int cur_x = 0, cur_y = 0;          // the spot it chases, relative to the player
  int target_x = 0, target_y = 0;    // turning back: where that spot settles
  int intensity = 0;                 // 0-255
  std::array<int, 4> level{}, phase{};
  // The cloud's colours (the original's palette 0x10F): copied from the
  // start palette, then blended toward a target one shade of each channel at
  // a time, every other frame, 32 times (its palette operations 0x1B, 0x1C
  // and, 12 frames into turning back, 0x1D).
  std::array<uint16_t, 16> palette{}, palette_target{};
  int palette_steps = 0, palette_wait = 0;
  int frame = 0, mid_u = 0, mid_v = 0;  // his picture: which, and its middle
  bool as_bat = false;
  uint32_t rng = 0x27182818u;

  bool active() const { return step != OFF; }
  // `gas`: in the Gas Cloud's colours. `was`: his picture before the change
  // (his animation then has none of its own); -1: the one he has.
  void start(const Player& p, const HudLayout& tables, bool gas = false, int was = -1);
  void disperse(const Player& p, const HudLayout& tables);
  void update(const Player& p, uint32_t game_timer, const HudLayout& tables);
  // He was moved this far at once, into another room: the cloud goes along.
  void shift(fx dx, fx dy);
};

void draw_mist_cloud(Framebuffer& fb, const SpriteBank& bank, const MistCloud& m, const Player& p, int cam_x,
                     int cam_y);

}  // namespace rq
