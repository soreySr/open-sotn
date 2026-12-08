// Karasuman's fight (karasuman.h): the controller, the boss, his feathers,
// orbs and ravens, and the doors. Behaviour as the original's (decomp:
// src/st/nz1/bossfight.c, e_karasuman.c); every number it reads from the
// disc is a kara.* game table.
#include "requiem/karasuman.h"

#include <algorithm>
#include <cstdlib>
#include <string>
#include "requiem/anim_pairs.h"
#include "requiem/enemy.h"
#include "requiem/game_tables.h"
#include "requiem/sfx_ids.h"
#include "requiem/trig.h"

namespace rq {

// ---------------------------------------------------------------------------
// The controller (EntityBossFightManager): the fight starts as soon as he
// is placed; the doors slide in and the boss music starts. Once he is down
// the music stops; once he has burned away the doors open, the prize drops
// and the stage's music comes back.

void KarasumanFight::start() {
  *this = KarasumanFight{};
  active = true;
}

void KarasumanFight::update() {
  using namespace kara_fight;
  doors_due = prize_due = false;
  switch (step) {
    case 0:
      flags |= ON;
      step = 1;
      break;
    case 1:
      doors_due = true;
      flags |= LOCKED;
      music = BOSS_MUSIC;
      step = 2;
      break;
    case 2:
      if (!(flags & DOWN)) break;
      music = 0;
      won = true;
      step = 3;
      break;
    case 3:
      if (!(flags & GONE)) break;
      prize_due = true;
      flags &= ~LOCKED;
      music = -1;
      step = 4;
      break;
  }
}

namespace {

constexpr int OVL = 0x8000;
constexpr int BOSS_ID = 0x118, FEATHER_ID = 0x119, ORB_ID = 0x11A, RAVEN_ID = 0x11B;

const GameTable<int16_t> kFeet("kara.feet", 8);
const GameTable<uint8_t> kBreathe("kara.breathe", 6);
const GameTable<uint8_t> kUnfurl("kara.unfurl", 22);
const GameTable<uint8_t> kCrouch("kara.crouch", 10);
const GameTable<uint8_t> kRise("kara.rise", 8);
const GameTable<uint8_t> kFlap("kara.flap", 16);
const GameTable<uint8_t> kFold("kara.fold", 6);
const GameTable<uint8_t> kLand("kara.land", 10);
const GameTable<uint8_t> kFan("kara.fan", 10);
const GameTable<uint8_t> kFanDone("kara.fan_done", 6);
const GameTable<uint8_t> kOrbsReady("kara.orbs_ready", 8);
const GameTable<uint8_t> kOrbsGlow("kara.orbs_glow", 8);
const GameTable<uint8_t> kOrbsLoose("kara.orbs_loose", 14);
const GameTable<uint8_t> kOrbSpin("kara.orb_spin", 42);
const GameTable<uint8_t> kCallRavens("kara.call_ravens", 12);
const GameTable<uint8_t> kSettle("kara.settle", 6);
const GameTable<uint8_t> kSendRavens("kara.send_ravens", 12);
const GameTable<uint8_t> kRavensSent("kara.ravens_sent", 8);
const GameTable<uint8_t> kRavenFlap("kara.raven_flap", 14);
const GameTable<uint8_t> kFlinch("kara.flinch", 14);
const GameTable<uint8_t> kFall("kara.fall", 6);
const GameTable<int8_t> kBoxes("kara.boxes", 60);
const GameTable<uint8_t> kBoxOf("kara.box_of", 64);

// ---- small helpers ----
int px(const Enemy& e) { return fx_floor(e.x); }
int py(const Enemy& e) { return fx_floor(e.y); }
void put_x(Enemy& e, int x) { e.x = fx_from_int(x) | (e.x & 0xFFFF); }
void put_y(Enemy& e, int y) { e.y = fx_from_int(y) | (e.y & 0xFFFF); }
void step_to(Enemy& e, int step) { e.step = step; e.step_s = 0; e.pose = 0; e.pose_timer = 0; }
void sub_to(Enemy& e, int step_s) { e.step_s = step_s; e.pose = 0; e.pose_timer = 0; }
int play(Enemy& e, const uint8_t* pairs) { return play_pairs(e.pose, e.pose_timer, e.frame, pairs); }
void travel(Enemy& e) { e.x += e.vx; e.y += e.vy; }
void emit(EnemyContext& c, const Enemy& n) { if (c.spawned) c.spawned->push_back(n); }
void noise(EnemyContext& c, const Enemy& e, int id) { c.sfx_at(id, px(e) - c.cam_x, py(e) - c.cam_y); }
uint32_t fight(const EnemyContext& c) { return c.kara_fight ? *c.kara_fight : 0; }
void raise_flag(EnemyContext& c, uint32_t bit) { if (c.kara_fight) *c.kara_fight |= bit; }
// The way he turns to face Alucard (flip: facing right), and whether he is
// to Alucard's right.
bool facing_him(const Enemy& e, const EnemyContext& c) { return px(e) <= c.player_x; }
bool right_of_him(const Enemy& e, const EnemyContext& c) { return px(e) > c.player_x; }
int angle_to(const Enemy& e, int x, int y) { return iatan2(y - py(e), x - px(e)); }
// Turns `from` toward `to` (4096ths of a turn) by at most `most`.
int turn_toward(int from, int to, int most) {
  const int d = ((to - from + 0x800) & 0xFFF) - 0x800;
  if (d > most) return (from + most) & 0xFFF;
  if (d < -most) return (from - most) & 0xFFF;
  return to & 0xFFF;
}

void dress(Enemy& e, const EnemyContext& c, int id, int fallback_set) {
  const auto* in = c.init_for(id);
  e.anim_set = in ? in->at(0) : fallback_set;
  e.palette = in ? in->at(3) : 0;
  e.frame = in ? in->at(1) : 0;
}
// Another entity where `from` is, sharing its tag and pictures.
Enemy spawn_from(const Enemy& from, EnemyKind kind) {
  Enemy n;
  n.kind = kind;
  n.x = from.x;
  n.y = from.y;
  n.flip = from.flip;
  n.z = from.z;
  n.tag = from.tag;
  n.anim_set = from.anim_set;
  n.palette = from.palette;
  n.hitbox_state = 0;
  n.half_w = n.half_h = 0;
  n.flags = eflag::DESTROY_OFF;
  return n;
}
// An attack with the stats of the definition `name` (its hitbox, attack and
// toughness), where `from` is.
Enemy attack_from(const EnemyContext& c, const Enemy& from, EnemyKind kind, const char* name) {
  Enemy n = spawn_from(from, kind);
  if (!c.defs) return n;
  const auto d = c.defs->find(name);
  if (d == c.defs->end()) return n;
  Enemy s = make_enemy(d->second, px(from), py(from));
  s.kind = kind;
  s.x = from.x;
  s.y = from.y;
  s.flip = from.flip;
  s.z = from.z;
  s.tag = from.tag;
  s.anim_set = from.anim_set;
  s.palette = from.palette;
  return s;
}
void explode(EnemyContext& c, const Enemy& at, int kind) {
  Enemy x = spawn_from(at, EnemyKind::Explosion);
  x.anim_set = 0;
  x.palette = 0;
  x.params = kind;
  emit(c, x);
}
Enemy* boss_of(EnemyContext& c, const Enemy& e) {
  if (!c.everyone) return nullptr;
  for (Enemy& o : *c.everyone)
    if (!o.gone && o.kind == EnemyKind::Karasuman && o.tag == e.tag) return &o;
  return nullptr;
}
// A feather shed with a z one in front or behind him.
void shed_feathers(EnemyContext& c, const Enemy& e, int n) {
  for (int i = 0; i < n; ++i) {
    Enemy f = spawn_from(e, EnemyKind::KaraFeather);
    f.z = (c.rnd() & 1) ? e.z + 1 : e.z - 1;
    emit(c, f);
  }
}

// ---------------------------------------------------------------------------
// Karasuman. His steps (the odd ones are the ones a hit makes him flinch in).
namespace boss {
enum Step { SETUP, WAIT, WAKE, FLY, RISE, FAN = 6, SETTLE, ORBS, GATHER = 10, RAVENS = 12, FLINCH = 14, FALL = 16, DONE };

// e.timer: frames left of what he is doing; e.cycle bit 0: orbs next time
// (else feathers); e.sub: his orbs are loose; e.alpha: he has gathered
// ravens (they fly out when he next rises).

void wake(Enemy& e, EnemyContext& c) {
  if (e.step_s == 0) {
    play(e, kBreathe);
    if (fight(c) & kara_fight::ON) sub_to(e, 1);
  } else if (!play(e, kUnfurl)) {
    step_to(e, RISE);
  }
}

void rise(Enemy& e) {
  if (e.step_s == 0) {
    if (play(e, kCrouch)) return;
    e.vx = 0;
    e.vy = -FX(4);
    sub_to(e, 1);
    return;
  }
  travel(e);
  e.vy += FX(0.125);
  if (play(e, kRise)) return;
  step_to(e, e.alpha ? RAVENS : FLY);
}

void fly(Enemy& e, EnemyContext& c) {
  if (e.step_s == 0) {
    e.timer = 48;
    e.vy = 0;
    e.step_s = 1;
  }
  play(e, kFlap);
  travel(e);
  const fx drift = right_of_him(e, c) ? -FX(1.0 / 64) : FX(1.0 / 64);
  e.vx = std::clamp(e.vx + drift, -FX(0.75), FX(0.75));
  if (e.pose_timer == 0 && e.pose == 1) noise(c, e, sfx::UNK_NZ1_722);
  if (--e.timer) return;
  step_to(e, (e.cycle & 1) ? ORBS : FAN);
  e.cycle ^= 1;
}

void fan(Enemy& e, EnemyContext& c) {
  switch (e.step_s) {
    case 0:
      if (!play(e, kFan)) {
        e.timer = 48;
        sub_to(e, 1);
      }
      break;
    case 1:
      if (!(c.timer & 7)) {
        noise(c, e, sfx::BAT_ECHO_C);
        for (int i = 0; i < 8; ++i) {
          Enemy f = attack_from(c, e, EnemyKind::KaraFeatherShot, "karasuman_feather");
          put_y(f, py(e) - 28);
          emit(c, f);
        }
      }
      if (!--e.timer) ++e.step_s;
      break;
    default:
      if (!play(e, kFanDone)) {
        step_to(e, SETTLE);
        e.step_s = 2;
      }
      break;
  }
}

void settle(Enemy& e, EnemyContext& c) {
  if (e.step_s == 0) {
    e.vx = e.vy = 0;
    e.step_s = 1;
  }
  if (e.step_s == 1) {
    if (!play(e, kFold)) sub_to(e, 2);
  } else if (e.step_s == 2) {
    if (enemy_land(e, c, kFeet) & 1) ++e.step_s;
    else e.vy -= FX(0.09375);  // drifting down, slower than he would fall
  } else if (!play(e, kLand)) {
    step_to(e, GATHER);
  }
}

void orbs(Enemy& e, EnemyContext& c) {
  switch (e.step_s) {
    case 0:
      e.sub = 0;
      if (!play(e, kOrbsReady)) sub_to(e, 1);
      return;
    case 1:
      for (int i = 0; i < 4; ++i) {
        Enemy o = attack_from(c, e, EnemyKind::KaraOrb, "karasuman_orb");
        o.params = i;
        o.z = e.z + 1;
        emit(c, o);
      }
      e.timer = 64;
      e.step_s = 2;
      [[fallthrough]];
    case 2:
      play(e, kOrbsGlow);
      if (!(e.timer & 7)) noise(c, e, sfx::RAPID_SYNTH_BUBBLE_SHORT);
      if (--e.timer) return;
      noise(c, e, sfx::TELEPORT_BANG_A);
      e.sub = 1;  // loose them
      e.scale_x = e.scale_y = 0x100;
      e.vx = 0;
      e.vy = -FX(6);
      sub_to(e, 3);
      return;
    case 3:
    case 4:
      // He springs up and shrinks a little as he lets them go, then swells
      // back to his size.
      if (e.step_s == 3 && !play(e, kOrbsLoose)) e.step_s = 4;
      travel(e);
      e.vy -= e.vy / 8;
      if (e.scale_x > 224) e.scale_x = e.scale_y -= 4;
      else if (e.step_s == 4) e.step_s = 5;
      return;
    default:
      e.scale_x = e.scale_y += 8;
      if (e.scale_x > 0x100) {
        e.scale_x = e.scale_y = 0x100;
        step_to(e, SETTLE);
      }
      return;
  }
}

void gather(Enemy& e, EnemyContext& c) {
  switch (e.step_s) {
    case 0:
      if (!play(e, kCallRavens)) sub_to(e, 1);
      return;
    case 1:
      e.timer = 64;
      e.alpha = 1;
      e.step_s = 2;
      [[fallthrough]];
    case 2:
      if (!(e.timer & 3)) {  // a shadow of a raven coming in to him
        Enemy r = attack_from(c, e, EnemyKind::KaraRaven, "karasuman_raven");
        r.params = 1;
        emit(c, r);
      }
      if (!(e.timer & 7)) c.sfx(sfx::WING_FLAP_A);
      if (!--e.timer) {
        e.timer = 64;
        e.step_s = 3;
      }
      return;
    default:
      if (!play(e, kSettle)) step_to(e, RISE);
      return;
  }
}

void ravens(Enemy& e, EnemyContext& c) {
  if (e.step_s == 0) {
    e.alpha = 0;
    e.flip = facing_him(e, c);
    e.step_s = 1;
  }
  if (e.step_s == 1) {
    if (play(e, kSendRavens)) return;
    e.timer = 96;
    e.vx = e.flip ? -FX(2) : FX(2);
    e.vy = -FX(2);
    e.step_s = 2;
    return;
  }
  if (e.step_s == 2) {
    if (e.timer > 0x48) {  // backing off for the first 24 frames
      travel(e);
      e.vx -= e.vx / 8;
      e.vy -= e.vy / 8;
    }
    if (!(e.timer & 7)) {
      c.sfx(sfx::WING_FLAP_A);
      emit(c, attack_from(c, e, EnemyKind::KaraRaven, "karasuman_raven"));
    }
    if (!--e.timer) sub_to(e, 3);
    return;
  }
  if (!play(e, kRavensSent)) step_to(e, FLY);
}

void flinch(Enemy& e, EnemyContext& c) {
  if (e.step_s == 0) {
    e.flip = facing_him(e, c);
    e.vx = e.flip ? -FX(4) : FX(4);
    e.vy = -FX(2);
    shed_feathers(c, e, 8);
    e.step_s = 1;
  }
  travel(e);
  e.vx -= e.vx / 16;
  e.vy -= e.vy / 16;
  if (!play(e, kFlinch)) step_to(e, SETTLE);
}

void fall(Enemy& e, EnemyContext& c) {
  switch (e.step_s) {
    case 0:
      raise_flag(c, kara_fight::DOWN);
      e.hitbox_state = 0;
      shed_feathers(c, e, 32);
      noise(c, e, sfx::UNK_NZ1_723);
      e.step_s = 1;
      [[fallthrough]];
    case 1:
      if (!play(e, kFall) && (enemy_land(e, c, kFeet) & 1)) e.step_s = 2;
      return;
    case 2: {
      Enemy dark = spawn_from(e, EnemyKind::KaraRavenAbsorb);
      dark.params = 1;
      dark.z = e.z + 1;
      emit(c, dark);
      e.timer = 64;
      e.step_s = 3;
      [[fallthrough]];
    }
    case 3: {
      // His ravens scatter from him.
      Enemy r = spawn_from(e, EnemyKind::KaraRavenAbsorb);
      r.flip = c.rnd() & 1;
      r.z = e.z + 1;
      emit(c, r);
      if (!(e.timer & 7)) c.sfx(sfx::UNK_NZ1_721);
      if (--e.timer) return;
      e.palette = 0x8000 | 0x2E4;
      e.blend = 0x30;
      e.opacity = 0x80;
      e.timer = 64;
      e.step_s = 4;
      return;
    }
    case 4:
      // He burns away.
      for (int i = 0; i < 4; ++i) {
        Enemy p = spawn_from(e, EnemyKind::PuffOpaque);
        p.anim_set = 0;
        p.palette = 0;
        p.flip = c.rnd() & 1;
        p.z = e.z + 1;
        put_y(p, py(e) + 32);
        p.params = 3;
        emit(c, p);
      }
      if (e.opacity > 0) e.opacity -= 2;
      if (!(e.timer & 0xF)) noise(c, e, sfx::FIREBALL_SHOT_A);
      if (--e.timer) return;
      e.frame = 0;
      raise_flag(c, kara_fight::GONE);
      e.step = DONE;
      e.gone = true;
      return;
  }
}

// His hitbox by picture, and the arena's walls and ceiling.
void fit(Enemy& e) {
  const int f = std::clamp(e.frame, 0, 63);
  const size_t b = size_t(kBoxOf[size_t(f)]) * 4;
  e.off_back = kBoxes[b];
  e.off_y = kBoxes[b + 1];
  e.half_w = kBoxes[b + 2];
  e.half_h = kBoxes[b + 3];
  if (e.vx < 0) put_x(e, std::max(px(e), 36));
  else put_x(e, std::min(px(e), 0xDC));
  if (e.vy < 0) put_y(e, std::max(py(e), 80));
}

void update(Enemy& e, EnemyContext& c) {
  if ((e.hit_flags & 3) && (e.step & 1)) step_to(e, FLINCH);
  if (e.defeated && e.step < FALL) step_to(e, FALL);
  switch (e.step) {
    case SETUP:
      dress(e, c, BOSS_ID, OVL | 11);
      e.flags &= ~(eflag::DROP_A | eflag::DROP_B);
      e.frame = 1;
      e.step = WAIT;
      [[fallthrough]];
    case WAIT:
      if (enemy_land(e, c, kFeet) & 1) step_to(e, WAKE);
      break;
    case WAKE: wake(e, c); break;
    case RISE: rise(e); break;
    case FLY: fly(e, c); break;
    case FAN: fan(e, c); break;
    case SETTLE: settle(e, c); break;
    case ORBS: orbs(e, c); break;
    case GATHER: gather(e, c); break;
    case RAVENS: ravens(e, c); break;
    case FLINCH: flinch(e, c); break;
    case FALL: fall(e, c); break;
    default: break;
  }
  if (!e.gone) fit(e);
}
}  // namespace boss

// ---------------------------------------------------------------------------
// A feather he fans out: from 32 px out along an angle up to 45 degrees
// either side of level, toward one side or the other, 1.5 px a frame.
void update_feather_shot(Enemy& e, EnemyContext& c) {
  if (e.step == 0) {
    e.frame = 59;
    if (c.rnd() & 1) e.flip = true;
    e.rotate = c.rnd() * 4 - 0x200;
    const int a = e.flip ? e.rotate : 0x800 - e.rotate;
    e.vx = fx(96 * icos(a));
    e.vy = fx(-96 * isin(a));
    put_x(e, px(e) + ((32 * icos(a)) >> 12));
    put_y(e, py(e) + ((-32 * isin(a)) >> 12));
    e.step = 1;
  }
  travel(e);
  if (e.defeated) {
    explode(c, e, 1);
    e.gone = true;
  }
}

// An orb: swells in by his wing, spinning, until he lets them go; then it
// sets off on its own heading (a quarter turn apart), steering toward
// Alucard at most 24/4096 of a turn a frame, at 1 px a frame, for 128
// frames, then flies straight. Touching him, it clings to him for 16
// frames. They vanish once he is down.
namespace orb {
enum : int { SWELL = 1, HELD = 2, LET_GO = 3, HOMING = 4, STRAIGHT = 5, CLINGING = 6 };
void aim(Enemy& e, int angle) {
  e.turn = angle;
  e.vx = fx(64 * icos(angle));
  e.vy = fx(64 * isin(angle));
}
// Loose and flying: heading off a quarter turn from its fellows, steering
// toward him while it homes.
void fly(Enemy& e, EnemyContext& c) {
  if (e.step == LET_GO) {
    aim(e, (0x100 + e.params * 0x200) & 0xFFF);
    e.timer = 128;
    e.step = HOMING;
  }
  if (e.step == HOMING) {
    aim(e, turn_toward(e.turn, angle_to(e, c.player_x, c.player_y), 24));
    if (e.hit_flags & 0x80) {  // caught him: cling (the count goes on below)
      e.step = CLINGING;
      e.timer = 16;
    }
    e.timer -= 1;
    if (e.timer == 0) e.step = STRAIGHT;
  }
  e.flags |= eflag::DESTROY_OFF;
  play(e, kOrbSpin);
  travel(e);
}
}  // namespace orb

void update_orb(Enemy& e, EnemyContext& c) {
  using namespace orb;
  if (fight(c) & kara_fight::DOWN) {
    e.gone = true;
    return;
  }
  if (e.step == 0) {  // swelling in, added over what is behind
    e.blend = 0x30;
    e.scale_x = e.scale_y = 0;
    e.step = SWELL;
  }
  if (e.step == SWELL) {
    e.scale_y += 6;
    e.scale_x = e.scale_y;
    if (e.scale_x > 0xA0) e.step = HELD;
  }
  if (e.step <= HELD) {  // spinning by his wing (swelling too) until he lets go
    play(e, kOrbSpin);
    if (const Enemy* b = boss_of(c, e); b && b->sub) e.step = LET_GO;
    return;
  }
  if (e.step == CLINGING) {
    play(e, kOrbSpin);
    put_x(e, c.player_x);
    put_y(e, c.player_y);
    e.timer -= 1;
    if (e.timer == 0) e.step = STRAIGHT;
    return;
  }
  fly(e, c);
}

// A raven. One he sends out (params 0) flies off ahead of him, up and
// away at a random angle, 0.875 px a frame, drawn up toward Alucard when it
// is below him. One he gathers (params 1) is a shadow fading in somewhere
// 128 px from him and flying in to him, fading as it nears.
void update_raven(Enemy& e, EnemyContext& c) {
  if (e.step == 0) {
    if (e.params) {  // takes its look this frame, and fades in from the next
      e.hitbox_state = 0;
      e.step = 8;
      return;
    } else {
      e.flags |= eflag::DESTROY_OFF;
      int a = (c.rnd() & 0x1F) * 0x10 + 0x100;
      e.rotate = -a;
      if (!e.flip) a = 0x800 - a;
      e.vx = fx(icos(a) * 0x38);
      e.vy = fx(isin(a) * 0x38);
      e.step = 1;
    }
  }
  switch (e.step) {
    case 1:
      travel(e);
      play(e, kRavenFlap);
      if (c.player_y < py(e)) e.vy -= FX(1.0 / 32);
      if (e.defeated) {
        explode(c, e, 1);
        e.gone = true;
      }
      return;
    case 8: {
      e.palette = 0x8000 | 0x15F;
      e.opacity = 0;
      e.blend = 0x50;
      const int a = c.rnd() * 16;
      put_x(e, px(e) + ((128 * icos(a)) >> 12));
      put_y(e, py(e) + ((128 * isin(a)) >> 12));
      e.step = 9;
      [[fallthrough]];
    }
    case 9:
      if (e.opacity < 32) e.opacity += 2;
      else e.step = 10;
      return;
    case 10: {
      const Enemy* b = boss_of(c, e);
      if (!b) { e.gone = true; return; }
      e.turn = turn_toward(e.turn, angle_to(e, px(*b), py(*b)), 64);
      e.vx = fx(64 * icos(e.turn));
      e.vy = fx(64 * isin(e.turn));
      e.flip = e.vx > 0;
      travel(e);
      play(e, kRavenFlap);
      const int dx = px(*b) - px(e), dy = py(*b) - py(e);
      const int gap = int(isqrt(dx * dx + dy * dy));
      e.opacity = gap / 4;
      if (gap < 16) { e.gone = true; return; }
      if (!b->alpha) e.step = 11;
      return;
    }
    case 11:
      e.opacity -= 8;
      if (e.opacity < 0) e.gone = true;
      return;
  }
}

// A loose feather: bursts out from him, slows, then drifts down rocking.
// Velocity bled away by a sixteenth (rounding toward zero, as a shift of
// the signed value would not).
fx bleed(fx v) { return v - v / 16; }

void update_feather(Enemy& e, EnemyContext& c) {
  if (e.step == 0) {
    // Thrown off down and to either side, 16 frames' travel out from him,
    // turned along its heading.
    const int heading = 0x900 + c.rnd() * 6;
    const int pace = 0x10 + (c.rnd() & 0x1F);
    e.frame = 63;
    e.flip = c.rnd() & 1;
    e.rotate = heading;
    e.vx = fx(pace * icos(heading));
    e.vy = fx(pace * isin(heading));
    e.x += e.vx * 16;
    e.y += e.vy * 16;
    e.timer = 64;
    e.step = 1;
  }
  travel(e);
  if (e.timer == 0) {  // drifting down, turning slowly
    e.rotate += 32;
    if (e.vy < FX(1.5)) e.vy += FX(1.0 / 32);  // until it passes 1.5 px a frame
    return;
  }
  // Slowing for 64 frames, turning fast; then it stops going sideways.
  e.rotate += 64;
  e.vx = bleed(e.vx);
  e.vy = bleed(e.vy);
  if (--e.timer == 0) {
    e.vx = 0;
    e.step = 2;
  }
}

// As he burns: his ravens scattering from him (params 0), and his dark
// shape flickering over him for 96 frames (params 1).
namespace absorb {
// A raven flying off from him, up and away on his facing side.
void scatter(Enemy& e, EnemyContext& c) {
  if (e.step == 0) {
    const int lift = 0x100 + (c.rnd() & 0x3F) * 16;  // above level, 4096 a turn
    e.rotate = lift;
    const int heading = e.flip ? -lift : 0x800 + lift;
    e.vx = fx(56 * icos(heading));
    e.vy = fx(56 * isin(heading));
    e.step = 1;
  }
  travel(e);
  play(e, kRavenFlap);
}
// His dark shape: every other frame for 96 frames.
void shadow(Enemy& e) {
  if (e.step == 0) {
    e.frame = 0;
    e.step = 4;
    return;
  }
  if (e.step_s == 0) {
    e.step_s = 1;
    e.timer = 96;
  }
  e.frame = (e.timer % 2) ? 61 : 0;
  if (--e.timer == 0) e.gone = true;
}
}  // namespace absorb

void update_raven_absorb(Enemy& e, EnemyContext& c) {
  if (e.step == 0) {
    e.flags |= eflag::DESTROY_OFF;
    e.hitbox_state = 0;
    e.blend = 0x10;
  }
  if (e.params) absorb::shadow(e);
  else absorb::scatter(e, c);
}

// A door (params 0 left, 1 right): slides in half a pixel a frame, with
// dust at its foot and a grinding now and then, until it stands over its
// column of tiles, and fills them; when the fight is over it clears them and
// slides away.
void update_door(Enemy& e, EnemyContext& c) {
  const bool right = e.params != 0;
  const std::string swap = "ct_boss_door_" + std::to_string(right ? 1 : 0);
  const auto dust = [&] {
    Enemy d = spawn_from(e, EnemyKind::IntenseExplosion);
    d.anim_set = 0;
    d.palette = 0;
    d.params = 0x10;
    put_y(d, py(e) + 32);
    put_x(d, px(e) - (c.rnd() & 7));
    emit(c, d);
  };
  switch (e.step) {
    case 0:
      e.anim_set = OVL | 1;
      e.frame = 7;
      e.palette = 0;
      e.z = 0x78;
      e.hitbox_state = 0;
      e.flags = 0;
      e.step = 1;
      break;
    case 1:
      if (fight(c) & kara_fight::LOCKED) e.step = 2;
      break;
    case 2:
      e.vx = right ? -FX(0.5) : FX(0.5);
      travel(e);
      dust();
      if (!(c.timer & 0xF)) c.sfx(sfx::STONE_MOVE_B);
      if (right ? px(e) < 238 : px(e) > 18) {
        if (c.tile_swaps) c.tile_swaps->push_back(swap);
        e.step = 3;
      }
      break;
    case 3:
      if (fight(c) & kara_fight::LOCKED) break;
      if (c.tile_swaps) c.tile_swaps->push_back(swap + "_open");
      e.step = 4;
      break;
    case 4:
      e.vx = right ? FX(0.75) : -FX(0.75);
      travel(e);
      dust();
      // The left door is gone at once (the original's test is the wrong way
      // round); the right one once it is off the side.
      if (right ? px(e) > 264 : px(e) > 7) e.gone = true;
      break;
  }
}

}  // namespace

void update_karasuman_entity(Enemy& e, EnemyContext& c) {
  // In the order of the kinds, from EnemyKind::Karasuman.
  using Step = void (*)(Enemy&, EnemyContext&);
  static constexpr Step kOf[] = {
      boss::update, update_feather_shot, update_orb, update_raven,
      update_feather, update_raven_absorb, update_door,
  };
  const size_t at = size_t(int(e.kind) - int(EnemyKind::Karasuman));
  if (at < std::size(kOf)) kOf[at](e, c);
}

}  // namespace rq
