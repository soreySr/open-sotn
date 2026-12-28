// Scylla's rooms; see scylla.h.
#include "requiem/scylla.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>

#include "requiem/anim_pairs.h"
#include "requiem/collision.h"
#include "requiem/enemy.h"
#include "requiem/fixed.h"
#include "requiem/game_tables.h"
#include "requiem/room.h"
#include "requiem/sfx_ids.h"
#include "requiem/sprites.h"
#include "requiem/trig.h"

namespace rq {
namespace {
struct Pool { int left, width, top, bottom; };
struct Rooted { int anim_lo, anim_hi, z, x, y, unused; };  // a tentacle's place
}  // namespace
template <> struct detail::TableEntry<Pool> : detail::IntFields<Pool, 4> {};
template <> struct detail::TableEntry<Rooted> : detail::IntFields<Rooted, 6> {};

namespace {
const GameTable<Pool> kPools("scylla.water_areas", 3);

const GameTable<uint8_t> kBreathe("scylla.breathe", 12);
const GameTable<uint8_t> kBladeReady("scylla.blade_ready", 16);
const GameTable<uint8_t> kBladeHold("scylla.blade_hold", 12);
const GameTable<uint8_t> kBladeCast("scylla.blade_cast", 24);
const GameTable<uint8_t> kSkullsReady("scylla.skulls_ready", 16);
const GameTable<uint8_t> kSkullsHold("scylla.skulls_hold", 12);
const GameTable<uint8_t> kSkullsDone("scylla.skulls_done", 12);
const GameTable<uint8_t> kHurt("scylla.hurt", 20);
const GameTable<uint8_t> kDying("scylla.dying", 12);

const GameTable<uint8_t> kWolfBreathe("scylla.wolf_breathe", 12);
const GameTable<uint8_t> kWolfGrowl("scylla.wolf_growl", 8);
const GameTable<uint8_t> kWolfLook("scylla.wolf_look", 28);
const GameTable<uint8_t> kWolfBite("scylla.wolf_bite", 20);
const GameTable<uint8_t> kWolfShut("scylla.wolf_shut", 16);
const GameTable<uint8_t> kHowl1("scylla.howl_first", 16);
const GameTable<uint8_t> kHowl2("scylla.howl_second", 20);
const GameTable<uint8_t> kHowl3("scylla.howl_third", 20);
const GameTable<uint8_t> kHowlDone("scylla.howl_done", 12);

const GameTable<uint8_t> kTentacle1("scylla.tentacle_1", 12);
const GameTable<uint8_t> kTentacle2("scylla.tentacle_2", 12);
const GameTable<uint8_t> kTentacle3("scylla.tentacle_3", 12);
const GameTable<uint8_t> kTentacle4("scylla.tentacle_4", 8);
const GameTable<uint8_t> kTentacle5("scylla.tentacle_5", 12);
const GameTable<Rooted> kTentacles("scylla.tentacle_places", 5);

const GameTable<uint8_t> kBladeSpin("scylla.blade_spin", 12);
const GameTable<uint8_t> kOrbSpin("scylla.orb_spin", 16);
const GameTable<uint8_t> kOrbGrow("scylla.orb_grow", 24);
const GameTable<uint8_t> kSkullRise("scylla.skull_rise", 12);
const GameTable<uint8_t> kSkullHang("scylla.skull_hang", 12);
const GameTable<uint8_t> kDrop("scylla.drop", 12);
const GameTable<uint8_t> kSkullTurn("scylla.skull_turn", 16);
const GameTable<uint8_t> kSkullFly("scylla.skull_fly", 12);
const GameTable<int16_t> kRockFeet("scylla.rock_feet", 4);
const GameTable<int16_t> kRockFloor("scylla.rock_floor", 8);

const GameTable<uint8_t> kCoil("scylla.wyrm_coil", 12);
const GameTable<uint8_t> kJawsOpen("scylla.wyrm_open", 8);
const GameTable<uint8_t> kJawsShut("scylla.wyrm_shut", 8);
const GameTable<uint8_t> kFlameFast("scylla.flame_fast", 28);
const GameTable<uint8_t> kFlameSlow("scylla.flame_slow", 28);

constexpr int OVL = 0x8000;
constexpr int BOSS_ID = 0x11F;     // everything of hers shares its set-up's pictures
constexpr int GATE_PICTURE = 0x25;

// ---- small helpers ----
int px(const Enemy& e) { return fx_floor(e.x); }
int py(const Enemy& e) { return fx_floor(e.y); }
void put(Enemy& e, int x, int y) {
  e.x = fx_from_int(x);
  e.y = fx_from_int(y);
}
void step_to(Enemy& e, int step) {
  e.step = step;
  e.step_s = 0;
  e.pose = 0;
  e.pose_timer = 0;
}
void sub_to(Enemy& e, int sub) {
  e.step_s = sub;
  e.pose = 0;
  e.pose_timer = 0;
}
int play(Enemy& e, const uint8_t* pairs) { return play_pairs(e.pose, e.pose_timer, e.frame, pairs); }
// The last frame of the animation's n-th picture (from 1).
bool ends_picture(const Enemy& e, int n) { return e.pose == n && e.pose_timer == 0; }
void travel(Enemy& e) {
  e.x += e.vx;
  e.y += e.vy;
}
// Off along `angle` (a 0x1000 turn), `sixteenths` of a pixel a frame.
void head_off(Enemy& e, int angle, int sixteenths) {
  e.vx = fx(icos(angle) * sixteenths);
  e.vy = fx(isin(angle) * sixteenths);
}
int aim_at_him(const Enemy& e, const EnemyContext& c) { return iatan2(c.player_y - py(e), c.player_x - px(e)); }
int apart(const Enemy& e, const EnemyContext& c) { return std::abs(px(e) - c.player_x); }
int signed_turn(int a) { return ((a + 0x800) & 0xFFF) - 0x800; }
int near_turn(int from, int to, int most) { return (from + std::clamp(signed_turn(to - from), -most, most)) & 0xFFF; }
void noise(const EnemyContext& c, const Enemy& e, int id) { c.sfx_at(id, px(e) - c.cam_x, py(e) - c.cam_y); }
void emit(EnemyContext& c, Enemy n) { if (c.spawned) c.spawned->push_back(std::move(n)); }
bool told(const EnemyContext& c, uint32_t bit) { return c.scylla && (c.scylla->flags & bit); }
void tell(EnemyContext& c, uint32_t bit) { if (c.scylla) c.scylla->flags |= bit; }

// Another of hers where `at` is, with nothing to hit or be hit by.
Enemy beside(const EnemyContext& c, const Enemy& at, EnemyKind kind) {
  Enemy n;
  n.kind = kind;
  n.x = at.x;
  n.y = at.y;
  n.flip = at.flip;
  n.z = at.z;
  n.tag = at.tag;
  const auto* look = c.init_for(BOSS_ID);
  n.anim_set = look ? look->at(0) : OVL | 2;
  n.palette = look ? look->at(3) : 0x200;
  n.hitbox_state = 0;
  n.half_w = n.half_h = 0;
  n.flags = eflag::DESTROY_OFF;
  return n;
}
// One that fights, with the stats of the definition `name`.
Enemy fighter(const EnemyContext& c, const Enemy& at, EnemyKind kind, const char* name) {
  Enemy n = beside(c, at, kind);
  if (!c.defs) return n;
  const auto d = c.defs->find(name);
  if (d == c.defs->end()) return n;
  Enemy f = make_enemy(d->second, px(at), py(at));
  f.kind = kind;
  f.x = n.x;
  f.y = n.y;
  f.flip = n.flip;
  f.z = n.z;
  f.tag = n.tag;
  f.anim_set = n.anim_set;
  f.palette = n.palette;
  f.frame = 0;
  return f;
}
void burst(EnemyContext& c, const Enemy& at, int kind, int z) { emit(c, make_explosion(px(at), py(at), kind, z)); }

Enemy* one_of(const EnemyContext& c, int tag, EnemyKind kind) {
  if (!c.everyone) return nullptr;
  for (Enemy& o : *c.everyone)
    if (!o.gone && o.kind == kind && o.tag == tag) return &o;
  return nullptr;
}

// ---------------------------------------------------------------------------
// Scylla. e.cycle: which of her two attacks is next; e.sub: her blade is let
// go (it watches for that).
namespace boss {
enum Step { SETUP, ASLEEP, WAIT, BLADE, SKULLS, HURT, BURNING };

void wake(Enemy& e, EnemyContext& c) {
  play(e, kBreathe);
  if (apart(e, c) >= 176 && !e.hit_flags) return;
  if (c.scylla) {
    c.scylla->met = true;
    c.scylla->gates |= 1u << 4 | 1u << 5;
  }
  tell(c, scylla::ON);
  for (int n = 1; n <= 3; ++n)
    for (Enemy& w : make_wyrm(c, 0x48, 0x90, e.z - (n - 1) * 2, e.tag * 4 + n + 0x100000, n)) emit(c, std::move(w));
  step_to(e, WAIT);
}

void wait(Enemy& e, const EnemyContext&) {
  if (e.step_s == 0) {
    e.timer = 80;
    e.step_s = 1;
  }
  play(e, kBreathe);
  if (e.hit_flags & 3) step_to(e, HURT);
  if (--e.timer) return;
  step_to(e, e.cycle ? SKULLS : BLADE);
  e.cycle ^= 1;
}

void hurt(Enemy& e, EnemyContext& c) {
  if (e.step_s == 0) {
    noise(c, e, sfx::SCYLLA_PAIN);
    e.step_s = 1;
  }
  if (play(e, kHurt)) return;
  step_to(e, WAIT);  // what is left of her wait goes on
  e.step_s = 1;
}

// Water drawn up out of the pool into a spinning blade over her hands,
// thrown at him.
void blade(Enemy& e, EnemyContext& c) {
  switch (e.step_s) {
    case 0:
      if (!play(e, kBladeReady)) sub_to(e, 1);
      break;
    case 1: {
      Enemy b = fighter(c, e, EnemyKind::ScyllaBlade, "scylla_blade");
      put(b, px(e) + 20, py(e) - 52);
      b.z = e.z - 1;
      emit(c, b);
      for (int n = 0; n < 6; ++n) {
        Enemy jet = beside(c, e, EnemyKind::ScyllaJet);
        put(jet, px(e) + 48 + (c.rnd() & 0x7F), scylla::REST);
        jet.params = n;
        jet.flags = 0;
        emit(c, jet);
      }
      e.sub = 0;
      e.timer = 80;
      noise(c, e, sfx::SCYLLA_ATTACK_YELL);
      e.step_s = 2;
      [[fallthrough]];
    }
    case 2:
      play(e, kBladeHold);
      if (--e.timer == 0) sub_to(e, 3);
      break;
    default: {
      const bool over = !play(e, kBladeCast);
      if (over) step_to(e, WAIT);
      if (ends_picture(e, 4)) {
        noise(c, e, sfx::SCYLLA_ATTACK_DIE);
        e.sub = 1;
      }
      break;
    }
  }
}

// Eight skulls of bubbles out of the water, one every eight frames.
void skulls(Enemy& e, EnemyContext& c) {
  if (e.step_s == 0) {
    if (play(e, kSkullsReady)) return;
    sub_to(e, 1);
    e.timer = 64;
  } else if (e.step_s == 1) {
    play(e, kSkullsHold);
    if (e.timer % 8 == 0) {
      Enemy s = fighter(c, e, EnemyKind::ScyllaSkull, "scylla_skull");
      put(s, px(e) + 48 + (c.rnd() & 0x7F), c.cam_y + 0xBC);
      emit(c, s);
    }
    if (--e.timer == 0) sub_to(e, 2);
  } else if (!play(e, kSkullsDone)) {
    step_to(e, WAIT);
  }
}

// The three fires she goes up in: the tentacles', then the wolf's, then her
// own. How long, how many flames a frame, which kind, how widely spread, how
// high they start, and the crackle.
struct Fire { int frames, flames, kind, spread, y, sound; uint32_t starts, ends; };
constexpr Fire kFires[3] = {
    {0x80, 4, 1, 0x100, 0xD8, sfx::FIREBALL_SHOT_A, scylla::TENTACLES_BURN, scylla::TENTACLES_GONE},
    {0x50, 2, 2, 0x40, 0xC0, sfx::FIREBALL_SHOT_B, scylla::WOLF_BURNS, scylla::WOLF_GONE},
    {0x60, 1, 3, 0x20, 0xB0, sfx::FIREBALL_SHOT_C, 0, 0}};

void burn(Enemy& e, EnemyContext& c) {
  if (e.step_s == 0) {
    if (c.scylla) c.scylla->boss_beaten = true;
    tell(c, scylla::DOWN);
    noise(c, e, sfx::SCYLLA_DEATH);
    e.hitbox_state = 0;
    e.step_s = 1;
  }
  if (e.step_s == 1) {
    if (!play(e, kDying)) {
      e.step_s = 2;
      e.timer = 0;
    }
    return;
  }
  const int n = e.step_s - 2;
  if (n >= 3) {
    tell(c, scylla::OVER);
    if (c.scylla) {
      c.scylla->gates &= ~(1u << 4 | 1u << 5);
      c.scylla->prize_due = true;
    }
    e.gone = true;
    return;
  }
  const Fire& f = kFires[n];
  if (e.timer == 0) {
    e.timer = f.frames;
    tell(c, f.starts);
    if (n == 0) c.sfx(sfx::BOSS_LARGE_FLAMES);
    else noise(c, e, sfx::BOSS_LARGE_FLAMES);
  }
  if (c.timer % 32 == 0) c.sfx(f.sound);
  for (int k = 0; k < f.flames; ++k) {
    Enemy fl = beside(c, e, EnemyKind::ScyllaFlame);
    const int roll = c.rnd() & (f.spread - 1);
    // The first fire's spreads 64 px behind her and 192 in front, burning
    // higher up the wall behind.
    const int dx = n == 0 ? roll - 64 : roll - f.spread / 2;
    put(fl, px(e) + dx, c.cam_y + (n == 0 && dx < 0 ? 0xB0 : f.y));
    fl.z = 0x98;
    fl.params = f.kind;
    emit(c, fl);
  }
  if (--e.timer == 0) {
    tell(c, f.ends);
    ++e.step_s;
  }
}

void update(Enemy& e, EnemyContext& c) {
  if (told(c, scylla::OVER)) {
    e.gone = true;
    return;
  }
  if (e.defeated && e.step != BURNING) step_to(e, BURNING);
  switch (e.step) {
    case SETUP: {
      const Enemy look = beside(c, e, e.kind);
      e.anim_set = look.anim_set;
      e.palette = look.palette;
      e.off_back = 6;
      e.off_y = -48;
      e.half_w = 4;
      e.half_h = 28;
      Enemy wolf = fighter(c, e, EnemyKind::ScyllaWolf, "scylla_wolf");
      wolf.z = e.z + 1;
      wolf.off_back = 20;
      wolf.off_y = -14;
      wolf.half_w = 24;
      wolf.half_h = 20;
      emit(c, wolf);
      step_to(e, ASLEEP);
      [[fallthrough]];
    }
    case ASLEEP: wake(e, c); break;
    case WAIT: wait(e, c); break;
    case BLADE: blade(e, c); break;
    case SKULLS: skulls(e, c); break;
    case HURT: hurt(e, c); break;
    case BURNING: burn(e, c); break;
  }
}
}  // namespace boss

// ---------------------------------------------------------------------------
// The wolf's head on her: by turns it spits an orb of water that follows
// him, and howls three times, bringing rocks down each time. e.cycle: a howl
// is next.
namespace wolf {
enum Step { CALM, WATCH, SPIT, HOWL, BURNING };

void howl(Enemy& e, EnemyContext& c) {
  const uint8_t* const calls[3] = {kHowl1, kHowl2, kHowl3};
  if (e.step_s == 3) {
    if (!play(e, kHowlDone)) step_to(e, WATCH);
    return;
  }
  const bool over = !play(e, calls[e.step_s]);
  if (ends_picture(e, 1)) c.sfx(sfx::WARG_DEATH_HOWL);
  if (!over) return;
  sub_to(e, e.step_s + 1);
  c.sfx(sfx::SCYLLA_WYRM_WALL_DEBRIS);
  if (c.shake) *c.shake = true;
  for (int n = 0; n < 8; ++n) {
    Enemy r = fighter(c, e, EnemyKind::ScyllaRock, "scylla_rock");
    put(r, px(e) + (c.rnd() & 0x7F), c.cam_y);
    r.z = e.z + 2;
    emit(c, r);
  }
}

void spit(Enemy& e, EnemyContext& c) {
  switch (e.step_s) {
    case 0:
      e.timer = 40;
      noise(c, e, sfx::WARG_GROWL);
      e.step_s = 1;
      [[fallthrough]];
    case 1:
      play(e, kWolfGrowl);
      if (--e.timer == 0) sub_to(e, 2);
      break;
    case 2:
      if (!play(e, kWolfBite)) sub_to(e, 3);
      break;
    case 3: {
      Enemy orb = fighter(c, e, EnemyKind::ScyllaOrb, "scylla_orb");
      put(orb, px(e) + 48, py(e) - 8);
      orb.z = e.z + 1;
      orb.blend = blend_mode::ADD;
      emit(c, orb);
      e.step_s = 4;
      [[fallthrough]];
    }
    default:
      if (!play(e, kWolfShut)) step_to(e, WATCH);
      break;
  }
}

void watch(Enemy& e, EnemyContext& c) {
  if (e.step_s == 0) {
    e.timer = 96;
    e.step_s = 1;
  }
  if (e.step_s == 2) {  // looking about; its wait stands still meanwhile
    if (!play(e, kWolfLook)) sub_to(e, 1);
    return;
  }
  play(e, kWolfBreathe);
  if (!(c.rnd() & 0x7F)) sub_to(e, 2);
  if (--e.timer) return;
  step_to(e, e.cycle ? HOWL : SPIT);
  e.cycle ^= 1;
}

void burn(Enemy& e, EnemyContext& c) {
  if (e.step_s == 0) {
    e.hitbox_state = 0;
    noise(c, e, sfx::WARG_GROWL);
    e.step_s = 1;
  }
  play(e, kWolfGrowl);
  if (told(c, scylla::WOLF_BURNS) && e.scale_x > 0x80) e.scale_x = --e.scale_y;
  if (told(c, scylla::WOLF_GONE)) e.gone = true;
}

void update(Enemy& e, EnemyContext& c) {
  if ((e.defeated || told(c, scylla::DOWN)) && e.step != BURNING) step_to(e, BURNING);
  switch (e.step) {
    case CALM:
      play(e, kWolfBreathe);
      if (told(c, scylla::ON)) step_to(e, WATCH);
      break;
    case WATCH: watch(e, c); break;
    case SPIT: spit(e, c); break;
    case HOWL: howl(e, c); break;
    default: burn(e, c); break;
  }
}
}  // namespace wolf

// A tentacle, out of the wall in one of five places; it withers in the first
// fire.
void update_tentacle(Enemy& e, EnemyContext& c) {
  if (told(c, scylla::TENTACLES_GONE)) {
    e.gone = true;
    return;
  }
  const uint8_t* const sways[5] = {kTentacle1, kTentacle2, kTentacle3, kTentacle4, kTentacle5};
  const size_t n = size_t(std::clamp(e.params, 0, 4));
  if (e.step == 0) {
    const Enemy look = beside(c, e, e.kind);
    e.anim_set = look.anim_set;
    e.palette = look.palette;
    if (kTentacles.loaded()) {
      e.z = kTentacles[n].z;
      put(e, kTentacles[n].x, kTentacles[n].y);
    }
    e.step = 1;
  }
  play(e, sways[n]);
  if (told(c, scylla::TENTACLES_BURN) && e.scale_x > 0x80) e.scale_x = --e.scale_y;
}

// ---------------------------------------------------------------------------
// The blade of water: grows spinning over her hands, then flies straight at
// where he was, turning on its side (drawn by render_scylla.cpp).
void update_blade(Enemy& e, EnemyContext& c) {
  if (told(c, scylla::DOWN)) {
    e.gone = true;
    return;
  }
  if (e.step == 0) {
    e.scale_x = e.scale_y = 0;
    e.timer = 32;
    e.step = 1;
  }
  if (e.step == 1) {
    if (e.timer) {
      --e.timer;
      return;
    }
    play(e, kBladeSpin);
    if (e.scale_y < 0x100) e.scale_x = e.scale_y += 8;
    const Enemy* her = one_of(c, e.tag, EnemyKind::Scylla);
    if (her && her->sub) step_to(e, 2);
    return;
  }
  if (e.step == 2) {
    e.frame = 0;
    e.z = 0x8C;
    head_off(e, aim_at_him(e, c), 72);
    e.step = 3;
  }
  travel(e);
  e.rotate = (e.rotate + 0x280) & 0xFFF;
  if ((c.timer + 2) % 8 == 0) noise(c, e, sfx::WHIP_TWIRL_SWISH);
  if (e.vx > 0 ? px(e) > c.view_right : px(e) < c.view_left) e.gone = true;
}

// One of the six jets of water arching up into the blade as it grows: eight
// lengths, each left hanging to fade. e.path: x0 y0 x1 y1 and age of each,
// the newest last (drawn by render_scylla.cpp).
void update_jet(Enemy& e, EnemyContext& c) {
  constexpr int kLength = 4, kFlight = 32, kFade = 0xC0, kRow = 5;
  if (told(c, scylla::DOWN)) {
    e.gone = true;
    return;
  }
  const auto begin = [&e] {
    for (int v : {px(e), py(e), px(e), py(e), 0}) e.path.push_back(v);
  };
  if (e.step == 0) {
    e.timer = (c.rnd() & 7) * e.params;
    e.step = 1;
  }
  if (e.step == 1) {
    if (e.timer) {
      --e.timer;
      return;
    }
    e.vx = fx_from_int(0x5C - px(e)) / kFlight;
    e.vy = -FX(8.25);
    e.timer = kFlight;
    begin();
    e.step = 2;
  }
  if (e.step == 2) {
    travel(e);
    e.vy += FX(0.25);
    int* tip = e.path.data() + e.path.size() - kRow;
    tip[0] = px(e);
    tip[1] = py(e);
    if (--e.timer == 0) e.step = 3;
    else if (e.timer % kLength == 0) begin();
  }
  bool lit = false;
  for (size_t i = 0; i + kRow <= e.path.size(); i += kRow) lit |= ++e.path[i + 4] < kFade;
  if (!lit) e.gone = true;
}

// Drops thrown up as one of her waters bursts (small: finer and slower
// ones). Each is sent off as it is made, a few frames' way out already.
void splatter(EnemyContext& c, const Enemy& at, int drops, bool small) {
  const auto between = [&c](int low, int spread) { return low + c.rnd() % spread; };
  while (drops-- > 0) {
    Enemy d = beside(c, at, EnemyKind::ScyllaDroplet);
    d.blend = blend_mode::HALF;
    d.flags = eflag::DESTROY_OFF | eflag::DESTROY_BARELY_OFF;
    d.scale_x = d.scale_y = small ? between(0x20, 0x40) : between(0x40, 0x80);
    d.flip = between(0, 2) == 1;
    head_off(d, 0x900 + between(0, 0x100) * 6, between(16, 32));
    d.vx /= small ? 4 : 2;  // half as fast across as up
    d.vy /= small ? 2 : 1;
    d.x += 4 * d.vx;
    d.y += 4 * d.vy;
    emit(c, d);
  }
}
// Then it only flies and falls, no faster than about 3 px a frame.
void update_droplet(Enemy& e) {
  play(e, kDrop);
  travel(e);
  e.vy += e.vy < FX(3) ? FX(5.0 / 64) : 0;
}

// A skull of bubbles: forms on the water, floats up, hangs bobbing, turns,
// and flies at him. It can be struck once it is loose, and hurts only flying.
void update_skull(Enemy& e, EnemyContext& c) {
  if (e.defeated || told(c, scylla::DOWN)) {
    splatter(c, e, 5, true);
    e.gone = true;
    return;
  }
  enum { SETUP, FORM, FLOAT, HANG, TURN, FLY };
  switch (e.step) {
    case SETUP:
      e.z = 0x8C;
      e.hitbox_state = 0;
      e.step = FORM;
      [[fallthrough]];
    case FORM: {
      const bool formed = !play(e, kSkullRise);
      if (ends_picture(e, 3)) noise(c, e, sfx::BONE_SWORD_SWISH_C);
      if (!formed) break;
      e.vy = -FX(4);
      e.timer = 80;
      e.hitbox_state = 2;
      step_to(e, FLOAT);
      break;
    }
    case FLOAT:
      play(e, kSkullHang);
      travel(e);
      e.vy -= e.vy >> 4;
      if (--e.timer == 0) {
        e.timer = 128;
        e.turn = c.rnd() * 16;
        e.step = HANG;
      }
      break;
    case HANG:
      play(e, kSkullHang);
      travel(e);
      e.turn = (e.turn + 0x20) & 0xFFF;
      e.vy = isin(e.turn) * 8;
      if (--e.timer == 0) step_to(e, TURN);
      break;
    case TURN:
      if (play(e, kSkullTurn)) break;
      step_to(e, FLY);
      break;
    default:
      if (e.step_s == 0) {
        head_off(e, aim_at_him(e, c), 112);
        e.flip = e.vx <= 0;
        e.hitbox_state = 3;
        noise(c, e, sfx::ARROW_SHOT_A);
        e.step_s = 1;
      }
      play(e, kSkullFly);
      travel(e);
      break;
  }
}

// The wolf's orb: grows at its jaws, then follows him, steering at most
// 8/4096 of a turn a frame. Anything it touches bursts it.
void update_orb(Enemy& e, EnemyContext& c) {
  if (e.defeated || e.hit_flags || told(c, scylla::DOWN)) {
    splatter(c, e, 16, false);
    noise(c, e, sfx::SCYLLA_BUBBLE_BURST);
    e.gone = true;
    return;
  }
  constexpr int kSpeed = 80;
  if (e.step == 0) {
    if (play(e, kOrbGrow)) return;
    step_to(e, 1);
    return;
  }
  if (e.step == 1) {  // it leaves no steeper than this
    e.turn = std::clamp(signed_turn(aim_at_him(e, c)), -0x180, 0x200) & 0xFFF;
    head_off(e, e.turn, kSpeed);
    noise(c, e, sfx::EXPLODE_B);
    e.step = 2;
  }
  play(e, kOrbSpin);
  travel(e);
  e.turn = near_turn(e.turn, aim_at_him(e, c), 8);
  head_off(e, e.turn, kSpeed);
}

// A rock the howl shook loose, falling and turning until it breaks on the
// floor or is broken. e.sub: it has been through the water.
void update_rock(Enemy& e, EnemyContext& c) {
  if (e.defeated || told(c, scylla::DOWN)) {
    burst(c, e, 0x11, e.z);
    e.gone = true;
    return;
  }
  if (e.step == 0) {
    e.params = c.rnd() & 3;
    e.frame = 0x6F + e.params;
    e.rotate = c.rnd() * 16;
    noise(c, e, sfx::WALL_DEBRIS_B);
    e.step = 1;
  }
  e.rotate = (e.rotate + 0x80) & 0xFFF;
  if (py(e) - c.cam_y < 0x80) {
    travel(e);
    e.vy += FX(0.125);
    return;
  }
  if (!e.sub && py(e) + kRockFeet[size_t(e.params)] > scylla::REST) {
    e.sub = 1;
    if (c.scylla) c.scylla->splashes.push_back({px(e), scylla::REST, 0, false});
  }
  if (enemy_land(e, c, kRockFloor) & 1) {
    burst(c, e, 0x11, e.z);
    e.gone = true;
    return;
  }
  e.vy -= FX(0.125);
}

// A flame of her end (params 1-3), rising ever faster and fading; params 0
// is the puff a Wyrm's joint goes up in, drifting off along its angle.
void update_flame(Enemy& e, EnemyContext& c) {
  struct Look { int opacity, scatter, offset, lift, pull; };
  static constexpr Look kLooks[4] = {{},
                                     {0xC0, 0x100, FX(0.5), FX(0.75), 0x4000},
                                     {0x80, 0x400, FX(2), FX(2.25), 0x2000},
                                     {0x80, 0x200, FX(1), FX(2.5), 0x1000}};
  const Look& k = kLooks[e.params & 3];
  if (e.step == 0) {
    e.blend = blend_mode::ADD;
    if (e.params == 0) {
      e.anim_set = 14;
      e.palette = 0x2E0;
      head_off(e, e.rotate, 16);
    } else {
      e.anim_set = OVL | 3;
      e.palette = 0x2E9;
    }
    e.step = 1;
    return;
  }
  if (e.params && e.step == 1) {
    e.opacity = k.opacity;
    e.flip = c.rnd() & 1;
    e.vx = c.rnd() * k.scatter - k.offset;
    e.vy = -k.lift;
    e.ay = -(c.rnd() * 16) - k.pull;
  }
  e.step = 2;
  travel(e);
  if (e.params) {
    e.vy += e.ay;
    --e.opacity;
  }
  // The puff's pictures run as slow as the flames', from its own set.
  if (!play(e, e.params == 1 ? kFlameFast : kFlameSlow)) e.gone = true;
}

// ---------------------------------------------------------------------------
// The Wyrm. e.sub is a piece's place in it: 0 the root in the wall, then the
// joints, then the head. The root carries the hit points and moves the
// joints; the head moves by itself.
//   root:  e.cycle 1 while it waits; e.turn its sway; e.life the lengths of
//          body still shown (render_scylla.cpp).
//   joint: e.cycle 1 once it is to go up in smoke; e.rotate its angle.
//   head:  e.turn its swing on the way back.
namespace wyrm {
using Body = std::array<Enemy*, scylla::WYRM_HEAD + 1>;

Body gather(const EnemyContext& c, int tag) {
  Body b{};
  if (c.everyone)
    for (Enemy& o : *c.everyone)
      if (!o.gone && o.tag == tag && o.kind >= EnemyKind::Wyrm && o.kind <= EnemyKind::WyrmHead && size_t(o.sub) < b.size())
        b[size_t(o.sub)] = &o;
  return b;
}
bool whole(const Body& b) { return std::all_of(b.begin(), b.end(), [](const Enemy* p) { return p != nullptr; }); }

int whole_root(int64_t v) {
  int64_t r = int64_t(std::sqrt(double(v)));
  while (r * r > v) --r;
  while ((r + 1) * (r + 1) <= v) ++r;
  return int(r);
}

// The joints trail after the head: each settles a little past the middle of
// its neighbours, then hangs from the one before it, never more than 32 px
// away, a wave running down them.
void swing_joints(const Body& b) {
  for (int n = 1; n <= scylla::WYRM_JOINTS; ++n) {
    Enemy& j = *b[size_t(n)];
    const Enemy &before = *b[size_t(n - 1)], &after = *b[size_t(n + 1)];
    const fx mx = (before.x + after.x) >> 1, my = (before.y + after.y) >> 1;
    j.x = mx + ((mx - j.x) >> 2);
    j.y = my + ((my - j.y) >> 2);
  }
  for (int n = 1; n <= scylla::WYRM_JOINTS; ++n) {
    Enemy& j = *b[size_t(n)];
    const Enemy& from = *b[size_t(n - 1)];
    const int wave = b[0]->turn + (n - 1) * 0x180;
    const int angle = iatan2(j.y - from.y, j.x - from.x) + (icos(wave) >> 4);
    const int64_t dx = (j.x - from.x) >> 16, dy = (j.y - from.y) >> 16;
    const int reach = std::min(32, whole_root(dx * dx + dy * dy));
    j.x = from.x + reach * icos(angle) * 16;
    j.y = from.y + reach * isin(angle) * 16;
    j.rotate = angle & 0xFFF;
  }
}

// The strip of body drawn along the joints, 32 px wide: for each length the
// two corners of its far end and near end on one side, then on the other.
void lay_body(const Body& b) {
  Enemy& root = *b[0];
  root.path.assign(size_t(scylla::WYRM_JOINTS) * 8, 0);
  for (int n = 0; n <= scylla::WYRM_JOINTS; ++n) {
    const Enemy &from = *b[size_t(n)], &to = *b[size_t(n + 1)];
    const int across = iatan2(to.y - from.y, to.x - from.x) + (root.params ? -0x400 : 0x400);
    const int mx = fx_floor((from.x + to.x) / 2), my = fx_floor((from.y + to.y) / 2);
    const int wx = icos(across) >> 8, wy = isin(across) >> 8;
    const auto corner = [&](int length, int at) {
      if (length < 1 || length > scylla::WYRM_JOINTS) return;
      int* p = &root.path[size_t(length - 1) * 8 + size_t(at)];
      p[0] = mx + wx;
      p[1] = my + wy;
      p[4] = mx - wx;
      p[5] = my - wy;
    };
    corner(n, 0);      // the far end of the length before this middle
    corner(n + 1, 2);  // the near end of the one after
  }
}

void update_root(Enemy& e, EnemyContext& c) {
  enum { SETUP, HIDDEN, OUT, DYING, LAST };
  if (e.params && told(c, scylla::DOWN)) e.defeated = true;
  if (e.step == SETUP) {
    e.cycle = 1;
    e.timer = e.params * 48;
    e.life = scylla::WYRM_JOINTS;
    e.step = HIDDEN;
  }
  if (e.step == HIDDEN) {
    const bool now = e.params ? --e.timer <= 0 : apart(e, c) < 192;
    if (!now) return;
    if (!e.params && c.scylla) c.scylla->gates |= 1u << 1 | 1u << 2 | 1u << 3;
    e.cycle = 0;
    step_to(e, OUT);
    return;
  }
  if (e.defeated && e.step == OUT) {
    step_to(e, DYING);
    e.timer = 1;
    e.attack_timer = scylla::WYRM_HEAD;  // the piece to go next
    if (!e.params && c.scylla) {
      c.scylla->wyrm_beaten = true;
      c.scylla->gates &= ~(1u << 1 | 1u << 2 | 1u << 3);
    }
  }
  const Body b = gather(c, e.tag);
  if (!whole(b)) {
    if (e.step == LAST) e.gone = true;
    return;
  }
  if (e.step == LAST) {
    for (Enemy* p : b) p->gone = true;
    return;
  }
  swing_joints(b);
  lay_body(b);
  e.turn = (e.turn + (e.step == DYING ? 0x80 : 0x40)) & 0xFFF;
  if (e.step != DYING || --e.timer) return;
  // One piece every sixteen frames, from the head down.
  e.timer = 16;
  b[size_t(e.attack_timer)]->cycle = 1;
  e.life = e.attack_timer - 1;
  if (--e.attack_timer == 1) e.step = LAST;
}

void update_joint(Enemy& e, EnemyContext& c) {
  e.frame = 0;
  if (e.step == 0) {  // the joints take turns being solid
    e.hitbox_state = int(c.timer & 3) == e.params ? 3 : 0;
    if (e.cycle) {
      step_to(e, 1);
      e.timer = 16;
    }
    return;
  }
  e.hitbox_state = 0;
  if (!e.timer) return;
  if (c.timer % 16 == 0) noise(c, e, sfx::FIREBALL_SHOT_C);
  if (e.timer % 4 == 0) {
    Enemy p = beside(c, e, EnemyKind::ScyllaFlame);
    p.params = 0;
    p.rotate = (e.rotate - 0x400) & 0xFFF;
    p.z = 0x89;
    emit(c, p);
  }
  --e.timer;
}

constexpr int kFaceLevel = 0x49, kFaceDown = 0x4A, kFaceUp = 0x4B;

void update_head(Enemy& e, EnemyContext& c) {
  enum { HIDDEN, COILED, LUNGE, SHUT, RETURN, BLOWN };
  const Body b = gather(c, e.tag);
  const Enemy* root = b[0];
  if (!root) {
    e.gone = true;
    return;
  }
  const auto to_root = [&] { return iatan2(root->y - e.y, root->x - e.x); };
  const auto near_root = [&] { return std::abs(int((root->x - e.x) >> 16)) < 64; };
  if ((e.defeated || (e.params && told(c, scylla::DOWN))) && e.step != BLOWN) step_to(e, BLOWN);
  switch (e.step) {
    case HIDDEN:
      e.frame = kFaceLevel;
      if (e.params == 0) e.flip = true;
      if (root->cycle) break;
      e.step = COILED;
      [[fallthrough]];
    case COILED:
      if (play(e, kCoil)) break;
      head_off(e, iatan2(fx_from_int(c.player_y) - e.y, fx_from_int(c.player_x) - e.x), 32);
      e.frame = kFaceLevel;
      step_to(e, LUNGE);
      e.timer = 64;
      break;
    case LUNGE:
      if (e.timer == 64 && !e.params) c.sfx(sfx::SCYLLA_WYRM_WALL_DEBRIS);
      travel(e);
      if (apart(e, c) < 56) {  // jaws open as it reaches him
        play(e, kJawsOpen);
        if (ends_picture(e, 2)) noise(c, e, sfx::SCYLLA_WYRM_ATTACK);
      }
      if (--e.timer == 0) step_to(e, SHUT);
      if (!e.params && c.timer % 8 == 0) {  // shaking the wall it came out of
        Enemy d = beside(c, e, EnemyKind::ScyllaDebris);
        put(d, c.cam_x + 0xE0, c.cam_y + 0x24);
        head_off(d, 0x400 + (c.rnd() & 0x3F) * 16, 16);
        emit(c, d);
      }
      break;
    case SHUT:
      if (!play(e, kJawsShut)) step_to(e, RETURN);
      break;
    case RETURN:
      head_off(e, to_root() + (isin(e.turn) >> 3), 32);
      travel(e);
      e.turn = (e.turn + 0x80) & 0xFFF;
      e.frame = e.vy > FX(0.5) ? kFaceDown : e.vy < FX(0.5) ? kFaceUp : kFaceLevel;
      if (near_root()) step_to(e, COILED);
      break;
    case BLOWN:
      if (e.step_s == 0) {
        burst(c, e, 3, e.z + 1);
        e.frame = 0;
        e.hitbox_state = 0;
        head_off(e, to_root(), 12);
        e.step_s = 1;
      }
      travel(e);
      if (near_root()) e.vx = e.vy = 0;
      break;
  }
  if (const Enemy* neck = b[scylla::WYRM_JOINTS]) {
    const int angle = iatan2(e.y - neck->y, e.x - neck->x);
    e.rotate = (e.params ? angle : 0x800 - angle) & 0xFFF;
  }
}
}  // namespace wyrm

// A chip off the Wyrm's wall, bouncing once or twice before it bursts.
void update_debris(Enemy& e, EnemyContext& c) {
  if (e.step == 0) {
    e.anim_set = OVL | 1;
    e.palette = OVL | 0xB;
    e.frame = (c.rnd() & 1) ? 0x26 : 0x27;
    e.flip = e.vx < 0;
    e.step = 1;
  }
  travel(e);
  e.rotate = (e.rotate + 0x20) & 0xFFF;
  e.vy += FX(0.125);
  if (!c.room) return;
  if (py(e) > c.room->pixel_height() + 64) {  // it missed the floor, or there was none
    e.gone = true;
    return;
  }
  const Collider under = classify(*c.room, px(e), py(e) + 6);
  if (!(under.effects & fx_bits::SOLID)) return;
  e.y += fx_from_int(under.top);
  if (e.vy < FX(1)) {
    emit(c, make_intense_explosion(px(e), py(e), 0x10, e.z));
    e.gone = true;
  } else {
    e.vy = -e.vy / 2;
  }
}

// A gate over a doorway (params: which): hangs open above it, drops when it
// is told to, bounces, and lifts again. While it moves it pushes Alucard
// aside (Game::update_scylla). Its column of tiles is what blocks the way.
void update_gate(Enemy& e, EnemyContext& c) {
  enum { SETUP, OPEN, DROP, BOUNCE, SHUT, LIFT };
  constexpr int kDown = 0x80, kUp = 0x40;
  const bool down = c.scylla && (c.scylla->gates >> e.params & 1);
  const auto tiles = [&](const char* state) {
    if (c.tile_swaps) c.tile_swaps->push_back("sy_gate_" + std::to_string(e.params) + state);
  };
  switch (e.step) {
    case SETUP:
      e.anim_set = OVL | 1;
      e.frame = GATE_PICTURE;
      e.palette = 0;
      e.z = 0x9E;
      e.flip = e.params == 3 || e.params == 4;
      tiles(down ? "_shut" : "_open");
      if (!down) put(e, px(e), kDown - kUp);
      e.step = down ? SHUT : OPEN;
      break;
    case OPEN:
      if (!down) break;
      e.vy = FX(4);
      e.step = DROP;
      break;
    case DROP:
      travel(e);
      if (py(e) < kDown) break;
      if (c.sounds) c.sounds->push_back(sfx::EXPLODE_B | 0x7F << 16 | (-6 + 9) << 24);
      tiles("_shut");
      e.vy = -FX(1);
      e.step = BOUNCE;
      break;
    case BOUNCE:
      e.vy += FX(0.125);
      travel(e);
      if (py(e) < kDown) break;
      put(e, px(e), kDown);
      e.step = SHUT;
      break;
    case SHUT:
      if (down) break;
      tiles("_open");
      e.vy = -FX(1);
      e.step = LIFT;
      break;
    case LIFT:
      travel(e);
      if (py(e) <= kDown - kUp) {
        e.vy = 0;
        e.step = OPEN;
      }
      break;
  }
}

}  // namespace

std::vector<Enemy> make_wyrm(const EnemyContext& c, int x, int y, int z, int tag, int params) {
  Enemy at;
  put(at, x, y);
  at.flip = false;
  at.z = z;
  at.tag = tag;
  std::vector<Enemy> out;
  for (int n = 0; n <= scylla::WYRM_HEAD; ++n) {
    const EnemyKind kind = n == 0 ? EnemyKind::Wyrm : n == scylla::WYRM_HEAD ? EnemyKind::WyrmHead : EnemyKind::WyrmJoint;
    Enemy p = fighter(c, at, kind, "scylla_wyrm");
    p.sub = n;
    p.params = kind == EnemyKind::WyrmJoint ? (n - 1) & 3 : params;
    // Every Wyrm's body lies at the same depth; only the heads differ.
    if (kind == EnemyKind::Wyrm) p.z = 0x88;
    if (kind == EnemyKind::WyrmHead) p.z = z + 1;
    out.push_back(std::move(p));
  }
  return out;
}

bool is_scylla_kind(const Enemy& e) { return e.kind >= EnemyKind::Scylla && e.kind <= EnemyKind::ScyllaDebris; }
bool scylla_part(const Enemy& e) {
  return e.kind == EnemyKind::ScyllaWolf || e.kind == EnemyKind::WyrmJoint || e.kind == EnemyKind::WyrmHead;
}
bool scylla_body(const Enemy& e) { return e.kind == EnemyKind::Scylla || e.kind == EnemyKind::Wyrm; }

void update_scylla_entity(Enemy& e, EnemyContext& c) {
  switch (e.kind) {
    case EnemyKind::Scylla: boss::update(e, c); break;
    case EnemyKind::ScyllaWolf: wolf::update(e, c); break;
    case EnemyKind::ScyllaTentacle: update_tentacle(e, c); break;
    case EnemyKind::ScyllaBlade: update_blade(e, c); break;
    case EnemyKind::ScyllaJet: update_jet(e, c); break;
    case EnemyKind::ScyllaSkull: update_skull(e, c); break;
    case EnemyKind::ScyllaOrb: update_orb(e, c); break;
    case EnemyKind::ScyllaRock: update_rock(e, c); break;
    case EnemyKind::ScyllaDroplet: update_droplet(e); break;
    case EnemyKind::ScyllaFlame: update_flame(e, c); break;
    case EnemyKind::Wyrm: wyrm::update_root(e, c); break;
    case EnemyKind::WyrmJoint: wyrm::update_joint(e, c); break;
    case EnemyKind::WyrmHead: wyrm::update_head(e, c); break;
    case EnemyKind::ScyllaGate: update_gate(e, c); break;
    case EnemyKind::ScyllaDebris: update_debris(e, c); break;
    default: break;
  }
}

// ---------------------------------------------------------------------------
// The stage's own state: its water, its music.

void ScyllaFight::enter(const Room& room) {
  const auto holds = [&room](const char* name) {
    return std::any_of(room.objects.begin(), room.objects.end(), [name](const Room::Object& o) { return o.name == name; });
  };
  her_room_ = holds("scylla_music");
  wyrm_room_ = holds("scylla_wyrm_music");
  if (her_room_ && !boss_beaten) music = 0;  // quiet until she stirs
  wait_ = moved = 0;
  splashes.clear();
  prize_due = false;
  if (!holds("scylla_flood")) tide_ = Tide::None;
  else if (boss_beaten) tide_ = level ? Tide::Draining : Tide::Still;
  else tide_ = level ? Tide::Rising : Tide::Waiting;
}

void ScyllaFight::update(int player_x) {
  const int was = level;
  switch (tide_) {
    case Tide::Waiting:
      if (player_x < 0x38) break;
      gates |= 1;
      wait_ = 16;
      tide_ = Tide::Starting;
      break;
    case Tide::Starting:
      if (--wait_ == 0) tide_ = Tide::Rising;
      break;
    case Tide::Rising:
      stirred = true;
      if (wait_-- > 0) break;
      wait_ = 3;
      if (level < scylla::FULL) ++level;
      else tide_ = Tide::High;
      break;
    case Tide::High:
      if (!boss_beaten) break;
      gates &= ~1u;
      wait_ = 0;
      tide_ = Tide::Draining;
      break;
    case Tide::Draining:
      stirred = true;
      if (wait_-- > 0) break;
      wait_ = 1;
      if (level > 0) --level;
      else tide_ = Tide::Still;
      break;
    case Tide::None:
    case Tide::Still:
      break;
  }
  moved = was - level;

  if (her_room_) {
    if (flags & scylla::OVER) music = scylla::CAVERN_MUSIC;
    else if (flags & scylla::DOWN) music = 0;
    else if (flags & scylla::ON) music = scylla::BOSS_MUSIC;
  }
  if (wyrm_room_ && (gates & 2)) music = scylla::BOSS_MUSIC;
  else if (wyrm_room_ && wyrm_beaten) music = scylla::CAVERN_MUSIC;
}

int ScyllaFight::passage_top() const {
  const int top = scylla::REST - level;
  return top < 0x18 ? 0 : top;
}
int ScyllaFight::pit_top() const { return level < 0xC0 ? 0xF0 : 0x1A8 - level; }

std::vector<WaterArea> ScyllaFight::water() const {
  std::vector<WaterArea> out;
  for (size_t i = 0; i < kPools.size() && kPools.loaded(); ++i) {
    const Pool& p = kPools[i];
    out.push_back({p.left, p.width, 0, i ? pit_top() : passage_top(), p.bottom, 7, 7, 0});
  }
  return out;
}

namespace {
constexpr int kFirstSurface = 22, kFirstTint = 27;  // the passage's rows; the two pits' follow
constexpr int kPitBrim = 0xE8;                      // no lower than this is a pit drawn
}  // namespace

int ScyllaFight::surface_y(int row, int y) const {
  if (!stirred || row < kFirstSurface || row > kFirstSurface + 2) return y;
  return row == kFirstSurface ? passage_top() : std::min(kPitBrim, pit_top());
}
int ScyllaFight::tint_y(int row, int y) const {
  if (!stirred || row < kFirstTint || row > kFirstTint + 2) return y;
  return row == kFirstTint ? passage_top() : std::min(kPitBrim, pit_top()) + 1;
}

uint32_t ScyllaFight::hash() const {
  return flags | gates << 8 | uint32_t(level) << 16 | uint32_t(tide_) << 24 | uint32_t(boss_beaten) << 27 |
         uint32_t(wyrm_beaten) << 28 | uint32_t(wait_ & 7) << 29;
}

}  // namespace rq
