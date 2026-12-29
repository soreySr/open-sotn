#pragma once
// The fading blue copies that follow Alucard (and his double) as he moves.
// Drawing only: nothing here is ever read by the rules of the game.
//
// Behaviour as the original's after-image entities (sotn-decomp:
// src/dra/alu_anim.c, 6DF70.c, bo4/dop_anim.c; US), written as our own:
//
// - Every third frame he leaves a copy of himself where he stood; the last
//   six are kept. Each darkens and turns blue frame by frame, and is
//   see-through once it is dark enough.
// - A button pressed or let go, or falling, sets them going afresh. Left at
//   that (standing, or running on with one button held) they wear off in
//   steps over about a second: darker, sooner gone, then no new ones.
// - Three of the six show on any one frame, the odd ones and the even in
//   turn.
// - In a form, struck, casting, poisoned and so on he leaves none
//   (`leaves_after_images`), and for a few frames after.
#include <array>
#include <cstdint>

#include "requiem/player.h"

namespace rq {

struct AfterImages {
  struct Image {
    int x = 0, y = 0;     // world, his centre
    int frame = 0;        // 0: nothing here
    FrameSet set{};
    bool left = false;
    int palette = 0;      // 0: his own
    int light = 0, blue = 0;  // red and green, and blue; 128 = the picture as it is
    bool sheer = false;   // mixed half and half with what is behind it
  };
  std::array<Image, 6> images{};
  int next = 0, wait = 0;    // the image to leave next, and frames until then
  int stage = LAST, stage_left = 0;  // how far they have worn off
  int off = 0;               // frames until he may leave any again
  uint32_t clock = 0;
  int last_x = 0, last_y = 0;  // where he stood after the frame before

  static constexpr int LAST = 10;

  // None for at least `frames` more, those out gone at once.
  void stop(int frames);
  void clear() { *this = AfterImages{}; }
  // He was moved this far at once (px), into the next room: they go along,
  // each as far behind him as it was.
  void shift(int dx, int dy);
  // One frame, after his own. `buttons`: one was pressed or let go;
  // `allowed`: leaves_after_images; `forced`: they never wear off.
  void update(const Player& p, bool buttons, bool allowed, bool forced = false);
  bool shows(int i) const { return images[size_t(i)].frame > 0 && ((uint32_t(i) ^ clock) & 1); }
};

// Whether he leaves any as he is now (his state alone; not poison, a curse,
// deep water or held time, which the game adds).
bool leaves_after_images(const Player& p);

}  // namespace rq
