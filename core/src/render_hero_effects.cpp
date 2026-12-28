// What flies off Alucard and the Doppelganger (hero_effects.h). Without the
// pictures: small plain squares and lines.
#include <algorithm>
#include <cmath>
#include <string>

#include "render.h"
#include "render_quad.h"
#include "requiem/hero_effects.h"
#include "requiem/player.h"
#include "requiem/sprites.h"

namespace rq {

extern const SpriteBank* g_sprite_bank;

namespace {

enum EffectPicture { BOLT = 29, SPARKLE = 31 };  // two of the first, six of the second
constexpr int SMOKE_COLOURS = 0x8195, SOOT_COLOURS = 0x8170, DARK_COLOURS = 0x819F, SHAPE_COLOURS = 0x102;

int quad_blend(int mode) {
  switch (mode) {
    case blend_mode::NONE: return QUAD_OVER;
    case blend_mode::HALF: return QUAD_HALF;
    case blend_mode::SUB: return QUAD_SUB;
    default: return QUAD_ADD;  // (a quarter: added in, its colour cut to a quarter first)
  }
}

void draw_puff(Framebuffer& fb, const HeroEffects::Puff& f, int x, int y) {
  using Puff = HeroEffects::Puff;
  static const char* const kSets[] = {"dra5", "dra5", "dra2", "dra2", "dra14", "dra2"};
  const SpriteSet* set = g_sprite_bank ? g_sprite_bank->find(kSets[f.look]) : nullptr;
  if (!set || !set->has_frame(f.frame)) {
    const int r = std::max(1, 6 * f.scale / 0x100);
    const uint32_t c = f.look == Puff::Flame || f.look == Puff::Flare ? rgb(230, 140, 40)
                       : f.look == Puff::Dark ? rgb(80, 40, 110) : rgb(170, 170, 170);
    fb.fill_rect(x - r / 2, y - r / 2, r, r, c);
    return;
  }
  SpriteDraw d;
  d.palette = f.look == Puff::Smoke || f.look == Puff::Kicked ? SMOKE_COLOURS : f.look == Puff::Soot ? SOOT_COLOURS : f.look == Puff::Dark ? DARK_COLOURS : 0;
  d.scale_x = d.scale_y = f.scale;
  if (f.look == Puff::Smoke || f.sheer) d.blend = f.quarter ? blend_mode::QUARTER : blend_mode::HALF;
  if (f.look == Puff::Dark) {
    d.opacity = f.opacity;
    d.mask_r = d.mask_g = true;
  }
  draw_sprite(fb, g_sprite_bank->palettes, *set, f.frame, x, y, d);
}

void draw_dots(Framebuffer& fb, const HeroEffects::Dots& d, int cam_x, int cam_y) {
  const DotLook look = dot_look(d.kind);
  const bool gushes = d.kind == 5 || d.kind == 6;
  for (const HeroEffects::Dot& t : d.dots) {
    if (t.hidden) continue;
    const int x = fx_floor(t.x) - cam_x, y = fx_floor(t.y) - cam_y;
    const int w = gushes ? d.size : look.w, h = gushes ? d.size : look.h;
    const int cut = look.blend == blend_mode::QUARTER ? 4 : 1, r = t.r / cut, g = t.g / cut, b = t.b / cut;
    const Corner q[4] = {{double(x), double(y), 0, 0, r, g, b}, {double(x + w), double(y), 0, 0, r, g, b},
                         {double(x), double(y + h), 0, 0, r, g, b}, {double(x + w), double(y + h), 0, 0, r, g, b}};
    shade_quad(fb, nullptr, q, t.solid ? QUAD_OVER : quad_blend(look.blend));
  }
}

void draw_ribbon(Framebuffer& fb, const HeroEffects::Ribbon& r, bool front, int cam_x, int cam_y) {
  const Framebuffer* pic = effect_picture_piece(BOLT + r.colour);
  const auto sx = [cam_x](fx v) { return double(fx_floor(v) - cam_x); };
  const auto sy = [cam_y](fx v) { return double(fx_floor(v) - cam_y); };
  for (int k = 0; k + 1 < int(r.edges.size()); ++k) {
    const auto &a = r.edges[size_t(k)], &b = r.edges[size_t(k) + 1];
    if (b.front != front) continue;
    const int u = k * 16;
    const int red_part = pic ? 0x80 : 0x40, blue_part = pic ? 0x80 : 0xC0;
    const Corner q[4] = {{sx(a.x0), sy(a.y0), u, 0, red_part, red_part, blue_part},
                         {sx(b.x0), sy(b.y0), u + 16, 0, red_part, red_part, blue_part},
                         {sx(a.x1), sy(a.y1), u, 15, red_part, red_part, blue_part},
                         {sx(b.x1), sy(b.y1), u + 16, 15, red_part, red_part, blue_part}};
    shade_quad(fb, pic, q, QUAD_ADD);
  }
}

void draw_ice(Framebuffer& fb, const HeroEffects::Ice& ice, int cam_x, int cam_y) {
  const double turn = ice.turn * 6.283185307179586 / 4096.0, c = std::cos(turn), s = std::sin(turn);
  const int cx = fx_floor(ice.x) - cam_x, cy = fx_floor(ice.y) - cam_y;
  for (int i = 0; i < int(ice.shards.size()); ++i) {
    const HeroEffects::Ice::Shard& shard = ice.shards[size_t(i)];
    std::array<std::array<int, 2>, 3> at{};
    if (shard.state == 3 || !ice_shard(i, at)) continue;
    Corner q[4];
    for (int k = 0; k < 4; ++k) {
      const auto& p = at[size_t(std::min(k, 2))];
      q[k] = {cx + std::round(p[0] * c - p[1] * s), cy + shard.dy + std::round(p[0] * s + p[1] * c), 0, 0, shard.r, shard.g, shard.b};
    }
    shade_quad(fb, nullptr, q, shard.half ? QUAD_HALF : QUAD_ADD);
  }
}

void draw_heart(Framebuffer& fb, const HeroEffects::Heart& h, int cam_x, int cam_y) {
  constexpr int kPicture = 14, kFlickers = 32;
  if (h.left < kFlickers && (h.left & 1)) return;
  const int x = fx_floor(h.x) - cam_x, y = fx_floor(h.y) - cam_y;
  const SpriteSet* set = g_sprite_bank ? g_sprite_bank->find("dra3") : nullptr;
  if (set && set->has_frame(kPicture)) draw_sprite(fb, g_sprite_bank->palettes, *set, kPicture, x, y, SpriteDraw{});
  else fb.fill_rect(x - 3, y - 3, 6, 6, rgb(220, 50, 60));
}

void draw_sparkle(Framebuffer& fb, const HeroEffects::Sparkle& s, int cam_x, int cam_y) {
  if (s.wait > 0 || s.age < 0) return;
  const int n = std::min(s.age / 2, 5), half = n < 3 ? 6 : 4;
  const Framebuffer* pic = effect_picture_piece(SPARKLE + n);
  const double x = s.x - cam_x, y = s.y - cam_y;
  const int w = pic ? pic->width() : 0, h = pic ? pic->height() : 0, level = 0x80;
  const int shade = s.sub ? level / 4 : level;
  const Corner q[4] = {{x - half, y - half, 0, 0, shade, shade, shade}, {x + half, y - half, w, 0, shade, shade, shade},
                       {x - half, y + half, 0, h, shade, shade, shade}, {x + half, y + half, w, h, shade, shade, shade}};
  shade_quad(fb, pic, q, s.sub ? QUAD_ADD : QUAD_HALF);
}

}  // namespace

void draw_hero_effects(Framebuffer& fb, const HeroEffects& fx, const Player& who, bool front, int cam_x, int cam_y) {
  if (!front) {
    for (const HeroEffects::Imprint& i : fx.imprints) draw_hero_imprint(fb, who, i, cam_x, cam_y);
    for (const HeroEffects::Heart& h : fx.hearts) draw_heart(fb, h, cam_x, cam_y);
    for (const HeroEffects::Ghost& g : fx.ghosts) draw_hero_ghost(fb, who, g, cam_x, cam_y);
    for (const HeroEffects::Shape& s : fx.shapes) draw_bat_shape(fb, who, SHAPE_COLOURS, s, cam_x, cam_y);
  }
  for (const HeroEffects::Puff& f : fx.puffs)
    if (f.front == front) draw_puff(fb, f, fx_floor(f.x) - cam_x, fx_floor(f.y) - cam_y);
  for (const HeroEffects::Dots& d : fx.dots)
    if (dot_look(d.kind).front == front) draw_dots(fb, d, cam_x, cam_y);
  for (const HeroEffects::Ribbon& r : fx.ribbons) draw_ribbon(fb, r, front, cam_x, cam_y);
  if (!front) return;
  draw_statue_pieces(fb, fx, who, cam_x, cam_y);
  for (const HeroEffects::Ice& i : fx.ices) draw_ice(fb, i, cam_x, cam_y);
  for (const HeroEffects::Sparkle& s : fx.sparkles) draw_sparkle(fb, s, cam_x, cam_y);
}

}  // namespace rq
