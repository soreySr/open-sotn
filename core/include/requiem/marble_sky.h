#pragma once
// Marble Gallery's view outside in room 8 (room objects "sky_strip", type
// 23, and "bg_drifter", type 24). Our own implementation of what the
// original's entities in st/no0/4C750.c do; the pictures are the stage's
// own, from your disc: set 1 frames 3 (a pillar) and 5, and a 32 x 48
// picture cut from the stage's texture page (<stage>_sky_strip, frame 1).
//
// Like the background blocks these live on the SCREEN (16.16), not in the
// room, and keep there until the room is left.
//
// - The strip: its picture drawn nine times across the screen, 30 px apart
//   from x -16 (each 32 px wide, so neighbours overlap by 2), from y 145 to
//   193, at priority 0 (behind the background layer). Its own position is
//   never used. It also places four pillars, 96 px apart from x -16, at
//   y 142, priority 64 (the player's less 0x54). They slide by 0xC0/0x100 of
//   the camera's movement and wrap round: left of x -64 they go 384 px
//   right, right of x 320 384 px left.
// - The drifter: set 1 frame 5 at priority 1, fixed to the screen. Every 16
//   frames of the game's clock it picks one of eight points around (80, 156)
//   at random (the stage's tables, no0.sky_drift_x/y) and turns toward it by
//   at most 8/256 of a turn a frame, moving 1/4 px a frame along its heading.
//
// Wider pictures (Game::view_extra): the strip's picture is repeated on out
// to the picture's edges, and pillars are added, 96 px apart, with the wrap
// widened to match, so the scenery reaches the sides the original never
// showed (scenery extension; the 256 px screen itself is unchanged).
#include <cstdint>
#include <functional>
#include <vector>

#include "requiem/fixed.h"
#include "requiem/framebuffer.h"

namespace rq {

struct StageSprites;
struct SpriteSet;
struct PaletteTable;

class MarbleSky {
 public:
  struct Piece {
    enum class Kind : uint8_t { Pillar, Drifter };
    Kind kind = Kind::Pillar;
    fx x = 0, y = 0;     // screen position, 16.16
    int heading = 0;     // the drifter: where it is going, 256 a turn (0: up)
    int target = 0;      // and where it wants to go
    bool started = false;
    int frame = 0, z = 0;
  };

  void clear() { strip_ = false; pieces_.clear(); }
  // The room objects came alive. `screen_x/y`: their place on the screen.
  // extra: the picture's width beyond the original's 256 (Game::view_extra).
  void spawn_strip(int extra);
  void spawn_drifter(int screen_x, int screen_y);
  // One frame. `clock`: the game's frame counter; `random`: 0..255.
  void update(uint32_t clock, const std::function<int()>& random);
  // After the camera moved by (dx, dy) = (old - new): the parallax shift.
  void scroll(int dx, int dy);

  bool strip() const { return strip_; }
  const std::vector<Piece>& pieces() const { return pieces_; }

 private:
  bool strip_ = false;
  int wrap_left_ = -64, wrap_span_ = 384;
  std::vector<Piece> pieces_;
};

// Draws what has priority in [z0, z1). `strip`: the strip's picture (null
// without the disc: stand-in boxes). off_x: where the original's screen sits
// in the picture.
void draw_marble_sky(Framebuffer& fb, const MarbleSky& sky, const StageSprites* set1, const SpriteSet* strip,
                     const PaletteTable* pals, int z0, int z1, int off_x);

}  // namespace rq
