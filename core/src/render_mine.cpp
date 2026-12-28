// Drawing Cerberus's room (cerberus.cpp): the fire behind it, a picture 64 px
// wide (a glow from black down to flickering orange with flames rising through
// it) set side by side, every other one mirrored; and its gates' stone and
// dust. And drawing the Abandoned Mine's Venus Weed (mine_enemies.cpp): its leaves and
// stalk are quads cut from the plant's own page (sprites.json rects
// "venus_plant"), and as she attacks the whole plant is drawn over again in
// one bright palette after another. Without the picture, flat green quads.
#include <algorithm>

#include "render.h"
#include "render_quad.h"
#include "requiem/enemy.h"
#include "requiem/sprites.h"

namespace rq {

extern const SpriteBank* g_sprite_bank;
extern int g_screen_off;

namespace {

constexpr int kPlantPalette = 0x21A;

// Leaves and stalk as mine_enemies.cpp keeps them: nine numbers each.
void draw_plant(Framebuffer& fb, const Enemy& e, int palette, int cam_x, int cam_y) {
  if (e.path.size() < 27) return;
  for (int n = 2; n >= 0; --n) {  // the stalk behind the leaves
    const int* q = e.path.data() + n * 9;
    if (!q[8]) continue;
    const bool stalk = n == 2;
    const int u0 = stalk ? 0 : 0x48, u1 = stalk ? 0x18 : 0x80, v0 = stalk ? 0x30 : 0;
    draw_stage_quad(fb, "venus_plant", palette, {q[0], q[1], q[2], q[3]}, {q[4], q[5], q[6], q[7]},
                    {u0, u1, u0, u1}, {v0, v0, v0 + 0x22, v0 + 0x22},
                    stalk ? rgb(60, 140, 60) : rgb(40, 170, 70), cam_x, cam_y);
  }
}

constexpr int kFireW = 64, kFireBase = 0xB0;  // the fire's picture; how far down its glow reaches

}  // namespace

// A gate is behind the stone it hangs from: this goes over it.
void draw_lair_gate_top(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  // The stone it hangs from, mirrored at the right end.
  const bool right = e.params & 1;
  const int x = right ? 0x1F0 : 0, l = right ? 16 : 0, r = 16 - l;
  draw_stage_quad(fb, "gate_top", 0x1B, {x, x + 16, x, x + 16}, {0x1C, 0x1C, 0x5C, 0x5C}, {l, r, l, r}, {0, 0, 64, 64},
                  rgb(70, 60, 60), cam_x, cam_y);
  for (size_t k = 0; k + 1 < e.path.size(); k += 2) fb.put(e.path[k] - cam_x, e.path[k + 1] - cam_y, rgb(0x20, 0x40, 0x20));
}

void draw_cerberus_blaze(Framebuffer& fb, const std::vector<Enemy>& all) {
  const auto blaze = std::find_if(all.begin(), all.end(), [](const Enemy& e) { return e.kind == EnemyKind::CerberusBlaze && !e.gone; });
  if (blaze == all.end()) return;
  Framebuffer fire(kFireW, fb.height());
  fire.clear(rgb(0, 0, 0));
  Corner q[4];
  for (int k = 0; k < 4; ++k) {
    q[k].x = k & 1 ? kFireW + 2 : 0;
    q[k].y = k & 2 ? kFireBase : 0;
    q[k].r = k & 2 ? blaze->alpha : 0;
    q[k].g = k & 2 ? blaze->spin : 0;
    q[k].b = 0;
  }
  shade_quad(fire, nullptr, q, QUAD_OVER);
  for (const Enemy& e : all) {
    if (e.kind != EnemyKind::CerberusPuff || e.params != 0 || e.gone) continue;
    const SpriteSet* set = sprite_set_of(e);
    if (!set || !set->has_frame(e.frame)) continue;
    SpriteDraw d;
    d.palette = e.palette;
    d.blend = e.blend;
    d.opacity = e.opacity;
    d.flip = e.flip;
    draw_sprite(fire, g_sprite_bank->palettes, *set, e.frame, fx_floor(e.x), fx_floor(e.y), d);
  }
  for (int x = 0; x < fb.width(); ++x) {
    const int at = ((x - g_screen_off) % (2 * kFireW) + 2 * kFireW) % (2 * kFireW);
    const int u = at < kFireW ? at : 2 * kFireW - 1 - at;
    for (int y = 0; y < fb.height(); ++y) fb.put(x, y, fire.get(u, y));
  }
}

bool draw_mine_special(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  if (e.kind == EnemyKind::CerberusBlaze || (e.kind == EnemyKind::CerberusPuff && e.params == 0)) return true;
  if (e.kind == EnemyKind::VenusWeed) {
    draw_plant(fb, e, kPlantPalette + e.pal2, cam_x, cam_y);
    return false;
  }
  if (e.kind != EnemyKind::VenusFlash) return false;
  const SpriteSet* set = sprite_set_of(e);
  if (!set) return true;  // stand-ins: no flash
  draw_plant(fb, e, e.palette & 0xFFF, cam_x, cam_y);
  SpriteDraw d;
  d.palette = e.palette;
  if (set->has_frame(e.art))
    draw_sprite(fb, g_sprite_bank->palettes, *set, e.art, fx_floor(e.aux_x) - cam_x, fx_floor(e.aux_y) - cam_y, d);
  d.flip = e.flip;
  if (set->has_frame(e.frame))
    draw_sprite(fb, g_sprite_bank->palettes, *set, e.frame, fx_floor(e.x) - cam_x, fx_floor(e.y) - cam_y, d);
  return true;
}

}  // namespace rq
