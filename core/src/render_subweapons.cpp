// Drawing thrown sub-weapons (subweapons.h) as the original's primitives do.
#include <algorithm>
#include <cmath>
#include <cstdint>

#include "render.h"
#include "requiem/sprites.h"
#include "requiem/subweapons.h"
#include "requiem/trig.h"

namespace rq {

namespace {

int clamp8(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }

void add_px(Framebuffer& fb, int x, int y, int r, int g, int b) {
  if (x < 0 || y < 0 || x >= fb.width() || y >= fb.height()) return;
  const uint32_t c = fb.get(x, y);
  fb.put(x, y, rgb(uint8_t(clamp8(red(c) + r)), uint8_t(clamp8(green(c) + g)), uint8_t(clamp8(blue(c) + b))));
}

void half_px(Framebuffer& fb, int x, int y, int r, int g, int b) {
  if (x < 0 || y < 0 || x >= fb.width() || y >= fb.height()) return;
  const uint32_t c = fb.get(x, y);
  fb.put(x, y, rgb(uint8_t((red(c) + r) / 2), uint8_t((green(c) + g) / 2), uint8_t((blue(c) + b) / 2)));
}

}  // namespace

void draw_subweapons(Framebuffer& fb, const Subweapons& subs, const SpriteBank& bank, int cam_x, int cam_y) {
  const SpriteSet* pics = bank.find("subweapons");
  const SpriteSet* vial = bank.find("dra9");
  const PaletteTable& pals = bank.palettes;
  for (const SubShot& s : subs.shots) {
    const int x = fx_floor(s.x) - cam_x, y = fx_floor(s.y) - cam_y;
    switch (s.kind) {
      case SubShot::Kind::Dagger:
        if (pics && pics->has_frame(1)) {
          SpriteDraw d;
          d.flip = s.facing_left;
          d.rotate = s.rotate;
          if (s.shade < 128) d.opacity = s.shade;
          draw_sprite(fb, pals, *pics, 1, x, y, d);
        }
        break;
      case SubShot::Kind::HolyWater:
        if (s.step == 0 && vial && vial->has_frame(0x1D)) {
          SpriteDraw d;
          d.flip = !s.facing_left;
          draw_sprite(fb, pals, *vial, 0x1D, x, y, d);
        }
        break;
      case SubShot::Kind::Flame: {
        // The cell's picture stretched to the flame's height, swaying, its
        // colours added in, tinted by the flame's own.
        if (!pics || !pics->has_frame(2 + s.cell) || s.height < 7) break;
        const SpriteSet::Part& part = pics->frames[size_t(2 + s.cell)][0];
        const auto* pal = pals.find(part.palette);
        if (!pal) break;
        const int h = s.height;
        for (int row = 0; row < h; ++row) {
          const int v = row * part.h / h;
          const int sway = isin(s.sway + ((h - row) * 1024 / std::max(1, h)) * 4) >> 10;
          for (int u = 0; u < part.w; ++u) {
            const uint16_t c = (*pal)[part.index[size_t(v * part.w + u)] & 15];
            if (!c) continue;
            const uint32_t p = psx_rgb(c);
            add_px(fb, x - 8 + u + (row < h - 2 ? sway : 0), y - h + row, red(p) * s.r / 128, green(p) * s.g / 128,
                   blue(p) * s.b / 128);
          }
        }
        break;
      }
      case SubShot::Kind::Shard:
        for (int k = 0; k < 4; ++k) fb.put(x + (k & 1), y + (k >> 1), rgb(0xA0, 0xC0, 0xF0));
        break;
      case SubShot::Kind::Drop:
        half_px(fb, x, y, s.r, s.g, s.b);
        break;
      case SubShot::Kind::Stopwatch:
        if (s.step >= 1 && pics && pics->has_frame(10)) {
          if (s.shade > 128) {  // whitened as it lets go
            const SpriteSet::Part& part = pics->frames[10][0];
            for (int py = 0; py < part.h; ++py)
              for (int px = 0; px < part.w; ++px)
                if (part.index[size_t(py * part.w + px)]) fb.put(x + part.x + (s.facing_left ? part.w - 1 - px : px), y + part.y + py, rgb(0xE0, 0xE8, 0xFF));
          } else {
            SpriteDraw d;
            d.flip = s.facing_left;
            draw_sprite(fb, pals, *pics, 10, x, y, d);
          }
          if (s.step == 3 && s.count >= 0 && s.count < 5 && pics->has_frame(11 + s.count)) {
            SpriteDraw d;
            draw_sprite(fb, pals, *pics, 11 + s.count, x - 3, y - 22, d);
          }
        }
        break;
      case SubShot::Kind::Ring: {
        // Sixteen quads round a circle: dark blue inside, light grey outside,
        // half-blended, growing 24 px a frame from 32 thick.
        const int inner = s.timer * 24, outer = inner + 32;
        const int x0 = std::max(0, x - outer), x1 = std::min(fb.width() - 1, x + outer);
        const int y0 = std::max(0, y - outer), y1 = std::min(fb.height() - 1, y + outer);
        for (int py = y0; py <= y1; ++py)
          for (int px = x0; px <= x1; ++px) {
            const double d = std::sqrt(double((px - x) * (px - x) + (py - y) * (py - y)));
            if (d < inner || d >= outer) continue;
            const double t = (d - inner) / 32.0;
            half_px(fb, px, py, int(0x40 * t), int(0x40 * t), int(0x20 + (0x40 - 0x20) * t));
          }
        break;
      }
    }
  }
}

}  // namespace rq
