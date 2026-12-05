#pragma once
// The lightning's bolt and cloud, which the background lightning sets off at
// the start of every flash (sotn-decomp: e_background_lightning.h,
// e_sky_entities.h; our own implementation of their rules). Pictures from
// the stage's own set 1 on your disc.
//
// At each flash one of four spots on the screen is picked at random:
// (0x88, 0x6C), (0xC8, 0x30), (0x30, 0x44), (0x88, 0x6C) again.
// - Bolt: at that spot, randomly mirrored, flickering through frames 23, 24,
//   25, 26 for 4, 3, 2, 2 frames, then gone. Priority 0x2A.
// - Cloud: one of three shapes (frames 34-36) at its own spot,
//   (0x88, 0x6C), (0xC8, 0x30) or (0x30, 0x44), for 5 frames. The fourth
//   pick uses the first cloud. Priority 0x29, just behind the bolt.
// Both stay put in the room as the camera moves.
// Not done: the thunder sound.
#include <cstdint>
#include <vector>
#include "requiem/framebuffer.h"

namespace rq {

struct StageSprites;

struct SkyFlash {
  enum class Kind : uint8_t { Bolt, Cloud };
  Kind kind = Kind::Bolt;
  int x = 0, y = 0;  // room px
  bool facing_left = false;
  int pose = 0, timer = 0, frame = 0;
  int life = 0;      // cloud: frames left
  bool done = false;
};

class LightningSprites {
 public:
  void clear() { flashes_.clear(); }
  // A flash began: `pick` 0-3 chooses the spot, `mirror` the bolt's facing.
  void strike(int pick, bool mirror, int cam_x, int cam_y);
  void update();
  const std::vector<SkyFlash>& flashes() const { return flashes_; }

 private:
  std::vector<SkyFlash> flashes_;
};

// Draw the bolt (z 0x2A) or cloud (z 0x29) pieces at that priority.
void draw_sky_flashes(Framebuffer& fb, const std::vector<SkyFlash>& flashes, const StageSprites& sprites, int cam_x,
                      int cam_y, int z);

}  // namespace rq
