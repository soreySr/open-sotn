#pragma once
// The Library Card: a pillar of light takes Alucard to the Long Library, the
// room beside the Librarian's.
//
// Behaviour as the original's EntityTeleport and its player step
// (sotn-decomp: src/dra/7E4BC.c, 71830.c; US), written as our own: he raises
// it (his animation 244), and as its ninth picture ends the pillar shoots up
// from him by 32 px a frame, then widens a pixel a frame to 16 each side; for
// 128 frames sparks rise in it and it brightens, he is gone, it narrows
// again, and the whole picture whitens by 4 a frame. White for 32 frames, he
// is there, facing left; it clears, the pillar closes and lets him go.
#include <array>
#include <cstdint>
#include <functional>

#include "requiem/fx_draw.h"

namespace rq {

struct LibraryCard {
  static constexpr const char* kRoom = "lib_05";
  static constexpr int kArriveX = 16, kArriveY = 132;
  enum class Phase : uint8_t { Off, Raising, Rising, Widening, Glowing, Narrowing, Whitening, White, There, Clearing, Closing };
  struct Spark { int x = 0, y = 0, wait = 0, age = 0; };
  // What the game has to do about it this frame.
  struct Events {
    bool up = false, bang = false, down = false, over = false;  // sounds; the end
    bool go = false;                                            // off to the library
  };

  Phase phase = Phase::Off;
  bool up = false;  // not the card's: from the Castle Keep up to the inverted castle (Game::check_way_up)
  int width = 0, height = 0, light = 0, veil = 0, wait = 0;
  std::array<Spark, 32> sparks{};
  FxList fx;

  bool active() const { return phase != Phase::Off; }
  bool hides_him() const { return phase >= Phase::Narrowing && phase <= Phase::White; }
  void start();
  void arrive();
  // `raised`: the moment of his animation has come; he stands at x, y (room px).
  Events update(int x, int y, int cam_y, bool raised, const std::function<int()>& random);
  uint32_t hash() const;

 private:
  void draw(int x, int y, int cam_y);
};

}  // namespace rq
