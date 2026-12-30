// On-screen touch controls (touch_controls.h): layout, fingers, pictures.
#include "requiem/touch_controls.h"

#include <algorithm>
#include <cmath>

#include "requiem/font.h"
#include "requiem/input.h"

namespace rq {

namespace {

constexpr float kPi = 3.14159265f;

// Sizes in points.
constexpr float kCrossR = 72, kButtonR = 29, kButtonSpread = 50, kShapeR = 24, kPillH = 13, kPillHalfW = 30;

// The palette: stone, gold, crimson, bone.
struct Rgba { int r, g, b, a; };
constexpr Rgba kStone{0x3A, 0x34, 0x40, 0xC8}, kStoneLit{0xA8, 0x94, 0xB0, 0xF0};
constexpr Rgba kGold{0xC9, 0xA2, 0x4C, 0xF0}, kGoldDim{0x7A, 0x5E, 0x2A, 0xE0};
constexpr Rgba kCrimson{0x5C, 0x0A, 0x14, 0xC0}, kCrimsonLit{0xB0, 0x1C, 0x28, 0xF0};
constexpr Rgba kBone{0xEC, 0xE2, 0xC8, 0xF0}, kShadow{0x00, 0x00, 0x00, 0x70};
constexpr Rgba kPanelTop{0x1A, 0x0C, 0x1C, 0xFF}, kPanelBottom{0x07, 0x03, 0x0A, 0xFF};

enum Mark { M_NONE, M_JUMP, M_SWORD, M_BACK, M_SHIELD, M_BAT, M_MIST, M_WOLF, M_SWAP };

// One colour laid over a pixel with `cover` (0-1) of its own alpha.
void over(Framebuffer& fb, int x, int y, Rgba c, float cover) {
  if (cover <= 0 || x < 0 || y < 0 || x >= fb.width() || y >= fb.height()) return;
  const float a = std::min(1.0f, cover) * c.a / 255.0f;
  const uint32_t d = fb.get(x, y);
  const float da = (d >> 24) / 255.0f;
  const float oa = a + da * (1 - a);
  if (oa <= 0) return;
  auto ch = [&](int s, int shift) {
    const float dv = float((d >> shift) & 0xFF);
    return uint32_t(std::lround((s * a + dv * da * (1 - a)) / oa)) & 0xFF;
  };
  fb.put(x, y, uint32_t(std::lround(oa * 255)) << 24 | ch(c.r, 16) << 16 | ch(c.g, 8) << 8 | ch(c.b, 0));
}

// Fills where a signed distance (pixels, negative inside) says, with a
// pixel's width of soft edge.
template <typename Distance>
void fill(Framebuffer& fb, float x0, float y0, float x1, float y1, Rgba c, const Distance& dist) {
  const int ix0 = std::max(0, int(std::floor(x0)) - 1), iy0 = std::max(0, int(std::floor(y0)) - 1);
  const int ix1 = std::min(fb.width() - 1, int(std::ceil(x1)) + 1), iy1 = std::min(fb.height() - 1, int(std::ceil(y1)) + 1);
  for (int y = iy0; y <= iy1; ++y)
    for (int x = ix0; x <= ix1; ++x) over(fb, x, y, c, std::clamp(0.5f - dist(x + 0.5f, y + 0.5f), 0.0f, 1.0f));
}

float circle_d(float px, float py, float cx, float cy, float r) { return std::hypot(px - cx, py - cy) - r; }

// A polygon's signed distance (even-odd inside).
float poly_d(float px, float py, const std::vector<std::pair<float, float>>& p) {
  float best = 1e18f;  // squared until the end
  bool inside = false;
  for (size_t i = 0, j = p.size() - 1; i < p.size(); j = i++) {
    const float ax = p[j].first, ay = p[j].second, bx = p[i].first, by = p[i].second;
    const float ex = bx - ax, ey = by - ay, wx = px - ax, wy = py - ay;
    const float t = std::clamp((wx * ex + wy * ey) / std::max(1e-6f, ex * ex + ey * ey), 0.0f, 1.0f);
    const float dx = wx - ex * t, dy = wy - ey * t;
    best = std::min(best, dx * dx + dy * dy);
    if ((ay > py) != (by > py) && px < ax + (py - ay) * ex / ey) inside = !inside;
  }
  best = std::sqrt(best);
  return inside ? -best : best;
}

using Poly = std::vector<std::pair<float, float>>;

void fill_poly(Framebuffer& fb, const Poly& p, Rgba c) {
  float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
  for (auto [x, y] : p) { x0 = std::min(x0, x); y0 = std::min(y0, y); x1 = std::max(x1, x); y1 = std::max(y1, y); }
  fill(fb, x0, y0, x1, y1, c, [&](float x, float y) { return poly_d(x, y, p); });
}

void fill_circle(Framebuffer& fb, float cx, float cy, float r, Rgba c) {
  fill(fb, cx - r, cy - r, cx + r, cy + r, c, [&](float x, float y) { return circle_d(x, y, cx, cy, r); });
}

void ring(Framebuffer& fb, float cx, float cy, float r, float width, Rgba c) {
  fill(fb, cx - r - width, cy - r - width, cx + r + width, cy + r + width, c,
       [&](float x, float y) { return std::abs(circle_d(x, y, cx, cy, r)) - width / 2; });
}

void line(Framebuffer& fb, float ax, float ay, float bx, float by, float width, Rgba c) {
  fill(fb, std::min(ax, bx) - width, std::min(ay, by) - width, std::max(ax, bx) + width, std::max(ay, by) + width, c,
       [&](float x, float y) {
         const float ex = bx - ax, ey = by - ay;
         const float t = std::clamp(((x - ax) * ex + (y - ay) * ey) / std::max(1e-6f, ex * ex + ey * ey), 0.0f, 1.0f);
         return std::hypot(x - ax - ex * t, y - ay - ey * t) - width / 2;
       });
}

// A shape given in a -1..1 square, placed at (cx, cy) with half size s.
Poly placed(std::initializer_list<std::pair<float, float>> pts, float cx, float cy, float s) {
  Poly p;
  for (auto [x, y] : pts) p.push_back({cx + x * s, cy + y * s});
  return p;
}

// The marks inside the buttons.
void draw_mark(Framebuffer& fb, int mark, float cx, float cy, float s, Rgba c) {
  switch (mark) {
    case M_JUMP:  // a pointed arch rising: an arrow with a lancet head
      fill_poly(fb, placed({{0, -1}, {0.75f, -0.15f}, {0.28f, -0.15f}, {0.28f, 0.85f}, {-0.28f, 0.85f}, {-0.28f, -0.15f},
                            {-0.75f, -0.15f}}, cx, cy, s), c);
      break;
    case M_SWORD:  // a blade pointing up and right, its guard and grip
      fill_poly(fb, placed({{0.95f, -0.95f}, {0.82f, -0.55f}, {-0.25f, 0.52f}, {-0.52f, 0.25f}, {0.55f, -0.82f}}, cx, cy, s), c);
      fill_poly(fb, placed({{-0.05f, 0.72f}, {-0.72f, 0.05f}, {-0.58f, -0.09f}, {0.09f, 0.58f}}, cx, cy, s), c);
      line(fb, cx - 0.38f * s, cy + 0.38f * s, cx - 0.78f * s, cy + 0.78f * s, s * 0.2f, c);
      fill_circle(fb, cx - 0.84f * s, cy + 0.84f * s, s * 0.14f, c);
      break;
    case M_BACK:  // two chevrons pointing back
      for (float o : {-0.42f, 0.28f})
        fill_poly(fb, placed({{o - 0.3f, 0}, {o + 0.3f, -0.7f}, {o + 0.55f, -0.7f}, {o - 0.05f, 0}, {o + 0.55f, 0.7f},
                              {o + 0.3f, 0.7f}}, cx, cy, s), c);
      break;
    case M_SHIELD:  // a heater shield with a cross
      fill_poly(fb, placed({{-0.7f, -0.8f}, {0.7f, -0.8f}, {0.7f, 0.0f}, {0.4f, 0.55f}, {0, 0.9f}, {-0.4f, 0.55f},
                            {-0.7f, 0.0f}}, cx, cy, s), c);
      line(fb, cx, cy - 0.6f * s, cx, cy + 0.6f * s, s * 0.16f, kCrimson);
      line(fb, cx - 0.45f * s, cy - 0.2f * s, cx + 0.45f * s, cy - 0.2f * s, s * 0.16f, kCrimson);
      break;
    case M_BAT:  // spread wings with scalloped edges
      fill_poly(fb, placed({{0, -0.25f}, {0.25f, -0.45f}, {0.55f, -0.55f}, {1.0f, -0.35f}, {0.85f, 0.15f}, {0.65f, 0.0f},
                            {0.5f, 0.3f}, {0.3f, 0.1f}, {0.12f, 0.35f}, {0, 0.2f}, {-0.12f, 0.35f}, {-0.3f, 0.1f},
                            {-0.5f, 0.3f}, {-0.65f, 0.0f}, {-0.85f, 0.15f}, {-1.0f, -0.35f}, {-0.55f, -0.55f},
                            {-0.25f, -0.45f}}, cx, cy, s), c);
      fill_poly(fb, placed({{-0.12f, -0.55f}, {-0.05f, -0.35f}, {0.05f, -0.35f}, {0.12f, -0.55f}, {0.1f, -0.15f}, {-0.1f, -0.15f}},
                           cx, cy, s), c);
      break;
    case M_MIST:  // three drifting waves
      for (int k = 0; k < 3; ++k) {
        const float y = cy + (k - 1) * 0.5f * s;
        for (int i = 0; i < 8; ++i) {
          const float t0 = i / 8.0f, t1 = (i + 1) / 8.0f;
          line(fb, cx + (t0 * 1.7f - 0.85f) * s, y + std::sin(t0 * 2 * kPi + k) * 0.13f * s, cx + (t1 * 1.7f - 0.85f) * s,
               y + std::sin(t1 * 2 * kPi + k) * 0.13f * s, s * 0.17f, c);
        }
      }
      break;
    case M_WOLF:  // a wolf's head: ears, brow, muzzle
      fill_poly(fb, placed({{-0.65f, -0.9f}, {-0.3f, -0.45f}, {0.3f, -0.45f}, {0.65f, -0.9f}, {0.75f, -0.15f}, {0.45f, 0.3f},
                            {0.22f, 0.9f}, {-0.22f, 0.9f}, {-0.45f, 0.3f}, {-0.75f, -0.15f}}, cx, cy, s), c);
      for (float side : {-1.0f, 1.0f})
        fill_poly(fb, placed({{side * 0.18f, -0.12f}, {side * 0.48f, -0.2f}, {side * 0.36f, 0.02f}}, cx, cy, s), kCrimson);
      break;
    case M_SWAP:  // two arrows, one each way: the two change places
      for (float way : {-1.0f, 1.0f})
        fill_poly(fb, placed({{way * 0.95f, way * 0.42f}, {way * 0.3f, way * 0.95f}, {way * 0.3f, way * 0.58f}, {way * -0.85f, way * 0.58f},
                              {way * -0.85f, way * 0.26f}, {way * 0.3f, way * 0.26f}, {way * 0.3f, way * -0.1f}}, cx, cy, s), c);
      break;
    default:
      break;
  }
}

// The pad: a plus of stone with rounded ends and a gold edge, a pointed
// mark on each arm, a gold ring and a crimson stud in the middle. A held
// direction lights its arm.
void draw_cross(Framebuffer& fb, const TouchControls::Control& c, uint16_t held, float unit) {
  const float r = c.r, half = r * 0.34f, round = r * 0.12f;
  // The plus, shrunk by the rounding and grown back: soft corners.
  auto plus_at = [&](float ox, float oy) {
    const float a = half - round, e = r - round;
    return Poly{{ox + a, oy - e}, {ox + a, oy - a}, {ox + e, oy - a}, {ox + e, oy + a}, {ox + a, oy + a}, {ox + a, oy + e},
                {ox - a, oy + e}, {ox - a, oy + a}, {ox - e, oy + a}, {ox - e, oy - a}, {ox - a, oy - a}, {ox - a, oy - e}};
  };
  const Poly shape = plus_at(c.x, c.y), shadow = plus_at(c.x + unit * 2, c.y + unit * 3);
  const float x0 = c.x - r - unit * 4, y0 = c.y - r - unit * 4, x1 = c.x + r + unit * 4, y1 = c.y + r + unit * 4;
  // The distance to the plus is asked for by the stone, every lit arm and the
  // edge: worked out once for each pixel of the picture.
  std::vector<float> known(size_t(fb.width()) * size_t(fb.height()), NAN);
  auto d = [&](float x, float y) {
    float& k = known[size_t(y) * size_t(fb.width()) + size_t(x)];
    if (std::isnan(k)) k = poly_d(x, y, shape) - round;
    return k;
  };
  fill(fb, x0, y0, x1 + unit * 3, y1 + unit * 3, kShadow, [&](float x, float y) { return poly_d(x, y, shadow) - round; });
  fill(fb, x0, y0, x1, y1, kStone, d);
  struct Arm { uint16_t b; float dx, dy; };
  const Arm arms[4] = {{BTN_UP, 0, -1}, {BTN_DOWN, 0, 1}, {BTN_LEFT, -1, 0}, {BTN_RIGHT, 1, 0}};
  for (const Arm& arm : arms) {
    const bool down = (held & arm.b) != 0;
    if (down)  // the arm beyond the middle square
      fill(fb, x0, y0, x1, y1, kStoneLit, [&](float x, float y) {
        return std::max(d(x, y), half - ((x - c.x) * arm.dx + (y - c.y) * arm.dy));
      });
    // A pointed mark near the tip, pointing out.
    auto at = [&](float u, float v) { return std::pair<float, float>{c.x + arm.dx * u - arm.dy * v, c.y + arm.dy * u + arm.dx * v}; };
    fill_poly(fb, {at(r * 0.84f, 0), at(r * 0.6f, -half * 0.5f), at(r * 0.6f, half * 0.5f)}, down ? kBone : kGoldDim);
  }
  // The gold edge, and a fine inner line framing the middle.
  fill(fb, x0, y0, x1, y1, kGold, [&](float x, float y) { return std::abs(d(x, y) + unit * 0.8f) - unit * 0.8f; });
  ring(fb, c.x, c.y, half * 0.62f, unit * 1.6f, kGold);
  fill_circle(fb, c.x, c.y, half * 0.28f, kCrimson);
}

void draw_round(Framebuffer& fb, const TouchControls::Control& c, bool down, float unit) {
  fill_circle(fb, c.x + unit * 1.5f, c.y + unit * 2.5f, c.r, kShadow);
  fill_circle(fb, c.x, c.y, c.r, down ? kCrimsonLit : kCrimson);
  ring(fb, c.x, c.y, c.r - unit * 1.2f, unit * 2.0f, kGold);
  ring(fb, c.x, c.y, c.r - unit * 4.2f, unit * 0.9f, kGoldDim);
  if (down) ring(fb, c.x, c.y, c.r + unit * 2.5f, unit * 2.0f, Rgba{0xFF, 0x60, 0x50, 0x80});
  draw_mark(fb, c.mark, c.x, c.y, c.r * 0.52f, kBone);
}

void draw_pill(Framebuffer& fb, const TouchControls::Control& c, bool down, float unit) {
  const float hw = c.half_w, hh = c.r;
  auto d = [&](float x, float y) {  // a capsule
    const float qx = std::max(std::abs(x - c.x) - (hw - hh), 0.0f);
    return std::hypot(qx, y - c.y) - hh;
  };
  fill(fb, c.x - hw, c.y - hh, c.x + hw, c.y + hh, down ? kCrimsonLit : kCrimson, d);
  fill(fb, c.x - hw - unit * 2, c.y - hh - unit * 2, c.x + hw + unit * 2, c.y + hh + unit * 2, kGold,
       [&](float x, float y) { return std::abs(d(x, y) + unit) - unit * 0.9f; });
  if (c.mark) {
    draw_mark(fb, c.mark, c.x, c.y, hh * 0.75f, kBone);
  } else {
    const int scale = std::max(1, int(std::lround(hh / 5)));
    const uint32_t col = 0xFF000000u | uint32_t(kBone.r) << 16 | uint32_t(kBone.g) << 8 | uint32_t(kBone.b);
    draw_text(fb, int(c.x - text_width(c.label, scale) / 2.0f), int(c.y - 2.5f * scale), c.label, col, scale);
  }
}

// The panel under the picture: dark, a gold rule, a row of pointed arches.
void draw_panel(Framebuffer& fb, const TouchRect& p, float unit) {
  const int y0 = int(p.y), y1 = int(p.y + p.h);
  for (int y = std::max(0, y0); y < std::min(fb.height(), y1); ++y) {
    const float t = float(y - y0) / std::max(1.0f, p.h);
    const Rgba c{int(kPanelTop.r + (kPanelBottom.r - kPanelTop.r) * t), int(kPanelTop.g + (kPanelBottom.g - kPanelTop.g) * t),
                 int(kPanelTop.b + (kPanelBottom.b - kPanelTop.b) * t), 0xFF};
    for (int x = int(p.x); x < int(p.x + p.w); ++x) over(fb, x, y, c, 1);
  }
  const float top = p.y + unit * 3;
  line(fb, p.x, top, p.x + p.w, top, unit * 1.4f, kGold);
  line(fb, p.x, top + unit * 4, p.x + p.w, top + unit * 4, unit * 0.8f, kGoldDim);
  const float aw = unit * 26, ah = unit * 20;
  for (float x = p.x + unit * 6; x + aw < p.x + p.w; x += aw + unit * 6) {
    Poly arch;
    for (int i = 0; i <= 8; ++i) {  // two arcs meeting in a point
      const float t = i / 8.0f;
      arch.push_back({x + aw * 0.5f * t, top + unit * 6 + ah - ah * std::sin(t * kPi / 2)});
    }
    for (int i = 8; i >= 0; --i) {
      const float t = i / 8.0f;
      arch.push_back({x + aw - aw * 0.5f * t, top + unit * 6 + ah - ah * std::sin(t * kPi / 2)});
    }
    for (size_t i = 0; i + 1 < arch.size(); ++i)
      line(fb, arch[i].first, arch[i].second, arch[i + 1].first, arch[i + 1].second, unit * 0.8f, Rgba{0x5A, 0x44, 0x22, 0xC0});
  }
}

}  // namespace

void TouchControls::layout(int w, int h, float unit, TouchRect safe, TouchRect fold, double aspect) {
  const std::vector<Control> old_controls = controls_;
  const TouchRect old_panel = panel_;
  const bool same_screen = w == w_ && h == h_ && unit == unit_;
  w_ = w;
  h_ = h;
  unit_ = unit;
  fold_ = fold;
  changed_ = true;
  controls_.clear();
  if (safe.w <= 0 || safe.h <= 0) safe = {0, 0, float(w), float(h)};
  aspect = aspect > 0 ? aspect : 4.0 / 3.0;
  const bool folded = fold.w > fold.h && fold.h > 0 && fold.y > safe.y && fold.y < safe.y + safe.h;
  auto fit = [&](TouchRect area) {  // the picture as large as fits, centred
    float pw = area.w, ph = float(pw / aspect);
    if (ph > area.h) { ph = area.h; pw = float(ph * aspect); }
    return TouchRect{area.x + (area.w - pw) / 2, area.y + (area.h - ph) / 2, pw, ph};
  };
  const float u = unit;
  auto add_round = [&](uint16_t b, int mark, float x, float y, float r) {
    Control c;
    c.kind = Control::Round;
    c.button = b;
    c.mark = mark;
    c.x = x;
    c.y = y;
    c.r = r;
    controls_.push_back(c);
  };
  auto add_pill = [&](uint16_t b, int mark, const char* label, float x, float y) {
    Control c;
    c.kind = Control::Pill;
    c.button = b;
    c.mark = mark;
    c.label = label;
    c.x = x;
    c.y = y;
    c.r = kPillH * u;
    c.half_w = kPillHalfW * u;
    controls_.push_back(c);
  };
  // The cross and the four buttons round a centre.
  auto add_cross = [&](float x, float y, float r) {
    Control c;
    c.kind = Control::Cross;
    c.button = BTN_LEFT | BTN_RIGHT | BTN_UP | BTN_DOWN;
    c.x = x;
    c.y = y;
    c.r = r;
    controls_.push_back(c);
  };
  auto add_face = [&](float x, float y, float r, float spread) {
    add_round(BTN_JUMP, M_JUMP, x, y + spread, r);
    add_round(BTN_ATTACK, M_SWORD, x - spread, y, r);
    add_round(BTN_BACKDASH, M_BACK, x, y - spread, r);
    add_round(BTN_ATTACK2, M_SHIELD, x + spread, y, r);
  };

  if (folded || h > w * 0.8f) {
    // The picture above, the panel below (the fold between them, if any).
    TouchRect above{safe.x, safe.y, safe.w, folded ? fold.y - safe.y : safe.h};
    if (!folded) {
      const float max_h = safe.h - std::min(safe.h * 0.5f, 300 * u);  // leave the controls room
      above.h = std::min(float(safe.w / aspect), max_h);
    }
    picture_ = fit(above);
    area_shape_ = above.w / std::max(1.0f, above.h);
    if (!folded) picture_.y = safe.y;  // against the top
    const float panel_top = folded ? fold.y + fold.h : picture_.y + picture_.h;
    panel_ = {0, panel_top, float(w), float(h) - panel_top};
    mode_ = folded ? Mode::Folded : Mode::Tall;
    const TouchRect area{safe.x, panel_top, safe.w, safe.y + safe.h - panel_top};
    // Scale the controls down if the panel is short.
    const float k = std::clamp(std::min(area.h / (290 * u), area.w / (350 * u)), 0.55f, 1.25f);
    const float cy = area.y + area.h * 0.56f, edge = 18 * u * k;
    const float cross_r = kCrossR * u * k, button_r = kButtonR * u * k, spread = kButtonSpread * u * k;
    add_cross(area.x + edge + cross_r, cy, cross_r);
    add_face(area.x + area.w - edge - spread - button_r, cy, button_r, spread);
    // The shapes just above the pad and the face buttons (on a tall panel,
    // not up at its top edge, out of the thumbs' reach).
    const float shape_r = kShapeR * u * k, reach = 20 * u * k;
    const float top_y = area.y + 34 * u * k;
    const float mist_y = std::max(top_y, cy - cross_r - reach - shape_r);
    const float wings_y = std::max(top_y, cy - spread - button_r - reach - shape_r);
    add_round(BTN_MIST, M_MIST, area.x + edge + shape_r, mist_y, shape_r);
    add_round(BTN_BAT, M_BAT, area.x + area.w - edge - shape_r, wings_y, shape_r);
    add_round(BTN_WOLF, M_WOLF, area.x + area.w - edge - shape_r * 3.4f, wings_y, shape_r);
    add_pill(BTN_SELECT, 0, "MAP", area.x + area.w / 2 - kPillHalfW * u * 1.2f, area.y + area.h - 22 * u * k);
    add_pill(BTN_START, 0, "START", area.x + area.w / 2 + kPillHalfW * u * 1.2f, area.y + area.h - 22 * u * k);
    if (swap_) add_round(BTN_L2, M_SWAP, area.x + edge + shape_r * 3.4f, mist_y, shape_r);  // (the last, so that the others keep their numbers)
  } else {
    mode_ = Mode::Wide;
    panel_ = {};
    picture_ = fit(safe);
    area_shape_ = float(w) / std::max(1, h);  // fitting the screen, the picture fills all of it, under the controls
    const float edge = 16 * u, cross_r = kCrossR * u, button_r = kButtonR * u, spread = kButtonSpread * u;
    const float low = safe.y + safe.h - edge;
    add_cross(safe.x + edge + cross_r, low - cross_r, cross_r);
    add_face(safe.x + safe.w - edge - spread - button_r, low - spread - button_r, button_r, spread);
    // The shapes above the pad and the face buttons, a short reach up from
    // them (on a short screen, no higher than the top corners).
    const float shape_r = kShapeR * u, reach = 20 * u, top_y = safe.y + edge + shape_r;
    const float face_y = low - spread - button_r;
    const float mist_y = std::max(top_y, low - 2 * cross_r - reach - shape_r);
    const float wings_y = std::max(top_y, face_y - spread - button_r - reach - shape_r);
    add_round(BTN_MIST, M_MIST, safe.x + edge + shape_r, mist_y, shape_r);
    add_round(BTN_BAT, M_BAT, safe.x + safe.w - edge - shape_r, wings_y, shape_r);
    add_round(BTN_WOLF, M_WOLF, safe.x + safe.w - edge - shape_r * 3.4f, wings_y, shape_r);
    add_pill(BTN_SELECT, 0, "MAP", safe.x + safe.w / 2 - kPillHalfW * u * 1.2f, low - kPillH * u);
    add_pill(BTN_START, 0, "START", safe.x + safe.w / 2 + kPillHalfW * u * 1.2f, low - kPillH * u);
    if (swap_) add_round(BTN_L2, M_SWAP, safe.x + edge + shape_r * 3.4f, mist_y, shape_r);
  }
  // Only the picture moved (its width changed): the controls stand, and so
  // do the fingers on them.
  auto same = [](const Control& a, const Control& b) {
    return a.kind == b.kind && a.button == b.button && a.mark == b.mark && a.x == b.x && a.y == b.y && a.r == b.r &&
           a.half_w == b.half_w;
  };
  if (same_screen && old_panel.x == panel_.x && old_panel.y == panel_.y && old_panel.w == panel_.w && old_panel.h == panel_.h &&
      std::equal(old_controls.begin(), old_controls.begin() + long(std::min(old_controls.size(), controls_.size())),
                 controls_.begin(), same)) {
    if (old_controls.size() == controls_.size()) return;
    if (!old_controls.empty()) {
      // The swap button has come or gone, last of all: he goes on running.
      if (!swap_) std::erase_if(fingers_, [](const auto& f) { return f.second == BTN_L2; });
      ++generation_;
      return;
    }
  }
  // A new layout: the fingers down start again (their next move presses
  // what is now under them).
  fingers_.clear();
  fits_since_ = ++generation_;
}

uint16_t TouchControls::press_of(float x, float y) const {
  uint16_t best = 0;
  float best_d = 1e9f;
  for (const Control& c : controls_) {
    const float dx = x - c.x, dy = y - c.y;
    if (c.kind == Control::Cross) {
      const float d = std::hypot(dx, dy);
      if (d > c.r * 1.35f) continue;
      if (d < c.r * 0.18f) return 0;  // the middle: nothing
      // Eight ways: each direction owns 67.5 degrees round its axis, so
      // the diagonals (where two overlap) are 22.5 degrees wide.
      const float ang = std::atan2(dy, dx);  // 0 right, +pi/2 down
      uint16_t b = 0;
      auto near = [&](float axis) {
        float a = std::fabs(ang - axis);
        if (a > kPi) a = 2 * kPi - a;
        return a < kPi * 3 / 8;
      };
      if (near(0)) b |= BTN_RIGHT;
      if (near(kPi)) b |= BTN_LEFT;
      if (near(kPi / 2)) b |= BTN_DOWN;
      if (near(-kPi / 2)) b |= BTN_UP;
      return b;
    }
    float d;
    if (c.kind == Control::Pill) {
      const float qx = std::max(std::abs(dx) - (c.half_w - c.r), 0.0f);
      d = std::hypot(qx, dy) - c.r;
    } else {
      d = std::hypot(dx, dy) - c.r;
    }
    const float slack = c.kind == Control::Pill ? 6 * unit_ : 10 * unit_;
    if (d < slack && d < best_d) { best_d = d; best = c.button; }
  }
  return best;
}

void TouchControls::touch(int64_t finger, float x, float y) {
  const uint16_t b = press_of(x, y);
  auto it = fingers_.find(finger);
  if (it != fingers_.end() && it->second == b) return;
  fingers_[finger] = b;
  changed_ = changed_ || held() != drawn_held_;
}

void TouchControls::lift(int64_t finger) {
  fingers_.erase(finger);
  changed_ = changed_ || held() != drawn_held_;
}

void TouchControls::lift_all() {
  fingers_.clear();
  changed_ = changed_ || held() != drawn_held_;
}

uint16_t TouchControls::held() const {
  uint16_t h = 0;
  for (const auto& [id, b] : fingers_) h |= b;
  return h;
}

void TouchControls::draw(Framebuffer& fb) {
  if (fb.width() != w_ || fb.height() != h_) fb.resize(w_, h_);
  fb.clear(0);
  const uint16_t h = held();
  if (mode_ != Mode::Wide) draw_panel(fb, panel_, unit_);
  for (const Control& c : controls_) {
    if (c.kind == Control::Cross) draw_cross(fb, c, h, unit_);
    else if (c.kind == Control::Pill) draw_pill(fb, c, (h & c.button) != 0, unit_);
    else draw_round(fb, c, (h & c.button) != 0, unit_);
  }
  drawn_held_ = h;
  changed_ = false;
}

void TouchControls::draw_released(Framebuffer& fb) {
  if (fb.width() != w_ || fb.height() != h_) fb.resize(w_, h_);
  fb.clear(0);
  if (mode_ != Mode::Wide) draw_panel(fb, panel_, unit_);
  for (const Control& c : controls_) {
    if (c.kind == Control::Cross) draw_cross(fb, c, 0, unit_);
    else if (c.kind == Control::Pill) draw_pill(fb, c, false, unit_);
    else draw_round(fb, c, false, unit_);
  }
}

std::vector<TouchControls::Press> TouchControls::pressed() const {
  std::vector<Press> out;
  const uint16_t h = held();
  for (size_t i = 0; i < controls_.size(); ++i)
    if (const uint16_t st = h & controls_[i].button) out.push_back({int(i), st});
  return out;
}

TouchControls::Pictures TouchControls::pictures() {
  Pictures all;
  all.generation = generation_;
  draw_released(all.released);
  for (size_t i = 0; i < controls_.size(); ++i) {
    const auto add = [&](uint16_t state) {
      Picture p;
      p.control = int(i);
      p.state = state;
      p.at = sprite(p.control, state, p.pixels);
      all.pressed.push_back(std::move(p));
    };
    if (controls_[i].kind != Control::Cross) { add(controls_[i].button); continue; }
    for (uint16_t way = controls_[i].button; way; way = uint16_t((way - 1) & controls_[i].button)) add(way);  // (every mix of its four)
  }
  return all;
}

TouchRect TouchControls::sprite(int control, uint16_t state, Framebuffer& out) const {
  if (control < 0 || control >= int(controls_.size())) return {};
  Control c = controls_[size_t(control)];
  // Room for the shadow, the gold rims and the pressed glow.
  const float m = unit_ * 6;
  const float hw = (c.kind == Control::Pill ? c.half_w : c.r) + m, hh = c.r + m;
  const int x0 = int(std::floor(c.x - hw)), y0 = int(std::floor(c.y - hh));
  const int x1 = int(std::ceil(c.x + hw)), y1 = int(std::ceil(c.y + hh));
  out.resize(std::max(1, x1 - x0), std::max(1, y1 - y0));
  out.clear(0);
  c.x -= float(x0);
  c.y -= float(y0);
  if (c.kind == Control::Cross) draw_cross(out, c, state, unit_);
  else if (c.kind == Control::Pill) draw_pill(out, c, state != 0, unit_);
  else draw_round(out, c, state != 0, unit_);
  return TouchRect{float(x0), float(y0), float(out.width()), float(out.height())};
}

}  // namespace rq
