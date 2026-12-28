// Drawing Richter's fight (richter.h): what the original builds from
// polygons (his axes, the great crosses, the pillar of light, the book and
// its rainbow, the storm, the lightning, the holy flames, the orb's trail
// and shards), his fading copies and colours, the rings and specks of
// light, and the two actors of the scene in the throne room. Pictures from
// the stage's texture pages (sprites.json rects ric_*); plain shapes in
// their place without them.
#include <algorithm>
#include <cstdlib>
#include <string>

#include "render.h"
#include "render_quad.h"
#include "requiem/enemy.h"
#include "requiem/game_tables.h"
#include "requiem/richter.h"
#include "requiem/richter_scene.h"
#include "requiem/sprites.h"
#include "requiem/standin.h"
#include "requiem/trig.h"

namespace rq {

extern const SpriteBank* g_sprite_bank;
extern std::string g_sprite_stage;

namespace {

using namespace ric;

// The great cross: its corners (x, y, z and a filler), four to a face as
// places in that list, and each face's piece of the picture (u, v, w, h,
// palette | how it is turned << 4).
const GameTable<int16_t> kCorners("ric.cross_corners", 192);
const GameTable<int32_t> kFaces("ric.cross_faces", 184);
const GameTable<uint8_t> kSkin("ric.cross_skin", 230);
constexpr int FACES = 46;
constexpr uint32_t kCornersAt = 0x80182A28u;

const RichterFight* g_fight = nullptr;
const RichterScene* g_scene = nullptr;
uint32_t g_frame = 0;

int px(const Enemy& e) { return fx_floor(e.x); }
int py(const Enemy& e) { return fx_floor(e.y); }

Corner at(double x, double y, int r, int g, int b, int u = 0, int v = 0) { return Corner{x, y, u, v, r, g, b}; }

void add_dot(Framebuffer& fb, int x, int y, int r, int g, int b) {
  if (x < 0 || y < 0 || x >= fb.width() || y >= fb.height()) return;
  const uint32_t was = fb.get(x, y);
  fb.put(x, y, rgb(std::min(255, red(was) + r), std::min(255, green(was) + g), std::min(255, blue(was) + b)));
}
void add_line(Framebuffer& fb, int x0, int y0, int x1, int y1, int r, int g, int b, int wide = 1) {
  const int steps = std::max({std::abs(x1 - x0), std::abs(y1 - y0), 1});
  for (int i = 0; i < steps; ++i)
    for (int w = 0; w < wide; ++w)
      add_dot(fb, x0 + (x1 - x0) * i / steps + w, y0 + (y1 - y0) * i / steps, r, g, b);
}
// A ring of light from `inner` to `outer`, bright within, gone at its rim.
void add_ring(Framebuffer& fb, int x, int y, int inner, int outer, int r, int g, int b) {
  constexpr int PIECES = 16;
  for (int i = 0; i < PIECES; ++i) {
    const int a = i * 0x1000 / PIECES, n = (i + 1) * 0x1000 / PIECES;
    const auto spot = [&](int angle, int far, bool lit) {
      return at(x + icos(angle) * double(far) / 4096, y + isin(angle) * double(far) / 4096, lit ? r : 0, lit ? g : 0, lit ? b : 0);
    };
    const Corner q[4] = {spot(a, inner, true), spot(n, inner, true), spot(a, outer, false), spot(n, outer, false)};
    shade_quad(fb, nullptr, q, QUAD_ADD);
  }
}

// A picture turned about its middle.
void draw_turned(Framebuffer& fb, const Framebuffer* pic, int x, int y, int w, int h, int angle, int shade, uint32_t flat, int blend) {
  const int c = icos(angle), s = isin(angle);
  const auto corner = [&](int dx, int dy) {
    return at(x + (dx * c - dy * s) / 4096.0, y + (dx * s + dy * c) / 4096.0, shade, shade, shade, dx > 0 ? w - 1 : 0, dy > 0 ? h - 1 : 0);
  };
  const Corner q[4] = {corner(-w / 2, -h / 2), corner(w / 2, -h / 2), corner(-w / 2, h / 2), corner(w / 2, h / 2)};
  shade_quad(fb, pic, q, blend, flat);
}

void draw_axe(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  if (e.opacity == 0) return;
  const int shimmer = (e.cycle >> 1) & 1;
  const Framebuffer* pic = stage_picture_piece("ric_axe", 0x1AB + shimmer, shimmer + 1);
  if ((e.params & 0xFF) == A_CRASH_AXE && e.step == 2)  // copies behind it on its way out
    for (int k = 4; k > 0; --k) {
      const int turn = e.turn - k * 0x60, far = std::max(0, e.alpha - k * 4);
      draw_turned(fb, pic, fx_floor(e.aux_x) + (icos(turn) * far >> 12) - cam_x, fx_floor(e.aux_y) + (isin(turn) * far >> 12) - cam_y,
                  24, 40, turn + 0xC00, 0x60 - k * 0x14, rgb(90, 90, 120), QUAD_ADD);
    }
  draw_turned(fb, pic, px(e) - cam_x, py(e) - cam_y, 24, 40, e.rotate, 0x80, rgb(150, 160, 190), QUAD_OVER);
}

void draw_cross_trail(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  const SpriteSet* set = sprite_set_of(e);
  if (!set || e.step == 0) return;
  for (int k = 4; k > 0; --k) {
    const size_t i = size_t(k * 4) * 3;
    if (i + 2 >= e.path.size()) continue;
    SpriteDraw d;
    d.palette = 0x81B0;
    d.blend = blend_mode::ADD;
    d.opacity = 0x60 - k * 0x12;
    d.flip = e.flip;
    d.rotate = e.path[i + 2];
    draw_sprite(fb, g_sprite_bank->palettes, *set, 8 + k, e.path[i] - cam_x, e.path[i + 1] - cam_y, d);
  }
}

void draw_great_cross(Framebuffer& fb, const Enemy& e, int cam_x) {
  if (e.step == 0) return;
  // Turned by its climb and leaning a little, seen from 320 px away.
  const int side = -(icos(e.turn) * 0x60 >> 12), deep = (isin(e.turn) * 0x60 >> 12) + 0x180, up = py(e) - 0x80;
  const int turn = e.turn + 0x400;
  constexpr int LEAN = 0x40;
  if (!kCorners.loaded() || !kFaces.loaded()) {
    const int x = px(e) - cam_x + side * 320 / deep, y = 120 + up * 320 / deep;
    fb.fill_rect(x - 6, y - 60, 12, 120, rgb(220, 210, 160));
    fb.fill_rect(x - 36, y - 26, 72, 12, rgb(220, 210, 160));
    return;
  }
  for (int f = 0; f < FACES; ++f) {
    Corner q[4];
    for (int k = 0; k < 4; ++k) {
      const size_t v = (uint32_t(kFaces[size_t(f * 4 + k)]) - kCornersAt) / 8 * 4;
      if (v + 2 >= 192) return;
      const int x = kCorners[v], y = kCorners[v + 1], z = kCorners[v + 2];
      const double lx = (x * icos(LEAN) - y * isin(LEAN)) / 4096.0, ly = (x * isin(LEAN) + y * icos(LEAN)) / 4096.0;
      const double tx = (lx * icos(turn) + z * isin(turn)) / 4096.0, tz = (z * icos(turn) - lx * isin(turn)) / 4096.0;
      const double far = tz + deep;
      q[k].x = px(e) - cam_x + (tx + side) * 320 / far;
      q[k].y = 120 + (ly + up) * 320 / far;
    }
    // Only the faces turned to us (their corners go round).
    if ((q[1].x - q[0].x) * (q[3].y - q[0].y) - (q[3].x - q[0].x) * (q[1].y - q[0].y) <= 0) continue;
    std::swap(q[2], q[3]);  // to rows
    // How the piece lies on the face: mirrored across (1), up and down (2),
    // flipped over its slant (4).
    const size_t s = size_t(f) * 5;
    const int look = kSkin[s + 4] >> 4, w = kSkin[s + 2], h = kSkin[s + 3];
    for (int k = 0; k < 4; ++k) {
      bool right = k & 1, low = k & 2;
      if (look & 4) { const bool was_right = right; right = !low; low = !was_right; }
      if (look & 1) right = !right;
      if (look & 2) low = !low;
      q[k].u = kSkin[s] + (right ? w - 1 : 0);
      q[k].v = kSkin[s + 1] + (low ? h - 1 : 0);
    }
    const int palette = 0x1A0 + (kSkin[s + 4] & 0xF);
    const Framebuffer* pic = stage_picture_piece("ric_great_cross", palette, palette - 0x1AC);
    shade_quad(fb, pic, q, QUAD_OVER, rgb(220, 210, 160));
  }
}

void draw_pillar(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  const Rect b = e.body();
  if (b.empty()) return;
  const int l = b.x - cam_x, r = l + b.w, t = b.y - cam_y, foot = t + b.h, mid = (l + r) / 2;
  const auto half = [&](int x0, int x1, bool lit_right) {
    const int a = lit_right ? 0x50 : 0xFF, z = lit_right ? 0xFF : 0x50;
    const Corner q[4] = {at(x0, t, a, a, a), at(x1, t, z, z, z), at(x0, foot, a, a, a), at(x1, foot, z, z, z)};
    shade_quad(fb, nullptr, q, QUAD_ADD);
  };
  half(l, mid, true);
  half(mid, r, false);
}

void draw_storm(Framebuffer& fb, const Enemy& e) {
  // Sheets of slanting rain, each line's place worked out from the frame.
  const int fade = e.step ? std::max(0, 24 - e.timer) : 24;
  for (int i = 0; i < 24 * 32; ++i) {
    const uint32_t h = uint32_t(i) * 2654435761u;
    const int speed = 10 + int(h >> 28), len = 8 + int((h >> 24) & 7);
    if (e.cycle < i % 24) continue;  // they come in a sheet at a time
    const int y = (int(h >> 8 & 0xFF) + e.cycle * speed) % (fb.height() + 32) - 16;
    const int x = (int((h >> 12) % uint32_t(fb.width() + 64)) + 1024 * 64 - y / 4) % (fb.width() + 64) - 32;
    const int near = i & 1;
    add_line(fb, x, y, x - len / 4, y + len, (near ? 0x3F : 0x1F) * fade / 24, (near ? 0x50 : 0x1F) * fade / 24, (near ? 0x7F : 0x30) * fade / 24);
  }
}

void draw_book(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  const int x = px(e) - cam_x, y = py(e) - cam_y;
  if (e.step < 2 || e.alpha == 0) {
    const Framebuffer* pic = stage_picture_piece("ric_book", 0x17F, 1);
    const int shade = e.step == 2 ? std::max(0, 0x80 - e.timer * 4) : 0x80;
    draw_turned(fb, pic, x, y, 16, 24, 0, shade, rgb(150, 60, 50), QUAD_OVER);
    return;
  }
  // Six pages on a ring that turns to face ahead.
  for (int i = 0; i < 6; ++i) {
    const int a = e.turn + i * 0x1000 / 6;
    const int across = icos(a) * e.alpha >> 12, tall = isin(a) * e.alpha >> 12;
    const int deep = 0x200 + (across * isin(e.spin) >> 12) * (e.flip ? -1 : 1);
    const int sx = x + (across * icos(e.spin) >> 12) * 0x200 / deep, sy = y + tall * 0x200 / deep;
    const Framebuffer* pic = stage_picture_piece("ric_book", 0x1AE, 3);
    draw_turned(fb, pic, sx, sy, 16, 16, a, 0x80, rgb(230, 220, 170), QUAD_OVER);
  }
}

void draw_beam(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  // Bands of the rainbow from the ring's rim, fading as they go.
  static constexpr int kBands[7][3] = {{0xC0, 0x20, 0x20}, {0xC0, 0x70, 0x10}, {0xB0, 0xB0, 0x10}, {0x20, 0xB0, 0x20},
                                       {0x10, 0x90, 0xB0}, {0x20, 0x30, 0xC0}, {0x80, 0x20, 0xB0}};
  const int x = px(e) - cam_x, y = py(e) - cam_y, dir = e.flip ? -1 : 1, far = x + dir * e.alpha;
  for (int k = 0; k < 6; ++k) {
    const double t0 = y - 0x2E + k * 0x5C / 6.0, t1 = y - 0x2E + (k + 1) * 0x5C / 6.0;
    const int* a = kBands[(k + g_frame / 4) % 7];
    const int* b = kBands[(k + 1 + g_frame / 4) % 7];
    const Corner q[4] = {at(x, t0, a[0], a[1], a[2]), at(far, t0, a[0] / 2, a[1] / 2, a[2] / 2),
                         at(x, t1, b[0], b[1], b[2]), at(far, t1, b[0] / 2, b[1] / 2, b[2] / 2)};
    shade_quad(fb, nullptr, q, QUAD_ADD);
  }
}

void draw_agunea(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  const auto thread = [&](size_t from, size_t to, int lit) {
    for (size_t i = from; i + 3 < to; i += 2)
      add_line(fb, e.path[i] - cam_x, e.path[i + 1] - cam_y, e.path[i + 2] - cam_x, e.path[i + 3] - cam_y, lit * 3 / 4, lit * 3 / 4, lit, 2);
  };
  if (e.step < 2) {
    thread(0, e.path.size(), 0xFF);
    if (e.alpha) add_ring(fb, px(e) - cam_x, py(e) - cam_y, 0, e.alpha, 0x90, 0x90, 0xFF);
    return;
  }
  for (size_t k = 0; k + 32 <= e.path.size(); k += 32) thread(k, k + 32, std::min(255, 80 + e.spin * 2));
  if (e.spin) for (int y = 0; y < fb.height(); ++y) for (int x = 0; x < fb.width(); ++x) add_dot(fb, x, y, e.spin / 2, e.spin / 2, e.spin);
}

void draw_holy_flame(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  const int x = px(e) - cam_x, foot = py(e) - cam_y, lean = isin(int(g_frame) * 0x100 + e.params) >> 11;
  const Corner back[4] = {at(x - 1 + lean, foot - e.alpha, 0x20, 0x20, 0x80), at(x + 1 + lean, foot - e.alpha, 0x20, 0x20, 0x80),
                          at(x - 6, foot, 0x40, 0x60, 0xFF), at(x + 6, foot, 0x40, 0x60, 0xFF)};
  shade_quad(fb, nullptr, back, QUAD_ADD);
  const Corner core[4] = {at(x + lean, foot - e.alpha / 2, 0x40, 0x40, 0x60), at(x + 1 + lean, foot - e.alpha / 2, 0x40, 0x40, 0x60),
                          at(x - 3, foot, 0xA0, 0xA0, 0xC0), at(x + 3, foot, 0xA0, 0xA0, 0xC0)};
  shade_quad(fb, nullptr, core, QUAD_ADD);
}

void draw_orb_trail(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  const SpriteSet* set = sprite_set_of(e);
  for (size_t i = 0; i + 2 < e.path.size(); i += 3) {
    const int shade = e.alpha - int(i / 3 + 1) * 16;
    if (shade <= 0) break;
    const int x = e.path[i] - cam_x, y = e.path[i + 1] - cam_y;
    if (!set) { add_ring(fb, x, y, 0, 8, shade / 2, 0, shade); continue; }
    SpriteDraw d;
    d.palette = 0x252;
    d.blend = blend_mode::ADD;
    d.opacity = shade;
    draw_sprite(fb, g_sprite_bank->palettes, *set, e.path[i + 2], x, y, d);
  }
  if (!e.anchor || !e.life) return;
  // The thread of lightning down to him.
  for (int s = 0; s < 3; ++s) {
    int x = px(e), y = py(e);
    for (int k = 1; k <= 8; ++k) {
      const uint32_t h = (g_frame / 2 * 31u + uint32_t(s * 8 + k)) * 2654435761u;
      const int nx = px(e) + (e.death_x - px(e)) * k / 8 + (k < 8 ? int(h >> 28) - 8 : 0);
      const int ny = py(e) + (e.death_y - py(e)) * k / 8;
      add_line(fb, x - cam_x, y - cam_y, nx - cam_x, ny - cam_y, 0x80, 0x60, 0xFF);
      x = nx;
      y = ny;
    }
  }
}

// Richter's own picture, with what the fight does to his colours.
void draw_him(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  const SpriteSet* set = sprite_set_of(e);
  if (!set || e.frame <= 0 || !set->has_frame(e.frame)) return;
  const int x = px(e) - cam_x, y = py(e) - cam_y;
  SpriteDraw d;
  d.flip = e.flip;
  if (g_frame & 1) {  // his copies, every other frame
    for (const Copy& k : g_fight->copies) {
      if (!k.frame || !set->has_frame(k.frame)) continue;
      SpriteDraw c = d;
      c.palette = 0x8220;
      c.flip = k.flip;
      c.blend = blend_mode::ADD;
      c.opacity = k.bright;
      c.mask_b = true;
      draw_sprite(fb, g_sprite_bank->palettes, *set, k.frame, k.x - cam_x, k.y - cam_y, c);
    }
  }
  d.palette = e.palette;
  if (g_fight->shimmer) d.opacity = 0x60 + (isin(g_fight->shimmer * 0x200) + 0x1000) / 64;
  for (const Light& s : g_fight->lights)  // a sweep of light over him
    if (s.kind == Light::Sweep) d.opacity = std::max(d.opacity, 0x80 + std::min(s.age, s.life - s.age) * 3);
  d.opacity = std::min(d.opacity, 255);
  if (g_fight->move != Move::Fallen || g_fight->others >= 0x80) {
    draw_sprite(fb, g_sprite_bank->palettes, *set, e.frame, x, y, d);
    return;
  }
  // Fading away: ever redder, ever fewer of his dots left.
  d.opacity = g_fight->others;
  d.mask_r = true;
  const Framebuffer behind = fb;
  draw_sprite(fb, g_sprite_bank->palettes, *set, e.frame, x, y, d);
  const int left = g_fight->dissolve * 4;
  for (int dy = -64; dy < 48; ++dy)
    for (int dx = -64; dx < 64; ++dx)
      if (int(uint32_t((dx + 64) * 131 + (dy + 64) * 7919) * 2654435761u >> 24) >= left) fb.put(x + dx, y + dy, behind.get(x + dx, y + dy));
}

}  // namespace

void set_richter_fight(const RichterFight* f, const RichterScene* s, uint32_t frame) {
  g_fight = f;
  g_scene = s;
  g_frame = frame;
}

bool draw_richter_special(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  if (!g_fight || !g_fight->active) return false;
  if (e.kind == EnemyKind::Richter) {
    if (!sprite_set_of(e)) return false;
    draw_him(fb, e, cam_x, cam_y);
    return true;
  }
  if (e.kind == EnemyKind::ShaftOrb) {
    if (e.params == 1) return false;
    if (e.sub) draw_orb_trail(fb, e, cam_x, cam_y);
    return !e.sub;
  }
  if (e.kind == EnemyKind::RicFx) {
    if ((e.params & 0xFF) == F_SHARD) {
      const int u = e.alpha, v = e.pal2, x = px(e) - cam_x, y = py(e) - cam_y;
      const Corner q[4] = {at(x - 2, y - 2, 128, 128, 128, u, v), at(x + 2, y - 2, 128, 128, 128, u + 4, v),
                           at(x - 2, y + 2, 128, 128, 128, u, v + 4), at(x + 2, y + 2, 128, 128, 128, u + 4, v + 4)};
      shade_quad(fb, stage_picture_piece("ric_orb", 0x252, 1), q, QUAD_OVER, rgb(150, 60, 170));
      return true;
    }
    return !sprite_set_of(e);  // no plain shape for dust
  }
  if (e.kind != EnemyKind::RicArm) return false;
  switch (Arm(e.params & 0xFF)) {
    case A_AXE: case A_CRASH_AXE: draw_axe(fb, e, cam_x, cam_y); return true;
    case A_CROSS: draw_cross_trail(fb, e, cam_x, cam_y); return e.frame == 0;
    case A_FLASK: return e.frame == 0;
    case A_FLAME: draw_holy_flame(fb, e, cam_x, cam_y); return true;
    case A_GREAT_CROSS: draw_great_cross(fb, e, cam_x); return true;
    case A_PILLAR: draw_pillar(fb, e, cam_x, cam_y); return true;
    case A_STORM: draw_storm(fb, e); return true;
    case A_BOOK: draw_book(fb, e, cam_x, cam_y); return true;
    case A_BEAM: draw_beam(fb, e, cam_x, cam_y); return true;
    case A_AGUNEA: draw_agunea(fb, e, cam_x, cam_y); return true;
    case A_DASH: case A_SLIDE: case A_KICK: return true;  // his own picture shows it
    case A_LINK: return false;
  }
  return false;
}

// Over everything in the room: specks, rings and flashes.
void draw_richter_lights(Framebuffer& fb, int cam_x, int cam_y) {
  if (!g_fight || !g_fight->active) return;
  for (const Light& s : g_fight->lights) {
    const int x = fx_floor(s.x) - cam_x, y = fx_floor(s.y) - cam_y;
    switch (s.kind) {
      case Light::Speck:
        for (int i = 0; i < s.size * s.size; ++i) add_dot(fb, x + i % s.size, y + i / s.size, s.r, s.g, s.b);
        break;
      case Light::Ring: {
        const int lit = 0xC0 * (s.life - s.age) / s.life;
        add_ring(fb, x, y, s.age * 3, s.age * 4 + 8, lit, s.look ? lit / 2 : lit, s.look ? 0 : lit);
        break;
      }
      case Light::PowerRing: {  // closes in on him, flares, and goes
        const int far = std::max(0, 0x90 - s.age * 5 / 2), lit = std::max(0, 0xC0 - std::max(0, s.age - 0x38) * 12);
        add_ring(fb, x, y, far, far + 0x18, lit, lit / 2, lit / 4);
        if (s.age > 0x38) add_ring(fb, x, y, 0, 0x30, lit, lit / 2, lit / 4);
        break;
      }
      case Light::White: {
        const int lit = 255 * (s.life - s.age) / std::max(1, s.life);
        for (int py = 0; py < fb.height(); ++py) for (int px = 0; px < fb.width(); ++px) add_dot(fb, px, py, lit, lit, lit);
        break;
      }
      case Light::Sweep: break;  // part of his picture
    }
  }
}

void draw_richter_actors(Framebuffer& fb, int cam_x, int cam_y) {
  if (!g_scene) return;
  for (const RichterScene::Actor* a : {&g_scene->richter, &g_scene->maria}) {
    if (!a->here || a->frame <= 0) continue;
    const SpriteSet* set = g_sprite_bank ? g_sprite_bank->find("top_ovl" + std::to_string(a->set)) : nullptr;
    const int x = fx_floor(a->x) - cam_x, y = a->y - cam_y;
    if (!set || !set->has_frame(a->frame)) { draw_standin(fb, x - 8, y - 24, 16, 48, Standin::Npc, "NPC"); continue; }
    SpriteDraw d;
    d.palette = a->palette;
    d.flip = a->flip;
    draw_sprite(fb, g_sprite_bank->palettes, *set, a->frame, x, y, d);
  }
}

void draw_richter_veil(Framebuffer& fb) {
  if (!g_scene || !g_scene->white) return;
  for (int y = 0; y < fb.height(); ++y) for (int x = 0; x < fb.width(); ++x) add_dot(fb, x, y, g_scene->white, g_scene->white, g_scene->white);
}

}  // namespace rq
