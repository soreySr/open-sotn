// The Catacombs' own creatures (decomp: src/st/cat). Our own implementation
// of the original's rules; every number it stores as data is a cat.* game
// table read from the disc.
#include <algorithm>
#include <cstdlib>

#include "requiem/anim_pairs.h"
#include "requiem/collision.h"
#include "requiem/enemy.h"
#include "requiem/game_tables.h"
#include "requiem/room.h"
#include "requiem/sfx_ids.h"
#include "requiem/trig.h"
#include "enemy_tools.h"

namespace rq {
namespace {

using namespace tools;

// ---------------------------------------------------------------------------
namespace flames {
const GameTable<uint8_t> kBurn("cat.fire_burst", 26);
constexpr int kSlowFrom = 12;  // the picture of the burst from which they slow

void update(Enemy& e) {
  if (e.pose > kSlowFrom) {
    e.vx = e.vx / 4 * 3;
    e.vy = e.vy / 4 * 3;
  }
  drift(e);
  if (!kBurn.loaded() || !play(e, kBurn.data())) e.gone = true;
}
}  // namespace flames

// ---------------------------------------------------------------------------
// The slimes (e_slime.c). One is a body with two ends, each a point that
// crawls round the room's surfaces; by turns one end pushes on while the
// other holds, so it creeps like an inchworm. Its skin runs between the ends
// in a few strips (4, or 8 for a large one): the strips' feet sag onto
// whatever is below them, and their tops are drawn toward their neighbours'
// middle. A large slime, once it has pushed enough times and stands on the
// floor, gathers itself and leaps, one end after the other.
//
// Kept in: x, y the leading end (crawl: its surface), aux_* the other.
namespace slime {
const GameTable<int16_t> kGround("cat.slime_ground", 8);
const GameTable<uint16_t> kPushes("cat.slime_pushes", 6);
constexpr int kGreen = 0x168, kLargePalette = 0x204;
constexpr int kAgain = 32;           // pushes more, when one end is up a wall
constexpr int kSag = 3, kSettle = 2;  // px the skin's feet sink a frame, in the air and after
constexpr fx kPace = FX(0.5), kLeapUp = FX(4), kLeapAcross = FX(0.25);
enum : int { SETUP, FALLING, WOBBLE, CREEP, GATHER, DYING };
enum End : int { LEAD = 1, OTHER = 2 };

struct Shape { int strips, height, reach_x, reach_y, half_w, half_h, apart, wobble; };
constexpr Shape kSmall{4, 0x10, 0x14, 0x14, 8, 8, 0x18, 4}, kLarge{8, 0x20, 0x1C, 0x10, 0x14, 0xE, 0x38, 6};

bool on_wall(int surface) { return surface & 2; }

// One end falls until it lands.
bool settle(Enemy& e, EnemyContext& c, bool other) {
  if (!kGround.loaded()) return true;
  Enemy probe;
  probe.x = other ? e.aux_x : e.x;
  probe.y = other ? e.aux_y : e.y;
  probe.vx = other ? e.aux_vx : e.vx;
  probe.vy = other ? e.aux_vy : e.vy;
  const bool landed = enemy_land(probe, c, kGround.data()) & 1;
  if (!landed) probe.vy -= FX(0.125);
  (other ? e.aux_x : e.x) = probe.x;
  (other ? e.aux_y : e.y) = probe.y;
  (other ? e.aux_vx : e.vx) = landed ? 0 : probe.vx;
  (other ? e.aux_vy : e.vy) = landed ? 0 : probe.vy;
  return landed;
}
void creep(Enemy& e, EnemyContext& c, bool other) {
  if (other) e.aux_state = enemy_crawl(e.aux_x, e.aux_y, e.aux_vx, e.aux_vy, c, e.aux_state);
  else e.crawl = enemy_crawl(e.x, e.y, e.vx, e.vy, c, e.crawl);
}

// Out of the wall the way its surface faces.
void lift_out(int* foot, int surface, const EnemyContext& c) {
  const Collider k = ground(c, foot[0], foot[1]);
  if (!solid(k)) return;
  if (surface == 0) foot[1] += k.top;
  else if (surface == 1) foot[1] += k.bottom;
  else foot[0] += surface == 2 ? k.left : k.right;
}
void sink(int* foot, int surface, int by) {
  foot[on_wall(surface) ? 0 : 1] += surface & 1 ? -by : by;
}
// The surface a foot inside a wall belongs to: the nearest way out, kept to
// the kind (floor or wall) its end isn't leaving.
int nearest(const Collider& k, int end) {
  const int depth[4] = {-k.top * 16, k.bottom * 16 + 1, -k.left * 16 + 2, k.right * 16 + 3};
  const int s = int(std::min_element(depth, depth + 4) - depth);
  return on_wall(s) == on_wall(end) ? (s & 2) | (end & 1) : s;
}

void skin(Enemy& e, const EnemyContext& c, const Shape& shape, bool airborne) {
  constexpr size_t W = 5;  // top x, y; foot x, y; the foot's surface
  const size_t last = size_t(shape.strips);
  const int hx = px(e), hy = py(e), ox = fx_floor(e.aux_x), oy = fx_floor(e.aux_y);
  if (e.path.size() != (last + 1) * W) {
    e.path.assign((last + 1) * W, 0);
    for (size_t k = 0; k <= last; ++k) {
      e.path[k * W] = e.path[k * W + 2] = hx;
      e.path[k * W + 1] = e.path[k * W + 3] = hy;
    }
  }
  const int up = (iatan2(hy - oy, ox - hx) + 0x400) & 0xFFF;
  const int dx = (icos(up) * e.life >> 12) + e.spin, dy = isin(up) * e.life >> 12;
  int* p = e.path.data();
  p[0] = hx + dx, p[1] = hy - dy, p[2] = hx, p[3] = hy;
  int* z = p + last * W;
  z[0] = ox + dx, z[1] = oy - dy, z[2] = ox, z[3] = oy;
  for (size_t k = 1; k < last; ++k) {
    int* at = p + k * W;
    for (int n = 0; n < 4; ++n) {
      const int middle = (at[n - int(W)] + at[n + int(W)]) / 2;
      at[n] = (at[n] - middle) / 8 + middle;
    }
    const int end = (k - 1 < last / 2 ? e.crawl : e.aux_state) & 3;
    int* foot = at + 2;
    if (const Collider in = ground(c, foot[0], foot[1]); solid(in)) {
      at[4] = nearest(in, end);
      lift_out(foot, at[4], c);
    } else {
      at[4] = end;
    }
    if (airborne) continue;
    sink(foot, at[4], kSag);
    lift_out(foot, at[4], c);
  }
  for (size_t k = 1; k < last; ++k) {
    int* at = p + k * W;
    sink(at + 2, at[4], kSettle);
    lift_out(at + 2, at[4], c);
  }
}

void update(Enemy& e, EnemyContext& c) {
  const bool large = e.kind == EnemyKind::LargeSlime;
  const Shape& shape = large ? kLarge : kSmall;
  bool right = e.backward;  // which way it goes
  if (e.defeated && e.step < DYING) {
    noise(c, e, large ? sfx::NOISE_SWEEP_DOWN_A : sfx::NOISE_SWEEP_DOWN_B);
    e.hitbox_state = 0;
    go(e, DYING);
  }
  switch (e.step) {
    case SETUP:
      e.z = 0x88;
      e.life = shape.height;
      e.frame = 1;  // drawn as its skin (draw_slime)
      e.aux_x = e.x + fx_from_int(large ? 0x40 : 0x18);
      e.aux_y = e.y;
      e.backward = right = e.params & 1;
      if (large) {
        Enemy end = child_of(c, e, EnemyKind::SlimeEnd, "large_slime", e.params);
        end.def_name.clear();
        end.hp = end.max_hp = 0x7FFF;
        emit(c, end);
      }
      e.delay = 1;
      go(e, FALLING);
      break;
    case FALLING: {
      // timer2: the ends still to leap (after GATHER) wait their turn.
      if (!(e.anchor & LEAD) && settle(e, c, false)) e.anchor |= LEAD;
      if (e.timer2 > 0) {
        if (--e.timer2 == 0) {
          e.aux_vx = right ? kLeapAcross : -kLeapAcross;
          e.aux_vy = -kLeapUp;
        }
      } else if (!(e.anchor & OTHER) && settle(e, c, true)) {
        e.anchor |= OTHER;
      }
      if (e.anchor != (LEAD | OTHER)) break;
      e.anchor = e.delay = 0;
      e.crawl = e.aux_state = 0;
      e.timer = large ? 0x50 : 0x20;
      go(e, WOBBLE);
      e.sub = right;
      break;
    }
    case WOBBLE:
      if (--e.timer == 0) {
        e.spin = 0;
        go(e, CREEP);
      } else if (e.timer % 4 == 0) {
        e.spin = e.sub ? -shape.wobble : shape.wobble;
        e.sub ^= 1;
      }
      e.vx = fx_floor(e.aux_x) - px(e) > shape.apart ? kPace : -kPace;
      creep(e, c, false);
      break;
    case CREEP:
      if (e.step_s == 0) {
        e.timer = large ? 0x20 : 0x10;
        e.cycle = kPushes.loaded() ? kPushes[size_t(c.rnd() & 3)] : 12;
        e.sub = right ? OTHER : LEAD;
        e.vx = e.aux_vx = right ? kPace : -kPace;
        e.step_s = 1;
        break;
      }
      creep(e, c, e.sub == OTHER);
      if (--e.timer == 0) {
        e.timer = 0x10;
        e.sub ^= LEAD | OTHER;
        --e.cycle;
      }
      if (!large || e.cycle) break;
      if (!on_wall(e.crawl) && !(e.crawl & 1) && !(e.aux_state & 3)) {
        go(e, GATHER);
        break;
      }
      // Up a wall: back the other way.
      e.timer = 0x10;
      e.backward = !(e.aux_state & 3);
      e.sub = OTHER;
      e.vx = -e.vx, e.vy = -e.vy, e.aux_vx = -e.aux_vx, e.aux_vy = -e.aux_vy;
      e.cycle = kAgain;
      break;
    case GATHER:
      // The end behind goes first.
      if (e.step_s == 0) {
        e.backward = right = !right;
        e.timer = right ? 0x10 : 1;
        e.timer2 = right ? 1 : 0x10;
        e.step_s = 1;
        break;
      }
      if (e.timer2 > 0 && --e.timer2 == 0) {
        e.delay = 1;
        e.aux_vx = right ? kLeapAcross : -kLeapAcross;
        e.aux_vy = -kLeapUp;
      } else if (e.delay && !(e.anchor & OTHER) && settle(e, c, true)) {
        e.anchor |= OTHER;
      }
      if (--e.timer) break;
      e.delay = 1;
      e.vx = right ? kLeapAcross : -kLeapAcross;
      e.vy = -kLeapUp;
      go(e, FALLING);
      break;
    case DYING: {
      if (e.step_s == 0) {
        e.opacity = 0x80;
        e.delay = 0;
        if (!large) {
          const int part = right ? -4 : 4;
          e.vx /= part, e.vy /= part, e.aux_vx /= -part, e.aux_vy /= -part;
        }
        e.anchor = large ? 0 : LEAD | OTHER;
        e.step_s = 1;
        break;
      }
      for (const int end : {LEAD, OTHER}) {
        const bool other = end == OTHER;
        if (e.anchor & end) {
          creep(e, c, other);
        } else if (settle(e, c, other)) {
          e.anchor |= end;
          (other ? e.aux_vx : e.vx) = other ? FX(0.0625) : -FX(0.0625);
        }
      }
      if (e.anchor != (LEAD | OTHER)) break;
      const int shiver = large ? 6 : 3;
      e.spin = c.timer & 1 ? shiver : -shiver;
      if (c.timer % 6 == 0) --e.life;
      if (!large || !(c.timer & 1)) --e.opacity;
      if (large)
        for (size_t k = 1; k * 5 < e.path.size(); ++k)
          if (!(c.rnd() & 0x3F)) emit(c, make_intense_explosion(e.path[k * 5 + 2], e.path[k * 5 + 3] - (c.rnd() & 7), 0x10, e.z));
      if (e.life <= 0) e.gone = true;
      break;
    }
  }
  if (e.step == SETUP) return;
  e.palette = large ? kLargePalette + (c.timer >> 3 & 1) : kGreen;
  skin(e, c, shape, large && e.delay);
  // Its box sits out along it from the leading end, a little above.
  const int along = iatan2(py(e) - fx_floor(e.aux_y), fx_floor(e.aux_x) - px(e)) + 0x100;
  e.off_back = icos(along & 0xFFF) * shape.reach_x >> 12;
  e.off_y = -isin(along & 0xFFF) * shape.reach_y >> 12;
  e.half_w = shape.half_w;
  e.half_h = shape.half_h;
}

// The large one's other end: it hurts, and can be struck, but nothing comes of it.
void follow(Enemy& e, EnemyContext& c) {
  const Enemy* body = kin(c, e, EnemyKind::LargeSlime);
  if (!body || body->step == DYING) {
    e.gone = true;
    return;
  }
  e.x = body->aux_x;
  e.y = body->aux_y;
  const int along = iatan2(py(e) - py(*body), px(*body) - px(e)) - 0x100;
  e.off_back = icos(along & 0xFFF) * kLarge.reach_x >> 12;
  e.off_y = -isin(along & 0xFFF) * kLarge.reach_y >> 12;
  e.half_w = kLarge.half_w;
  e.half_h = kLarge.half_h;
}
}  // namespace slime

// ---------------------------------------------------------------------------
// The Wereskeleton (e_wereskeleton.h) paces up to Alucard and back in
// strides, then cracks its whip or throws a rain of bones, by turns; from
// afar it may drop to all fours and charge.
namespace were {
constexpr int ID = 0x3D, BONE_ID = 0x3E;
const GameTable<uint8_t> kStep("cat.were_step", 16), kStepQuick("cat.were_step_quick", 16);
const GameTable<uint8_t> kBack("cat.were_back", 16), kBackQuick("cat.were_back_quick", 16);
const GameTable<uint8_t> kRun("cat.were_run", 16), kDrop("cat.were_drop", 12), kRise("cat.were_rise", 12);
const GameTable<uint8_t> kWhip("cat.were_whip", 44), kThrow("cat.were_throw", 12), kBone("cat.were_bone", 18);
const GameTable<int16_t> kAhead("cat.were_ahead", 4), kGround("cat.were_ground", 8);
const GameTable<int16_t> kStrides("cat.were_strides", 8), kStridesBack("cat.were_strides_back", 8);  // px, by picture
const GameTable<int32_t> kPieces("cat.were_pieces", 10);
const GameTable<int16_t> kWhipAt("cat.were_whip_at", 16);
constexpr int NEAR = 0x70, ATTACK_TIME = 0x60;
constexpr int LEDGE_X = 24, LEDGE_Y = 32;
constexpr fx CHARGE = FX(1.25), PUSH = FX(5.0 / 32);
constexpr int WHIP_FROM = 16, WHIP_TO = 23;  // the pictures its whip is out in
enum : int { SETUP, LAND, WAIT, ADVANCE, RETREAT, CROUCH, STAND, RUN, WHIP, BONES, CHOOSE };

// timer: strides left; cycle: quick ones; timer2: frames into an attack;
// sub: bones next; anchor: strides begun.
void set_off(Enemy& e, EnemyContext& c, int step) {
  e.cycle = c.rnd() & 1;
  e.timer = (c.rnd() & 1) + 1;
  e.timer2 = e.anchor = 0;
  go(e, step);
}
void next(Enemy& e, int step) {
  e.timer2 = e.anchor = 0;
  go(e, step);
}
void face(Enemy& e, const EnemyContext& c) { e.flip = !he_is_left(e, c); }
void shift(Enemy& e, int by) { e.x += fx_from_int(e.flip ? by : -by); }
bool footing(const Enemy& e, const EnemyContext& c, bool right) {
  return solid(ground(c, px(e) + (right ? LEDGE_X : -LEDGE_X), py(e) + LEDGE_Y));
}

void fall_apart(Enemy& e, EnemyContext& c) {
  noise(c, e, sfx::SKELETON_DEATH_B);
  const bool running = e.step == RUN;
  for (int k = 0; k < (running ? 4 : 5); ++k) {
    Enemy p = shade(e, EnemyKind::WereskeletonPiece, k);
    p.flags = eflag::DESTROY_OFF | eflag::DESTROY_BARELY_OFF;
    p.palette = running ? 0x226 : ALONE | 0x160;
    p.frame = (running ? 0x2D : 0x28) + k;
    p.vx = e.flip ? -kPieces[size_t(k) * 2] : kPieces[size_t(k) * 2];
    p.vy = kPieces[size_t(k) * 2 + 1];
    if (!running && k == 0) {
      p.vy -= FX(2);
      p.spin = 0x80;
    }
    emit(c, p);
  }
  blast(c, e, 0, 2);
  e.gone = true;
}

void update(Enemy& e, EnemyContext& c) {
  if (!kWhip.loaded()) return;
  if (e.defeated) return fall_apart(e, c);
  switch (e.step) {
    case SETUP: {
      dress(e, c, ID, 6);
      e.z = 0x88;
      Enemy w = shade(e, EnemyKind::WereskeletonWhip, 0);
      w.hitbox_state = 1;
      w.contact_damage = 1;
      w.element = 1;
      emit(c, w);
      go(e, LAND);
      break;
    }
    case LAND:
      if (enemy_land(e, c, kGround.data()) & 1) go(e, WAIT);
      break;
    case WAIT:
      play(e, kThrow.data());
      face(e, c);
      if (gap_x(e, c) < NEAR) set_off(e, c, ADVANCE);
      break;
    case ADVANCE: {
      enemy_walk(e, c, kAhead.data());
      if (!e.anchor) e.anchor = 1;
      else if (!e.pose_timer) shift(e, kStrides[size_t(e.frame & 7)]);
      bool done = !footing(e, c, e.flip);
      if (!play(e, (e.cycle ? kStepQuick : kStep).data())) {
        shift(e, -kStrides[size_t(e.frame & 7)]);
        done = --e.timer == 0 || done;
      }
      if (done) set_off(e, c, RETREAT);
      break;
    }
    case RETREAT: {
      enemy_walk(e, c, kAhead.data());
      if (!e.pose_timer) shift(e, -kStridesBack[size_t(e.frame & 7)]);
      bool done = !footing(e, c, !e.flip);
      if (!play(e, (e.cycle ? kBackQuick : kBack).data())) done = --e.timer == 0 || done;
      if (!done) break;
      e.frame = 1;
      shift(e, kStridesBack[1]);
      next(e, e.sub ? BONES : WHIP);
      e.sub ^= 1;
      break;
    }
    case CROUCH:
      if (play(e, kDrop.data())) break;
      e.vx = e.flip ? CHARGE : -CHARGE;
      next(e, RUN);
      break;
    case STAND:
      if (play(e, kRise.data())) break;
      face(e, c);
      set_off(e, c, ADVANCE);
      break;
    case RUN: {
      enemy_walk(e, c, kAhead.data());
      play(e, kRun.data());
      const int push = e.frame == 7 ? 1 : e.frame == 12 ? -1 : 0;
      e.vx += (e.flip ? PUSH : -PUSH) * push;
      if (!(c.timer & 7)) noise(c, e, sfx::STOMP_HARD_C);
      if (e.timer2++ > ATTACK_TIME) {
        e.vx = 0;
        next(e, STAND);
      }
      break;
    }
    case WHIP:
      if (!play(e, kWhip.data())) next(e, CHOOSE);
      if (ends_pair(e, 7)) noise(c, e, sfx::BONE_CREAK);
      if (ends_pair(e, 11)) noise(c, e, sfx::WHIP_TWIRL_SWISH);
      break;
    case BONES:
      play(e, kThrow.data());
      if (e.timer2 % 7 == 0) {
        noise(c, e, sfx::BONE_THROW);
        Enemy b = child_of(c, e, EnemyKind::WereskeletonBone, "wereskeleton_bone");
        const fx speed = FX(1) + (c.rnd() & 7) * 0x2800;
        b.vx = e.flip ? speed : -speed;
        b.vy = -FX(5.75);
        b.y -= fx_from_int(8);
        emit(c, b);
      }
      if (e.timer2++ > ATTACK_TIME) next(e, CHOOSE);
      break;
    case CHOOSE:
      face(e, c);
      if (gap_x(e, c) > NEAR && (c.rnd() & 1)) next(e, CROUCH);
      else set_off(e, c, ADVANCE);
      break;
  }
  const bool low = e.frame >= 7 && e.frame < 14;
  e.half_w = low ? 22 : 12;
  e.half_h = low ? 13 : 22;
  e.off_back = low ? -15 : 0;
  e.off_y = low ? 13 : 0;
}

void bone(Enemy& e, EnemyContext& c) {
  if (e.defeated) {
    blast(c, e, 0, 0);
    e.gone = true;
    return;
  }
  if (e.step == 0) {
    dress(e, c, BONE_ID, 6);
    e.step = 1;
    return;
  }
  if (kBone.loaded()) play(e, kBone.data());
  drift(e);
  e.vy += FX(0.125);
}

void whip(Enemy& e, EnemyContext& c) {
  const Enemy* owner = kin(c, e, EnemyKind::Wereskeleton);
  if (!owner) {
    e.gone = true;
    return;
  }
  e.x = owner->x;
  e.y = owner->y;
  e.flip = owner->flip;
  const bool out = owner->frame >= WHIP_FROM && owner->frame < WHIP_TO && kWhipAt.loaded();
  const size_t at = out ? size_t(owner->frame - WHIP_FROM + 1) * 2 : 0;
  e.half_w = e.half_h = out ? 6 : 0;
  e.off_back = out ? kWhipAt[at] : 0;
  e.off_y = out ? kWhipAt[at + 1] : 0;
}

void piece(Enemy& e, EnemyContext& c) {
  e.step = 1;  // begun: from now on it is removed once off the screen
  drift(e);
  e.vy += FX(0.25);
  e.rotate += e.spin;
  if (e.timer++ <= 4) return;
  e.timer = 0;
  emit(c, make_explosion(px(e) + (c.rnd() & 0x1F) - 0x10, py(e) + (c.rnd() & 0x1F) - 0x10, 0, e.z));
}
}  // namespace were

// ---------------------------------------------------------------------------
// The Grave Keeper (e_grave_keeper.h) crouches like a stone until Alucard is
// near, then keeps his distance and answers what he does: ducks a blow from
// close by, punches, kicks, dashes in from afar, and leaps with a kick that
// springs off the walls.
namespace keeper {
constexpr int ID = 0x6F;
const GameTable<int16_t> kGround("cat.keeper_ground", 8), kAhead("cat.keeper_ahead", 4), kBlows("cat.keeper_blows", 16);
const GameTable<uint8_t> kWalk("cat.keeper_walk", 12), kJump("cat.keeper_jump", 12), kPunch("cat.keeper_punch", 12);
const GameTable<uint8_t> kDash("cat.keeper_dash", 12), kStand("cat.keeper_stand", 12), kDuck("cat.keeper_duck", 12);
const GameTable<uint8_t> kLand("cat.keeper_land", 12), kKick("cat.keeper_kick", 16), kDeath("cat.keeper_death", 16);
constexpr int CROUCHED = 0xB, FLYING_KICK = 0xA, SPRING = 0x10;
enum : int { SETUP, LAND, WAIT, RISE, CLOSE_IN, BACK_OFF, LANDED, HOP, PUNCH, DASH, LEAP, KICK, DYING, DUCK };

void face(Enemy& e, const EnemyContext& c) { e.flip = !he_is_left(e, c); }
fx ahead(const Enemy& e, fx v) { return e.flip ? v : -v; }
void crouch(Enemy& e, bool down) {
  e.half_h = down ? 8 : 0x14;
  e.off_y = down ? 8 : 0;
}
void dust(Enemy& e, EnemyContext& c) {
  Enemy d = make_intense_explosion(px(e) + (e.flip ? -8 : 8), py(e) + 0x18, 0x10, e.z + 2);
  d.scale_x = d.scale_y = 0xA0;
  emit(c, d);
}

// `sub`: what he makes of Alucard (1: a long leap wanted, 2: hop away);
// `held`: off a wall already, so walls don't turn him again.
void spring_off(Enemy& e, const EnemyContext& c) {
  const bool right = e.vx > 0;
  const int x = px(e) + (right ? SPRING : -SPRING);
  const Collider wall = ground(c, x, py(e));
  const bool hit = !e.held && solid(wall);
  if (!hit && (right ? x <= c.bound_right : x >= c.bound_left)) return;
  if (hit) e.x += fx_from_int(right ? wall.left : wall.right);
  e.flip = !e.flip;
  e.sub = 0;
  e.held = true;
  go(e, LEAP);
}

// What he does about Alucard, whom he faces.
void answer(Enemy& e, EnemyContext& c) {
  const int gap = gap_x(e, c);
  if (c.player_attacking && gap < 0x30) {
    if (c.player_crouching) e.sub = 2;
    go(e, c.player_crouching ? HOP : DUCK);
    return;
  }
  if (!e.sub) return;
  e.sub = 0;
  const bool closing = e.flip ? c.player_vx <= 0 : c.player_vx >= 0;
  if (c.player_jumping && gap > 0x40) {
    e.sub = !closing;
    go(e, LEAP);
  } else if (gap < 0x40) {
    go(e, closing ? PUNCH : KICK);
  } else if (gap < 0x100) {
    go(e, closing ? DASH : LEAP);
  }
}

void update(Enemy& e, EnemyContext& c) {
  if (!kDeath.loaded()) return;
  if (e.defeated && e.step != DYING) {
    e.hitbox_state = 0;
    go(e, DYING);
  }
  switch (e.step) {
    case SETUP:
      dress(e, c, ID, 9);
      e.frame = CROUCHED;
      e.z = 0x88;
      emit(c, child_of(c, e, EnemyKind::GraveKeeperBlow, "grave_keeper_blow"));
      e.step = LAND;
      [[fallthrough]];
    case LAND:
      if (enemy_land(e, c, kGround.data()) & 1) go(e, WAIT);
      break;
    case WAIT:
      e.frame = CROUCHED;
      face(e, c);
      crouch(e, true);
      if (gap_x(e, c) < 0x60) go(e, RISE);
      break;
    case RISE:
      if (!e.step_s++) dust(e, c);
      if (play(e, kStand.data())) break;
      crouch(e, false);
      go(e, CLOSE_IN);
      break;
    case CLOSE_IN:
    case BACK_OFF:
      if (!e.step_s) {
        face(e, c);
        e.step_s = 1;
      }
      // TODO(verify): at a ledge the original means to hop over it, but
      // looks at a value it never set.
      enemy_walk(e, c, kAhead.data());
      if (!play(e, kWalk.data())) {
        face(e, c);
        e.sub = 1;
      }
      e.vx = ahead(e, e.step == BACK_OFF ? -FX(0.75) : FX(0.75));
      if (e.step == CLOSE_IN && gap_x(e, c) < 0x40) go(e, BACK_OFF);
      else if (e.step == BACK_OFF && gap_x(e, c) > 0x80) go(e, CLOSE_IN);
      if (e.flip != he_is_left(e, c)) answer(e, c);
      break;
    case DUCK:
      if (!e.step_s++) dust(e, c);
      crouch(e, true);
      if (!play(e, kDuck.data()) && !c.player_attacking) go(e, RISE);
      break;
    case HOP:
      if (e.step_s == 0) {
        if (play(e, kJump.data())) break;
        e.vx = ahead(e, e.sub & 2 ? -FX(2) : FX(2));
        e.vy = -FX(4);
        sub(e, 1);
      } else if (enemy_land(e, c, kGround.data()) & 1) {
        noise(c, e, sfx::STOMP_HARD_B);
        go(e, CLOSE_IN);
      } else {
        spring_off(e, c);
      }
      break;
    case PUNCH: {
      const bool over = !play(e, kPunch.data());
      if (ends_pair(e, 2)) noise(c, e, sfx::GRAVE_KEEPER_HIYAH);
      if (over) go(e, c.rnd() & 1 ? CLOSE_IN : KICK);
      break;
    }
    case DASH:
      if (e.step_s == 0) {
        if (play(e, kDash.data())) break;
        noise(c, e, sfx::GRAVE_KEEPER_HIYAH);
        e.vx = ahead(e, FX(2));
        e.timer = 0x40;
        sub(e, 1);
        break;
      }
      if (e.step_s == 2) {
        ease(e.vx, 0x20);
        if (!play(e, kPunch.data())) {
          go(e, CLOSE_IN);
          break;
        }
        if (ends_pair(e, 2)) noise(c, e, sfx::WEAPON_SWISH_C);
        if (e.pose == 4) e.vx = 0;
      }
      if (enemy_walk(e, c, kAhead.data()) & 0x80) {
        e.sub = 0;
        go(e, LEAP);
      }
      if (--e.timer == 0) {
        go(e, CLOSE_IN);
        break;
      }
      if (e.step != DASH) break;
      if (gap_x(e, c) < 0x30) e.step_s = 2;
      if (e.step_s == 1 && !(c.timer & 7)) dust(e, c);
      break;
    case LEAP: {
      if (e.step_s == 0) {
        if (play(e, kJump.data())) break;
        noise(c, e, sfx::GRAVE_KEEPER_GRAAH);
        const bool far = e.sub & 1;
        e.vx = ahead(e, far ? FX(3) : FX(2.5));
        e.vy = far ? -FX(6) : -FX(4);
        e.step_s = 1;
        break;
      }
      Enemy* foot = kin(c, e, EnemyKind::GraveKeeperBlow);
      if (e.step_s == 1 && foot && (foot->hit_flags & 0x80)) {
        noise(c, e, sfx::WEAPON_HIT_A);
        e.vx = -e.vx / 2;
        e.vy = -FX(3);
        e.step_s = 2;
      }
      const bool landed_it = e.step_s == 2;
      if (e.vy > -FX(1)) {
        e.vy -= FX(0.0625);
        e.frame = FLYING_KICK;
      }
      if (e.vy > FX(1)) {
        if (enemy_land(e, c, kGround.data()) & 1) {
          e.held = false;
          noise(c, e, sfx::STOMP_HARD_B);
          go(e, LANDED);
          break;
        }
      } else {
        drift(e);
        e.vy += FX(0.25);
      }
      if (!landed_it) spring_off(e, c);
      break;
    }
    case LANDED:
      if (!e.step_s++) dust(e, c);
      if (!play(e, kLand.data())) go(e, CLOSE_IN);
      break;
    case KICK:
      if (!e.step_s) {
        e.vx = e.vy = 0;
        e.step_s = 1;
      }
      if (ends_pair(e, 4)) {
        noise(c, e, sfx::GRAVE_KEEPER_HIYAH);
        e.vx = ahead(e, FX(2));
      }
      enemy_walk(e, c, kAhead.data());
      ease(e.vx, 0x20);
      if (e.vx && !(c.timer & 7)) dust(e, c);
      if (!play(e, kKick.data())) go(e, CLOSE_IN);
      break;
    case DYING:
      if (e.step_s == 0) {
        e.vx = he_is_left(e, c) ? FX(2) : -FX(2);
        noise(c, e, sfx::GRAVE_KEEPER_DEATH);
        e.step_s = 1;
      } else if (e.step_s == 1) {
        enemy_walk(e, c, kAhead.data());
        ease(e.vx, 0x20);
        if (!play(e, kDeath.data())) e.step_s = 2;
      } else {
        blast(c, e, 0, 3);
        noise(c, e, sfx::FM_EXPLODE_B);
        e.gone = true;
      }
      break;
  }
}

void blow(Enemy& e, EnemyContext& c) {
  const Enemy* owner = kin(c, e, EnemyKind::GraveKeeper);
  if (!owner || owner->defeated) {
    e.gone = true;
    return;
  }
  e.x = owner->x;
  e.y = owner->y;
  e.flip = owner->flip;
  const size_t which = owner->frame == 5 ? 4 : owner->frame == 9 ? 8 : owner->frame == FLYING_KICK ? 12 : 0;
  if (!kBlows.loaded()) return;
  e.off_back = kBlows[which];
  e.off_y = kBlows[which + 1];
  e.half_w = kBlows[which + 2];
  e.half_h = kBlows[which + 3];
}
}  // namespace keeper

}  // namespace

std::vector<Enemy> make_fire_burst(int x, int y, const std::function<int()>& random) {
  // All one way at six speeds; or the slower three the other way; or fanned
  // out by speed.
  const int spread = random() & 3, way = ((random() & 0xF) << 8) - 0x800;
  std::vector<Enemy> out;
  for (int speed = 6; speed > 0; --speed) {
    Enemy e = make_explosion(x, y, 0, 0xC0);
    e.kind = EnemyKind::FireBurst;
    e.anim_set = 2;
    e.palette = ALONE | 0x1B6;
    e.blend = 0x30;
    e.opacity = 0x70;
    int pace = speed, turn = way;
    if (spread == 1 && speed > 3) {
      pace -= 3;
      turn -= 0x800;
    } else if (spread == 2) {
      turn += speed * 0xC0;
    }
    e.rotate = turn & 0xFFF;
    e.vx = isin(e.rotate) * (pace * 40 / 3);
    e.vy = -icos(e.rotate) * (pace * 40 / 3);
    out.push_back(e);
  }
  return out;
}

bool is_catacombs_enemy(EnemyKind k) {
  return is_catacombs_beast(k) || k == EnemyKind::Slime || k == EnemyKind::LargeSlime || k == EnemyKind::Wereskeleton || k == EnemyKind::GraveKeeper;
}

void update_catacombs_entity(Enemy& e, EnemyContext& c) {
  switch (e.kind) {
    case EnemyKind::FireBurst: return flames::update(e);
    case EnemyKind::Slime: case EnemyKind::LargeSlime: return slime::update(e, c);
    case EnemyKind::SlimeEnd: return slime::follow(e, c);
    case EnemyKind::Wereskeleton: return were::update(e, c);
    case EnemyKind::WereskeletonBone: return were::bone(e, c);
    case EnemyKind::WereskeletonWhip: return were::whip(e, c);
    case EnemyKind::WereskeletonPiece: return were::piece(e, c);
    case EnemyKind::GraveKeeper: return keeper::update(e, c);
    case EnemyKind::GraveKeeperBlow: return keeper::blow(e, c);
    default: return;
  }
}

}  // namespace rq
