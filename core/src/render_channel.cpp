// Drawing the Northern Channel's water and what its enemies leave behind
// (an original stage: docs/NORTHERN_CHANNEL.md; enemy.cpp has their steps).
//
// A water sheet (EnemyKind::WaterSheet) lies over everything in its pool:
// what is behind it wavers from row to row, takes the water's colour (more
// of it the deeper down) and is crossed by slow bands of light; along its
// top runs a moving crest. The colours are the first five of its palette:
// shallow, deep, the light, the crest's body and the crest's edge.
#include <algorithm>
#include <vector>

#include "render.h"
#include "requiem/enemy.h"
#include "requiem/fixed.h"
#include "requiem/sprites.h"
#include "requiem/trig.h"

namespace rq {

extern const SpriteBank* g_sprite_bank;

namespace {

struct WaterColours { uint32_t shallow, deep, light, body, edge; };

WaterColours water_colours(const Enemy& e) {
  WaterColours c{rgb(56, 116, 128), rgb(12, 40, 64), rgb(150, 214, 206), rgb(120, 176, 188), rgb(224, 246, 240)};
  if (!g_sprite_bank) return c;
  if (const auto* p = g_sprite_bank->palettes.find(e.palette)) {
    uint32_t* out[] = {&c.shallow, &c.deep, &c.light, &c.body, &c.edge};
    for (size_t k = 0; k < 5; ++k)
      if ((*p)[k + 1]) *out[k] = psx_rgb((*p)[k + 1]);
  }
  return c;
}

// `t` of 256 from a to b.
uint32_t mixed(uint32_t a, uint32_t b, int t) {
  const auto ch = [t](int u, int v) { return uint8_t(u + (v - u) * t / 256); };
  return rgb(ch(red(a), red(b)), ch(green(a), green(b)), ch(blue(a), blue(b)));
}

// The surface's height at a column, -2 to 2 px: two waves crossing.
int swell(int x, int t) { return (isin((x * 72 + t * 46) & 0xFFF) + isin((x * 131 - t * 34) & 0xFFF)) >> 12; }

}  // namespace

void draw_water_sheet(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  const int w = std::max(1, e.params & 0xFF) * 16, h = std::max(1, (e.params >> 8) & 0xFF) * 16;
  const bool open = !(e.params & 0x10000);          // it has a surface
  const int sunk = ((e.params >> 17) & 0x3F) * 16;  // how far under the surface its top is
  const int left = fx_floor(e.x) - cam_x, top = fx_floor(e.y) - cam_y;
  const int x0 = std::max(left, 0), x1 = std::min(left + w, fb.width());
  if (x0 >= x1 || top >= fb.height() + 4 || top + h <= 0) return;
  const WaterColours c = water_colours(e);
  const int t = int(e.timer);
  std::vector<int> crest(size_t(x1 - x0), 0);
  if (open)
    for (int x = x0; x < x1; ++x) crest[size_t(x - x0)] = swell(x + cam_x, t);
  std::vector<uint32_t> row(static_cast<size_t>(x1 - x0));
  for (int y = std::max(top - 2, 0); y < std::min(top + h, fb.height()); ++y) {
    const int down = y - top, wy = y + cam_y;
    for (int x = x0; x < x1; ++x) row[size_t(x - x0)] = fb.get(x, y);
    const int depth = std::max(down, 0) + sunk;
    const int thick = std::min(72 + depth * 5 / 8, 164);     // how much of its own colour
    const uint32_t tint = mixed(c.shallow, c.deep, std::min(depth * 256 / 192, 256));
    const int bend = down > 5 || !open ? isin((wy * 210 + t * 40) & 0xFFF) * 3 / 2 / 4096 : 0;
    const int glow = std::max(0, 56 - depth / 4);            // the bands of light fade with depth
    const int wander = isin((wy * 55 + t * 14) & 0xFFF) / 4;
    for (int x = x0; x < x1; ++x) {
      const int under = down - (open ? crest[size_t(x - x0)] : -8);
      if (under < 0) continue;  // above the wave
      if (open && under == 0) { fb.put(x, y, mixed(fb.get(x, y), c.edge, 208)); continue; }
      if (open && under == 1) { fb.put(x, y, mixed(fb.get(x, y), c.body, 184)); continue; }
      const int from = std::clamp(x + bend, x0, x1 - 1);
      uint32_t p = mixed(row[size_t(from - x0)], tint, thick);
      if (open && under < 5) p = mixed(p, c.body, 96 - under * 16);
      const int wx = x + cam_x;
      const int band = isin((wx * 74 + wy * 26 + wander + t * 11) & 0xFFF) + isin((wx * 43 + wy * 9 - t * 8) & 0xFFF);
      if (band > 6700) p = mixed(p, c.light, band > 7700 ? glow : glow / 2);
      fb.put(x, y, p);
    }
  }
}

void draw_channel_bits(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  if (e.timer < 24 && (e.timer & 2) && e.params != 0) return;  // blinking out
  const int x = fx_floor(e.x) - cam_x, y = fx_floor(e.y) - cam_y;
  const SpriteSet* set = g_sprite_bank ? g_sprite_bank->find(e.def_name) : nullptr;
  if (!set || !set->has_frame(e.frame)) {
    fb.fill_rect(x - 2, y - 2, 4, 4, e.params == 0 ? rgb(40, 70, 130) : rgb(150, 130, 110));
    return;
  }
  SpriteDraw d;
  d.palette = e.palette;
  d.flip = e.flip;
  draw_sprite(fb, g_sprite_bank->palettes, *set, e.frame, x, y, d);
}

}  // namespace rq
