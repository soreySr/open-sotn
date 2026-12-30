#include "requiem/hud.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>

#include "requiem/status.h"
#include "requiem/touch_controls.h"
#include "requiem/trig.h"

namespace rq {

bool load_hud_layout(const std::string& path, HudLayout& out, std::string& error) {
  std::ifstream f(path);
  if (!f) { error = "no " + path; return false; }
  HudLayout l;
  int sprites = 0, sparkles = 0, texts = 0, mist_tables = 0, mist_palettes = 0;
  bool angles = false;
  std::string line;
  while (std::getline(f, line)) {
    if (line.empty() || line[0] == '#') continue;
    std::istringstream in(line);
    std::string word;
    int i = 0;
    in >> word;
    if (word == "sprite" && in >> i && i >= 0 && i < 14) {
      HudLayout::Sprite& s = l.sprites[size_t(i)];
      if (in >> s.x >> s.y >> s.w >> s.h >> s.palette >> s.mode) ++sprites;
    } else if (word == "sparkle" && in >> i && i >= 0 && i < 14) {
      if (in >> l.sparkle_palettes[size_t(i)]) ++sparkles;
    } else if (word == "text" && in >> i && i >= 0 && i < 4) {
      if (in >> l.texts[size_t(i)].palette >> l.texts[size_t(i)].v) ++texts;
    } else if (word == "angles") {
      angles = true;
      for (int& a : l.angles) if (!(in >> a)) angles = false;
    } else if (word == "mist_palette") {
      std::string name;
      in >> name;
      const int k = name == "start" ? 0 : name == "form" ? 1 : name == "gas" ? 2 : name == "unform" ? 3 : -1;
      int got = 0, c = 0;
      while (k >= 0 && got < 16 && in >> c) l.mist_palettes[size_t(k)][size_t(got++)] = uint16_t(c);
      if (got == 16) ++mist_palettes;
    } else if (word == "mist_order_left" || word == "mist_order_right" || word == "mist_size" ||
               word == "mist_follow") {
      int* v = word == "mist_order_left" ? l.mist_order_left.data()
               : word == "mist_order_right" ? l.mist_order_right.data()
               : word == "mist_size" ? l.mist_size.data() : l.mist_follow.data();
      const int n = word == "mist_size" || word == "mist_follow" ? 32 : 8;
      int got = 0;
      while (got < n && in >> v[got]) ++got;
      if (got == n) ++mist_tables;
    }
  }
  if (sprites != 14 || sparkles != 14 || texts != 4 || !angles) {
    error = path + ": incomplete (import the disc again)";
    return false;
  }
  l.mist_loaded = mist_tables == 4 && mist_palettes == 4;
  l.loaded = true;
  out = l;
  return true;
}

SafeMargins safe_margins(const TouchRect& picture, const TouchRect& safe) {
  if (picture.h <= 0) return {};
  const float scale = picture.h / SCREEN_H;
  const auto px = [&](float hidden) { return hidden > 0 ? int(std::ceil(hidden / scale - 0.01f)) : 0; };
  return {px(safe.x - picture.x), px(safe.y - picture.y), px(picture.x + picture.w - safe.x - safe.w)};
}

HudShift hud_shift(const HudLayout& layout, const SafeMargins& margins) {
  const HudLayout::Sprite& orb = layout.sprites[4];
  return {margins.left + HUD_EDGE - orb.x, margins.top + HUD_EDGE - orb.y};
}

// --- per-frame state -------------------------------------------------------

int HudState::rand8() {
  rng = rng * 1103515245u + 12345u;
  return int(rng >> 16) & 0xFF;
}

int HudState::hp_colours(const Status& s) const {
  const int shown = display_hp < 0 ? s.hp : display_hp;
  return shown == s.hp_max ? 2 : shown <= s.hp_max / 4 ? 3 : 1;
}

void HudState::update(const Status& s, bool has_subweapon) {
  ++clock;
  // The HP shown catches up with the real HP.
  if (display_hp < 0) display_hp = s.hp;
  const int diff = held ? 0 : s.hp - display_hp;
  if (held) --held;
  if (diff > 10 || diff < -10) display_hp += diff / 10;
  else if (diff > 0) ++display_hp;
  else if (diff < 0) --display_hp;

  // The sub-weapon box's sparkle: after a random wait it plays its fourteen
  // pictures one a frame, a random 1-8 times in a row.
  if (sparkle_runs == 0) {  // first time: as DrawHud sets it up
    sparkle = 0;
    sparkle_wait = rand8() + 8;
    sparkle_runs = (rand8() & 7) + 1;
  }
  if (!has_subweapon) return;
  if (--sparkle_wait == 0) {
    if (++sparkle == 0xF) {
      sparkle = 0;
      sparkle_wait = rand8() + 8;
      if (--sparkle_runs) { sparkle = 1; sparkle_wait = 1; }
      else sparkle_runs = (rand8() & 7) + 1;
    } else {
      sparkle_wait = 1;
    }
  }
}

// --- drawing ---------------------------------------------------------------

namespace {

const SpriteSet* hud_set(const SpriteBank& bank) { return bank.find("hud"); }

void draw_frame(Framebuffer& fb, const SpriteBank& bank, int frame, int x, int y, int palette = 0, int blend = 0, int shade = -1) {
  const SpriteSet* set = hud_set(bank);
  if (!set) return;
  SpriteDraw d;
  d.palette = palette;
  d.blend = blend;
  d.opacity = shade;
  draw_sprite(fb, bank.palettes, *set, frame, x, y, d);
}

// The MP gauge: the strip's first `rows` rows, turned so that the strip's
// rows run left to right and its columns bottom to top.
void draw_mp_gauge(Framebuffer& fb, const SpriteBank& bank, const HudLayout::Sprite& sp, int rows, const HudShift& at) {
  const SpriteSet* set = hud_set(bank);
  if (!set || !set->has_frame(hud_frame::SPRITE + 5)) return;
  const SpriteSet::Part& part = set->frames[hud_frame::SPRITE + 5][0];
  const auto* pal = bank.palettes.find(sp.palette);
  if (!pal) return;
  for (int v = 0; v < std::min(rows, part.h); ++v)
    for (int u = 0; u < part.w; ++u) {
      const uint16_t c = (*pal)[part.index[size_t(v) * size_t(part.w) + size_t(u)] & 15];
      if (!c) continue;
      const int x = at.x + sp.x + v, y = at.y + sp.y + part.w - 1 - u;
      if (x >= 0 && y >= 0 && x < fb.width() && y < fb.height()) fb.put(x, y, psx_rgb(c));
    }
}

}  // namespace

void draw_hud(Framebuffer& fb, const SpriteBank& bank, const HudLayout& layout, const HudState& state,
              const Status& s, int subweapon, int reserve, const SafeMargins& margins) {
  if (!layout.loaded || !hud_set(bank)) return;
  const auto& sp = layout.sprites;
  const HudShift at = hud_shift(layout, margins);
  // The frames: HP orb, then the sub-weapon box.
  draw_frame(fb, bank, hud_frame::SPRITE + 4, at.x, at.y);
  draw_frame(fb, bank, hud_frame::SPRITE + 3, at.x, at.y);
  // MP: mp * 50 / mp_max rows of the gauge, in the glowing palette when full.
  constexpr int kFull = 50, kGlowing = 0x162;
  const int rows = s.mp_max > 0 ? s.mp * kFull / s.mp_max : 0;
  HudLayout::Sprite gauge = sp[5];
  if (rows >= kFull && bank.palettes.find(kGlowing)) gauge.palette = kGlowing;
  draw_mp_gauge(fb, bank, gauge, rows, at);

  // The sub-weapon: its icon added in, the sparkle, the corner piece.
  const auto held = [&](int which, int x) {
    draw_frame(fb, bank, hud_frame::ICON + which, x + sp[0].x, at.y + sp[0].y, 0x8000 | sp[0].palette, blend_mode::ADD);
    if (state.sparkle > 0)
      draw_frame(fb, bank, hud_frame::SPARKLE + state.sparkle - 1, x + sp[1].x, at.y + sp[1].y);
    draw_frame(fb, bank, hud_frame::SPRITE + 2, x, at.y);
  };
  if (subweapon > 0 && subweapon < 10) held(subweapon, at.x);

  // The one in reserve, beside it: the box's round end and all that is in it
  // drawn again further right, then let through what was there before.
  if (reserve > 0 && reserve < 10) {
    const int left = std::clamp(at.x + sp[0].x - 2 + HUD_RESERVE, 0, fb.width());
    const int right = std::clamp(at.x + std::max(sp[3].x + sp[3].w, sp[0].x + sp[0].w) + HUD_RESERVE, 0, fb.width());
    const int foot = std::clamp(at.y + sp[3].y + sp[3].h + 8, 0, fb.height());
    std::vector<uint32_t> before(size_t(right) * size_t(foot));
    for (int y = 0; y < foot; ++y)
      for (int x = 0; x < right; ++x) before[size_t(y) * size_t(right) + size_t(x)] = fb.get(x, y);
    draw_frame(fb, bank, hud_frame::SPRITE + 3, at.x + HUD_RESERVE, at.y);
    held(reserve, at.x + HUD_RESERVE);
    const auto part = [](int was, int is) { return uint8_t(was + (is - was) * HUD_RESERVE_SHOWS / 256); };
    for (int y = 0; y < foot; ++y)
      for (int x = 0; x < right; ++x) {
        const uint32_t was = before[size_t(y) * size_t(right) + size_t(x)], is = fb.get(x, y);
        if (was == is) continue;
        fb.put(x, y, x < left ? was : rgb(part(red(was), red(is)), part(green(was), green(is)), part(blue(was), blue(is))));
      }
  }

  // HP: up to four digits, leading zeros hidden; spread out below 100.
  // Their colours follow how much is left (HudState::hp_colours).
  const int hp = std::max(0, std::min(9999, state.display_hp < 0 ? s.hp : state.display_hp));
  int x0, spacing, hidden;
  if (hp > 999) { hidden = 0; spacing = 6; x0 = 3; }
  else if (hp > 99) { hidden = 1; spacing = 6; x0 = 0; }
  else { spacing = 7; x0 = 8 - 14; hidden = hp > 9 ? 2 : 3; }
  const int hp_digits[4] = {hp / 1000, hp / 100 % 10, hp / 10 % 10, hp % 10};
  for (int k = 0; k < 4; ++k)
    if (k >= hidden || k == 3) draw_frame(fb, bank, hud_frame::HP_DIGIT + hp_digits[k], at.x + x0 + spacing * k, at.y + sp[6].y);

  // Hearts: four digits 4 px apart, leading zeros hidden. They flicker while
  // there are enough of them for the sub-weapon he carries.
  constexpr int kFlicker = 0x193;
  const int heart_palette = state.enough_hearts && !(state.clock & 2) && bank.palettes.find(kFlicker) ? kFlicker : sp[10].palette;
  const int hearts = std::max(0, std::min(9999, s.hearts));
  int hx;
  if (hearts > 999) { hidden = 0; hx = 0x3B; }
  else if (hearts > 99) { hidden = 1; hx = 0x37; }
  else { hx = 0x33; hidden = hearts > 9 ? 2 : 3; }
  const int heart_digits[4] = {hearts / 1000, hearts / 100 % 10, hearts / 10 % 10, hearts % 10};
  for (int k = 0; k < 4; ++k)
    if (k >= hidden || k == 3)
      draw_frame(fb, bank, hud_frame::HEART_DIGIT + heart_digits[k], at.x + hx + 4 * k, at.y + sp[10].y, 0x8000 | heart_palette);
}

// --- announcements ---------------------------------------------------------

void Announcement::start(int k, int room_x, int room_y, const HudLayout& layout) {
  *this = Announcement{};
  kind = k;
  x = room_x;
  y = room_y - 48;
  angles = layout.angles;
  step = 1;
}

void Announcement::update() {
  opens = false;
  switch (step) {
    case 1:  // gather and fade in
      spread_y -= 8;
      spread_x -= 8;
      alpha = std::min(alpha + 6, 0xFF);
      if (spread_x < 0) spread_x = 0;
      if (spread_y < 0) {
        spread_y = 0;
        timer = 0x20;
        solid = true;
        step = 2;
      }
      break;
    case 2:  // hold, with a small wobble
      spread_y = 8;
      spread_x = 4;
      if (--timer == 0) { solid = false; step = 3; opens = true; }
      break;
    case 3:  // stretch away and fade out
      spread_y += 0x10;
      spread_x += 2;
      alpha = std::max(alpha - 6, 0);
      if (spread_y > 0x200) done = true;
      break;
    default: break;
  }
  for (int i = 0; i < 14; ++i) angles[size_t(i)] = (angles[size_t(i)] + sweep) & 0xFFFF;
}

namespace {

// One triangle of a textured quad, PlayStation style: texture coordinates
// interpolated straight across the screen triangle (no perspective).
template <typename Texel>
void textured_triangle(Framebuffer& fb, const double (&x)[3], const double (&y)[3], const double (&u)[3],
                       const double (&v)[3], Texel texel) {
  double area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
  if (area == 0) return;
  // Pixels whose centres lie inside, with the top-left fill rule for centres
  // exactly on an edge, so triangles sharing an edge never both draw it (the
  // pieces are added to the screen, and a pixel drawn twice would show).
  const double sign = area > 0 ? 1.0 : -1.0;
  area *= sign;
  auto top_left = [&](int a, int b) {
    const double ex = x[b] - x[a], ey = y[b] - y[a];
    return sign > 0 ? (ey < 0 || (ey == 0 && ex > 0)) : (ey > 0 || (ey == 0 && ex < 0));
  };
  const bool tl[3] = {top_left(1, 2), top_left(2, 0), top_left(0, 1)};
  const int minx = std::max(0, int(std::floor(std::min({x[0], x[1], x[2]}))));
  const int maxx = std::min(fb.width() - 1, int(std::ceil(std::max({x[0], x[1], x[2]}))));
  const int miny = std::max(0, int(std::floor(std::min({y[0], y[1], y[2]}))));
  const int maxy = std::min(fb.height() - 1, int(std::ceil(std::max({y[0], y[1], y[2]}))));
  for (int py = miny; py <= maxy; ++py)
    for (int px = minx; px <= maxx; ++px) {
      const double cx = px + 0.5, cy = py + 0.5;
      const double e0 = sign * ((x[1] - cx) * (y[2] - cy) - (x[2] - cx) * (y[1] - cy));
      const double e1 = sign * ((x[2] - cx) * (y[0] - cy) - (x[0] - cx) * (y[2] - cy));
      const double e2 = area - e0 - e1;
      if (e0 < 0 || e1 < 0 || e2 < 0) continue;
      if ((e0 == 0 && !tl[0]) || (e1 == 0 && !tl[1]) || (e2 == 0 && !tl[2])) continue;
      const double w0 = e0 / area, w1 = e1 / area, w2 = 1 - w0 - w1;
      texel(px, py, w0 * u[0] + w1 * u[1] + w2 * u[2], w0 * v[0] + w1 * v[1] + w2 * v[2]);
    }
}

}  // namespace

void draw_announcement(Framebuffer& fb, const SpriteBank& bank, const HudLayout& layout, const Announcement& a,
                       int cam_x, int cam_y) {
  const SpriteSet* set = hud_set(bank);
  if (a.done || a.step == 0 || !set || !layout.loaded || !set->has_frame(hud_frame::TEXT + a.kind)) return;
  const SpriteSet::Part& part = set->frames[size_t(hud_frame::TEXT + a.kind)][0];
  const auto* pal = bank.palettes.find(part.palette);
  if (!pal) return;
  // Colour: the texture times alpha / 128 (128 = as is), added to what's
  // behind; while held, drawn solid as it is.
  auto texel = [&](int px, int py, double fu, double fv) {
    const int u = int(fu), v = int(fv);
    if (u < 0 || v < 0 || u >= part.w || v >= part.h) return;
    const uint16_t c = (*pal)[part.index[size_t(v) * size_t(part.w) + size_t(u)] & 15];
    if (!c) return;
    const uint32_t t = psx_rgb(c);
    if (a.solid) { fb.put(px, py, t); return; }
    const uint32_t b = fb.get(px, py);
    auto add = [&](int back, int front) { return uint8_t(std::min(255, back + front * a.alpha / 128)); };
    fb.put(px, py, rgb(add(red(b), red(t)), add(green(b), green(t)), add(blue(b), blue(t))));
  };
  // Fourteen strips 8 px wide; each is slanted, its bottom edge taking the
  // texture one strip to the left of its top edge. Corners move with the wave.
  const int left = a.x - cam_x - 176 + 0x80, top = a.y - cam_y;
  for (int i = 0; i < 14; ++i) {
    auto offset = [&](int angle, int& dx, int& dy) {
      dy = -(isin(angle & 0xFFF) >> 5) * a.spread_y / 256;
      dx = (icos(angle & 0xFFF) >> 5) * a.spread_x / 256;
    };
    int dx0, dy0, dx1, dy1;
    offset(a.angles[size_t(i)], dx0, dy0);
    offset(a.angles[size_t(i + 1)], dx1, dy1);
    double u0 = i * 8, u1 = (i + 1) * 8, u2 = (i - 1) * 8, u3 = i * 8;
    if (i == 0) u2 = 0;
    if (i == 13) u1 = u0;
    const double X[4] = {double(left + dx0 + int(u0)), double(left + dx1 + int(u1)), double(left + dx0 + int(u2)),
                         double(left + dx1 + int(u3))};
    const double Y[4] = {double(top + dy0), double(top + dy1), double(top + 24 + dy0), double(top + 24 + dy1)};
    const double U[4] = {u0, u1, u2, u3}, V[4] = {0, 0, 24, 24};
    textured_triangle(fb, {X[0], X[1], X[2]}, {Y[0], Y[1], Y[2]}, {U[0], U[1], U[2]}, {V[0], V[1], V[2]}, texel);
    textured_triangle(fb, {X[1], X[3], X[2]}, {Y[1], Y[3], Y[2]}, {U[1], U[3], U[2]}, {V[1], V[3], V[2]}, texel);
  }
}

}  // namespace rq
