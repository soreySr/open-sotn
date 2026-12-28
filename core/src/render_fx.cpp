// Drawing the per-frame effect list (fx_draw.h).
#include <algorithm>
#include <cstdlib>

#include "render.h"
#include "requiem/fx_draw.h"
#include "requiem/trig.h"

namespace rq {

FxPrim& FxList::sprite(const std::string& set, int frame, int x, int y, const SpriteDraw& d, int layer) {
  FxPrim p;
  p.set = set;
  p.frame = frame;
  p.x[0] = x;
  p.y[0] = y;
  p.draw = d;
  p.layer = layer;
  prims.push_back(p);
  return prims.back();
}

FxPrim& FxList::quad(const Page& t, const int (&x)[4], const int (&y)[4], FxColour c, int blend, int layer) {
  FxPrim p;
  p.kind = FxPrim::Kind::Quad;
  p.set = t.set;
  p.frame = t.frame;
  p.palette = t.palette;
  p.blend = blend;
  p.layer = layer;
  for (int i = 0; i < 4; ++i) {
    p.x[i] = x[i];
    p.y[i] = y[i];
    p.u[i] = t.u + (i & 1 ? t.w : 0);
    p.v[i] = t.v + (i & 2 ? t.h : 0);
    p.c[i] = c;
  }
  prims.push_back(p);
  return prims.back();
}

FxPrim& FxList::patch(const Page& t, int cx, int cy, int half_w, int half_h, int angle, FxColour c, int blend,
                      int layer) {
  int x[4], y[4];
  const int co = icos(angle), si = isin(angle);
  for (int i = 0; i < 4; ++i) {
    const int dx = i & 1 ? half_w : -half_w, dy = i & 2 ? half_h : -half_h;
    x[i] = cx + ((dx * co + dy * si) >> 12);
    y[i] = cy + ((dy * co - dx * si) >> 12);
  }
  return quad(t, x, y, c, blend, layer);
}

FxPrim& FxList::shade(const int (&x)[4], const int (&y)[4], const FxColour (&c)[4], int blend, int layer) {
  FxPrim p;
  p.kind = FxPrim::Kind::Quad;
  p.blend = blend;
  p.layer = layer;
  for (int i = 0; i < 4; ++i) { p.x[i] = x[i]; p.y[i] = y[i]; p.c[i] = c[i]; }
  prims.push_back(p);
  return prims.back();
}

FxPrim& FxList::box(int x, int y, int w, int h, FxColour c, int blend, int layer) {
  return shade({x, x + w, x, x + w}, {y, y, y + h, y + h}, {c, c, c, c}, blend, layer);
}

FxPrim& FxList::line(int x0, int y0, int x1, int y1, FxColour from, FxColour to, int blend, int layer) {
  FxPrim p;
  p.kind = FxPrim::Kind::Line;
  p.x[0] = x0; p.y[0] = y0; p.x[1] = x1; p.y[1] = y1;
  p.c[0] = from;
  p.c[1] = to;
  p.blend = blend;
  p.layer = layer;
  prims.push_back(p);
  return prims.back();
}

namespace {

void put_blended(Framebuffer& fb, int x, int y, int r, int g, int b, int blend) {
  if (x < 0 || y < 0 || x >= fb.width() || y >= fb.height()) return;
  auto mix = [blend](int under, int over) {
    over = std::clamp(over, 0, 255);
    int v = over;
    switch (blend) {
      case blend_mode::HALF: v = (under + over) / 2; break;
      case blend_mode::ADD: v = under + over; break;
      case blend_mode::SUB: v = under - over; break;
      case blend_mode::QUARTER: v = under + over / 4; break;
      default: break;
    }
    return uint8_t(std::clamp(v, 0, 255));
  };
  const uint32_t c = blend ? fb.get(x, y) : 0;
  fb.put(x, y, rgb(mix(red(c), r), mix(green(c), g), mix(blue(c), b)));
}

struct Texture {
  const SpriteSet::Part* part = nullptr;
  const std::array<uint16_t, 16>* colours = nullptr;
};

// The quad as the two triangles the console splits it into, each pixel
// drawn once. Corners are doubled so a pixel's centre is a whole number.
void draw_quad(Framebuffer& fb, const FxPrim& p, const Texture& t, int ox, int oy) {
  int64_t x[4], y[4];
  for (int i = 0; i < 4; ++i) { x[i] = 2 * int64_t(p.x[i] + ox); y[i] = 2 * int64_t(p.y[i] + oy); }
  const int left = int(std::max<int64_t>(0, *std::min_element(x, x + 4) / 2 - 1));
  const int right = int(std::min<int64_t>(fb.width() - 1, *std::max_element(x, x + 4) / 2 + 1));
  const int top = int(std::max<int64_t>(0, *std::min_element(y, y + 4) / 2 - 1));
  const int bottom = int(std::min<int64_t>(fb.height() - 1, *std::max_element(y, y + 4) / 2 + 1));
  static constexpr int kTriangles[2][3] = {{0, 1, 2}, {1, 3, 2}};
  int64_t area[2];
  for (int k = 0; k < 2; ++k) {
    const int* n = kTriangles[k];
    area[k] = (x[n[1]] - x[n[0]]) * (y[n[2]] - y[n[0]]) - (x[n[2]] - x[n[0]]) * (y[n[1]] - y[n[0]]);
  }
  for (int py = top; py <= bottom; ++py)
    for (int px = left; px <= right; ++px) {
      const int64_t cx = 2 * px + 1, cy = 2 * py + 1;
      for (int k = 0; k < 2; ++k) {
        if (!area[k]) continue;
        const int* n = kTriangles[k];
        const int s = area[k] < 0 ? -1 : 1;
        const int64_t w0 = s * ((x[n[1]] - cx) * (y[n[2]] - cy) - (x[n[2]] - cx) * (y[n[1]] - cy));
        const int64_t w1 = s * ((x[n[2]] - cx) * (y[n[0]] - cy) - (x[n[0]] - cx) * (y[n[2]] - cy));
        const int64_t all = s * area[k], w2 = all - w0 - w1;
        if (w0 < 0 || w1 < 0 || w2 < 0) continue;
        auto at = [&](int a, int b, int c) { return int((w0 * a + w1 * b + w2 * c) / all); };
        const FxColour &a = p.c[n[0]], &b = p.c[n[1]], &c = p.c[n[2]];
        int r = at(a.r, b.r, c.r), g = at(a.g, b.g, c.g), bl = at(a.b, b.b, c.b);
        int blend = p.blend;
        if (t.part) {
          const int u = std::clamp(at(p.u[n[0]], p.u[n[1]], p.u[n[2]]), 0, t.part->w - 1);
          const int v = std::clamp(at(p.v[n[0]], p.v[n[1]], p.v[n[2]]), 0, t.part->h - 1);
          const uint16_t ink = (*t.colours)[t.part->index[size_t(v) * size_t(t.part->w) + size_t(u)] & 15];
          if (!ink) break;
          const uint32_t c8 = psx_rgb(ink);
          r = red(c8) * r / 128;
          g = green(c8) * g / 128;
          bl = blue(c8) * bl / 128;
          if (!(ink & 0x8000)) blend = 0;
        }
        put_blended(fb, px, py, r, g, bl, blend);
        break;
      }
    }
}

void draw_line(Framebuffer& fb, const FxPrim& p, int ox, int oy) {
  const int dx = p.x[1] - p.x[0], dy = p.y[1] - p.y[0];
  const int n = std::max(std::abs(dx), std::abs(dy));
  if (n > 4096) return;
  for (int i = 0; i <= n; ++i) {
    auto at = [&](int a, int b) { return n ? a + (b - a) * i / n : a; };
    put_blended(fb, at(p.x[0], p.x[1]) + ox, at(p.y[0], p.y[1]) + oy, at(p.c[0].r, p.c[1].r),
                at(p.c[0].g, p.c[1].g), at(p.c[0].b, p.c[1].b), p.blend);
  }
}

}  // namespace

void draw_fx(Framebuffer& fb, const FxList& list, const SpriteBank* bank, int from_layer, int to_layer, int cam_x,
             int cam_y, int screen_x) {
  for (const FxPrim& p : list.prims) {
    if (p.layer < from_layer || p.layer > to_layer) continue;
    const int ox = p.screen ? screen_x : -cam_x, oy = p.screen ? 0 : -cam_y;
    const SpriteSet* set = bank && !p.set.empty() ? bank->find(p.set) : nullptr;
    if (set && !set->has_frame(p.frame)) set = nullptr;
    switch (p.kind) {
      case FxPrim::Kind::Sprite: {
        // A weapon's pictures come in two lists, some parts in the one drawn
        // in front of him.
        const SpriteSet* front = bank && !p.set.empty() ? bank->find(p.set + "_front") : nullptr;
        if (front && !front->has_frame(p.frame)) front = nullptr;
        if (set) draw_sprite(fb, bank->palettes, *set, p.frame, p.x[0] + ox, p.y[0] + oy, p.draw);
        if (front) draw_sprite(fb, bank->palettes, *front, p.frame, p.x[0] + ox, p.y[0] + oy, p.draw);
        if (!set && !front) {  // a plain shape where the picture would be
          const int w = std::max(1, p.w * std::abs(p.draw.scale_x) / 0x100), h = std::max(1, p.h * std::abs(p.draw.scale_y) / 0x100);
          const int lit = p.draw.opacity < 0 ? 200 : std::min(255, p.draw.opacity * 200 / 128);
          for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
              put_blended(fb, p.x[0] + ox - w / 2 + x, p.y[0] + oy - h / 2 + y, lit, lit, lit, p.draw.blend);
        }
        break;
      }
      case FxPrim::Kind::Quad: {
        Texture t;
        if (set) {
          t.part = &set->frames[size_t(p.frame)][0];
          t.colours = bank->palettes.find(p.palette);
          if (!t.colours) t.part = nullptr;
        }
        draw_quad(fb, p, t, ox, oy);
        break;
      }
      case FxPrim::Kind::Line: draw_line(fb, p, ox, oy); break;
    }
  }
}

}  // namespace rq
