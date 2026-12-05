#include "requiem/lightning_sprites.h"

#include <algorithm>

#include "requiem/game_tables.h"
#include "requiem/scenery.h"

namespace rq {
namespace {

const GameTable<std::array<int, 2>> kSpots("lightning_sprites.spots", 4);
const GameTable<std::array<int, 2>> kBolt("lightning_sprites.bolt", 4);  // (frames, picture)

}  // namespace

void LightningSprites::strike(int pick, bool mirror, int cam_x, int cam_y) {
  pick &= 3;
  SkyFlash bolt;
  bolt.kind = SkyFlash::Kind::Bolt;
  bolt.x = kSpots[pick][0] + cam_x;
  bolt.y = kSpots[pick][1] + cam_y;
  bolt.facing_left = mirror;
  bolt.frame = kBolt[0][1];
  bolt.timer = kBolt[0][0];
  flashes_.push_back(bolt);
  SkyFlash cloud;
  cloud.kind = SkyFlash::Kind::Cloud;
  const int shape = pick > 2 ? 0 : pick;
  cloud.x = kSpots[shape][0] + cam_x;
  cloud.y = kSpots[shape][1] + cam_y;
  cloud.frame = 0x22 + shape;
  cloud.life = 5;
  flashes_.push_back(cloud);
}

void LightningSprites::update() {
  for (SkyFlash& f : flashes_) {
    if (f.kind == SkyFlash::Kind::Cloud) {
      if (--f.life <= 0) f.done = true;
      continue;
    }
    if (--f.timer > 0) continue;
    if (++f.pose >= 4) { f.done = true; continue; }
    f.frame = kBolt[f.pose][1];
    f.timer = kBolt[f.pose][0];
  }
  std::erase_if(flashes_, [](const SkyFlash& f) { return f.done; });
}

void draw_sky_flashes(Framebuffer& fb, const std::vector<SkyFlash>& flashes, const StageSprites& sprites, int cam_x,
                      int cam_y, int z) {
  const ObjectSprites* set = sprites.find(0, 0);
  if (!set) return;
  for (const SkyFlash& f : flashes) {
    if ((f.kind == SkyFlash::Kind::Bolt ? 0x2A : 0x29) != z) continue;
    if (f.frame < 0 || f.frame >= int(set->frames.size())) continue;
    const int cx = f.x - cam_x, cy = f.y - cam_y;
    for (const ObjectSprites::Part& part : set->frames[size_t(f.frame)])
      for (int y = 0; y < part.h; ++y) {
        const int py = cy + part.y + y;
        if (py < 0 || py >= fb.height()) continue;
        for (int x = 0; x < part.w; ++x) {
          const int px = f.facing_left ? cx - part.x - x : cx + part.x + x;
          if (px < 0 || px >= fb.width()) continue;
          const uint32_t c = part.pixels[size_t(y) * part.w + x];
          if (c >> 24) fb.put(px, py, c | 0xFF000000u);
        }
      }
  }
}

}  // namespace rq
