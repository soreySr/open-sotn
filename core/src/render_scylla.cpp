// What Scylla's fight draws besides its sprite pictures (scylla.h): the
// thrown blade of water, the jets that feed it and a Wyrm's body.
#include <algorithm>
#include <cstdlib>

#include "render.h"
#include "requiem/enemy.h"
#include "requiem/scylla.h"
#include "requiem/trig.h"

namespace rq {
namespace {

// The blade: a square spinning flat, seen tipped 0x2C0 (62 degrees) back,
// 0x400 away.
void draw_blade(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  constexpr int kHalf = 16, kTip = 0x2C0, kFar = 0x400;
  int x[4], y[4];
  for (int k = 0; k < 4; ++k) {
    const int across = k & 1 ? kHalf : -kHalf, down = k & 2 ? kHalf : -kHalf;
    const int sx = (across * icos(e.rotate) - down * isin(e.rotate)) >> 12;
    const int flat = (across * isin(e.rotate) + down * icos(e.rotate)) >> 12;
    const int depth = kFar + (flat * isin(kTip) >> 12);
    x[k] = fx_floor(e.x) + sx * kFar / depth;
    y[k] = fx_floor(e.y) + (flat * icos(kTip) >> 12) * kFar / depth;
  }
  draw_stage_quad(fb, "water_blade", 0x203, x, y, {0, 31, 0, 31}, {0, 0, 31, 31}, rgb(120, 160, 230), cam_x, cam_y);
}

// A length of a jet: a line of light added in, brighter at its tip, fading.
void draw_jet(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  static constexpr int kTip[3] = {0x20, 0x28, 0xC0}, kTail[3] = {0x10, 0x10, 0x60};
  for (size_t i = 0; i + 5 <= e.path.size(); i += 5) {
    const int* l = &e.path[i];
    const int dx = l[2] - l[0], dy = l[3] - l[1], n = std::max(std::abs(dx), std::abs(dy));
    for (int k = 0; k <= n; ++k) {
      const int px = l[0] + (n ? dx * k / n : 0) - cam_x, py = l[1] + (n ? dy * k / n : 0) - cam_y;
      if (px < 0 || py < 0 || px >= fb.width() || py >= fb.height()) continue;
      const auto lit = [&](int c, int under) {
        const int tip = std::max(0, kTip[c] - l[4]), tail = std::max(0, kTail[c] - l[4]);
        return uint8_t(std::min(255, under + (n ? tip + (tail - tip) * k / n : tip)));
      };
      const uint32_t was = fb.get(px, py);
      fb.put(px, py, rgb(lit(0, red(was)), lit(1, green(was)), lit(2, blue(was))));
    }
  }
}

// The Wyrm's body: a strip of its picture between each two joints' middles,
// 14 texels a length, its head end first (e.path: four corners a length).
void draw_wyrm_body(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  constexpr int kLast = 182, kLength = 14;
  const int palette = e.flash ? e.palette & 0xFFF : 0x205;
  for (int n = 1; n <= e.life && size_t(n) * 8 <= e.path.size(); ++n) {
    const int* p = &e.path[size_t(n - 1) * 8];
    const int far = kLast - n * kLength, near = far - kLength;
    draw_stage_quad(fb, "wyrm_body", palette, {p[0], p[2], p[4], p[6]}, {p[1], p[3], p[5], p[7]},
                    {far, near, far, near}, {0, 0, 31, 31}, rgb(90, 130, 110), cam_x, cam_y);
  }
}

}  // namespace

bool draw_scylla_special(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  switch (e.kind) {
    case EnemyKind::ScyllaBlade:
      if (e.step < 2) return false;
      draw_blade(fb, e, cam_x, cam_y);
      return true;
    case EnemyKind::ScyllaJet: draw_jet(fb, e, cam_x, cam_y); return true;
    case EnemyKind::Wyrm: draw_wyrm_body(fb, e, cam_x, cam_y); return true;
    case EnemyKind::WyrmJoint: return true;  // its root draws it
    default: return false;
  }
}

}  // namespace rq
