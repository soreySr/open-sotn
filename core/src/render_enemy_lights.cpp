// The small polygons that go with some enemies' pictures (behaviour: the
// stone rose's flash, Ctulhu's fireball and ice, Diplocephalus's fireball,
// the merman's leap and the flames he ends in, the warg's end). What they
// show is worked out from the enemy itself; the pictures are extras.json's
// effects and the stages' rects in sprites.json. Without pictures only
// plain lights are drawn.
#include <algorithm>

#include "render.h"
#include "render_quad.h"
#include "requiem/enemy.h"
#include "requiem/sprites.h"

namespace rq {

extern const SpriteBank* g_sprite_bank;

namespace {

enum EffectPicture { TRAIL = 19, SHIMMER = 26, FLAME_LIGHT = 27, WHITE_DISC = 28 };

struct Rgb {
  int r, g, b;
};
constexpr Rgb grey(int level) { return {level, level, level}; }

// A picture (or a plain colour) over a box, shaded all alike.
struct Box {
  double left, top, right, bottom;
};
void lay(Framebuffer& fb, const Framebuffer* pic, const Box& at, Rgb c, int blend, uint32_t flat, bool turned = false, int rows = -1) {
  const int w = pic ? pic->width() : 0, h = pic ? (rows < 0 ? pic->height() : rows) : 0;
  const int from = turned ? w : 0, to = turned ? 0 : w;
  const Corner q[4] = {{at.left, at.top, from, 0, c.r, c.g, c.b},
                       {at.right, at.top, to, 0, c.r, c.g, c.b},
                       {at.left, at.bottom, from, h, c.r, c.g, c.b},
                       {at.right, at.bottom, to, h, c.r, c.g, c.b}};
  shade_quad(fb, pic, q, blend, pic ? 0 : flat);
}
Box around(int x, int y, double half) { return {x - half, y - half, x + half, y + half}; }

// The ice wave's wake. Every seven frames a curtain of frost begins at the
// wave's foot, following it and rising 12 px a frame; then it lets go,
// spreads, sinks and dims. Every third frame an ice crystal stands up
// where the wave is, growing through its pictures as it dims.
void ice_wake(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  constexpr int GROWS = 7, LINGERS = 25, EACH = 3, CRYSTALS = 13, HOLDS = 4;
  const int way = e.flip ? 1 : -1, x = fx_floor(e.x) - cam_x, y = fx_floor(e.y) - cam_y, foot = y + 40;
  const auto was = [&](int ago) { return x - way * 4 * ago; };
  const Framebuffer* frost = effect_picture_piece(SHIMMER);
  for (int begun = (e.timer - 1) % GROWS; begun < e.timer && begun < GROWS + LINGERS; begun += GROWS) {
    const int loose = begun - (GROWS - 1);  // frames since it let go (its last growing frame counts)
    Box b{double(was(begun)), double(foot - 12 * std::min(begun + 1, GROWS)), double(was(std::max(0, loose))), double(foot)};
    int rows = std::min(4 * (begun + 1), 24), level = 0x80;
    if (loose >= 0) {
      const int n = loose + 1;
      level -= 5 * n;
      rows -= n;
      b.top += 3 * n;
      b.left -= way * 2 * n;
      b.right += way * 2 * n;
    }
    if (rows <= 0 || level <= 0 || b.top > b.bottom) continue;
    if (frost) lay(fb, frost, b, grey(level), QUAD_HALF, 0, loose >= 0 && !(e.timer & 1), rows);
  }
  for (int ago = (e.timer - 1) % EACH; ago < e.timer; ago += EACH) {
    const int level = 0x60 - 4 * (ago + 1), piece = ago / HOLDS + 1;
    if (level <= 0 || piece > CRYSTALS) break;
    const int at = was(ago);
    lay(fb, stage_picture_piece("ctulhu_ice", 0x234, piece),
        {double(at + 16), double(y - 24 + 2 * std::min(ago + 1, 20)), double(at - 16), double(y + 48)}, grey(level), QUAD_ADD, rgb(40, 60, 90));
  }
}

}  // namespace

void draw_enemy_wake(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  if (e.gone) return;
  const int x = fx_floor(e.x) - cam_x, y = fx_floor(e.y) - cam_y;
  switch (e.kind) {
    case EnemyKind::StoneRose:  // its root's flash as it goes
      if (e.path.size() == 2)
        lay(fb, effect_picture_piece(WHITE_DISC), around(x, y, e.path[0]), grey(e.path[1]), QUAD_ADD, rgb(255, 255, 255));
      return;
    case EnemyKind::CtulhuFireball:  // a faint light every other frame
      if (e.step && (e.age & 1))
        lay(fb, stage_picture_piece("ctulhu_glow", 0x239, 1), around(x, y, 24), grey(0x20), QUAD_ADD, rgb(80, 120, 200));
      return;
    case EnemyKind::CtulhuShockwave:
      if (e.step == 1) ice_wake(fb, e, cam_x, cam_y);
      return;
    case EnemyKind::FlameSpit: {  // the first flame's light, shrinking away and dimming where it began
      if (e.path.size() != 2) return;
      const int level = 0x60 - 4 * e.timer;
      if (level < 0x10) return;
      const double half = 0x20 * 0x400 / double(0x400 + 0x80 * e.timer);
      if (const Framebuffer* pic = effect_picture_piece(FLAME_LIGHT))
        lay(fb, pic, around(e.path[0] - cam_x, e.path[1] - cam_y, half), grey(level), QUAD_OVER, 0);
      return;
    }
    default:
      return;
  }
}

// The spots of light Diplocephalus's fireball leaves, going out through
// seven pictures (the first for one frame, the others two each).
void draw_fireball_trail(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  constexpr int PICTURES = 7;
  const int spots = int(e.path.size() / 2);
  for (int n = 0; n < spots; ++n) {
    const int age = (spots - 1 - n) * 2 + (e.cycle & 1 ? 0 : 1), picture = (age + 1) / 2;
    if (picture >= PICTURES) continue;
    const double left = e.path[size_t(n * 2)] - 12 - cam_x, top = e.path[size_t(n * 2 + 1)] - 12 - cam_y;
    lay(fb, effect_picture_piece(TRAIL + picture), {left, top, left + 28, top + 28}, grey(0x40), QUAD_ADD, rgb(200, 110, 40));
  }
}

bool draw_enemy_shape(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  if (e.kind == EnemyKind::Merman2 && e.frame == 17 && e.path.size() == 2) {
    // Leaping: tinted blue, less so as it slows; still where it started
    // from until it is out of the water.
    const Framebuffer* pic = stage_picture_piece("merman_leap", e.params & 1 ? 0x28D : 0x28C, e.params & 1 ? 2 : 1);
    if (!pic) return false;
    const bool out = e.step_s == 2;
    const int x = (out ? fx_floor(e.x) : e.path[0]) - cam_x, y = (out ? fx_floor(e.y) : e.path[1]) - cam_y;
    const int pace = (std::abs(e.vy) >> 12) - 10;
    const Rgb tint = out ? Rgb{0x80 - pace / 2, 0x80 - pace / 2, 0xC0 + pace / 2} : Rgb{0x40, 0x40, 0xA0};
    const double left = e.flip ? x - 17 : x - 15;
    lay(fb, pic, {left, y - 17.0, left + 32, y + 39.0}, tint, QUAD_OVER, 0, e.flip);
    return true;
  }
  if (e.kind == EnemyKind::Warg && e.defeated && e.step_s == 2) {
    // The black shape it burned down to: its picture in white, taken away
    // from what is behind, less and less.
    const SpriteSet* set = sprite_set_of(e);
    if (!set || !set->has_frame(e.frame)) return false;
    constexpr int WIDE = 0x80, HIGH = 0x60, OX = 0x40, OY = 0x30;
    Framebuffer shape(WIDE, HIGH);
    shape.clear(0);
    SpriteDraw d;
    d.palette = e.palette;
    d.flip = e.flip;
    draw_sprite(shape, g_sprite_bank->palettes, *set, e.frame, OX, OY, d);
    for (int v = 0; v < HIGH; ++v)
      for (int u = 0; u < WIDE; ++u)
        if (shape.get(u, v) >> 24) shape.put(u, v, rgb(255, 255, 255));
    const double left = fx_floor(e.x) - OX - cam_x, top = fx_floor(e.y) - OY - cam_y;
    lay(fb, &shape, {left, top, left + WIDE, top + HIGH}, grey(e.opacity), QUAD_SUB, 0);
    return true;
  }
  return false;
}

}  // namespace rq
