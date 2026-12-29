// Drawing the Outer Wall's own polygons (behaviour: st/no1/unk_3A290.c the
// spyglass, unk_36490.c the fog, unk_3B5E0.c the lift's rope, unk_40E98.c
// its notice, e_secrets.c the cracked wall's stones). Their pictures are the
// sprites.json rects no1 scope, fog, rope, lift_grate, notice and stone; plain shapes
// stand in without them.
#include <algorithm>
#include <cmath>

#include "render.h"
#include "render_quad.h"
#include "requiem/castle_mechanisms.h"
#include "requiem/sprites.h"
#include "requiem/standin.h"
#include "requiem/trig.h"

namespace rq {

extern const SpriteBank* g_sprite_bank;

namespace {

enum ScopePicture { HILLS = 1, FAR_SEA, SEA, BOAT, BOAT_OARS, DISC, LIGHT };
constexpr int kMiddle = 0x80;  // the eyepiece's, both ways, on the original's screen

Corner corner(double x, double y, int u, int v, int shade) { return Corner{x, y, u, v, shade, shade, shade}; }

void card(Framebuffer& fb, const Framebuffer* pic, double x0, double y0, double x1, double y1, int shade, int blend, uint32_t flat) {
  const int w = pic ? pic->width() : 0, h = pic ? pic->height() : 0;
  const Corner q[4] = {corner(x0, y0, 0, 0, shade), corner(x1, y0, w, 0, shade), corner(x0, y1, 0, h, shade), corner(x1, y1, w, h, shade)};
  shade_quad(fb, pic, q, blend, pic ? 0 : flat);
}

void darken(Framebuffer& fb, int x0, int x1, int by) {
  for (int y = 0; y < fb.height(); ++y)
    for (int x = std::max(0, x0); x < std::min(fb.width(), x1); ++x) {
      const uint32_t c = fb.get(x, y);
      fb.put(x, y, rgb(std::max(0, red(c) - by), std::max(0, green(c) - by), std::max(0, blue(c) - by)));
    }
}

// What lies out there: hills over a sea in five strips, wider the nearer
// (`v.distance`, 0x400 life size), all about the middle.
void draw_view(Framebuffer& fb, const Mechanisms& ms, int ox) {
  const Mechanisms::SpyglassView& v = ms.spyglass;
  const double near = 0x400 / double(std::max(1, v.distance));
  const auto across = [&](int x) { return ox + kMiddle + (x - kMiddle) * near; };
  const auto down = [&](int y) { return kMiddle + (y - kMiddle) * near; };
  static constexpr int kRows[] = {0, 0x70, 0x80, 0xA0, 0xC0, 0xE0, 0x100}, kColumns[] = {0, 0x8F, 0xFE};
  for (int row = 0; row < 6; ++row) {
    const int what = std::min(HILLS + row, int(SEA));
    const Framebuffer* pic = stage_picture_piece("scope", what == HILLS ? (v.clear ? 0x204 : 0x206) : (v.clear ? 0x203 : 0x205), what);
    const uint32_t flat = what == HILLS ? (v.clear ? rgb(110, 150, 220) : rgb(70, 80, 100)) : (v.clear ? rgb(30, 70, 150) : rgb(30, 45, 70));
    for (int side = 0; side < 2; ++side) {
      Corner q[4];
      for (int k = 0; k < 4; ++k) {
        q[k].x = across(kColumns[side + (k & 1)]);
        q[k].y = down(kRows[row + (k >> 1)]);
        if (pic) { q[k].u = k & 1 ? pic->width() : 0; q[k].v = k >> 1 ? pic->height() : 0; }
        if (what == HILLS) { q[k].r = q[k].g = 0xC0; q[k].b = 0x60; }
      }
      shade_quad(fb, pic, q, QUAD_OVER, pic ? 0 : flat);
    }
  }
  if (v.ship) {  // the ferryman, rowing
    const double w = 0x28 * near / 2, h = 0x18 * near / 2, x = ox + kMiddle - v.drift, y = 0x7E;
    card(fb, stage_picture_piece("scope", 0x44, v.ticks / 32 % 2 ? BOAT_OARS : BOAT), x - w, y - h, x + w, y + h, 0x80, QUAD_OVER, rgb(60, 50, 40));
  }
  const SpriteSet* set = g_sprite_bank ? g_sprite_bank->find("no1_ovl1") : nullptr;
  for (const Mechanism& m : ms.list) {
    if (m.kind != Mechanism::Kind::OwFish || m.gone || !m.frame) continue;
    const int x = ox + fx_floor(m.x), y = fx_floor(m.y);
    if (set && set->has_frame(m.frame)) {
      SpriteDraw d;
      d.scale_x = d.scale_y = m.scale;
      draw_sprite(fb, g_sprite_bank->palettes, *set, m.frame, x, y, d);
    } else {
      const int s = std::max(2, 8 * m.scale / 0x100);
      fb.fill_rect(x - s / 2, y - s / 2, s, s, rgb(220, 220, 230));
    }
  }
}

}  // namespace

// The view through the spyglass, over everything: the screen goes dark;
// then only the eyepiece's strip shows, darkened twice by half with a round
// light added before each, so that only what the light reaches is seen; the
// eyepiece shuts, and the black parts top and bottom.
void draw_spyglass_scene(Framebuffer& fb, const Mechanisms& ms, int ox) {
  const Mechanisms::SpyglassView& v = ms.spyglass;
  if (!v.phase) return;
  const int w = fb.width(), h = fb.height();
  if (v.phase == 1) return darken(fb, 0, w, v.dark);
  if (v.phase == 4) {
    const int top = kMiddle - v.part, bottom = kMiddle + v.part;
    if (top > 0) fb.fill_rect(0, 0, w, top, rgb(0, 0, 0));
    if (bottom < h) fb.fill_rect(0, bottom, w, h - bottom, rgb(0, 0, 0));
    return;
  }
  constexpr int STRIP = 0x30, GLOW = 0x40;  // half sizes: the disc and what shows; its light
  fb.fill_rect(0, 0, w, h, rgb(0, 0, 0));
  draw_view(fb, ms, ox);
  const int x = ox + kMiddle;
  const double disc = std::max(0, STRIP - v.shut), light = std::max(0, GLOW - v.shut);
  for (int pass = 0; pass < 2; ++pass) {
    card(fb, stage_picture_piece("scope", 0x15F, DISC), x - STRIP, kMiddle - disc, x + STRIP, kMiddle + disc, v.lens, QUAD_ADD, rgb(255, 255, 255));
    card(fb, stage_picture_piece("scope", 0x19F, LIGHT), x - GLOW, kMiddle - light, x + GLOW, kMiddle + light, v.rim, QUAD_ADD, rgb(160, 160, 160));
    darken(fb, x - STRIP, x + STRIP, 0x80);
  }
  fb.fill_rect(0, 0, x - STRIP, h, rgb(0, 0, 0));
  fb.fill_rect(x + STRIP, 0, w - (x + STRIP), h, rgb(0, 0, 0));
}

// The fog: nine rows of the same bank of cloud, 144 x 66 px a piece, each
// row's upper and lower edge swaying on its own, half see-through. It moves
// a quarter faster than the room (cam_x: scenery's camera, which moves when
// the picture does).
bool draw_outer_wall_fog(Framebuffer& fb, const Mechanisms& ms, int ox, int cam_x, int cam_y) {
  const Framebuffer* pic = stage_picture_piece("fog", 0x40, 1);
  if (!pic) return false;
  constexpr int WIDE = 0x90, HIGH = 0x42, ROWS = 9, TURNS = 5;
  const Mechanisms::Weather& w = ms.weather;
  int left = -(cam_x * 5) / 4, top = -(cam_y * 5) / 4;
  while (left < -WIDE) left += WIDE;
  while (top < -HIGH * TURNS) top += HIGH * TURNS;
  const auto edge_x = [&](int row) { return (isin(w.fog_x[row % TURNS]) >> 9) - 8 + left; };
  const auto edge_y = [&](int row) { return (icos(w.fog_y[row % TURNS]) >> 10) - 8 + top; };
  const int first = -(ox / WIDE + 2), last = 4 + (fb.width() - ox) / WIDE;  // on past the original's four, for a wider screen
  for (int row = 0; row < ROWS; ++row) {
    const double y0 = row * HIGH + edge_y(row), y1 = (row + 1) * HIGH + edge_y(row + 1);
    for (int i = first; i < last; ++i) {
      const double x0 = ox + i * WIDE + edge_x(row), x1 = ox + i * WIDE + edge_x(row + 1);
      const Corner q[4] = {corner(x0, y0, 0, 0, 0x80), corner(x0 + WIDE, y0, pic->width(), 0, 0x80),
                           corner(x1, y1, 0, pic->height(), 0x80), corner(x1 + WIDE, y1, pic->width(), pic->height(), 0x80)};
      shade_quad(fb, pic, q, QUAD_HALF);
    }
  }
  return true;
}

uint32_t outer_wall_sky_colour(const Mechanisms* ms, uint32_t sky) {
  if (!ms || ms->weather.kind < 0) return sky;
  const Mechanisms::SkyLook look = Mechanisms::sky_look(ms->weather.kind);
  return rgb(look.r, look.g, look.b);
}

// The lift's rope, from its cage up: the same 16 px over and over.
void draw_lift_rope(Framebuffer& fb, int x, int top, int bottom) {
  const Framebuffer* pic = stage_picture_piece("rope", 0x2F, 1);
  if (!pic) return fb.fill_rect(x, top, 2, bottom - top, rgb(120, 100, 80));
  for (int y = top; y < bottom; ++y)
    for (int u = 0; u < pic->width(); ++u) {
      const uint32_t c = pic->get(u, pic->height() - 1 - (bottom - 1 - y) % pic->height());
      if ((c >> 24) && x + u >= 0 && x + u < fb.width() && y >= 0 && y < fb.height()) fb.put(x + u, y, c);
    }
}

// The grate across a floor's way into the shaft, 13 x 48 px, in two parts
// that meet along a slope (it is seen aslant). Each part slides, picture and
// all, into the stone over or under the opening, which hides what has gone
// in: open, a corner of each still shows.
void draw_lift_grate(Framebuffer& fb, int x, int y, int raised, int sunk) {
  constexpr int WIDE = 13, HIGH = 48, LEFT = 12, MEET = 34, SLOPE = 14;  // where they meet at the left; how much higher at the right
  const Framebuffer* pic = stage_picture_piece("lift_grate", 0x209, 1);
  const auto texel = [&](int u, int v) -> uint32_t {
    if (pic) return u < pic->width() && v < pic->height() ? pic->get(u, v) : 0;
    return u % 4 == 0 || v % 12 == 0 ? rgb(120, 110, 100) : 0;  // plain bars
  };
  for (int u = 0; u < WIDE; ++u) {
    const int px = x - LEFT + u, meet = MEET - (2 * u + 1) * SLOPE / (2 * WIDE);
    if (px < 0 || px >= fb.width()) continue;
    for (int row = 0; row < HIGH; ++row) {
      const int py = y - HIGH / 2 + row;
      if (py < 0 || py >= fb.height()) continue;
      const int v = row < meet - raised ? row + raised : row >= meet + sunk ? row - sunk : -1;
      const uint32_t c = v < 0 ? 0 : texel(u, v);
      if (c >> 24) fb.put(px, py, c);
    }
  }
}

// "Elevator activated.", as the lift's lever goes over: its shadow opens
// from the left at 2 px a frame, the letters follow at 1 px a frame, lit
// more and more, with a band of coloured light at their edge; after 225
// frames it all fades again. The band lights the letters alone, as in the
// original, which marks the pixels their shadow falls on, lays the band out
// of sight and lets it through at those.
void draw_lift_notice(Framebuffer& fb, int frames_left, int ox) {
  constexpr int ALL = 0x1E0, STAYS = 0xE1, WIDE = 0x80, HIGH = 0x18, AT_X = 0x40, AT_Y = 0xA0;
  const int t = ALL - frames_left;
  const Framebuffer* shadow = stage_picture_piece("notice", 0x19C, 1);
  const Framebuffer* letters = stage_picture_piece("notice", 0x19F, 2);
  if (!shadow || !letters) return draw_standin(fb, ox + AT_X, AT_Y, WIDE, HIGH, Standin::Effect, "lift on");
  const auto level = [&](int most) { return std::max(0, std::min(t, most) - std::max(0, t - STAYS)); };
  const int x = ox + AT_X;
  const auto strip = [&](const Framebuffer* pic, int to, int a, int b, int blend) {
    const Corner q[4] = {corner(x, AT_Y, 0, 0, a), corner(x + to, AT_Y, to, 0, b), corner(x, AT_Y + HIGH, 0, HIGH, a),
                         corner(x + to, AT_Y + HIGH, to, HIGH, b)};
    shade_quad(fb, pic, q, blend);
  };
  strip(shadow, std::min(t * 2, WIDE), level(0x40), level(0x80), QUAD_SUB);
  // The band: each corner's three lights come up one after another.
  const int from = std::min(t, WIDE), to = std::min(std::min(t * 2, from + 0x10), WIDE);
  if (from < to) {
    const auto rise = [&](int turn, int most) { return std::clamp(t * 2 - turn * (most + 2), 0, most + 2); };
    const Corner q[4] = {{double(x + from), AT_Y, from, 0, rise(2, 96), rise(0, 96), rise(1, 96)},
                         {double(x + to), AT_Y, to, 0, rise(1, 32), rise(0, 32), rise(2, 32)},
                         {double(x + from), AT_Y + HIGH, from, HIGH, rise(1, 96), rise(2, 96), rise(0, 96)},
                         {double(x + to), AT_Y + HIGH, to, HIGH, rise(0, 32), rise(1, 32), rise(2, 32)}};
    Framebuffer shapes(WIDE, HIGH);  // the letters' shapes, each texel the light as it is
    shapes.clear(0);
    for (int v = 0; v < std::min(HIGH, shadow->height()); ++v)
      for (int u = from; u < std::min(to, shadow->width()); ++u) {
        const uint32_t c = shadow->get(u, v);
        if ((c >> 24) && (c & 0xFFFFFF)) shapes.put(u, v, rgb(0x80, 0x80, 0x80));
      }
    shade_quad(fb, &shapes, q, QUAD_ADD);
  }
  strip(letters, std::min(t, WIDE), level(0x80), level(0x80), QUAD_ADD);
}

// A chip or stone of the cracked wall, turning as it flies.
void draw_wall_stone(Framebuffer& fb, int x, int y, int size, int turn) {
  const Framebuffer* pic = stage_picture_piece("stone", 0x2, 1);
  const double c = icos(turn) / 4096.0 * size / 2, s = isin(turn) / 4096.0 * size / 2;
  const int w = pic ? pic->width() : 0, h = pic ? pic->height() : 0;
  const Corner q[4] = {corner(x - c + s, y - s - c, 0, 0, 0x80), corner(x + c + s, y + s - c, w, 0, 0x80),
                       corner(x - c - s, y - s + c, 0, h, 0x80), corner(x + c - s, y + s + c, w, h, 0x80)};
  shade_quad(fb, pic, q, QUAD_OVER, pic ? 0 : rgb(130, 120, 110));
}

}  // namespace rq
