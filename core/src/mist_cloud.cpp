#include "requiem/mist_cloud.h"

#include <algorithm>
#include <cmath>

#include "requiem/hud.h"
#include "requiem/player.h"
#include "requiem/trig.h"

namespace rq {

namespace {

// The current frame's box (room px), as the original's star of eight pieces
// sees it: the corners and side middles of the frame's picture rectangle,
// mirrored when facing left. Without your disc's animations: the body's
// standing box.
struct Star { int x0[8], y0[8], x1[8], y1[8]; int cx, cy, side, top, w, h; };

Star frame_star(const Player& p, int was = -1) {
  int bx = -8, by = -24, w = 16, h = 48;
  if (const PlayerAnimData* d = p.anim.data) {
    const int f = was >= 0 ? was : p.anim.frame();
    const FrameSet set = was >= 0 ? FrameSet::Alucard : frame_set_of(p.anim.anim);
    const std::vector<PlayerAnimData::Box>* boxes =
        set == FrameSet::Bat ? &d->bat_frames : set == FrameSet::Alucard ? &d->frames : nullptr;
    if (boxes && f > 0 && f < int(boxes->size()) && (*boxes)[size_t(f)].w > 0) {
      const PlayerAnimData::Box& b = (*boxes)[size_t(f)];
      bx = b.x; by = b.y; w = b.w; h = b.h;
    }
  }
  const int px = fx_floor(p.x), py = fx_floor(p.y);
  const int s3 = p.facing_left ? px - bx : px + bx;
  auto X = [&](int off) { return p.facing_left ? s3 - off : s3 + off; };
  const int T = py + by;
  Star s{};
  const int xs0[8] = {X(0), X(w / 2), X(w), X(w), X(w), X(w / 2), X(0), X(0)};
  const int xs1[8] = {X(w / 2), X(w), X(w), X(w), X(w / 2), X(0), X(0), X(0)};
  const int ys0[8] = {T, T, T, T + h / 2, T + h, T + h, T + h, T + h / 2};
  const int ys1[8] = {T, T, T + h / 2, T + h, T + h, T + h, T + h / 2, T};
  for (int k = 0; k < 8; ++k) { s.x0[k] = xs0[k]; s.y0[k] = ys0[k]; s.x1[k] = xs1[k]; s.y1[k] = ys1[k]; }
  s.cx = X(w / 2);
  s.cy = T + h / 2;
  s.side = s3;
  s.top = T;
  s.w = w;
  s.h = h;
  return s;
}

// Ring point i on the star's outline: a corner for even i, a side's middle
// for odd i, in the disc's order for the facing.
void ring_spot(const Star& s, const HudLayout& t, bool facing_left, int i, int& x, int& y) {
  const int k = (facing_left ? t.mist_order_left : t.mist_order_right)[size_t(i >> 1)] & 7;
  if (!(i & 1)) {
    x = facing_left ? s.x0[k] : s.x1[k];
    y = facing_left ? s.y0[k] : s.y1[k];
  } else {
    x = (s.x0[k] + s.x1[k]) / 2;
    y = (s.y0[k] + s.y1[k]) / 2;
  }
}

// Notes which picture is stretched over the ring, and where on it each point
// and the middle lie.
void note_picture(MistCloud& m, const Star& s, const HudLayout& t, const Player& p, int was = -1) {
  m.frame = was >= 0 ? was : p.anim.data ? p.anim.frame() : 0;
  m.as_bat = was < 0 && frame_set_of(p.anim.anim) == FrameSet::Bat;
  m.mid_u = s.w / 2;
  m.mid_v = s.h / 2;
  for (int i = 0; i < 16; ++i) {
    int x, y;
    ring_spot(s, t, p.facing_left, i, x, y);
    m.ring[size_t(i)].u = std::abs(x - s.side);
    m.ring[size_t(i)].v = y - s.top;
  }
}

int isqrt(int v) { return v <= 0 ? 0 : int(std::sqrt(double(v))); }

// One shade of each 5-bit channel toward the target (func_800EA720).
uint16_t shade_toward(uint16_t target, uint16_t col) {
  for (int shift : {0, 5, 10}) {
    const int t = (target >> shift) & 31, c = (col >> shift) & 31;
    if (t > c) col = uint16_t(col + (1 << shift));
    if (t < c) col = uint16_t(col - (1 << shift));
  }
  return col;
}

}  // namespace

void MistCloud::start(const Player& p, const HudLayout& t, bool gas, int was) {
  const uint32_t keep = rng;
  *this = MistCloud{};
  rng = keep;
  auto rnd = [this]() { rng = rng * 1103515245u + 12345u; return int(rng >> 16) & 0xFFF; };
  for (int& ph : phase) ph = rnd();
  level.fill(0xEF);
  const Star s = frame_star(p, was);
  for (int i = 0; i < 16; ++i) {
    Point& pt = ring[size_t(i)];
    int x, y;
    ring_spot(s, t, p.facing_left, i, x, y);
    pt.x = fx_from_int(x);
    pt.y = fx_from_int(y);
    pt.angle1 = i * 4096 / 16;
    pt.angle2 = i << 9;
    pt.size = isqrt((x - s.cx) * (x - s.cx) + (y - s.cy) * (y - s.cy));
  }
  cur_x = s.cx - fx_floor(p.x);
  cur_y = s.cy - fx_floor(p.y);
  mid_x = fx_from_int(s.cx);
  mid_y = fx_from_int(s.cy);
  note_picture(*this, s, t, p, was);
  step = GATHER;
  timer = 0;
  intensity = 0;
  palette = t.mist_palettes[HudLayout::MIST_PAL_START];
  palette_target = t.mist_palettes[gas ? HudLayout::MIST_PAL_GAS : HudLayout::MIST_PAL_FORM];
  palette_steps = 32;
  palette_wait = 0;
}

void MistCloud::shift(fx dx, fx dy) {
  mid_x += dx;
  mid_y += dy;
  for (Point& pt : ring) {
    pt.x += dx;
    pt.y += dy;
  }
}

void MistCloud::disperse(const Player& p, const HudLayout& t) {
  const Star s = frame_star(p);
  const int px = fx_floor(p.x), py = fx_floor(p.y);
  for (int i = 0; i < 16; ++i) {
    int x, y;
    ring_spot(s, t, p.facing_left, i, x, y);
    ring[size_t(i)].home_x = x - px;
    ring[size_t(i)].home_y = y - py;
  }
  note_picture(*this, s, t, p);
  target_x = s.cx - px;
  target_y = s.cy - py;
  mid_x = p.x;
  mid_y = p.y;
  intensity = 0xFF;
  timer = 0;
  step = DISPERSE;
}

void MistCloud::update(const Player& p, uint32_t game_timer, const HudLayout& t) {
  if (step == OFF || step == DONE) return;
  if (palette_steps > 0) {
    if (palette_wait > 0) {
      --palette_wait;
    } else {
      for (size_t i = 0; i < 16; ++i) palette[i] = shade_toward(palette_target[i], palette[i]);
      --palette_steps;
      palette_wait = 1;
    }
  }
  if (step == DISPERSE && timer + 1 == 0xC) {
    palette_target = t.mist_palettes[HudLayout::MIST_PAL_UNFORM];
    palette_steps = 32;
    palette_wait = 0;
  }
  phase[0] += 0x20; phase[1] -= 0x20; phase[2] += 0x20; phase[3] -= 0x20;
  ++timer;
  const int px = fx_floor(p.x), py = fx_floor(p.y);
  if (step == GATHER || step == STEADY) {
    if (step == GATHER) {
      static constexpr int kFloor[4] = {0xD0, 0xA0, 0x70, 0x30};
      for (int k = 0; k < 4; ++k) level[size_t(k)] = std::max(kFloor[k], level[size_t(k)] - (k + 1));
      if (timer == 0x4F) step = STEADY;
    }
    const bool early = timer < 16;
    const int tx = px + cur_x, ty = py + cur_y;
    int dx = tx - fx_floor(mid_x), dy = ty - fx_floor(mid_y);
    const int angle = iatan2(-dy, dx);
    const int mag = isqrt(dx * dx + dy * dy);
    if (mag > 10) {
      int c = icos(angle) * 8, s = -isin(angle) * 8;
      if (mag > 35) { c *= 2; s *= 2; }
      if (mag > 60) { c *= 2; s *= 2; }
      mid_x += c;
      mid_y += s;
    }
    const int mx = (fx_floor(mid_x) + tx) / 2, my = (fx_floor(mid_y) + ty) / 2;
    const int hx = std::abs(dx) / 2, hy = std::abs(dy) / 2;
    for (Point& pt : ring) {
      if (pt.size < 0x28 && (game_timer & 1)) ++pt.size;
      const int idx = (((angle - pt.angle1) & 0xFFF) >> 7) & 0x1F;
      const int shape = t.mist_size[size_t(idx)];
      const int xs = (pt.size + hx) * shape / 80, ys = (pt.size + hy) * shape / 80;
      int gx = mx + ((icos(pt.angle1) >> 4) * xs >> 8);
      int gy = my - ((isin(pt.angle1) >> 4) * ys >> 8);
      pt.angle2 = (pt.angle2 + 8) & 0xFFF;
      const int sway = early ? 2 : 6;
      gx += (icos(pt.angle2) >> 4) * sway >> 8;
      gy -= (isin(pt.angle2) >> 4) * sway >> 8;
      const int to = iatan2(-(gy - fx_floor(pt.y)), gx - fx_floor(pt.x));
      pt.x += icos(to) << 5;
      pt.y += -isin(to) << 5;
      if (t.mist_follow[size_t(idx)] == -1) { pt.x += p.vx >> 1; pt.y += p.vy >> 1; }
    }
    intensity = std::min(0xFF, intensity + 8);
    return;
  }
  // Turning back.
  if (cur_x > target_x) --cur_x;
  if (cur_x < target_x) ++cur_x;
  if (cur_y > target_y) --cur_y;
  if (cur_y < target_y) ++cur_y;
  for (Point& pt : ring) {
    const int dx = pt.home_x + px - fx_floor(pt.x), dy = pt.home_y + py - fx_floor(pt.y);
    if (dx | dy) {
      const int to = iatan2(-dy, dx);
      pt.x += icos(to) << 5;
      pt.y += -isin(to) << 5;
    }
    pt.x += p.vx;
    pt.y += p.vy;
  }
  if (timer > 0x18) step = DONE;
  intensity = std::max(0, intensity - 0x10);
}

namespace {

// A triangle with texture coordinates and a grey level interpolated straight
// across it (the PlayStation's Gouraud-shaded textured triangle).
template <typename Texel>
void shaded_triangle(Framebuffer& fb, const double (&x)[3], const double (&y)[3], const double (&u)[3],
                     const double (&v)[3], const double (&g)[3], Texel texel) {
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
      texel(px, py, w0 * u[0] + w1 * u[1] + w2 * u[2], w0 * v[0] + w1 * v[1] + w2 * v[2],
            w0 * g[0] + w1 * g[1] + w2 * g[2]);
    }
}

}  // namespace

void draw_mist_cloud(Framebuffer& fb, const SpriteBank& bank, const MistCloud& m, const Player& p, int cam_x,
                     int cam_y) {
  if (m.step == MistCloud::OFF || m.step == MistCloud::DONE) return;
  const SpriteSet* set = bank.find("hud");
  if (!set || !set->has_frame(hud_frame::MIST)) return;
  const SpriteSet::Part& tex = set->frames[size_t(hud_frame::MIST)][0];
  const auto* pal = &m.palette;
  int lv[4];
  for (int k = 0; k < 4; ++k) lv[k] = m.level[size_t(k)] + (isin(m.phase[size_t(k)] & 0xFFF) >> 8);
  // Texture coordinates are the page's; the stored picture starts at (0x40, 0x80).
  auto texel = [&](int sx, int sy, double fu, double fv, double grey) {
    const int u = int(fu) - 0x40, v = int(fv) - 0x80;
    if (u < 0 || v < 0 || u >= tex.w || v >= tex.h) return;
    const uint16_t c = (*pal)[tex.index[size_t(v) * size_t(tex.w) + size_t(u)] & 15];
    if (!c) return;
    const uint32_t t = psx_rgb(c), b = fb.get(sx, sy);
    auto add = [&](int back, int front) { return uint8_t(std::min(255, back + int(front * grey / 128))); };
    fb.put(sx, sy, rgb(add(red(b), red(t)), add(green(b), green(t)), add(blue(b), blue(t))));
  };
  const double cx = fx_floor(p.x) + m.cur_x - cam_x, cy = fx_floor(p.y) + m.cur_y - cam_y;
  const int I = m.intensity;
  // Himself, stretched over the ring.
  const PlayerAnimData* d = p.anim.data;
  const auto* pics = !d ? nullptr : m.as_bat ? &d->bat_pictures : &d->pictures;
  const double faint = 0xFF - I;
  if (faint >= 0x10 && pics && m.frame > 0 && m.frame < int(pics->size()) && (*pics)[size_t(m.frame)].w > 0) {
    const PlayerAnimData::Picture& pic = (*pics)[size_t(m.frame)];
    const bool indexed = pic.index.size() == pic.pixels.size();
    auto his = [&](int sx, int sy, double fu, double fv, double grey) {
      const int u = std::clamp(int(fu), 0, pic.w - 1), v = std::clamp(int(fv), 0, pic.h - 1);
      const size_t at = size_t(v) * size_t(pic.w) + size_t(u);
      if (!indexed || !(pic.pixels[at] >> 24)) return;
      const uint16_t c = (*pal)[pic.index[at] & 15];
      if (!c) return;
      const uint32_t t = psx_rgb(c), b = fb.get(sx, sy);
      auto add = [&](int back, int front) { return uint8_t(std::min(255, back + int(front * grey / 128))); };
      fb.put(sx, sy, rgb(add(red(b), red(t)), add(green(b), green(t)), add(blue(b), blue(t))));
    };
    for (int j = 0; j < 16; ++j) {
      const MistCloud::Point& a = m.ring[size_t(j)];
      const MistCloud::Point& b = m.ring[size_t((j + 1) % 16)];
      shaded_triangle(fb, {double(fx_floor(a.x) - cam_x), double(fx_floor(b.x) - cam_x), cx},
                      {double(fx_floor(a.y) - cam_y), double(fx_floor(b.y) - cam_y), cy},
                      {double(a.u), double(b.u), double(m.mid_u)}, {double(a.v), double(b.v), double(m.mid_v)},
                      {0.0, 0.0, faint}, his);
    }
  }
  for (int j = 0; j < 16; ++j) {
    const MistCloud::Point& a = m.ring[size_t(j)];
    const MistCloud::Point& b = m.ring[size_t((j + 1) % 16)];
    const double ax = fx_floor(a.x) - cam_x, ay = fx_floor(a.y) - cam_y;
    const double bx = fx_floor(b.x) - cam_x, by = fx_floor(b.y) - cam_y;
    for (int i = 0; i < 4; ++i) {
      // Outer edge (i + 1) / 4 of the way out, inner edge i / 4.
      const double X[4] = {cx + (i + 1) * (ax - cx) / 4, cx + (i + 1) * (bx - cx) / 4, cx + i * (ax - cx) / 4,
                           cx + i * (bx - cx) / 4};
      const double Y[4] = {cy + (i + 1) * (ay - cy) / 4, cy + (i + 1) * (by - cy) / 4, cy + i * (ay - cy) / 4,
                           cy + i * (by - cy) / 4};
      auto tu = [&](int ang, int r) { return 0x60 + double(((icos(ang & 0xFFF) >> 4) * 8 * r) >> 8); };
      auto tv = [&](int ang, int r) { return 0xA0 - double(((isin(ang & 0xFFF) >> 4) * 8 * r) >> 8); };
      const double U[4] = {tu(a.angle1, i + 1), tu(b.angle1, i + 1), tu(a.angle1, i), tu(b.angle1, i)};
      const double V[4] = {tv(a.angle1, i + 1), tv(b.angle1, i + 1), tv(a.angle1, i), tv(b.angle1, i)};
      // Brightest at the middle, wavering; nothing at the rim.
      const int outer = i == 3 ? 0 : (I * lv[i + 1] / 256) & 0xFF, inner = (I * lv[i] / 256) & 0xFF;
      const double G[4] = {double(outer), double(outer), double(inner), double(inner)};
      shaded_triangle(fb, {X[0], X[1], X[2]}, {Y[0], Y[1], Y[2]}, {U[0], U[1], U[2]}, {V[0], V[1], V[2]},
                      {G[0], G[1], G[2]}, texel);
      shaded_triangle(fb, {X[1], X[3], X[2]}, {Y[1], Y[3], Y[2]}, {U[1], U[3], U[2]}, {V[1], V[3], V[2]},
                      {G[1], G[3], G[2]}, texel);
    }
  }
}

}  // namespace rq
