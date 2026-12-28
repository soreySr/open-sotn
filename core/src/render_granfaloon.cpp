// Drawing what Granfaloon's fight shows besides plain pictures
// (granfaloon.cpp): the tentacles' beams, the core's lasers, and the stone
// dust off the gates. The beams' pictures are the room's own (sprites.json,
// bo1 rects "beam" and "laser"); flat colours stand in for them.
#include <algorithm>

#include "render.h"
#include "render_quad.h"
#include "requiem/enemy.h"
#include "requiem/sprites.h"
#include "requiem/trig.h"

namespace rq {
namespace {

constexpr int PALETTE = 0x200, GLOWING = 0x201;

// From where it starts to its tip, 24 px across while whole.
void draw_beam(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  if (e.life <= 0) return;
  const int side = e.rotate + 0x800;  // square to the way it goes
  const double half = 12.0 * e.scale_x / 0x100, dx = icos(side) * half / 4096, dy = isin(side) * half / 4096;
  Corner q[4];
  for (int k = 0; k < 4; ++k) {
    const bool start = k & 2, far_edge = k & 1;
    q[k].x = fx_floor(start ? e.aux_x : e.x) - cam_x + (far_edge ? -dx : dx);
    q[k].y = fx_floor(start ? e.aux_y : e.y) - cam_y + (far_edge ? -dy : dy);
    q[k].u = far_edge ? 23 : 0;
    q[k].v = start ? 3 : 0;
  }
  const Framebuffer* pic = stage_picture_piece("beam", PALETTE, 1);
  shade_quad(fb, pic, q, QUAD_OVER, pic ? 0 : rgb(230, 230, 160));
}

// A ribbon through the middles of its trail, dimmer toward the tail; its
// first link is the head.
void draw_laser(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  constexpr int LINKS = 12;
  if (e.path.size() < (LINKS + 1) * 2) return;
  const Framebuffer* pic = stage_picture_piece("laser", PALETTE, 1);
  const auto px = [&](int k) { return double(e.path[size_t(k) * 2] - cam_x); };
  const auto py = [&](int k) { return double(e.path[size_t(k) * 2 + 1] - cam_y); };
  // Either edge where the ribbon crosses the gap after point k.
  const auto edges = [&](int k, double at, int wide, Corner* out) {
    const int side = iatan2(int(py(k + 1) - py(k)), int(px(k + 1) - px(k))) + 0xC00;
    for (int n = 0; n < 2; ++n) {
      const int w = n ? -wide : wide;
      out[n].x = px(k) + (px(k + 1) - px(k)) * at + icos(side) * w / 4096.0;
      out[n].y = py(k) + (py(k + 1) - py(k)) * at + isin(side) * w / 4096.0;
    }
  };
  Corner q[4];
  edges(0, 0, 2, q);
  for (int k = 0; k < LINKS - 1; ++k) {
    edges(k, 0.5, 4, q + 2);
    const int shade = k ? 0xC0 - (k - 1) * 0x10 : 0xE0;
    for (int n = 0; n < 4; ++n) {
      q[n].r = q[n].g = q[n].b = shade;
      q[n].u = n & 1 ? 7 : 0;
      q[n].v = k ? (n & 2 ? 47 : 40) : (n & 2 ? 23 : 0);
    }
    shade_quad(fb, pic, q, QUAD_ADD, pic ? 0 : rgb(220, 90, 220));
    q[0] = q[2];
    q[1] = q[3];
  }
}

}  // namespace

void granfaloon_glow(const Enemy& e, SpriteDraw& d) {
  if (e.kind < EnemyKind::Granfaloon || e.kind > EnemyKind::GranfaloonFaller) return;
  d.swap_from = GLOWING;
  d.swap_to = GLOWING + 1 + e.pal2;
}

bool draw_granfaloon_special(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  switch (e.kind) {
    case EnemyKind::GranfaloonBeam: draw_beam(fb, e, cam_x, cam_y); return false;
    case EnemyKind::GranfaloonLaser: draw_laser(fb, e, cam_x, cam_y); return true;
    case EnemyKind::GranfaloonDart: return true;
    case EnemyKind::CryptDust:
      for (size_t k = 0; k + 3 < e.path.size(); k += 4)
        fb.fill_rect(fx_floor(e.path[k]) - cam_x, fx_floor(e.path[k + 1]) - cam_y, 2, 2, rgb(0x60, 0x40, 0x60));
      return true;
    default: return false;
  }
}

}  // namespace rq
