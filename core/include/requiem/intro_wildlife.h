#pragma once
// The owl that bursts out of the trees during the opening run, and the
// leaves it shakes loose (room object "flying_owl_leaves"), following the
// original (sotn-decomp: no3/e_outdoor_ents.c, EntityFlyingOwlAndLeaves and
// EntityFallingLeaf). Our own implementation of their rules; the pictures
// are the stage's own (set 1: owl frames 56-59, leaves 63-64) from your disc.
//
// Like the background blocks they live on the screen, not in the room, and
// slide by 0x1C0/0x100 of the camera's movement (nearer than the path).
//
// Owl, parameter 0 (the far one: dark, 0x20 of full colour, priority 0xBF)
// and 1 (the near one: one and a half times the size, 0x60 colour, starting
// 16 px above the screen, priority 0xC1):
//   - waits until it is left of screen x 224, then until left of 192;
//   - then takes off: the far one at (10, 1.625) px a frame, slowing its fall
//     by 1/32 a frame down to rising 2 px a frame, and shakes off eight
//     leaves; the near one at (8, 3), rising faster by 0xA00/0x10000 a frame;
//   - flaps (frames 56-59: 5, 5, 5, 3 frames each; the near one 6, 6, 6, 4);
//   - the far one, once the camera passes x 0xD80, brightens by 2 a frame up
//     to 0x78;
//   - goes once it is right of screen x 288 or above y -16.
// Leaf n: starts at its own speed (from the original's table), slows its
// sideways speed by 1/16 a frame to nothing and settles to falling 1 px a
// frame; priority 0xC1.
// ASSUMED: leaves are removed once 128 px off screen (as blocks are).
// Sounds: the branch snapping every 8 frames while the owl waits to fly,
// a wing flap each time its flapping comes round (not yet by position).
#include <cstdint>
#include <vector>
#include "requiem/fixed.h"
#include "requiem/framebuffer.h"

namespace rq {

struct StageSprites;

struct Critter {
  enum class Kind : uint8_t { Owl, Leaf };
  Kind kind = Kind::Owl;
  int object = -1;      // the room object (owls)
  int params = 0;
  fx x = 0, y = 0;      // screen position, 16.16
  fx vx = 0, vy = 0;
  int step = 1, timer = 0;
  int pose = 0, pose_timer = 0, frame = 56;
  int opacity = 0x80;   // colour, 0x80 = as is
  int scale = 0x100;    // 0x100 = actual size
  int z = 0xC1;         // draw priority
};

class IntroWildlife {
 public:
  void clear() { critters_.clear(); }
  // A "flying_owl_leaves" room object came alive at room (x, y).
  void spawn_owl(int object, int params, int room_x, int room_y, int cam_x, int cam_y);
  void remove_object(int object);
  // One frame (the original's order: after the player). `cam_x`: the camera now.
  // extra: the picture's width beyond the original's 256 (Game::view_extra);
  // the off-screen limits grow by it so nothing vanishes in sight.
  void update(int cam_x, int extra = 0);
  // After the camera moved by (dx, dy) = (old - new): the parallax shift.
  void scroll(int dx, int dy);
  const std::vector<Critter>& critters() const { return critters_; }
  // Effects started since the last call.
  std::vector<int> take_sounds() { std::vector<int> s; s.swap(sounds_); return s; }

 private:
  std::vector<Critter> critters_;
  std::vector<int> sounds_;
};

// Draw the critters whose priority is exactly z.
// off_x: where the original's screen sits in the picture (render.h).
void draw_critters(Framebuffer& fb, const std::vector<Critter>& critters, const StageSprites& sprites, int z, int off_x = 0);

}  // namespace rq
