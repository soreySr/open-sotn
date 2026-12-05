#include "requiem/castle_door.h"

#include <algorithm>
#include <cmath>

#include "requiem/room.h"
#include "requiem/scenery.h"
#include "requiem/trig.h"

namespace rq {

void CastleDoor::update(Room& room, bool& opening_over) {
  if (!active) return;
  switch (step) {
    case 0:  // starting (the original's set-up frame)
      step = opening_over ? 5 : 1;
      break;
    case 1:
      room.apply_swap("door_open");
      angle = -0x380;
      step = 4;
      opening_over = true;
      break;
    case 4:
      angle += 0x10;
      if (angle > 0) {
        angle = 0;
        room.apply_swap("door_shut");
        step = 6;
      }
      break;
    case 5:
      room.apply_swap("door_shut");
      step = 6;
      break;
    default:
      break;
  }
}

namespace {

struct V3 { int x, y, z; };
// The slab's three faces (corners: top-left, top-right, bottom-left,
// bottom-right as drawn), and each face's texture columns.
constexpr V3 kFaces[3][4] = {
    {{-8, -128, -48}, {8, -128, -48}, {-8, 0, -48}, {8, 0, -48}},  // front
    {{-8, -128, 4}, {-8, -128, -48}, {-8, 0, 4}, {-8, 0, -48}},    // left side
    {{8, -128, -48}, {8, -128, 4}, {8, 0, -48}, {8, 0, 4}},        // right side
};
constexpr int kFaceU[3][2] = {{0x3A, 0x46}, {0x01, 0x35}, {0x35, 0x01}};
constexpr int kPage = 7, kPalette = 0x41;  // the game's page 0xF

void face(Framebuffer& fb, const ScenePages::Page& pg, const double (&sx)[4], const double (&sy)[4], int u0, int u1,
          int shade) {
  const int u[4] = {u0, u1, u0, u1}, v[4] = {1, 1, 0x81, 0x81};
  auto tri = [&](int a, int b, int c) {
    const double area = (sx[b] - sx[a]) * (sy[c] - sy[a]) - (sx[c] - sx[a]) * (sy[b] - sy[a]);
    if (area == 0) return;
    const int x0 = std::max(0, int(std::floor(std::min({sx[a], sx[b], sx[c]}))));
    const int x1 = std::min(fb.width() - 1, int(std::ceil(std::max({sx[a], sx[b], sx[c]}))));
    const int y0 = std::max(0, int(std::floor(std::min({sy[a], sy[b], sy[c]}))));
    const int y1 = std::min(fb.height() - 1, int(std::ceil(std::max({sy[a], sy[b], sy[c]}))));
    for (int py = y0; py <= y1; ++py)
      for (int px = x0; px <= x1; ++px) {
        const double cx = px + 0.5, cy = py + 0.5;
        const double w1 = ((sx[c] - sx[a]) * (cy - sy[a]) - (cx - sx[a]) * (sy[c] - sy[a])) / -area;
        const double w2 = ((cx - sx[a]) * (sy[b] - sy[a]) - (sx[b] - sx[a]) * (cy - sy[a])) / -area;
        const double w0 = 1 - w1 - w2;
        if (w0 < 0 || w1 < 0 || w2 < 0) continue;
        const int tu = int(w0 * u[a] + w1 * u[b] + w2 * u[c]) & 0xFF;
        const int tv = int(w0 * v[a] + w1 * v[b] + w2 * v[c]) & 0xFF;
        const uint32_t col = pg.pixels[size_t(tv) * 256 + size_t(tu)];
        if (!(col >> 24)) continue;
        auto k = [shade](int ch) { const int s = ch * shade / 128; return uint8_t(s > 255 ? 255 : s); };
        fb.put(px, py, rgb(k(red(col)), k(green(col)), k(blue(col))));
      }
  };
  tri(0, 1, 2);
  tri(1, 3, 2);
}

}  // namespace

void draw_castle_door(Framebuffer& fb, const ScenePages& pages, const CastleDoor& d, int cam_x, int cam_y) {
  if (!d.active) return;
  const ScenePages::Page* pg = pages.find(kPage, kPalette, false);
  if (!pg) return;
  const double ox = d.x - cam_x, oy = d.y - cam_y;
  const int c = icos(d.angle), s = isin(d.angle);
  for (int f = 0; f < 3; ++f) {
    double sx[4], sy[4];
    for (int k = 0; k < 4; ++k) {
      const V3& p = kFaces[f][k];
      const double rx = (p.x * c + p.z * s) / 4096.0;
      const double rz = (-p.x * s + p.z * c) / 4096.0 + 0x334;
      sx[k] = ox + 0x300 * rx / rz;
      sy[k] = oy + 0x300 * p.y / rz;
    }
    // Faces turned away from the viewer aren't drawn.
    if ((sx[1] - sx[0]) * (sy[2] - sy[0]) - (sx[2] - sx[0]) * (sy[1] - sy[0]) <= 0) continue;
    face(fb, *pg, sx, sy, kFaceU[f][0], kFaceU[f][1], f == 0 ? 128 : 96);
  }
}

}  // namespace rq
