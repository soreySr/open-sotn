// The Hippogryph's fight (hippogryph.h). Our own implementation of the rules
// of the original's src/boss/bo5 (e_hippogryph.c, e_rbo3door.c); every
// number it stores as data is a hip.* game table read from the disc.
#include "requiem/hippogryph.h"

#include <algorithm>
#include <cstdlib>

#include "requiem/anim_pairs.h"
#include "requiem/collision.h"
#include "requiem/enemy.h"
#include "requiem/game_tables.h"
#include "requiem/room.h"
#include "requiem/sfx_ids.h"
#include "requiem/trig.h"

namespace rq {
namespace {

constexpr int OVL = 0x8000;
constexpr int BOSS_ID = 0x12C, EGG_ID = 0x12D;

// Its poses (duration, picture pairs).
const GameTable<uint8_t> kSpit("hip.spit", 32);
const GameTable<uint8_t> kRun("hip.run", 12);
const GameTable<uint8_t> kFlap("hip.flap", 20);
const GameTable<uint8_t> kHover("hip.hover", 20);
const GameTable<uint8_t> kBreath("hip.fire_breath", 44);
const GameTable<uint8_t> kGlide("hip.glide", 8);
const GameTable<uint8_t> kTakeoff("hip.takeoff", 24);
const GameTable<uint8_t> kTakeoffEnd("hip.takeoff_end", 40);
const GameTable<uint8_t> kCharge("hip.charge", 32);
const GameTable<uint8_t> kIdle("hip.idle", 12);
const GameTable<uint8_t> kKnockback("hip.knockback", 16);
const GameTable<uint8_t> kDive("hip.dive", 12);
const GameTable<uint8_t> kDiveLand("hip.dive_land", 12);
const GameTable<uint8_t> kLand("hip.land", 28);
const GameTable<uint8_t> kSwoopLand("hip.swoop_land", 32);
const GameTable<uint8_t> kLayEggs("hip.lay_eggs", 44);
const GameTable<uint8_t> kDeadFade("hip.dead_fade", 24);
const GameTable<uint8_t> kEggIdle("hip.egg_idle", 8);
const GameTable<uint8_t> kEggFly("hip.egg_fly", 8);
const GameTable<uint8_t> kFireGrow("hip.fire_grow", 12);
const GameTable<uint8_t> kFireFade("hip.fire_fade", 12);
const GameTable<uint8_t> kFireSpark("hip.fire_spark", 20);
const GameTable<uint8_t> kFeatherFall("hip.feather_fall", 28);
const GameTable<uint8_t> kFeatherSway("hip.feather_sway", 12);
// Its death's rays (31 of them, their growth a frame) and sparks (eight speeds).
const GameTable<int32_t> kRays("hip.rays", 64);
const GameTable<int32_t> kSparkSpeeds("hip.particles", 8);
// Floor sensors: its own, an egg's, a feather's.
const GameTable<int16_t> kFeet("hip.feet", 8);
const GameTable<int16_t> kEggFeet("hip.egg_feet", 8);
const GameTable<int16_t> kFeatherFeet("hip.feather_feet", 8);
// The points it feels for the floor below and ahead.
const GameTable<int16_t> kGroundProbe("hip.ground_probe", 4);
const GameTable<int16_t> kFrontProbe("hip.front_probe", 4);
// What it does next on landing, by (random & 7) + 4 past 80 px + 4 past 128 px.
const GameTable<uint8_t> kAttacks("hip.attacks", 16);
// By picture: which shape its second box takes (0 none).
const GameTable<uint8_t> kPartShape("hip.part_frames", 104);

// Its steps (odd ones it is knocked back from when struck).
enum : int {
  SETUP, WATCH, SPIT = 3, TAKEOFF, FLY = 6, DESCEND = 8, CHOOSE = 10, BREATHE = 12, RUN = 13,
  CHARGE = 16, LAY = 20, SWOOP = 22, KNOCKED = 32, DYING = 34, DEAD = 36,
};

int px(const Enemy& e) { return fx_floor(e.x); }
int py(const Enemy& e) { return fx_floor(e.y); }
bool play(Enemy& e, const uint8_t* pairs) { return play_pairs(e.pose, e.pose_timer, e.frame, pairs) != 0; }
void restart(Enemy& e) { e.pose = e.pose_timer = 0; }
// A new step: its pose from the start, its note (e.sub) cleared.
void step_to(Enemy& e, int step) {
  restart(e);
  e.sub = 0;
  e.step = step;
  e.step_s = 0;
}
void emit(EnemyContext& c, const Enemy& n) { if (c.spawned) c.spawned->push_back(n); }
void noise(EnemyContext& c, const Enemy& e, int id) { c.sfx_at(id, px(e) - c.cam_x, py(e) - c.cam_y); }
uint32_t fight(const EnemyContext& c) { return c.hip_fight ? *c.hip_fight : 0; }
void raise(EnemyContext& c, uint32_t bit) { if (c.hip_fight) *c.hip_fight |= bit; }
// flip is the original's facingLeft: true when it faces right.
void face(Enemy& e, const EnemyContext& c) { e.flip = px(e) <= c.player_x; }
fx ahead(const Enemy& e, fx v) { return e.flip ? v : -v; }
int gap(const Enemy& e, const EnemyContext& c) { return std::abs(px(e) - c.player_x); }
void travel(Enemy& e) { e.x += e.vx; e.y += e.vy; }
bool solid_at(const EnemyContext& c, int x, int y) {
  if (!c.room || x < 0 || y < 0 || x >= c.room->pixel_width() || y >= c.room->pixel_height()) return false;
  return classify(*c.room, x, y).effects & fx_bits::SOLID;
}
// A probe point (x toward where it faces, y down) on solid ground.
bool feels(const Enemy& e, const EnemyContext& c, const GameTable<int16_t>& probe) {
  return solid_at(c, px(e) + (e.flip ? probe[0] : -probe[0]), py(e) + probe[1]);
}
// Falls onto the floor (the gallery's is never below y 183): true once on it.
bool settle(Enemy& e, const EnemyContext& c) {
  if (enemy_land(e, c, kFeet.data()) & 1) return true;
  if (py(e) <= 183) return false;
  e.y = fx_from_int(183);
  e.vx = e.vy = 0;
  return true;
}
bool wing_beat(const Enemy& e) { return e.pose == 1 && e.pose_timer == 0; }

// A loose feather about it, `dy` px up or down: half of them sway as they
// fall, starting out to one side.
Enemy feather(const Enemy& from, EnemyContext& c, int dy) {
  const int sx = (c.rnd() & 0x3F) - 0x20;
  const int sy = (c.rnd() & 0x3F) - 0x20 + dy;
  const bool nearer = c.rnd() & 1;
  const bool sways = c.rnd() & 1;
  const bool leftward = sways && (c.rnd() & 1);
  Enemy f;
  f.kind = EnemyKind::HipFeather;
  f.anim_set = from.anim_set;
  f.palette = from.palette;
  f.z = from.z + (nearer ? 1 : 0);
  f.hitbox_state = 0;
  f.half_w = f.half_h = 0;
  f.flags = eflag::DESTROY_OFF | eflag::DESTROY_BARELY_OFF;
  f.x = from.x + fx_from_int(sx);
  f.y = from.y + fx_from_int(sy);
  f.vy = -FX(0.25);
  f.params = sways ? 1 : 0;
  if (sways) {
    f.vx = leftward ? -FX(0.8125) : FX(0.8125);
    f.spin = leftward ? 0xD00 : -0xD00;
  }
  f.step = 1;
  return f;
}
// `n` of them; each one swept off in a swoop slows it a little.
void shed(Enemy& e, EnemyContext& c, int n, int dy) {
  const fx drag = e.step == SWOOP ? ahead(e, FX(0.25)) : 0;
  while (n-- > 0) {
    emit(c, feather(e, c, dy));
    e.vx += drag;
  }
}

// One puff of fire from its beak.
void breathe_out(Enemy& e, EnemyContext& c, int kind) {
  Enemy f;
  if (c.defs)
    if (const auto d = c.defs->find("hippogryph_fire"); d != c.defs->end()) f = make_enemy(d->second, 0, 0);
  f.kind = EnemyKind::HipFire;
  f.flip = e.flip;
  f.z = e.z;
  f.x = e.x + fx_from_int(e.flip ? 0x1D : -0x1D);
  f.y = e.y - fx_from_int(2);
  f.params = kind;
  f.step = 0;
  f.flags = eflag::DESTROY_OFF;
  emit(c, f);
}

// Its body's box by picture: upright for the fire's poses and the rearing
// ones, else long and low.
void fit(Enemy& e) {
  const int f = e.frame;
  const bool breathing = f >= 14 && f < 25, rearing = f >= 58 && f < 64;
  e.half_w = breathing || rearing ? 6 : 0x14;
  e.half_h = breathing || rearing ? 0x14 : 8;
  e.off_back = breathing ? 8 : 0;
  e.off_y = breathing || rearing ? -8 : -2;
}

// ---- dying: it drops, bursts in feathers, two beams spread from it, then
// rays and sparks, and it fades. e.path keeps the beams' ends (0, 1), the
// rays' lengths (2..32) and the sparks (33 on, six numbers each).
constexpr int RAYS = 31, SPARKS = 80, RAY_AT = 2, SPARK_AT = RAY_AT + RAYS;

void start_sparks(Enemy& e, EnemyContext& c) {
  e.path.assign(size_t(SPARK_AT + SPARKS * 6), 0);
  for (int k = 0; k < SPARKS; ++k) {
    int* s = &e.path[size_t(SPARK_AT + k * 6)];
    const int speed = kSparkSpeeds[size_t(c.rnd() & 7)];
    const int turn = (c.rnd() & 0xF) << 8;
    s[0] = e.x;
    s[1] = e.y;
    s[2] = int((int64_t(speed) * isin(turn)) >> 12);
    s[3] = int((int64_t(speed) * icos(turn)) >> 12);
    s[4] = c.rnd() & 0x17;  // frames before it sets off
    s[5] = 0;               // frames since
  }
}
void move_sparks(Enemy& e) {
  for (int k = 0; k < SPARKS; ++k) {
    int* s = &e.path[size_t(SPARK_AT + k * 6)];
    if (s[4] > 0) { --s[4]; continue; }
    s[0] += s[2];
    s[1] += s[3];
    ++s[5];
  }
}

void die(Enemy& e, EnemyContext& c) {
  switch (e.step_s) {
    case 0: {
      raise(c, hip_fight::DOWN);
      e.vy = 0;
      const int x = px(e);
      if (x < 0x38) e.vx = FX(0.5);
      if (x < 0x1D8) e.vx = -FX(0.5);  // as the original: nearly always back
      e.step_s = 1;
    }
      [[fallthrough]];
    case 1:
      travel(e);
      e.vy += FX(0.25);
      if (py(e) > 0x80) e.step_s = 2;
      break;
    case 2:
      if (settle(e, c) || py(e) > 0xB7) {
        if (py(e) > 0xB7) {
          e.y = fx_from_int(0xB7);
          e.vx = e.vy = 0;
        }
        shed(e, c, 0x16, -0x20);
        e.step_s = 3;
      }
      break;
    case 3:
      e.path.assign(size_t(RAY_AT), 0);
      e.z = e.anchor - 8;
      e.step_s = 4;
      break;
    case 4:
      // Two beams out along the floor, then back in.
      e.timer += 6;
      e.path[0] += e.timer > 0x80 ? -8 : 6;
      e.path[1] -= e.timer > 0x80 ? -8 : 6;
      if (e.timer > 0xF0) {
        e.path.clear();
        e.timer = 0;
        e.step_s = 5;
      }
      break;
    case 5:
      start_sparks(e, c);
      e.alpha = 0;
      e.step_s = 6;
      break;
    case 6:
      play(e, kDeadFade.data());
      move_sparks(e);
      if (e.timer < 0xC)
        for (int k = 0; k < RAYS; ++k) e.path[size_t(RAY_AT + k)] += kRays[size_t(k)];
      if (e.timer++ > 0x30) {
        e.blend = 3;
        e.opacity = 0x80;
        e.step_s = 7;
      }
      if (!(c.timer & 7)) noise(c, e, sfx::GUARD_TINK);
      break;
    case 7:
      move_sparks(e);
      ++e.alpha;  // the rays dim
      e.opacity -= 4;
      if (e.opacity > 0xE0 || e.opacity < 0) e.opacity = 0;
      if (!(c.timer & 7)) noise(c, e, sfx::GUARD_TINK);
      if (e.timer++ > 0x4D) {
        e.timer = 0;
        e.path.clear();
        e.step_s = 8;
      }
      break;
    case 8:
      raise(c, hip_fight::PRIZE);
      e.frame = 0;
      e.step_s = 9;
      break;
    default:
      break;
  }
}

// ---- the boss.
void update_boss(Enemy& e, EnemyContext& c) {
  // Struck while watching, rearing to spit or running: knocked back and up.
  if ((e.hit_flags & 3) && (e.step & 1)) {
    e.vx = ahead(e, -FX(1.5));
    e.vy = -FX(4);
    step_to(e, KNOCKED);
  }
  if (e.defeated && e.step < DYING) {
    e.hitbox_state = 0;
    e.vx &= 0xFFFF;
    e.vy &= 0xFFFF;
    e.timer = 0;
    e.frame = 0x6E;
    step_to(e, DEAD);
  }
  switch (e.step) {
    case SETUP: {
      const auto* in = c.init_for(BOSS_ID);
      e.anim_set = in ? in->at(0) : OVL | 3;
      e.palette = in ? in->at(3) : 0x200;
      e.anchor = e.z;
      e.z = 0x95;  // just before Alucard
      face(e, c);
      e.sub = 1;
      e.step = WATCH;
      break;
    }
    case WATCH:
      e.hitbox_state = 0;
      play(e, kIdle.data());
      if (e.sub && gap(e, c) < 128) {
        step_to(e, SPIT);
        raise(c, hip_fight::ON);
        e.hitbox_state = 3;
        Enemy part;
        part.kind = EnemyKind::HipPart;
        part.tag = e.tag;
        part.x = e.x;
        part.y = e.y;
        part.hp = part.max_hp = 0x7FFE;
        part.hitbox_state = 2;
        part.anim_set = e.anim_set;  // nothing of its own to show
        part.frame = 0;
        part.half_w = part.half_h = 0;
        part.flags = 0x400000;  // FLAG_SUPPRESS_STUN
        emit(c, part);
      }
      break;
    case SPIT:
      if (!play(e, kSpit.data())) step_to(e, TAKEOFF);
      break;
    case TAKEOFF:
      if (e.step_s == 0) {
        if (!play(e, kTakeoff.data())) {
          e.frame = 0x31;
          e.vy = -FX(5);
          e.timer = 4;
          e.sub = 0;
          e.step_s = 1;
        }
        // The leap: a few feathers, and it springs forward.
        if (e.frame == 0x29 && !e.sub) {
          shed(e, c, 4, 0);
          e.sub = 1;
          e.vx = ahead(e, FX(0.375));
          e.y -= fx_from_int(4);
        }
        if (e.sub) {
          travel(e);
          if (e.frame == 0x2A || e.frame == 0x2B) e.vy -= FX(0.375);
        }
      } else if (e.step_s == 1) {
        travel(e);
        e.vy += FX(0.1171875);
        if (--e.timer == 0) {
          e.pose = 0;
          e.step_s = 2;
        }
      } else {
        travel(e);
        e.vy += FX(0.125);
        if (!play(e, kTakeoffEnd.data())) step_to(e, FLY);
        break;
      }
      if (py(e) < 0x72) {  // high enough: on up into the wingbeats
        e.frame = 0x31;
        e.vy = -FX(4.5);
        e.sub = 0;
        e.step_s = 2;
      }
      break;
    case FLY: {
      if (e.step_s == 0) {
        e.timer = 0x50;
        e.vx = ahead(e, FX(1.75));
        e.vy = 0;
        e.step_s = 1;
      }
      travel(e);
      play(e, kFlap.data());
      if (wing_beat(e)) noise(c, e, sfx::HIPPOGRYPH_WING_FLAP);
      e.vy += (e.frame == 6 || e.frame == 7) ? -FX(0.15625) : FX(0.0546875);
      if (--e.timer) break;
      // How far it has come from the end it set out from.
      const int from = e.vx < 0 ? 0x200 - px(e) : px(e);
      if (gap(e, c) > 80 && from < 0x90) {
        e.vx = e.vy = 0;
        step_to(e, SWOOP);
      } else if (from < 0x180) {
        step_to(e, DESCEND);
      } else {
        face(e, c);
        step_to(e, FLY);
      }
      break;
    }
    case DESCEND:
      switch (e.step_s) {
        case 0:
          e.vx = ahead(e, FX(0.5));
          e.vy = FX(3.5);
          e.step_s = 1;
          [[fallthrough]];
        case 1:
          if (!play(e, kDive.data())) {
            restart(e);
            e.step_s = 2;
          }
          travel(e);
          if (py(e) > 0x88) {
            restart(e);
            e.step_s = 2;
          }
          break;
        case 2:
          play(e, kDiveLand.data());
          travel(e);
          if (feels(e, c, kGroundProbe)) {
            restart(e);
            e.sub = 0;
            e.step_s = 3;
          }
          break;
        default:
          if (settle(e, c)) e.sub = 1;
          e.vy = std::max(e.vy - FX(0.484375), FX(0.5));
          if (!play(e, kLand.data()) && e.sub) step_to(e, CHOOSE);
          break;
      }
      break;
    case CHOOSE: {
      face(e, c);
      int pick = c.rnd() & 7;
      const int d = gap(e, c);
      if (d > 80) pick += 4;
      if (d > 128) pick += 4;
      step_to(e, kAttacks[size_t(pick)]);
      break;
    }
    case BREATHE:
      if (e.step_s == 0) {
        if (!play(e, kBreath.data())) {
          e.step_s = 1;
          e.timer = 0x40;
          noise(c, e, sfx::HIPPOGRYPH_FIRE_ATTACK);
        }
        if (e.pose == 4 && e.pose_timer == 0) noise(c, e, sfx::ELECTRICITY);
        break;
      }
      // Every other frame two puffs, upper and lower in turn.
      if (e.timer & 1) {
        breathe_out(e, c, e.sub);
        breathe_out(e, c, 2 + e.sub);
        e.sub ^= 1;
      }
      if (--e.timer == 0) step_to(e, CHOOSE);
      break;
    case RUN: {
      if (!e.sub) {
        e.sub = 1;
        e.timer = 0x80;
        e.vx = ahead(e, FX(1.25));
        e.vy = 0;
      }
      travel(e);
      play(e, kRun.data());
      // It gallops: a stomp and a lurch as it lands, a push as it springs.
      if (e.frame == 5) {
        if (e.pose_timer == 0) noise(c, e, sfx::STOMP_HARD_A);
        e.vx -= ahead(e, FX(0.109375));
      }
      if (e.frame == 1) e.vx += ahead(e, FX(0.109375));
      const int x = px(e);
      if (e.flip ? x > 0x180 : x < 0x80) {
        e.flip = !e.flip;
        e.vx = ahead(e, FX(1.25));
        restart(e);
      }
      if (!feels(e, c, kFrontProbe)) {
        face(e, c);
        step_to(e, TAKEOFF);
      }
      if (--e.timer == 0) step_to(e, CHOOSE);
      break;
    }
    case CHARGE:
      if (e.step_s == 0) {
        if (!play(e, kCharge.data())) {
          shed(e, c, 4, 0);
          e.timer = 0x40;
          e.vx = ahead(e, FX(4.5));
          e.vy = 0;
          restart(e);
          e.frame = 0x21;
          e.step_s = 1;
        }
      } else if (e.step_s == 1) {
        if (e.timer < 0x20) play(e, kGlide.data());  // its count never runs, as the original's
        travel(e);
        e.vy -= FX(1.0 / 16);
        if (py(e) < 0x48) e.step_s = 2;
      } else {
        face(e, c);
        step_to(e, FLY);
      }
      break;
    case LAY:
      if (!play(e, kLayEggs.data())) {
        e.sub = 0;
        face(e, c);
        step_to(e, TAKEOFF);
      }
      if (e.frame == 0x4D && !e.sub) {
        e.sub = 1;
        const int eggs = (c.rnd() & 1) + 2;
        for (int k = 0; k < eggs; ++k) {
          Enemy g;
          if (c.defs)
            if (const auto d = c.defs->find("hippogryph_egg"); d != c.defs->end()) g = make_enemy(d->second, 0, 0);
          g.kind = EnemyKind::HipEgg;
          g.x = e.x + fx_from_int(e.flip ? -0x10 : 0x10);
          g.y = e.y;
          g.z = e.z;
          g.vx = e.flip ? FX(0.5) - k * FX(0.5) : k * FX(0.5) - FX(0.5);
          g.timer = (c.rnd() & 0x1F) + 0xC0;
          g.step = 0;
          emit(c, g);
        }
      }
      break;
    case SWOOP:
      if (e.step_s == 0) {
        face(e, c);
        if (!play(e, kHover.data())) ++e.sub;
        if (wing_beat(e)) noise(c, e, sfx::HIPPOGRYPH_WING_FLAP);
        travel(e);
        e.vy += (e.frame == 6 || e.frame == 7) ? -FX(0.15625) : FX(1.0 / 16);
        if (e.sub > 1) {  // two hovers, then down at him
          e.sub = 0;
          restart(e);
          e.step_s = 1;
          e.vx = ahead(e, FX(4));
          e.vy = FX(4.5);
        }
      } else if (e.step_s == 1) {
        travel(e);
        play(e, kGlide.data());
        e.vy = std::max(e.vy - FX(0.09375), FX(0.5));
        if (feels(e, c, kGroundProbe)) {
          restart(e);
          e.sub = 0;
          e.step_s = 2;
        }
      } else {
        e.vy -= FX(0.21875);
        if (settle(e, c)) e.sub = 1;
        e.vx -= ahead(e, FX(1.0 / 16));
        if (e.frame == 0x5E) shed(e, c, 2, -2);
        if (!play(e, kSwoopLand.data()) && e.sub) step_to(e, CHOOSE);
      }
      break;
    case KNOCKED:
      play(e, kKnockback.data());
      if (settle(e, c)) {
        e.frame = 0x50;
        step_to(e, CHOOSE);
      }
      break;
    case DEAD:
      die(e, c);
      break;
    default:
      break;
  }
  if (e.step != DEAD) fit(e);
}

// Its second box: shaped by the boss's picture, it takes hits for it.
void update_part(Enemy& e, EnemyContext& c) {
  const Enemy* boss = nullptr;
  if (c.everyone)
    for (const Enemy& o : *c.everyone)
      if (!o.gone && o.kind == EnemyKind::Hippogryph && o.tag == e.tag) boss = &o;
  if (!boss || boss->defeated) {
    e.gone = true;
    return;
  }
  // [across, down, half width, half height] by shape.
  static constexpr int kShapes[7][4] = {{0, 0, 0, 0},     {8, -24, 20, 18}, {12, -8, 18, 8},  {-2, 24, 8, 18},
                                        {6, 10, 16, 10},  {16, -32, 22, 22}, {2, -32, 12, 24}};
  const int frame = boss->frame > 0x67 ? 0 : boss->frame;
  const auto& s = kShapes[std::min<int>(kPartShape[size_t(frame)], 6)];
  e.off_back = s[0];
  e.off_y = s[1];
  e.half_w = s[2];
  e.half_h = s[3];
  e.flip = boss->flip;
  e.x = boss->x;
  e.y = boss->y;
}

// A puff of fire: it swells and fades as it flies, and slows; the burning
// ones throw sparks.
void light_fire(Enemy& e) {
  const bool twin = e.params >= 2;
  if (e.params != 3) e.hitbox_state = 0;  // only the lower twin burns
  e.anim_set = 2;
  e.palette = 0;
  e.frame = 1;
  e.blend = 3;
  e.rotate = 0xE00;  // 315 degrees
  e.scale_x = e.scale_y = 0x20;
  e.opacity = twin ? 0x7C : 0x80;
  e.vx = ahead(e, FX(4.40625));
  if (twin) e.vy = 0;
  else e.vy = e.params == 1 ? FX(0.1875) : -FX(0.375);
}
Enemy spark_from(const Enemy& fire) {
  Enemy s;
  s.kind = EnemyKind::HipSpark;
  s.hitbox_state = 0;
  s.half_w = s.half_h = 0;
  s.flags = eflag::DESTROY_OFF;
  s.x = fire.x;
  s.y = fire.y;
  s.z = fire.z;
  s.flip = fire.flip;
  s.params = fire.params;
  s.scale_x = s.scale_y = fire.scale_x;
  return s;
}
void update_fire(Enemy& e, EnemyContext& c) {
  if (fight(c) & hip_fight::DOWN) {
    e.gone = true;
    return;
  }
  if (e.step == 0) {
    light_fire(e);
    e.step = 1;
    return;
  }
  travel(e);
  if (e.step == 2) {
    if (!play(e, kFireFade.data())) e.gone = true;
    return;
  }
  play(e, kFireGrow.data());
  e.vy -= FX(0.078125);
  e.opacity -= 5;
  e.scale_y = e.scale_x += 0x18;
  if (e.scale_x > 0xF0) {
    e.vx /= 4;
    restart(e);
    e.step = 2;
  }
  // The burning twin throws one half the time, the upper puff seven times in eight.
  bool throws = false;
  if (e.params == 3) throws = c.rnd() & 1;
  else if (e.params == 0) throws = (c.rnd() & 7) != 0;
  if (throws) emit(c, spark_from(e));
}

void update_spark(Enemy& e) {
  if (e.step == 0) {
    e.anim_set = 2;
    e.palette = 0;
    e.frame = 1;
    e.blend = 3;
    e.opacity = 0x80;
    e.vx = ahead(e, FX(1));
    e.vy = e.params ? FX(0.5) : -FX(1);
    e.step = 1;
    return;
  }
  travel(e);
  e.vx -= ahead(e, FX(0.125));
  e.vy -= FX(0.0625);
  e.rotate = (e.rotate + (e.params ? -64 : 64)) & 0xFFF;
  e.scale_x -= 0xA;
  e.opacity = std::max(0, e.opacity - 6);
  if (!play(e, kFireSpark.data())) e.gone = true;
}

// An egg: it drops, rocks as it is about to hatch, and a bird bursts out
// and flies off at Alucard, rising.
void lay_down(Enemy& e, EnemyContext& c) {
  const auto* in = c.init_for(EGG_ID);
  e.anim_set = in ? in->at(0) : OVL | 3;
  e.frame = in ? in->at(1) : 0x68;
  e.palette = in ? in->at(3) : 0x200;
  e.hitbox_state = 2;
  e.rotate = (((c.rnd() & 3) << 9) - 0x300) & 0xFFF;
  e.spin = 1;
}
void hatch(Enemy& e, EnemyContext& c) {
  emit(c, make_explosion(px(e), py(e), 0, e.z));
  e.flip = px(e) > c.player_x;
  e.vx = e.flip ? -FX(2.5) : FX(2.5);
  e.vy = -FX(0.25);
  e.rotate = 0;
  e.hitbox_state = 3;
  e.flags |= eflag::DESTROY_OFF;  // gone once well off screen
  restart(e);
  noise(c, e, sfx::NO1_BIRD_CYCLE);
}
void update_egg(Enemy& e, EnemyContext& c) {
  if ((fight(c) & hip_fight::DOWN) || e.defeated) {
    emit(c, make_explosion(px(e), py(e), 0, e.z));
    e.gone = true;
    return;
  }
  if (e.step == 0) {
    lay_down(e, c);
    e.step = 1;
    return;
  }
  if (e.step == 3) {  // a bird
    play(e, kEggFly.data());
    travel(e);
    e.vy -= FX(0.0390625);
    return;
  }
  // Falling (step 1) until it lands (step 2); its count runs all the while.
  if (e.step == 1 && (enemy_land(e, c, kEggFeet.data()) & 1)) e.step = 2;
  if (e.timer > 0) {
    const bool rocking = e.timer < 8;
    --e.timer;
    if (rocking) {
      e.rotate = (e.rotate + (e.spin << 9)) & 0xFFF;
      e.spin = -e.spin;
    }
    return;
  }
  if (play(e, kEggIdle.data())) return;
  hatch(e, c);
  e.step = 3;
}

void update_feather(Enemy& e, EnemyContext& c) {
  if (e.params) {
    play(e, kFeatherSway.data());
    e.vx += e.spin;
    if (e.vx < -FX(0.8125) || e.vx > FX(0.8125)) e.spin = -e.spin;
  } else {
    play(e, kFeatherFall.data());
  }
  e.vy -= FX(0.21875);
  if (enemy_land(e, c, kFeatherFeet.data()) & 1) e.gone = true;
}

// A gargoyle gate: once the fight is on, its tongue drops (and the block
// below rises) across the way, and the column of tiles there turns solid;
// once it is over the tiles clear and both go back.
void update_gate(Enemy& e, EnemyContext& c) {
  const bool block = e.params & 2;
  const bool right = e.params & 1;
  const std::string tiles = right ? "hip_gate_1" : "hip_gate_0";
  const bool on = fight(c) & hip_fight::ON;
  switch (e.step) {
    case 0:
      e.anim_set = OVL | 1;
      e.palette = 0;
      e.z = 0x5C;
      e.hitbox_state = 0;
      e.half_w = e.half_h = 0;
      e.frame = block ? 14 : right ? 13 : 12;
      e.step = 1;
      break;
    case 1:
      if (!on) break;
      if (!block && c.tile_swaps) c.tile_swaps->push_back(tiles);
      e.step = 2;
      break;
    case 2:
      e.y += block ? -FX(1.125) : FX(1.125);
      if (block ? e.y < FX(129) : e.y > FX(70)) {
        e.y = block ? FX(129) : FX(70);
        e.step = 3;
      }
      break;
    case 3:
      if (on) break;
      if (!block && c.tile_swaps) c.tile_swaps->push_back(tiles + "_open");
      e.step = 4;
      break;
    case 4:
      e.y += block ? FX(0.75) : -FX(0.75);
      if (block ? py(e) > 160 : py(e) < 32) {
        e.y = fx_from_int(block ? 160 : 32);
        e.step = 5;
      }
      break;
    default:
      break;
  }
}

}  // namespace

void update_hippogryph_entity(Enemy& e, EnemyContext& c) {
  using Fn = void (*)(Enemy&, EnemyContext&);
  static constexpr struct { EnemyKind kind; Fn fn; } kParts[] = {
      {EnemyKind::Hippogryph, update_boss},
      {EnemyKind::HipPart, update_part},
      {EnemyKind::HipFire, update_fire},
      {EnemyKind::HipSpark, [](Enemy& x, EnemyContext&) { update_spark(x); }},
      {EnemyKind::HipEgg, update_egg},
      {EnemyKind::HipFeather, update_feather},
      {EnemyKind::HipGate, update_gate},
  };
  for (const auto& p : kParts)
    if (p.kind == e.kind) return p.fn(e, c);
}

}  // namespace rq
