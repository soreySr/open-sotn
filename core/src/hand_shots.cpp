// What Alucard throws and casts (hand_shots.h): the common part, the
// sub-weapons and the spells. After sotn-decomp's src/dra/84B88.c, 8A0A4.c
// and 71830.c for the rules; the code is ours.
#include "requiem/hand_shots.h"
#include "requiem/hero_lights.h"

#include "hand_shots_internal.h"
#include "requiem/subweapons.h"

namespace rq {

using namespace shots;

namespace {
const GameTable<uint8_t> kAxeShades("weapon.axe_shades", 40);
const GameTable<uint16_t> kCrossColours("weapon.cross_colours", 48);
const GameTable<uint16_t> kHellfireColours("weapon.hellfire_colours", 48);
const GameTable<uint16_t> kFireball("weapon.fireball", 18);
const GameTable<uint16_t> kBigFireball("weapon.big_fireball", 52);
const GameTable<uint8_t> kSpiritUv("weapon.spirit_uv", 16);
const GameTable<uint8_t> kSmokeUv("weapon.smoke_uv", 48);

constexpr int kWeaponSlots = 6, kSubSlots = 10;  // each four wide
}  // namespace

Rect HandShot::box() const {
  if (!can_hit()) return Rect{};
  const int cx = fx_floor(x) + (left ? -bx : bx), cy = fx_floor(y) + by;
  return Rect{cx - bw, cy - bh, bw * 2, bh * 2};
}

void HandShots::clear() {
  shots.clear();
  made_.clear();
  aimed_.clear();
  still_.clear();
  fx.clear();
  hellfire = 0;
}

bool HandShots::holds_world() const {
  for (const HandShot& s : shots)
    if (s.alive && s.blocking) return true;
  return false;
}

int HandShots::out(int item, int hand) const {
  int n = 0;
  for (const HandShot& s : shots) n += s.alive && !s.loose && s.item == item && s.hand == hand;
  return n;
}

int HandShots::out_sub(int sub) const {
  int n = 0;
  for (const HandShot& s : shots) n += s.alive && !s.loose && s.sub == sub;
  return n;
}

std::array<int, 4> HandShots::sub_slots() const {
  std::array<int, 4> held{};
  for (const HandShot& s : shots)
    if (s.alive && s.slot >= kSubSlots && s.slot < kSubSlots + 4) ++held[size_t(s.slot - kSubSlots)];
  return held;
}

void HandShots::take_slot(HandShot& s, bool child) {
  const int base = child ? kWeaponSlots : kSubSlots;
  std::array<int, 4> used{};
  auto count = [&](const auto& list) {
    for (const HandShot& o : list)
      if (o.alive && &o != &s && o.slot >= base && o.slot < base + 4) ++used[size_t(o.slot - base)];
  };
  count(shots);
  count(made_);
  s.slot = base + int(std::min_element(used.begin(), used.end()) - used.begin());
}

HandShot& HandShots::add(ShotKind kind, HandContext& c) {
  HandShot s;
  s.kind = kind;
  s.x = c.player->x;
  s.y = c.player->y;
  s.left = c.player->facing_left;
  made_.push_back(s);
  take_slot(made_.back(), true);
  return made_.back();
}

uint32_t HandShots::find_target(HandContext& c) {
  if (c.targets.empty()) return 0;
  for (int pass = 0; pass < 2; ++pass) {
    for (const HandTarget& t : c.targets)
      if (std::find(aimed_.begin(), aimed_.end(), t.id) == aimed_.end()) {
        aimed_.push_back(t.id);
        return t.id;
      }
    aimed_.clear();
  }
  return 0;
}

uint32_t HandShots::hash() const {
  uint32_t h = 2166136261u;
  auto mix = [&](uint32_t v) { h = (h ^ v) * 16777619u; };
  for (const HandShot& s : shots) {
    mix(uint32_t(s.kind) | uint32_t(s.step) << 8 | uint32_t(s.t) << 16);
    mix(uint32_t(s.x));
    mix(uint32_t(s.y));
  }
  return h;
}

namespace shots {

HandShot& leave_ghost(HandShots& all, HandContext& c, const HandShot& s, int from, int by, int end, int blend) {
  HandShot& g = all.add(ShotKind::Ghost, c);
  g.loose = true;
  g.x = s.x;
  g.y = s.y;
  g.left = s.left;
  g.shade = from;
  g.a = by;
  g.b = end;
  if (!all.fx.prims.empty()) g.image = all.fx.prims.back();
  g.image.draw.blend = blend;
  g.image.blend = blend;
  g.image.layer = std::min(g.image.layer, -1);
  return g;
}

void puff(HandShots& all, HandContext& c, const HandShot& s, int x, int y, int wait, fx rise) {
  HandShot& p = all.add(ShotKind::Puff, c);
  p.loose = true;
  p.item = s.item;
  p.x = fx_from_int(x);
  p.y = fx_from_int(y);
  p.vy = -rise;
  p.t = wait;
}

void spark(HandShots& all, HandContext& c, const HandShot& s, int x, int y, fx vx, fx vy, FxColour colour, int life,
           fx gravity) {
  HandShot& p = all.add(ShotKind::Spark, c);
  p.loose = true;
  p.item = s.item;
  p.x = fx_from_int(x);
  p.y = fx_from_int(y);
  p.vx = vx;
  p.vy = vy;
  p.speed = gravity;
  p.t = p.n = life;
  p.image.c[0] = colour;
}

void draw_smoke(HandShots& all, int x, int y, int cell, int palette, int blend, int layer) {
  // Six pictures on the shared page; the first three 16 px, the rest 8.
  const int half = cell < 3 ? 6 : 4;
  const size_t at = size_t(cell) * 8;
  FxPrim& p = all.fx.quad(page(0x1A, 0, 0, 16, 16, palette), {x - half, x + half, x - half, x + half},
                          {y - half, y - half, y + half, y + half}, grey(128), blend, layer);
  if (kSmokeUv.loaded())
    for (size_t i = 0; i < 4; ++i) { p.u[i] = kSmokeUv[at + i * 2]; p.v[i] = kSmokeUv[at + i * 2 + 1]; }
}

}  // namespace shots

namespace {

void step_common(HandShot& s, HandShots& all, HandContext& c) {
  switch (s.kind) {
    case ShotKind::Ghost: {
      s.shade -= s.a;
      if (s.shade < s.b || s.shade <= 0) { s.alive = false; break; }
      FxPrim p = s.image;
      p.draw.opacity = s.shade;
      for (FxColour& k : p.c) k = grey(s.shade);
      all.fx.prims.push_back(p);
      break;
    }
    case ShotKind::Puff:
      if (s.t > 0) { --s.t; break; }
      if (s.n >= 12) { s.alive = false; break; }
      draw_smoke(all, px(s), py(s), s.n / 2, 0x1B0, blend_mode::ADD, 1);
      ++s.n;
      move(s);
      break;
    case ShotKind::Spark: {
      if (--s.t <= 0) { s.alive = false; break; }
      move(s);
      s.vy += s.speed;
      const FxColour k = s.image.c[0];
      auto dim = [&](int v) { return v * s.t / std::max(1, s.n); };
      const FxColour now{dim(k.r), dim(k.g), dim(k.b)};
      all.fx.line(px(s), py(s), px(s) - fx_floor(s.vx * 2), py(s) - fx_floor(s.vy * 2), now, grey(0), blend_mode::ADD);
      break;
    }
    default: break;
  }
}

// --- the sub-weapons ---

int no_hit_then_gone(HandShot& s, const HandContext& c) {
  if (py(s) - c.cam_y > 0x100) s.alive = false;
  return s.alive;
}

void step_axe(HandShot& s, HandShots& all, HandContext& c) {
  const int spin = s.left ? 1 : -1;  // anticlockwise thrown to the left
  if (s.step == 0) {
    s.angle += 0x80 * spin;
    if (!(s.angle & 0x3FF)) {
      c.sound(sfx::WEAPON_SWISH_C, s.shade);
      s.shade = std::max(0, s.shade - 8);
    }
    s.vy = std::min(s.vy + FX(34.0 / 128), FX(8));
    move(s);
    if (s.hit == 2) {
      no_box(s);
      s.vx = -s.vx / 2;
      s.vy = -FX(3);
      s.step = 1;
    }
  } else {
    s.angle -= 0xC0 * spin;
    s.vy = std::min(s.vy + FX(18.0 / 128), FX(8));
    move(s);
  }
  if (!no_hit_then_gone(s, c)) return;
  // Itself, and four copies left behind: one every third frame, each going
  // through ten shades.
  int x[4], y[4];
  static constexpr int kCorner[4] = {0x560, 0x2A0, 0xAA0, 0xD60};
  for (int i = 0; i < 4; ++i) {
    const int k = s.left ? i ^ 1 : i, a = kCorner[k] + s.angle;
    x[i] = px(s) + ((icos(a) * 21) >> 12);
    y[i] = py(s) - ((isin(a) * 21) >> 12);
  }
  const FxList::Page pic = page(0x1C, 0, 0, 24, 40, 0x1AB + int((c.clock >> 1) & 1));
  if (s.age % 3 == 0) {
    HandShot::Grain g;
    s.grains.push_back(g);
    for (int i = 0; i < 4; ++i) {
      HandShot::Grain corner;
      corner.x = x[i];
      corner.y = y[i];
      s.grains.push_back(corner);
    }
    if (s.grains.size() > 20) s.grains.erase(s.grains.begin(), s.grains.begin() + 5);
  }
  for (size_t k = 0; k + 4 < s.grains.size(); k += 5) {
    const int n = s.grains[k].a++;
    if (n >= 10) continue;
    int gx[4], gy[4];
    for (size_t i = 0; i < 4; ++i) { gx[i] = s.grains[k + 1 + i].x; gy[i] = s.grains[k + 1 + i].y; }
    const size_t at = size_t(n) * 4;
    const FxColour shade = kAxeShades.loaded() ? FxColour{kAxeShades[at], kAxeShades[at + 1], kAxeShades[at + 2]} : grey(80 - n * 8);
    all.fx.quad(pic, gx, gy, shade, blend_mode::ADD, -1);
  }
  all.fx.quad(pic, x, y, grey(128), 0, -1);
}

FxColour raw_colour(uint16_t v) { return {(v & 31) * 255 / 31, (v >> 5 & 31) * 255 / 31, (v >> 10 & 31) * 255 / 31}; }

// A column of light: a strip of 47 colours stretched between two edges.
void draw_beam(HandShots& all, const GameTable<uint16_t>& strip, int left, int right, int top, int bottom, int shade) {
  const int w = right - left;
  if (w <= 0 || bottom <= top) return;
  constexpr int kColumns = 47;
  for (int i = 0; i < kColumns; ++i) {
    const int x0 = left + w * i / kColumns, x1 = left + w * (i + 1) / kColumns;
    if (x1 <= x0) continue;
    FxColour k = strip.loaded() ? raw_colour(strip[size_t(i + 1)]) : grey(255 - std::abs(i - 23) * 10);
    k = {std::min(255, k.r * shade / 128), std::min(255, k.g * shade / 128), std::min(255, k.b * shade / 128)};
    all.fx.box(x0, top, x1 - x0, bottom - top, k, blend_mode::ADD, 2);
  }
}

void step_cross(HandShot& s, HandShots& all, HandContext& c) {
  // a: half the width, b: half the height.
  const int cx = px(s);
  s.y = fx_from_int(c.cam_y + 0x78);
  int left = cx - s.a, right = cx + s.a;
  switch (s.step) {
    case 0:
      c.sound(sfx::CRASH_CROSS);
      c.sound(sfx::TELEPORT_BANG_B);
      s.step = 1;
      break;
    case 1:
      s.b += 3;
      if (s.b >= 0x70) {
        for (int i = 0; i < 6; ++i) {  // crosses rising one after another
          HandShot& m = all.add(ShotKind::CrossMote, c);
          m.loose = true;
          m.sub = s.sub;
          m.param = 1;
          m.t = i * 24;
          m.x = s.x;
          m.y = s.y;
        }
        HandShot& m = all.add(ShotKind::CrossMote, c);
        m.loose = true;
        m.sub = s.sub;
        m.t = 192;
        s.step = 2;
      }
      break;
    case 2:
      if (++s.a >= 0x16) { s.step = 3; s.t = 0x80; }
      break;
    case 3:
      if (--s.t == 0) { s.step = 4; c.sound(sfx::WEAPON_APPEAR); }
      break;
    case 4: {
      const int off = std::abs(cx - c.cam_x - c.view_w / 2);
      s.a += 3 * (off + 0x80) / 112;
      if (cx - s.a < c.cam_x - 0x80 && cx + s.a > c.cam_x + c.view_w + 0x80) { s.alive = false; return; }
      s.shade = std::min(0xF8, s.shade + 4);
      break;
    }
  }
  left = cx - s.a;
  right = cx + s.a;
  box(s, std::max(1, s.a), s.b);
  draw_beam(all, kCrossColours, left, right, py(s) - s.b, py(s) + s.b, s.shade);
}

void step_cross_mote(HandShot& s, HandShots& all, HandContext& c) {
  if (s.param) {  // a cross of light drifting up over the beam
    if (s.t > 0) { --s.t; return; }
    if (++s.n > 48) { s.alive = false; return; }
    const int y = py(s) + 0x60 - s.n * 4, half = 4 + s.n / 6, lit = std::max(0, 160 - s.n * 3);
    all.fx.box(px(s) - 1, y - half * 2, 3, half * 5, {lit, lit, lit + 32}, blend_mode::ADD, 2);
    all.fx.box(px(s) - half, y - half, half * 2 + 1, 3, {lit, lit, lit + 32}, blend_mode::ADD, 2);
    return;
  }
  // Sixty-four sparkles rising over the whole screen for 192 frames.
  if (--s.t <= 0) { s.alive = false; return; }
  if (s.grains.empty()) s.grains.resize(64);
  for (HandShot::Grain& g : s.grains) {
    if (!g.a) {
      if (s.t <= 8 || (s.t & 3)) continue;
      const int r = rnd(c, 64);
      g.x = rnd(c, std::max(1, c.view_w - 19)) + 9;
      g.y = 0xF0 - (rnd(c, 2) ? 0x20 : 0);
      g.b = (r >> 2) + 4;
      g.a = 1;
    } else {
      g.y -= g.b;
      if (++g.a > 12 || g.y < 24) { g.a = 0; continue; }
    }
    draw_smoke(all, c.cam_x + g.x, c.cam_y + g.y, std::min(5, (g.a - 1) / 2), 0x1B0, 0, 2);
  }
}

void step_bible(HandShot& s, HandShots& all, HandContext& c) {
  // radius out from him, angle round him, turn: the circle's tilt.
  const Player& p = *c.player;
  if (s.step == 0) {
    s.b = s.left ? 0x20 : -0x20;
    s.step = 1;
  }
  bool front = true;
  if (s.step == 1) {
    ++s.t;
    if (s.radius < 0x30) ++s.radius;
    // Round a circle seen edge on, which itself rocks up and down.
    const int across = (isin(s.angle * 2) * s.radius) >> 12, deep = (icos(s.angle * 2) * s.radius) >> 12;
    const int x = (icos(s.turn) * across) >> 12;
    const int y = ((-isin(s.turn) * across) >> 12) + (((s.left ? 1 : -1) * isin(s.turn) * deep) >> 12);
    s.angle = (s.angle + (s.left ? 0x80 : -0x80) / 2) & 0xFFF;
    s.turn += s.b;
    if (std::abs(s.turn) >= 0x200) s.b = -s.b;
    s.x = p.x + fx_from_int(x);
    s.y = p.y + fx_from_int(y);
    front = deep < 0;
    if (s.t >= 0x12C) {
      s.step = 2;
      s.vx = FX(12) * dir(s);
      s.vy = -FX(12);
      c.sound(sfx::BIBLE_SCRAPE);
    }
  } else {
    move(s);
    s.vy -= FX(2);
    if (off_screen(s, c)) { s.alive = false; return; }
  }
  const int x = px(s), y = py(s), layer = front ? 1 : -1;
  all.fx.quad(page(0x1E, 0x98, 0xD8, 16, 24, 0x17F), {x - 8, x + 8, x - 8, x + 8}, {y - 12, y - 12, y + 12, y + 12},
              grey(128), 0, layer);
  HandShot& g = all.add(ShotKind::BibleGlow, c);
  g.loose = true;
  g.x = s.x;
  g.y = s.y;
  g.param = layer;
  g.shade = 0x60;
  if (c.clock % 10 == 0) c.sound(sfx::BIBLE_SUBWPN_SWISH);
}

// The angle a surface throws the stone back by, from the tile's kind: flat
// floors and ceilings, walls, and the three slopes each way.
int surface_angle(uint32_t e, bool ceiling) {
  using namespace fx_bits;
  const bool gentle = e & GENTLE, gentler = e & GENTLER;
  int a = gentler ? 0xA0 : gentle ? 0x12E : 0x200;       // rises to the right
  if (e & RISES_LEFT) a = 0x800 - a;
  return ceiling ? (0x1000 - a) & 0xFFF : a;
}

void step_stone(HandShot& s, HandShots& all, HandContext& c) {
  using namespace fx_bits;
  bool bounced = false;
  const int sx = px(s), sy = py(s);
  if (s.step == 0) {
    if (s.a > 0) {
      --s.a;  // thrown inside a wall: a moment to get clear
      move(s);
    } else {
      fx x = s.x, y = s.y;
      for (int i = 0; i < 6 && !bounced; ++i) {
        const fx dx = icos(s.angle) * 16, dy = -isin(s.angle) * 16;
        auto reflect = [&](int surface) { s.angle = (2 * surface - s.angle) & 0xFFF; bounced = true; };
        const uint32_t v = tile(c, fx_floor(x), fx_floor(y + dy));
        if (v & SOLID) {
          const uint32_t slope = dy > 0 ? FLOOR_SLOPE : CEIL_SLOPE;
          if (v & slope) reflect(surface_angle(v, dy < 0));
          else reflect(0x800);
        }
        if (bounced) break;
        const uint32_t h = tile(c, fx_floor(x + dx), fx_floor(y));
        if (h & SOLID) {
          // Running into a slope's face sends it off the slope; its back or
          // a plain block is a wall.
          const bool faces = bool(h & RISES_LEFT) == (dx < 0);
          if ((h & (FLOOR_SLOPE | CEIL_SLOPE)) && faces) reflect(surface_angle(h, h & CEIL_SLOPE));
          else reflect(0x400);
        }
        x += dx;
        y += dy;
      }
      aim(s, s.angle, FX(4));
      move(s);
    }
    if (bounced) {
      c.sound(sfx::UI_SUBWEAPON_TINK);
      for (int i = 0; i < 6; ++i) {
        const int a = rnd(c, 0x1000);
        spark(all, c, s, sx, sy, icos(a) * 24, -isin(a) * 24, {255, 200, 120}, 10, FX(0.125));
      }
      ++s.n;
      HandShot::Grain leg;  // a new line from here
      leg.x = leg.vx = sx;
      leg.y = leg.vy = sy;
      leg.a = 20;
      leg.b = 0xFF;
      s.grains.push_back(leg);
    }
    if (off_screen(s, c, 0x40, 0x40, 0x50) || s.n >= 15) { s.step = 1; s.t = 0x40; }
  } else {
    if (--s.t <= 0) { s.alive = false; return; }
    if (s.t == 0x20) no_box(s);
    for (HandShot::Grain& g : s.grains) g.a = 0;
  }
  if (s.grains.empty()) return;
  s.grains.back().vx = px(s);
  s.grains.back().vy = py(s);
  for (HandShot::Grain& g : s.grains) {
    if (g.a > 0) --g.a;
    else g.b = std::max(0, g.b - (s.step ? 4 : 2));
    all.fx.line(g.x, g.y, g.vx, g.vy, grey(g.b), grey(g.b), blend_mode::ADD);
  }
}

void step_vibhuti(HandShot& s, HandShots& all, HandContext& c) {
  constexpr int kGrains = 12;
  if (s.grains.empty()) {
    s.t = 0x80;
    for (int i = 0; i < kGrains; ++i) {
      HandShot::Grain g;
      const int a = rnd(c, 0x100) + 0x100, k = rnd(c, 0x100) + 0x80;
      g.x = s.x;
      g.y = s.y - fx_from_int(12);
      g.vx = (((icos(a) << 4) * k >> 9) + FX(0.5)) * 3 / 2 * dir(s);
      g.vy = -((isin(a) << 4) * k >> 9);
      g.a = 1;  // in the air
      s.grains.push_back(g);
    }
  }
  if (--s.t <= 0) { s.alive = false; return; }
  const int turn = s.t & 7;
  no_box(s);
  for (int i = 0; i < kGrains; ++i) {
    HandShot::Grain& g = s.grains[size_t(i)];
    if (g.a && !g.b) {
      if (g.vx) {
        g.x += g.vx;
        if (wall(c, fx_floor(g.x) + 2 * dir(s), fx_floor(g.y))) g.vx = 0;
      }
      g.y += g.vy;
      g.vy = std::min(g.vy + FX(12.0 / 128), FX(4));
      if (g.vy > 0 && solid(c, fx_floor(g.x), fx_floor(g.y))) {
        g.a = 0;
        int y = fx_floor(g.y);
        for (int up = 0; up < 16 && solid(c, fx_floor(g.x), y - 1); ++up) --y;
        g.y = fx_from_int(y - (i % 3 + 1));
      }
    }
    if (s.hit && ((s.t + 1) & 7) == i) g.b = 1;  // the one that struck is spent
    if (s.t - 1 == i) g.b = 1;
    if (g.b) continue;
    if (turn == i) {
      s.x = g.x;
      s.y = g.y;
      box(s, 4, 4, 0, g.a ? 0 : -6);
    }
    const int size = g.a ? 2 : 3;
    all.fx.box(fx_floor(g.x), fx_floor(g.y), size, size, grey(255), 0);
  }
}

void step_agunea(HandShot& s, HandShots& all, HandContext& c) {
  // Goes out; caught on an enemy it strikes again and again while Up and
  // the attack button stay held, at 5 hearts each after the first.
  const Player& p = *c.player;
  const HandTarget* foe = target_of(s, c);
  switch (s.step) {
    case 0:
      s.x += s.vx;
      if (off_screen(s, c, 0x40, 0x20, 0x30)) { s.step = 2; no_box(s); }
      if (s.hit && s.target) { s.step = 1; s.t = 0; no_box(s); }
      break;
    case 1: {
      const uint16_t attack = c.held & (BTN_ATTACK | BTN_ATTACK2);
      if (!foe) { s.step = 2; break; }
      s.x = fx_from_int(foe->x);
      s.y = fx_from_int(foe->y);
      if (!(c.held & BTN_UP) || !attack) { s.step = 2; break; }
      if (s.t % 12 == 0) {
        if (s.n && !c.pay_hearts(5)) { s.step = 2; break; }
        ++s.n;
        for (int i = 0; i < 3; ++i) {
          HandShot& b = all.add(ShotKind::Bolt, c);
          b.loose = true;
          b.index = i;
          b.target = s.target;
          b.a = foe->x + rnd(c, 16) - 8;
          b.b = foe->y + rnd(c, 16) - 8;
          b.angle = (rnd(c, 0x400) - 0x200 + (p.facing_left ? 0x800 : 0)) & 0xFFF;
        }
        HandShot& strike = all.add(ShotKind::Burst, c);  // the blow itself
        strike.loose = true;
        strike.sub = s.sub;
        strike.stats = s.stats;
        strike.t = 2;
        strike.x = s.x + fx_from_int(rnd(c, 16) - 8);
        strike.y = s.y + fx_from_int(rnd(c, 16) - 8);
        box(strike, 8, 8);
        c.sound(sfx::THUNDER_B);
        c.outlines.push_back(hero_outline::AGUNEA_STRIKES);
      }
      ++s.t;
      break;
    }
    default:
      if (s.shade < 5) { s.alive = false; return; }
      break;
  }
  // One thread of light from where it left him: nothing at his end, purple at
  // its tip, whose red goes out before its blue (decomp: EntitySubwpnAgunea).
  if (s.shade >= 4) s.shade -= 4;
  if (s.shade < 5) return;
  all.fx.line(s.a, s.b, px(s), py(s), grey(0), {std::max(0, s.shade - 0x20), 0, s.shade}, blend_mode::ADD, 2);
}

void step_bolt(HandShot& s, HandShots& all, HandContext& c) {
  // A lightning stroke feeling its way from him to the enemy, two pieces of
  // 12 px a frame, white for a frame, then darkening. Its pictures are solid.
  if (s.grains.empty()) {
    const Player& p = *c.player;
    HandShot::Grain g;
    g.x = fx_floor(p.x);
    g.y = p.hurtbox().empty() ? fx_floor(p.y) - 8 : p.hurtbox().y + p.hurtbox().h / 2 - 8;
    g.vx = g.x;
    g.vy = g.y - 16;
    s.grains.push_back(g);
    s.shade = 0x80;
  }
  if (s.step == 0) {
    for (int k = 0; k < 2 && s.step == 0; ++k) {
      const HandShot::Grain from = s.grains.back();
      const int dx = s.a - from.x, dy = s.b - from.y;
      if ((std::abs(dx) < 8 && std::abs(dy) < 8) || s.grains.size() >= 40) { s.step = 1; break; }
      const bool close = std::abs(dx) < 0x40 && std::abs(dy) < 0x40;
      if (s.n == 0) {
        s.n = close ? 2 : 4;
        s.turn = (((iatan2(-dy, dx) - s.angle + 0x800) & 0xFFF) - 0x800) / (close ? 2 : 4);
      }
      --s.n;
      s.angle += s.turn;
      if (!close) s.angle += 0x180 - (rnd(c, 4) << 8);
      s.angle &= 0xFFF;
      HandShot::Grain to;
      to.x = from.x + ((icos(s.angle) * 12) >> 12);
      to.y = from.y - ((isin(s.angle) * 12) >> 12);
      const int wide = 16 - s.index * 4, across = s.angle - 0x400;
      to.vx = to.x + ((icos(across) * wide) >> 12);
      to.vy = to.y - ((isin(across) * wide) >> 12);
      s.grains.push_back(to);
    }
  } else {
    s.shade = s.step == 1 ? 0x60 : s.shade - 4;
    ++s.step;
    if (s.shade < 16) { s.alive = false; return; }
  }
  for (size_t i = 1; i < s.grains.size(); ++i) {
    const HandShot::Grain &f = s.grains[i - 1], &t = s.grains[i];
    const int palette = s.step == 1 ? 0x15F : 0x194;
    all.fx.quad(page(0x1A, 0x90 + int(i % 6) * 16, 0xC0, 16, 16, palette), {f.vx, t.vx, f.x, t.x}, {f.vy, t.vy, f.y, t.y},
                grey(s.shade), blend_mode::NONE, 2);
  }
}

// --- the spells ---

void step_hellfire(HandShot& s, HandShots& all, HandContext& c) {
  // a: half the beam's width, b: half its height.
  Player& p = *c.player;
  if (p.state != PlayerState::Spell || p.spell != spell::HELLFIRE) { s.alive = false; return; }
  s.x = p.x;
  s.y = fx_from_int(c.cam_y + 0x78);
  s.left = p.facing_left;
  bool lit = true;
  switch (s.step) {
    case 0:
      all.hellfire = 0;
      c.sound(sfx::TELEPORT_BANG_B);
      s.step = 1;
      break;
    case 1:
      if ((s.b += 16) >= 0x80) s.step = 2;
      break;
    case 2:
      if ((s.a += 4) >= 0x16) { s.t = 0x20; s.step = 3; }
      break;
    case 3:
      s.shade = std::min(0xF8, s.shade + 4);
      if (--s.t == 0) { p.vanished = true; s.step = 4; }
      break;
    case 4:
      if ((s.a -= 8) < 0) { s.a = 0; s.step = 5; s.t = 0x2A; all.hellfire = 1; }
      break;
    case 5:
      lit = false;
      if (s.t == 0x10) {
        HandShot& g = all.add(ShotKind::RedGlow, c);
        g.loose = true;
        g.t = 14;
      }
      --s.t;
      if (s.t == 2) all.hellfire = 2;
      if (s.t == 0) { s.step = 6; s.a = 0; }
      break;
    case 6:
      p.vanished = false;
      if ((s.a += 4) >= 0x16) { s.step = 7; s.t = 0x60; }
      break;
    case 7:
      if (s.t == 0x50) all.hellfire = 3;
      if (s.t == 0x30) {
        const bool big = c.held & BTN_UP;
        for (int i = 0; i < (big ? 2 : 3); ++i) {
          HandShot& f = all.add(big ? ShotKind::BigFire : ShotKind::SmallFire, c);
          f.param = i;
          f.y = p.y;
          f.stats = c.spell_stats(spell::HELLFIRE);
        }
      }
      if (s.t < 0x48) s.a = std::max(0, s.a - 4);
      if (s.shade > 0x20) s.shade -= 0x20;
      if (--s.t == 0x28) { s.alive = false; return; }
      break;
  }
  if (lit)
    draw_beam(all, c.clock & 1 ? kCrossColours : kHellfireColours, px(s) - s.a, px(s) + s.a, py(s) - s.b, py(s) + s.b,
              s.shade);
}

void step_small_fire(HandShot& s, HandShots& all, HandContext& c) {
  if (s.step == 0) {
    if (s.param == 0) c.sound(sfx::FIREBALL_SHOT_A);
    s.vx = FX(2.5) * dir(s);
    s.vy = s.param == 1 ? -FX(0.75) : s.param == 2 ? FX(0.75) : 0;
    s.t = 20;
    box(s, 4, 4);
    s.step = 1;
  }
  if (s.hit || off_screen(s, c)) { s.alive = false; return; }
  if (s.t > 0) --s.t;
  else s.vy = 0;
  move(s);
  play(s, kFireball);
  shared(all, s, "dra9", s.frame, 0, 0);
}

void step_big_fire(HandShot& s, HandShots& all, HandContext& c) {
  if (s.step == 0) {
    if (s.t == 0 && s.param) s.t = 16;  // the second waits for the first
    if (s.param && --s.t > 0) return;
    if (s.param) c.sound(sfx::QUICK_STUTTER_EXPLODE_B);
    s.y += fx_from_int(s.param ? 16 : -4);
    s.vx = 16 * dir(s);
    box(s, 8, 8);
    s.step = 1;
  }
  play(s, kBigFireball);
  if (s.pose >= 23 || !kBigFireball.loaded()) {
    if (!(c.clock & 3)) s.turn = (s.turn + 0x400) & 0xFFF;
    s.vx += FX(0.09375) * dir(s);
    move(s);
    if (!(c.clock & 1) && rnd(c, 2)) puff(all, c, s, px(s) + rnd(c, 9) - 4, py(s) + rnd(c, 9) - 4);
  }
  if (off_screen(s, c)) { s.alive = false; return; }
  shared(all, s, "dra9", s.frame, 0, 0);
}

void step_summon(HandShot& s, HandShots& all, HandContext& c) {
  // A black eight-sided opening in the air above or below him.
  s.blocking = true;
  switch (s.step) {
    case 0:
      s.t = 10;
      s.step = 1;
      return;
    case 1: {
      if (--s.t > 0) return;
      const int y = fx_floor(c.player->y) - c.cam_y;
      s.x = fx_from_int(c.cam_x + c.view_w / 2);
      s.y = fx_from_int(c.cam_y + (y - 0x30 > 0x40 ? y - 0x30 : y + 0x40));
      s.radius = 0;
      s.step = 2;
      break;
    }
    case 2:
      if (++s.radius > 10) {
        for (int i = 0; i < (s.param ? 4 : 1); ++i) {
          HandShot& g = all.add(ShotKind::Spirit, c);
          g.x = s.x;
          g.y = s.y;
          g.param = i;
          g.blocking = false;
          g.stats = c.spell_stats(s.param ? spell::TETRA_SPIRIT : spell::SUMMON_SPIRIT);
        }
        c.sound(sfx::UI_MP_FULL);
        c.shimmers.push_back(hero_light::SPIRIT);
        s.step = 3;
      }
      break;
    case 3:
      if (--s.radius < 0) { s.alive = false; s.blocking = false; return; }
      break;
  }
  const int x = px(s), y = py(s);
  auto rim = [&](int i, int& ox, int& oy) {
    ox = x + ((icos(i << 9) * s.radius) >> 12);
    oy = y - ((isin(i << 9) * s.radius) >> 12);
  };
  for (int i = 0; i < 8; ++i) {
    int x0, y0, x1, y1;
    rim(i, x0, y0);
    rim(i + 1, x1, y1);
    all.fx.shade({x, x0, x1, x1}, {y, y0, y1, y1}, {{0, 0, 0}, {0, 0, 0}, {0, 0, 0}, {0, 0, 0}}, 0, 2);
    all.fx.line(x0, y0, x1, y1, {96, 64, 160}, {96, 64, 160}, blend_mode::ADD, 2);
  }
}

void step_spirit(HandShot& s, HandShots& all, HandContext& c) {
  static constexpr int kStart[4] = {0x3C0, 0x440, 0x340, 0x4C0};
  if (s.step == 0) {
    s.angle = kStart[s.param & 3];
    s.a = 0;
    box(s, 6, 6);
    s.step = 1;
  }
  auto wobble = [&] { s.angle += icos(s.a) >> 8; s.a += 0x80; };
  if (s.step == 1) {  // up and off the top of the screen
    wobble();
    if (py(s) - c.cam_y < -0x20) {
      s.target = all.find_target(c);
      s.t = 0;
      s.angle = 0xC00;
      if (s.param >= 2) s.left = !s.left;
      s.step = 2;
    }
  } else if (s.step == 2) {  // down at an enemy, turning harder as it goes
    const int limit = s.t < 0x18 ? 0x10 : s.t < 0x28 ? 0x20 : s.t < 0x38 ? 0x40 : 0x80;
    const HandTarget* foe = target_of(s, c);
    if (s.target && !foe) {
      s.step = 3;
    } else {
      const int x = foe ? foe->x : c.cam_x + (s.left ? -0x40 : c.view_w + 0x40);
      const int y = foe ? foe->y : c.cam_y + 0xA0 + (s.param & 1 ? 0x40 : 0);
      s.angle = turn_to(s.angle & 0xFFF, angle_to(s, x, y), limit);
    }
    if (++s.t > 0x60) s.step = 3;
  } else {
    wobble();
    if (off_screen(s, c)) { s.alive = false; return; }
  }
  aim(s, s.angle, FX(4));
  move(s);
  play(s, kFireball);
  // Its trail: eight copies, each stretched along its way and shrinking.
  HandShot::Grain g;
  g.x = px(s);
  g.y = py(s);
  g.vx = s.angle;
  g.a = 0x100;
  g.b = 0x80;
  g.c = std::clamp(s.frame - 1, 0, 7);
  s.grains.push_back(g);
  if (s.grains.size() > 8) s.grains.erase(s.grains.begin());
  for (HandShot::Grain& k : s.grains) {
    k.a -= 16;
    k.b = std::max(4, k.b - 12);
    auto corner = [&](int a, int r, int& x, int& y) {
      x = k.x + (((icos(k.vx + a) * r) >> 12) * k.a >> 8);
      y = k.y - (((isin(k.vx + a) * r) >> 12) * k.a >> 8);
    };
    int x[4], y[4];
    corner(-0x200, 11, x[0], y[0]);
    corner(-0x734, 25, x[1], y[1]);
    corner(0x200, 11, x[2], y[2]);
    corner(0x734, 25, x[3], y[3]);
    const size_t at = size_t(k.c) * 2;
    const int u = kSpiritUv.loaded() ? kSpiritUv[at] : 0, v = kSpiritUv.loaded() ? kSpiritUv[at + 1] : 0;
    all.fx.quad(page(0x1A, u, v, 31, 15, 0x19F), x, y, grey(k.b), blend_mode::QUARTER, 2);
  }
  s.turn = (s.left ? 0x800 - s.angle : s.angle) & 0xFFF;
  s.turn = -s.turn & 0xFFF;
  shared(all, s, "dra9", s.frame, 0x8000 | 0x19F, blend_mode::QUARTER, 2);
}

void step_soul_steal(HandShot& s, HandShots& all, HandContext& c) {
  // The screen darkens to red and everything on it that can be struck is
  // struck once; what it takes comes to him as orbs (soul_orb).
  if (s.step == 0) {
    s.stats = c.spell_stats(spell::SOUL_STEAL);
    s.stats.hitbox_state |= 0x80;
    box(s, 1, 1);
    s.t = 4;
    s.step = 1;
    s.shade = 0x80;
  } else if (s.t > 0 && --s.t == 0) {
    no_box(s);
  }
  s.x = c.player->x;
  s.y = c.player->y;
  s.radius += 12;
  s.shade -= 2;
  if (s.shade <= 0) { s.alive = false; return; }
  FxPrim& p = all.fx.box(-64, 0, 1024, 256, {s.shade / 2, 0, 0}, blend_mode::ADD, 2);
  p.screen = true;
  for (int i = 0; i < 32; ++i) {
    const int a0 = i * 0x80, a1 = a0 + 0x80, r = s.radius;
    all.fx.line(px(s) + ((icos(a0) * r) >> 12), py(s) - ((isin(a0) * r) >> 12), px(s) + ((icos(a1) * r) >> 12),
                py(s) - ((isin(a1) * r) >> 12), {s.shade, 0, s.shade / 4}, {s.shade, 0, s.shade / 4}, blend_mode::ADD, 2);
  }
}

const GameTable<uint16_t> kSoulAngles("weapon.soul_angles", 8);
const GameTable<int16_t> kSoulPictures("weapon.soul_pictures", 48);
const GameTable<uint8_t> kSoulPoses("weapon.soul_poses", 14);

void step_orb(HandShot& s, HandShots& all, HandContext& c) {
  // A soul drawn out of an enemy: it flies off away from him, then homes on
  // him, turning harder and flying faster, and gives him 8 HP.
  const Player& p = *c.player;
  const int px_ = fx_floor(p.x), py_ = fx_floor(p.y);
  if (s.step == 0) {
    const int away = kSoulAngles.loaded() ? kSoulAngles[size_t(rnd(c, 8))] : 0x820 + rnd(c, 0x1E0);
    const bool low = py(s) - c.cam_y > 112, behind = px(s) < px_;
    s.angle = angle_to(s, px_, py_) + (low != behind ? away : -away);
    s.speed = 0x400;
    s.step = 1;
    return;
  }
  ++s.t;
  const int x0 = px(s), y0 = py(s);
  if (s.t > 16 && std::abs(x0 - px_) < 12 && std::abs(y0 - py_) < 24) {
    c.heal += 8;
    s.alive = false;
    return;
  }
  if (s.t > 0x200) { s.alive = false; return; }
  if (s.a < 0x200) s.a += 2;
  if (s.speed < 0x800) s.speed += 4;
  s.angle = turn_to(s.angle & 0xFFF, angle_to(s, px_, py_), s.a);
  aim(s, s.angle, fx(s.speed) << 8);
  move(s);
  if (kSoulPoses.loaded()) {
    if (s.pose_t == 0) s.pose_t = kSoulPoses[size_t(s.pose) * 2];
    else if (--s.pose_t == 0) {
      s.pose = (s.pose + 1) % 6;
      s.pose_t = kSoulPoses[size_t(s.pose) * 2];
    }
  }
  const int x = px(s), y = py(s);
  const size_t row = kSoulPoses.loaded() ? (size_t(kSoulPoses[size_t(s.pose) * 2 + 1]) - 1) % 6 * 8 : 0;
  if (kSoulPictures.loaded()) {
    auto n = [&](size_t i) { return int(kSoulPictures[row + i]); };
    const int l = x + n(0), t = y + n(1), r = l + n(2), b = t + n(3);
    all.fx.quad(page(0x18, n(4), n(5), n(6) - n(4), n(7) - n(5), 0x194), {l, r, l, r}, {t, t, b, b}, grey(128), 0, 2);
  } else {
    all.fx.box(x - 4, y - 4, 8, 8, {160, 200, 255}, blend_mode::ADD, 2);
  }
}

void step_blood(HandShot& s, HandShots& all, HandContext& c) {
  // Blood from a cut: falls in drops; with Dark Metamorphosis on, a drop
  // that touches him gives 8 HP back.
  if (s.step == 0) {
    for (int i = 0; i < 8; ++i) {
      HandShot::Grain g;
      g.x = s.x;
      g.y = s.y;
      g.vx = (rnd_fx(c, FX(2)) + FX(0.25)) * (s.left ? -1 : 1);
      g.vy = -rnd_fx(c, FX(3));
      s.grains.push_back(g);
    }
    s.t = 40;
    s.step = 1;
  }
  if (--s.t <= 0) { s.alive = false; return; }
  const Rect him = c.player->hurtbox();
  for (HandShot::Grain& g : s.grains) {
    if (g.a) continue;
    g.x += g.vx;
    g.y += g.vy;
    g.vy += FX(0.15625);
    const int x = fx_floor(g.x), y = fx_floor(g.y);
    if (c.metamorphosis && !s.n && overlaps(Rect{x - 2, y - 2, 4, 4}, him)) {
      c.heal += 8;
      s.n = 1;
      g.a = 1;
      continue;
    }
    all.fx.box(x, y, 2, 2, {std::min(255, 60 + s.t * 5), 0, 8}, 0);
  }
}

}  // namespace

bool HandShots::throw_sub(int sub, HandContext& c) {
  const Player& p = *c.player;
  ShotKind kind = ShotKind::None;
  switch (sub) {
    case subweapon::AXE: kind = ShotKind::Axe; break;
    case subweapon::CROSS: kind = ShotKind::Cross; break;
    case subweapon::BIBLE: kind = ShotKind::Bible; break;
    case subweapon::REBOUND_STONE: kind = ShotKind::Stone; break;
    case subweapon::VIBHUTI: kind = ShotKind::Vibhuti; break;
    case subweapon::AGUNEA: kind = ShotKind::Agunea; break;
    default: return false;
  }
  HandShot& s = add(kind, c);
  s.sub = sub;
  s.stats = c.sub_stats(sub);
  take_slot(s, false);
  switch (kind) {
    case ShotKind::Axe:
      s.vx = FX(2) * dir(s);
      s.vy = -FX(6);
      s.angle = s.left ? 0xC00 : 0x400;
      if (p.state != PlayerState::Crouch) s.y -= fx_from_int(12);
      s.shade = 0x7F;  // its swishes' volume
      rq::shots::box(s, 12, 12);
      break;
    case ShotKind::Cross: s.left = false; return true;
    case ShotKind::Bible: rq::shots::box(s, 6, 6); return true;
    case ShotKind::Stone: {
      s.angle = (s.left ? 0x980 : 0xE80) + rnd(c, 0x80) - 0x40;
      rq::shots::box(s, 4, 4);
      if (solid(c, px(s), py(s))) s.a = 4;
      aim(s, s.angle, FX(4));
      HandShot::Grain leg;
      leg.x = leg.vx = px(s);
      leg.y = leg.vy = py(s);
      leg.a = 20;
      leg.b = 0xFF;
      s.grains.push_back(leg);
      break;
    }
    case ShotKind::Agunea: {
      const Rect body = p.hurtbox();
      s.y = body.empty() ? s.y - fx_from_int(8) : fx_from_int(body.y + body.h / 2 - 8);
      s.a = px(s);
      s.b = py(s);
      s.vx = FX(6) * dir(s);
      rq::shots::box(s, 4, 4, 4, 0);
      c.shimmers.push_back(hero_light::AGUNEA);
      break;
    }
    default: break;
  }
  c.sound(sfx::WEAPON_SWISH_C);
  return true;
}

bool HandShots::use_item(int item, int hand, HandContext& c) {
  return start_thrown(item, hand, *this, c) || start_move(item, hand, *this, c) || start_rod(item, hand, *this, c);
}

void HandShots::cast(int n, HandContext& c) {
  ShotKind kind = ShotKind::None;
  switch (n) {
    case spell::HELLFIRE: kind = ShotKind::Hellfire; break;
    case spell::SUMMON_SPIRIT: case spell::TETRA_SPIRIT: kind = ShotKind::Summon; break;
    case spell::SOUL_STEAL: kind = ShotKind::SoulSteal; break;
    case spell::DARK_METAMORPHOSIS: kind = ShotKind::Aura; break;
    default: return;
  }
  HandShot& s = add(kind, c);
  s.loose = true;
  s.param = n == spell::TETRA_SPIRIT;
}

void HandShots::soul_orb(int x, int y, HandContext& c) {
  HandShot& s = add(ShotKind::Orb, c);
  s.loose = true;
  s.x = fx_from_int(x);
  s.y = fx_from_int(y);
}

void HandShots::blood(int x, int y, HandContext& c) {
  HandShot& s = add(ShotKind::Blood, c);
  s.loose = true;
  s.x = fx_from_int(x);
  s.y = fx_from_int(y);
  // It flies on past the enemy or back at him, one or the other.
  s.left = rnd(c, 2) ? c.player->facing_left : !c.player->facing_left;
}

void HandShots::swing(HandContext& c) {
  const Player& p = *c.player;
  const WeaponData::Equip* e = c.weapons && p.swing.active && p.swing.data && !p.swing.failed ? c.weapons->equip(p.swing.item) : nullptr;
  const WeaponData::Weapon* w = e ? c.weapons->weapon(e->weapon) : nullptr;
  if (!w) { swing_pose_ = -1; return; }
  SwingFrame f;
  f.item = p.swing.item;
  f.hand = p.swing.hand;
  f.file = e->weapon / WeaponData::PER_FILE;
  f.record = e->weapon % WeaponData::PER_FILE;
  f.param = e->param;
  f.variant = int(p.anim.anim) - w->first_anim;
  f.pose = p.anim.pose;
  f.started = p.swing.id != swing_seen_;
  f.first_of_pose = f.started || f.pose != swing_pose_;
  swing_seen_ = p.swing.id;
  swing_pose_ = f.pose;
  if (f.variant >= 0 && f.variant < 7) swing_effects(f, *this, c);
}

void HandShots::step(HandShot& s, HandContext& c) {
  switch (s.kind) {
    case ShotKind::Ghost: case ShotKind::Puff: case ShotKind::Spark: step_common(s, *this, c); break;
    case ShotKind::Orb: step_orb(s, *this, c); break;
    case ShotKind::Blood: step_blood(s, *this, c); break;
    case ShotKind::Burst: if (--s.t <= 0) s.alive = false; break;
    case ShotKind::Axe: step_axe(s, *this, c); break;
    case ShotKind::Cross: step_cross(s, *this, c); break;
    case ShotKind::CrossMote: step_cross_mote(s, *this, c); break;
    case ShotKind::Bible: step_bible(s, *this, c); break;
    case ShotKind::BibleGlow: {
      s.shade -= 8;
      if (++s.t > 6) { s.alive = false; break; }
      const int x = px(s), y = py(s);
      fx.quad(page(0x1C, 0x20, 0, 16, 16, 0x19D), {x - 8, x + 8, x - 8, x + 8}, {y - 8, y - 8, y + 8, y + 8},
              grey(s.shade), blend_mode::HALF, s.param);
      break;
    }
    case ShotKind::Stone: step_stone(s, *this, c); break;
    case ShotKind::Vibhuti: step_vibhuti(s, *this, c); break;
    case ShotKind::Agunea: step_agunea(s, *this, c); break;
    case ShotKind::Bolt: step_bolt(s, *this, c); break;
    case ShotKind::Hellfire: step_hellfire(s, *this, c); break;
    case ShotKind::SmallFire: step_small_fire(s, *this, c); break;
    case ShotKind::BigFire: step_big_fire(s, *this, c); break;
    case ShotKind::Summon: step_summon(s, *this, c); break;
    case ShotKind::Spirit: step_spirit(s, *this, c); break;
    case ShotKind::SoulSteal: step_soul_steal(s, *this, c); break;
    case ShotKind::RedGlow: {  // where he went, a thin red column
      if (--s.t <= 0) { s.alive = false; break; }
      if (s.t & 1) fx.box(fx_floor(c.player->x) - 3, c.cam_y, 6, 240, {192, 64, 64}, blend_mode::ADD, 2);
      break;
    }
    case ShotKind::Aura: {  // the ripple going out as Dark Metamorphosis takes hold
      if (++s.t > 32) { s.alive = false; break; }
      const int lit = 0x80 - s.t * 4, r = s.t * 3;
      for (int i = 0; i < 24; ++i) {
        const int a0 = i * 0x1000 / 24, a1 = (i + 1) * 0x1000 / 24;
        fx.line(px(s) + ((icos(a0) * r) >> 12), py(s) - ((isin(a0) * r) >> 12), px(s) + ((icos(a1) * r) >> 12),
                py(s) - ((isin(a1) * r) >> 12), {lit, 0, lit / 2}, {lit, 0, lit / 2}, blend_mode::ADD);
      }
      break;
    }
    default:
      if (!step_thrown(s, *this, c) && !step_move(s, *this, c) && !step_rod(s, *this, c)) s.alive = false;
      break;
  }
}

void HandShots::update(HandContext& c) {
  fx.clear();
  const bool held = holds_world();
  if (held) fx.prims = still_;  // what stands still keeps its last picture
  else still_.clear();
  swing(c);
  const rq::fx along = fx_from_int(c.cam_x - cam_x_), down = fx_from_int(c.cam_y - cam_y_);
  cam_x_ = c.cam_x;
  cam_y_ = c.cam_y;
  if (along || down)
    for (HandShot& s : shots) {
      if (!s.pinned) continue;
      s.x += along;
      s.y += down;
      for (HandShot::Grain& g : s.grains) { g.x += along; g.y += down; }
    }
  for (HandShot& s : made_) shots.push_back(std::move(s));
  made_.clear();
  for (size_t i = 0; i < shots.size(); ++i) {
    HandShot& s = shots[i];
    if (!s.alive) continue;
    // While a spell keeps the world still only its own pieces go on.
    const bool of_rod = s.kind >= ShotKind::RodShield && s.kind <= ShotKind::BlessingRing;
    if (held && !s.blocking && s.kind != ShotKind::Spirit && !of_rod) continue;
    const size_t drawn = fx.prims.size();
    step(s, c);
    if (!held && !s.blocking && !of_rod) still_.insert(still_.end(), fx.prims.begin() + long(drawn), fx.prims.end());
    ++s.age;
    s.hit = 0;
  }
  std::erase_if(shots, [](const HandShot& s) { return !s.alive; });
}

}  // namespace rq
