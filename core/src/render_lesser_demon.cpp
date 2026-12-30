// The Lesser Demon's fight's own drawing (lesser_demon.cpp keeps the points
// in each entity's path): the spit's wind-up sparks, the punch's flash, the
// blast's charge glow, the summoning beam, the poison column, the blast's
// streak and lightning, and the Mudman's mound. Pictures are cut from the
// stage's texture pages (sprites.json, lib rects "poison", "punch", "mud",
// "demon_glow"); without them each is a flat colour of the same shape.
#include <algorithm>
#include <cmath>
#include <map>
#include <string>

#include "render.h"
#include "render_quad.h"
#include "requiem/game_tables.h"
#include "requiem/lesser_demon.h"
#include "requiem/sprites.h"
#include "requiem/trig.h"

namespace rq {

extern const SpriteBank* g_sprite_bank;
extern std::string g_sprite_stage;

namespace {

const GameTable<uint8_t> kBeamColours("demon.beam_colours", 21);

// A rect picture of the stage (<stage>_<name>, frame n), in its own palette.
const Framebuffer* rect_picture(const char* name, int frame) {
  static std::map<std::pair<uint32_t, int>, Framebuffer> made;
  const SpriteSet* set = g_sprite_bank ? g_sprite_bank->find(g_sprite_stage + "_" + name) : nullptr;
  if (!set || !set->has_frame(frame)) return nullptr;
  auto it = made.find({set->id, frame});
  if (it == made.end()) {
    const SpriteSet::Part& part = set->frames[size_t(frame)].front();
    Framebuffer p(part.w, part.h);
    p.clear(0);
    draw_sprite(p, g_sprite_bank->palettes, *set, frame, 0, 0, SpriteDraw{});
    it = made.emplace(std::make_pair(set->id, frame), std::move(p)).first;
  }
  return &it->second;
}

uint8_t clamp8(int v) { return uint8_t(std::clamp(v, 0, 255)); }

void add_px(Framebuffer& fb, int x, int y, int r, int g, int b) {
  if (x < 0 || y < 0 || x >= fb.width() || y >= fb.height()) return;
  const uint32_t was = fb.get(x, y);
  fb.put(x, y, rgb(clamp8(red(was) + r), clamp8(green(was) + g), clamp8(blue(was) + b)));
}

// A line shaded from one end's colour to the other's, added in.
void add_line(Framebuffer& fb, double x0, double y0, double x1, double y1, const int* c0, const int* c1) {
  const int steps = std::max(1, int(std::max(std::abs(x1 - x0), std::abs(y1 - y0))));
  for (int k = 0; k <= steps; ++k) {
    const double t = double(k) / steps;
    add_px(fb, int(std::floor(x0 + (x1 - x0) * t)), int(std::floor(y0 + (y1 - y0) * t)),
           int(c0[0] + (c1[0] - c0[0]) * t), int(c0[1] + (c1[1] - c0[1]) * t), int(c0[2] + (c1[2] - c0[2]) * t));
  }
}

// The demon's spit wind-up: 2 x 2 red sparks (every other frame).
void draw_sparks(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  if (e.path.size() < 2 || !e.path[1]) return;
  const int red_ = e.path[0];
  for (size_t k = 2; k + 4 <= e.path.size(); k += 4) {
    const int x = (e.path[k] >> 16) - cam_x, y = (e.path[k + 1] >> 16) - cam_y;
    for (int dy = 0; dy < 2; ++dy)
      for (int dx = 0; dx < 2; ++dx) add_px(fb, x + dx, y + dy, red_, 0, 0);
  }
}

// The punch's flash: its picture (mirrored as it faces) about its fist.
void draw_punch_flash(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  if (e.path.size() != 6) return;
  const int* s = e.path.data();
  const double cx = s[0] - cam_x, cy = s[1] - cam_y, hw = s[2] / 2, hh = s[3] / 2;
  const int u0 = e.flip ? 47 : 0, u1 = e.flip ? 0 : 47;
  Corner q[4] = {{cx - hw, cy - hh, u0, 0}, {cx + hw, cy - hh, u1, 0}, {cx - hw, cy + hh, u0, 15}, {cx + hw, cy + hh, u1, 15}};
  for (Corner& k : q) k.r = k.g = k.b = std::max(0, s[4]);
  shade_quad(fb, rect_picture("punch", s[5] ? 2 : 1), q, true, rgb(255, 200, 160));
}

// The blast's charge: a turning glow, 16 px across at full size.
void draw_charge(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  if (e.path.size() != 4) return;
  const int* s = e.path.data();
  const double half = 8.0 * s[3] / 0x1000, cx = s[0] - cam_x, cy = s[1] - cam_y;
  const double c = icos(s[2]) / 4096.0, sn = isin(s[2]) / 4096.0;
  const double off[4][2] = {{-half, -half}, {half, -half}, {-half, half}, {half, half}};
  const int uv[4][2] = {{0, 0}, {31, 0}, {0, 31}, {31, 31}};
  Corner q[4];
  for (int k = 0; k < 4; ++k)
    q[k] = {cx + off[k][0] * c - off[k][1] * sn, cy + off[k][0] * sn + off[k][1] * c, uv[k][0], uv[k][1]};
  shade_quad(fb, rect_picture("demon_glow", 1), q, true, rgb(120, 170, 255));
}

// The summoning beam's pieces, in front (front true) or behind it.
void draw_beam(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y, bool front) {
  if (!kBeamColours.loaded()) return;
  constexpr int N = 10;
  for (size_t k = 0; k + N <= e.path.size(); k += N) {
    const int* p = &e.path[k];
    if (bool(p[7]) != front) continue;
    const int top = std::clamp(p[6] - 1, 0, 6) * 3, bottom = std::clamp(p[6], 0, 6) * 3, fade = p[9] * 5;
    auto colour = [&](Corner& c, int at) {
      c.r = std::max(0, kBeamColours[size_t(at)] + 0x20 - fade);
      c.g = std::max(0, kBeamColours[size_t(at + 1)] + 0x20 - fade);
      c.b = std::max(0, kBeamColours[size_t(at + 2)] + 0x20 - fade);
    };
    const double x0 = p[0] - cam_x, x1 = p[1] - cam_x;
    Corner q[4] = {{x0, double(p[2] - cam_y)}, {x1, double(p[3] - cam_y)}, {x0, double(p[4] - cam_y)}, {x1, double(p[5] - cam_y)}};
    colour(q[0], top);
    colour(q[1], top);
    colour(q[2], bottom);
    colour(q[3], bottom);
    shade_quad(fb, nullptr, q, true, rgb(0x80, 0x80, 0x80));
  }
}

// The poison column over the spit's splash.
void draw_poison(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  if (e.path.size() != 6 || !e.path[5]) return;
  const int* s = e.path.data();
  const double x0 = s[0] - cam_x, x1 = s[1] - cam_x, top = s[2] - cam_y, bottom = s[3] - cam_y;
  const int vb = std::max(0, s[4] - 0xC8);
  Corner q[4] = {{x0, top, 0, 0}, {x1, top, 23, 0}, {x0, bottom, 0, vb}, {x1, bottom, 23, vb}};
  shade_quad(fb, rect_picture("poison", 1), q, true, rgb(90, 200, 60));
}

// The blast's streak (a diamond from its lead back to its tail) and its
// lightning.
void draw_blast(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  if (e.path.size() < 2) return;
  const double x = fx_floor(e.x) - cam_x, y = e.path[1] - cam_y;
  const double lead = x + (e.flip ? 16 : -16), tail = e.path[0] - cam_x;
  const double right = e.flip ? lead : tail, left = e.flip ? tail : lead;
  Corner q[4] = {{x, y + 14, 0, 0}, {right, y, 31, 0}, {left, y, 0, 31}, {x, y - 14, 31, 31}};
  q[0].r = q[0].g = q[0].b = q[3].r = q[3].g = q[3].b = 0x60;
  const int lit = 0xC0, dim = 0x10;
  q[1].r = q[1].g = q[1].b = e.flip ? lit : dim;
  q[2].r = q[2].g = q[2].b = e.flip ? dim : lit;
  shade_quad(fb, rect_picture("demon_glow", 1), q, true, rgb(120, 170, 255));
  constexpr int A = 16;
  for (size_t k = 2; k + A <= e.path.size(); k += A) {
    const int* a = &e.path[k];
    if (!a[9] || a[7] == 0) continue;
    add_line(fb, a[0] / 65536.0 - cam_x, a[1] / 65536.0 - cam_y, a[2] / 65536.0 - cam_x, a[3] / 65536.0 - cam_y, a + 10,
             a + 13);
  }
}

// The Mudman's mound of mud, darker at its foot.
void draw_mound(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  if (e.path.size() != 11 || !e.path[10]) return;
  const int* m = e.path.data();
  Corner q[4] = {{double(m[0] - cam_x), double(m[4] - cam_y), 0, 0}, {double(m[1] - cam_x), double(m[5] - cam_y), 32, 0},
                 {double(m[2] - cam_x), double(m[6] - cam_y), 0, 40}, {double(m[3] - cam_x), double(m[7] - cam_y), 32, 40}};
  for (int k = 0; k < 4; ++k) q[k].r = q[k].g = q[k].b = k < 2 ? m[8] : m[9];
  shade_quad(fb, rect_picture("mud", 1), q, false, rgb(110, 80, 50));
}

}  // namespace

// See render_quad.h.
void shade_quad(Framebuffer& fb, const Framebuffer* pic, const Corner (&q)[4], int blend, uint32_t flat) {
  // Which side of the line from one corner to another a point lies on. The
  // line is always taken the same way round, so whichever triangle or quad
  // shares it gets the same number to the last bit: a pixel right on it can't
  // round to the far side for both and be left out (a line of dots).
  const auto side = [](const Corner& from, const Corner& to, double x, double y) {
    const bool turned = to.x < from.x || (to.x == from.x && to.y < from.y);
    const Corner &s = turned ? to : from, &e = turned ? from : to;
    const double d = (e.x - s.x) * (y - s.y) - (e.y - s.y) * (x - s.x);
    return turned ? -d : d;
  };
  auto tri = [&](int a, int b, int c, bool seam) {  // seam: the edge a-c is another triangle's already
    const double area = (q[b].x - q[a].x) * (q[c].y - q[a].y) - (q[c].x - q[a].x) * (q[b].y - q[a].y);
    if (area == 0) return;
    const double way = area < 0 ? -1 : 1;
    const int x0 = std::max(0, int(std::floor(std::min({q[a].x, q[b].x, q[c].x}))));
    const int x1 = std::min(fb.width() - 1, int(std::ceil(std::max({q[a].x, q[b].x, q[c].x}))));
    const int y0 = std::max(0, int(std::floor(std::min({q[a].y, q[b].y, q[c].y}))));
    const int y1 = std::min(fb.height() - 1, int(std::ceil(std::max({q[a].y, q[b].y, q[c].y}))));
    for (int y = y0; y <= y1; ++y)
      for (int x = x0; x <= x1; ++x) {
        const double cx = x + 0.5, cy = y + 0.5;
        const double by_b = way * side(q[c], q[a], cx, cy);
        if (by_b < 0 || (seam && by_b == 0) || way * side(q[b], q[c], cx, cy) < 0 || way * side(q[a], q[b], cx, cy) < 0) continue;
        const double wb = ((cx - q[a].x) * (q[c].y - q[a].y) - (q[c].x - q[a].x) * (cy - q[a].y)) / area;
        const double wc = ((q[b].x - q[a].x) * (cy - q[a].y) - (cx - q[a].x) * (q[b].y - q[a].y)) / area;
        const double wa = 1 - wb - wc;
        constexpr double kHair = 1e-6;  // an even shade stays itself all over, not one less here and there
        const int sr = int(wa * q[a].r + wb * q[b].r + wc * q[c].r + kHair);
        const int sg = int(wa * q[a].g + wb * q[b].g + wc * q[c].g + kHair);
        const int sb = int(wa * q[a].b + wb * q[b].b + wc * q[c].b + kHair);
        int r = sr, g = sg, bl = sb;
        if (pic) {
          const int tu = std::clamp(int(wa * q[a].u + wb * q[b].u + wc * q[c].u), 0, pic->width() - 1);
          const int tv = std::clamp(int(wa * q[a].v + wb * q[b].v + wc * q[c].v), 0, pic->height() - 1);
          const uint32_t t = pic->get(tu, tv);
          if (!(t >> 24)) continue;
          r = red(t) * sr / 0x80;
          g = green(t) * sg / 0x80;
          bl = blue(t) * sb / 0x80;
        } else if (flat) {
          r = red(flat) * sr / 0x80;
          g = green(flat) * sg / 0x80;
          bl = blue(flat) * sb / 0x80;
        }
        if (blend == QUAD_ADD) {
          const uint32_t was = fb.get(x, y);
          fb.put(x, y, rgb(clamp8(red(was) + r), clamp8(green(was) + g), clamp8(blue(was) + bl)));
        } else if (blend == QUAD_SUB) {
          const uint32_t was = fb.get(x, y);
          fb.put(x, y, rgb(clamp8(red(was) - r), clamp8(green(was) - g), clamp8(blue(was) - bl)));
        } else if (blend == QUAD_MIX) {
          const uint32_t was = fb.get(x, y);
          fb.put(x, y, rgb(uint8_t((red(was) + clamp8(r)) / 2), uint8_t((green(was) + clamp8(g)) / 2), uint8_t((blue(was) + clamp8(bl)) / 2)));
        } else if (blend == QUAD_HALF) {
          const uint32_t was = fb.get(x, y);
          fb.put(x, y, rgb(clamp8((red(was) + r) / 2), clamp8((green(was) + g) / 2), clamp8((blue(was) + bl) / 2)));
        } else {
          fb.put(x, y, rgb(clamp8(r), clamp8(g), clamp8(bl)));
        }
      }
  };
  tri(0, 1, 2, false);
  tri(1, 3, 2, true);
}


void draw_lib_fight_extras(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y, bool front) {
  switch (e.kind) {
    case EnemyKind::LesserDemon:
      if (e.step == lib_fight::SUMMON) draw_beam(fb, e, cam_x, cam_y, front);
      if (!front) return;
      if (e.step == lib_fight::SPIT) draw_sparks(fb, e, cam_x, cam_y);
      if (e.step == lib_fight::DIVE) draw_punch_flash(fb, e, cam_x, cam_y);
      if (e.step == lib_fight::BLAST) draw_charge(fb, e, cam_x, cam_y);
      break;
    case EnemyKind::DemonSpit:
      if (front) draw_poison(fb, e, cam_x, cam_y);
      break;
    case EnemyKind::DemonBlast:
      if (front && e.step) draw_blast(fb, e, cam_x, cam_y);
      break;
    case EnemyKind::Mudman:
      if (front) draw_mound(fb, e, cam_x, cam_y);
      break;
    default:
      break;
  }
}

}  // namespace rq
