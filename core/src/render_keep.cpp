// The Castle Keep's moving parts (keep_works.cpp) that are more than one of
// the stage's own frames: the lifts with their glow and rope, the lion
// lamps, and the hidden stairway's switch in its two palettes.
#include <string>

#include "render.h"
#include "render_quad.h"
#include "requiem/castle_mechanisms.h"
#include "requiem/sprites.h"

namespace rq {

extern const SpriteBank* g_sprite_bank;
extern std::string g_sprite_stage;

namespace {

using Kind = Mechanism::Kind;

// The little lifts' rope runs between these room heights.
constexpr int BLACK = 0x15E;  // the palette that is black all through
constexpr int ROPE_TOP = 0xC7, ROPE_BOTTOM = 0x197;

struct Span { int left, top, right, bottom; };

// A whole cut-out picture stretched over `at` (top below bottom: upside down).
void hang(Framebuffer& fb, const Framebuffer* pic, const Span& at, int blend) {
  if (!pic) return;
  const int w = pic->width(), h = pic->height();
  const double l = at.left, r = at.right, t = at.top, b = at.bottom;
  const Corner q[4] = {{l, t, 0, 0}, {r, t, w, 0}, {l, b, 0, h}, {r, b, w, h}};
  shade_quad(fb, pic, q, blend);
}

void rope(Framebuffer& fb, int x, int cam_y) {
  const Framebuffer* end = stage_picture_piece("keep_rope", 0xD1, 1);
  const int top = ROPE_TOP - cam_y, bottom = ROPE_BOTTOM - cam_y, l = x - 4, r = x + 4;
  hang(fb, stage_picture_piece("keep_rope", 0xD1, 2), {l, top + 4, r, bottom - 4}, QUAD_OVER);
  hang(fb, end, {l, top - 4, r, top + 4}, QUAD_OVER);
  hang(fb, end, {l, bottom + 4, r, bottom - 4}, QUAD_OVER);
}

}  // namespace

bool draw_keep_part(Framebuffer& fb, const Mechanism& m, int sx, int sy, int cam_y) {
  if (m.kind != Kind::KpLift && m.kind != Kind::KpTriLift && m.kind != Kind::KpLamp && m.kind != Kind::KpLampLight &&
      m.kind != Kind::KpSwitch)
    return false;
  const bool lamp = m.kind == Kind::KpLamp || m.kind == Kind::KpLampLight;
  const SpriteSet* own = g_sprite_bank ? g_sprite_bank->find(g_sprite_stage + "_ovl1") : nullptr;
  if (!own) return lamp;
  if (m.kind == Kind::KpTriLift) rope(fb, sx, cam_y);
  SpriteDraw d;
  if (m.kind == Kind::KpLampLight && !m.frame) {
    // Unlit: only its black shape.
    const SpriteSet* shape = g_sprite_bank->find("dra7");
    d.palette = 0x8000 | BLACK;
    if (shape && shape->has_frame(3)) draw_sprite(fb, g_sprite_bank->palettes, *shape, 3, sx, sy, d);
    return true;
  }
  if (!m.frame || !own->has_frame(m.frame)) return true;
  d.palette = m.palette;
  d.blend = m.blend;
  if (m.blend) d.opacity = m.shade;
  draw_sprite(fb, g_sprite_bank->palettes, *own, m.frame, sx, sy, d);
  if (m.kind == Kind::KpTriLift) hang(fb, stage_picture_piece("keep_glow", 0xD2, 1), {sx - 16, sy - 4, sx + 16, sy + 28}, QUAD_HALF);
  if (m.kind == Kind::KpLift) hang(fb, stage_picture_piece("keep_glow", 0xD2, 1), {sx - 16, sy + 8, sx + 16, sy + 24}, QUAD_HALF);
  return true;
}

}  // namespace rq
