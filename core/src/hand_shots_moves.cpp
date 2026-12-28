// What swings and special moves throw off (hand_shots.h): trails of slashes,
// lightning and flames along the blade, stars, coins, the dashes of the
// katanas and the Alucard Sword. After sotn-decomp's src/weapon/ files (w_001,
// w_006, w_007, w_037 to w_039, w_043, w_048 to w_051, w_053 to w_056) for
// the rules; the code is ours. The Sword of Dawn's warriors have their own
// file (hand_shots_dawn.cpp).
//
// Most of these belong to the swing that made them: they follow him and end
// with it (`swinging`).
#include <cmath>

#include "hand_shots_internal.h"

namespace rq::shots {
namespace {

const GameTable<int16_t> kFistAt("weapon.fist_at", 14);
const GameTable<uint8_t> kFistShades("weapon.fist_shades", 8), kFlurryUv("weapon.flurry_uv", 8);
const GameTable<uint16_t> kFistFire("weapon.fist_fire", 18);
const GameTable<int16_t> kMacePalettes("weapon.mace_palettes", 14);
const GameTable<int32_t> kMaceRise("weapon.mace_rise", 5);
const GameTable<uint16_t> kFlailBall("weapon.star_flail_ball", 10);
const GameTable<int16_t> kFlailAt("weapon.star_flail_at", 14);
const GameTable<int16_t> kJewelAt("weapon.sword_at", 28), kGoldPalettes("weapon.gold_palettes", 6);
const GameTable<uint16_t> kGoldCoin("weapon.gold_coin", 16);
const GameTable<uint16_t> kEcho("weapon.sword_echo", 42);
const GameTable<uint16_t> kBladeColours("weapon.blade_colours", 16);
const GameTable<int16_t> kBladeAt("weapon.blade_at", 28);
const GameTable<uint16_t> kRing("weapon.firebrand_ring", 18), kFlame("weapon.firebrand_flame", 28),
    kBurst("weapon.firebrand_burst", 28);
const GameTable<int16_t> kWaveShape("weapon.wave_shape", 24);
const GameTable<uint16_t> kWaveColours("weapon.wave_colours", 16);
const GameTable<uint16_t> kTerminus("weapon.terminus_flash", 10);
const GameTable<int16_t> kKatana1("weapon.katana_palettes", 10), kKatana2("weapon.katana_palettes2", 10),
    kKatana("weapon.katana_slashes", 336);
const GameTable<int16_t> kMuramasa1("weapon.muramasa_palettes", 10), kMuramasa2("weapon.muramasa_palettes2", 10),
    kMuramasa("weapon.muramasa_slashes", 70);
const GameTable<int16_t> kDripX("weapon.muramasa_drip_x", 4), kDripY("weapon.muramasa_drip_y", 4);

constexpr int MURAMASA_FILE = 56;

// The swing that made it is still going on.
bool swinging(const HandShot& s, const HandContext& c) {
  const Player::Swing& w = c.player->swing;
  return w.active && !w.failed && w.item == s.item;
}
void follow(HandShot& s, const HandContext& c) {
  s.x = c.player->x;
  s.y = c.player->y;
  s.left = c.player->facing_left;
}
// Where he raises a weapon over his head, in most of the moves.
constexpr int RAISED_X = 12, RAISED_Y = -26;
void follow_raised(HandShot& s, const HandContext& c, int up = RAISED_Y) {
  follow(s, c);
  s.x += fx_from_int(RAISED_X) * dir(s);
  s.y += fx_from_int(up);
}

HandShot& bit(HandShots& all, HandContext& c, ShotKind kind, int item, int hand, int param = 0) {
  HandShot& s = piece(all, c, kind, item, hand);
  s.loose = true;
  s.param = param;
  return s;
}

// The line of the blade in the swing's variant: where it starts and how far
// it reaches (`part` of 12ths of it), in room px.
struct Blade { int x = 0, y = 0, dx = 0, dy = 0; };
Blade blade_line(const HandContext& c, const GameTable<int16_t>& at, int variant, int part) {
  const Player& p = *c.player;
  const size_t row = size_t(std::clamp(variant, 0, 6)) * 4;
  const int side = p.facing_left ? -1 : 1;
  Blade b;
  if (!at.loaded()) return {fx_floor(p.x) + 24 * side, fx_floor(p.y) - 14, 64 * part / 12 * side, 0};
  b.x = fx_floor(p.x) + at[row] * side;
  b.y = fx_floor(p.y) + at[row + 1];
  b.dx = at[row + 2] * part / 12 * side;
  b.dy = at[row + 3] * part / 12;
  return b;
}
int swing_variant(const HandShot& s, const HandContext& c) {
  const WeaponData::Equip* e = c.weapons->equip(s.item);
  const WeaponData::Weapon* w = e ? c.weapons->weapon(e->weapon) : nullptr;
  return w ? int(c.player->anim.anim) - w->first_anim : 0;
}

// The square slash picture on a weapon's sheet, `half` px from its middle to
// a corner, turned and mirrored with him.
struct Slash {
  int half = 32, turn = 0;
  bool flip_u = false, flip_v = false, squashed = false;
};
FxPrim& slash(HandShots& all, const HandShot& s, const HandContext& c, const Slash& k, int palette, int blend) {
  static constexpr int kCorner[4] = {0x600, 0x200, 0xA00, 0xE00};  // top left, top right, bottom left, bottom right
  int x[4], y[4];
  for (int i = 0; i < 4; ++i) {
    x[i] = px(s) + ((icos(k.turn + kCorner[i]) * k.half) >> 12) * dir(s);
    y[i] = py(s) - ((isin(k.turn + kCorner[i]) * k.half) >> (k.squashed ? 13 : 12));
  }
  const Sheet page = sheet(s, c);
  FxPrim& p = all.fx.quad(page.at(k.flip_u ? 192 : 128, k.flip_v ? 64 : 0, k.flip_u ? -64 : 64, k.flip_v ? -64 : 64, palette),
                          x, y, grey(128), blend);
  return p;
}

// --- the katanas ---

// One of a swing's slashes. The first of a set strikes and adds one of the
// other nine each frame; the ones from 0x1E on stay where they were made.
void step_katana(HandShot& s, HandShots& all, HandContext& c) {
  constexpr int kLives = 9, kStays = 0x1E;
  const bool blood = s.a == MURAMASA_FILE;
  const GameTable<int16_t>& rows = blood ? kMuramasa : kKatana;
  const bool leads = s.param == 0 || s.param == 10 || s.param == 20 || s.param == 0x1E || s.param == 0x28;
  const int height = c.player->state == PlayerState::Crouch ? 11 : -5;
  const bool stays = s.param >= kStays || s.speed;  // (speed: the Yasutsuna's, cut from where he stands)
  if (s.step == 0) {
    if (stays) {
      if (!s.b) {  // (the ones after the first are put where it stands)
        if (!s.speed) s.x += fx_from_int(20) * dir(s);
        s.y += fx_from_int(height);
      }
      s.b = 1;
    }
    if (leads || s.param > 0x27) box(s, 30, 32, stays ? 18 : 0);
    if (!(s.param & 3)) c.sound(sfx::WEAPON_SWISH_C);
    s.step = 1;
  }
  if (leads) {
    HandShot& next = child(all, c, s, ShotKind::Katana);
    next.param = s.param + s.n + 1;
    next.a = s.a;
    next.b = s.b;
    next.speed = s.speed;
  }
  if (++s.n >= kLives) { s.alive = false; return; }
  if (!stays) {
    follow(s, c);
    s.x += fx_from_int(38) * dir(s);
    s.y += fx_from_int(height);
  }
  const size_t row = size_t(s.param) * 7;
  if (!rows.loaded() || row + 6 >= rows.size()) {
    if (!rows.loaded() && leads) all.fx.box(px(s) - 20, py(s) - 1, 40, 2, {96, 96, 160}, blend_mode::ADD);
    return;
  }
  Slash k;
  k.flip_u = rows[row];
  k.flip_v = rows[row + 1];
  k.half = rows[row + 3];
  k.turn = rows[row + 4];
  const GameTable<int16_t>& palettes = blood ? (rows[row + 2] ? kMuramasa2 : kMuramasa1) : (rows[row + 2] ? kKatana2 : kKatana1);
  const FxColour tint{rows[row + 5] & 0xFF, rows[row + 5] >> 8 & 0xFF, rows[row + 6] & 0xFF};
  FxPrim& p = slash(all, s, c, k, weapon_palette(s, c, palettes[size_t(s.n - 1)]), blend_mode::ADD);
  for (FxColour& e : p.c) e = tint;
}

void start_slashes(HandShots& all, HandContext& c, int item, int hand, int first, int file) {
  bit(all, c, ShotKind::Katana, item, hand, first).a = file;
}

// The dashes (files 53 and 43): he vanishes, and what is seen of him flies
// out, strikes, and comes back. It keeps time with his own poses.
void step_dash(HandShot& s, HandShots& all, HandContext& c) {
  Player& p = *c.player;
  Player::Shadow& seen = p.shadow;
  if (p.state != PlayerState::SwordWarp) { seen.on = false; s.alive = false; return; }
  const bool alucard_sword = s.b;
  const fx out = alucard_sword ? FX(13) : FX(8), rise = alucard_sword ? FX(0.125) : FX(0.5);
  const int strike = alucard_sword ? 5 : 6, back = alucard_sword ? 14 : 10, home = alucard_sword ? 19 : 15;
  const int pose = p.anim.pose;
  auto fly = [&] {
    move(s);
    const fx slow = FX(15.0 / 32);
    s.vx = s.vx > 0 ? std::max(0, s.vx - slow) : std::min(0, s.vx + slow);
  };
  auto cut = [&](int first) {
    HandShot& k = child(all, c, s, ShotKind::Katana);
    k.param = first;
    k.a = 53;
  };
  switch (s.step) {
    case 0:
      s.vx = out * dir(s);
      s.vy = -rise;
      if (!alucard_sword && s.param) cut(0x28);
      s.step = 1;
      [[fallthrough]];
    case 1:
      fly();
      if (pose < strike) break;
      if (alucard_sword) {
        s.left = !s.left;
        child(all, c, s, ShotKind::WarpSlash);
      } else {
        cut(0x1E);
      }
      s.step = 2;
      break;
    case 2:
      if (!alucard_sword && pose == 8 && p.anim.timer == 1) cut(0x1E);
      if (pose < back) break;
      if (alucard_sword) s.left = !s.left;
      s.vx = -out * dir(s);
      s.vy = rise;
      s.step = 3;
      break;
    case 3:
      fly();
      if (pose >= home || p.anim.timer == -1) { seen.on = false; s.alive = false; return; }
      break;
  }
  seen.on = true;
  seen.left = s.left;
  seen.solid = s.step == 2;
  seen.x = s.x;
  seen.y = s.y;
}

// The Alucard Sword's strike at the far end of the dash.
void step_warp_slash(HandShot& s, HandShots& all, HandContext& c) {
  constexpr int kFirstReach = 0x24, kLastReach = 0x29;
  play(s, kEcho);
  if (s.posed_out) { s.alive = false; return; }
  if (s.pose == 1 || s.pose == 11) c.sound(sfx::ALUCARD_SWORD_SWISH);
  if (s.frame >= kFirstReach && s.frame <= kLastReach) box(s, 35, 8, 27, -19);
  else no_box(s);
  Look k;
  k.blend = blend_mode::ADD;
  picture(all, s, c, s.frame, k);
}

// --- fists ---

void light_strips(const SwingFrame& w, HandShots& all, HandContext& c) {
  if (w.variant > 5) return;
  const int first = w.variant < 4 ? 2 : 1, last = first + (w.param ? 2 : 1);
  if (w.pose < first || w.pose > last) return;
  const Player& p = *c.player;
  const int side = p.facing_left ? -1 : 1;
  const size_t at = size_t(w.variant) * 2;
  const int x = fx_floor(p.x) + (kFistAt.loaded() ? kFistAt[at] : 18) * side;
  const int y = fx_floor(p.y) + (kFistAt.loaded() ? kFistAt[at + 1] : -13);
  const WeaponData::Weapon* record = c.weapons->weapon(w.file * WeaponData::PER_FILE + w.record);
  const int tilt = w.variant == 5 ? -0x200 * side : 0;  // a punch while falling points down
  for (int i = 0; i < 4; ++i) {
    const int front = 16 * side, behind = -(16 + rnd(c, 16)) * side, top = i * 4 - 8;
    int qx[4] = {front, behind, front, behind}, qy[4] = {top, top, top + 4, top + 4};
    for (int k = 0; k < 4; ++k) {
      const int ox = qx[k], oy = qy[k];
      qx[k] = x + ((ox * icos(tilt) + oy * isin(tilt)) >> 12);
      qy[k] = y + ((oy * icos(tilt) - ox * isin(tilt)) >> 12);
    }
    FxPrim& q = all.fx.quad(page(0x1A, 0x80, 0x80 + i * 4, 0x20, 4, record ? record->palette : 0), qx, qy, grey(0), blend_mode::ADD);
    q.c[0] = grey(kFistShades.loaded() ? kFistShades[size_t(i) * 2] : 40);
    q.c[2] = grey(kFistShades.loaded() ? kFistShades[size_t(i) * 2 + 1] : 40);
  }
}

// A ball of fire off a fist, swelling as it goes.
void step_fist_fire(HandShot& s, HandShots& all, HandContext& c) {
  if (s.step == 0) {
    s.vx = FX(4.5) * dir(s);
    s.x += s.vx * 6;
    s.y -= FX(13);
    s.scale = 0x60;
    box(s, 10, 8);
    c.sound(sfx::FIRE_SHOT);
    s.step = 1;
  } else {
    if (s.hit) { s.alive = false; return; }
    s.x += s.vx;
    s.scale = std::min(0x180, s.scale + 0x10);
  }
  if (off_screen(s, c)) { s.alive = false; return; }
  play(s, kFistFire);
  FxPrim& p = shared(all, s, "dra9", std::max(1, s.frame), 0x8000 | 0x1B0, blend_mode::ADD, -1);
  p.draw.scale_x = s.scale;
  p.draw.scale_y = std::min(0x100, s.scale);
}

// How long a held flurry goes on, its sound and the shout it ends with.
bool flurry_over(HandShot& s, HandContext& c, int life, int swish) {
  if (s.step == 0) {
    s.t = life;
    s.step = 1;
    return false;
  }
  if ((s.t & 7) == 7) c.sound(swish);
  if (--s.t > 0) return false;
  c.sound(sfx::VO_ALU_ATTACK_C);
  s.alive = false;
  return true;
}

// Fists all over the place in front of him.
void step_flurry(HandShot& s, HandShots& all, HandContext& c) {
  constexpr int kCount = 16, kEach = 2;
  if (!swinging(s, c)) { s.alive = false; return; }
  if (flurry_over(s, c, 128, sfx::WEAPON_SWISH_C)) return;
  follow(s, c);
  box(s, 18, 10, 28, -12);
  if (s.grains.empty())
    for (int i = 0; i < kCount; ++i) {
      HandShot::Grain g;
      g.a = -i;  // each starts a frame after the one before
      s.grains.push_back(g);
    }
  for (HandShot::Grain& g : s.grains) {
    if (g.a++ < 0) continue;
    const int age = (g.a - 1) % (kEach * 4);  // shown for three beats, then away for one
    if (age == 0) {
      g.b = 26 * dir(s) + rnd(c, 24) - 12;
      g.c = -6 + rnd(c, 18) - 9;
    }
    if (age >= kEach * 3) continue;
    const int x = px(s) + g.b, y = py(s) + g.c, half = 8 * dir(s);
    FxPrim& p = all.fx.quad(sheet(s, c).at(24, 80, 16, 16, 0x100), {x - half, x + half, x - half, x + half},
                            {y - 8, y - 8, y + 8, y + 8}, grey(128), blend_mode::HALF);
    const int open = age / kEach == 1 ? 48 : 0;
    if (kFlurryUv.loaded())
      for (size_t i = 0; i < 4; ++i) { p.u[i] = kFlurryUv[i * 2] + open; p.v[i] = kFlurryUv[i * 2 + 1]; }
  }
}

// --- thrusts ---

// The Rapier's: green streaks. The Were Bane's: one line going back and
// forth through the same space, piece by piece.
void step_thrusts(HandShot& s, HandShots& all, HandContext& c) {
  const bool zigzag = s.kind == ShotKind::Zigzag;
  if (!swinging(s, c)) { s.alive = false; return; }
  if (flurry_over(s, c, 40, sfx::ANIME_SWORD_B)) return;
  follow(s, c);
  box(s, 24, 10, 38, -12);
  const int cx = px(s) + 34 * dir(s), cy = py(s) - 14;
  auto somewhere = [&](HandShot::Grain& g) {
    g.vx = cx + rnd(c, 24) - 12;
    g.vy = cy + rnd(c, 18) - 9;
  };
  const int now = 40 - s.t;
  if (zigzag) {
    constexpr int kPieces = 32, kApart = 2, kShown = 9;
    if (s.grains.empty()) {
      HandShot::Grain g;
      somewhere(g);
      g.vx -= 16 * dir(s);
      s.grains.push_back(g);
    }
    if (now % kApart == 0 && int(s.grains.size()) <= kPieces) {
      HandShot::Grain g;
      somewhere(g);
      g.vx += (s.grains.size() & 1 ? 16 : -16) * dir(s);
      g.a = now;
      s.grains.push_back(g);
    }
    for (size_t i = 1; i < s.grains.size(); ++i) {
      if (now - s.grains[i].a >= kShown) continue;
      const FxColour violet{191, 63, 255};
      all.fx.line(s.grains[i - 1].vx, s.grains[i - 1].vy, s.grains[i].vx, s.grains[i].vy, violet, violet, blend_mode::ADD);
    }
    return;
  }
  constexpr int kStreaks = 24, kOn = 3, kOff = 2;
  if (s.grains.empty())
    for (int i = 0; i < kStreaks; ++i) {
      HandShot::Grain g;
      g.a = -i;
      g.b = 63 + rnd(c, 16);
      s.grains.push_back(g);
    }
  for (HandShot::Grain& g : s.grains) {
    if (g.a++ < 0) continue;
    const int age = (g.a - 1) % (kOn + kOff);
    if (age == 0) somewhere(g);
    if (age < kOn) all.fx.line(g.vx - 12 * dir(s), g.vy, g.vx + 16 * dir(s), g.vy, {15, 63, 15}, {g.b, 255, 63}, blend_mode::ADD);
  }
}

// --- stars ---

// The Moon Rod's: fall back behind him, wait, then rush ahead.
void step_moon_star(HandShot& s, HandShots& all, HandContext& c) {
  enum { START, DRIFT, WAIT, RUSH, GONE };
  if (s.step == START) {
    if (s.t > 0) { --s.t; return; }
    at_hand(s, c, 0, 0);
    s.scale = 0x40;
    s.speed = 0x40;  // how fast it spins
    s.vx = (rnd_fx(c, FX(0.5)) - FX(4)) * dir(s);
    s.vy = rnd_fx(c, 0x2000) + (kMaceRise.loaded() ? kMaceRise[size_t(s.index % 5)] : 0);
    s.angle = -(s.vy >> 4);
    s.turn = rnd(c, 0x1000);
    if (s.index == 0) c.sound(sfx::VO_ALU_ATTACK_A);
    s.step = DRIFT;
    return;
  }
  const fx slow = FX(5.0 / 32);
  switch (s.step) {
    case DRIFT:
      move(s);
      s.vx = s.vx > 0 ? std::max(0, s.vx - slow) : std::min(0, s.vx + slow);
      ++s.scale;
      if (s.vx == 0) { s.step = WAIT; s.t = 24; }
      break;
    case WAIT:
      s.speed += 8;
      if (--s.t == 0) { c.sound(sfx::TRANSFORM); s.step = RUSH; }
      break;
    case RUSH:
      s.scale += 2;
      move(s);
      s.vx += FX(15.0 / 64) * dir(s);
      s.vy += s.angle;
      if (!(s.n & 1)) {
        const int x = px(s) + rnd(c, 24) - 12, y = py(s) + rnd(c, 24) - 12;
        puff(all, c, s, x, y, 0, -FX(0.5));
      }
      if (off_screen(s, c, 48, 48, 48)) { s.alive = false; return; }
      break;
    case GONE:
      if (--s.t == 0) { s.alive = false; return; }
      break;
  }
  Look k;
  k.blend = blend_mode::ADD;
  k.layer = s.step < WAIT ? -1 : 1;
  if (s.step != GONE) {
    s.turn = (s.turn + s.speed) & 0xFFF;
    ++s.n;
    const int half = s.scale * 3 / 32;
    box(s, half, half);
    if (s.hit) { no_box(s); s.t = 8; s.step = GONE; }
    if (s.n % 10 == 0 && s.index == 0) c.sound(sfx::WEAPON_SWISH_B);
  }
  k.palette = 0x116 + (kMacePalettes.loaded() ? kMacePalettes[size_t((s.n >> 1) % 14)] : 0);
  k.white = s.step == GONE;
  k.rotate = s.turn;
  k.scale_x = k.scale_y = s.scale;
  picture(all, s, c, 0x42, k);
}

// The Star Flail's: swells ahead of the swing and hangs there, bobbing.
void step_flail_star(HandShot& s, HandShots& all, HandContext& c) {
  enum { START, OUT, HANG, SHRINK };
  if (s.step == START) {
    const size_t at = size_t(std::clamp(s.param, 0, 6)) * 2;
    follow(s, c);
    s.x += fx_from_int(kFlailAt.loaded() ? kFlailAt[at] : 40) * dir(s);
    s.y += fx_from_int(kFlailAt.loaded() ? kFlailAt[at + 1] : -14);
    const bool low = s.param == 3 || s.param == 6;
    s.vx = (low ? FX(3.75) : FX(4.75)) * dir(s);
    s.vy = low ? FX(2.75) : 0;
    s.scale = 0x10;
    box(s, 9, 9);
    s.stats = {};
    s.stats.attack = 1;
    s.stats.element = 0;
    s.stats.invincible = 4;
    s.stats.stun = 4;
    s.stats.hit_effect = 1;
    c.sound(sfx::UI_ALERT_TINK);
    s.step = OUT;
  } else {
    if (s.hit) s.step = SHRINK;
    const fx slow = FX(7.0 / 32);
    auto slower = [&](fx v) { return v > 0 ? std::max(0, v - slow) : std::min(0, v + slow); };
    if (s.step == OUT) {
      s.vx = slower(s.vx);
      s.vy = slower(s.vy);
      move(s);
      s.scale = std::min(0x100, s.scale + 0x10);
      if (s.vx == 0 && s.scale == 0x100) { s.step = HANG; s.t = 0x200; }
    } else {
      if (s.step == SHRINK) {
        s.scale -= 0xC;
        if (s.scale < 0x10) { s.alive = false; return; }
      }
      s.y += isin(s.angle) * 2;
      s.angle = (s.angle + 0x20) & 0xFFF;
      if (!(s.t & 7)) puff(all, c, s, px(s) + rnd(c, 16) - 8, py(s) + rnd(c, 16) - 8);
      if (--s.t == 0) s.step = SHRINK;
    }
  }
  if (off_screen(s, c, 64)) { s.alive = false; return; }
  play(s, kFlailBall);
  Look k;
  k.palette = 0x110;
  k.scale_x = k.scale_y = s.scale;
  picture(all, s, c, std::max(1, s.frame), k);
}

// --- the Jewel Sword ---

// Coloured smoke along the blade; after the move, some of it turns to coins.
void step_gold_puffs(HandShot& s, HandShots& all, HandContext& c) {
  constexpr int kCount = 8, kLives = 12;
  if (s.step == 0) {
    const Blade b = blade_line(c, kJewelAt, s.index, 6);
    // Which of them become coins: one time in 32 all, else every third,
    // fifth or ninth.
    int every = 0;
    if (s.param) {
      const int luck = rnd(c, 32);
      every = luck == 0 ? 1 : !(luck & 3) ? 3 : (luck & 3) == 3 ? 9 : 5;
    }
    for (int i = 0; i < kCount; ++i) {
      HandShot::Grain g;
      g.vx = b.x + b.dx * i / kCount + rnd(c, 4);
      g.vy = b.y + b.dy * i / kCount + rnd(c, 10);
      g.a = -i;
      g.b = all.thrown++ % 6;
      g.c = (every && i % every == 0 ? 2 : 0) | rnd(c, 2);
      s.grains.push_back(g);
    }
    s.step = 1;
  }
  bool any = false;
  for (HandShot::Grain& g : s.grains) {
    if (g.a > kLives) continue;
    any = true;
    if (g.a++ < 0) continue;
    if (g.a > kLives) {
      if (g.c & 2) {
        HandShot& coin = child(all, c, s, ShotKind::GoldCoin);
        coin.stats = {};
        coin.x = fx_from_int(g.vx);
        coin.y = fx_from_int(g.vy);
        coin.left = c.player->facing_left;
      }
      continue;
    }
    draw_smoke(all, g.vx, g.vy, (g.a - 1) / 2, kGoldPalettes.loaded() ? kGoldPalettes[size_t(g.b)] : 0x1B0,
               g.c & 1 ? blend_mode::HALF : blend_mode::ADD);
    --g.vy;
  }
  if (!any) s.alive = false;
}

void step_gold_coin(HandShot& s, HandShots& all, HandContext& c) {
  if (s.step == 0) {
    if (solid(c, px(s), py(s))) { s.alive = false; return; }
    s.vx = (rnd_fx(c, FX(0.5)) + FX(0.25)) * dir(s);
    s.vy = -(rnd_fx(c, FX(0.5)) + FX(1));
    s.step = 1;
  } else if (s.step == 1) {
    move(s);
    s.vy += FX(9.0 / 64);
    const fx across = s.vx;
    const int hit = toss(s, c, 4, 1, 7);
    if (hit & HIT_WALL) s.vx = -across;
    else if (hit & HIT_CEILING) s.vx = across;
    if (hit & HIT_FLOOR) { c.sound(sfx::GOLD_PICKUP); s.step = 2; s.t = 0x50; }
    if (py(s) - c.cam_y > 0x140) { s.alive = false; return; }
  } else if (--s.t == 0) {
    s.alive = false;
    return;
  }
  if (std::abs(fx_floor(c.player->x) - px(s)) < 11 && std::abs(fx_floor(c.player->y) - py(s)) < 27) {
    ++c.gold;
    c.sound(sfx::GOLD_PICKUP);
    s.alive = false;
    return;
  }
  play(s, kGoldCoin);
  if (s.step == 2 && s.t < 0x10 && (s.t & 1)) return;
  shared(all, s, "dra3", std::max(1, s.frame), 0, 0);
}

// --- lightning ---

// A strand from one place to another that never keeps still, fading towards
// its end.
void draw_strand(HandShots& all, HandShot& s, int x0, int y0, int dx, int dy) {
  constexpr int kPieces = 10;
  const size_t row = size_t(s.param & 3) * 4;
  FxColour k{128, 128, 128};
  if (kBladeColours.loaded()) k = {kBladeColours[row], kBladeColours[row + 2], kBladeColours[row + 1]};
  auto at = [&](int i) { return FxColour{k.r * (kPieces - i) / kPieces, k.g * (kPieces - i) / kPieces, k.b * (kPieces - i) / kPieces}; };
  int x = x0, y = y0;
  for (int i = 0; i < kPieces; ++i) {
    int& turn = s.grains[size_t(i)].a;
    const int nx = x0 + dx * (i + 1) / kPieces + ((icos(turn) * 3) >> 12);
    const int ny = y0 + dy * (i + 1) / kPieces - ((isin(turn) * 3) >> 12);
    turn += 768;
    all.fx.line(x, y, nx, ny, at(i), at(i + 1), blend_mode::ADD);
    x = nx;
    y = ny;
  }
}

void step_lightning(HandShot& s, HandShots& all, HandContext& c) {
  const bool sky = s.kind == ShotKind::SkyLightning;
  if (!swinging(s, c)) { s.alive = false; return; }
  if (s.step == 0) {
    for (int i = 0; i < 10; ++i) {
      HandShot::Grain g;
      g.a = rnd(c, 0x1000);
      s.grains.push_back(g);
    }
    s.t = sky ? 40 : 6;
    s.step = 1;
  }
  if (--s.t == 0) { s.alive = false; return; }
  if (sky) {
    follow_raised(s, c);
    if (s.param == 0) box(s, 4, 20, 0, -20);
    draw_strand(all, s, px(s), py(s), 0, -48);
    return;
  }
  const Blade b = blade_line(c, kBladeAt, swing_variant(s, c), s.index ? 12 : 6);
  s.left = c.player->facing_left;
  s.x = fx_from_int(b.x);
  s.y = fx_from_int(b.y);
  if (s.index && s.param == 0) box(s, 32, 6, 32, 0);
  draw_strand(all, s, b.x, b.y, b.dx, b.dy);
}

// --- glowing discs over his raised blade ---

struct Disc { FxColour colour; int grow, most, life, fade_from, fade_by; bool strikes; int sound; };
constexpr Disc kDiscs[] = {
    {{0, 0, 128}, 4, 24, 40, 16, 8, false, sfx::THUNDER_B},  // Thunderbrand
    {{128, 64, 0}, 6, 40, 25, 8, 16, false, 0},              // Firebrand
    {{128, 64, 0}, 6, 40, 40, 8, 16, false, 0},              // Marsil
    {{128, 128, 128}, 6, 40, 40, 16, 16, true, 0},           // Icebrand
};
enum { THUNDER_DISC, FIRE_DISC, LONG_FIRE_DISC, ICE_DISC };

void step_disc(HandShot& s, HandShots& all, HandContext& c) {
  const Disc& d = kDiscs[s.param & 3];
  if (!swinging(s, c)) { s.alive = false; return; }
  if (s.step == 0) {
    if (s.index > 0) { --s.index; return; }
    s.radius = 4;
    s.t = d.life;
    if (d.sound) c.sound(d.sound);
    s.step = 1;
  }
  if (s.radius < d.most) s.radius += d.grow;
  if (--s.t == 0) { s.alive = false; return; }
  follow_raised(s, c);
  if (d.strikes) box(s, s.radius - 4, s.radius - 4);
  const int lit = s.t < d.fade_from ? s.t * d.fade_by : 128;
  const FxColour middle{d.colour.r * lit / 128, d.colour.g * lit / 128, d.colour.b * lit / 128};
  constexpr int kSlices = 16;
  const int cx = px(s), cy = py(s);
  auto rim_x = [&](int i) { return cx + ((icos(i * 0x1000 / kSlices) * s.radius) >> 12); };
  auto rim_y = [&](int i) { return cy - ((isin(i * 0x1000 / kSlices) * s.radius) >> 12); };
  for (int i = 0; i < kSlices; ++i)
    all.fx.shade({rim_x(i), rim_x(i + 1), cx, cx}, {rim_y(i), rim_y(i + 1), cy, cy}, {grey(0), grey(0), middle, middle}, blend_mode::ADD);
}

// --- fire ---

// Eight that circle in to the blade (Firebrand), or fly out unseen leaving
// bursts behind them (Marsil: param 1).
void step_fire_orb(HandShot& s, HandShots& all, HandContext& c) {
  const bool outwards = s.param;
  if (s.radius < 0x40 && !swinging(s, c)) { s.alive = false; return; }
  if (s.step == 0) {
    s.angle = s.index * 0x200;
    s.radius = outwards ? 12 : 0x40;
    s.n = outwards ? rnd(c, 5) : 0;
    if (!outwards) box(s, 6, 6);
    s.step = 1;
  }
  if (outwards) {
    s.radius += 4;
    if (s.radius < 0x40) s.angle -= 0x20;
    if (s.radius >= 0x70) { s.alive = false; return; }
  } else {
    if (s.radius >= 8) s.radius -= 3;
    if (++s.t >= 24) { s.alive = false; return; }
    s.angle -= 0x20;
  }
  s.a = fx_floor(c.player->x) + (c.player->facing_left ? -RAISED_X : RAISED_X);
  s.b = fx_floor(c.player->y) + RAISED_Y;
  const int was_x = px(s), was_y = py(s);
  s.x = fx_from_int(s.a + ((icos(s.angle) * s.radius) >> 12));
  s.y = fx_from_int(s.b - ((isin(s.angle) * s.radius) >> 12));
  if (outwards) {
    if (++s.n % 7 == 0) child(all, c, s, ShotKind::BladeFlames).param = 1;
    return;
  }
  s.turn = s.t > 1 ? iatan2(was_y - py(s), px(s) - was_x) & 0xFFF : s.angle - 0x400;
  s.left = true;
  play(s, kRing);
  shared(all, s, "dra9", std::max(1, s.frame), 0, 0);
}

// A flame off the blade (param 0) or a burst (1).
void step_flame(HandShot& s, HandShots& all, HandContext& c) {
  const bool burst = s.param;
  if (s.step == 0) {
    if (!burst) {
      if (s.t > 0) { --s.t; return; }
      if (!swinging(s, c)) { s.alive = false; return; }
      const Blade b = blade_line(c, kBladeAt, swing_variant(s, c), s.a);
      s.left = c.player->facing_left;
      s.x = fx_from_int(b.x + b.dx * s.index / 8 + rnd(c, 4));
      s.y = fx_from_int(b.y + b.dy * s.index / 8 + rnd(c, 16));
      s.n = 0x117 + rnd(c, 8);
      s.scale = 0x80 | rnd(c, 0x40);
      s.b = rnd(c, 3) ? blend_mode::QUARTER : blend_mode::ADD;
      s.radius = rnd(c, 2) ? 1 : -1;
      s.vy = -FX(0.5);
      box(s, 6, 6);
    } else {
      s.n = 0x117;
      s.b = blend_mode::ADD;
      s.radius = 1;
      s.vy = -FX(0.375);
      box(s, 12, 12);
      c.sound(sfx::FM_EXPLODE_B);
    }
    s.step = 1;
  } else {
    s.y += s.vy;
  }
  play(s, burst ? kBurst : kFlame);
  if (s.posed_out) { s.alive = false; return; }
  Look k;
  k.palette = s.n;
  k.blend = s.b;
  k.layer = s.radius;
  k.scale_x = k.scale_y = s.scale;
  k.w = k.h = 24;
  picture(all, s, c, std::max(1, s.frame), k, "_b");
}

void flames_on_blade(HandShots& all, HandContext& c, int item, int hand, bool full) {
  for (int i = 0; i < 8; ++i) {
    HandShot& f = bit(all, c, ShotKind::BladeFlames, item, hand);
    f.index = i;
    f.t = i;
    f.a = full ? 9 : 8;  // twelfths of the blade
  }
  c.sound(sfx::FM_EXPLODE_B);
}

// --- frost ---

// Smoke drawn in from all around to the raised blade.
void step_frost_pull(HandShot& s, HandShots& all, HandContext& c) {
  constexpr int kPuffs = 80, kLives = 12, kWay = 15;
  if (!swinging(s, c) || ++s.t >= 40) { s.alive = false; return; }
  if (s.grains.empty())
    for (int i = 0; i < kPuffs; ++i) {
      HandShot::Grain g;
      g.a = -1 - rnd(c, 24);
      s.grains.push_back(g);
    }
  follow_raised(s, c);
  for (HandShot::Grain& g : s.grains) {
    if (++g.a < 0 || g.a >= kLives) continue;
    if (g.a == 0) {
      const int way = rnd(c, 0x1000), far = 32 + rnd(c, 32);
      g.b = (icos(way) * far) >> 12;
      g.c = -((isin(way) * far) >> 12);
    }
    draw_smoke(all, px(s) + g.b * (kWay - g.a) / kWay, py(s) + g.c * (kWay - g.a) / kWay, g.a / 2, 0x1B0, blend_mode::ADD);
  }
}

// Shards of light along the blade, each there for one frame.
void step_ice_lines(HandShot& s, HandShots& all, HandContext& c) {
  const Blade b = blade_line(c, kBladeAt, swing_variant(s, c), 9);
  if (!swinging(s, c) || ++s.t >= 8) { s.alive = false; return; }
  s.left = c.player->facing_left;
  s.x = fx_from_int(b.x);
  s.y = fx_from_int(b.y);
  box(s, 24, 8, 24, 0);
  if (s.grains.empty())
    for (int i = 0; i < 32; ++i) {
      HandShot::Grain g;
      g.a = 1 + rnd(c, 5);
      g.b = rnd(c, 24) - 12;
      g.c = rnd(c, 24) - 12;
      s.grains.push_back(g);
    }
  for (const HandShot::Grain& g : s.grains) {
    if (g.a != s.t) continue;
    const FxColour cold{128 + rnd(c, 32), 96 + rnd(c, 32), 224 + rnd(c, 32)};
    all.fx.line(b.x + g.b, b.y + g.c, b.x + g.b + b.dx, b.y + g.c + b.dy, cold, grey(32), blend_mode::ADD);
  }
}

// Cold smoke left hanging where the blade passed.
void step_blade_smoke(HandShot& s, HandShots& all, HandContext& c) {
  if (s.grains.empty()) {
    const Blade b = blade_line(c, kBladeAt, swing_variant(s, c), s.param ? 9 : 6);
    for (int i = 0; i < 8; ++i) {
      HandShot::Grain g;
      g.a = -2 * i;
      g.b = b.x + b.dx * i / 8 + rnd(c, 4);
      g.c = b.y + b.dy * i / 8 + rnd(c, 10);
      s.grains.push_back(g);
    }
  }
  if (!swinging(s, c) || ++s.t >= 24) { s.alive = false; return; }
  for (HandShot::Grain& g : s.grains) {
    if (++g.a <= 0 || g.a > 12) continue;
    draw_smoke(all, g.b, g.c, (g.a - 1) / 2, 0x1B0, s.param ? blend_mode::ADD : blend_mode::HALF, s.param ? 1 : -1);
    --g.c;
  }
}

// --- the two-handed swords' wave ---

void step_wave(HandShot& s, HandShots& all, HandContext& c) {
  constexpr int kLives = 8;
  if (s.step == 0) {
    follow(s, c);
    s.x += fx_from_int(s.param ? 30 : 20) * dir(s);
    s.y -= FX(18);
    s.vx = (FX(6) + rnd_fx(c, FX(1))) * dir(s);
    const size_t at = size_t(s.param & 3) * 4;
    for (size_t i = 0; i < 3; ++i) {
      HandShot::Grain g;
      g.a = (kWaveColours.loaded() ? kWaveColours[at + i] : 96) + rnd(c, 16);
      s.grains.push_back(g);
    }
    if (s.index == 0) box(s, 30, 16, 8, 0);
    if (!(s.index & 3)) c.sound(sfx::WEAPON_SWISH_C);
    s.step = 1;
  }
  s.x += s.vx;
  s.vx = s.left ? std::min(0, s.vx + FX(0.15625)) : std::max(0, s.vx - FX(0.15625));
  if (s.index == 0) {
    HandShot& next = child(all, c, s, ShotKind::Wave);
    next.param = s.param;
    next.index = s.n + 1;
  }
  if (++s.n > kLives) { s.alive = false; return; }
  const size_t row = size_t(s.index % 8) * 3;
  Slash k;
  if (kWaveShape.loaded()) {
    k.flip_v = kWaveShape[row];
    k.half = kWaveShape[row + 1];
    k.turn = kWaveShape[row + 2];
  }
  k.squashed = true;
  FxPrim& p = slash(all, s, c, k, kWhite, s.param == 3 ? blend_mode::HALF : blend_mode::ADD);
  const FxColour edge{s.grains[0].a, s.grains[1].a, s.grains[2].a};
  p.c[0] = p.c[2] = grey(0);
  p.c[1] = p.c[3] = edge;
}

// --- the Holy Sword's Terminus Est ---

void step_terminus(HandShot& s, HandShots& all, HandContext& c) {
  constexpr int kRays = 64;
  if (!swinging(s, c)) { s.alive = false; return; }
  follow_raised(s, c, -28);
  if (s.grains.empty()) {
    for (int i = 0; i < kRays; ++i) {
      HandShot::Grain g;
      g.a = rnd(c, 0x1000);
      g.b = 512 + rnd(c, 256);  // its length, in 16ths of a px
      g.c = g.b / 2;            // and what it gains a frame
      s.grains.push_back(g);
    }
    box(s, 32, 32);
  }
  play(s, kTerminus);
  if (s.posed_out) { s.alive = false; return; }
  if (s.age == 2) box(s, 12, 12, 1, 0);
  auto faded = [&](int from, int by) {
    int v = from;
    for (int i = 0; i <= s.age && v >= 17; ++i) v -= by;
    return v;
  };
  const FxColour far{faded(127, 12), faded(127, 12), faded(255, 24)};
  for (HandShot::Grain& g : s.grains) {
    all.fx.line(px(s), py(s), px(s) + ((icos(g.a) * g.b) >> 16), py(s) - ((isin(g.a) * g.b) >> 16), grey(0), far, blend_mode::ADD);
    g.b += g.c;
  }
  Look k;
  k.palette = 0x117;
  k.blend = blend_mode::ADD;
  k.layer = 2;
  k.w = k.h = 32;
  picture(all, s, c, std::max(1, s.frame), k, "_b");
}

// --- the Muramasa and Gurthang drip with blood ---

void step_drip(HandShot& s, HandShots& all, HandContext& c) {
  constexpr int kLines = 12;
  if (!swinging(s, c)) { s.alive = false; return; }
  if (s.grains.empty())
    for (int i = 0; i < kLines; ++i) {
      HandShot::Grain g;
      const bool long_one = i >= 7 && (i & 1), last = i == kLines - 1;
      g.a = last ? 24 : rnd(c, long_one ? 16 : 8);  // how far it runs
      g.b = last ? 2 : i / 6;                       // how far it has
      g.c = last ? 3 : long_one ? 2 : 1;            // and how fast
      g.vx = rnd(c, 32);
      s.grains.push_back(g);
    }
  const WeaponData::Equip* e = c.weapons->equip(s.item);
  const WeaponData::Weapon* w = e ? c.weapons->weapon(e->weapon) : nullptr;
  const int variant = swing_variant(s, c), pose = c.player->anim.pose;
  if (!w || variant < 0 || variant > 6 || pose >= int(w->frames[size_t(variant)].size())) return;
  int place = -1;
  switch (w->frames[size_t(variant)][size_t(pose)]) {  // the pictures with the blade held out
    case 0x0D: place = 0; break;
    case 0x22: place = 1; break;
    case 0x2C: place = 2; break;
    case 0x3E: place = 3; break;
    default: return;
  }
  follow(s, c);
  const int x0 = kDripX.loaded() ? kDripX[size_t(place)] : -12, y0 = kDripY.loaded() ? kDripY[size_t(place)] : -8;
  for (int i = 0; i < kLines; ++i) {
    HandShot::Grain& g = s.grains[size_t(i)];
    const int x = px(s) + (x0 - i) * dir(s), y = py(s) + y0 + i / 6;
    g.vy -= dir(s);  // it trails behind as he turns the blade
    const FxColour red{255, g.vx, g.vx};
    all.fx.line(x, y, x + g.vy, y + g.b, red, red, 0, -1);
    if (g.a > g.b) g.b += g.c;
  }
}

}  // namespace

bool step_move(HandShot& s, HandShots& all, HandContext& c) {
  switch (s.kind) {
    case ShotKind::Katana: step_katana(s, all, c); return true;
    case ShotKind::KatanaDash: step_dash(s, all, c); return true;
    case ShotKind::WarpSlash: step_warp_slash(s, all, c); return true;
    case ShotKind::FistFire: step_fist_fire(s, all, c); return true;
    case ShotKind::Flurry: step_flurry(s, all, c); return true;
    case ShotKind::Thrusts: case ShotKind::Zigzag: step_thrusts(s, all, c); return true;
    case ShotKind::MoonStar: step_moon_star(s, all, c); return true;
    case ShotKind::FlailStar: step_flail_star(s, all, c); return true;
    case ShotKind::GoldPuffs: step_gold_puffs(s, all, c); return true;
    case ShotKind::GoldCoin: step_gold_coin(s, all, c); return true;
    case ShotKind::BladeLightning: case ShotKind::SkyLightning: step_lightning(s, all, c); return true;
    case ShotKind::Wheel: step_disc(s, all, c); return true;
    case ShotKind::FireOrb: step_fire_orb(s, all, c); return true;
    case ShotKind::BladeFlames: step_flame(s, all, c); return true;
    case ShotKind::FrostPull: step_frost_pull(s, all, c); return true;
    case ShotKind::IceLines: step_ice_lines(s, all, c); return true;
    case ShotKind::BladeSmoke: step_blade_smoke(s, all, c); return true;
    case ShotKind::Wave: step_wave(s, all, c); return true;
    case ShotKind::Terminus: step_terminus(s, all, c); return true;
    case ShotKind::Drip: step_drip(s, all, c); return true;
    default: return step_dawn(s, all, c);
  }
}

// The moves that are more than a swing: made as he starts them.
bool start_move(int item, int hand, HandShots& all, HandContext& c) {
  const WeaponData::Equip* e = c.weapons ? c.weapons->equip(item) : nullptr;
  if (!e || e->weapon < 0) return false;
  switch (e->weapon / WeaponData::PER_FILE) {
    case 1:  // the two flurries
      if (e->effect != 54) return false;
      bit(all, c, ShotKind::Flurry, item, hand);
      return true;
    case 6:  // the Moon Rod
      if (e->effect != 72) return false;
      for (int i = 0; i < 5; ++i) {
        HandShot& s = piece(all, c, ShotKind::MoonStar, item, hand);
        s.index = i;
        s.t = i * 3;
      }
      return true;
    case 30:  // the Sword of Dawn
      if (e->effect != 56) return false;
      piece(all, c, ShotKind::DawnSword, item, hand);
      return true;
    case 43: case 53: {  // the dashes; and the Yasutsuna, all slashes and no blade
      if (e->effect == 68) { piece(all, c, ShotKind::Katana, item, hand).speed = 1; return true; }
      if (e->effect != 54 && e->effect != 60) return false;
      HandShot& s = bit(all, c, ShotKind::KatanaDash, item, hand, e->param);
      s.b = e->effect == 54;
      c.player->shadow = {true, s.left, false, s.x, s.y};
      return true;
    }
    default: return false;
  }
}

// What each weapon's swing throws off, and when.
void swing_effects(const SwingFrame& w, HandShots& all, HandContext& c) {
  auto make = [&](ShotKind kind, int param = 0) -> HandShot& { return bit(all, c, kind, w.item, w.hand, param); };
  const WeaponData::Weapon* record = c.weapons->weapon(w.file * WeaponData::PER_FILE + w.record);
  const bool strikes = record && w.pose == record->sound_pose && w.first_of_pose;  // as its own sound is heard
  const bool drawn_back = w.first_of_pose && w.pose == 1;
  switch (w.file) {
    case 1:
      if (w.record != 4 && c.weapons->equip(w.item)->effect == 54) break;  // the flurries
      light_strips(w, all, c);
      if (w.record != 4) break;
      if (w.started) c.sound(sfx::VO_ALU_ATTACK_A);
      if (w.pose == 2 && w.first_of_pose) make(ShotKind::FistFire);
      break;
    case 4: case 5:
      if (strikes) c.sound(sfx::ANIME_SWORD_B);
      break;
    case 7:
      if (w.record == 1 && w.pose == 4 && w.first_of_pose) make(ShotKind::FlailStar, w.variant);
      break;
    case 37:
      if (w.param >= 1 && w.param <= 2 && drawn_back) make(ShotKind::GoldPuffs, w.param == 2).index = w.variant;
      break;
    case 38: case 39:
      if (w.param && w.pose == 4 && w.first_of_pose) make(w.file == 38 ? ShotKind::Thrusts : ShotKind::Zigzag);
      break;
    case 48:
      if (w.param == 1 && w.started) {
        for (int i = 0; i < 4; ++i) make(ShotKind::SkyLightning, i);
        make(ShotKind::Wheel, THUNDER_DISC);
      }
      if (drawn_back && w.param <= 1)
        for (int i = 0; i < 4; ++i) make(ShotKind::BladeLightning, i).index = w.param;
      break;
    case 49:
      if (w.param == 1 && w.started) {
        for (int i = 0; i < 8; ++i) make(ShotKind::FireOrb).index = i;
        make(ShotKind::Wheel, FIRE_DISC).index = 16;  // once the fires are in
      }
      if (w.param == 3 && w.started) {
        for (int i = 0; i < 8; ++i) make(ShotKind::FireOrb, 1).index = i;
        make(ShotKind::Wheel, LONG_FIRE_DISC);
      }
      if (drawn_back && w.param >= 1) flames_on_blade(all, c, w.item, w.hand, w.param != 2);
      break;
    case 50:
      if (w.param == 1 && w.started) {
        c.sound(sfx::MAGIC_WEAPON_APPEAR_A);
        make(ShotKind::FrostPull);
        make(ShotKind::Wheel, ICE_DISC);
      }
      if (drawn_back && w.param <= 1) {
        if (w.param == 1) {
          make(ShotKind::IceLines);
          c.sound(sfx::FM_EXPLODE_B);
          c.sound(sfx::MAGIC_SWITCH);
        }
        make(ShotKind::BladeSmoke, w.param);
      }
      break;
    case 51:
      if (w.record >= 4 && w.record <= 7 && drawn_back) make(ShotKind::Wave, w.record - 4);
      break;
    case 53:
      if (w.started) start_slashes(all, c, w.item, w.hand, w.param < 2 ? 0 : w.param < 4 ? 10 : 20, 53);
      break;
    case 54: case MURAMASA_FILE:
      if (!w.started) break;
      make(ShotKind::Drip);
      if (w.file == MURAMASA_FILE && c.item_stats(w.item, w.hand).attack >= 30) start_slashes(all, c, w.item, w.hand, 0, MURAMASA_FILE);
      if (w.file == 54 && (w.param || c.metamorphosis)) {
        // Gurthang's move holds on to Dark Metamorphosis, or calls a little.
        if (w.param == 1 && !c.metamorphosis) make(ShotKind::Aura);
        c.stretch_metamorphosis = std::max(c.stretch_metamorphosis, 0x38);
      }
      break;
    case 55:
      if (w.param == 1 && w.started) {
        c.sound(sfx::MAGIC_SWITCH);
        make(ShotKind::Terminus);
      }
      break;
    default: break;
  }
}

}  // namespace rq::shots
