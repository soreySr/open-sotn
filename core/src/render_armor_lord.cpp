// Drawing the Armor Lord's fire (enemy.cpp, "Armor Lord"): the columns of
// his fire wave and the embers they leave, the shield he raises, and the
// fire he ends in. All of it is light added to what is behind, cut from the
// texture pages (sprites.json lord_flame and lord_light, extras.json 16-18);
// plain colours in the same shapes without the pictures.
#include <algorithm>

#include "render.h"
#include "render_quad.h"
#include "requiem/enemy.h"
#include "requiem/trig.h"

namespace rq {

extern std::string g_sprite_stage;

namespace {

constexpr int EMBERS = 16, SHIELD = 18;  // effect pictures
constexpr int FULL = 0x80;

const Framebuffer* flame_picture() { return stage_picture_piece("lord_flame", g_sprite_stage == "are" ? 0x21A : 0x220, 1); }

struct Shade {
  int r = FULL, g = FULL, b = FULL;
};
// An upright piece from (left, top) to (right, bottom), its picture from
// (u0, v0) to (u1, v1), shaded from its left side to its right.
struct Upright {
  double left = 0, right = 0, top = 0, bottom = 0;
  int u0 = 0, u1 = 0, v0 = 0, v1 = 0;
};
void light(Framebuffer& fb, const Framebuffer* pic, const Upright& p, Shade a, Shade z, uint32_t flat, int blend = QUAD_ADD) {
  const Corner q[4] = {{p.left, p.top, p.u0, p.v0, a.r, a.g, a.b},
                       {p.right, p.top, p.u1, p.v0, z.r, z.g, z.b},
                       {p.left, p.bottom, p.u0, p.v1, a.r, a.g, a.b},
                       {p.right, p.bottom, p.u1, p.v1, z.r, z.g, z.b}};
  shade_quad(fb, pic, q, blend, pic ? 0 : flat);
}

// A column stands on the floor at y between its two edges, the picture's top
// at its own top so it seems to rise out of the ground, mirrored every third
// frame. Dying down it loses its green and blue (as bytes: they wrap).
void draw_column(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  constexpr int WIDE = 16;
  if (e.step < 3 && e.alpha > 0) {
    const int x = fx_floor(e.x) - cam_x, floor = fx_floor(e.y) - cam_y;
    const bool turned = e.age / 3 % 2;
    const int spent = e.step == 2 ? e.timer2 : 0;
    const Shade s{0x70, (0x70 - spent * 4) & 0xFF, (0x70 - spent * 2) & 0xFF};
    light(fb, flame_picture(),
          {double(e.death_x - cam_x), double(x), double(floor - e.alpha), double(floor), turned ? WIDE : 0, turned ? 0 : WIDE, 0, e.alpha},
          s, s, rgb(200, 100, 40));
  }
  if (e.spin && e.timer2 <= ARMOR_EMBER_LENGTH) {  // the ember, sinking slowly from its height
    constexpr int kFullHeight = 46;
    const int dir = e.flip ? 1 : -1;
    const int x = fx_floor(e.x) - dir * WIDE - cam_x - 8, y = fx_floor(e.y) - kFullHeight + 8 + e.timer2 / 4 - cam_y;
    const int grey = 0xA0 - e.timer2 * 2;
    const Shade s{grey, grey, grey};
    light(fb, effect_picture_piece(EMBERS + e.cycle), {double(x), double(x + WIDE), double(y), double(y + WIDE), 0, WIDE, 0, WIDE}, s, s,
          rgb(60, 25, 10));
  }
}

// The shield opens from a point to 10 x 80 px before him in ten frames and
// dims away in sixteen.
void draw_shield(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  const int open = e.step_s == 1 ? e.timer2 : 10;
  const int grey = e.step_s == 3 ? FULL - 8 * e.timer2 : FULL;
  if (open <= 0 || grey <= 0) return;
  const double x = fx_floor(e.x) + (e.flip ? 0x16 : -0x16) - cam_x, y = fx_floor(e.y) - 4 - cam_y;
  const Shade s{grey, grey, grey};
  light(fb, effect_picture_piece(SHIELD), {x - open / 2.0, x + open / 2.0, y - open * 4, y + open * 4, 0, 24, 0, 63}, s, s,
        rgb(110, 150, 200));
}

// The fire he ends in, by the frames since he faded (timer2). His outline
// glows in his place (while he still fades, ever brighter) and closes to a
// line, light spilling off both its sides; round it turns a ring of flame,
// rising; at 140 the ring shoots up, closing in; at 180 only sparks are left.
constexpr int NARROWS = 8, GATHERS = 80, THINS = 140, SPARKS = 180;

void draw_outline(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  constexpr int WIDE = 40, HIGH = 56;
  const int t = e.timer2;
  const Framebuffer* pic = stage_picture_piece("lord_light", 0x160, 1);
  const double left = fx_floor(e.x) - (e.flip ? 0x1A : 0x0D) - cam_x, top = fx_floor(e.y) - 0x10 - cam_y;
  auto column = [&](int px) { return e.flip ? WIDE - px : px; };  // the picture's column under it
  const uint32_t flat = rgb(220, 110, 40);
  const int spilt = std::clamp(t / NARROWS, 0, 6);                              // six steps outward,
  const int shut = t < GATHERS ? 0 : std::min(15, (t - GATHERS) / 4 + 1);        // fifteen inward,
  const int thin = t < THINS ? 0 : std::min(4, (t - THINS) / 2 + 1);             // and four more
  const int in = spilt + shut;
  const int lit = e.opacity > 0 ? FULL - e.opacity : FULL;
  const Shade s{lit, lit, lit};
  if (WIDE - 2 * in > 0)
    light(fb, pic, {left + in, left + WIDE - in, top, top + HIGH, column(in), column(WIDE - in), 0, HIGH}, s, s, flat,
          e.opacity > 0 ? QUAD_ADD : QUAD_OVER);
  if (!spilt) return;
  // The spill: dim and drawn up at the outside, bright along the middle.
  const Shade dim{0x20, 0x20, 0x20}, bright{};
  const double lift = spilt * 3, sag = spilt;
  for (const bool right : {false, true}) {
    const int outer = shut + thin, inner = shut + spilt;
    const double xo = right ? left + WIDE - outer : left + outer, xi = right ? left + WIDE - inner : left + inner;
    const int uo = right ? column(WIDE - outer) : column(outer), ui = right ? column(WIDE - inner) : column(inner);
    const Corner q[4] = {{xo, top - lift, uo, 0, dim.r, dim.g, dim.b},
                         {xi, top, ui, 0, bright.r, bright.g, bright.b},
                         {xo, top + HIGH - sag, uo, HIGH, dim.r, dim.g, dim.b},
                         {xi, top + HIGH, ui, HIGH, bright.r, bright.g, bright.b}};
    shade_quad(fb, pic, q, QUAD_ADD, pic ? 0 : flat);
  }
}

void draw_ring(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y, bool front) {
  constexpr int SIDES = 8, FAR = 0x400, ROUND = 0x1000;
  const int t = e.timer2;
  const double radius = 32 - std::max(0, t - 52) / 4;
  const double height = std::min(t * 2, 104) + std::max(0, t - THINS) * 8;
  const double x = fx_floor(e.x) + (e.flip ? -5 : 8) - cam_x, y = fx_floor(e.y) + 0x29 - cam_y;
  const Framebuffer* pic = flame_picture();
  const int shown = std::min(t + 1, 46);  // of the flame's picture
  const bool turned = t / 3 % 2;
  struct Edge { double x, foot, head, z; Shade low, high; };
  auto edge = [&](int i) {
    const int angle = (i * ROUND / SIDES + t * 4) & (ROUND - 1);
    const double toward = icos(angle) / 4096.0, z = -radius * toward, near = FAR / (FAR + z);
    auto lit = [](double l) {  // a dim glow all round, a light from the front
      l = std::max(0.0, l);
      return Shade{int(0x80 * (0.125 + l)), int(0x60 * (0.125 + l / 2)), int(0x60 * (0.125 + l))};
    };
    return Edge{x - radius * isin(angle) / 4096.0 * near, y, y - height * near, z, lit(toward), lit(toward / 2)};
  };
  for (int i = 0; i < SIDES; ++i) {
    const Edge a = edge(i), b = edge(i + 1);
    if ((a.z + b.z < 0) != front) continue;
    const int ua = turned ? 12 : 2, ub = turned ? 2 : 12;
    const Corner q[4] = {{a.x, a.head, ua, 0, a.high.r, a.high.g, a.high.b},
                         {b.x, b.head, ub, 0, b.high.r, b.high.g, b.high.b},
                         {a.x, a.foot, ua, shown, a.low.r, a.low.g, a.low.b},
                         {b.x, b.foot, ub, shown, b.low.r, b.low.g, b.low.b}};
    shade_quad(fb, pic, q, QUAD_ADD, pic ? 0 : rgb(200, 100, 40));
  }
}

void draw_sparks(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  const int t = e.timer2 - SPARKS;
  const int x = fx_floor(e.x) + (e.flip ? -5 : 8) - cam_x, y = fx_floor(e.y) + 0x29 - cam_y;
  uint32_t roll = 0x2545F491u ^ uint32_t(fx_floor(e.x));
  auto chance = [&](int n) { roll = roll * 1103515245u + 12345u; return int(roll >> 16) % n; };
  for (int i = 0; i < 20; ++i) {
    const int sx = x + chance(4) - 2, rise = chance(64), slow = chance(8) + 1, sy = y - 0x48 + rise - t / slow;
    if (sx < 0 || sy < 0 || sx >= fb.width() || sy >= fb.height()) continue;
    const uint32_t was = fb.get(sx, sy);
    fb.put(sx, sy, rgb(std::min(255, red(was) + std::max(0, 0xE0 - t * 2)), std::min(255, green(was) + std::max(0, 0xA0 - t * 2)),
                       std::min(255, blue(was) + std::max(0, 0x88 - t * 2))));
  }
}

}  // namespace

void draw_armor_lord_fire(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  constexpr int RAISES = 7, FADES = 9;  // his steps
  if (e.kind == EnemyKind::ArmorLordFlame) return draw_column(fb, e, cam_x, cam_y);
  if (e.step == RAISES && e.step_s >= 1 && e.pose > 1) return draw_shield(fb, e, cam_x, cam_y);
  if (e.step != FADES) return;
  if (e.opacity > 0) return draw_outline(fb, e, cam_x, cam_y);
  if (e.timer2 >= SPARKS) return draw_sparks(fb, e, cam_x, cam_y);
  draw_ring(fb, e, cam_x, cam_y, false);
  draw_outline(fb, e, cam_x, cam_y);
  draw_ring(fb, e, cam_x, cam_y, true);
}

}  // namespace rq
