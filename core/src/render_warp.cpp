// The warp rooms' glow, light and rocks (warp_room.h), as the original's
// (decomp: src/st/wrp/warp.c). The glow's picture is all white (the stage's
// "warp_disc"); its corners' colours do the rest. Without pictures: the same
// wedges in plain colours, and grey squares for the rocks.
#include <algorithm>
#include <string>

#include "render.h"
#include "render_quad.h"
#include "requiem/sprites.h"
#include "requiem/trig.h"
#include "requiem/warp_room.h"

namespace rq {

extern const SpriteBank* g_sprite_bank;
extern std::string g_sprite_stage;

namespace {
const WarpRoom* g_warp = nullptr;

// Red, green and blue each follow the same wave round the rim, a third of
// the way (five wedges) apart.
void rim_colour(Corner& c, int wedge, int strength) {
  const auto wave = [&](int k) { return ((isin(g_warp->turning + k * 0x200) + 0x1000) >> 6) * strength / 256; };
  c.r = wave(wedge);
  c.g = wave(wedge + 5);
  c.b = wave(wedge + 10);
}

void add_light(Framebuffer& fb, int x0, int y0, int x1, int y1, int amount) {
  if (amount <= 0) return;
  const auto lift = [amount](int v) { return uint8_t(std::min(255, v + amount)); };
  for (int y = std::max(0, y0); y < std::min(fb.height(), y1); ++y)
    for (int x = std::max(0, x0); x < std::min(fb.width(), x1); ++x) {
      const uint32_t c = fb.get(x, y);
      fb.put(x, y, rgb(lift(red(c)), lift(green(c)), lift(blue(c))));
    }
}
}  // namespace

void set_warp_room(const WarpRoom* w) { g_warp = w && w->active ? w : nullptr; }
bool hero_behind_tiles() { return g_warp && g_warp->player_behind(); }

void draw_warp_glow(Framebuffer& fb, int cam_x, int cam_y) {
  if (!g_warp) return;
  const Framebuffer* disc = stage_picture_piece("warp_disc", 0x15F, 1);
  const int heart = std::clamp((isin(g_warp->pulse) >> 8) + 0xD0, 0, 0xFF);
  const int strength = (icos(g_warp->pulse) >> 8) + 0xD0;
  const int mx = g_warp->x - cam_x, my = g_warp->y - cam_y;
  for (int k = 0; k < WarpRoom::kWedges; ++k) {
    Corner q[4];
    for (int side = 0; side < 2; ++side) {
      const int a = (k + side) * 0x1000 / WarpRoom::kWedges;
      Corner& c = q[side];
      c.x = mx + (icos(a) * WarpRoom::kRadius >> 12);
      c.y = my - (isin(a) * WarpRoom::kRadius >> 12);
      c.u = 0x20 + (icos(a) * 0x1E >> 12);
      c.v = 0x20 - (isin(a) * 0x1E >> 12);
      rim_colour(c, k + side, strength);
      Corner& m = q[2 + side];
      m.x = mx;
      m.y = my;
      m.u = m.v = 0x20;
      m.r = m.g = m.b = heart;
    }
    shade_quad(fb, disc, q, QUAD_OVER, disc ? 0 : rgb(255, 255, 255));
  }
}

void draw_warp_light(Framebuffer& fb, int cam_x, int cam_y) {
  if (g_warp) add_light(fb, 96 - cam_x, 116 - cam_y, 160 - cam_x, 196 - cam_y, g_warp->light);
}

void draw_warp_rocks(Framebuffer& fb, int cam_x, int cam_y) {
  if (!g_warp) return;
  const SpriteSet* set = g_sprite_bank ? g_sprite_bank->find(g_sprite_stage + "_ovl1") : nullptr;
  for (const WarpRoom::Rock& r : g_warp->rocks) {
    if (r.state == WarpRoom::Rock::Gone) continue;
    const int sx = fx_floor(r.x) - cam_x, sy = fx_floor(r.y) - cam_y;
    if (set && set->has_frame(r.frame)) {
      SpriteDraw d;
      // Drawn in, it only shrinks; otherwise it lies or hangs at its own turn.
      if (r.state == WarpRoom::Rock::Pulled) d.scale_x = d.scale_y = r.size;
      else d.rotate = r.turn;
      draw_sprite(fb, g_sprite_bank->palettes, *set, r.frame, sx, sy, d);
    } else {
      const int half = std::max(1, 3 * r.size / 0x100);
      fb.fill_rect(sx - half, sy - half, half * 2, half * 2, rgb(120, 115, 110));
    }
  }
}

void draw_warp_veil(Framebuffer& fb, int cam_x, int room_w) {
  if (g_warp) add_light(fb, -cam_x, 0, room_w - cam_x, fb.height(), g_warp->veil);
}

}  // namespace rq
