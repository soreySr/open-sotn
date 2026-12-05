#include "requiem/pine_trees.h"

#include "requiem/game_tables.h"
#include "requiem/room.h"
#include "requiem/scenery.h"

namespace rq {
namespace {

// Rows: (x, palette << 8 | height) pairs, as on the disc.
const GameTable<uint16_t> kPineSet0("pine_trees.pine_set0", 118);
const GameTable<uint16_t> kPineSet1("pine_trees.pine_set1", 68);
const GameTable<uint16_t> kPineSet2("pine_trees.pine_set2", 36);

struct Row { const uint16_t* trees; int count; int speed, size, colour; };
const Row kRows[3] = {
    {kPineSet0, int(std::size(kPineSet0)) / 2, 0x80, 0x100, 0x80},
    {kPineSet1, int(std::size(kPineSet1)) / 2, 0x40, 0xD8, 0x60},
    {kPineSet2, int(std::size(kPineSet2)) / 2, 0x20, 0xB0, 0x40},
};
constexpr int kPinePalettes[2] = {0x17, 0x49};
constexpr int kCrownPage = 6, kTrunkPage = 7;  // the game's pages 0xE and 0xF

// A texture rectangle stretched over a screen rectangle, nearest texel,
// colours scaled by colour / 0x80. Colour 0 is see-through.
void blit_scaled(Framebuffer& fb, const ScenePages::Page& pg, int u0, int v0, int tw, int th, int x0, int y0, int x1,
                 int y1, int colour) {
  if (x1 <= x0 || y1 <= y0) return;
  for (int y = y0 < 0 ? 0 : y0; y < y1 && y < fb.height(); ++y) {
    const int v = v0 + (y - y0) * th / (y1 - y0);
    for (int x = x0 < 0 ? 0 : x0; x < x1 && x < fb.width(); ++x) {
      const int u = u0 + (x - x0) * tw / (x1 - x0);
      const uint32_t c = pg.pixels[size_t(v & 0xFF) * 256 + size_t(u & 0xFF)];
      if (!(c >> 24)) continue;
      auto k = [colour](int ch) { const int s = ch * colour / 0x80; return uint8_t(s > 255 ? 255 : s); };
      fb.put(x, y, rgb(k(red(c)), k(green(c)), k(blue(c))));
    }
  }
}

bool alive_object(const Room& room, const std::vector<int>* alive, const char* name, int params) {
  for (size_t i = 0; i < room.objects.size(); ++i) {
    const Room::Object& o = room.objects[i];
    if (o.name != name || (params >= 0 && o.params != params)) continue;
    if (!alive || (i < alive->size() && (*alive)[i] >= 0)) return true;
  }
  return false;
}

void draw_pine_row(Framebuffer& fb, const ScenePages& pages, int row, int cam_x, bool lit, bool crowns, int off_x) {
  const Row& r = kRows[row];
  const int shift = cam_x * r.speed / 0x100;
  for (int i = 0; i < r.count; ++i) {
    const int x = r.trees[i * 2] - shift + off_x;
    const int pal = kPinePalettes[(r.trees[i * 2 + 1] >> 8) & 1];
    const int height = r.trees[i * 2 + 1] & 0xFF;
    if (crowns) {
      const ScenePages::Page* pg = pages.find(kCrownPage, pal, lit);
      if (!pg) continue;
      const int half = r.size * 20 / 0x100;
      const int bottom = 0x9C - (0x2C - height) * r.size / 0x100;
      blit_scaled(fb, *pg, 0x80, 0x80, 0x28, 0x50, x - half, bottom - r.size * 80 / 0x100, x + half, bottom, r.colour);
    } else {
      const ScenePages::Page* pg = pages.find(kTrunkPage, pal, lit);
      if (!pg) continue;
      const int half = r.size * 4 / 0x100;
      blit_scaled(fb, *pg, 0xB0, 0xC8, 8, 0x30, x - half + 1, 0x9C - 0x30, x + half + 1, 0x9C, r.colour);
    }
  }
}

}  // namespace

void draw_pines_at(Framebuffer& fb, const Room& room, const std::vector<int>* alive, int cam_x, int /*cam_y*/,
                   bool lit, int z, int off_x) {
  if (!room.pages) return;
  for (int row = 0; row < 3; ++row) {
    if (z != kPineRowZ[row] && z != kPineRowZ[row] - 1) continue;
    if (!alive_object(room, alive, "background_pine_trees", row)) continue;
    draw_pine_row(fb, *room.pages, row, cam_x, lit, z == kPineRowZ[row], off_x);
  }
  if (z == kDistantTreesZ && alive_object(room, alive, "dist_bg_trees", -1)) {
    if (const ScenePages::Page* pg = room.pages->find(kCrownPage, 0x67, lit)) {
      // Nine across the original's screen; as many as it takes across a wider picture.
      int x = -(cam_x * 0x10 / 0x100) % 30 + off_x;
      while (x > 0) x -= 30;
      for (; x < fb.width(); x += 30) blit_scaled(fb, *pg, 0x61, 0xE1, 0x1E, 0x1E, x, 0xC0, x + 30, 0xE3, 0x80);
    }
  }
}

}  // namespace rq
