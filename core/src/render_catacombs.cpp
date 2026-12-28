// Drawing the Catacombs' scenery (catacombs_scenery.h) by the original's
// priorities. The lava, the cavern's walls, the spike room's backdrop and the
// bricks of its cracked walls are the stage's own pictures (sprites.json, cat
// rects "lava", "cavern", "spike_room", "bricks"); without them the lava is a
// plain red sheet and the rest is left out.
#include <algorithm>
#include <cmath>

#include "render.h"
#include "render_quad.h"
#include "requiem/castle_mechanisms.h"
#include "requiem/catacombs_scenery.h"
#include "requiem/game_tables.h"
#include "requiem/player.h"
#include "requiem/sprites.h"
#include "requiem/standin.h"
#include "requiem/trig.h"

namespace rq {

extern const SpriteBank* g_sprite_bank;

namespace {

const GameTable<int16_t> kEchoTint("cat.echo_light", 17);

constexpr int kLavaPalette = 0x20A, kPoolPalette = 0x209, kCavernPalette = 0x214, kBackdropPalette = 0x8F;
constexpr int kBrickPalette = 0x5C, kBrickShine = 0x15E;
constexpr double kFullTurn = 6.283185307179586 / 4096;

const CatacombsScenery* g_crypt = nullptr;
const Mechanism* g_switch = nullptr;
const Room* g_crypt_room = nullptr;
const Player* g_hero = nullptr;
const std::vector<Enemy>* g_others = nullptr;

void grey(Corner& c, int k) { c.r = c.g = c.b = std::clamp(k, 0, 255); }

// --- the lava ---------------------------------------------------------------

// A sheet between the crests at its far side and the same line brought
// towards the eye (before him) or away from it (behind), seen from a point
// 1024 away and 64 above the surface.
void draw_lava(Framebuffer& fb, const CatacombsScenery& c, bool behind, int cam_x, int cam_y) {
  const auto& row = c.crests[behind];
  const Framebuffer* pic = stage_picture_piece("lava", c.pool ? kPoolPalette : kLavaPalette, 1);
  const double eye = fb.width() / 2.0;
  const int surface = c.surface - cam_y;
  Corner at[2], foot[2];  // the crest before and this one
  for (size_t k = 0; k < row.size(); ++k) {
    at[0] = at[1];
    foot[0] = foot[1];
    const double x = CatacombsScenery::crest_x(int(k)) - cam_x;
    const double lean = row[k].sway * kFullTurn, reach = behind ? -512 : 512;
    const double nearer = 1024 / (1024 - reach * std::cos(lean));
    at[1].x = x;
    at[1].y = surface + fx_floor(row[k].lift);
    foot[1].x = eye + (x - eye - reach * std::sin(lean)) * nearer;
    foot[1].y = surface - 64 + 64 * nearer;
    if (!k) continue;
    Corner q[4] = {at[0], at[1], foot[0], foot[1]};
    for (int n = 0; n < 4; ++n) {
      q[n].u = n & 1 ? 31 : 0;
      q[n].v = (n & 2 ? 0x28 : 0) + (c.pool ? 0x10 : 0);
      grey(q[n], n & 2 ? 0xD0 : 0x40);
    }
    shade_quad(fb, pic, q, c.pool && !behind ? QUAD_ADD : QUAD_OVER, pic ? 0 : rgb(170, 40, 10));
  }
}

void add_light(Framebuffer& fb, int x, int y, int r, int g, int b) {
  if (x < 0 || y < 0 || x >= fb.width() || y >= fb.height()) return;
  const uint32_t c = fb.get(x, y);
  auto one = [](int k) { return uint8_t(std::clamp(k, 0, 255)); };
  fb.put(x, y, rgb(one(red(c) + r), one(green(c) + g), one(blue(c) + b)));
}

// The light it throws up the screen.
void draw_lava_glow(Framebuffer& fb) {
  constexpr int kFrom = 0x90, kTo = 0x100;
  for (int y = kFrom; y < fb.height(); ++y) {
    const int in = y - kFrom, all = kTo - kFrom;
    for (int x = 0; x < fb.width(); ++x) add_light(fb, x, y, 0xE0 * in / all, 0x50 * in / all, 0x30 * in / all);
  }
}

// --- the cavern -------------------------------------------------------------

// Its wall in three bands, the picture 192 from the eye: the roof leaning
// away, the far wall, and the floor (or the bank) coming back.
struct Line { double y, depth; };
Line leaning(double y, double z, int turn, double up, double along) {
  const double a = turn * kFullTurn;
  return {y + up * std::cos(a) - along * std::sin(a), z + up * std::sin(a) + along * std::cos(a)};
}

void draw_cavern(Framebuffer& fb, const CatacombsScenery& c, int cam_x, int cam_y) {
  constexpr int kLean = 0x2AA, kWide = 64;
  constexpr double kAway = 0xC8, kLens = 0xC0;
  const Framebuffer* pic = stage_picture_piece("cavern", kCavernPalette + (c.ticks / 4 & 1), 1);
  if (!pic) return;
  static const Line kLake[4] = {leaning(-0x78, kAway, kLean, 0, 0), leaning(-0x78, kAway, kLean, 96, 0),
                                leaning(0x30, kAway, -kLean, -96, 0), leaning(0x30, kAway, -kLean, 0, 0)};
  static const Line kPool[4] = {leaning(-0x80, kAway, kLean, 0, 0), leaning(-0x80, kAway, kLean, 64, 0),
                                leaning(0x38, kAway, -0x40, -64, 64), leaning(0x38, kAway, -0x40, 0, 64)};
  static constexpr int kShade[2][4] = {{0x40, 0x10, 0x20, 0x30}, {0x70, 0x20, 0x10, 0x90}};
  const Line* line = c.pool ? kPool : kLake;
  const double middle_x = fb.width() / 2.0, middle_y = c.pool ? 0x180 - cam_y : 0x80;
  const int half = fb.width() / 2 * 3 / 2 + kWide;
  const int from = int(std::floor((cam_x + fb.width() / 2 - half) / double(kWide)));
  for (int n = from; n * kWide - cam_x - middle_x < half; ++n)
    for (int band = 0; band < 3; ++band) {
      Corner q[4];
      for (int k = 0; k < 4; ++k) {
        const Line& l = line[band + (k >> 1)];
        q[k].x = middle_x + ((n + (k & 1)) * kWide - cam_x - middle_x) * kLens / l.depth;
        q[k].y = middle_y + l.y * kLens / l.depth;
        q[k].u = k & 1 ? 62 : 0;
        q[k].v = (band == 1 ? 0 : 63) + (k & 2 ? 62 : 0);
        grey(q[k], kShade[c.pool][band + (k >> 1)]);
      }
      shade_quad(fb, pic, q, QUAD_OVER);
    }
}

// --- the spike room ---------------------------------------------------------

void draw_spike_backdrop(Framebuffer& fb, int glow, int cam_x, int cam_y) {
  constexpr int kW = 62, kH = 95, kTop = 0x1C;
  (void)cam_y;  // it stays with the screen up and down
  const Framebuffer* pic = stage_picture_piece("spike_room", kBackdropPalette, 1);
  if (!pic || glow <= 0) return;
  for (int y = kTop; y < std::min(fb.height(), kTop + 2 * kH); ++y)
    for (int x = 0; x < fb.width(); ++x) {
      const int u = ((x + cam_x) % kW + kW) % kW, v = std::min((y - kTop) % kH, pic->height() - 1);
      const uint32_t t = pic->get(u, v);
      if (t >> 24) fb.put(x, y, rgb(uint8_t(red(t) * glow / 0x80), uint8_t(green(t) * glow / 0x80), uint8_t(blue(t) * glow / 0x80)));
    }
}

// Unlit, the empty cells are as black as the rest.
void blacken(Framebuffer& fb, const Room& room, const std::vector<uint16_t>& cells, int cam_x, int cam_y) {
  if (cells.size() != size_t(room.width) * size_t(room.height)) return;
  for (int ty = 0; ty < room.height; ++ty)
    for (int tx = 0; tx < room.width; ++tx)
      if (!cells[size_t(ty) * size_t(room.width) + size_t(tx)])
        fb.fill_rect(tx * TILE_SIZE - cam_x, ty * TILE_SIZE - cam_y, TILE_SIZE, TILE_SIZE, rgb(0, 0, 0));
}

void draw_echo(Framebuffer& fb, const CatacombsScenery::Echo& e, int cam_x, int cam_y) {
  if (!e.age) return;
  auto lit = [&](int k) {
    const size_t i = size_t(k);
    Corner c;
    const int tint = (kEchoTint.loaded() ? kEchoTint[i] : 0x80) * e.light;
    c.r = std::clamp(((icos(e.turn[i]) >> 6) + 0x41) * tint >> 16, 0, 255);
    c.g = std::clamp(((icos((e.turn[i] + 0x100) & 0xFFF) >> 6) + 0x41) * tint >> 16, 0, 255);
    c.b = std::clamp((0x41 - (icos(e.turn[i]) >> 6)) * tint >> 16, 0, 255);
    c.x = e.x[i] - cam_x;
    c.y = e.y[i] - cam_y;
    return c;
  };
  for (int k = 1; k < CatacombsScenery::kPoints; ++k)
    for (const int side : {-1, 1}) {
      Corner q[4] = {lit(k - 1), lit(k), lit(k - 1), lit(k)};
      for (int n = 2; n < 4; ++n) {
        q[n].y += side * e.half[size_t(k - 3 + n)];
        if (!e.behind) grey(q[n], 0x40);
      }
      shade_quad(fb, nullptr, q, e.behind ? QUAD_OVER : QUAD_ADD);
    }
}

// The dark over everything but him, and the light still falling in from the
// way in on the left.
void draw_daylight(Framebuffer& fb, int cam_x) {
  constexpr int kReach = 0xC0;
  for (int x = std::max(0, -cam_x); x < std::min(fb.width(), kReach - cam_x); ++x) {
    const int k = 0x80 * (kReach - cam_x - x) / kReach;
    for (int y = 0; y < fb.height(); ++y) add_light(fb, x, y, k, k, k);
  }
}

// The switch's light, by how far along it is (Mechanism::Kind::CbLight).
void draw_beam(Framebuffer& fb, const Mechanism& m, int cam_x, int cam_y) {
  const int x = fx_floor(m.x) + 1 - cam_x, y = fx_floor(m.y) - cam_y, t = m.timer;
  auto sheet = [&](double x0, double x1, double y0, double y1, const int (&k)[4]) {
    Corner q[4];
    for (int n = 0; n < 4; ++n) {
      q[n].x = n & 1 ? x1 : x0;
      q[n].y = n & 2 ? y1 : y0;
      grey(q[n], k[n]);
    }
    shade_quad(fb, nullptr, q, QUAD_ADD);
  };
  if (m.step <= 3) {
    const int grown = m.step == 1 ? 0 : m.step == 2 ? t : 0x20, in = m.step == 3 ? 2 * t : 0;
    const int k[4] = {0x80, 0x80, grown, grown};
    sheet(x + in, x + 0x4C - in, y, y - 0x10 - 3 * grown, k);
    sheet(x + in, x + 0x4C - in, y, y + 8 + 2 * grown, k);
  } else if (m.step == 5) {
    const int middle = x + kBeamMiddle - 1, reach = m.count >> 4, far = std::min(0xF7, 4 * t);
    const int k[4] = {0xFF, far, 0xFF, far};
    sheet(middle, middle - reach, y - 16 * t, y + 8 * t, k);
    sheet(middle, middle + reach, y - 16 * t, y + 8 * t, k);
  } else if (m.step == 6) {
    const int k = std::max(0, 0xC0 - 7 * t);
    for (int py = 0; py < fb.height(); ++py)
      for (int px = 0; px < fb.width(); ++px) add_light(fb, px, py, k, k, k);
  }
}

// --- shadows ----------------------------------------------------------------

constexpr int kShadowBox = 192;

}  // namespace

// A figure's shadow on the cavern's wall: its outline in black, an eighth
// wider and twice as tall, about a point 20 px above its middle. `figure` is
// drawn with that middle at the centre of a clear picture kShadowBox square.
void cast_shadow(Framebuffer& fb, const Framebuffer& figure, int x, int y) {
  const int half = figure.width() / 2;
  for (int dy = -2 * half; dy < 2 * half; ++dy)
    for (int dx = -half * 9 / 8; dx < half * 9 / 8; ++dx) {
      const int u = half + int(std::floor(dx * 8 / 9.0)), v = half + int(std::floor(dy / 2.0));
      if (u < 0 || v < 0 || u >= figure.width() || v >= figure.height() || !(figure.get(u, v) >> 24)) continue;
      const int px = x + dx, py = y - 0x14 + dy;
      if (px >= 0 && py >= 0 && px < fb.width() && py < fb.height()) fb.put(px, py, rgb(0, 0, 0));
    }
}

bool lava_shadows() { return g_crypt && g_crypt->lake && g_sprite_bank; }

void set_catacombs(const CatacombsScenery* c, const Room* room, const Mechanisms* mechs, const Player* hero,
                   const std::vector<Enemy>* others) {
  g_others = others;
  g_crypt = c && c->here() ? c : nullptr;
  g_crypt_room = room;
  g_hero = hero;
  g_switch = nullptr;
  if (g_crypt && mechs)
    for (const Mechanism& m : mechs->list)
      if (m.kind == Mechanism::Kind::CbLight) g_switch = &m;
}

// In the dark he alone stands out: he is drawn over it.
bool hero_over_the_dark() {
  return g_crypt && g_crypt->spikes && (!g_crypt->lit || (g_switch && g_switch->step < 7));
}

void draw_catacombs(Framebuffer& fb, int cam_x, int cam_y, int z0, int z1) {
  if (!g_crypt) return;
  const CatacombsScenery& c = *g_crypt;
  auto now = [&](int z) { return z >= z0 && z < z1; };
  if (c.cavern && now(0x1F)) draw_cavern(fb, c, cam_x, cam_y);
  if (c.spikes && now(0x20)) draw_spike_backdrop(fb, c.glow, cam_x, cam_y);
  if (c.lake && now(0x24) && g_hero && g_sprite_bank && g_hero->state != PlayerState::Bat &&
      g_hero->state != PlayerState::Mist && g_hero->state != PlayerState::Wolf) {
    static Framebuffer figure(kShadowBox, kShadowBox);
    figure.clear(0);
    draw_hero(figure, *g_hero, kShadowBox / 2, kShadowBox / 2);
    cast_shadow(fb, figure, fx_floor(g_hero->x) - cam_x, fx_floor(g_hero->y) - cam_y);
  }
  if (c.lake && now(0x24) && g_others && g_sprite_bank)
    for (const Enemy& e : *g_others) {
      const SpriteSet* set = e.kind == EnemyKind::Lossoth && e.anim_set ? sprite_set_of(e) : nullptr;
      if (!set || !set->has_frame(e.frame)) continue;
      const int x = fx_floor(e.x) - cam_x;
      if (x < -kShadowBox || x > fb.width() + kShadowBox) continue;
      static Framebuffer figure(kShadowBox, kShadowBox);
      figure.clear(0);
      SpriteDraw d;
      d.palette = e.palette;
      d.flip = e.flip;
      draw_sprite(figure, g_sprite_bank->palettes, *set, e.frame, kShadowBox / 2, kShadowBox / 2, d);
      cast_shadow(fb, figure, x, fx_floor(e.y) - cam_y);
    }
  if (c.in_the_dark()) {
    if (now(0x5F))
      for (const auto& e : c.echoes)
        if (e.behind) draw_echo(fb, e, cam_x, cam_y);
    if (g_crypt_room && now(g_crypt_room->bg_z)) blacken(fb, *g_crypt_room, g_crypt_room->bg, cam_x, cam_y);
    if (g_crypt_room && now(g_crypt_room->fg_z)) blacken(fb, *g_crypt_room, g_crypt_room->fg, cam_x, cam_y);
  }
  if (c.pool && now(0x9F)) draw_lava(fb, c, true, cam_x, cam_y);
  if ((c.lake || c.pool) && now(0xA7)) draw_lava(fb, c, false, cam_x, cam_y);
  if (now(0xA9))
    for (const auto& e : c.embers) {
      const int cooled = (0xF0 - e.heat) / 2;
      add_light(fb, e.x, e.y, e.heat, 0xC0 - cooled, 0x80 - cooled);
    }
  if (c.in_the_dark()) {
    if (now(0xCE)) draw_daylight(fb, cam_x);
    if (now(0xCF))
      for (const auto& e : c.echoes)
        if (!e.behind) draw_echo(fb, e, cam_x, cam_y);
    if (now(0xD0))
      for (int y = 0; y < fb.height(); ++y)
        for (int x = 0; x < fb.width(); ++x) add_light(fb, x, y, -c.dark, -c.dark, -c.dark);
  }
  if (c.lake && now(0xD0)) draw_lava_glow(fb);
  if (c.spikes && g_switch && now(0xD1)) draw_beam(fb, *g_switch, cam_x, cam_y);
}

// A slime: the skin between its two ends, a strip of its picture per pair of
// neighbouring points in e.path (Slime, catacombs_enemies.cpp).
static void draw_slime(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  const int strips = int(e.path.size()) / 5 - 1;
  if (strips < 1) return;
  const bool large = e.kind == EnemyKind::LargeSlime;
  const Framebuffer* pic = stage_picture_piece("slime", e.palette, large && (e.params & 0x10) ? 1 : 2);
  const int wide = 64 / strips;
  const bool dying = e.opacity >= 0;
  for (int k = 0; k < strips; ++k) {
    Corner q[4];
    for (int n = 0; n < 4; ++n) {
      const int* at = &e.path[size_t(k + (n & 1)) * 5];
      q[n].x = at[n & 2 ? 2 : 0] - cam_x;
      q[n].y = at[n & 2 ? 3 : 1] - cam_y;
      q[n].u = k * wide + (n & 1 ? wide - 1 : 0);
      q[n].v = n & 2 ? 31 : 0;
      grey(q[n], dying ? e.opacity : n & 2 ? 0x80 : 0x40);
    }
    shade_quad(fb, pic, q, large && !dying ? QUAD_OVER : QUAD_ADD, pic ? 0 : rgb(60, 170, 60));
  }
}

bool draw_catacombs_special(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  switch (e.kind) {
    case EnemyKind::Slime: case EnemyKind::LargeSlime: draw_slime(fb, e, cam_x, cam_y); return true;
    case EnemyKind::SlimeEnd: case EnemyKind::WereskeletonWhip: case EnemyKind::GraveKeeperBlow: return true;
    default: return draw_beast(fb, e, cam_x, cam_y);
  }
}

// The Catacombs' mechanisms that aren't simply a picture of the stage's set 1.
// True if it was all of m.
bool draw_catacombs_part(Framebuffer& fb, const Mechanism& m, int sx, int sy) {
  using K = Mechanism::Kind;
  if (m.kind == K::CbHalf || (m.kind == K::CbWall && !m.frame)) return true;
  if (m.kind == K::CbBrick) {
    // Turning about its middle, a lighter copy shining along its top.
    const double cs = icos(m.rotate & 0xFFF) / 4096.0, sn = isin(m.rotate & 0xFFF) / 4096.0;
    for (const bool shine : {true, false}) {
      Corner q[4];
      for (int k = 0; k < 4; ++k) {
        const int dx = k & 1 ? 8 : -8, dy = k & 2 ? 8 : -8;
        q[k].x = sx + dx * cs - dy * sn;
        q[k].y = sy + dx * sn + dy * cs - (shine ? 2 : 0);
        q[k].u = k & 1 ? 15 : 0;
        q[k].v = k & 2 ? 0 : 15;  // its picture is kept upside down
      }
      const Framebuffer* pic = stage_picture_piece("bricks", shine ? kBrickShine : kBrickPalette, m.params + 1);
      if (shine && !pic) continue;
      shade_quad(fb, pic, q, shine ? QUAD_HALF : QUAD_OVER, pic ? 0 : rgb(90, 110, 100));
    }
    return true;
  }
  if (m.kind != K::CbLift && m.kind != K::CbLight) return false;
  const SpriteSet* set = g_sprite_bank ? g_sprite_bank->find("cat_ovl2") : nullptr;
  if (!set || !set->has_frame(m.frame)) {
    const int x = sx + m.solid_dx - m.solid_w, y = sy + m.solid_dy - m.solid_h;
    draw_standin(fb, x, y, m.solid_w * 2, m.solid_h * 2, Standin::Platform);
    return true;
  }
  SpriteDraw d;
  d.palette = m.palette;
  draw_sprite(fb, g_sprite_bank->palettes, *set, m.frame, sx, sy, d);
  return true;
}

}  // namespace rq
