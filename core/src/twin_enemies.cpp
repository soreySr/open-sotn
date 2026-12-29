// The twin bosses' behaviour (twin_boss.h): the ground fighter, the flyer,
// the ground fighter's weapon and the shots. Requiem's own design; drawn as
// the stage's own animation sets when the pack has them (Enemy::frame holds a
// twin_pose and the body box follows it; Enemy::art is the set's frame shown,
// played from the sequences below), stand-in shapes otherwise.
#include <cstdlib>
#include "requiem/collision.h"
#include "requiem/enemy.h"
#include "requiem/room.h"
#include "requiem/sfx_ids.h"
#include "requiem/sprites.h"
#include "requiem/trig.h"
#include "requiem/twin_boss.h"

namespace rq {
namespace {

using namespace twin_tuning;
using namespace twin_pose;

int px(const Enemy& e) { return fx_floor(e.x); }
int py(const Enemy& e) { return fx_floor(e.y); }
void set_py(Enemy& e, int y) { e.y = fx_from_int(y); }
void set_px(Enemy& e, int x) { e.x = fx_from_int(x); }
// Facing: flip true = facing right (enemy.h).
void face_player(Enemy& e, const EnemyContext& c) { e.flip = c.player_x > px(e); }
bool player_left(const Enemy& e, const EnemyContext& c) { return c.player_x < px(e); }
int dist_x(const Enemy& e, const EnemyContext& c) { return std::abs(px(e) - c.player_x); }
void go(Enemy& e, int step) { e.step = step; e.step_s = 0; e.delay = 0; }
void sub(Enemy& e, int s) { e.step_s = s; e.delay = 0; }
fx along(fx speed, int angle, bool sine) {
  return fx(int64_t(speed) * (sine ? isin(angle) : icos(angle)) >> 12);
}
void move(Enemy& e) { e.x += e.vx; e.y += e.vy; }
void spawn(EnemyContext& c, const Enemy& n) { if (c.spawned) c.spawned->push_back(n); }
void sound(EnemyContext& c, const Enemy& e, int id) { c.sfx_at(id, px(e) - c.cam_x, py(e) - c.cam_y); }

// ---------------------------------------------------------------------------
// Pictures. The ground fighter and the flyer use the Alchemy Laboratory's
// overlay sets 13 and 14 (decomp: st/nz0/e_init.c, EInit 0xF3 and 0xFE),
// their shots the shared explosion sets. Sequences are (duration, frame)
// pairs, as the original's AnimateEntity reads them (st/nz0/slogra.c and
// gaibon.c): 0 loops, 0xFF holds the last frame.

constexpr int OVL = 0x8000;
constexpr int GROUND_ID = 0xF3, FLYER_ID = 0xFE;           // their enemy ids (EInit entries)
constexpr int GROUND_SET = OVL | 13, GROUND_PAL = 0x227;   // without the stage's EInit table
constexpr int FLYER_SET = OVL | 14, FLYER_PAL = 0x22A;
constexpr int SHOT_SET = 2, SHOT_PAL = 0x8000 | 0x1B6;    // DRA set 2: the fireballs
constexpr int TRAIL_SET = 14, TRAIL_PAL = 0x8000 | 0x1F3; // DRA set 14 (shifted 0x79)
constexpr int THROWN_FRAME = 35;                           // the weapon spinning away
constexpr int FLYER_DROP_FRAME = 9, FLYER_BONES_FRAME = 0x1F;

enum ArtAnim {
  // ground fighter
  A_WALK, A_TAUNT, A_FIRE, A_THRUST, A_KNOCK, A_LOSE, A_WALK_BARE, A_TAUNT_BARE, A_KNOCK_BARE, A_CLAW, A_CLAW_FAST,
  A_DYING, A_PLUNGE, A_SHOT_FORM, A_SHOT_FLY,
  // flyer
  A_FLAP, A_FLAP_FAST, A_FLAP_SHOOT, A_FLAP_CARRY, A_LAND, A_GROUND_SHOOT, A_BIG, A_LAND_DOWN, A_RAGE, A_DEATH,
  // shots
  A_SMALL_SHOT, A_BIG_SHOT, A_TRAIL,
  A_COUNT
};
constexpr uint8_t LOOP = 0, END = 0xFF;
constexpr uint8_t kWalk[] = {9, 1, 8, 2, 12, 3, 10, 2, LOOP};
constexpr uint8_t kTaunt[] = {7, 1, 7, 4, 7, 5, 17, 1, LOOP};
// Aim, fire, recoil and lower: the original's three firing sequences run on.
constexpr uint8_t kFire[] = {8, 1, 4, 31, 10, 32, 4, 33, 4, 34, 4, 6, 4, 6, 3, 7, 2, 9, 4, 8, 32, 6,
                             1, 6, 6, 32, 6, 31, 53, 1, END};
constexpr uint8_t kThrust[] = {7, 1, 5, 10, 22, 11, 2, 12, 2, 13, 2, 14, 2, 15, 65, 14, END};
constexpr uint8_t kKnock[] = {3, 16, 3, 17, 1, 18, 1, 19, 1, 18, 1, 19, 1, 18, 24, 19, END};
constexpr uint8_t kLose[] = {3, 16, 3, 17, 3, 18, 1, 21, 1, 20, 1, 21, 1, 20, 1, 21, 40, 20, END};
constexpr uint8_t kWalkBare[] = {9, 22, 8, 23, 12, 24, 10, 23, LOOP};
constexpr uint8_t kTauntBare[] = {7, 22, 7, 25, 7, 26, 17, 22, LOOP};
constexpr uint8_t kKnockBare[] = {3, 27, 3, 28, 1, 21, 1, 20, 1, 21, 1, 20, 1, 21, 24, 20, END};
constexpr uint8_t kClaw[] = {5, 25, 5, 26, 5, 27, 5, 28, 7, 20, 14, 21, 5, 27, 2, 30, 1, 29, 1, 30, 50, 29, END};
constexpr uint8_t kClawFast[] = {2, 21, 2, 27, 2, 30, 1, 29, 1, 30, 2, 29, END};
constexpr uint8_t kDying[] = {2, 21, 3, 20, LOOP};
constexpr uint8_t kPlunge[] = {3, 36, 2, 37, END};
constexpr uint8_t kShotForm[] = {2, 38, 2, 39, 2, 40, 2, 41, 2, 42, 2, 43, END};
constexpr uint8_t kShotFly[] = {1, 38, 1, 39, LOOP};
constexpr uint8_t kFlap[] = {6, 1, 3, 9, 2, 2, 2, 3, 3, 4, 4, 10, 5, 3, 5, 2, LOOP};
constexpr uint8_t kFlapFast[] = {2, 1, 1, 9, 1, 2, 1, 3, 1, 4, 1, 10, 2, 3, 2, 2, 4, 1, 2, 9, 1, 2, 1, 3,
                                 2, 4, 2, 10, 3, 3, 3, 2, 5, 1, 2, 9, 2, 2, 2, 3, 2, 4, 3, 10, 4, 3, 4, 2, LOOP};
constexpr uint8_t kFlapShoot[] = {6, 5, 3, 11, 2, 6, 2, 7, 3, 8, 4, 12, 5, 7, 5, 6, LOOP};
constexpr uint8_t kFlapCarry[] = {6, 32, 3, 33, 2, 34, 2, 35, 3, 36, 4, 37, 5, 35, 5, 34, LOOP};
constexpr uint8_t kLand[] = {5, 13, 5, 14, 4, 15, 8, 14, END};
constexpr uint8_t kGroundShoot[] = {3, 14, 3, 16, 3, 17, 4, 18, 4, 19, 34, 18, END};
constexpr uint8_t kBig[] = {4, 3, 1, 22, 1, 21, 1, 22, 4, 21, 4, 23, 4, 20, 1, 24, END};
constexpr uint8_t kLandDown[] = {5, 13, 5, 18, 5, 25, 4, 26, 41, 25, END};
constexpr uint8_t kRage[] = {2, 25, 2, 27, LOOP};
constexpr uint8_t kDeath[] = {16, 25, 5, 28, 6, 29, 32, 30, END};
constexpr uint8_t kSmallShot[] = {2, 3, 2, 4, 2, 5, 2, 4, LOOP};
constexpr uint8_t kBigShot[] = {2, 13, 2, 14, 2, 15, 2, 16, 2, 15, 2, 14, LOOP};
constexpr uint8_t kTrail[] = {1, 1, 1, 2, 1, 3, 1, 4, 1, 5, 1, 6, 1, 7, 1, 8, 1, 9, 1, 10, 1, 11, 1, 12, 1, 13, END};
constexpr const uint8_t* kAnims[A_COUNT] = {
    kWalk, kTaunt, kFire, kThrust, kKnock, kLose, kWalkBare, kTauntBare, kKnockBare, kClaw, kClawFast,
    kDying, kPlunge, kShotForm, kShotFly,
    kFlap, kFlapFast, kFlapShoot, kFlapCarry, kLand, kGroundShoot, kBig, kLandDown, kRage, kDeath,
    kSmallShot, kBigShot, kTrail};

// Plays an animation into Enemy::art (from its start when it wasn't the one
// playing); true once a sequence that ends has shown its last frame out.
bool play(Enemy& e, int anim) {
  const uint8_t* f = kAnims[anim];
  if (e.art_anim != anim) { e.art_anim = anim; e.art_pose = 0; e.art_timer = 0; }
  if (!e.art_timer) {
    const uint8_t* cur = f + e.art_pose * 2;
    if (cur[0] == END) return true;
    if (cur[0] == LOOP) { e.art_pose = 0; cur = f; }
    e.art_timer = cur[0];
    e.art = cur[1];
    ++e.art_pose;
  }
  --e.art_timer;
  return false;
}
void hold(Enemy& e, int frame) { e.art_anim = -1; e.art = frame; }
// A palette change that survives a hit flash (the game puts hit_effect back
// when the flash ends).
void set_palette(Enemy& e, int pal) {
  if (e.flash && e.hit_effect) e.hit_effect = pal; else e.palette = pal;
}
// The set and palette from the stage's EInit entry for an enemy id.
void take_look(Enemy& e, const EnemyContext& c, int enemy_id, int set, int pal) {
  const auto* in = c.init_for(enemy_id);
  e.anim_set = in ? in->at(0) : set;
  e.art_pal = in ? in->at(3) : pal;
  e.palette = e.art_pal;
}

// A box for a pose: half sizes and the centre's offset (ahead of where it
// faces; down).
void box(Enemy& e, int ahead, int dy, int hw, int hh) {
  e.off_back = -ahead;
  e.off_y = dy;
  e.half_w = hw;
  e.half_h = hh;
}

// A shot or other piece made by a boss.
Enemy piece(const Enemy& from, EnemyKind kind, int attack, int element, int hw, int hh) {
  Enemy n;
  n.kind = kind;
  n.x = from.x;
  n.y = from.y;
  n.flip = from.flip;
  n.z = from.z + 1;
  n.contact_damage = attack;
  n.element = element;
  n.half_w = hw;
  n.half_h = hh;
  n.hitbox_state = attack ? 3 : 0;
  n.hp = n.max_hp = attack ? 1 : 0;
  n.flags = eflag::DESTROY_OFF;
  return n;
}

// ---------------------------------------------------------------------------
// The ground fighter.

enum GroundStep { G_INIT, G_SETTLE, G_IDLE, G_TAUNT, G_WALK, G_THRUST, G_FIRE, G_KNOCK, G_DISARM, G_TAUNT2, G_WALK2,
                  G_CLAW, G_CARRIED, G_DYING, G_LEAVE };

// Free movement inside the arena (knocked up, falling, dying): true once on
// the floor.
bool ground_physics(Enemy& e, const TwinArena& a, fx gravity) {
  move(e);
  e.vy += gravity;
  if (e.vx > 0 && px(e) > a.ground_max_x) set_px(e, a.ground_max_x);
  if (e.vx < 0 && px(e) < a.ground_min_x) set_px(e, a.ground_min_x);
  if (py(e) >= a.floor_y) {
    set_py(e, a.floor_y);
    e.vx = e.vy = 0;
    return true;
  }
  return false;
}

void update_ground(Enemy& e, EnemyContext& c) {
  static TwinLink fallback;
  TwinLink& L = c.twin ? *c.twin : fallback;
  const TwinArena& a = L.arena;
  const bool disarmed = e.anchor != 0;
  L.ground_catchable = false;
  if (L.flags & twin::GONE) {  // the first meeting is over: out of sight with the flyer
    L.ground_alive = false;
    e.gone = true;
    return;
  }

  // Interruptions, in order: a hit knocks it up (once the fight is on), a
  // quarter of its HP left takes its weapon, defeat, and the flyer's grab.
  // At the first meeting nothing can beat it: losing its weapon ends the
  // meeting, and once either of them is leaving it only waits to be fetched.
  if (L.meeting) {
    if (e.step > G_IDLE && e.step != G_DISARM && e.step != G_LEAVE) {
      if ((e.hit_flags & 3) && e.step != G_KNOCK) go(e, G_KNOCK);
      if (!disarmed && (e.hp < e.max_hp / 4 || e.defeated)) {
        e.hitbox_state = 0;
        sound(c, e, sfx::SLOGRA_ROAR_DEFEAT);
        go(e, G_DISARM);
      }
    }
    if ((L.flags & twin::RETREAT) && e.step != G_LEAVE) go(e, G_LEAVE);
  } else {
    if (e.step > G_IDLE && e.step != G_DYING) {
      if ((e.hit_flags & 3) && e.step != G_KNOCK && e.step != G_CARRIED) go(e, G_KNOCK);
      if (!disarmed && e.hp < e.max_hp / 4 && e.step != G_DISARM) go(e, G_DISARM);
    }
    if (e.defeated && e.step != G_DYING) go(e, G_DYING);
    if (L.lifting && e.step != G_DYING && e.step != G_CARRIED) go(e, G_CARRIED);
  }

  const fx walk_v = WALK;
  ++e.delay;
  switch (e.step) {
    case G_INIT: {
      // Its weapon follows it (and is its reach while held).
      Enemy w = piece(e, EnemyKind::TwinWeapon, e.bite_damage, e.element, 0, 0);
      w.hitbox_state = 0;
      w.hp = w.max_hp = 0;
      w.flags = eflag::KEEP_ALIVE;
      w.frame = W_HELD;
      w.z = e.z + 1;
      take_look(e, c, GROUND_ID, GROUND_SET, GROUND_PAL);
      w.anim_set = e.anim_set;
      w.palette = w.art_pal = e.palette;
      spawn(c, w);
      e.frame = P_STAND;
      go(e, G_SETTLE);
      [[fallthrough]];
    }
    case G_SETTLE:
      if (ground_physics(e, a, FALL)) go(e, G_IDLE);
      break;
    case G_IDLE:
      e.frame = (e.age >> 5) & 1 ? P_TAUNT : P_STAND;
      if (L.meeting) {  // it waits for the player to come near
        if (dist_x(e, c) < MEET_NEAR) go(e, G_WALK);
        break;
      }
      if (e.hit_flags) L.flags |= twin::FIGHT_BEGIN;
      if (L.flags & twin::FIGHT_BEGIN) go(e, G_WALK);
      break;
    case G_TAUNT:
    case G_TAUNT2:
      e.frame = (e.delay >> 3) & 1 ? P_TAUNT : P_STAND;
      if (e.delay >= 38) go(e, e.step == G_TAUNT ? G_WALK : G_WALK2);
      break;
    case G_WALK:
    case G_WALK2: {
      const bool armed = e.step == G_WALK;
      if (!e.step_s) {
        face_player(e, c);
        // Armed, it alternates: close in to thrust, then back off to fire.
        // Bare-handed it starts by backing off.
        e.sub = armed ? e.attack_timer : 1;
        e.timer = WALK_TIME;
        e.step_s = 1;
      }
      e.frame = ((e.delay >> 4) & 1) ? P_STEP : P_STAND;
      face_player(e, c);
      const bool away = e.sub != 0;
      e.vx = (e.flip != away) ? walk_v : -walk_v;
      e.x += e.vx;
      if (px(e) > a.ground_max_x) set_px(e, a.ground_max_x);
      if (px(e) < a.ground_min_x) set_px(e, a.ground_min_x);
      set_py(e, a.floor_y);
      const int d = dist_x(e, c);
      if (!e.sub && d < NEAR) {
        if (armed && !e.attack_timer) e.timer = 1; else e.sub ^= 1;
      } else if (e.sub && d > FAR) {
        if (armed && e.attack_timer) e.timer = 1; else e.sub ^= 1;
      }
      if ((c.rnd() & 0x3F) == 0) { go(e, armed ? G_TAUNT : G_TAUNT2); break; }
      if (--e.timer <= 0) {
        if (armed) {
          go(e, e.attack_timer ? G_FIRE : G_THRUST);
          e.attack_timer ^= 1;
        } else {
          go(e, G_CLAW);
        }
      }
      break;
    }
    case G_THRUST:
      // Wind up, drive the weapon out, hold it there, draw it back.
      if (e.delay == 1) { face_player(e, c); sound(c, e, sfx::SLOGRA_ROAR); }
      e.frame = e.delay < 34 ? P_WINDUP : e.delay < 100 ? P_THRUST : P_STAND;
      if (e.delay == 34) sound(c, e, sfx::BOSS_WING_FLAP);
      if (e.delay >= 106) go(e, G_WALK);
      break;
    case G_FIRE:
      if (e.delay == 1) face_player(e, c);
      if (e.delay < 30) {
        e.frame = P_WINDUP;
      } else if (e.delay == 30) {
        sound(c, e, sfx::FM_EXPLODE_SWISHES);
        Enemy s = piece(e, EnemyKind::TwinGroundShot, e.alpha, e.spin, 1, 1);
        set_px(s, px(e) + (e.flip ? SHOT_AHEAD : -SHOT_AHEAD));
        set_py(s, py(e) + SHOT_DY);
        s.frame = S_GROW;
        s.sub = (e.cycle >> 8) ? e.cycle : 0x0404;  // the shot's full box
        s.anim_set = e.anim_set;
        s.palette = s.art_pal = e.art_pal;
        spawn(c, s);
        e.frame = P_RECOIL;
      } else if (e.delay < 79) {
        e.frame = P_RECOIL;
      } else {
        e.frame = P_AIM;
        if (e.delay >= 145) go(e, G_WALK);
      }
      break;
    case G_KNOCK:
      e.frame = P_HURT;
      if (L.meeting) {  // it only flinches where it stands, for as long as its flinch lasts
        if (e.delay == 1) sound(c, e, sfx::SLOGRA_PAIN_B);
        ground_physics(e, a, FALL);
        if (e.art_anim == (disarmed ? A_KNOCK_BARE : A_KNOCK) && e.art_timer == 0 &&
            kAnims[e.art_anim][e.art_pose * 2] == END)
          go(e, disarmed ? G_TAUNT2 : G_WALK);
        break;
      }
      if (e.step_s == 0) {
        if (ground_physics(e, a, FALL)) sub(e, 1);
        break;
      }
      if (e.step_s == 1) {
        e.vy = KNOCK_VY;
        e.vx = player_left(e, c) ? KNOCK_VX : -KNOCK_VX;  // away from the player
        sound(c, e, sfx::SLOGRA_PAIN_B);
        sub(e, 2);
      }
      if (e.vy < CATCH_BELOW) L.ground_catchable = true;
      if (ground_physics(e, a, KNOCK_GRAV) && e.delay > 36) go(e, disarmed ? G_TAUNT2 : G_WALK);
      break;
    case G_DISARM: {
      e.frame = P_STAGGER;
      const bool down = ground_physics(e, a, FALL);
      if (e.delay > 3 && !e.anchor) e.anchor = 1;
      if (L.meeting && e.delay >= 55 && down) {  // the meeting is over
        L.flags |= twin::RETREAT;
        go(e, G_LEAVE);
        break;
      }
      if (e.delay >= 55 && down) go(e, G_TAUNT2);
      break;
    }
    case G_LEAVE:
      // Waiting for the flyer to fetch it (the game hangs it under the flyer
      // while it is carried off).
      e.hitbox_state = 0;
      e.frame = (e.delay >> 3) & 1 ? P_TAUNT : P_STAND;
      if (!L.carrying) ground_physics(e, a, FALL);
      break;
    case G_CLAW:
      if (e.delay == 1) face_player(e, c);
      if (e.delay < 20) {
        e.frame = P_CLAW_WIND;
      } else if (e.delay < 35) {
        if (e.delay == 20) sound(c, e, sfx::BONE_THROW);
        e.frame = P_CLAW;
      } else {
        e.frame = P_STAND;
        if (e.delay >= 85) go(e, G_WALK2);
      }
      break;
    case G_CARRIED:
      switch (e.step_s) {
        case 0:  // held: the game puts it under the flyer
          e.vx = e.vy = 0;
          e.frame = P_HURT;
          if (!L.lifting) sub(e, 1);
          break;
        case 1:  // the climb over, it points its weapon down; dropped, it plunges and stomps
          e.frame = P_PLUNGE;
          if (L.carrying) break;  // still held while the flyer takes aim
          move(e);
          e.vy += FALL;
          if (py(e) >= a.floor_y) {
            set_py(e, a.floor_y);
            e.vx = e.vy = 0;
            sound(c, e, sfx::DOOR_CLOSE_A);
            L.shake = true;
            e.timer = STOMP_PAUSE;
            sub(e, 2);
          }
          break;
        default:
          e.frame = P_STAND;
          if (--e.timer <= 0) go(e, disarmed ? G_WALK2 : G_WALK);
          break;
      }
      break;
    case G_DYING:
      if (e.step_s == 0) {
        e.hitbox_state = 0;
        e.anchor = 1;  // the weapon goes too
        e.timer = DYING_TIME;
        sound(c, e, sfx::STUTTER_EXPLODE_A);
        sub(e, 1);
      }
      ground_physics(e, a, FALL);
      e.frame = (e.age >> 1) & 1 ? P_DYING : P_STAGGER;
      if ((c.timer & 3) == 0)
        spawn(c, make_explosion(px(e) + (c.rnd() & 31) - 16, py(e) + (c.rnd() & 31) - 16, 1, e.z + 1));
      if (--e.timer <= 0) {
        spawn(c, make_explosion(px(e), py(e) + 16, 3, e.z + 1));
        L.flags |= twin::GROUND_DEAD;
        L.ground_alive = false;
        e.gone = true;
        return;
      }
      break;
  }
  // The picture follows the step (the original's sequence for each).
  {
    const bool bare = e.anchor != 0;
    switch (e.step) {
      case G_TAUNT: play(e, A_TAUNT); break;
      case G_TAUNT2: play(e, A_TAUNT_BARE); break;
      case G_WALK: play(e, A_WALK); break;
      case G_WALK2: play(e, A_WALK_BARE); break;
      case G_THRUST: play(e, A_THRUST); break;
      case G_FIRE: play(e, A_FIRE); break;
      case G_KNOCK: play(e, bare ? A_KNOCK_BARE : A_KNOCK); break;
      case G_DISARM: play(e, A_LOSE); break;
      case G_CLAW: play(e, A_CLAW); break;
      case G_CARRIED:
        if (e.step_s == 1) play(e, bare ? A_CLAW_FAST : A_PLUNGE);
        else if (e.art_anim >= 0) play(e, e.art_anim);  // held, then the stomp: as it was
        else play(e, bare ? A_KNOCK_BARE : A_KNOCK);
        break;
      case G_DYING: play(e, A_DYING); break;
      case G_LEAVE: play(e, bare ? A_TAUNT_BARE : A_TAUNT); break;
      default: play(e, bare ? A_TAUNT_BARE : A_TAUNT); break;  // settling and waiting
    }
  }
  // The body follows the pose.
  switch (e.frame) {
    case P_HURT: case P_STAGGER: case P_DYING: box(e, -2, 6, 16, 22); break;
    case P_CLAW: box(e, 10, 8, 26, 14); break;
    case P_PLUNGE: box(e, 0, 0, 14, 26); break;
    default: box(e, 0, 2, 16, 26); break;
  }
  L.ground_x = e.x;
  L.ground_y = e.y;
  L.ground_flip = e.flip;
  L.ground_pose = e.frame;
  L.ground_disarmed = e.anchor != 0;
  L.ground_alive = true;
}

// The weapon: while held, a bar in the ground boss's hands that hurts only
// while thrust out (or pointed down in a plunge); when the boss is
// disarmed it spins away.
void update_weapon(Enemy& e, EnemyContext& c) {
  static TwinLink fallback;
  const TwinLink& L = c.twin ? *c.twin : fallback;
  if (e.step == 0) {
    e.step = 1;
  }
  if (e.step == 1) {
    if (!L.ground_alive && e.age > 2) { e.gone = true; return; }
    e.x = L.carrying ? L.carry_x : L.ground_x;
    e.y = L.carrying ? L.carry_y : L.ground_y;
    e.flip = L.ground_flip;
    e.hitbox_state = 0;
    switch (L.ground_pose) {
      case P_THRUST: box(e, 44, 10, 20, 3); e.hitbox_state = 1; break;
      case P_PLUNGE: box(e, 0, 40, 3, 16); e.hitbox_state = 1; break;
      case P_WINDUP: case P_RECOIL: case P_AIM: box(e, 8, -20, 3, 14); break;
      case P_HURT: case P_STAGGER: box(e, -10, -6, 14, 2); break;
      default: box(e, 18, 4, 14, 2); break;
    }
    if (L.ground_disarmed) {
      e.step = 2;
      e.hitbox_state = 0;
      e.vx = e.flip ? -FX(2.25) : FX(2.25);  // flung back over its shoulder
      e.vy = FX(-4);
      e.frame = W_THROWN;
      hold(e, THROWN_FRAME);
      e.flags = eflag::DESTROY_OFF;
      box(e, 0, 0, 14, 2);
    }
    return;
  }
  move(e);
  e.vy += FX(0.15625);
  if (py(e) > L.arena.floor_y + 96) { e.gone = true; return; }
  e.rotate = (e.rotate + 0x80) & 0xFFF;
  if (!e.rotate) sound(c, e, sfx::ARROW_SHOT_A);
  // A spinning stand-in: the box turns between lying flat and standing up.
  const bool upright = ((e.rotate + 0x200) & 0x7FF) < 0x400;
  box(e, 0, 0, upright ? 2 : 14, upright ? 14 : 2);
}

void update_ground_shot(Enemy& e, EnemyContext& c) {
  if (e.defeated) {
    spawn(c, make_explosion(px(e), py(e), 1, e.z));
    e.gone = true;
    return;
  }
  const int full_w = e.sub ? e.sub >> 8 : 4, full_h = e.sub ? e.sub & 0xFF : 4;
  play(e, e.step == 0 ? A_SHOT_FORM : A_SHOT_FLY);
  if (e.step == 0) {
    // It forms at the weapon's tip, then flies.
    ++e.delay;
    e.half_w = std::max(1, full_w * e.delay / 12);
    e.half_h = std::max(1, full_h * e.delay / 12);
    if (e.delay >= 12) {
      e.vx = e.flip ? SHOT_SPEED : -SHOT_SPEED;
      e.frame = S_FLY;
      e.step = 1;
    }
    return;
  }
  move(e);
}

// ---------------------------------------------------------------------------
// The flyer.

enum FlyerStep { FS_INIT, FS_IDLE = 2, FS_APPROACH, FS_STRAFE, FS_LAND, FS_GROUND_FIRE, FS_BIG = 8, FS_PICKUP, FS_DOWN = 15,
                 FS_DYING, FS_LEAVE };

void fly_toward(Enemy& e, int angle, fx max) {
  e.aux_vx = std::min(e.aux_vx + FLY_ACCEL, max);
  e.vx = along(e.aux_vx, angle, false);
  e.vy = along(e.aux_vx, angle, true);
  move(e);
}
void brake(Enemy& e, int div) {
  move(e);
  e.vx -= e.vx / div;
  e.vy -= e.vy / div;
}
void flap(Enemy& e, EnemyContext& c) {
  e.frame = ((e.age >> 3) & 1) ? F_FLAP : F_GLIDE;
  if ((e.age % 24) == 0) sound(c, e, sfx::WING_FLAP_B);
}
// Lands on solid ground below its feet: true when down.
bool flyer_land(Enemy& e, const EnemyContext& c) {
  if (!c.room) return py(e) >= c.twin->arena.flyer_max_y;
  const int x = px(e), y = py(e) + CARRY_BELOW;
  if (x < 0 || y < 0 || x >= c.room->pixel_width() || y >= c.room->pixel_height()) return false;
  const Collider k = classify(*c.room, x, y);
  if (k.effects & fx_bits::SOLID) {
    set_py(e, py(e) + k.top);
    e.vx = e.vy = 0;
    return true;
  }
  return false;
}
void flyer_shot(Enemy& e, EnemyContext& c, bool big, int ahead, int dy, int angle_right, int angle_left) {
  const int w = big ? (e.timer2 ? e.timer2 >> 8 : 10) : (e.sub ? e.sub >> 8 : 4);
  const int h = big ? (e.timer2 ? e.timer2 & 0xFF : 10) : (e.sub ? e.sub & 0xFF : 4);
  Enemy s = piece(e, big ? EnemyKind::TwinFlyerBigShot : EnemyKind::TwinFlyerShot, big ? e.attack_timer : e.bite_damage,
                  big ? e.pal2 : e.spin, w, h);
  set_px(s, px(e) + (e.flip ? ahead : -ahead));
  set_py(s, py(e) + dy);
  const int angle = e.flip ? angle_right : angle_left;
  const fx speed = big ? BIG_SHOT : SMALL_SHOT;
  s.vx = along(speed, angle, false);
  s.vy = along(speed, angle, true);
  s.frame = big ? S_BIG : S_SMALL;
  // The fireball pictures point up: turned a quarter back to fly along the
  // angle; the small one drawn narrower (decomp: EntitySmallGaibonProjectile).
  s.rotate = (angle - 0x400) & 0xFFF;
  s.anim_set = SHOT_SET;
  s.palette = s.art_pal = SHOT_PAL;
  if (!big) s.scale_x = 0xC0;
  spawn(c, s);
  sound(c, e, big ? sfx::EXPLODE_B : sfx::EXPLODE_FAST_A);
}

void update_flyer(Enemy& e, EnemyContext& c) {
  static TwinLink fallback;
  TwinLink& L = c.twin ? *c.twin : fallback;
  const TwinArena& a = L.arena;
  const bool rage = e.anchor != 0;

  if (L.meeting) {
    // The first meeting: half its HP (or what would beat it) puts it in a
    // rage, and near the middle of the screen it also crashes, which ends
    // the meeting once it has risen. Leaving, it fetches its partner.
    if (L.flags & twin::GONE) { e.gone = true; return; }
    if (e.step >= FS_APPROACH && e.step < FS_DOWN && (e.hp < e.max_hp / 2 || e.defeated) && !e.crawl) {
      e.crawl = 1;  // checked once, as the original does
      e.anchor = 1;
      if (std::abs(px(e) - c.cam_x - 128) < MEET_MIDDLE || e.defeated) {
        e.hitbox_state = 0;
        go(e, FS_DOWN);
      }
    }
    if ((L.flags & twin::RETREAT) && e.step != FS_LEAVE) {
      e.hitbox_state = 0;
      go(e, FS_LEAVE);
    }
  } else if (e.step && !rage && e.hp < e.max_hp / 2 && e.step < FS_DOWN) {
    L.lifting = L.carrying = false;
    e.anchor = 1;
    go(e, FS_DOWN);
  }
  if (L.meeting) {
    // (nothing beats it at the first meeting)
  } else if (e.defeated && e.step < FS_DOWN) {
    L.lifting = L.carrying = false;
    e.hitbox_state = 0;
    go(e, FS_DOWN);
  } else if (L.ground_catchable && e.step < FS_LAND && e.step >= FS_IDLE) {
    go(e, FS_PICKUP);
  }
  const fx top_speed = rage ? FLY_MAX * 2 : FLY_MAX;
  ++e.delay;
  switch (e.step) {
    case FS_INIT:
      take_look(e, c, FLYER_ID, FLYER_SET, FLYER_PAL);
      e.frame = F_GLIDE;
      go(e, FS_IDLE);
      break;
    case FS_IDLE:
      flap(e, c);
      if (L.meeting) {  // it waits for the player to come near
        if (dist_x(e, c) < MEET_NEAR && std::abs(py(e) - c.player_y) < MEET_NEAR) go(e, FS_APPROACH);
        break;
      }
      if (e.hit_flags) L.flags |= twin::FIGHT_BEGIN;
      if (L.flags & twin::FIGHT_BEGIN) go(e, FS_APPROACH);
      break;
    case FS_APPROACH:
      if (e.step_s == 0) {
        face_player(e, c);
        e.turn = iatan2(c.player_y - 32 - py(e), c.player_x - px(e));
        e.aux_vx = 0;
        e.timer = rage ? APPROACH_TIME / 2 : APPROACH_TIME;
        sub(e, 1);
      }
      if (e.step_s == 1) {
        fly_toward(e, e.turn, top_speed);
        flap(e, c);
        face_player(e, c);
        if (--e.timer <= 0) sub(e, 2);
      } else {
        brake(e, 32);
        flap(e, c);
        if (e.delay >= 24) go(e, FS_STRAFE);
      }
      break;
    case FS_STRAFE:
      if (e.step_s == 0) {
        face_player(e, c);
        const int tx = c.player_x + (player_left(e, c) ? STRAFE_SIDE : -STRAFE_SIDE);
        e.turn = iatan2(c.player_y - STRAFE_ABOVE - py(e), tx - px(e));
        e.aux_vx = 0;
        e.timer = rage ? STRAFE_TIME / 2 : STRAFE_TIME;
        sub(e, 1);
      }
      if (e.step_s == 1) {
        fly_toward(e, e.turn, top_speed);
        e.frame = ((e.age >> 3) & 1) ? F_SHOOT : F_FLAP;
        if ((e.age % 24) == 0) sound(c, e, sfx::WING_FLAP_B);
        if (!(e.timer & (rage ? 7 : 15))) flyer_shot(e, c, false, 12, -2, 0x220, 0x5E0);
        if (--e.timer <= 0) sub(e, 2);
      } else {
        brake(e, 32);
        flap(e, c);
        if (e.delay >= 24) go(e, rage ? FS_BIG : FS_LAND);
      }
      break;
    case FS_LAND:
      switch (e.step_s) {
        case 0:
          e.frame = F_DROP;
          e.vx = e.vy = 0;
          sub(e, 1);
          [[fallthrough]];
        case 1:  // drops freely until near the player's height
          move(e);
          e.vy += LAND_FALL;
          if (c.player_y - py(e) < 48) sub(e, 2);
          break;
        case 2:
          move(e);
          e.vy += LAND_FALL;
          if (flyer_land(e, c)) sub(e, 3);
          break;
        default:
          e.frame = F_LAND;
          if (e.delay >= 22) go(e, FS_GROUND_FIRE);
          break;
      }
      break;
    case FS_GROUND_FIRE:
      if (e.step_s == 0) { face_player(e, c); sub(e, 1); }
      if (e.step_s == 1) {
        e.frame = F_CROUCH_FIRE;
        if (e.delay >= 21) {
          e.timer = rage ? GROUND_FIRE_TIME * 2 : GROUND_FIRE_TIME;
          sub(e, 2);
        }
      } else {
        if (!(e.timer & 0xF)) flyer_shot(e, c, rage, 16, -6, 0, 0x800);
        if (--e.timer <= 0) go(e, FS_APPROACH);
      }
      break;
    case FS_BIG:
      if (e.step_s == 0) {
        e.frame = F_BIG;
        if (e.delay >= 20) {
          flyer_shot(e, c, true, 12, -2, 0x220, 0x5E0);
          e.vy = FX(-2);
          e.vx = e.flip ? FX(-2) : FX(2);  // thrown back by it
          e.timer = 32;
          sub(e, 1);
        }
      } else {
        brake(e, 16);
        flap(e, c);
        if (--e.timer <= 0) go(e, FS_LAND);
      }
      break;
    case FS_PICKUP: {
      const int gx = fx_floor(L.ground_x), gy = fx_floor(L.ground_y);
      switch (e.step_s) {
        case 0:
          e.flip = gx > px(e);
          e.aux_vx = 0;
          sub(e, 1);
          [[fallthrough]];
        case 1: {  // home in on its partner's back
          const int dx = gx - px(e), dy = gy - (py(e) + CARRY_BELOW);
          e.aux_vx = std::min(e.aux_vx + GRAB_ACCEL, GRAB_MAX);
          const int ang = iatan2(dy, dx);
          e.vx = along(e.aux_vx, ang, false);
          e.vy = along(e.aux_vx, ang, true);
          move(e);
          flap(e, c);
          if (std::abs(dx) < 8 && std::abs(dy) < 8) {
            L.lifting = L.carrying = true;
            e.vx = e.vy = 0;
            sub(e, 2);
          } else if (!L.ground_catchable) {
            L.lifting = false;
            go(e, FS_STRAFE);
          }
          break;
        }
        case 2:  // lift it to the top of the screen (the room goes on far above that)
          e.frame = ((e.age >> 3) & 1) ? F_CARRY : F_FLAP;
          if ((e.age % 24) == 0) sound(c, e, sfx::WING_FLAP_B);
          move(e);
          e.vy = std::max(e.vy - FLY_ACCEL, LIFT_MAX);
          L.lifting = L.carrying = true;
          if (py(e) - c.cam_y < LIFT_TOP) {
            e.vx = e.vy = 0;
            e.timer = AIM_TIME;
            sub(e, 3);
          }
          break;
        case 3:  // follow the player along the top of the screen
          e.frame = ((e.age >> 3) & 1) ? F_CARRY : F_FLAP;
          if ((e.age % 24) == 0) sound(c, e, sfx::WING_FLAP_B);
          e.vx += player_left(e, c) ? -FLY_ACCEL : FLY_ACCEL;
          e.vx = std::clamp(e.vx, -FLY_MAX, FLY_MAX);
          move(e);
          L.lifting = false;
          L.carrying = true;
          if (--e.timer <= 0) sub(e, 4);
          break;
        default:  // let go
          L.lifting = L.carrying = false;
          go(e, FS_APPROACH);
          break;
      }
      if (L.carrying) {
        L.carry_x = e.x;
        L.carry_y = e.y + fx_from_int(CARRY_BELOW);
      }
      break;
    }
    case FS_DOWN:
      switch (e.step_s) {
        case 0:
          e.frame = F_DROP;
          e.vx = e.vy = 0;
          sub(e, 1);
          [[fallthrough]];
        case 1:
          move(e);
          e.vy = std::min(e.vy + FX(0.25), FX(6));
          if (flyer_land(e, c) || py(e) >= a.flyer_max_y) {
            if (!L.meeting) sound(c, e, sfx::SLOGRA_PAIN_A);  // its cry (silent at the first meeting)
            sub(e, 2);
          }
          break;
        case 2:
          e.frame = F_DOWN;
          if (e.delay >= 60) {
            if (e.defeated && !L.meeting) {
              sound(c, e, sfx::NOISE_SWEEP_DOWN_A);
              go(e, FS_DYING);
            } else {
              if (!L.meeting) sound(c, e, sfx::SLOGRA_PAIN_A);  // and again as it rises
              e.cycle = 0;
              sub(e, 3);
            }
          }
          break;
        default:  // it rises in a rage: six flickers, then back into the air
          e.frame = (e.delay & 2) ? F_RAGE : F_DOWN;
          if (e.delay >= 8) {
            e.delay = 0;
            if (++e.cycle >= RAGE_CYCLES) {
              if (L.meeting) {  // the first meeting ends here
                L.flags |= twin::RETREAT;
                e.hitbox_state = 0;
                go(e, FS_LEAVE);
              } else {
                go(e, FS_STRAFE);
              }
            }
          }
          break;
      }
      break;
    case FS_LEAVE: {
      // Turns to its partner, homes in on its back, picks it up and climbs
      // away with it until both are out of sight. The castle remembers the
      // meeting from the moment it sets off.
      e.hitbox_state = 0;
      const int gx = fx_floor(L.ground_x), gy = fx_floor(L.ground_y);
      switch (e.step_s) {
        case 0:
          e.flip = gx > px(e);
          e.aux_vx = 0;
          L.flags |= twin::RETREATED;
          sub(e, 1);
          [[fallthrough]];
        case 1: {
          const int dx = gx - px(e), dy = gy - (py(e) + CARRY_BELOW);
          e.aux_vx = std::min(e.aux_vx + GRAB_ACCEL, GRAB_MAX);
          const int ang = iatan2(dy, dx);
          e.vx = along(e.aux_vx, ang, false);
          e.vy = along(e.aux_vx, ang, true);
          move(e);
          flap(e, c);
          if (std::abs(dx) < 8 && std::abs(dy) < 8) {
            e.vx = e.vy = 0;
            L.carrying = true;
            sub(e, 2);
          }
          break;
        }
        default:
          e.frame = ((e.age >> 3) & 1) ? F_CARRY : F_FLAP;
          if ((e.age % 24) == 0) sound(c, e, sfx::WING_FLAP_B);
          move(e);
          e.vy = std::max(e.vy - FLY_ACCEL, LIFT_MAX);
          L.carrying = true;
          if (py(e) < c.cam_y - LEAVE_ABOVE) {
            L.flags |= twin::GONE;
            L.carrying = false;
            e.gone = true;
            return;
          }
          break;
      }
      if (L.carrying) {
        L.carry_x = e.x;
        L.carry_y = e.y + fx_from_int(CARRY_BELOW);
      }
      break;
    }
    case FS_DYING:
      e.frame = F_CRUMBLE;
      if (e.step_s == 0) { e.timer = CRUMBLE_TIME; sound(c, e, sfx::EXPLODE_SMALL); sub(e, 1); }
      if (!(e.timer & 7)) {
        sound(c, e, sfx::SMALL_FLAME_IGNITE);
        Enemy p;
        p.kind = EnemyKind::PuffOpaque;
        set_px(p, px(e) + (c.rnd() & 63) - 32);
        set_py(p, py(e) + CARRY_BELOW);
        p.z = e.z + 1;
        p.hitbox_state = 0;
        p.half_w = p.half_h = 0;
        p.flags = eflag::DESTROY_BARELY_OFF | eflag::DESTROY_OFF;
        spawn(c, p);
      }
      if (--e.timer <= 0) {
        L.flags |= twin::FLYER_DEAD;
        e.gone = true;
        return;
      }
      break;
  }
  if (!e.defeated && e.step != FS_LEAVE) {
    if (e.vx > 0 && px(e) > a.flyer_max_x) set_px(e, a.flyer_max_x);
    if (e.vx < 0 && px(e) < a.flyer_min_x) set_px(e, a.flyer_min_x);
    if (e.vy > 0 && py(e) > a.flyer_max_y) set_py(e, a.flyer_max_y);
  }
  // The picture follows the step.
  {
    const int flight = rage ? A_FLAP_FAST : A_FLAP;
    switch (e.step) {
      case FS_APPROACH: play(e, flight); break;
      case FS_STRAFE: play(e, e.step_s == 1 ? A_FLAP_SHOOT : flight); break;
      case FS_LAND:
        if (e.step_s < 3) hold(e, FLYER_DROP_FRAME); else play(e, A_LAND);
        break;
      case FS_GROUND_FIRE: play(e, A_GROUND_SHOOT); break;
      case FS_BIG: play(e, e.step_s == 0 ? A_BIG : flight); break;
      case FS_PICKUP: play(e, e.step_s >= 2 ? A_FLAP_CARRY : flight); break;
      case FS_LEAVE: play(e, e.step_s >= 2 ? A_FLAP_CARRY : flight); break;
      case FS_DOWN:
        if (e.step_s < 2) {
          hold(e, FLYER_DROP_FRAME);
        } else if (e.step_s == 2) {
          play(e, A_LAND_DOWN);
        } else {
          // Rising in a rage: its palette steps on with each flicker, and
          // keeps the last one (EInit's palette + 1 .. + 6).
          play(e, A_RAGE);
          set_palette(e, e.art_pal + std::min(e.cycle + 1, RAGE_CYCLES));
        }
        break;
      case FS_DYING:
        if (e.art_anim != -1 && play(e, A_DEATH)) {
          hold(e, FLYER_BONES_FRAME);
          set_palette(e, e.art_pal);
        }
        break;
      default: play(e, flight); break;
    }
  }
  switch (e.frame) {
    case F_LAND: case F_CROUCH_FIRE: case F_DOWN: case F_RAGE: case F_CRUMBLE: box(e, -2, 6, 16, 22); break;
    case F_CARRY: box(e, 0, -6, 15, 18); break;
    default: box(e, -2, -2, 15, 24); break;
  }
  if (e.step == FS_DYING) e.hitbox_state = 0;
}

void update_flyer_shot(Enemy& e, EnemyContext& c, bool big) {
  if (e.defeated) {
    spawn(c, make_explosion(px(e), py(e), big ? 1 : 0, e.z));
    e.gone = true;
    return;
  }
  move(e);
  play(e, big ? A_BIG_SHOT : A_SMALL_SHOT);
  if (big && !(c.timer & 3)) {
    Enemy t = piece(e, EnemyKind::TwinTrail, 0, 0, e.half_w, e.half_h);
    t.vx = t.vy = 0;
    t.timer = 13;
    // A fading flash where it was (decomp: EntityLargeGaibonProjectile,
    // params 1): added in, shrinking across and dimming.
    t.rotate = e.rotate;
    t.anim_set = TRAIL_SET;
    t.palette = t.art_pal = TRAIL_PAL;
    t.blend = blend_mode::ADD;
    t.opacity = 0x80;
    t.frame = S_TRAIL;
    t.z = e.z - 1;
    spawn(c, t);
  }
}

void update_trail(Enemy& e) {
  if (play(e, A_TRAIL) || --e.timer <= 0) { e.gone = true; return; }
  e.opacity = std::max(0, e.opacity - 2);
  e.scale_x = std::max(0, e.scale_x - 4);
  e.half_w = std::max(1, e.half_w - (e.timer & 1));
  e.half_h = std::max(1, e.half_h - (e.timer & 1));
}

}  // namespace

void update_twin_entity(Enemy& e, EnemyContext& c) {
  switch (e.kind) {
    case EnemyKind::TwinGround: update_ground(e, c); break;
    case EnemyKind::TwinFlyer: update_flyer(e, c); break;
    case EnemyKind::TwinWeapon: update_weapon(e, c); break;
    case EnemyKind::TwinGroundShot: update_ground_shot(e, c); break;
    case EnemyKind::TwinFlyerShot: update_flyer_shot(e, c, false); break;
    case EnemyKind::TwinFlyerBigShot: update_flyer_shot(e, c, true); break;
    case EnemyKind::TwinTrail: update_trail(e); break;
    default: break;
  }
}

void keep_twins_in_view(std::vector<Enemy>& enemies, TwinLink& link, int cam_y) {
  // The lift ends within one frame's climb of its row.
  const int highest = cam_y + LIFT_TOP + fx_floor(LIFT_MAX);
  for (Enemy& e : enemies) {
    if (e.gone || e.kind != EnemyKind::TwinFlyer || e.step == FS_LEAVE || py(e) >= highest) continue;
    set_py(e, highest);
    if (!link.carrying) continue;
    link.carry_y = e.y + fx_from_int(CARRY_BELOW);
    for (Enemy& held : enemies)
      if (!held.gone && held.kind == EnemyKind::TwinGround) held.y = link.carry_y;
  }
}

}  // namespace rq
