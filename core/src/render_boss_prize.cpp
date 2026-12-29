// Drawing the lights before a boss's Life Max Up (boss_prize.h).
#include <algorithm>
#include <vector>

#include "render.h"
#include "requiem/boss_prize.h"

namespace rq {

namespace {

// The glow, `half` px out from (cx, cy) either way: added in where its colour
// is see-through. It can cover the whole view, so each column's place in the
// picture is worked out once, and it is drawn row by row.
void draw_glow(Framebuffer& fb, const SpriteBank* bank, int cx, int cy, int half) {
  constexpr int kU = 0, kV = 192, kSize = 64, kPalette = 0x19F;
  const SpriteSet* pages = bank ? bank->find("fxpages") : nullptr;
  const auto* palette = pages && pages->has_frame(1) ? bank->palettes.find(kPalette) : nullptr;
  const SpriteSet::Part* page = palette ? &pages->frames[1].front() : nullptr;
  if (page && (page->w < kU + kSize || page->h < kV + kSize)) page = nullptr;
  const int left = std::max(0, cx - half), right = std::min(fb.width(), cx + half);
  const int top = std::max(0, cy - half), bottom = std::min(fb.height(), cy + half);
  if (left >= right || top >= bottom) return;
  const auto across = [half](int at, int centre) { return (2 * (at - centre + half) + 1) * kSize / (4 * half); };
  std::vector<int> column(size_t(right - left));
  for (int x = left; x < right; ++x) column[size_t(x - left)] = across(x, cx);
  for (int y = top; y < bottom; ++y) {
    const int v = across(y, cy);
    for (int x = left; x < right; ++x) {
      const int u = column[size_t(x - left)];
      uint32_t c;
      bool sheer = true;
      if (page) {
        const uint16_t ink = (*palette)[page->index[size_t(kV + v) * size_t(page->w) + size_t(kU + u)] & 15];
        if (!ink) continue;
        c = psx_rgb(ink);
        sheer = ink & 0x8000;
      } else {  // a plain disc
        const int dx = 2 * u + 1 - kSize, dy = 2 * v + 1 - kSize;
        if (dx * dx + dy * dy > kSize * kSize) continue;
        c = rgb(120, 110, 90);
      }
      if (sheer) {
        const uint32_t under = fb.get(x, y);
        c = rgb(uint8_t(std::min(255, red(under) + red(c))), uint8_t(std::min(255, green(under) + green(c))),
                uint8_t(std::min(255, blue(under) + blue(c))));
      }
      fb.put(x, y, c);
    }
  }
}

}  // namespace

void draw_boss_prize(Framebuffer& fb, const Enemy& e, const SpriteBank* bank, int cam_x, int cam_y) {
  const int x = fx_floor(e.x), y = fx_floor(e.y);
  FxList lights;
  boss_prize::show(lights, x, y, e.timer, bank && bank->find("fxpages"));
  draw_fx(fb, lights, bank, 1, 1, cam_x, cam_y, 0);
  if (const int half = boss_prize::glow_size(e.timer)) draw_glow(fb, bank, x - cam_x, y - cam_y, half);
}

}  // namespace rq
