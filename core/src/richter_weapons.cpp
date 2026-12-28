// What Richter fights with (richter.h): his whip, sub-weapons and item
// crashes, the dust and fire around him, and the orb that rules him. Our
// own implementation of the rules of the original's src/boss/bo6/us_3E79C.c
// and of the weapons of src/ric he shares; the numbers it stores as data
// are ric.* game tables read from the disc. Drawn by render_richter.cpp.
#include <algorithm>
#include <cstdlib>
#include <map>
#include <string>

#include "requiem/anim_pairs.h"
#include "requiem/enemy.h"
#include "requiem/game_tables.h"
#include "requiem/richter.h"
#include "requiem/sfx_ids.h"
#include "requiem/sprites.h"
#include "requiem/trig.h"

namespace rq::ric {
namespace {

// His whip hand, by pose while it swings, then by where he aims it while he
// holds it out (x, y from him facing left; facing right x has its own list).
const GameTable<int16_t> kSwing("ric.hand_swing", 14);
const GameTable<int16_t> kSwingLow("ric.hand_swing_low", 14);
const GameTable<int16_t> kHold("ric.hand_hold", 18);
const GameTable<int16_t> kHoldRight("ric.hand_hold_right", 9);
const GameTable<int16_t> kHoldLow("ric.hand_low", 18);
const GameTable<int16_t> kHoldLowRight("ric.hand_low_right", 9);
const GameTable<int16_t> kHoldAir("ric.hand_air", 18);
const GameTable<int16_t> kHoldAirRight("ric.hand_air_right", 9);
// The speed a swing gives the links, by pose (x, y).
const GameTable<int32_t> kThrow("ric.link_throw", 14);
// The speed a new aim gives them (vertical, horizontal), and which aim each
// direction pressed leads to from each aim.
const GameTable<int32_t> kSteer("ric.link_steer", 18);
const GameTable<int32_t> kAim("ric.aim", 81);
const GameTable<uint16_t> kGlow("ric.whip_glow", 3);
const GameTable<int16_t> kLit("ric.whip_lit", 16);
const GameTable<uint16_t> kPhase("ric.link_phase", 16);
// The arm that holds the whip out, by aim: crouching, standing, in the air,
// each facing right then left.
const GameTable<uint16_t> kArm("ric.arm", 60);
// Dust: how far to the side each copy starts, how fast it rises, its size.
const GameTable<int16_t> kPuffX("ric.puff_x", 6);
const GameTable<int32_t> kPuffRise("ric.puff_rise", 6);
const GameTable<int16_t> kPuffSize("ric.puff_scale", 6);
const GameTable<uint16_t> kBurn("ric.burn", 30);
const GameTable<uint16_t> kBurnOut("ric.burn_out", 26);
const GameTable<uint16_t> kOrb("ric.orb", 18);
const GameTable<uint8_t> kShards("ric.orb_shards", 32);

constexpr int SETS = 0x8000;
constexpr int MIDDLE = 0x80;
constexpr int GROUND_Y = FLOOR + 25;  // where his feet are

int px(const Enemy& e) { return fx_floor(e.x); }
int py(const Enemy& e) { return fx_floor(e.y); }
int copy_of(const Enemy& e) { return e.params >> 8; }
fx along(int angle, int speed256) { return fx(int64_t(icos(angle)) * speed256 / 16); }
fx down(int angle, int speed256) { return fx(int64_t(isin(angle)) * speed256 / 16); }

const char* def_for(Arm a, bool burning) {
  switch (a) {
    case A_LINK: return burning ? "richter_flame_whip" : "richter_whip";
    case A_DASH: return "richter_blade_dash";
    case A_SLIDE: return "richter_slide";
    case A_KICK: return "richter_slide_kick";
    case A_CROSS: return "richter_cross";
    case A_FLASK: return "richter_holy_water";
    case A_FLAME: return "richter_holy_flame";
    case A_AXE: return "richter_axe";
    case A_STORM: return "richter_hydro_storm";
    case A_CRASH_AXE: return "richter_crash_axe";
    case A_PILLAR: return "richter_cross_crash";
    case A_GREAT_CROSS: return "richter_great_cross";
    case A_BOOK: case A_BEAM: return "richter_bible_beam";
    case A_AGUNEA: return "richter_agunea";
  }
  return "";
}

Enemy* arm(const Enemy& from, const RichterFight& f, EnemyContext& c, Arm a, int copy = 0) {
  if (!c.spawned || !c.defs) return nullptr;
  const auto def = c.defs->find(def_for(a, f.flame));
  if (def == c.defs->end()) return nullptr;
  Enemy e = make_enemy(def->second, 0, 0);
  e.x = from.x;
  e.y = from.y;
  e.flip = from.flip;
  e.params = a | copy << 8;
  e.flags = eflag::KEEP_ALIVE | eflag::NOT_AN_ENEMY;
  e.hp = e.max_hp = 0;
  e.hitbox_state = 0;
  e.z = from.z + 2;
  c.spawned->push_back(e);
  return &c.spawned->back();
}
Enemy* effect(const Enemy& from, EnemyContext& c, Fx kind, int copy = 0) {
  if (!c.spawned) return nullptr;
  Enemy e;
  e.kind = EnemyKind::RicFx;
  e.x = from.x;
  e.y = from.y;
  e.flip = from.flip;
  e.params = kind | copy << 8;
  e.flags = eflag::KEEP_ALIVE | eflag::NOT_AN_ENEMY;
  e.hitbox_state = 0;
  e.half_w = e.half_h = 0;
  e.z = from.z + 2;
  c.spawned->push_back(e);
  return &c.spawned->back();
}
void box(Enemy& e, int w, int h, int ahead = 0, int below = 0) {
  e.half_w = w;
  e.half_h = h;
  e.off_back = ahead;
  e.off_y = below;
  e.hitbox_state = w > 0 && h > 0 ? 1 : 0;
}
void next(Enemy& e) {
  ++e.step;
  e.timer = 0;
}
bool shielded(const Enemy& e, const EnemyContext& c) {
  const Rect a = e.body(), b = c.guard;
  return !a.empty() && !b.empty() && a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}
bool struck(const Enemy& e) { return e.hit_flags & 0x80; }
// A weapon turned aside: half its way back, tumbling off.
void glance(Enemy& e) {
  e.vx = -e.vx / 2;
  e.vy = -FX(3);
  box(e, 0, 0);
  e.step = 9;
  e.timer = 50;
}
bool tumbling(Enemy& e) {
  if (e.step != 9) return false;
  e.vy += FX(0.15625);
  e.rotate += e.flip ? -0x180 : 0x180;
  if (--e.timer <= 0) e.gone = true;
  return true;
}
void fly(Enemy& e) {
  e.x += e.vx;
  e.y += e.vy;
}
bool off_screen(const Enemy& e, int margin) {
  return px(e) < -margin || px(e) > 256 + margin || py(e) < -margin || py(e) > 256 + margin;
}

// ---- the whip ----
void whip_link(Enemy& e, RichterFight& f, EnemyContext& c) {
  if (f.arms != Arms::Whip && f.arms != Arms::Hold) { e.gone = true; return; }
  const int i = copy_of(e);
  const bool own = i < LINKS;
  const Link& a = f.links[size_t(own ? i : i - LINKS)];
  const Link& b = f.links[size_t(own ? i : i - LINKS + 1)];
  e.x = a.x / 2 + b.x / 2;
  e.y = a.y / 2 + b.y / 2;
  const bool tip = i == LINKS - 1;
  e.anim_set = SETS | 3;
  e.frame = tip ? 0x1F : 0x1E;
  e.z = i == 0 ? 0x9A : 0x9E;
  box(e, tip ? 4 : 3, tip ? 4 : 3);
  const Enemy* me = boss_of(c);
  const int pose_left = me ? me->pose_timer : 0;
  if (e.timer2) --e.timer2;
  if (f.flame) {
    e.palette = 0x8160;
    e.blend = tip ? 0 : blend_mode::ADD;
    const int wave = isin(((int(c.timer) >> 2 & 7) + (kPhase.loaded() ? kPhase[size_t(i)] : i)) << 8);
    e.opacity = tip ? -1 : std::min(255, 0x80 + std::abs(wave) / 64);
    if (me && !(i & 1) && !(c.timer & 7) && f.arms == Arms::Hold && (c.rnd() & 3) == 0) flames(e, c, 1);
  } else if (f.arms == Arms::Hold) {
    e.palette = e.timer2 ? 0x8238 : 0x8248;
  } else if (me && me->pose == 6) {
    e.palette = pose_left > 14 || pose_left < 11 ? 0x8238 : 0x823C;
  } else {
    e.palette = kGlow.loaded() ? kGlow[size_t(std::max(0, pose_left) % 3)] : 0x8238;
  }
  if (f.flame && me && me->pose == 6 && f.arms == Arms::Whip && kLit.loaded() && kLit[size_t(i)] == pose_left) flames(e, c, 1);
}

void hand(Enemy& e, RichterFight& f, EnemyContext& c) {
  const Enemy* me = boss_of(c);
  if (!me || f.arms != Arms::Hold) { e.gone = true; return; }
  e.x = me->x;
  e.y = me->y;
  e.flip = me->flip;
  e.z = me->z + 2;
  e.anim_set = SETS | 3;
  e.palette = me->palette;
  const int stance = f.move == Move::Crouch ? 0 : f.move == Move::Stand ? 1 : 2;
  e.frame = kArm.loaded() ? kArm[size_t(stance * 20 + (e.flip ? 10 : 0) + f.aim)] : 0;
}

// ---- his body as a weapon ----
void limb(Enemy& e, RichterFight& f, EnemyContext& c, Arm a) {
  const Enemy* me = boss_of(c);
  const Move needs = a == A_DASH ? Move::Dash : a == A_SLIDE ? Move::Slide : Move::Kick;
  if (!me || f.move != needs) { e.gone = true; return; }
  if (struck(e) && a == A_KICK) f.struck_him = true;
  e.x = me->x;
  e.y = me->y;
  e.flip = me->flip;
  if (a == A_DASH) me->pose < 18 ? box(e, 12, 12) : box(e, 0, 0);
  else if (a == A_SLIDE) me->pose >= 2 && me->pose <= 7 ? box(e, 9, 9, 0x14, 0xC) : box(e, 0, 0);
  else box(e, 9, 9, 0x14, me->frame == 141 ? 12 : 0);
}

// ---- the sub-weapons ----
void cross(Enemy& e, RichterFight& f, EnemyContext& c) {
  enum { DRAWN, OUT, TURNS, BACK, CAUGHT };
  const int dir = e.flip ? -1 : 1;
  e.anim_set = SETS | 4;
  if (tumbling(e)) { fly(e); return; }
  switch (e.step) {
    case DRAWN:
      e.frame = 0;
      if (++e.timer < 8) return;
      if (const Enemy* me = boss_of(c)) { e.x = me->x; e.y = me->y - fx_from_int(8); }
      e.vx = dir * FX(3.5625);
      e.rotate = 0xC00;
      box(e, 8, 8);
      c.sfx(sfx::RIC_CRASH_CROSS);
      next(e);
      break;
    case OUT:
      if (shielded(e, c)) { glance(e); return; }
      if (struck(e)) { e.vx = dir * FX(1.0 / 32); box(e, 0, 0); }
      e.vx -= dir * FX(1.0 / 16);
      if (dir * e.vx < FX(0.75)) next(e);
      e.rotate -= dir * 0x80;
      break;
    case TURNS:
      e.vx -= dir * FX(1.0 / 16);
      if (dir * e.vx < -FX(0.75)) next(e);
      e.rotate -= dir * 0x100;
      break;
    case BACK: {
      if (shielded(e, c)) { glance(e); return; }
      if (-dir * e.vx < FX(2.5)) e.vx -= dir * FX(1.0 / 16);
      else if (!e.half_w) box(e, 8, 8);
      e.rotate -= dir * 0x80;
      const Enemy* me = boss_of(c);
      const bool caught = me && std::abs(px(*me) - px(e)) < me->half_w + 8 && std::abs(py(*me) + me->off_y - py(e)) < me->half_h + 8;
      if (caught || off_screen(e, 32)) { next(e); box(e, 0, 0); e.vx = 0; }
      break;
    }
    default:
      e.frame = 0;
      if (++e.timer > 32) e.gone = true;
      break;
  }
  if (e.step < CAUGHT) {
    // One long pose face on, then a quick turn about itself.
    const int turn = e.cycle++ % 43;
    e.frame = turn < 36 ? 1 : turn - 34;
    e.palette = e.cycle & 2 ? 0x81B0 : 0x81B1;
    if (!(e.cycle & 7)) specks(f, c, 0, e.x, e.y);
  }
  fly(e);
  // Where it has been, for the copies that follow it.
  e.path.insert(e.path.begin(), {px(e), py(e), e.rotate & 0xFFF});
  if (e.path.size() > 3 * 24) e.path.resize(3 * 24);
}

void axe(Enemy& e, RichterFight& f, EnemyContext& c) {
  ++e.cycle;  // it shimmers
  if (tumbling(e)) { fly(e); return; }
  if (e.step == 0) {
    e.opacity = 0;
    if (++e.timer < 8) return;
    e.opacity = -1;
    if (const Enemy* me = boss_of(c)) { e.x = me->x; e.y = me->y - fx_from_int(12); }
    e.vx = e.flip ? -FX(2) : FX(2);
    e.vy = -FX(6);
    box(e, 12, 12);
    next(e);
  }
  e.vy = std::min(FX(8), e.vy + FX(34.0 / 128));
  e.rotate += e.flip ? -0x80 : 0x80;
  if (!(e.cycle & 15)) c.sfx(sfx::BONE_THROW);
  if (shielded(e, c)) { glance(e); return; }
  fly(e);
  if (py(e) > 256 + 32) e.gone = true;
  if (!(e.cycle & 7)) specks(f, c, 0, e.x, e.y);
}

void flask(Enemy& e, RichterFight& f, EnemyContext& c) {
  enum { DRAWN, FLYING, CREEPING };
  const auto over_floor = [&] { return px(e) > 0 && px(e) < 256; };
  if (e.step == DRAWN) {
    e.frame = 0;
    if (++e.timer < 8) return;
    if (const Enemy* me = boss_of(c)) { e.x = me->x; e.y = me->y - fx_from_int(16); }
    const int angle = (c.rnd() & 0x7F) + (e.flip ? 0x9C0 : 0xDC0);  // below ahead of him
    e.vx = along(angle, 0x600);
    e.vy = -down(angle, 0x600);
    e.anim_set = SETS | 3;
    e.frame = 0x23;
    e.palette = 0x822F;
    box(e, 4, 4);
    next(e);
    return;
  }
  if (e.step == FLYING) {
    fly(e);
    const bool hit = struck(e) || shielded(e, c);
    const bool landed = over_floor() && py(e) >= GROUND_Y;
    if (py(e) > 280) e.gone = true;
    if (!hit && !landed) return;
    c.sfx(sfx::RIC_HOLY_WATER_ATTACK);
    specks(f, c, 6, e.x, e.y);
    e.vx = hit ? -e.vx / 4 : e.vx / 4;
    e.vy = 0;
    e.frame = 0;
    box(e, 0, 0);
    next(e);
    e.timer = 80;
    return;
  }
  // The water runs along the ground and burns.
  if (py(e) >= GROUND_Y && over_floor()) {
    e.y = fx_from_int(GROUND_Y);
    e.vy = 0;
    if (!(e.timer & 3)) {
      arm(e, f, c, A_FLAME, e.timer >> 2);
      e.vx -= e.vx / 32;
    }
  } else {
    e.vy = std::min(FX(4), e.vy + FX(12.0 / 128));
  }
  fly(e);
  if (--e.timer <= 0) e.gone = true;
}

void holy_flame(Enemy& e) {
  // Leaps up, burns, sinks.
  constexpr int RISE = 8, LAST = 40;
  ++e.timer;
  const int tall = e.timer < RISE ? e.timer * 3 : (LAST - e.timer) * 24 / (LAST - RISE);
  if (e.timer >= LAST) { e.gone = true; return; }
  e.alpha = tall;
  box(e, 4, std::max(1, tall / 2), 0, -tall / 2);
}

// ---- the item crashes ----
void crash_axe(Enemy& e, RichterFight& f) {
  enum { GROW, HOLD, FLY };
  const int i = copy_of(e);
  if (e.step == GROW && e.timer == 0) { e.alpha = 16; e.turn = i * 0x200; e.aux_x = e.x; e.aux_y = e.y - fx_from_int(12); }
  ++e.cycle;
  ++e.timer;
  const bool out = e.step == FLY;
  e.turn = (e.turn + (out ? 0x28 : 0xC0)) & 0xFFF;
  if (e.step == GROW && ++e.alpha >= 0x28) next(e);
  else if (e.step == HOLD && e.timer >= 16) next(e);
  else if (out) {
    e.alpha += 2;
    if (e.timer == 8) f.crash_done = true;
  }
  e.x = e.aux_x + along(e.turn, e.alpha << 8);
  e.y = e.aux_y + down(e.turn, e.alpha << 8);
  e.rotate = (e.turn + 0xC00) & 0xFFF;
  box(e, 12, 12);
  if (e.alpha > 0x130) e.gone = true;
}

void pillar(Enemy& e, RichterFight& f, EnemyContext& c) {
  // timer2 its half width, alpha its half height.
  enum { RISE, WIDEN, SHINE, SWEEP };
  constexpr int HALF_TALL = 0x70, HALF_WIDE = 22;
  if (const Enemy* me = boss_of(c); me && e.step < SWEEP) e.x = me->x;
  e.y = fx_from_int(0x78);
  switch (e.step) {
    case RISE:
      if (e.timer++ == 0) { c.sfx(sfx::RIC_CRASH_CROSS); c.sfx(sfx::TELEPORT_BANG_B); }
      e.alpha += 3;
      if (e.alpha < HALF_TALL) break;
      for (int i = 0; i < 6; ++i) arm(e, f, c, A_GREAT_CROSS, i);
      next(e);
      break;
    case WIDEN:
      if ((c.timer & 1) && ++e.timer2 >= HALF_WIDE) next(e);
      break;
    case SHINE:
      if (!(e.timer & 3)) specks(f, c, 7, e.x, e.y);
      if (++e.timer < 0x80) break;
      c.sfx(sfx::WEAPON_APPEAR);
      next(e);
      break;
    default:
      e.timer2 += 3 * (std::abs(px(e) - MIDDLE) + MIDDLE) / 112;
      break;
  }
  const int left = std::max(0, px(e) - e.timer2), right = std::min(0xFF, px(e) + e.timer2);
  if (right - left > 0xF8) { f.crash_done = true; e.gone = true; return; }
  box(e, (right - left) / 2, e.alpha, e.flip ? px(e) - (left + right) / 2 : (left + right) / 2 - px(e));
}

void great_cross(Enemy& e, EnemyContext& c) {
  if (e.step == 0) {
    e.y = fx_from_int(0x160);
    if (e.timer++ < copy_of(e) * 24) return;
    e.vy = -FX(6);
    e.turn = 0;
    c.sfx(sfx::FIREBALL_SHOT_B);
    next(e);
  }
  if (py(e) < -0x40) { e.gone = true; return; }
  if (py(e) < 0) e.vy -= FX(0.5);
  e.y += e.vy;
  e.turn = (e.turn + 0x60) & 0xFFF;  // round the pillar as it climbs
  // As seen from 320 px away, 0x180 deep.
  const int deep = (isin(e.turn) * 0x60 >> 12) + 0x180;
  const int side = -(icos(e.turn) * 0x60 >> 12) * 320 / deep;
  const int height = 120 + (py(e) - 0x80) * 320 / deep - py(e);
  box(e, 12, 0x50, e.flip ? -side : side, height);
}

void storm(Enemy& e, RichterFight& f, EnemyContext& c) {
  e.x = fx_from_int(MIDDLE);
  e.y = fx_from_int(112);
  if (f.move != Move::Storm && e.step == 0) next(e);
  ++e.cycle;
  if (e.step) { box(e, 0, 0); if (++e.timer > 24) e.gone = true; return; }
  if (e.cycle % 48 == 1) c.sfx(sfx::BOSS_RIC_HYDRO_STORM_RAIN);
  box(e, 0x78, 0x78);
}

void book(Enemy& e, RichterFight& f, EnemyContext& c) {
  // alpha the ring's radius, turn its turn, spin how far it faces ahead.
  enum { TOSSED, PAUSE, OPENS, RING, SHINES, CLOSES };
  const int dir = e.flip ? -1 : 1;
  switch (e.step) {
    case TOSSED:
      if (e.timer == 0) { e.vx = -dir * FX(12); e.vy = -FX(4); }
      fly(e);
      e.vx += dir * FX(1.5);
      e.vy -= FX(0.5);
      if (++e.timer >= 8) next(e);
      return;
    case PAUSE: if (++e.timer >= 5) next(e); return;
    case OPENS: if (++e.timer >= 16) next(e); return;
    case RING:
      e.alpha = std::min(0x30, e.alpha + 4);
      e.spin = std::min(0x200, e.spin + 0x20);
      if (e.alpha == 0x30 && ++e.timer >= 30) { arm(e, f, c, A_BEAM); next(e); }
      break;
    case SHINES: if (++e.timer >= 0x60) { f.crash_done = true; next(e); } break;
    default: if ((e.alpha -= 2) <= 0) { e.gone = true; return; } break;
  }
  if (!(e.turn & 0x3FF)) c.sfx(sfx::ARROW_SHOT_A);
  e.turn = (e.turn + 0x80) & 0xFFF;
}

void beam(Enemy& e, EnemyContext& c) {
  // alpha how far it reaches.
  const int dir = e.flip ? -1 : 1;
  if (e.timer++ == 0) { c.sfx(sfx::WEAPON_APPEAR); c.sfx(sfx::TELEPORT_BANG_A); }
  if (const int tip = px(e) + dir * e.alpha; tip > -0x50 && tip < 0x150) e.alpha += 16;
  box(e, e.alpha / 2, 0x2E, e.alpha / 2);
  if (e.timer > 0x78) e.gone = true;
}

// One branch of lightning: 15 pieces from (x, y), wandering about `angle`.
void branch(std::vector<int>& path, EnemyContext& c, int x, int y, int angle) {
  path.push_back(x);
  path.push_back(y);
  for (int i = 0; i < 15; ++i) {
    const int a = angle + (c.rnd() - 128) * 4;
    x += icos(a) * 12 >> 12;
    y += isin(a) * 12 >> 12;
    path.push_back(x);
    path.push_back(y);
  }
}
void agunea(Enemy& e, RichterFight& f, EnemyContext& c) {
  // A bolt climbs above him, a circle grows there, then it bursts.
  enum { CLIMBS, GROWS, BURSTS };
  switch (e.step) {
    case CLIMBS:
      if (e.timer == 0) { e.death_x = px(e); e.death_y = py(e); }
      if (!(e.timer & 3)) {
        const int k = e.timer / 4;
        e.path.push_back(e.death_x + (k ? (c.rnd() & 15) - 8 : 0));
        e.path.push_back(e.death_y - (e.death_y - 0x20) * k / 4);
      }
      if (++e.timer <= 16) break;
      e.y = fx_from_int(0x20);
      c.sfx(sfx::THUNDER_B);
      next(e);
      break;
    case GROWS:
      e.alpha += 2;
      if (++e.timer < 24) break;
      e.path.clear();
      for (int i = 0; i < 8; ++i) branch(e.path, c, px(e), py(e), 0x100 + i * 0x200);
      c.sfx(sfx::THUNDER_B);
      e.spin = 100;
      f.shake = true;
      glow(f, Light::White, 0, 0, 0, 6);
      next(e);
      break;
    default:
      e.spin = std::max(0, e.spin - 5);
      ++e.timer;
      if (e.timer <= 18) { e.x = fx_from_int(MIDDLE); e.y = fx_from_int(MIDDLE); box(e, 0x80, 0x80); }
      else box(e, 0, 0);
      if (e.timer >= 25) { f.crash_done = true; e.gone = true; }
      break;
  }
}

// ---- the effects ----
void puff(Enemy& e) {
  constexpr int PICTURES = 24;
  e.y += e.vy;
  e.x += e.vx;
  if (++e.timer > PICTURES) { e.gone = true; return; }
  e.anim_set = 5;
  e.frame = e.timer;
  e.palette = 0x8195;
  e.blend = blend_mode::ADD;
  e.opacity = std::max(0, 0x60 - 2 * e.timer);
}
void small_flame(Enemy& e) {
  const auto& t = e.cycle ? kBurnOut : kBurn;
  if (!t.loaded()) { if (++e.timer > 24) e.gone = true; e.frame = 0; return; }
  play_frames16(e.pose, e.pose_timer, e.frame, t.data());
  e.anim_set = 2;
  e.palette = 0x8160;
  e.blend = blend_mode::ADD;
  e.opacity = 0x80;
  e.y -= FX(0.5);
  e.scale_x = e.scale_y = std::max(0x40, e.scale_x - 4);
  if (e.pose_timer < 0) e.gone = true;
}

// ---- Shaft's orb ----
void shard(Enemy& e, EnemyContext& c) {
  const int i = copy_of(e);
  if (e.step == 0) {
    const int angle = i * 0x100 + (c.rnd() & 0x3F);
    if (++e.timer < 8) return;
    e.vx = along(angle, 0x100 + c.rnd());
    e.vy = down(angle, 0x100 + c.rnd());
    next(e);
  } else if (e.step == 1) {
    if (++e.timer >= 16) next(e);
  } else {
    e.vy += 0xC00;
    if (!(++e.timer & 7)) {
      if (Enemy* p = effect(e, c, F_SHARD_PUFF)) p->z = e.z - 1;
    }
    if (py(e) > 240) e.gone = true;
  }
  fly(e);
}
void shard_puff(Enemy& e) {
  if (++e.timer > 24) { e.gone = true; return; }
  e.anim_set = 14;
  e.frame = 1 + e.timer / 2;
  e.palette = 0x825E;
  e.blend = blend_mode::ADD;
}

// Shaft himself, for a moment, where the orb broke.
void shade(Enemy& e, RichterFight& f) {
  box(e, 0, 0);
  e.anim_set = SETS | 5;
  e.frame = 0x8B;
  e.palette = 0x250;
  e.blend = blend_mode::ADD;
  e.z = 0xA0;
  ++e.timer;
  switch (f.shade) {
    case 0:
      e.alpha = 0;
      f.script = 3;
      f.end = RichterFight::End::Freed;
      f.shade = 1;
      break;
    case 1:
      e.alpha = std::min(48, e.alpha + 4);
      e.vy = isin(e.timer * 32) * 4;
      if (e.timer >= 0x100 && f.cue(0x40)) f.shade = 2;
      break;
    case 2:  // drawn out into a thread of light
      e.vy = 0;
      e.scale_x = std::max(0x10, e.scale_x - 0x20);
      e.scale_y = std::min(0x800, e.scale_y + 0x40);
      e.alpha = std::min(0xF0, e.alpha + 6);
      if (e.scale_y == 0x800) f.shade = 3;
      break;
    default:
      if ((e.alpha -= 3) <= 0) { e.gone = true; return; }
      break;
  }
  e.opacity = e.alpha;
  fly(e);
}

}  // namespace

const Enemy* boss_of(const EnemyContext& c) {
  if (!c.everyone) return nullptr;
  for (const Enemy& e : *c.everyone)
    if (e.kind == EnemyKind::Richter && !e.gone) return &e;
  return nullptr;
}

// Puts the whip in his hand: every link where the hand is, slack.
static void place_hand(const Enemy& me, RichterFight& f) {
  const bool low = f.move == Move::Crouch, high = f.move == Move::Jump;
  int x = -12, y = low ? 6 : -6;
  if (f.arms == Arms::Whip) {
    const auto& t = low ? kSwingLow : kSwing;
    if (t.loaded()) {
      const size_t at = size_t(std::clamp(me.pose, 0, 6)) * 2;
      x = t[at];
      y = t[at + 1];
    }
    if (!me.flip) x = -x;
  } else {
    const auto& t = low ? kHoldLow : high ? kHoldAir : kHold;
    const auto& r = low ? kHoldLowRight : high ? kHoldAirRight : kHoldRight;
    if (t.loaded() && r.loaded()) {
      // In the air only the sideways place is its own; the height is the standing one's.
      x = me.flip ? t[size_t(f.aim) * 2] : r[size_t(f.aim)];
      y = (high ? kHold : t)[size_t(f.aim) * 2 + 1];
    } else if (!me.flip) {
      x = -x;
    }
  }
  f.links[0].x = me.x + fx_from_int(x);
  f.links[0].y = me.y + fx_from_int(y);
}

void swing_whip(Enemy& me, RichterFight& f, EnemyContext& c) {
  place_hand(me, f);
  for (Link& k : f.links) {
    const fx x = f.links[0].x, y = f.links[0].y;
    k = Link{};
    k.x = k.was_x = x;
    k.y = k.was_y = y;
  }
  f.aim = 0;
  f.rattle = 0;
  for (int i = 0; i < LINKS * 2 - 1; ++i) arm(me, f, c, A_LINK, i);
}

// The links' speeds as he swings, pose by pose: slack behind him, thrown
// over his shoulder, then cracked out ahead.
static void drive_swing(const Enemy& me, RichterFight& f, EnemyContext& c) {
  const int pose = std::clamp(me.pose, 0, 6);
  for (int i = 1; i < LINKS; ++i) {
    Link& k = f.links[size_t(i)];
    fx vx = 0, vy = 0;
    if (pose < 2) {
      const int angle = pose == 0 ? (c.rnd() - 0x80) * 4 : -(c.rnd() * 4 + 1);
      vx = along(angle, 0x800);
      vy = down(angle, 0x800) * (pose == 0 ? 1 : 2);
      k.reach = 0x600;
    }
    if (kThrow.loaded()) {
      vx += kThrow[size_t(pose) * 2];
      vy += kThrow[size_t(pose) * 2 + 1];
    } else if (pose > 3) {
      vx = -FX(32);
    }
    if (pose == 4) {
      k.reach = 0x3C0;
      if (me.pose_timer == 1) vx = -FX(8);
    } else if (pose == 5) {
      k.reach += 0xC0;
    } else if (pose == 6 && me.pose_timer >= 0 && i == 16 - me.pose_timer) {
      k.reach = 0x600;
    }
    if (!me.flip) vx = -vx;
    k.vx = vx / 2;
    k.vy = vy / 2;
  }
}

// Held out, it follows the way he presses.
static void drive_hold(const Enemy& me, RichterFight& f, EnemyContext& c) {
  static constexpr int RATTLES[5] = {sfx::RIC_WHIP_RATTLE_A, sfx::RIC_WHIP_RATTLE_B, sfx::RIC_WHIP_RATTLE_C,
                                     sfx::RIC_WHIP_RATTLE_D, sfx::RIC_WHIP_RATTLE_E};
  if (f.whip_wait < 0) {  // just now: it hangs from his hand
    f.whip_wait = 0;
    f.aim = me.flip ? 3 : 2;
    for (Link& k : f.links) { k.vx = k.vy = 0; k.reach = 0x600; k.wait = 0; }
    effect(me, c, F_HAND);
  }
  // Up, right, left, down, then the corners between, or nothing.
  const bool u = f.pad & UP, r = f.pad & RIGHT, l = f.pad & LEFT, d = f.pad & DOWN;
  const int pressed = u ? (r ? 4 : l ? 5 : 0) : d ? (r ? 6 : l ? 7 : 3) : r ? 1 : l ? 2 : 8;
  const int was = f.aim;
  if (kAim.loaded()) f.aim = std::clamp(int(kAim[size_t(pressed) * 9 + size_t(f.aim)]), 0, 8);
  if (f.rattle) --f.rattle;
  if (f.aim != was && !f.rattle) { c.sfx(RATTLES[c.rnd() % 5]); f.rattle = 0x20; }
  for (int i = 1; i < LINKS; ++i) {
    Link& k = f.links[size_t(i)];
    if (f.aim != was) {
      k.wait = 6;
      if (kSteer.loaded()) {
        k.vy = kSteer[size_t(f.aim) * 2];
        k.vx = kSteer[size_t(f.aim) * 2 + 1];
      }
    } else if (k.wait && --k.wait == 0) {
      k.vy = std::max(0, k.vy);
      k.vx = 0;
    } else if (!k.wait) {
      k.vx = k.vx * 3 / 4;
    }
  }
}

void move_whip(const Enemy& me, RichterFight& f, EnemyContext& c) {
  const Link hand_was = f.links[0];
  place_hand(me, f);
  const fx dx = f.links[0].x - hand_was.x, dy = f.links[0].y - hand_was.y;
  const bool swinging = f.arms == Arms::Whip;
  if (swinging) { drive_swing(me, f, c); f.whip_wait = -1; }
  else drive_hold(me, f, c);
  for (int i = 1; i < LINKS; ++i) {
    Link& k = f.links[size_t(i)];
    const Link& to = f.links[size_t(i - 1)];
    // It keeps some of the way it was going, falls, and is pulled along.
    int keep = 12;
    if (!swinging) keep = k.vy >= 0 && k.vy < FX(0.5) ? 16 : k.vy >= 0 && k.vy < FX(1.25) ? 15 : 13;
    const fx go_x = (k.x - k.was_x) / 16 * keep + k.vx, go_y = (k.y - k.was_y) / 16 * keep + k.vy;
    k.was_x = k.x;
    k.was_y = k.y;
    k.x += go_x;
    k.y += go_y;
    if (k.vy < FX(8)) k.vy += 0xA00;
    const int64_t ax = (k.x - to.x) >> 8, ay = (k.y - to.y) >> 8;
    if (ax * ax + ay * ay > int64_t(k.reach) * k.reach) {
      const int angle = iatan2(int(ay), int(ax));
      k.x = to.x + along(angle, k.reach);
      k.y = to.y + down(angle, k.reach);
    }
  }
  // As he moves, so does all of it.
  for (Link& k : f.links) { k.was_x += dx; k.was_y += dy; }
}

void reach_out(const Enemy& me, RichterFight& f, EnemyContext& c, Arm a) { arm(me, f, c, a); }

// Which sub-weapon suits where Alucard is.
bool throw_weapon(const Enemy& me, RichterFight& f, EnemyContext& c) {
  const int apart = std::abs(px(me) - c.player_x), above = c.player_y - py(me);  // > 0: Alucard is lower
  Weapon w = apart < 0x50 ? Weapon::HolyWater : Weapon::Cross;
  if (above > 0x18) w = Weapon::HolyWater;
  if (above < -0x18 || c.player_bat) w = Weapon::Axe;
  f.asked = w;
  arm(me, f, c, w == Weapon::Axe ? A_AXE : w == Weapon::Cross ? A_CROSS : A_FLASK);
  return true;
}

void start_crash(const Enemy& me, RichterFight& f, EnemyContext& c, Weapon w) {
  switch (w) {
    case Weapon::Axe: for (int i = 0; i < 8; ++i) arm(me, f, c, A_CRASH_AXE, i); break;
    case Weapon::Cross: arm(me, f, c, A_PILLAR); break;
    case Weapon::HolyWater: arm(me, f, c, A_STORM); break;
    case Weapon::Bible: arm(me, f, c, A_BOOK); break;
    case Weapon::Agunea: arm(me, f, c, A_AGUNEA); break;
  }
}

void puffs(const Enemy& me, EnemyContext& c, int style, int count) {
  static constexpr int kSide[6] = {6, -8, -6, 0, 0, -6};
  for (int i = 0; i < count; ++i) {
    Enemy* p = effect(me, c, F_PUFF, i);
    if (!p) return;
    const size_t k = size_t(i % 6);
    const int ahead = kSide[style] + (style == 5 || !kPuffX.loaded() ? 0 : kPuffX[k]);
    p->x += fx_from_int(me.flip ? -ahead : ahead);
    p->y += fx_from_int(0x18);
    p->vy = style == 1 ? -FX(0.25) : style == 2 ? -FX(0.5) : kPuffRise.loaded() ? kPuffRise[k] : -FX(0.25);
    if (style == 1) p->vx = me.flip ? 0x3000 : -0x3000;
    p->scale_x = p->scale_y = (kPuffSize.loaded() ? kPuffSize[k] : 0x60) + 0x40;
    p->timer = i;  // one behind the other
  }
}
void flames(const Enemy& me, EnemyContext& c, int count) {
  for (int i = 0; i < count; ++i) {
    Enemy* p = effect(me, c, F_FLAME, i);
    if (!p) return;
    const int spread = count > 1 ? 24 : 6;
    p->x += fx_from_int(c.rnd() % spread - spread / 2);
    p->y += fx_from_int(c.rnd() % spread - spread / 2);
    p->cycle = i & 1;
    p->scale_x = p->scale_y = i & 1 ? 0xC0 : 0x120;
  }
}

// Single points of light. 0 glints of a thrown weapon, 5 blood, 6 the
// flask's glass and water, 7 the cross crash's sparkles.
void specks(RichterFight& f, EnemyContext& c, int look, fx x, fx y) {
  const int count = look == 0 ? 2 : look == 7 ? 4 : 12;
  for (int i = 0; i < count; ++i) {
    Light s;
    s.kind = Light::Speck;
    s.x = x + fx_from_int((c.rnd() & 15) - 8);
    s.y = y + fx_from_int((c.rnd() & 15) - 8);
    const int angle = c.rnd() * 16;
    s.vx = along(angle, 0x40 + c.rnd() / 2);
    s.vy = down(angle, 0x40 + c.rnd() / 2);
    s.life = 32;
    switch (look) {
      case 5: s.r = 0xFF; s.size = 3; s.fall = FX(0.09375); break;
      case 6: s.r = s.g = 0xA0; s.b = 0xFF; s.size = 2; s.fall = FX(0.15625); s.vy = -std::abs(s.vy) * 2; break;
      case 7: s.r = s.g = s.b = 0xFF; s.size = 2; s.y = fx_from_int(c.rnd()); s.vx = 0; s.vy = -FX(2); break;
      default: s.r = 0xFF; s.g = 0xC0; s.b = 0x60; break;
    }
    f.lights.push_back(s);
  }
}
void glow(RichterFight& f, Light::Kind kind, int look, fx x, fx y, int life) {
  Light s;
  s.kind = kind;
  s.look = uint8_t(look);
  s.x = x;
  s.y = y;
  s.life = life;
  f.lights.push_back(s);
}
void step_lights(RichterFight& f) {
  for (Light& s : f.lights) {
    ++s.age;
    s.vy += s.fall;
    s.x += s.vx;
    s.y += s.vy;
    if (s.kind != Light::Speck) continue;
    s.r = std::max(0, s.r - s.fade);
    s.g = std::max(0, s.g - s.fade);
    s.b = std::max(0, s.b - s.fade);
  }
  std::erase_if(f.lights, [](const Light& s) { return s.age >= s.life || (s.kind == Light::Speck && !(s.r | s.g | s.b)); });
}

void update_arm(Enemy& e, RichterFight& f, EnemyContext& c) {
  switch (Arm(e.params & 0xFF)) {
    case A_LINK: whip_link(e, f, c); break;
    case A_DASH: case A_SLIDE: case A_KICK: limb(e, f, c, Arm(e.params & 0xFF)); break;
    case A_CROSS: cross(e, f, c); break;
    case A_FLASK: flask(e, f, c); break;
    case A_FLAME: holy_flame(e); break;
    case A_AXE: axe(e, f, c); break;
    case A_STORM: storm(e, f, c); break;
    case A_CRASH_AXE: crash_axe(e, f); break;
    case A_PILLAR: pillar(e, f, c); break;
    case A_GREAT_CROSS: great_cross(e, c); break;
    case A_BOOK: book(e, f, c); break;
    case A_BEAM: beam(e, c); break;
    case A_AGUNEA: agunea(e, f, c); break;
  }
  // Nothing of his outlives the fight.
  if (f.move == Move::Fallen || f.move == Move::Freed) { box(e, 0, 0); e.gone = true; }
}

void update_effect(Enemy& e, RichterFight& f, EnemyContext& c) {
  switch (Fx(e.params & 0xFF)) {
    case F_PUFF: puff(e); break;
    case F_FLAME: small_flame(e); break;
    case F_SHARD: shard(e, c); break;
    case F_SHARD_PUFF: shard_puff(e); break;
    case F_HAND: hand(e, f, c); break;
    default: e.gone = true; break;
  }
}

void call_orb(const Enemy& me, RichterFight& f, EnemyContext& c) {
  if (f.orb_out || !c.spawned || !c.defs) return;
  const auto def = c.defs->find("shaft_orb");
  if (def == c.defs->end()) return;
  Enemy e = make_enemy(def->second, MIDDLE, 48);
  e.flags = eflag::KEEP_ALIVE | 0x400000;
  e.z = me.z + 4;
  e.hitbox_state = 0;
  f.orb_out = true;
  c.spawned->push_back(e);
}

// It circles over his head, seen and struck only through the Holy Glasses.
void update_orb(Enemy& e, RichterFight& f, EnemyContext& c) {
  if (e.params == 1) { shade(e, f); return; }
  const Enemy* me = boss_of(c);
  if (e.step == 0) {
    e.turn = 0xC00;
    e.spin = 0x400;
    e.anim_set = SETS | 5;
    e.half_w = e.half_h = 6;
    e.step = 1;
  }
  const bool richter_there = f.move != Move::Fallen && f.move != Move::Freed;
  e.palette = 0x252;
  e.blend = blend_mode::ADD;
  e.alpha = std::min(0x80, e.alpha + 1);
  e.opacity = e.alpha;
  if (e.life && --e.life == 0) e.anchor = 0;
  // Struck down in the same moment he has fallen, and it can't be undone.
  if (e.hp <= 0 && f.end == RichterFight::End::Fallen) { e.gone = true; return; }
  if (e.hp <= 0) {
    f.orb_broken = true;
    e.flash = e.stun = 0;
    c.sfx(sfx::GLASS_BREAK_A);
    for (int i = 0; i < 16; ++i)
      if (Enemy* s = effect(e, c, F_SHARD, i); s && kShards.loaded()) {
        s->alpha = kShards[size_t(i) * 2];
        s->pal2 = kShards[size_t(i) * 2 + 1];
        s->x += fx_from_int(s->alpha - 16);
        s->y += fx_from_int(s->pal2 - 16);
      }
    Enemy ghost = e;
    ghost.params = 1;
    ghost.hp = ghost.max_hp = 0;
    ghost.timer = ghost.alpha = 0;
    ghost.path.clear();
    ghost.vx = ghost.vy = 0;
    ghost.hitbox_state = 0;
    ghost.defeated = false;
    ghost.flash = 0;
    ghost.scale_x = ghost.scale_y = 0x100;
    if (c.spawned) c.spawned->push_back(ghost);
    glow(f, Light::White, 0, 0, 0, 10);
    e.gone = true;
    return;
  }
  if (e.hit_flags & 3) e.delay = 10;
  e.flash = e.hit_effect = 0;
  e.hitbox_state = f.glasses && richter_there ? 2 : 0;
  e.sub = f.glasses && richter_there;  // seen
  if (kOrb.loaded()) play_frames16(e.pose, e.pose_timer, e.frame, kOrb.data());
  if (e.delay) {  // struck: it stops and flickers
    --e.delay;
    e.palette = e.delay & 1 ? 0x815F : 0x816D;
    return;
  }
  if (!me) return;
  // Makes for a point that goes round above him, turning a little a frame.
  e.spin = (e.spin + 0x10) & 0xFFF;
  const int to_x = px(*me) + (icos(e.spin) * 0x40 >> 12), to_y = py(*me) + me->off_y - 0x40 + (isin(e.spin) * 0x40 >> 12);
  const int want = iatan2(to_y - py(e), to_x - px(e));
  int off = (want - e.turn) & 0xFFF;
  if (off >= 0x800) off -= 0x1000;
  e.turn = (e.turn + std::clamp(off, -0x30, 0x30)) & 0xFFF;
  e.vx = along(e.turn, 0x100);
  e.vy = down(e.turn, 0x100);
  fly(e);
  if (!(c.timer & 3)) {  // copies of itself left behind
    e.path.insert(e.path.begin(), {px(e), py(e), e.frame});
    if (e.path.size() > 8 * 3) e.path.resize(8 * 3);
  }
  // Now and then a thread of lightning down to him.
  ++e.cycle;
  if (e.cycle >= 0x100 && std::abs(px(e) - px(*me)) < 0x20) {
    e.cycle = 0;
    e.life = 12;
    e.anchor = 1;
    glow(f, Light::Sweep, 0x45, me->x, me->y, 0x40);
  }
  e.death_x = px(*me);
  e.death_y = py(*me);
}

}  // namespace rq::ric
