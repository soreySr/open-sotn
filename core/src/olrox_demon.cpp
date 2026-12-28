// What Olrox changes into: a demon as tall as the hall, put together out of
// flat pieces that hang on his joints. Our own implementation of how the
// original's boss/bo0 behaves, told from the disc's program; every number it
// keeps as data is an olrox_demon.* game table.
//
// The main body (EnemyKind::OlroxDemon) does all the thinking and carries
// the pose, the parts about him (OlroxDemonPart) are only boxes that pass
// what strikes them on; his hands can be cut off, and grow back. He stands
// on one leg at a time: the other is swung by its angles, and once its foot
// comes down in front of the first (or behind it) that is the one he stands
// on. He strides at Alucard and away from him in turn, and between that
// claws at him, leaps with a claw from below, burns the floor with a beam
// or spits fire. The weaker he is the more of both.
#include <algorithm>
#include <cstdlib>
#include <cstring>

#include "enemy_tools.h"
#include "olrox_fight.h"
#include "requiem/game_tables.h"
#include "requiem/sfx_ids.h"
#include "requiem/sprites.h"

namespace rq {

using namespace tools;
using olrox::Arm;
using olrox::Demon;
using olrox::Leg;
using olrox::on;
using olrox::raise;

namespace {

constexpr int SOLES = 0x1CC;        // where his feet come down
constexpr int THIGH = 28, SHIN = 42;
constexpr int DEPTH = 0xA0;         // his draw priority

const GameTable<int16_t> kAim("olrox_demon.aim", 16);        // a beam: lean, lean once it burns, the head's angle, -
const GameTable<int16_t> kSpray("olrox_demon.spray", 16);    // fire, by how hurt he is: frames, reach, speed, wait
const GameTable<uint8_t> kHeadIdle("olrox_demon.head_idle", 20);
const GameTable<uint8_t> kHeadHurt("olrox_demon.head_hurt", 20);
const GameTable<uint8_t> kHeadRoar("olrox_demon.head_roar", 20);
const GameTable<int16_t> kTail("olrox_demon.tail", 64);      // eight poses of eight joints
const GameTable<uint8_t> kFire("olrox_demon.fire", 20);
const GameTable<int16_t> kFireSpeed("olrox_demon.fire_speed", 4);

enum : int {
  SETUP, SETTLE, CHOOSE, ADVANCE, RETREAT, CLAW, BEAM, SPRAY, ROAR, TURN, FLINCH, LEAP_BACK, UPPERCUT, DYING
};
enum : int { PART_FOOT_FAR, PART_FOOT_NEAR, PART_KNEE_FAR, PART_KNEE_NEAR, PART_TAIL, PART_SHOULDER, PART_HEAD, PARTS };
enum : int { FAR_SIDE, NEAR_SIDE };
enum : int { HEAD_IDLE = 1, HEAD_AIM, HEAD_BEAM, HEAD_TAKE_AIM, HEAD_ROAR, HEAD_DOWN, HEAD_HURT, HEAD_DEAD, HEAD_SPRAY, HEAD_STILL };
enum : int {
  ARMS_HELD = 1, ARMS_IDLE, ARMS_WIND_UP, ARMS_SLASH, ARMS_DRAW_IN, ARMS_BRACE, ARMS_ROAR, ARMS_TURN, ARMS_GUARD,
  ARMS_DEAD, ARMS_CROUCH, ARMS_UPPERCUT, ARMS_FOLLOW, ARMS_LANDED, ARMS_HURT
};
enum : int { TAIL_SWAY = 3, TAIL_LOW, TAIL_STILL, TAIL_WHIP, TAIL_UP, TAIL_BACK, TAIL_LASH };

// ---- Joints ----

bool toward(int& at, int to, int step) {
  at += std::clamp(to - at, -step, step);
  return at == to;
}
// The same, but it takes 16 frames to get up to that speed.
bool ease_to(int& at, int& speed, int to, int step) {
  if (at == to) {
    speed = 0;
    return true;
  }
  const int push = std::max(1, step / 16);
  speed = std::clamp(speed + (at < to ? push : -push), -step, step);
  const bool there = (to - at) * (to - at - speed) <= 0;
  if (!there) {
    at += speed;
    return false;
  }
  at = to;
  speed = 0;
  return true;
}
bool lean_to(Demon& d, int to, int step) { return ease_to(d.lean, d.lean_speed, to, step); }
bool bend(Leg& l, int thigh, int shin, int step) {
  const bool a = toward(l.thigh, thigh, step), b = toward(l.shin, shin, step);
  return a && b;
}

struct Pose { int thigh, shin, step; };
// The stages of a stride, one after another.
template <size_t N> void stride(Leg& l, const Pose (&poses)[N]) {
  if (l.stage < int(N) && bend(l, poses[l.stage].thigh, poses[l.stage].shin, poses[l.stage].step)) ++l.stage;
}
constexpr Pose kSwingAhead[] = {{-0x400, 0x200, 0x18}, {-0x400, -0x40, 0x20}, {-0x300, -0x40, 0x20}};
constexpr Pose kPushAhead[] = {{-0x40, 0x40, 0x1C}, {-0x100, 0x300, 0x18}};
constexpr Pose kSwingBack[] = {{-0x200, 0x300, 0x18}, {0, 0x280, 0x1C}, {0x80, 0x180, 0x18}};
constexpr Pose kPushBack[] = {{-0x80, 0x80, 0x1C}, {-0x100, 0, 0x18}, {-0x280, -0xC0, 0x14}};
constexpr Pose kDeadSwing[] = {{-0x400, 0x200, 8}, {-0x400, -0x40, 8}, {-0x300, -0x40, 0xC}};
constexpr Pose kDeadPush[] = {{-0x40, 0x40, 8}, {-0x100, 0x380, 0x14}};

// Both legs through a list of poses, the one he stands on first; true once
// the last is reached.
struct Stance { Pose stand, other; };
template <size_t N> bool stances(Demon& d, const Stance (&list)[N]) {
  Leg& stand = d.leg[d.planted];
  Leg& other = d.leg[d.planted ^ 1];
  const Stance& s = list[std::min(stand.stage, int(N) - 1)];
  const bool a = bend(stand, s.stand.thigh, s.stand.shin, s.stand.step);
  const bool b = bend(other, s.other.thigh, s.other.shin, s.other.step);
  if (!a || !b) return false;
  if (stand.stage + 1 >= int(N)) return true;
  ++stand.stage;
  return false;
}
constexpr Stance kSpring[] = {{{-0x180, 0, 0x20}, {0x80, 0x280, 0x20}},
                              {{-0x200, -0x100, 0x40}, {-0x100, 0x280, 0x40}},
                              {{-0x280, -0x200, 0x60}, {-0x180, 0x300, 0x40}}};
constexpr Stance kWindUp[] = {{{-0x1C0, 0x280, 0x10}, {-0x380, 0x140, 0x10}}};
constexpr Stance kLunge[] = {{{-0x60, 0x340, 0x18}, {-0x500, 0x80, 0x20}}, {{-0x40, 0x340, 0x18}, {-0x3C0, 0xE0, 0x20}}};
constexpr Stance kCrouch[] = {{{-0x2C0, 0x2C0, 0x28}, {-0x100, 0x3C0, 0x38}}};
constexpr Stance kJump[] = {{{-0x40, 0x40, 0x60}, {-0x200, 0x280, 0x50}}};
constexpr Stance kRecover[] = {{{-0x200, 0x200, 0x60}, {-0x200, 0x180, 0x40}}};
constexpr Stance kStamp[] = {{{-0x80, 0x80, 0x20}, {0, 0x180, 0xC}}, {{-0x300, 0, 0x28}, {0x80, 0x100, 0xC}}};
constexpr Stance kTurning[] = {{{-0x40, 0x40, 0x20}, {-0x100, 0x100, 0x20}}};

// Angles are measured on him facing left; facing right he is the mirror of
// that. A way `length` px long at `angle` from the vertical, down.
int side(const Enemy& e) { return e.flip ? -1 : 1; }
int across(const Enemy& e, int angle, int length) { return side(e) * length * isin(angle) * 16; }  // fx
int down(int angle, int length) { return length * icos(angle) * 16; }

void hang_leg(const Enemy& e, Leg& l, fx hip_x, fx hip_y) {
  l.knee_x = hip_x + across(e, l.thigh, THIGH);
  l.knee_y = hip_y + down(l.thigh, THIGH);
  l.foot_x = l.knee_x + across(e, l.shin, SHIN);
  l.foot_y = l.knee_y + down(l.shin, SHIN);
  l.ahead = -side(e) * (l.foot_x - hip_x);
}

// The whole of him from the foot he stands on up, then the other leg down.
void stand(Enemy& e, Demon& d) {
  Leg& l = d.leg[d.planted];
  l.knee_x = l.foot_x - across(e, l.shin, SHIN);
  l.knee_y = l.foot_y - down(l.shin, SHIN);
  const fx hip_x = l.knee_x - across(e, l.thigh, THIGH), hip_y = l.knee_y - down(l.thigh, THIGH);
  l.ahead = -side(e) * (l.foot_x - hip_x);
  e.x = hip_x;
  e.y = hip_y - fx_from_int(4);
  hang_leg(e, d.leg[d.planted ^ 1], hip_x, hip_y);
}
void fly(Enemy& e, Demon& d) {
  drift(e);
  e.vy += 0x2800;
  for (Leg& l : d.leg) hang_leg(e, l, e.x, e.y);
}
bool treads(const Leg& l) { return fx_floor(l.foot_y) >= SOLES; }
// The other foot is down: from now on he stands on it.
void change_feet(Demon& d) {
  d.planted ^= 1;
  d.leg[d.planted].foot_y = fx_from_int(SOLES);
  d.leg[0].stage = d.leg[1].stage = 0;
}
void step_noise(EnemyContext& c) { c.sfx(sfx::STOMP_HARD_B); }
int foremost(const Demon& d) { return d.leg[1].ahead < d.leg[0].ahead ? 0 : 1; }

// ---- What the parts of him do ----

void set_head(Demon& d, int what) {
  d.head = what;
  d.head_stage = 0;
}
void set_arms(Demon& d, int what) {
  d.arms = what;
  d.arms_stage = 0;
}
void set_tail(Demon& d, int what) { d.tail = what; }

struct ArmPose { int far_upper, far_fore, far_step, near_upper, near_fore, near_step; };
bool pose_arms(Demon& d, const ArmPose& p, int near_fore_step = 0) {
  Arm& f = d.arm[FAR_SIDE];
  Arm& n = d.arm[NEAR_SIDE];
  const bool a = ease_to(f.upper, f.upper_speed, p.far_upper, p.far_step);
  const bool b = ease_to(f.fore, f.fore_speed, p.far_fore, p.far_step);
  const bool s = ease_to(n.upper, n.upper_speed, p.near_upper, p.near_step);
  const bool t = ease_to(n.fore, n.fore_speed, p.near_fore, near_fore_step ? near_fore_step : p.near_step);
  return a && b && s && t;
}

enum : int { OPEN = 0x1D, CLAWED = 0x1F, FAR_OPEN = 0x21, FAR_CLAWED = 0x20 };  // the hands' pictures

void work_arms(Enemy& e, Demon& d, EnemyContext& c) {
  Arm& near = d.arm[NEAR_SIDE];
  Arm& far = d.arm[FAR_SIDE];
  const auto hands = [&](int n, int f) { near.hand = n; far.hand = f; };
  const auto draw_in = [&] { near.stretch = std::max(0, near.stretch - 0xC); };
  if (e.step != DYING && (near.gone || far.gone) && d.arms != ARMS_DEAD && d.arms != ARMS_GUARD) set_arms(d, ARMS_GUARD);
  d.turned = d.arms >= ARMS_ROAR;
  d.swing = 0;
  switch (d.arms) {
    case ARMS_IDLE:
      hands(OPEN, FAR_OPEN);
      if (pose_arms(d, d.arms_stage ? ArmPose{0, -0x280, 0x10, 0x80, -0x300, 0x10}
                                    : ArmPose{0x100, -0x300, 0x10, -0x40, -0x200, 0x10}))
        d.arms_stage ^= 1;
      break;
    case ARMS_WIND_UP:
      hands(CLAWED, FAR_CLAWED);
      if (pose_arms(d, {0x100, -0x280, 0x10, 0x100, -0x300, 0x10})) set_arms(d, ARMS_HELD);
      break;
    case ARMS_SLASH: {
      hands(CLAWED, FAR_CLAWED);
      d.swing = 1;
      const bool there = pose_arms(d, {0x200, -0x300, 0x60, -0x240, -0x240, 0x60});
      if (near.upper < 0x80 && near.upper >= -0x80) d.swing = 3;  // swung past without striking
      if (!there) break;
      if (near.stretch < 0x60) {
        near.stretch += 0x10;
        break;
      }
      noise(c, e, sfx::MEDUSA_WEAPON_SWING);
      set_arms(d, ARMS_DRAW_IN);
      break;
    }
    case ARMS_DRAW_IN:
      draw_in();
      if (near.stretch == 0) set_arms(d, ARMS_HELD);
      break;
    case ARMS_BRACE:
      hands(CLAWED, FAR_CLAWED);
      if (pose_arms(d, {0, -0x380, 0x20, 0x80, -0x280, 0x20})) set_arms(d, ARMS_HELD);
      break;
    case ARMS_ROAR:
      hands(OPEN, FAR_CLAWED);
      if (pose_arms(d, {0, -0x200, 0x10, 0x100, -0x100, 0x10})) set_arms(d, ARMS_HELD);
      break;
    case ARMS_TURN:
      hands(CLAWED, FAR_OPEN);
      if (pose_arms(d, {0, -0x140, 0x20, 0x180, -0x100, 0x20})) set_arms(d, ARMS_HELD);
      break;
    case ARMS_GUARD: {  // the whole arm goes behind him until the lost hand has grown back
      hands(OPEN, FAR_CLAWED);
      const bool only_far = far.gone && !near.gone, only_near = near.gone && !far.gone;
      const bool there = pose_arms(d, {only_far ? 0 : 0x200, -0x100, only_far ? 0x18 : 0x10, only_near ? 0 : 0x200, -0x100,
                                       only_near ? 0x18 : 0x10});
      if (there && !far.gone && !near.gone) set_arms(d, ARMS_IDLE);
      break;
    }
    case ARMS_DEAD:
      hands(OPEN, FAR_OPEN);
      if (d.arms_stage == 0) {
        if (d.bones) d.arms_stage = 1;
      } else if (d.arms_stage == 1) {
        if (pose_arms(d, {-0x100, -0x400, 0x10, -0x200, -0x300, 0x10}) || d.bones > 1) d.arms_stage = 2;
      } else {
        pose_arms(d, {0x100, -0x200, 0xA, 0, -0x100, 6});
      }
      break;
    case ARMS_CROUCH:
      hands(CLAWED, FAR_CLAWED);
      if (pose_arms(d, {-0x200, -0x400, 0x20, 0x280, -0x200, 0x18})) set_arms(d, ARMS_HELD);
      break;
    case ARMS_UPPERCUT:
      hands(OPEN, FAR_OPEN);
      d.swing = 2;
      if (near.stretch < 0x40) near.stretch += 8;
      if (pose_arms(d, {0x180, -0x200, 0x40, -0x500, -0x780, 0x60}, 0x78)) set_arms(d, ARMS_HELD);
      break;
    case ARMS_FOLLOW:
      hands(CLAWED, FAR_OPEN);
      draw_in();
      if (pose_arms(d, {0x100, -0x80, 0x40, 0x100, -0x200, 0x40}, 0x50)) set_arms(d, ARMS_HELD);
      break;
    case ARMS_LANDED:
      hands(CLAWED, FAR_CLAWED);
      draw_in();
      if (pose_arms(d, {0x100, -0x300, 0x20, -0x80, -0x200, 0x20})) set_arms(d, ARMS_HELD);
      break;
    case ARMS_HURT:
      hands(OPEN, FAR_CLAWED);
      if (pose_arms(d, {0, -0x200, 0x20, 0x80, -0x100, 0x20})) set_arms(d, ARMS_HELD);
      break;
    default: break;
  }
}

void work_tail(Demon& d) {
  d.tail_size = std::min(0x1000, d.tail_size + 0x200);
  if (!kTail.loaded() || d.tail_size < 0x1000) return;
  // Which of the eight poses, how fast, and whether it gathers speed.
  int pose = 0, step = 0;
  switch (d.tail) {
    case TAIL_SWAY: pose = d.tail_stage; step = 0x20; break;
    case TAIL_LASH: pose = 2 + d.tail_stage; step = 0x40; break;
    case TAIL_LOW: pose = 4; step = 0x20; break;
    case TAIL_WHIP: pose = 5; step = 0x60; break;
    case TAIL_UP: pose = 6; step = 0x80; break;
    case TAIL_BACK: pose = 7; step = 0x60; break;
    default: return;
  }
  bool there = true;
  for (int n = 0; n < olrox::TAIL_JOINTS; ++n) {
    const int to = kTail[size_t(pose * olrox::TAIL_JOINTS + n)];
    if (!(d.tail == TAIL_LASH ? toward(d.tail_at[n], to, step) : ease_to(d.tail_at[n], d.tail_speed[n], to, step))) there = false;
  }
  if (there && (d.tail == TAIL_SWAY || d.tail == TAIL_LASH)) d.tail_stage ^= 1;
}

int play_head(Demon& d, const uint8_t* pairs) { return play_pairs(d.head_pose, d.head_timer, d.head_frame, pairs); }

// The head's angle once it looks along a line; it hangs an eighth of a turn
// below where it points.
constexpr int kHeadHang = 0x100;

Enemy mouth(const EnemyContext& c, const Enemy& e, const Demon& d, EnemyKind kind, const char* name, int params) {
  Enemy s = child_of(c, e, kind, name, params);
  s.x = fx_from_int(d.head_x);
  s.y = fx_from_int(d.head_y);
  s.flip = e.flip;
  s.spin = d.head_turn - kHeadHang;
  return s;
}

void work_head(Enemy& e, Demon& d, EnemyContext& c) {
  switch (d.head) {
    case HEAD_IDLE:
      play_head(d, kHeadIdle);
      toward(d.head_turn, -0x80, 8);
      break;
    case HEAD_HURT:
      if (!play_head(d, kHeadHurt)) d.head_pose = d.head_timer = 0;
      toward(d.head_turn, 0xC0, 8);
      if (d.head_timer == 0 && d.head_pose % 4 == 0) c.sfx(sfx::OLROX_MONSTER_PAIN);
      break;
    case HEAD_DOWN:
      d.head_frame = 1;
      toward(d.head_turn, -0x100, 0x20);
      break;
    case HEAD_ROAR:
      if (!toward(d.head_turn, 0x180, 0x10)) {
        d.head_pose = d.head_timer = 0;
        break;
      }
      if (!play_head(d, kHeadRoar)) {
        d.wait = 0;
        set_head(d, HEAD_IDLE);
        break;
      }
      if (d.head_pose == 2 && d.head_timer == 0) c.sfx(sfx::OLROX_MONSTER_PAIN);
      if (d.head_pose >= 3) d.head_x += d.head_timer & 2 ? 1 : -1;
      break;
    case HEAD_AIM:
      d.head_frame = 2;
      if (!toward(d.head_turn, kAim[size_t(d.volley * 4 + 2)], 0x10)) break;
      d.fired = 1;
      set_head(d, HEAD_BEAM);
      emit(c, mouth(c, e, d, EnemyKind::OlroxBeam, "olrox_beam", d.volley & 1));
      break;
    case HEAD_BEAM:  // the beam turns it, and lets it go (update_beam)
      d.head_frame = 3;
      break;
    case HEAD_TAKE_AIM: {
      d.head_frame = 4;
      if (d.head_stage == 0) {
        const int dx = side(e) * (d.head_x - c.player_x), dy = d.head_y - c.player_y;
        int at_him = iatan2(-dy, dx);
        if (at_him & 0x800) at_him -= 0x1000;
        const int to = -at_him + kHeadHang;
        d.aim = to > 0x380 ? 0x380 : to < -0x180 ? 0x180 : to;
        d.head_stage = 1;
      }
      const bool looks = toward(d.head_turn, d.aim, 0x20), leans = lean_to(d, -(d.aim + 0x180) / 2, 0x20);
      if (!looks || !leans) break;
      d.fired = 1;
      set_head(d, HEAD_SPRAY);
      break;
    }
    case HEAD_SPRAY: {
      const auto row = [&](int n) { return int(kSpray[size_t(d.level * 4 + n)]); };
      if (d.head_stage == 0) {
        d.head_stage = 1;
        d.count = std::max(1, row(0));
        d.wait = std::max(1, row(3));
        d.swing_back = 0;
      }
      if (--d.wait <= 0) {
        d.wait = std::max(1, row(3));
        emit(c, mouth(c, e, d, EnemyKind::OlroxFire, "olrox_fire", d.level));
      }
      d.head_turn += d.swing_back ? row(2) : -row(2);
      if (d.head_turn < std::max(-0x180, d.aim - row(1))) d.swing_back = 1;
      if (d.head_turn > std::min(0x380, d.aim + row(1))) d.swing_back = 0;
      d.lean = -(d.head_turn + 0x180) / 2;
      if (--d.count > 0) break;
      set_head(d, HEAD_IDLE);
      d.fired = 0;
      break;
    }
    default:
      d.head_frame = d.head == HEAD_DEAD && d.bones > 1 ? 3 : 1;
  }
  if (d.head < HEAD_DEAD && d.head > 0 && (c.rnd() & 0x3F) == 0) emit(c, mouth(c, e, d, EnemyKind::OlroxDrool, "", 0x10 + (c.rnd() & 7)));
}

// ---- What he does ----

int room_ahead(const Enemy& e) { return e.flip ? olrox::HALL_W - px(e) : px(e); }

void idle(Demon& d) {
  set_arms(d, ARMS_IDLE);
  set_head(d, HEAD_IDLE);
}

int choose(const Enemy& e, Demon& d, const EnemyContext& c) {
  constexpr int kCrowded = 0x80, kReach = 0x60, kLedge = 0x41;
  const int away = gap_x(e, c), room = room_ahead(e), above = py(e) - c.player_y;
  const bool faces_him = e.flip == !he_is_left(e, c);
  d.alternate ^= 1;
  if (!d.alternate) {  // every other time he moves
    if (away < kCrowded) return room < 0x180 ? RETREAT : ADVANCE;
    if (faces_him) return room < 0xD1 ? RETREAT : ADVANCE;
    return room < 0x100 ? TURN : LEAP_BACK;
  }
  if (!faces_him) return TURN;
  const bool heads = c.rnd() & 1;
  if (away < kReach) return above > 0 ? UPPERCUT : heads ? CLAW : BEAM;
  return above >= kLedge || heads ? SPRAY : BEAM;
}

// One stride after another: ahead, or back.
void walk(Enemy& e, Demon& d, EnemyContext& c) {
  constexpr int kStrides = 2, kClosest = 0xC0, kFurthest = 0x180;
  const bool back = e.step != ADVANCE;
  const auto done = [&] { return back ? room_ahead(e) > kFurthest : room_ahead(e) < kClosest; };
  const auto over = [&] {
    if (e.step == FLINCH) set_tail(d, TAIL_SWAY);
    go(e, CHOOSE);
  };
  if (e.step_s == 0) {
    if (done()) return over();
    set_arms(d, e.step == FLINCH ? ARMS_HURT : ARMS_IDLE);
    set_head(d, e.step == FLINCH ? HEAD_HURT : HEAD_IDLE);
    set_tail(d, e.step == FLINCH ? TAIL_LASH : TAIL_SWAY);
    d.strides = 0;
    e.step_s = 1;
  }
  if (e.step != FLINCH && room_ahead(e) < kFurthest && (e.hit_flags & 3) >= 2) return go(e, FLINCH);
  Leg& stands = d.leg[d.planted];
  Leg& swings = d.leg[d.planted ^ 1];
  if (back) {
    if (stands.stage == 0) d.lean -= 0x10 * (d.lean >= -0xFF);
    else if (stands.stage == 2) d.lean += 0x10 * (d.lean < 0x100);
    stride(stands, kPushBack);
    stride(swings, kSwingBack);
  } else {
    if (stands.stage == 0) d.lean -= 0xC * (d.lean >= -0xFF);
    else if (stands.stage == 1) d.lean += 8 * (d.lean < 0x100);
    stride(stands, kPushAhead);
    stride(swings, kSwingAhead);
  }
  stand(e, d);
  if (!treads(swings) || (back ? swings.ahead >= stands.ahead : swings.ahead <= stands.ahead)) return;
  step_noise(c);
  ++d.strides;
  change_feet(d);
  if (done() || d.strides >= kStrides) over();
}

void leap_back(Enemy& e, Demon& d, EnemyContext& c) {
  switch (e.step_s) {
    case 0:
      d.planted = foremost(d);
      d.leg[0].stage = d.leg[1].stage = 0;
      e.step_s = 1;
      [[fallthrough]];
    case 1:
      if (!stances(d, kSpring)) return stand(e, d);
      stand(e, d);
      e.vx = side(e) * FX(4);
      e.vy = -FX(3);
      set_tail(d, TAIL_BACK);
      e.step_s = 2;
      return;
    default:
      fly(e, d);
      bend(d.leg[d.planted ^ 1], -0x300, -0x180, 0x28);
      bend(d.leg[d.planted], -0x280, 0x180, 0x28);
      if (!treads(d.leg[d.planted])) return;
      step_noise(c);
      c.sfx(sfx::START_SLAM_B);
      d.leg[d.planted].foot_y = fx_from_int(SOLES);
      d.leg[0].stage = d.leg[1].stage = 0;
      set_tail(d, TAIL_SWAY);
      go(e, ADVANCE);
  }
}

bool a_hand_is_gone(const Demon& d) { return d.arm[0].gone || d.arm[1].gone; }

void claw(Enemy& e, Demon& d, EnemyContext&) {
  if (a_hand_is_gone(d) && e.step_s < 3) {
    d.torso = 0;
    set_head(d, HEAD_IDLE);
    return go(e, CHOOSE);
  }
  switch (e.step_s) {
    case 0:
      set_arms(d, ARMS_WIND_UP);
      set_head(d, HEAD_DOWN);
      d.torso = 2;
      d.planted = foremost(d) ^ 1;
      d.leg[0].stage = d.leg[1].stage = 0;
      e.step_s = 1;
      break;
    case 1: {
      lean_to(d, -0x100, 0xC);
      const bool ready = stances(d, kWindUp);
      if (ready && d.arms == ARMS_HELD) {
        set_arms(d, ARMS_SLASH);
        e.step_s = 2;
      }
      break;
    }
    case 2: {
      const bool leant = lean_to(d, 0x180, 0x40), there = stances(d, kLunge);
      if (leant && there && d.arms == ARMS_HELD) e.step_s = 3;
      break;
    }
    default:
      idle(d);
      d.torso = 0;
      d.leg[0].stage = d.leg[1].stage = 0;
      go(e, CHOOSE);
  }
  stand(e, d);
}

void uppercut(Enemy& e, Demon& d, EnemyContext& c) {
  switch (e.step_s) {
    case 0:
      set_arms(d, ARMS_CROUCH);
      set_head(d, HEAD_STILL);
      d.torso = 2;
      d.planted = foremost(d);
      d.leg[0].stage = d.leg[1].stage = 0;
      e.step_s = 1;
      break;
    case 1: {
      if (a_hand_is_gone(d)) {
        d.torso = 0;
        set_head(d, HEAD_IDLE);
        go(e, CHOOSE);
        break;
      }
      lean_to(d, 0, 0xC);
      const bool ready = stances(d, kCrouch);
      if (!ready || d.arms != ARMS_HELD) break;
      set_arms(d, ARMS_UPPERCUT);
      set_tail(d, TAIL_WHIP);
      e.step_s = 2;
      break;
    }
    case 2: {
      lean_to(d, 0, 0xC);
      if (!stances(d, kJump)) break;
      stand(e, d);
      const int room = room_ahead(e);
      e.vx = room < 0xC0 ? 0 : -side(e) * (room < 0x100 ? FX(0.5) : FX(1));
      e.vy = -FX(6);
      d.torso = 3;
      e.step_s = 3;
      return;
    }
    case 3:
      fly(e, d);
      lean_to(d, -0x100, 0x30);
      bend(d.leg[d.planted], -0x80, 0x100, 0x10);
      bend(d.leg[d.planted ^ 1], -0x280, 0x280, 0x10);
      toward(d.head_turn, 0x80, 8);
      if (e.vy <= -FX(1)) return;
      d.planted ^= 1;
      e.step_s = 4;
      return;
    case 4: {
      fly(e, d);
      lean_to(d, 0x100, 0x20);
      bend(d.leg[d.planted], -0x180, -0x100, 0x18);
      bend(d.leg[d.planted ^ 1], -0x340, 0x2C0, 0x18);
      if (d.arms != ARMS_FOLLOW && d.arms != ARMS_HELD) set_arms(d, ARMS_FOLLOW);
      d.head_turn = std::max(-0x200, d.head_turn - 0x40);
      Leg& lands = d.leg[d.planted];
      if (!treads(lands)) return;
      lands.foot_y = fx_from_int(SOLES);
      d.leg[0].stage = d.leg[1].stage = 0;
      if (c.shake) *c.shake = true;
      c.sfx(sfx::START_SLAM_B);
      set_arms(d, ARMS_LANDED);
      set_tail(d, TAIL_SWAY);
      d.torso = 0;
      e.vx = e.vy = 0;
      e.step_s = 5;
      break;
    }
    case 5:
      lean_to(d, 0, 0x10);
      toward(d.head_turn, 0, 0x100);
      if (stances(d, kRecover)) e.step_s = 6;
      break;
    default:
      idle(d);
      d.torso = 0;
      go(e, CHOOSE);
  }
  stand(e, d);
}

int how_hurt(const Enemy& e) { return std::clamp(3 - e.hp / (std::max(1, e.max_hp) / 4 + 1), 0, 3); }

void beams(Enemy& e, Demon& d) {
  switch (e.step_s) {
    case 0:
      set_arms(d, ARMS_BRACE);
      set_head(d, HEAD_AIM);
      d.level = how_hurt(e);
      d.volley = d.fired = 0;
      e.step_s = 1;
      break;
    case 1:
      lean_to(d, kAim[size_t(d.volley * 4)], 0x10);
      if (d.fired) e.step_s = 2;
      break;
    case 2:
      lean_to(d, kAim[size_t(d.volley * 4 + 1)], 0x10);
      d.torso = 0;
      if (d.fired) break;
      ++d.volley;
      if (d.volley > d.level || ((d.volley & 1) && room_ahead(e) < 0xF8)) {
        e.step_s = 3;
        break;
      }
      set_head(d, HEAD_AIM);
      e.step_s = 1;
      break;
    default:
      idle(d);
      go(e, CHOOSE);
  }
  stand(e, d);
}

void spray(Enemy& e, Demon& d) {
  if (e.step_s == 0) {
    set_arms(d, ARMS_BRACE);
    set_head(d, HEAD_TAKE_AIM);
    d.level = how_hurt(e);
    d.fired = 0;
    e.step_s = 1;
  } else if (e.step_s == 1) {
    if (d.fired) e.step_s = 2;
  } else if (!d.fired) {
    idle(d);
    go(e, CHOOSE);
  }
  stand(e, d);
}

void roar(Enemy& e, Demon& d, EnemyContext& c) {
  switch (e.step_s) {
    case 0:
      set_arms(d, ARMS_ROAR);
      d.leg[0].stage = d.leg[1].stage = 0;
      e.step_s = 1;
      break;
    case 1: {
      stances(d, kStamp);
      stand(e, d);
      Leg& other = d.leg[d.planted ^ 1];
      if (!treads(other)) return;
      other.foot_y = fx_from_int(SOLES);
      step_noise(c);
      d.leg[0].stage = d.leg[1].stage = 0;
      set_head(d, HEAD_ROAR);
      d.wait = 1;
      e.step_s = 2;
      return;
    }
    default:
      lean_to(d, -0x100, 0x10);
      if (d.wait) break;
      idle(d);
      go(e, CHOOSE);
  }
  stand(e, d);
}

void turn_round(Enemy& e, Demon& d) {
  if (e.step_s == 0) {
    set_arms(d, ARMS_TURN);
    set_tail(d, TAIL_LOW);
    d.leg[0].stage = d.leg[1].stage = 0;
    e.step_s = 1;
  }
  const bool leant = lean_to(d, -0x100, 0x30), there = stances(d, kTurning);
  if (leant && there) {
    d.leg[d.planted].foot_x += side(e) * fx_from_int(0x30);
    stand(e, d);
    e.flip = !e.flip;
    set_arms(d, ARMS_IDLE);
    set_tail(d, TAIL_SWAY);
    stand(e, d);
    return go(e, ADVANCE);
  }
  stand(e, d);
}

// Beaten: he burns where he stands until the skin is off him, the bones walk
// on two steps, and are gone in a pillar of light.
void die(Enemy& e, Demon& d, EnemyContext& c) {
  constexpr int kBurning = 0x60, kSkinGone = 0xD0, kPieces = 0x28;
  switch (e.step_s) {
    case 0:
      raise(c, LairFight::DYING);
      c.sfx(sfx::B07_STOMP);
      c.sfx(sfx::OLROX_MONSTER_PAIN);
      set_head(d, HEAD_ROAR);
      set_tail(d, TAIL_LASH);
      d.wait = 1;
      d.torso = 0;
      d.leg[d.planted].foot_y = fx_from_int(SOLES);
      d.leg[0].stage = d.leg[1].stage = 0;
      e.timer = kBurning;
      e.step_s = 1;
      break;
    case 1: {
      if (!treads(d.leg[d.planted ^ 1])) stances(d, kStamp);
      d.lean = 0x18 * (e.timer & 1 ? 1 : -1);
      if (e.timer % 2 == 0) {
        const auto panels = olrox::demon_panels(d, e);
        const olrox::Panel& p = panels[size_t(c.rnd()) % panels.size()];
        const int x = int(p.x[0]), y = int(p.y[0]);
        emit(c, c.rnd() & 1 ? olrox::light_burst(x, y, 1, DEPTH + 0x10) : make_intense_explosion(x, y, 0, DEPTH + 0x10));
      }
      if (e.timer % 8 == 0) c.sfx(sfx::EXPLODE_B);
      if (--e.timer > 0) break;
      set_head(d, HEAD_DEAD);
      set_tail(d, TAIL_STILL);
      set_arms(d, ARMS_DEAD);
      d.bones = 1;
      d.skin = 1;
      d.leg[0].stage = d.leg[1].stage = 0;
      d.strides = 0;
      e.step_s = 2;
      break;
    }
    case 2:
      if (d.skin % 0x20 == 0) c.sfx(sfx::OLROX_TRANSFORM);
      if (++d.skin < kSkinGone) break;
      d.skin = 0;
      d.bones = 2;
      e.step_s = room_ahead(e) > 0x80 ? 3 : 4;
      break;
    case 3: {
      Leg& swings = d.leg[d.planted ^ 1];
      toward(d.head_turn, -0x100, 6);
      toward(d.lean, 0x180, 8);
      stride(d.leg[d.planted], kDeadPush);
      stride(swings, kDeadSwing);
      stand(e, d);
      if (!treads(swings) || swings.ahead <= d.leg[d.planted].ahead) return;
      step_noise(c);
      change_feet(d);
      if (++d.strides >= 2) e.step_s = 4;
      return;
    }
    case 4:  // d.skin counts again: now the bones go
      d.column += 6;
      ++d.skin;
      if (d.skin % 4 == 0 && d.skin / 4 <= kPieces)
        c.sfx(d.skin / 4 == kPieces ? sfx::TELEPORT_BANG_B : sfx::METAL_CLANG_A);
      if (d.skin < kPieces * 4 + 0x20) break;
      d.column = std::min(d.column, olrox::HALL_W);
      if (c.lair) c.lair->prize_x = px(e);
      raise(c, LairFight::DOWN);
      d.bones = 3;
      e.step_s = 5;
      return;
    case 5:
      d.column = std::min(d.column, 0x100) - 2;
      if (d.column <= 0) e.gone = true;
      return;
    default: break;
  }
  stand(e, d);
}

// The front top corner of his chest: the neck and the shoulders hang off it.
void place_upper_body(const Enemy& e, Demon& d) {
  const olrox::Torso t = olrox::torso_of(d, e);
  d.head_x = t.head_x;
  d.head_y = t.head_y;
  d.shoulder_x = t.arms_x;
  d.shoulder_y = t.arms_y;
}

struct PartBox { int part, half_w, half_h, off_y; };
constexpr PartBox kBoxes[PARTS] = {{PART_FOOT_FAR, 12, 4, -12}, {PART_FOOT_NEAR, 12, 4, -12}, {PART_KNEE_FAR, 4, 16, 4},
                                   {PART_KNEE_NEAR, 4, 16, 4},  {PART_TAIL, 8, 8, 0},         {PART_SHOULDER, 12, 8, 8},
                                   {PART_HEAD, 10, 10, 0}};

void update_body(Enemy& e, EnemyContext& c) {
  if (e.step == SETUP) {
    dress(e, c, 0x37, 7);
    e.z = DEPTH;
    e.half_w = 8;
    e.half_h = 16;
    e.off_y = -8;
    e.flags |= 0x400000;
    Demon d = olrox::first_stance(e);
    olrox::keep(e, d);
    for (const PartBox& b : kBoxes) {
      Enemy p = child_of(c, e, EnemyKind::OlroxDemonPart, "olrox_demon_body", b.part);
      p.half_w = b.half_w;
      p.half_h = b.half_h;
      p.off_y = b.off_y;
      p.hp = 1;
      emit(c, p);
    }
    for (int n : {FAR_SIDE, NEAR_SIDE}) {
      Enemy h = child_of(c, e, EnemyKind::OlroxHand, "olrox_demon_body", n);
      h.half_w = 12;
      h.half_h = 6;
      h.hp = h.max_hp = 0x80;
      h.flags &= ~(eflag::COUNTS_KILL | eflag::DROP_A | eflag::DROP_B);
      emit(c, h);
    }
    e.timer = 0x20;
    e.step = SETTLE;
    return;
  }
  Demon d = olrox::demon_of(e);
  if (e.defeated && e.step != DYING) {
    e.hitbox_state = 0;
    go(e, DYING);
  }
  switch (e.step) {
    case SETTLE:
      stand(e, d);
      if (--e.timer == 0) go(e, ROAR);
      break;
    case CHOOSE:
      stand(e, d);
      go(e, choose(e, d, c));
      break;
    case ADVANCE: case RETREAT: case FLINCH: walk(e, d, c); break;
    case CLAW: claw(e, d, c); break;
    case BEAM: beams(e, d); break;
    case SPRAY: spray(e, d); break;
    case ROAR: roar(e, d, c); break;
    case TURN: turn_round(e, d); break;
    case LEAP_BACK: leap_back(e, d, c); break;
    case UPPERCUT: uppercut(e, d, c); break;
    case DYING: die(e, d, c); break;
    default: break;
  }
  place_upper_body(e, d);
  work_head(e, d, c);
  work_tail(d);
  work_arms(e, d, c);
  olrox::place_hands(d, e);
  olrox::keep(e, d);
}

const Enemy* body_of(EnemyContext& c, const Enemy& e) { return kin(c, e, EnemyKind::OlroxDemon); }

void update_part(Enemy& e, EnemyContext& c) {
  const Enemy* body = body_of(c, e);
  if (!body) { e.gone = true; return; }
  if (body->defeated) { e.hitbox_state = 0; return; }
  if (body->path.size() < olrox::DEMON_INTS) return;
  const Demon d = olrox::demon_of(*body);
  e.flip = body->flip;
  e.off_back = 0;
  switch (e.params) {
    case PART_FOOT_FAR: case PART_FOOT_NEAR:
      e.x = d.leg[e.params].foot_x;
      e.y = d.leg[e.params].foot_y;
      break;
    case PART_KNEE_FAR: case PART_KNEE_NEAR:
      e.x = d.leg[e.params - PART_KNEE_FAR].knee_x;
      e.y = d.leg[e.params - PART_KNEE_FAR].knee_y;
      break;
    case PART_TAIL:
      e.x = body->x + side(*body) * fx_from_int(4);
      e.y = body->y;
      break;
    case PART_SHOULDER:
      e.x = fx_from_int(d.shoulder_x);
      e.y = fx_from_int(d.shoulder_y);
      break;
    default:
      e.x = fx_from_int(d.head_x);
      e.y = fx_from_int(d.head_y);
      e.off_back = -(12 * icos(d.head_turn) >> 12);
      e.off_y = -(12 * isin(d.head_turn) >> 12);
  }
}

// A hand has strength of its own; cut off, it is 256 frames before it starts
// to grow back.
void update_hand(Enemy& e, EnemyContext& c) {
  Enemy* body = kin(c, e, EnemyKind::OlroxDemon);
  if (!body) { e.gone = true; return; }
  if (body->defeated) { e.hitbox_state = 0; return; }
  if (body->path.size() < olrox::DEMON_INTS) return;
  Demon d = olrox::demon_of(*body);
  Arm& arm = d.arm[e.params];
  e.flip = body->flip;
  e.x = fx_from_int(arm.hand_x);
  e.y = fx_from_int(arm.hand_y);
  const int hangs = olrox::hand_turn(d, e.params) - 0x100;
  e.off_back = -(10 * icos(hangs) >> 12);
  e.off_y = -(10 * isin(hangs) >> 12);
  if (e.step == SETUP) {
    e.step = 1;
    e.sub = e.contact_damage;
  }
  arm.palette = e.flash ? e.palette & 0xFFF : 0;
  if (e.step == 1 && e.defeated) {
    for (int n = 0; n < 4; ++n)
      emit(c, make_explosion(px(e) + (c.rnd() & 0xF) - 8, py(e) + (c.rnd() & 0xF) - 8, n & 1, DEPTH + 8));
    noise(c, e, sfx::EXPLODE_B);
    e.hitbox_state = 0;
    e.timer = 0x100;
    e.step = 2;
    arm.gone = 1;
    arm.size = 0;
  } else if (e.step == 2) {
    if (--e.timer == 0) e.step = 3;
  } else if (e.step == 3) {
    arm.size += 2;
    if (arm.size > 0x100) {
      arm.size = 0x100;
      arm.gone = 0;
      e.defeated = false;
      e.hp = e.max_hp;
      e.hitbox_state = 3;
      e.step = 1;
    }
  }
  // The claw that strikes hits harder.
  const char* blow = e.params != NEAR_SIDE || !d.swing || d.swing == 3 ? nullptr : d.swing == 1 ? "olrox_demon_claw" : "olrox_demon_uppercut";
  e.contact_damage = e.sub;
  if (e.step == 1) e.hitbox_state = e.params == NEAR_SIDE && d.swing == 3 ? 0 : 3;
  if (blow && c.defs)
    if (const auto it = c.defs->find(blow); it != c.defs->end()) e.contact_damage = it->second.attack;
  olrox::keep(*body, d);
}

// ---- What comes out of his mouth ----

// The beam: from his jaws to the floor, along it for 32 frames, his head
// turning after it; where it burnt a wall of light then stands. e.path: the
// spot it burns from, where it burns to, the foot of the beam's back edge,
// and how high the glowing strip is; e.aux: the beam's top.
enum : int { FROM, TO, BACK_EDGE, STRIP, BEAM_INTS };

void update_beam(Enemy& e, EnemyContext& c) {
  constexpr int kReach = 8, kOut = 16, kSweep = 0x20, kWall = 0x40, kLeft = 0x30, kRight = 0x1D0;
  Enemy* body = kin(c, e, EnemyKind::OlroxDemon);
  if (!body || body->defeated) { e.gone = true; return; }
  const auto let_go = [&] {
    Demon d = olrox::demon_of(*body);
    d.fired = 0;
    olrox::keep(*body, d);
  };
  const int s = side(e);  // -1 facing right
  const auto top = [&](const Demon& d) {
    const int way = d.head_turn - kHeadHang;
    e.aux_x = fx_from_int(d.head_x) - s * kOut * icos(way) * 16;
    e.aux_y = fx_from_int(d.head_y) - kOut * isin(way) * 16;
  };
  const int way = ((e.params & 1) != 0) != e.flip ? 2 : -2;
  switch (e.step) {
    case 0: {
      const Demon d = olrox::demon_of(*body);
      top(d);
      e.x = e.aux_x;
      e.y = e.aux_y;
      const int turn = d.head_turn - kHeadHang;
      e.vx = -s * kReach * icos(turn) * 16;
      e.vy = -kReach * isin(turn) * 16;
      e.hitbox_state = 0;
      e.path.assign(BEAM_INTS, 0);
      e.anim_set = 0;
      noise(c, e, sfx::OLROX_LASER_ATTACK);
      e.step = 1;
      break;
    }
    case 1: {
      drift(e);
      if ((e.flip ? olrox::HALL_W - px(e) : px(e)) < kLeft || e.vy <= 0) {
        let_go();
        e.gone = true;
        return;
      }
      if (py(e) <= olrox::FLOOR) break;
      e.y = fx_from_int(olrox::FLOOR);
      e.path[FROM] = e.path[TO] = px(e);
      e.path[BACK_EDGE] = px(e) + 2;
      e.path[STRIP] = 8;
      e.timer = kSweep;
      e.step = 2;
      break;
    }
    case 2: {
      if (c.timer % 16 == 0) c.sfx(sfx::BAT_ECHO_B);
      e.path[TO] += way;
      if (e.timer < 16) e.path[BACK_EDGE] += way;
      Demon d = olrox::demon_of(*body);
      top(d);
      // His head follows: along the line from the burning spot to it.
      const int dx = s * (fx_floor(e.aux_x) - e.path[TO]), dy = olrox::FLOOR - fx_floor(e.aux_y);
      int turn = -iatan2(dy, dx);
      turn = (turn + kHeadHang) & 0xFFF;
      d.head_turn = turn & 0x800 ? turn - 0x1000 : turn;
      olrox::keep(*body, d);
      if (e.path[TO] < kLeft || e.path[TO] > kRight) e.timer = 1;
      if (--e.timer) break;
      e.x = e.aux_x;
      e.y = e.aux_y;
      const int run = iatan2(olrox::FLOOR - py(e), e.path[TO] - px(e));
      e.vx = kReach * icos(run) * 16;
      e.vy = kReach * isin(run) * 16;
      e.step = 3;
      break;
    }
    case 3:  // the end of it runs down
      if (e.path[BACK_EDGE] != e.path[TO]) e.path[BACK_EDGE] += std::clamp(e.path[TO] - e.path[BACK_EDGE], -2, 2);
      drift(e);
      e.aux_x = e.x;
      e.aux_y = e.y;
      if (py(e) > olrox::FLOOR || e.vy <= 0) e.step = 4;
      break;
    case 4: {
      if (--e.path[STRIP] > 0) break;
      e.alpha = 1;  // a flash over the whole picture
      if (c.shake) *c.shake = true;
      c.sfx(sfx::FIREBALL_SHOT_A);
      const int from = e.path[FROM], to = e.path[TO];
      e.x = fx_from_int((from + to) / 2);
      e.y = fx_from_int(olrox::FLOOR);
      e.half_w = std::max(1, std::abs(to - from) / 2 - 8);
      e.half_h = 0x38;
      e.off_back = 0;
      e.off_y = -0x38;
      e.hitbox_state = 1;
      e.timer = kWall;
      emit(c, olrox::light_burst(px(e), py(e) - 0x10, 0, e.z + 1));
      let_go();
      e.step = 5;
      break;
    }
    case 5:
      e.alpha = 0;
      if (--e.timer) break;
      e.hitbox_state = 0;
      emit(c, olrox::light_burst(px(e), py(e) - 0x10, 0x10, e.z + 1));
      e.step = 6;
      break;
    default: {
      const int from = e.path[FROM], to = e.path[TO];
      const int in = from < to ? 2 : -2;
      if (std::abs(to - from) <= 4) { e.gone = true; return; }
      e.path[FROM] += in;
      e.path[TO] -= in;
    }
  }
  if (e.step >= 5) ++e.sub;  // the light's own clock
}

void update_fire(Enemy& e, EnemyContext& c) {
  if (e.defeated || on(c, LairFight::DYING)) {
    emit(c, make_explosion(px(e), py(e), 0, e.z));
    e.gone = true;
    return;
  }
  if (e.step == 0) {
    e.step = 1;
    e.anim_set = 9;
    e.palette = 0;
    e.frame = 1;
    e.half_w = e.half_h = 5;
    e.scale_x = 0x140;
    e.rotate = e.spin;
    const int s = side(e), speed = kFireSpeed.loaded() ? kFireSpeed[size_t(e.params & 3)] : 0x20;
    e.x -= s * 16 * icos(e.spin) * 16;
    e.y -= 16 * isin(e.spin) * 16;
    e.vx = -s * speed * icos(e.spin);
    e.vy = -speed * isin(e.spin);
    c.sfx(sfx::EXPLODE_FAST_A);
    return;
  }
  drift(e);
  play(e, kFire);
  ++e.sub;  // the trail runs along its picture
  if (px(e) < 0x30 || px(e) > 0x1D0 || py(e) < 0x50 || py(e) > olrox::FLOOR) e.defeated = true;
}

// A thread of green off his jaw: it hangs from there, longer and longer
// (e.sub px), and falls.
void update_drool(Enemy& e, EnemyContext& c) {
  constexpr int kLongest = 9;
  const Enemy* body = body_of(c, e);
  if (e.step == 0) {
    e.step = 1;
    e.hitbox_state = e.half_w = e.half_h = 0;
    e.anim_set = 0;
    e.z = DEPTH + 1;
  }
  if (e.step == 1) {
    if (!body || body->defeated) { e.gone = true; return; }
    const Demon d = olrox::demon_of(*body);
    const int way = d.head_turn - 0x180;
    e.x = fx_from_int(d.head_x) - side(*body) * e.params * icos(way) * 16;
    e.y = fx_from_int(d.head_y) - e.params * isin(way) * 16;
    if (c.timer % 8 == 0 && ++e.sub >= kLongest) e.step = 2;
    return;
  }
  drift(e);
  e.vy += FX(0.0625);
  if (py(e) + e.sub < olrox::FLOOR) return;
  noise(c, e, sfx::AXE_KNIGHT_WEAPON_BREAK);
  e.gone = true;
}

}  // namespace

namespace olrox {

static_assert(std::is_trivially_copyable_v<Demon>);

Demon demon_of(const Enemy& e) {
  Demon d;
  if (e.path.size() >= DEMON_INTS) std::memcpy(&d, e.path.data(), sizeof d);
  return d;
}
void keep(Enemy& e, const Demon& d) {
  e.path.resize(DEMON_INTS);
  std::memcpy(e.path.data(), &d, sizeof d);
}

// As he comes out of the change: his near foot where Olrox knelt.
Demon first_stance(Enemy& e) {
  Demon d;
  d.leg[FAR_SIDE].thigh = -0x200;
  d.leg[FAR_SIDE].shin = 0x300;
  d.leg[NEAR_SIDE].thigh = -0x380;
  d.leg[NEAR_SIDE].shin = 0x100;
  d.planted = NEAR_SIDE;
  d.leg[NEAR_SIDE].foot_x = e.x;
  d.leg[NEAR_SIDE].foot_y = e.y;
  d.arm[FAR_SIDE].upper = 0x100;
  d.arm[FAR_SIDE].fore = -0x80;
  d.arm[FAR_SIDE].hand = FAR_OPEN;
  d.arm[NEAR_SIDE].upper = 0x180;
  d.arm[NEAR_SIDE].fore = -0x180;
  d.arm[NEAR_SIDE].hand = OPEN;
  d.head_turn = -0x100;
  std::fill(std::begin(d.tail_at), std::end(d.tail_at), -0x180);
  d.tail = TAIL_SWAY;
  set_arms(d, ARMS_HELD);
  stand(e, d);
  place_upper_body(e, d);
  place_hands(d, e);
  return d;
}

int hand_turn(const Demon& d, int which) { return d.turned ? -(d.arm[which].fore + 0x300) : 0; }

}  // namespace olrox

void update_olrox_demon(Enemy& e, EnemyContext& c) {
  switch (e.kind) {
    case EnemyKind::OlroxDemon: return update_body(e, c);
    case EnemyKind::OlroxDemonPart: return update_part(e, c);
    case EnemyKind::OlroxHand: return update_hand(e, c);
    case EnemyKind::OlroxBeam: return update_beam(e, c);
    case EnemyKind::OlroxFire: return update_fire(e, c);
    case EnemyKind::OlroxDrool: return update_drool(e, c);
    default: return;
  }
}

}  // namespace rq
