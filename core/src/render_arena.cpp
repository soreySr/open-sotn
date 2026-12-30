// Drawing the arena's fight (arena_fight.h) where it is more than plain
// pictures: the dark columns with their smoke, the fire where the Werewolf
// comes down, and Richter in the talk before it (arena_scene.h).
#include <algorithm>
#include <cstdlib>
#include <vector>

#include "arena_fight.h"
#include "render.h"
#include "render_quad.h"
#include "requiem/arena_scene.h"
#include "requiem/sprites.h"
#include "requiem/standin.h"

namespace rq {

extern const SpriteBank* g_sprite_bank;

namespace {

// Black in the middle, thinning out to its edges.
void draw_column(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  const int middle = fx_floor(e.x) - cam_x, foot = std::min(fx_floor(e.y) - cam_y, fb.height());
  for (int side = -1; side <= 1; side += 2) {
    Corner q[4];
    for (int k = 0; k < 4; ++k) {
      const bool rim = (k & 1) == (side > 0 ? 1 : 0);
      q[k].x = rim ? middle + side * e.sub : middle;
      q[k].y = k & 2 ? foot : 0;
      q[k].r = q[k].g = q[k].b = rim ? 0 : 0xFF;
    }
    shade_quad(fb, nullptr, q, QUAD_SUB);
  }
}

// Only what is inside its column shows.
void draw_smoke(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  const SpriteSet* set = sprite_set_of(e);
  if (!set || !set->has_frame(e.frame)) return;
  int reach = 0;  // how far its picture gets from its place, whichever way it leans
  for (const SpriteSet::Part& p : set->frames[size_t(e.frame)])
    reach = std::max(reach, std::abs(p.x) + p.w + (std::abs(p.y) + p.h) * e.scale_y / 0x100 + 2);
  const int x = fx_floor(e.x) - cam_x, y = fx_floor(e.y) - cam_y;
  const int from = e.anchor - e.sub - cam_x, to = e.anchor + e.sub - cam_x;
  const int left = std::max(0, x - reach), right = std::min(fb.width(), x + reach);
  const int top = std::max(0, y - reach), bottom = std::min(fb.height(), y + reach);
  if (left >= right || top >= bottom) return;
  std::vector<uint32_t> was(size_t(right - left) * size_t(bottom - top));
  const auto at = [&](int i, int j) -> uint32_t& { return was[size_t(j - top) * size_t(right - left) + size_t(i - left)]; };
  for (int j = top; j < bottom; ++j)
    for (int i = left; i < right; ++i) at(i, j) = fb.get(i, j);
  SpriteDraw d;
  d.palette = e.palette;
  d.flip = e.flip;
  d.blend = e.blend;
  d.opacity = e.opacity;
  d.scale_y = e.scale_y;
  d.rotate = e.rotate;
  draw_sprite(fb, g_sprite_bank->palettes, *set, e.frame, x, y, d);
  for (int j = top; j < bottom; ++j)
    for (int i = left; i < right; ++i)
      if (i < from || i >= to || j >= arena::FLOOR - cam_y) fb.put(i, j, at(i, j));
}

void draw_blast(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  if (e.sub <= 0) return;
  const Framebuffer* pic = stage_picture_piece("blast", 0x211, 1);
  const int half = e.params ? 0xC : 0x18, x = fx_floor(e.x) - cam_x, foot = fx_floor(e.y) - cam_y;
  Corner q[4];
  for (int k = 0; k < 4; ++k) {
    q[k].x = x + (k & 1 ? half : -half);
    q[k].y = k & 2 ? foot : foot - e.sub;
    q[k].u = k & 1 ? 31 : 0;
    q[k].v = k & 2 ? std::min(e.sub, 64) - 1 : 0;
  }
  shade_quad(fb, pic, q, QUAD_ADD, pic ? 0 : rgb(230, 120, 40));
}

}  // namespace

bool draw_arena_special(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  switch (e.kind) {
    case EnemyKind::ArenaMaster: return true;
    case EnemyKind::ArenaPortal: draw_column(fb, e, cam_x, cam_y); return true;
    case EnemyKind::ArenaSmoke: draw_smoke(fb, e, cam_x, cam_y); return true;
    case EnemyKind::MinotaurAxe: return !e.frame;  // in his hand it is part of his picture
    case EnemyKind::WerewolfReach: case EnemyKind::WerewolfPyre: return true;
    case EnemyKind::WerewolfBlast: draw_blast(fb, e, cam_x, cam_y); return true;
    default: return false;
  }
}

void draw_arena_scene(Framebuffer& fb, const ArenaScene& m, const SpriteBank* bank, int cam_x, int cam_y) {
  if (!m.here) return;
  const int x = m.x - cam_x, y = m.y - cam_y;
  const bool white = m.step == 6;
  const SpriteSet* set = bank ? bank->find("bo2_ovl" + std::to_string(ArenaScene::kSet)) : nullptr;
  if (!set) {
    if (m.light > 0x20) draw_standin(fb, x - 8, y - 24, 16, 48, Standin::Npc, "NPC");
    return;
  }
  SpriteDraw d;
  d.palette = white ? ArenaScene::kWhite : ArenaScene::kPalette;
  d.blend = white ? blend_mode::ADD : blend_mode::NONE;
  d.opacity = m.light;
  draw_sprite(fb, bank->palettes, *set, m.frame, x, y, d);
}

}  // namespace rq
