// The Doppelganger and his room (doppelganger.h). He is drawn as Alucard is,
// in his own stage's colours; his blades, the door and the stone blocks from
// the stage's sprite sets 3, 4 and 15; the light, the swirl round the door
// and the disc left in it are worked out here. Without the pictures all of
// it is plain shapes.
#include <algorithm>
#include <cmath>

#include "render.h"
#include "render_quad.h"
#include "requiem/doppelganger.h"
#include "requiem/game_tables.h"
#include "requiem/sprites.h"
#include "requiem/trig.h"
#include "requiem/weapons.h"

namespace rq {

extern const SpriteBank* g_sprite_bank;

namespace {
const DopFight* g_dop = nullptr;
int g_cam_x = 0, g_cam_y = 0;

// The swirl's eight arms: where each starts, how fast it turns (4096 a turn)
// and how big its sparks are.
const GameTable<int16_t> kSwirlAngles("bo4.swirl_angles", 8);
const GameTable<int16_t> kSwirlSpeeds("bo4.swirl_speeds", 8);
const GameTable<int16_t> kSwirlSizes("bo4.swirl_sizes", 8);

// Where things stand, back to front.
constexpr int Z_FIRST_PAIR = 0x0F;  // the door's outer pair; each pair inside it one further back
constexpr int Z_DOORWAY = 0x40;     // the white in the doorway, then the disc
constexpr int Z_FADING = 0x56;      // him, once he is drawn into the middle
constexpr int Z_CLOSING = 0x5E;     // the door's halves as they close
constexpr int Z_BLOCKS = 0x88;
constexpr int Z_LIGHT = 0xD0;

constexpr int OWN_COLOURS = 0x200;     // his palette, of his stage's
constexpr int DOOR_COLOURS = 0x804F;   // the door's; nine more as lightning runs over it
constexpr int kUpperHalf = 98, kLowerHalf = 100;  // the door's pictures, two of each
constexpr int kBlockPicture = 114;     // a block coming out of the wall: three, the last whole
constexpr int kUpright = -0x400;       // the halves close from the sides

const uint32_t kStone = rgb(96, 90, 104), kWhite = rgb(255, 255, 255);

// The door and the blocks: the same in the Outer Wall's room beside his,
// which has none of these pictures of its own.
const SpriteSet* stone_set() { return g_sprite_bank ? g_sprite_bank->find("bo4_ovl15") : nullptr; }

uint32_t toward(uint32_t from, uint32_t to, int k) {  // k of 128 of the way
  k = std::clamp(k, 0, 128);
  auto part = [k](int a, int b) { return uint8_t((a * (128 - k) + b * k) / 128); };
  return rgb(part(red(from), red(to)), part(green(from), green(to)), part(blue(from), blue(to)));
}

void veil(Framebuffer& fb, Rect r, uint32_t c, int k) {
  for (int y = std::max(0, r.y); y < std::min(fb.height(), r.bottom()); ++y)
    for (int x = std::max(0, r.x); x < std::min(fb.width(), r.right()); ++x) fb.put(x, y, toward(fb.get(x, y), c, k));
}

void add_light(Framebuffer& fb, Rect r, int amount) {
  auto lift = [amount](int v) { return uint8_t(std::min(255, v + amount)); };
  for (int y = std::max(0, r.y); y < std::min(fb.height(), r.bottom()); ++y)
    for (int x = std::max(0, r.x); x < std::min(fb.width(), r.right()); ++x) {
      const uint32_t c = fb.get(x, y);
      fb.put(x, y, rgb(lift(red(c)), lift(green(c)), lift(blue(c))));
    }
}

// ---- him ----

// The blade of light his swing leaves, just behind him, added in.
void draw_blade(Framebuffer& fb, const Player& b, int sx, int sy) {
  const WeaponData* arms = b.weapons;
  if (!arms || !g_sprite_bank || !b.swing.active || !b.swing.data) return;
  const WeaponData::Equip* item = arms->equip(b.swing.item);
  const WeaponData::Weapon* w = item ? arms->weapon(item->weapon) : nullptr;
  const int variant = w ? int(b.anim.anim) - w->first_anim : -1;
  if (variant < 0 || variant > 6 || b.anim.pose < 0 || b.anim.pose >= int(w->frames[variant].size())) return;
  const SpriteSet* set = g_sprite_bank->find(b.swing.hand ? "bo4_ovl4" : "bo4_ovl3");
  if (!set) return;
  SpriteDraw d;
  d.palette = b.swing.hand ? 0x210 : 0x211;
  d.blend = blend_mode::ADD;
  d.flip = b.facing_left;
  draw_sprite(fb, g_sprite_bank->palettes, *set, w->frames[variant][size_t(b.anim.pose)], sx, sy, d);
}

// Beaten: he reddens, tips over backwards and falls away a dot at a time,
// the dots of each 16 x 16 square going in the same scattered order.
bool draw_beaten(Framebuffer& fb, const DopFight& f, int sx, int sy) {
  constexpr int kSize = 128, kMid = kSize / 2;
  static Framebuffer own(kSize, kSize);
  own.clear(0);
  Player b = f.body;
  if (!draw_hero_double(own, b, nullptr, OWN_COLOURS, kMid, kMid)) return false;
  const int age = std::clamp(f.dying - 2, 0, 120);
  const int warm = 128 + age, cold = 128 - age;
  constexpr int kInOrder = 139;  // undoes the order's step of 35 (35 * 139 = 1 mod 256)
  const auto gone = [&](int x, int y) {
    const int dot = (y & 15) * 16 + ((x >> 1) & 7) * 2 + ((x & 1) ? 0 : 1);
    return ((dot * kInOrder) & 0xFF) < f.dissolve * 4;
  };
  const int turn = b.facing_left ? -f.die_turn : f.die_turn;
  const double cs = icos(turn) / 4096.0, sn = isin(turn) / 4096.0;
  for (int y = -kMid; y < kMid; ++y)
    for (int x = -kMid; x < kMid; ++x) {
      const int u = int(std::floor((x + 0.5) * cs + (y + 0.5) * sn)) + kMid;
      const int v = int(std::floor(-(x + 0.5) * sn + (y + 0.5) * cs)) + kMid;
      const uint32_t c = own.get(u, v);
      if (!(c >> 24) || gone(u, v)) continue;
      fb.put(sx + x, sy + y, rgb(uint8_t(std::min(255, red(c) * warm / 128)), uint8_t(green(c) * cold / 128),
                                 uint8_t(blue(c) * cold / 128)));
    }
  return true;
}

// Without the pictures: a dark crimson box over his body (Alucard's own box
// for the pose), a pale notch on the side he faces; a dotted outline as mist.
void draw_box(Framebuffer& fb, const DopFight& f, const Enemy& e, int cam_x, int cam_y) {
  const Player& b = f.body;
  const bool alive = e.frame == dop::P_BODY;
  Rect box = b.hurtbox();
  if (box.empty() || !alive) box = Rect{fx_floor(e.x) - 7, fx_floor(e.y) - 20, 14, 40};
  box.x -= cam_x;
  box.y -= cam_y;
  const bool misty = alive && (b.state == PlayerState::Mist || b.state == PlayerState::UnmorphMist);
  uint32_t fill = rgb(110, 40, 60);
  if (e.flash & 1) fill = kWhite;
  if (!alive) fill = toward(fill, rgb(250, 40, 20), f.dying * 2);
  for (int y = 0; y < box.h; ++y)
    for (int x = 0; x < box.w; ++x) {
      const bool rim = x == 0 || y == 0 || x == box.w - 1 || y == box.h - 1;
      if (misty && (!rim || ((x + y) & 1))) continue;
      if (e.frame == dop::P_DISSOLVING && int((uint32_t(x * 37 + y * 101) * 2654435761u) >> 26) < e.alpha) continue;
      fb.put(box.x + x, box.y + y, misty ? rgb(170, 120, 150) : rim ? rgb(40, 10, 20) : fill);
    }
  if (alive && !misty) fb.fill_rect(b.facing_left ? box.x + 1 : box.right() - 3, box.y + box.h / 3, 2, 3, rgb(240, 200, 210));
}

void draw_him(Framebuffer& fb, const DopFight& f, const Enemy& e, int cam_x, int cam_y) {
  if (e.frame == dop::P_NONE) return;
  const int sx = fx_floor(e.x) - cam_x, sy = fx_floor(e.y) - cam_y;
  if (e.frame != dop::P_BODY) {
    draw_hero_effects(fb, f.effects, f.body, false, cam_x, cam_y);
    if (!draw_beaten(fb, f, sx, sy)) draw_box(fb, f, e, cam_x, cam_y);
    draw_hero_effects(fb, f.effects, f.body, true, cam_x, cam_y);
    return;
  }
  // The cloud stands in for him while he is mist.
  if (g_sprite_bank && g_sprite_bank->find("hud") && f.cloud.active() && f.cloud.step != MistCloud::DONE) {
    draw_mist_cloud(fb, *g_sprite_bank, f.cloud, f.body, cam_x, cam_y);
    return;
  }
  draw_hero_effects(fb, f.effects, f.body, false, cam_x, cam_y);
  draw_after_images(fb, f.images, f.body, OWN_COLOURS, cam_x, cam_y);
  draw_blade(fb, f.body, sx, sy);
  if (!draw_hero_double(fb, f.body, &f.change, f.tint ? f.tint : OWN_COLOURS, sx, sy, &f.lights)) draw_box(fb, f, e, cam_x, cam_y);
  draw_hero_effects(fb, f.effects, f.body, true, cam_x, cam_y);
}

void draw_knife(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  const int x = fx_floor(e.x) - cam_x, y = fx_floor(e.y) - cam_y;
  const int ahead = e.flip ? 1 : -1;  // the way he faced as he threw it
  const Framebuffer* pic = stage_picture_piece("dop_knife", 0x1AB, 1);
  const bool glanced = e.step == 2;
  if (!pic) {
    if (glanced) fb.fill_rect(x - 3, y - 3, 6, 6, rgb(150, 150, 160));
    else fb.fill_rect(x - 8, y - 1, 16, 3, rgb(220, 220, 235));
    return;
  }
  // The picture stands on its point: laid along his throw, and end over end
  // once it has glanced off, fading for its last half second.
  const double turn = glanced ? ahead * e.spin * 6.283185307179586 / 4096.0 : 0.0;
  const double cs = std::cos(turn), sn = std::sin(turn);
  const bool fading = glanced && e.timer <= 0x20;
  Corner q[4];
  for (int k = 0; k < 4; ++k) {
    const double along = ((k & 1) ? 12 : -12) * ahead, across = (k & 2) ? 4 : -4;
    q[k].x = x + along * cs - across * sn;
    q[k].y = y + along * sn + across * cs;
    q[k].u = (k & 2) ? pic->width() : 0;
    q[k].v = (k & 1) ? 0 : pic->height();
    if (fading) q[k].r = q[k].g = q[k].b = 0x20 + 2 * e.timer;
  }
  shade_quad(fb, pic, q, fading ? QUAD_ADD : QUAD_OVER);
  if (e.step != 1) return;
  // The trail of light behind it, longer the further it has flown.
  const int from = x - 8 * ahead, length = std::abs(12 * (e.timer2 / 2) - 8);
  const int back = 12 * (e.timer2 / 2) >= 8 ? -ahead : ahead;
  for (int i = 0; i <= length; ++i) {
    const int px = from + back * i, k = length ? length - i : 1, of = std::max(1, length);
    if (px < 0 || px >= fb.width() || y < 1 || y > fb.height()) continue;
    const uint32_t c = fb.get(px, y - 1);
    fb.put(px, y - 1, rgb(uint8_t(std::min(255, red(c) + 0x7F * k / of)), uint8_t(std::min(255, green(c) + 0x3F * k / of)), blue(c)));
  }
}

// ---- the room ----

void draw_door_piece(Framebuffer& fb, const DopDoorPiece& p, int dx, int dy) {
  const int x = dx + p.dx(), y = dy + p.dy();
  if (const SpriteSet* set = stone_set()) {
    SpriteDraw d;
    d.palette = DOOR_COLOURS + p.charge;
    d.opacity = p.opacity;
    d.rotate = p.turn;
    d.scale_x = d.scale_y = p.size;
    const int beat = p.step == 4 ? p.flicker / 2 : p.flicker;  // slower once it flies
    draw_sprite(fb, g_sprite_bank->palettes, *set, (p.reverse ? kLowerHalf : kUpperHalf) + (beat & 1), x, y, d);
    return;
  }
  const int half = 40 - p.pair * 4;  // the layers get smaller inward
  const bool sideways = p.pair & 1;
  Rect r = sideways ? Rect{p.reverse ? x : x - half, y - half, half, half * 2}
                    : Rect{x - half, p.reverse ? y : y - half, half * 2, half};
  veil(fb, r, p.step == 2 ? rgb(150, 160, 230) : kStone, p.opacity);
}

// The two halves of the door closing over the disc after the fight.
void draw_closing(Framebuffer& fb, const DopFight& f, int dx, int dy) {
  for (int side = -1; side <= 1; side += 2) {
    const int x = dx + side * (64 - f.close / 2);
    if (const SpriteSet* set = stone_set()) {
      SpriteDraw d;
      d.rotate = kUpright;
      const int beat = f.close < 128 ? f.close & 1 : 0;
      draw_sprite(fb, g_sprite_bank->palettes, *set, (side < 0 ? kUpperHalf : kLowerHalf) + beat, x, dy, d);
    } else {
      fb.fill_rect(side < 0 ? x - 32 : x, dy - 40, 32, 80, kStone);
    }
  }
}

// The opening light: white while he comes out of it, then a slowly pulsing
// disc whose rim runs through the colours, as in the warp rooms.
void draw_doorway(Framebuffer& fb, const DopFight& f, int dx, int dy, int gap) {
  if (f.light_step < 5) {
    fb.fill_rect(dx - gap - 32, dy - 72, 2 * gap + 64, 0x94, kWhite);
    return;
  }
  constexpr int kWedges = 16, kRadius = 64;
  const Framebuffer* disc = stage_picture_piece("dop_disc", 0x15F, 1);
  const int heart = std::clamp((isin(f.phase) >> 8) + 0xD0, 0, 0xFF), strength = (icos(f.phase) >> 8) + 0xD0;
  const auto shade = [&](int k) { return ((isin(f.turning + k * 0x200) + 0x1000) >> 6) * strength / 256; };
  Corner rim[kWedges + 1];
  for (int k = 0; k <= kWedges; ++k) {
    const int a = k * 0x1000 / kWedges;
    Corner& c = rim[k];
    c.x = dx + kRadius * icos(a) / 4096.0;
    c.y = dy - kRadius * isin(a) / 4096.0;
    c.u = 32 + (30 * icos(a) >> 12);
    c.v = 32 - (30 * isin(a) >> 12);
    c.r = shade(k);
    c.g = shade(k + 5);
    c.b = shade(k + 10);
  }
  Corner middle;
  middle.x = dx;
  middle.y = dy;
  middle.u = middle.v = 32;
  middle.r = middle.g = middle.b = heart;
  for (int k = 0; k < kWedges; ++k) {
    const Corner q[4] = {rim[k], rim[k + 1], middle, middle};
    shade_quad(fb, disc, q, QUAD_OVER, disc ? 0 : kWhite);
  }
}

// The light through the parting door: soft-edged, as wide as the last pair
// has opened.
void draw_beam(Framebuffer& fb, int dx, int dy, int gap) {
  constexpr int kEdge = 32, kStep = 8, kCore = 16;
  for (int i = 0; i < kEdge; ++i)
    add_light(fb, {dx - gap - kEdge + i, dy - 72 + i, 2 * (gap + kEdge - i), 0x94 - 2 * i}, kStep);
  add_light(fb, {dx - gap, dy - 40, 2 * gap, 0x54}, kStep * kCore);
}

// The swirl: eight arms of sparks turning about the door, each leaning out
// of the wall so its far end comes nearest.
void draw_swirl(Framebuffer& fb, const DopFight& f, int dx, int dy) {
  constexpr int kLean = 0x280, kReach = 0xC0, kApart = 3, kFar = 0x140, kEye = 256;
  const double lean_x = icos(kLean) / 4096.0, lean_z = isin(kLean) / 4096.0;
  for (int arm = 0; arm < 8; ++arm) {
    const int angle = kSwirlAngles[size_t(arm)] + kSwirlSpeeds[size_t(arm)] * (f.swirl - 1);
    const double cs = icos(angle) / 4096.0, sn = isin(angle) / 4096.0;
    const int size = std::max(0, (kSwirlSizes.loaded() ? kSwirlSizes[size_t(arm)] : 0) - f.swirl_fade / 16);
    if (size == 0) continue;
    const auto place = [&](Corner& c, int along, int across) {
      const double x = along * lean_x, depth = kFar - along * lean_z;
      c.x = dx + (x * cs - across * sn) * kEye / depth;
      c.y = dy + (x * sn + across * cs) * kEye / depth;
    };
    for (int j = 0; j * kApart < kReach; ++j) {
      const int dim = 0x20 - j / 4, at = j * kApart;
      Corner q[4];
      place(q[0], at, -size);
      place(q[1], at + size, 0);
      place(q[2], at - size, 0);
      place(q[3], at, size);
      for (Corner& c : q) {
        c.r = std::max(0, dim - (arm % 3) * 8);
        c.g = std::max(0, dim - (arm % 2) * 8);
        c.b = std::max(0, dim - (arm % 4) * 8);
      }
      shade_quad(fb, nullptr, q, QUAD_ADD);
    }
  }
}

void draw_block(Framebuffer& fb, const DopBlock& b, int cam_x, int cam_y) {
  if (b.step == 0 || b.step == 5) return;
  const int x = b.x + b.slide / 0x10000 - cam_x, y = fx_floor(b.y) - cam_y;
  if (const SpriteSet* set = stone_set()) {
    const int picture = kBlockPicture + (b.step == 1 ? std::clamp(b.timer - 1, 0, 2) : 2);
    draw_sprite(fb, g_sprite_bank->palettes, *set, picture, x, y, SpriteDraw{});
    return;
  }
  fb.fill_rect(x - 16, y, 32, 16, rgb(118, 112, 104));
  fb.fill_rect(x - 16, y, 32, 1, rgb(168, 160, 150));
  fb.fill_rect(x - 16, y + 15, 32, 1, rgb(62, 58, 54));
}
}  // namespace

void set_dop_fight(const DopFight* f, int cam_x, int cam_y) {
  g_dop = f && f->active ? f : nullptr;
  g_cam_x = cam_x;
  g_cam_y = cam_y;
}

void draw_dop(Framebuffer& fb, const Enemy& e, int cam_x, int cam_y) {
  if (e.kind == EnemyKind::DopKnife) { draw_knife(fb, e, cam_x, cam_y); return; }
  if (g_dop && !g_dop->pulled_in) draw_him(fb, *g_dop, e, cam_x, cam_y);  // then behind the room's tiles
}

void draw_dop_room(Framebuffer& fb, int cam_x, int cam_y, int z0, int z1) {
  if (!g_dop) return;
  const DopFight& f = *g_dop;
  const auto now = [&](int z) { return z >= z0 && z < z1; };
  const int dx = f.x - cam_x, dy = f.y - cam_y;
  const int gap = std::abs(f.door.back().dist / 0x10000);
  for (size_t i = f.door.size(); i-- > 0;)
    if (f.door[i].step != 5 && now(Z_FIRST_PAIR + 1 - f.door[i].pair)) draw_door_piece(fb, f.door[i], dx, dy);
  if (f.lit && now(Z_DOORWAY)) draw_doorway(fb, f, dx, dy, gap);
  if (f.pulled_in && !f.dissolved && now(Z_FADING)) {
    Enemy e;
    e.x = f.die_x;
    e.y = f.die_y;
    e.alpha = f.dissolve;
    e.frame = f.dissolving ? dop::P_DISSOLVING : dop::P_DYING;
    draw_him(fb, f, e, cam_x, cam_y);
  }
  if (f.close >= 0 && now(Z_CLOSING)) draw_closing(fb, f, dx, dy);
  if (now(Z_BLOCKS))
    for (const DopBlock& b : f.blocks) draw_block(fb, b, cam_x, cam_y);
  if (now(Z_LIGHT)) {
    if (f.light_step == 1 || f.light_step == 2) draw_beam(fb, dx, dy, gap);
    if (f.swirl > 0) draw_swirl(fb, f, dx, dy);
  }
}

// The white that takes the whole screen as he appears, over everything but
// the numbers.
void draw_dop_overlay(Framebuffer& fb) {
  if (!g_dop) return;
  const DopFight& f = *g_dop;
  const int white = f.light_step == 2 || f.light_step == 3 ? f.light : f.flash;
  if (white > 0) add_light(fb, {0, 0, fb.width(), fb.height()}, white);
}

}  // namespace rq
