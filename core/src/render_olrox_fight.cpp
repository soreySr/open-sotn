// Drawing Olrox's fight (olrox_fight.h) where it is more than plain
// pictures: his bolt and pillars of fire, how he changes, and the demon he
// becomes, whose body is flat pieces turned and stretched on his joints
// (olrox_figure.cpp). The pictures are cut from the room's own pages
// (sprites.json, bo0's rects); plain colours stand in for them.
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>

#include "olrox_fight.h"
#include "render.h"
#include "render_quad.h"
#include "requiem/game_tables.h"
#include "requiem/sprites.h"
#include "requiem/trig.h"

namespace rq {

extern const SpriteBank* g_sprite_bank;
extern std::string g_sprite_stage;

namespace {

using olrox::Demon;
using olrox::Panel;

constexpr int SKIN = 0x20B, FAR_SKIN = 0x218, BONES = 0x219;

const GameTable<int16_t> kMorphFrom("olrox.morph_from", 142);
const GameTable<int16_t> kMorphTo("olrox.morph_to", 142);
const GameTable<uint8_t> kMorphMan("olrox.morph_man", 104);
const GameTable<uint8_t> kMorphDemon("olrox.morph_demon", 156);

void tint(Corner& c, int r, int g, int b) { c.r = r; c.g = g; c.b = b; }

void add_light(Framebuffer& fb, int x, int y, int r, int g, int b) {
  if (x < 0 || y < 0 || x >= fb.width() || y >= fb.height()) return;
  const uint32_t was = fb.get(x, y);
  const auto up = [](int v, int d) { return uint8_t(std::min(255, v + d)); };
  fb.put(x, y, rgb(up(red(was), r), up(green(was), g), up(blue(was), b)));
}

// Untextured, its corners' colours added to what is there.
void light(Framebuffer& fb, const Corner (&q)[4]) { shade_quad(fb, nullptr, q, QUAD_ADD); }

// ---- The man's spells ----

void draw_skull_glow(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  const SpriteSet* set = sprite_set_of(e);
  if (!set || !set->has_frame(e.turn)) return;
  SpriteDraw d;
  d.palette = e.palette;
  d.flip = e.flip;
  d.blend = blend_mode::ADD;
  d.opacity = e.opacity;
  draw_sprite(fb, g_sprite_bank->palettes, *set, e.turn, fx_floor(e.x) - cam_x, fx_floor(e.y) - cam_y, d);
}

void draw_bolt(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  if (!e.step) return;
  constexpr int kHigh = 16;
  const Framebuffer* pic = stage_picture_piece("bolt", 0x212, 1);
  // Dark at the end that is where it is, bright at the point far ahead.
  const int tail = fx_floor(e.x) - cam_x, head = tail + (e.flip ? -e.sub : e.sub), top = fx_floor(e.y) - cam_y - kHigh / 2;
  Corner q[4];
  for (int k = 0; k < 4; ++k) {
    q[k].x = k & 1 ? head : tail;
    q[k].y = top + (k & 2 ? kHigh : 0);
    q[k].u = k & 1 ? 47 : 0;
    q[k].v = k & 2 ? kHigh - 1 : 0;
    q[k].r = q[k].g = q[k].b = k & 1 ? 0xA0 : 0;
  }
  shade_quad(fb, pic, q, QUAD_ADD, pic ? 0 : rgb(190, 150, 255));
}

// The air over a spark is drawn apart: the 24 columns either side of it are
// squeezed outward, and up from the floor.
void draw_split(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  constexpr int kSide = 24;
  const int middle = fx_floor(e.x) - cam_x, foot = std::clamp(fx_floor(e.y) - cam_y, 1, fb.height()), open = std::min(e.sub, kSide - 1);
  std::vector<uint32_t> was(size_t(foot) * kSide * 2);
  const auto at = [&](int x, int y) -> uint32_t& { return was[size_t(y) * kSide * 2 + size_t(x)]; };
  for (int y = 0; y < foot; ++y)
    for (int x = 0; x < kSide * 2; ++x) at(x, y) = fb.get(std::clamp(middle - kSide + x, 0, fb.width() - 1), y);
  for (int y = 0; y < foot; ++y) {
    const int from_y = std::min(foot - 1, (y + 2 * open) * foot / (foot + 2 * open));
    for (int x = 0; x < kSide - open; ++x) {
      const int from_x = x * kSide / (kSide - open);
      if (middle - kSide + x >= 0) fb.put(middle - kSide + x, y, at(from_x, from_y));
      if (middle + kSide - 1 - x < fb.width()) fb.put(middle + kSide - 1 - x, y, at(kSide * 2 - 1 - from_x, from_y));
    }
    for (int x = middle - open; x < middle + open; ++x) fb.put(x, y, rgb(0, 0, 0));
  }
}

void draw_pillar(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  if (e.step == 3) return draw_split(fb, e, cam_x, cam_y);
  if (e.path.size() < size_t(olrox::RINGS)) return;
  const int middle = fx_floor(e.x) - cam_x, foot = fx_floor(e.y) - cam_y;
  const double wide = e.scale_x / 256.0;
  // The rim swims as it climbs, each side out of step with the other.
  const auto rim = [&](int height, int side) {
    return middle + (side ? 1 : -1) * (24 + 4 * icos(height * 24 + side * 0x800) / 4096.0) * wide;
  };
  for (int n = 0; n + 1 < olrox::RINGS; ++n) {
    const int top = e.path[size_t(n)], bottom = std::max(0, e.path[size_t(n) + 1]);
    if (top <= bottom) continue;
    const bool last = n == olrox::RINGS - 2;
    const Framebuffer* pic = stage_picture_piece("pillar", 0x214, last ? 1 : n % 5 + 1);
    const double shown = double(top - bottom) / std::max(1, top - e.path[size_t(n) + 1]);  // the rest is under the floor
    Corner q[4];
    for (int k = 0; k < 4; ++k) {
      const int height = k & 2 ? bottom : top;
      q[k].x = rim(height, k & 1);
      q[k].y = foot - height;
      q[k].u = k & 1 ? 47 : 0;
      const int down = k & 2 ? int(30 * shown) : 0;
      q[k].v = last ? 30 - down : down;
    }
    shade_quad(fb, pic, q, QUAD_HALF, pic ? 0 : rgb(230, 120, 40));
  }
}

// ---- The demon ----

const Framebuffer* page_of(const Demon& d, const Enemy& e, bool far_side) {
  if (d.bones) return stage_picture_piece("demon_bones", BONES, 1);
  if (e.palette & 0x8000) return stage_picture_piece("demon", e.palette & 0xFFF, 1);  // struck
  return stage_picture_piece("demon", far_side ? FAR_SKIN : SKIN, 1);
}

void lay_panel(Framebuffer& fb, const Panel& p, const Framebuffer* pic, int cam_x, int cam_y, uint32_t flat) {
  Corner q[4];
  for (size_t k = 0; k < 4; ++k) {
    q[k].x = p.x[k] - cam_x;
    q[k].y = p.y[k] - cam_y;
    q[k].u = p.u[k];
    q[k].v = p.v[k];
  }
  shade_quad(fb, pic, q, QUAD_OVER, pic ? 0 : flat);
}

// One bit of noise for each piece, the same every frame.
int scatter(int n) { return int((uint32_t(n) * 2654435761u) >> 20) & 0xFFF; }

// The burning skin: each piece in 4 x 4, that come loose one by one, rise
// and are gone.
void draw_skin(Framebuffer& fb, const std::vector<Panel>& panels, int burnt, int cam_x, int cam_y) {
  constexpr int kGrid = 4, kLast = 0xA0, kRises = 0x28;
  const Framebuffer* pic = stage_picture_piece("demon", SKIN, 1);
  for (size_t n = 0; n < panels.size(); ++n) {
    const Panel& p = panels[n];
    const auto at = [&](const auto& c, double u, double v) {
      return (c[0] * (1 - u) + c[1] * u) * (1 - v) + (c[2] * (1 - u) + c[3] * u) * v;
    };
    for (int cell = 0; cell < kGrid * kGrid; ++cell) {
      const int loose = burnt - scatter(int(n) * kGrid * kGrid + cell + 1) % kLast;
      if (loose >= kRises) continue;
      const double rise = loose > 0 ? loose * loose / 32.0 : 0;
      Corner q[4];
      for (int k = 0; k < 4; ++k) {
        const double u = double(cell % kGrid + (k & 1)) / kGrid, v = double(cell / kGrid + (k >> 1)) / kGrid;
        q[k].x = at(p.x, u, v) - cam_x;
        q[k].y = at(p.y, u, v) - cam_y - rise;
        q[k].u = int(at(p.u, u, v));
        q[k].v = int(at(p.v, u, v));
        if (loose > 0) q[k].r = q[k].g = q[k].b = 0x80 * (kRises - loose) / kRises;
      }
      shade_quad(fb, pic, q, loose > 0 ? QUAD_ADD : QUAD_OVER, pic ? 0 : rgb(90, 130, 80));
    }
  }
}

void draw_piece(Framebuffer& fb, const Demon& d, const Enemy& e, int frame, int x, int y, int turn, int size, int palette) {
  const SpriteSet* set = g_sprite_bank ? g_sprite_bank->find(g_sprite_stage + (d.bones ? "_ovl70" : "_ovl7")) : nullptr;
  if (!set) {
    const int half = 8 * size / 0x100;
    fb.fill_rect(x - half, y - half, half * 2, half * 2, d.bones ? rgb(210, 210, 190) : rgb(110, 160, 90));
    return;
  }
  SpriteDraw s;
  s.palette = d.bones ? 0x8000 | BONES : palette;
  s.flip = e.flip;
  s.rotate = turn;
  s.scale_x = s.scale_y = size;
  draw_sprite(fb, g_sprite_bank->palettes, *set, frame, x, y, s);
}

void draw_figure(Framebuffer& fb, const Demon& d, const Enemy& e, int cam_x, int cam_y) {
  std::vector<Panel> panels = olrox::demon_panels(d, e);
  std::stable_sort(panels.begin(), panels.end(), [](const Panel& a, const Panel& b) { return a.z < b.z; });
  size_t next = 0;
  const auto up_to = [&](int z) {
    for (; next < panels.size() && panels[next].z <= z; ++next)
      lay_panel(fb, panels[next], page_of(d, e, panels[next].far_side), cam_x, cam_y,
                d.bones ? rgb(200, 200, 180) : panels[next].far_side ? rgb(60, 90, 60) : rgb(90, 130, 80));
  };
  const auto hand = [&](int n) {
    const olrox::Arm& a = d.arm[n];
    if (a.size > 0) draw_piece(fb, d, e, a.hand, a.hand_x - cam_x, a.hand_y - cam_y, olrox::hand_turn(d, n), a.size, a.palette ? 0x8000 | a.palette : SKIN);
  };
  const auto head = [&] { draw_piece(fb, d, e, d.head_frame, d.head_x - cam_x, d.head_y - cam_y, d.head_turn, 0x100, e.palette); };
  hand(0);
  up_to(-2);
  if (d.torso != 2) head();
  up_to(0);
  if (d.torso == 2) head();
  up_to(2);
  hand(1);
  up_to(3);
  if (d.skin && d.bones == 1) draw_skin(fb, panels, d.skin, cam_x, cam_y);
}

// His bones fly apart one after another, in the light they end in.
void draw_end(Framebuffer& fb, const Demon& d, const Enemy& e, int cam_x, int cam_y) {
  if (d.bones == 2) {
    const std::vector<Panel> panels = olrox::demon_panels(d, e);
    for (size_t n = 0; n < panels.size(); ++n) {
      Panel p = panels[n];
      const int gone = d.skin - int(n) * 4;
      if (gone > 0) {
        const int way = scatter(int(n) + 7);
        for (size_t k = 0; k < 4; ++k) {
          p.x[k] += gone * 2.0 * icos(way) / 4096;
          p.y[k] += gone * 2.0 * isin(way) / 4096 - gone;
        }
      }
      lay_panel(fb, p, page_of(d, e, false), cam_x, cam_y, rgb(200, 200, 180));
    }
    if (d.skin < 0x50) draw_piece(fb, d, e, d.head_frame, d.head_x - cam_x, d.head_y - cam_y, d.head_turn, 0x100, 0);
  }
  if (d.column <= 0) return;
  const int middle = fx_floor(e.x) - cam_x;
  fb.fill_rect(middle - d.column, 0, d.column * 2, fb.height(), rgb(255, 255, 255));
}

// ---- The change ----

void draw_morph(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  if (!e.step || !kMorphFrom.loaded() || !kMorphTo.loaded() || !kMorphMan.loaded() || !kMorphDemon.loaded()) return;
  constexpr int kSide = olrox::MORPH_SIDE, kMiddle = 0x40, kFoot = 0x70, kManX = 0x10, kManFoot = 0x27;
  Framebuffer both(kSide, kSide), demon(kSide, kSide);
  both.clear(0);
  demon.clear(0);
  Enemy body;
  body.x = fx_from_int(kMiddle);
  body.y = fx_from_int(kFoot - 4 + 0x160);  // the room's floor, where his feet know it
  body.palette = SKIN;
  const Demon d = olrox::first_stance(body);
  draw_figure(demon, d, body, 0, 0x160);
  const Framebuffer* man = stage_picture_piece("man", 0x209, 1);

  const auto spot = [&](int n, Corner& q) {
    const double way = double(std::min(e.alpha, olrox::MORPH_FRAMES)) / olrox::MORPH_FRAMES;
    const double x0 = kMorphFrom[size_t(n) * 2] - kManX, y0 = kMorphFrom[size_t(n) * 2 + 1] - kManFoot;
    const double x1 = kMorphTo[size_t(n) * 2] - kMiddle, y1 = kMorphTo[size_t(n) * 2 + 1] - kFoot;
    q.x = kMiddle + x0 + (x1 - x0) * way;
    q.y = kFoot + y0 + (y1 - y0) * way;
  };
  const auto pieces = [&](const GameTable<uint8_t>& quads, size_t count, const GameTable<int16_t>& where, const Framebuffer* pic, int bright, uint32_t flat) {
    if (bright <= 0) return;
    for (size_t n = 0; n + 3 < count; n += 4) {
      Corner q[4];
      for (size_t k = 0; k < 4; ++k) {
        const int p = std::min<int>(quads[n + k], 70);
        spot(p, q[k]);
        q[k].u = where[size_t(p) * 2];
        q[k].v = where[size_t(p) * 2 + 1];
        q[k].r = q[k].g = q[k].b = bright;
      }
      shade_quad(both, pic, q, QUAD_ADD, pic ? 0 : flat);
    }
  };
  const int left = std::clamp(e.sub + 16, 0, 0x80);
  pieces(kMorphMan, 104, kMorphFrom, man, left, rgb(150, 120, 170));
  pieces(kMorphDemon, 156, kMorphTo, &demon, 0x80 - left, rgb(255, 255, 255));

  const double x0 = e.flip ? 0x44 : -0x3C, x1 = e.flip ? -0x3C : 0x44, out = x1 > x0 ? e.spin : -e.spin;
  Corner q[4];
  for (int k = 0; k < 4; ++k) {
    q[k].x = fx_floor(e.x) - cam_x + (k & 1 ? x1 + out : x0 - out);
    q[k].y = fx_floor(e.y) - cam_y + (k & 2 ? kSide - kFoot : -kFoot - 2 * e.spin);
    q[k].u = k & 1 ? kSide - 1 : 0;
    q[k].v = k & 2 ? kSide - 1 : 0;
  }
  shade_quad(fb, &both, q, QUAD_OVER);
}

// ---- What he burns the hall with ----

void draw_beam(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y, uint32_t timer) {
  if (e.path.size() < 4 || !e.step) return;
  const int floor = olrox::FLOOR - cam_y, from = e.path[0] - cam_x, to = e.path[1] - cam_x, back = e.path[2] - cam_x;
  if (e.alpha)
    for (int y = 0; y < fb.height(); ++y)
      for (int x = 0; x < fb.width(); ++x) add_light(fb, x, y, 0xD0, 0xC0, 0xC0);
  Corner q[4];
  if (e.step <= 3) {
    const int tip_x = e.step == 1 ? fx_floor(e.x) - cam_x : to, tip_y = e.step == 1 ? fx_floor(e.y) - cam_y : floor;
    const int edge = e.step == 1 ? tip_x + 2 : back;
    for (int k = 0; k < 2; ++k) {
      q[k].x = fx_floor(e.aux_x) - cam_x;
      q[k].y = fx_floor(e.aux_y) - cam_y;
      tint(q[k], 0x60, 0x40, 0x40);
      q[2 + k].y = tip_y;
    }
    q[2].x = tip_x;
    tint(q[2], 0x80, 0x80, 0x60);
    q[3].x = std::abs(edge - tip_x) < 2 ? tip_x + 2 : edge;
    tint(q[3], 0x10, 0x10, 0);
    light(fb, q);
  }
  if (e.step >= 2 && e.step <= 4 && from != to) {  // where it has burnt
    const int bright = e.step == 2 && timer % 2 ? 0x40 : 0x80;
    for (int k = 0; k < 4; ++k) {
      q[k].x = k & 1 ? from : to;
      q[k].y = floor - (k & 2 ? 0 : e.path[3]);
      if (k & 2) tint(q[k], bright, bright, 0x30);
      else tint(q[k], 0, 0, 0);
    }
    light(fb, q);
  }
  if (e.step < 5) return;
  // The wall of light: flames a sheet at a time, cyan streaks up through it.
  constexpr int kHigh = 0xC0, kSheets = 6, kSheetSpeed = 16;
  const int left = std::min(from, to), right = std::max(from, to);
  const Framebuffer* flame = stage_picture_piece("beam_flame", 0x194, 1);
  for (int n = 0; n < kSheets; ++n) {
    const int high = (e.sub * kSheetSpeed + n * kHigh / kSheets) % kHigh;
    if (e.sub * kSheetSpeed < high) continue;
    for (int k = 0; k < 4; ++k) {
      q[k].x = k & 1 ? right : left;
      q[k].y = floor - (k & 2 ? 0 : high);
      q[k].u = k & 1 ? 31 : 0;
      q[k].v = k & 2 ? 31 : 0;
      q[k].r = q[k].g = q[k].b = 0x38;
    }
    shade_quad(fb, flame, q, QUAD_ADD, flame ? 0 : rgb(60, 120, 140));
  }
  for (int n = 0; n < 16; ++n) {
    const int key = scatter(n + e.sub / 16 * 16), x = left + key % std::max(1, right - left);
    const int up = (e.sub * (16 + key % 16) + n * 37) % (kHigh + 32);
    for (int y = std::max(up - 40, 0); y < std::min(up, kHigh); ++y) add_light(fb, x, floor - y, 0, 0x90, 0x90);
  }
}

void draw_trail(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  constexpr int kBehind = 24, kHalfLong = 17, kHalfWide = 8;
  if (!e.step) return;
  const double speed = std::max(1.0, std::hypot(double(e.vx), double(e.vy))), dx = e.vx / speed, dy = e.vy / speed;
  const Framebuffer* pic = stage_picture_piece("fire_trail", 0x16D, 1);
  Corner q[4];
  for (int k = 0; k < 4; ++k) {
    const double along = -kBehind + (k & 1 ? kHalfLong : -kHalfLong), wide = k & 2 ? kHalfWide : -kHalfWide;
    q[k].x = fx_floor(e.x) - cam_x + dx * along - dy * wide;
    q[k].y = fx_floor(e.y) - cam_y + dy * along + dx * wide;
    q[k].u = k & 1 ? 31 : 0;
    q[k].v = (k & 2 ? 15 : 0) + e.sub % 32;
    q[k].r = q[k].g = q[k].b = k & 1 ? 0x80 : 0;
  }
  shade_quad(fb, pic, q, QUAD_ADD, pic ? 0 : rgb(230, 130, 50));
}

}  // namespace

bool draw_olrox_special(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  switch (e.kind) {
    case EnemyKind::OlroxSkull: draw_skull_glow(fb, e, cam_x, cam_y); return false;
    case EnemyKind::OlroxBolt: draw_bolt(fb, e, cam_x, cam_y); return true;
    case EnemyKind::OlroxPillar: draw_pillar(fb, e, cam_x, cam_y); return false;
    case EnemyKind::OlroxMorph: draw_morph(fb, e, cam_x, cam_y); return true;
    case EnemyKind::OlroxDemonPart: case EnemyKind::OlroxHand: return true;  // boxes: he is drawn as one
    case EnemyKind::OlroxDemon: {
      if (e.path.size() < olrox::DEMON_INTS) return true;
      const Demon d = olrox::demon_of(e);
      if (d.bones < 2) draw_figure(fb, d, e, cam_x, cam_y);
      else if (d.column <= 0) draw_figure(fb, d, e, cam_x, cam_y);
      else draw_end(fb, d, e, cam_x, cam_y);
      return true;
    }
    case EnemyKind::OlroxBeam: draw_beam(fb, e, cam_x, cam_y, uint32_t(e.timer)); return true;
    case EnemyKind::OlroxFire: draw_trail(fb, e, cam_x, cam_y); return false;
    case EnemyKind::OlroxDrool:
      for (int k = 0; k <= e.sub; ++k) add_light(fb, fx_floor(e.x) - cam_x, fx_floor(e.y) + k - cam_y, 0x60 - 0x60 * k / 10, 0x80 - 0x60 * k / 10, 0x60 - 0x60 * k / 10);
      return true;
    default: return false;
  }
}

}  // namespace rq
