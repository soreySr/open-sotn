// Drawing what the Catacombs' larger creatures show besides their plain
// pictures (catacombs_beasts.cpp keeps the state): links, lights, lightning
// and flames. The pictures are the stage's own (sprites.json, cat rects
// "glow", "ark_side", "lossoth_fire", "disc_flash", "beast_hand",
// "beast_bolt"); plain coloured shapes stand in for them.
#include <algorithm>
#include <cmath>

#include "render.h"
#include "render_quad.h"
#include "requiem/enemy.h"
#include "requiem/game_tables.h"
#include "requiem/sprites.h"
#include "requiem/trig.h"

namespace rq {

extern const SpriteBank* g_sprite_bank;

namespace {

const GameTable<uint8_t> kHandLight("cat.beast_hand_light", 6);
constexpr int ALONE = 0x8000;

struct Tint { int r, g, b; };
Tint grey(int k) { return {k, k, k}; }
Tint less(Tint t, int by) { return {std::max(0, t.r - by), std::max(0, t.g - by), std::max(0, t.b - by)}; }
Corner at(double x, double y, Tint t, int u = 0, int v = 0) { return Corner{x, y, u, v, t.r, t.g, t.b}; }

int sx(const Enemy& e, int cam_x) { return fx_floor(e.x) - cam_x; }
int sy(const Enemy& e, int cam_y) { return fx_floor(e.y) - cam_y; }

// A line whose colour runs from one end to the other, over the picture or
// added to it.
void line(Framebuffer& fb, int x0, int y0, Tint from, int x1, int y1, Tint to, bool add) {
  const int n = std::max({std::abs(x1 - x0), std::abs(y1 - y0), 1});
  for (int k = 0; k <= n; ++k) {
    const int x = x0 + (x1 - x0) * k / n, y = y0 + (y1 - y0) * k / n;
    if (x < 0 || y < 0 || x >= fb.width() || y >= fb.height()) continue;
    const uint32_t under = add ? fb.get(x, y) : 0;
    const auto mix = [&](int was, int a, int b) { return uint8_t(std::min(255, was + a + (b - a) * k / n)); };
    fb.put(x, y, rgb(mix(red(under), from.r, to.r), mix(green(under), from.g, to.g), mix(blue(under), from.b, to.b)));
  }
}

// A flat picture set in space about (x, y), seen from 1024 away.
struct Card {
  double x = 0, y = 0, w = 0, h = 0;
  int shade = 0x80;
  int spin = 0, tip = 0, turn = 0;  // in its plane, backward, and round (0x1000 a full turn)
  int u = 0, v = 0, pw = 64, ph = 64;
};
void draw_card(Framebuffer& fb, const Framebuffer* pic, const Card& c, int blend, uint32_t flat) {
  if (c.w <= 0 || c.h <= 0 || c.shade <= 0) return;
  const auto cs = [](int a) { return icos(a & 0xFFF) / 4096.0; };
  const auto sn = [](int a) { return isin(a & 0xFFF) / 4096.0; };
  Corner q[4];
  for (int k = 0; k < 4; ++k) {
    const double x = (k & 1 ? c.w : -c.w) / 2, y = (k & 2 ? c.h : -c.h) / 2;
    const double back = y * sn(c.tip), down = y * cs(c.tip);
    const double across = x * cs(c.turn) + back * sn(c.turn), deep = back * cs(c.turn) - x * sn(c.turn);
    const double near = 1024 / (1024 + deep);
    q[k] = at(c.x + (across * cs(c.spin) - down * sn(c.spin)) * near, c.y + (across * sn(c.spin) + down * cs(c.spin)) * near,
              grey(c.shade), c.u + (k & 1 ? c.pw - 1 : 0), c.v + (k & 2 ? c.ph - 1 : 0));
  }
  shade_quad(fb, pic, q, blend, pic ? 0 : flat);
}

void glow(Framebuffer& fb, int palette, const Card& c, int blend, uint32_t flat, bool ring = false) {
  draw_card(fb, stage_picture_piece("glow", palette, ring ? 2 : 1), c, blend, flat);
}

// One of an enemy's pictures, somewhere else.
bool picture(Framebuffer& fb, const Enemy& e, int frame, int x, int y, SpriteDraw d) {
  const SpriteSet* set = e.anim_set ? sprite_set_of(e) : nullptr;
  if (!set || !set->has_frame(frame)) return false;
  draw_sprite(fb, g_sprite_bank->palettes, *set, frame, x, y, d);
  return true;
}

// --- the Bone Ark -----------------------------------------------------------

bool draw_ark(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  SpriteDraw d;
  d.palette = e.palette;
  d.rotate = e.rotate & 0xFFF;
  const bool drawn = picture(fb, e, e.frame, sx(e, cam_x), sy(e, cam_y), d);
  if (!drawn) fb.fill_rect(sx(e, cam_x) - 20, sy(e, cam_y) - 8, 40, 16, rgb(150, 130, 90));
  d.rotate = 0;
  if (e.path.empty()) return true;
  for (int n = 0; n < 8; ++n) {
    if (n >= 4 && e.sub) break;  // the neck has burst
    const int x = fx_floor(e.path[size_t(n) * 2]) - cam_x, y = fx_floor(e.path[size_t(n) * 2 + 1]) - cam_y;
    if (!picture(fb, e, n < 4 ? 0x11 + n : 0x10, x, y, d)) fb.fill_rect(x - 2, y - 2, 4, 4, rgb(190, 190, 170));
  }
  return true;
}

// How far a gathering line's end has come after `age` frames: it speeds up,
// `push` harder each frame, until it is going 7 px a frame, then flags.
int gathered(int age, int push) {
  int far = 0, speed = 0, more = 0x100;
  for (int k = 0; k < age; ++k) {
    far += speed;
    speed += more * 8;
    if (speed > 0x72000) more = -more;
    if (speed < 0) speed = 0x8000;
    more += push;
  }
  return fx_floor(far);
}
void draw_gathering(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  constexpr int kFrom = 0x78, kTailWaits = 5;
  for (size_t k = 0; k + 1 < e.path.size(); k += 2) {
    const int age = e.path[k + 1], a = e.path[k] & 0xFFF;
    const int head = std::max(0, kFrom - gathered(age, 0x200));
    const int tail = std::max(0, kFrom - gathered(std::max(0, age - kTailWaits), 0x100));
    if (tail < 8) continue;
    const auto spot = [&](int far, int base, int turn) { return base + (turn * far >> 12); };
    const int x = sx(e, cam_x), y = sy(e, cam_y);
    line(fb, spot(head, x, icos(a)), spot(head, y, isin(a)), {0x80, 0x40, 0x40}, spot(tail, x, icos(a)),
         spot(tail, y, isin(a)), {0x40, 0x40, 0x80}, true);
  }
}
void draw_skull_glow(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  if (e.alpha <= 0) return;
  SpriteDraw d;
  d.palette = ALONE | 0x160;
  d.blend = blend_mode::ADD;
  d.opacity = e.alpha;
  d.scale_x = e.life;
  d.rotate = e.cycle & 0xFFF;
  picture(fb, e, 0x2A, e.death_x - cam_x, e.death_y - cam_y, d);
}

constexpr uint32_t kSpark = 0xFFA0C0FF;

Card shot_light(const Enemy& e, int cam_x, int cam_y, int shade) {
  Card c;
  c.x = sx(e, cam_x);
  c.y = sy(e, cam_y);
  c.w = c.h = e.sub;
  c.shade = shade;
  return c;
}
bool shot_fading_out(const Enemy& e) { return e.step == 3 && (e.step_s || e.sub > 0x42); }

void draw_shot_under(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  if (e.step < 2) return;
  if (!shot_fading_out(e)) glow(fb, 0x15F, shot_light(e, cam_x, cam_y, 0x80), QUAD_ADD, kSpark);
  if (e.step == 3 && e.step_s)
    for (int n = 0; n < 3; ++n) {
      const int age = e.timer2 - n * 8, grown = 0x1400 - n * 0x200 + age * 0x100;
      if (age <= 0) continue;
      Card c = shot_light(e, cam_x, cam_y, 0x80 - age * 4);
      const int way = n & 1 ? 1 : -1;
      c.w = c.h = 0x40 * grown / 4096.0;
      c.spin = way * age * 0x20;
      c.tip = way * age * 0x40;
      c.turn = n * 0x180 + way * age * 0x80;
      glow(fb, 0x15F, c, QUAD_ADD, kSpark, true);
    }
  // The ball of lightning behind it, in its own light.
  Card c = shot_light(e, cam_x, cam_y, e.alpha);
  c.w = c.h = 0x40 * (e.life + 0x60) / 256.0;
  c.spin = e.life ? 0 : e.spin;
  if (e.cycle || e.life) glow(fb, 0x19F, c, QUAD_HALF, kSpark);
  if (!e.life) return;
  SpriteDraw d;
  d.palette = ALONE | 0x162;
  d.scale_x = d.scale_y = e.life;
  d.rotate = e.spin & 0xFFF;
  picture(fb, e, 0x1A, sx(e, cam_x), sy(e, cam_y), d);
}

void draw_ark_piece(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  Card c;
  c.x = sx(e, cam_x);
  c.y = sy(e, cam_y);
  c.w = c.pw = 0x28;
  c.h = c.ph = 0xC;
  c.u = (e.params & 1) * 0x28;
  c.v = (e.params >> 1) * 0xC;
  c.spin = e.spin, c.tip = e.turn, c.turn = e.cycle;
  draw_card(fb, stage_picture_piece("ark_side", 0x200, 1), c, QUAD_OVER, rgb(150, 130, 90));
}

// --- Lossoth ----------------------------------------------------------------

void draw_pyre(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  if (e.path.empty() || e.alpha <= 0) return;
  const Framebuffer* pic = stage_picture_piece("lossoth_fire", 0x21F, 1);
  for (size_t k = 0; k < e.path.size(); ++k) {
    const double x = e.death_x + int(k) * 2 - cam_x, foot = e.death_y - cam_y;
    const Tint t = grey(e.alpha);
    const int shown = std::min(44, e.life * 2);
    const Corner q[4] = {at(x, foot + e.path[k], t, 0, 0), at(x + 2, foot + e.path[k], t, 1, 0), at(x, foot, t, 0, shown),
                         at(x + 2, foot, t, 1, shown)};
    shade_quad(fb, pic, q, QUAD_ADD, pic ? 0 : rgb(230, 120, 30));
  }
}
void draw_floor_fire(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  constexpr size_t kFields = 8;
  const int lean = e.flip ? -4 : 4;
  for (size_t k = 0; (k + 1) * kFields <= e.path.size(); ++k) {
    const int* f = &e.path[k * kFields];
    if (!f[0]) continue;
    const Framebuffer* pic = stage_picture_piece("lossoth_fire", 0x21A + (e.cycle + int(k)) % 5, 2);
    const double foot = f[4] - cam_y, top = foot - f[5];
    const Tint t = grey(f[7]);
    const Corner q[4] = {at(f[1] + lean - cam_x, top, t, 0, 0), at(f[2] + lean - cam_x, top, t, 15, 0),
                         at(f[1] - cam_x, foot, t, 0, f[6]), at(f[3] - cam_x, foot, t, 15, f[6])};
    shade_quad(fb, pic, q, QUAD_ADD, pic ? 0 : rgb(230, 120, 30));
  }
}

// --- the Discus Lord --------------------------------------------------------

void draw_chain(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  if (!e.step) return;
  const bool dim = e.age % 4 == 0;
  line(fb, sx(e, cam_x), sy(e, cam_y), grey(dim ? 0 : 0x40), e.death_x - cam_x, e.death_y - cam_y, grey(dim ? 0x10 : 0), false);
}
void draw_blade_after(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  if (!e.step) return;
  SpriteDraw d;
  d.palette = 0x224;
  picture(fb, e, 0xF, sx(e, cam_x), sy(e, cam_y), d);
  if (e.life > 0) {
    const Framebuffer* pic = stage_picture_piece("disc_flash", 0x22D, 1);
    const double back = fx_floor(e.aux_x) - cam_x, foot = fx_floor(e.aux_y) - cam_y, top = foot - (e.age & 1 ? 0x10 : 0x18);
    const Tint t = grey(0x80);
    const Corner q[4] = {at(back, top, t, 0, 0), at(e.alpha - cam_x, top, t, 21, 0), at(back, foot, t, 0, 15),
                         at(e.alpha - cam_x, e.aux_state - cam_y, t, 21, 15)};
    shade_quad(fb, pic, q, QUAD_ADD, pic ? 0 : rgb(120, 120, 180));
  }
  for (size_t k = 0; k + 4 < e.path.size(); k += 5) {
    const int gone = 0x10 - e.path[k + 4];
    fb.put(fx_floor(e.path[k]) - cam_x, fx_floor(e.path[k + 1]) - cam_y,
           rgb(uint8_t(0x80 - gone * 5), uint8_t(0x80 - gone * 5), uint8_t(0xC0 - gone * 9)));
  }
}
void draw_black_hole(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  Card c;
  c.x = sx(e, cam_x);
  c.y = sy(e, cam_y);
  c.w = e.sub;
  c.h = e.life;
  c.shade = 0x40;
  glow(fb, 0x231 + e.pal2, c, QUAD_OVER, rgb(60, 20, 80));
}

// --- the Hellfire Beast -----------------------------------------------------

void draw_casting(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  if (e.alpha <= 0) return;
  const int colours[3] = {0x300, 0x15F, e.sub ? 0x16D : 0x16C};
  Card c;
  c.x = e.death_x - cam_x;
  c.y = e.death_y - cam_y;
  c.w = c.h = 0x40 * e.life / 4096.0;
  c.shade = std::max(1, e.alpha / 4);  // a quarter of it is added
  glow(fb, colours[e.age % 3], c, QUAD_ADD, e.sub ? rgb(255, 140, 40) : rgb(140, 120, 255));
}
void draw_hand_light(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  if (e.cycle <= 0 || !kHandLight.loaded()) return;
  if (e.step_s == 2 ? e.timer & 1 : e.frame == 0x34) return;
  const size_t row = e.sub ? 3 : 0;
  const Tint t{std::min(255, kHandLight[row] * e.cycle), std::min(255, kHandLight[row + 1] * e.cycle),
               std::min(255, kHandLight[row + 2] * e.cycle)};
  const int way = e.flip ? 1 : -1;
  const double x0 = sx(e, cam_x) + way * 0x21, x1 = x0 - way * 0x20, top = sy(e, cam_y) - 0x11, foot = top + 0x18;
  const Framebuffer* pic = stage_picture_piece("beast_hand", 0x230, 1);
  const Corner q[4] = {at(x0, top, t, 0, 0), at(x1, top, grey(0), 31, 0), at(x0, foot, t, 0, 23), at(x1, foot, grey(0), 31, 23)};
  shade_quad(fb, pic, q, QUAD_ADD, pic ? 0 : rgb(255, 255, 255));
}

void draw_bolt(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  if (e.step == 1) {
    const int x = sx(e, cam_x), y = sy(e, cam_y), gone = 0x80 - e.alpha;
    line(fb, x + (e.flip ? e.life : -e.life), y, less({0x60, 0x20, 0x80}, gone), x, y, less(grey(0x20), gone), true);
    return;
  }
  const Framebuffer* pic = stage_picture_piece("beast_bolt", 0x24A, 1);
  const bool turned = e.age / 2 & 1;
  int piece = e.cycle - 1;
  for (size_t k = 0; k + 7 < e.path.size(); k += 4) {
    const int* p = &e.path[k];
    const Tint t = grey(0xC0);
    const int u = piece * 0x10, v = turned ? 0 : 16;
    const Corner q[4] = {at(p[0] - cam_x, p[1] - cam_y, t, u, v), at(p[2] - cam_x, p[3] - cam_y, t, u, 16 - v),
                         at(p[4] - cam_x, p[5] - cam_y, t, u + 15, v), at(p[6] - cam_x, p[7] - cam_y, t, u + 15, 16 - v)};
    shade_quad(fb, pic, q, QUAD_OVER, pic ? 0 : rgb(170, 170, 255));
    piece = piece == 6 ? 1 : piece + 1;
  }
}

void draw_pillar(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  constexpr size_t kRibbons = 8;
  constexpr int kLong = 0x20, kTop = 0x88;
  const int x = sx(e, cam_x), y = sy(e, cam_y);
  if (e.step == 1) {
    const int gone = 0xC0 - e.alpha;
    line(fb, x, y - e.life, less({0xC0, 0x80, 0x20}, gone), x, y, less(grey(0x20), gone), true);
    return;
  }
  if (e.path.size() < kRibbons) return;
  // Their picture: small flames (the shared explosion's) drawn on black.
  static Framebuffer flames(64, 64);
  flames.clear(rgb(0, 0, 0));
  Enemy one;
  one.anim_set = 2;
  bool any = false;
  for (size_t k = kRibbons; k + 3 < e.path.size(); k += 4) {
    SpriteDraw d;
    d.rotate = e.path[k + 2] > 0 ? 0x800 : 0;
    any |= picture(flames, one, 1 + e.path[k + 3] / 2, e.path[k], e.path[k + 1], d);
  }
  const auto turn = [](int high) { return -high * 6 & 0xFFF; };
  for (size_t k = 0; k < kRibbons; ++k) {
    const int high = e.path[k];
    if (high < 0) continue;
    const auto edge = [&](int up, bool far, bool low) {
      const int a = turn(up) + (far ? 0 : 0x800);
      // The near foot of each stays on the floor, as in the original.
      const int top = low && !far ? y : y - up - (e.sub * isin(a & 0xFFF) >> 12);
      return at(x + ((e.flip ? -1 : 1) * e.sub * icos(a & 0xFFF) >> 12), std::clamp(top, y - kTop, std::max(y, y - kTop)),
                grey(0x60), low ? 0x12 : 0, far ? 0x3F : 0);
    };
    const Corner q[4] = {edge(high, false, false), edge(high, true, false), edge(high - kLong, false, true),
                         edge(high - kLong, true, true)};
    shade_quad(fb, any ? &flames : nullptr, q, QUAD_ADD, any ? 0 : rgb(255, 110, 20));
  }
}

void draw_shafts(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  constexpr double kOut = 0x18;
  for (const LightShaft& s : hellfire_shafts(e.timer)) {
    const double cs = icos(s.turn) / 4096.0, sn = isin(s.turn) / 4096.0;
    if ((cs > 0) != (e.params > 0)) continue;
    Corner q[4];
    for (int k = 0; k < 4; ++k) {
      const double x = k & 1 ? s.half : -s.half, near = 1024 / (1024 - x * sn - kOut * cs);
      q[k] = at(sx(e, cam_x) + (x * cs - kOut * sn) * near, sy(e, cam_y) - (k & 2 ? 0 : s.height) * near,
                k & 2 ? Tint{0xC0, 0xC0, 0xD0} : Tint{0x20, 0x20, 0x40});
    }
    shade_quad(fb, nullptr, q, QUAD_ADD);
  }
}

}  // namespace

// What lies under its picture; true when that is all of it.
bool draw_beast(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  switch (e.kind) {
    case EnemyKind::BoneArk: return e.gone || draw_ark(fb, e, cam_x, cam_y);
    case EnemyKind::BoneArkSkull: draw_gathering(fb, e, cam_x, cam_y); return false;
    case EnemyKind::BoneArkShot: draw_shot_under(fb, e, cam_x, cam_y); return false;
    case EnemyKind::BoneArkPiece: draw_ark_piece(fb, e, cam_x, cam_y); return true;
    case EnemyKind::LossothFire: draw_floor_fire(fb, e, cam_x, cam_y); return true;
    case EnemyKind::Discus: draw_chain(fb, e, cam_x, cam_y); return false;
    case EnemyKind::DiscusLord:
      if (!e.defeated) return false;
      draw_black_hole(fb, e, cam_x, cam_y);
      return true;
    case EnemyKind::HellfireBeast: draw_casting(fb, e, cam_x, cam_y); return false;
    case EnemyKind::HellfireBolt: draw_bolt(fb, e, cam_x, cam_y); return true;
    case EnemyKind::HellfirePillar: draw_pillar(fb, e, cam_x, cam_y); return true;
    case EnemyKind::HellfireLight: draw_shafts(fb, e, cam_x, cam_y); return true;
    case EnemyKind::HellfirePunch: return true;
    default: return false;
  }
}

// What lies over it.
void draw_beast_after(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  switch (e.kind) {
    case EnemyKind::BoneArkSkull: return draw_skull_glow(fb, e, cam_x, cam_y);
    case EnemyKind::BoneArkShot:
      if (shot_fading_out(e)) glow(fb, 0x15F, shot_light(e, cam_x, cam_y, 0x40), QUAD_ADD, kSpark);
      return;
    case EnemyKind::LossothLantern: return draw_pyre(fb, e, cam_x, cam_y);
    case EnemyKind::Discus: return draw_blade_after(fb, e, cam_x, cam_y);
    case EnemyKind::HellfireBeast: return draw_hand_light(fb, e, cam_x, cam_y);
    default: return;
  }
}

}  // namespace rq
