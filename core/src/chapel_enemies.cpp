// The Royal Chapel's own creatures (decomp: src/st/dai): the Bone Halberd
// and its halberd's reach, and the pieces beaten ones fall apart into.
// Behaviour as the original's; every number it reads from the disc is a
// dai.* game table.
#include <algorithm>
#include <cstdlib>
#include <utility>
#include <vector>

#include "requiem/anim_pairs.h"
#include "requiem/collision.h"
#include "requiem/enemy.h"
#include "requiem/game_tables.h"
#include "requiem/room.h"
#include "requiem/sfx_ids.h"
#include "requiem/sprites.h"
#include "requiem/trig.h"

namespace rq {
namespace {

constexpr int OVL = 0x8000;

int px(const Enemy& e) { return fx_floor(e.x); }
int py(const Enemy& e) { return fx_floor(e.y); }
int play(Enemy& e, const uint8_t* pairs) { return play_pairs(e.pose, e.pose_timer, e.frame, pairs); }
void go(Enemy& e, int step) { e.step = step; e.step_s = 0; e.pose = e.pose_timer = 0; }
void sub(Enemy& e, int s) { e.step_s = s; e.pose = e.pose_timer = 0; }
void emit(EnemyContext& c, const Enemy& n) { if (c.spawned) c.spawned->push_back(n); }
void noise(EnemyContext& c, const Enemy& e, int id) { c.sfx_at(id, px(e) - c.cam_x, py(e) - c.cam_y); }
int gap_x(const Enemy& e, const EnemyContext& c) { return std::abs(px(e) - c.player_x); }
bool he_is_left(const Enemy& e, const EnemyContext& c) { return px(e) > c.player_x; }
// Faces Alucard (flip: the original's facingLeft, true when it faces right).
void face(Enemy& e, const EnemyContext& c) { e.flip = !he_is_left(e, c); }
Collider ground(const EnemyContext& c, int x, int y) {
  if (!c.room || x < 0 || y < 0 || x >= c.room->pixel_width() || y >= c.room->pixel_height()) return Collider{};
  return classify(*c.room, x, y);
}
void take_look(Enemy& e, const EnemyContext& c, int id, int set) {
  const auto* in = c.init_for(id);
  e.anim_set = in ? in->at(0) : OVL | set;
  e.palette = in ? in->at(3) : 0;
  e.frame = in ? in->at(1) : 1;
}
Enemy* partner(EnemyContext& c, const Enemy& e, EnemyKind kind) {
  if (!c.everyone) return nullptr;
  for (Enemy& o : *c.everyone)
    if (!o.gone && o.kind == kind && o.tag == e.tag && &o != &e) return &o;
  return nullptr;
}
// A second entity with numbers of its own (the enemy table's entry `name`),
// at `from`'s place and sharing its tag.
Enemy companion(const EnemyContext& c, const Enemy& from, EnemyKind kind, const char* name) {
  Enemy n;
  if (c.defs)
    if (const auto d = c.defs->find(name); d != c.defs->end()) n = make_enemy(d->second, 0, 0);
  n.kind = kind;
  n.x = from.x;
  n.y = from.y;
  n.flip = from.flip;
  n.z = from.z;
  n.tag = from.tag;
  n.anim_set = from.anim_set;
  n.palette = from.palette;
  n.flags &= ~(eflag::COUNTS_KILL | eflag::DROP_A | eflag::DROP_B | eflag::DESTROY_OFF | eflag::DESTROY_BARELY_OFF);
  return n;
}

// Walls ahead along chained sensors (the original's UnkCollisionFunc): 2 on
// one, else 0.
int wall_ahead(const Enemy& e, const EnemyContext& c, const int16_t* s, int count) {
  if (e.vx == 0) return 0;
  int x = px(e), y = py(e);
  for (int i = 0; i < count; ++i) {
    x += e.vx < 0 ? s[i * 2] : -s[i * 2];
    y += s[i * 2 + 1];
    const Collider k = ground(c, x, y);
    if ((k.effects & fx_bits::SIDE) && (i || !(k.effects & fx_bits::FLOOR_SLOPE))) return 2;
  }
  return 0;
}
// And pushed back out of one (CheckFieldCollision).
void out_of_wall(Enemy& e, const EnemyContext& c, const int16_t* s, int count) {
  if (e.vx == 0) return;
  int x = px(e), y = py(e);
  for (int i = 0; i < count; ++i) {
    x += e.vx < 0 ? s[i * 2] : -s[i * 2];
    y += s[i * 2 + 1];
    const Collider k = ground(c, x, y);
    if ((k.effects & fx_bits::SIDE) && (i || !(k.effects & fx_bits::FLOOR_SLOPE))) {
      e.x += fx_from_int(e.vx < 0 ? k.right : k.left);
      return;
    }
  }
}

// ---------------------------------------------------------------------------
// The pieces a beaten enemy flies apart into: each spins at its own rate,
// falls, and after its time is up bursts into a small explosion.
void update_piece(Enemy& e, EnemyContext& c) {
  if (--e.timer > 0) {
    e.rotate = (e.rotate + e.spin) & 0xFFF;
    if (e.vy < FX(6)) e.vy += FX(0.25);
    e.x += e.vx;
    e.y += e.vy;
    return;
  }
  emit(c, make_explosion(px(e), py(e), 0, e.z));
  e.gone = true;
}

// ---------------------------------------------------------------------------
// The Bone Halberd (e_bone_halberd.c). Paces toward Alucard while far, backs
// off while near, and when its wait between attacks has run out and he is
// in front of it, spins the halberd round and stabs; now and then it lunges
// at him instead and stabs one to four times. A wall or a drop ahead makes
// it hop. Its halberd is an entity of its own whose reach follows the
// pictures of the stab.
namespace halberd {
enum : int { SETUP, READY, IDLE, MOVE, SPIN_STAB, JUMP, DEATH, LUNGE };
enum : int { LUNGE_FACE, LUNGE_CLOSE, LUNGE_STAB, LUNGE_DONE };
enum : int { JUMP_CROUCH, JUMP_AIR, JUMP_LAND };
constexpr int ID = 0x076;

const GameTable<uint8_t> kIdle("dai.halberd_idle", 14);
const GameTable<uint8_t> kLunge("dai.halberd_lunge", 14);
const GameTable<uint8_t> kMove("dai.halberd_move", 14);
const GameTable<uint8_t> kSpinStab("dai.halberd_spin_stab", 60);
const GameTable<uint8_t> kHop("dai.halberd_hop", 10);
const GameTable<uint8_t> kLand("dai.halberd_land", 12);
const GameTable<uint16_t> kPieceSpin("dai.halberd_piece_spin", 9);
const GameTable<uint8_t> kPieceLife("dai.halberd_piece_life", 9);
const GameTable<int32_t> kPieceVx("dai.halberd_piece_vx", 9);
const GameTable<int32_t> kPieceVy("dai.halberd_piece_vy", 9);
const GameTable<int16_t> kPieceX("dai.halberd_piece_x", 10);
const GameTable<int16_t> kPieceY("dai.halberd_piece_y", 10);
const GameTable<uint8_t> kWaits("dai.halberd_waits", 8);        // two rows of four waits between attacks
const GameTable<int16_t> kFeet("dai.halberd_feet", 7);          // landing
const GameTable<int16_t> kStride("dai.halberd_stride", 4);      // walking: feet, then the wall and drop ahead
const GameTable<int16_t> kHopFeel("dai.halberd_hop_feel", 6);   // walls met in the air
const GameTable<int16_t> kReach("dai.halberd_reach", 32);       // per stab picture 13-20: x, y, half width, half height

constexpr int kSeen = 76, kTooFar = 92, kStrikeRange = 84, kLungeRange = 56;

// Each frame it walks: a wall or drop ahead sends it hopping; otherwise its
// wait between attacks counts down.
void stride(Enemy& e, EnemyContext& c) {
  const bool blocked = enemy_walk(e, c, kStride.data()) == 0x80 || (wall_ahead(e, c, kHopFeel.data(), 3) & 2);
  if (blocked) {
    go(e, JUMP);
  } else if (e.timer > 0) {
    e.timer -= 1;
    const bool lunges = e.timer == 0 && (c.rnd() & 3) == 0;
    if (lunges) go(e, LUNGE);
  } else {
    const bool facing = e.flip != he_is_left(e, c);
    if (facing && gap_x(e, c) < kStrikeRange) go(e, SPIN_STAB);
  }
}

void next_wait(Enemy& e) {
  e.cycle = (e.cycle + 1) & 3;
  e.timer = kWaits[size_t((e.params & 1) * 4 + e.cycle)];
}

void stab_sounds(Enemy& e, EnemyContext& c) {
  if (e.pose_timer) return;
  if (e.pose == 5) noise(c, e, sfx::FAST_SWORD_SWISHES);
  if (e.pose == 18) noise(c, e, sfx::WEAPON_STAB_B);
}

void fall_apart(Enemy& e, EnemyContext& c) {
  for (int i = 0; i < 9; ++i) {
    Enemy p;
    p.kind = EnemyKind::ChapelPiece;
    p.anim_set = e.anim_set;
    p.palette = e.hit_effect ? e.hit_effect : e.palette;  // not the flash of the last blow
    p.z = e.z;
    p.step = 1;
    p.flip = e.flip;
    p.params = i;
    p.frame = 32 + i;
    p.timer = kPieceLife[size_t(i)];
    p.spin = int16_t(kPieceSpin[size_t(i)]);
    p.x = e.x + fx_from_int(e.flip ? -kPieceX[size_t(i)] : kPieceX[size_t(i)]);
    p.y = e.y + fx_from_int(kPieceY[size_t(i)]);
    p.vx = e.flip ? -kPieceVx[size_t(i)] : kPieceVx[size_t(i)];
    p.vy = kPieceVy[size_t(i)];
    p.hitbox_state = 0;
    p.half_w = p.half_h = 0;
    p.flags = eflag::DESTROY_BARELY_OFF | eflag::DESTROY_OFF;
    emit(c, p);
  }
  c.sfx(sfx::SKELETON_DEATH_B);
  e.gone = true;
}

void update(Enemy& e, EnemyContext& c) {
  if (!kSpinStab.loaded()) return;
  if (e.defeated) e.step = DEATH;
  switch (e.step) {
    case SETUP:
      take_look(e, c, ID, 7);
      e.timer = 64;
      e.turn = 0;
      e.cycle = 0;
      emit(c, companion(c, e, EnemyKind::BoneHalberdAttack, "bone_halberd_attack"));
      e.step = READY;
      break;
    case READY:
      if (enemy_land(e, c, kFeet.data())) e.step = IDLE;
      break;
    case IDLE:  // drawing near, facing him
      if (!play(e, kIdle.data())) face(e, c);
      e.turn = e.flip;
      e.vx = e.turn ? FX(0.5) : FX(-0.5);
      if (gap_x(e, c) < kSeen) e.step = MOVE;
      stride(e, c);
      break;
    case MOVE:  // backing away from him
      if (!play(e, kMove.data())) face(e, c);
      e.turn = !e.flip;
      e.vx = e.turn ? FX(0.5) : FX(-0.5);
      if (gap_x(e, c) > kTooFar) e.step = IDLE;
      stride(e, c);
      break;
    case SPIN_STAB: {
      const int r = play(e, kSpinStab.data());
      stab_sounds(e, c);
      if (!r) {
        go(e, MOVE);
        next_wait(e);
      }
      break;
    }
    case LUNGE:
      switch (e.step_s) {
        case LUNGE_FACE:
          face(e, c);
          e.timer2 = 192;
          e.step_s = LUNGE_CLOSE;
          break;
        case LUNGE_CLOSE: {
          face(e, c);
          play(e, kLunge.data());
          const int walk = enemy_walk(e, c, kStride.data());
          e.vx = e.flip ? FX(2) : FX(-2);
          if ((walk & 0x80) || !--e.timer2) sub(e, LUNGE_DONE);
          if (gap_x(e, c) < kLungeRange) {
            e.timer2 = (c.rnd() & 3) + 1;  // how many stabs
            sub(e, LUNGE_STAB);
          }
          break;
        }
        case LUNGE_STAB:
          stab_sounds(e, c);
          if (!play(e, kSpinStab.data())) {
            face(e, c);
            e.pose = 2;  // straight back to the stab, without the spin
            e.pose_timer = 0;
            if (!--e.timer2) sub(e, LUNGE_DONE);
          }
          break;
        default:
          go(e, MOVE);
          next_wait(e);
          break;
      }
      break;
    case JUMP:
      switch (e.step_s) {
        case JUMP_CROUCH:
          if (!(play(e, kHop.data()) & 1)) {
            bool right = e.turn;
            if (!(c.rnd() & 3)) right = !right;  // sometimes back the other way
            e.vx = right ? FX(2) : FX(-2);
            e.vy = FX(-3);
            e.pose = e.pose_timer = 0;
            e.step_s = JUMP_AIR;
          }
          break;
        case JUMP_AIR:
          if (enemy_land(e, c, kFeet.data())) {
            noise(c, e, sfx::STOMP_HARD_C);
            e.step_s = JUMP_LAND;
          }
          out_of_wall(e, c, kHopFeel.data(), 2);
          break;
        default:
          if (!play(e, kLand.data())) go(e, MOVE);
          break;
      }
      break;
    case DEATH:
      fall_apart(e, c);
      break;
  }
}

// The halberd's reach: the stab's pictures 13 to 20 each hold it out
// differently; any other picture has none.
void update_reach(Enemy& e, EnemyContext& c) {
  const Enemy* owner = partner(c, e, EnemyKind::BoneHalberd);
  if (!owner || owner->defeated) {
    e.gone = true;
    return;
  }
  e.step = 1;
  e.hitbox_state = 1;  // hurts; can't be struck
  e.max_hp = e.hp = 0;
  e.x = owner->x;
  e.y = owner->y;
  e.flip = owner->flip;
  int k = owner->frame - 13;
  if (k < 0 || k > 7) k = 0;
  e.off_back = kReach[size_t(k * 4)];
  e.off_y = kReach[size_t(k * 4 + 1)];
  e.half_w = kReach[size_t(k * 4 + 2)];
  e.half_h = kReach[size_t(k * 4 + 3)];
}
}  // namespace halberd


// One part of a beaten enemy's last picture flying off (the Corner Guard's
// end): tossed up and to one side at random, turning, then a small burst.
void update_part(Enemy& e, EnemyContext& c) {
  if (e.step == 0) {
    e.vx = fx_from_int(0) + ((c.rnd() & 0x1F) << 12) - FX(1);
    e.vy = -((c.rnd() & 0x1F) << 12);
    e.timer = (c.rnd() & 0xF) + 8;
    e.spin = e.vx > 0 ? -32 : 32;
    e.step = 1;
  }
  e.rotate = (e.rotate + e.spin) & 0xFFF;
  e.vy += 0x1800;
  e.x += e.vx;
  e.y += e.vy;
  if (--e.timer > 0) return;
  emit(c, make_explosion(px(e), py(e), 0, e.z));
  e.gone = true;
}

// Each part of the picture `e` shows, as a ChapelPart from its middle.
void scatter_parts(Enemy& e, EnemyContext& c) {
  const auto* parts = c.parts_of(e.anim_set, e.frame);
  const int n = parts ? int(parts->size()) : 8;
  for (int k = 0; k < n; ++k) {
    Enemy p;
    p.kind = EnemyKind::ChapelPart;
    p.anim_set = e.anim_set;
    p.palette = e.hit_effect ? e.hit_effect : e.palette;
    p.frame = e.frame;
    p.params = k;
    p.flip = e.flip;
    p.z = e.z + 2;
    p.x = e.x;
    p.y = e.y;
    if (parts) {
      const auto& q = (*parts)[size_t(k)];
      const int mid_x = q[0] + q[2] / 2;
      p.x += fx_from_int(e.flip ? -mid_x : mid_x);
      p.y += fx_from_int(q[1] + q[3] / 2);
    }
    p.hitbox_state = 0;
    p.half_w = p.half_h = 0;
    p.flags = eflag::DESTROY_OFF | eflag::DESTROY_BARELY_OFF;
    emit(c, p);
  }
}

// ---------------------------------------------------------------------------
// The Corner Guard (e_corner_guard.c): a skeleton that keeps to a staircase,
// looking up or down it toward Alucard. Below him it creeps up, slashing
// when he is close; above, it creeps down and, when its wait is over, winds
// up and lunges down the stairs. It shakes its head whenever he passes to
// its other side. It never leaves the steps.
namespace corner_guard {
enum : int { SETUP, LAND, WATCH, SHAKE, UPHILL, DOWNHILL, SLASH, LUNGE, DEATH };
enum : int { WIND_UP, DASH, DASHING, SLOWING, LOOK_BACK };
constexpr int ID = 0x0B4;

const GameTable<int16_t> kHead("dai.guard_head", 8);    // landing
const GameTable<int16_t> kFeet("dai.guard_feet", 4);    // walking
const GameTable<int16_t> kStep("dai.guard_step", 4);    // the next step down / up: x, y each
const GameTable<int16_t> kWaits("dai.guard_waits", 4);
const GameTable<uint8_t> kDown("dai.guard_down", 10);
const GameTable<uint8_t> kWindUp("dai.guard_wind_up", 18);
const GameTable<uint8_t> kLunge("dai.guard_lunge", 24);
const GameTable<uint8_t> kShake("dai.guard_shake", 14);
const GameTable<uint8_t> kUp("dai.guard_up", 10);
const GameTable<uint8_t> kSlash("dai.guard_slash", 32);
const GameTable<int8_t> kBlade("dai.guard_blade", 16);       // reaches: x, y, half width, half height
const GameTable<uint8_t> kBladeOf("dai.guard_blade_of", 28);  // which reach, by picture

constexpr int kNear = 96, kSlashRange = 48, kTurnBack = 64;

bool he_is_below(const Enemy& e, const EnemyContext& c) { return he_is_left(e, c); }
// Stays on the staircase: a step that leaves it is taken back.
void keep_to_stairs(Enemy& e, const EnemyContext& c) {
  const int k = e.vx > 0 ? 2 : 0;
  if (ground(c, px(e) + kStep[size_t(k)], py(e) + kStep[size_t(k + 1)]).effects & fx_bits::FLOOR_SLOPE) return;
  e.x -= e.vx;
  e.vx = 0;
}
// After a step: shake its head if he crossed over, else carry on.
void look_again(Enemy& e, const EnemyContext& c, int next) {
  if (he_is_below(e, c) != bool(e.cycle)) go(e, SHAKE);
  else go(e, next);
}
// Its walk up (or down) the steps: with `forward` it heads toward him at
// its own pace, otherwise backs off until he is far, then turns back.
void creep(Enemy& e, EnemyContext& c, bool down, const uint8_t* walk) {
  const int32_t toward = down ? FX(-0.75) : FX(0.5), away = down ? FX(0.5) : FX(-0.75);
  if (e.step_s == 0) {
    e.vx = bool(e.cycle) != bool(e.turn) ? away : toward;
    e.timer = kWaits[size_t(c.rnd() & 3)];
    e.step_s = 1;
  }
  play(e, walk);
  enemy_walk(e, c, kFeet.data());
  keep_to_stairs(e, c);
  if (bool(e.cycle) != bool(e.turn) && gap_x(e, c) > kNear) {
    e.turn = e.cycle;
    e.vx = toward;
  }
  if (e.timer > 0) {
    --e.timer;
    return;
  }
  if (gap_x(e, c) < (down ? kNear : kSlashRange)) go(e, down ? LUNGE : SLASH);
  if (he_is_below(e, c) != bool(e.cycle)) go(e, SHAKE);
}

void die(Enemy& e, EnemyContext& c) {
  scatter_parts(e, c);
  Enemy boom = make_explosion(px(e), py(e), 2, e.z);
  emit(c, boom);
  noise(c, e, sfx::CORNER_GUARD_DEATH);
  e.gone = true;
}

void update(Enemy& e, EnemyContext& c) {
  if (!kSlash.loaded()) return;
  if (e.defeated && e.step < DEATH) go(e, DEATH);
  switch (e.step) {
    case SETUP:
      take_look(e, c, ID, 4);
      e.frame = 1;
      emit(c, companion(c, e, EnemyKind::CornerGuardAttack, "corner_guard_attack"));
      e.step = LAND;
      [[fallthrough]];
    case LAND:
      if (enemy_land(e, c, kHead.data()) & 1) {
        e.cycle = c.rnd() & 1;
        e.turn = e.cycle;
        go(e, WATCH);
      }
      break;
    case WATCH:
      e.frame = 1;
      if (gap_x(e, c) < kNear) {
        if (he_is_below(e, c) != bool(e.cycle)) go(e, SHAKE);
        else go(e, e.cycle ? DOWNHILL : UPHILL);
      }
      break;
    case SHAKE:
      if (!play(e, kShake.data())) {
        e.cycle = he_is_below(e, c);
        e.turn = e.cycle;
        go(e, e.cycle ? DOWNHILL : UPHILL);
      }
      break;
    case UPHILL: creep(e, c, false, kUp.data()); break;
    case DOWNHILL: creep(e, c, true, kDown.data()); break;
    case SLASH:
      if (e.step_s == 0) {
        noise(c, e, sfx::BONE_SWORD_SWISH_B);
        e.step_s = 1;
      }
      if (!play(e, kSlash.data())) look_again(e, c, UPHILL);
      break;
    case LUNGE:
      switch (e.step_s) {
        case WIND_UP:
          if (!play(e, kWindUp.data())) sub(e, DASH);
          break;
        case DASH:
          e.vx = FX(-3);
          noise(c, e, sfx::WHIP_TWIRL_SWISH);
          noise(c, e, sfx::SCRAPE_B);
          e.step_s = DASHING;
          [[fallthrough]];
        case DASHING:
          enemy_walk(e, c, kFeet.data());
          keep_to_stairs(e, c);
          e.vx -= e.vx / 16;
          if ((c.timer & 7) == 0 && std::abs(e.vx) > FX(0.75)) enemy_puffs(c, e, 1, 1, 12, 8, 5, 1);
          if (!play(e, kLunge.data())) e.step_s = SLOWING;
          break;
        case SLOWING:
          e.vx -= e.vx / 8;
          if (std::abs(e.vx) < FX(0.25)) e.step_s = LOOK_BACK;
          break;
        default:
          if (he_is_below(e, c) != bool(e.cycle)) {
            go(e, SHAKE);
          } else {
            if (gap_x(e, c) < kTurnBack) e.turn = !e.cycle;
            go(e, DOWNHILL);
          }
          break;
      }
      break;
    case DEATH:
      die(e, c);
      return;
  }
  // Its own body, lower and longer while it lunges.
  const bool low = e.frame >= 10 && e.frame < 14;
  e.half_w = low ? 17 : 7;
  e.half_h = low ? 9 : 22;
  e.off_back = low ? -6 : 0;
  e.off_y = low ? 12 : 2;
}

// Its sword's reach, by the picture it shows.
void update_blade(Enemy& e, EnemyContext& c) {
  const Enemy* owner = partner(c, e, EnemyKind::CornerGuard);
  if (!owner || owner->defeated) {
    e.gone = true;
    return;
  }
  e.step = 1;
  e.hitbox_state = 1;
  e.max_hp = e.hp = 0;
  e.x = owner->x;
  e.y = owner->y;
  e.flip = owner->flip;
  const size_t at = size_t(kBladeOf[size_t(std::clamp(owner->frame, 0, 27))]) * 4;
  e.off_back = kBlade[at];
  e.off_y = kBlade[at + 1];
  e.half_w = kBlade[at + 2];
  e.half_h = kBlade[at + 3];
}
}  // namespace corner_guard

// ---------------------------------------------------------------------------
// The Bone Pillar (e_bone_pillar.c): a column of two dragon skulls, the
// lower breathing fire down and back to its left, the upper up to its
// right, each when Alucard is on its side and its wait (a rising and
// falling list) has run out. Some carry a spiked ball instead of an upper
// skull. With the lower skull gone, the upper one tumbles off bouncing; a
// ball rolls away and can't be harmed.
namespace bone_pillar {
enum : int { SETUP, STACK, READY, WAIT, BREATHE, DEATH = 8, TUMBLE = 10 };
enum : int { BALL_SETUP, BALL_HELD, BALL_BOUNCE, BALL_ROLL };
enum : int { FIRE_SETUP, FIRE_BURN, FIRE_EMBERS_START, FIRE_EMBERS };
enum : int { PART_SETUP, PART_HOLD, PART_FALL, PART_REST };
constexpr int ID = 0x0B7, FIRE_ID = 0x0B8, BALL_ID = 0x0B9;

const GameTable<int16_t> kFeet("dai.pillar_feet", 8);
const GameTable<int16_t> kBallFeet("dai.pillar_ball_feet", 4);
const GameTable<int16_t> kPartsAt("dai.pillar_parts_at", 8);  // the pieces' places: upper skull's two, then lower's
const GameTable<int16_t> kPartFoot("dai.pillar_part_foot", 4);
const GameTable<int16_t> kTumbleFeel("dai.pillar_tumble_feel", 4);  // angles round the tumbling skull it feels the floor at
const GameTable<uint8_t> kGlowLow("dai.pillar_glow_low", 54);
const GameTable<uint8_t> kGlowHigh("dai.pillar_glow_high", 52);
const GameTable<uint8_t> kFlame("dai.pillar_flame", 24);
const GameTable<int16_t> kWaits("dai.pillar_waits", 8);

constexpr int kWakes = 112, kForgets = 128;

int base_palette(const EnemyContext& c) {
  const auto* in = c.init_for(ID);
  return in ? in->at(3) : 0;
}

void update(Enemy& e, EnemyContext& c) {
  if (!kGlowLow.loaded()) return;
  if (e.defeated && e.step < DEATH) go(e, DEATH);
  if (e.aux_state) {  // the skull below it is gone
    e.aux_state = 0;
    go(e, TUMBLE);
  }
  const bool upper = e.params & 0xFF;
  switch (e.step) {
    case SETUP:
      take_look(e, c, ID, 5);
      e.palette = base_palette(c) + 1;
      e.frame = upper ? 9 : 1;
      e.off_back = upper ? -1 : -3;
      e.off_y = upper ? -14 : 13;
      if (upper) {
        go(e, READY);
        break;
      }
      e.step = STACK;
      [[fallthrough]];
    case STACK:
      if (enemy_land(e, c, kFeet.data()) & 1) {
        if (e.params & 0x100) {
          Enemy ball = companion(c, e, EnemyKind::BonePillarBall, "bone_pillar_ball");
          ball.x = e.x + fx_from_int(8);
          ball.y = e.y - fx_from_int(8);
          emit(c, ball);
          e.params = 0;
        } else {
          Enemy top = companion(c, e, EnemyKind::BonePillar, "bone_pillar_skull");
          top.params = 1;
          top.flags = e.flags;
          emit(c, top);
        }
        go(e, READY);
      }
      break;
    case READY:
      if (gap_x(e, c) < kWakes) go(e, WAIT);
      break;
    case WAIT:
      if (e.step_s == 0) {
        e.timer = kWaits[size_t(e.cycle)];
        e.cycle = (e.cycle + 1) & 7;
        e.step_s = 1;
      }
      e.frame = upper ? 9 : 1;
      if (upper == !he_is_left(e, c) && --e.timer == 0) go(e, BREATHE);
      if (gap_x(e, c) > kForgets) go(e, WAIT);
      break;
    case BREATHE: {
      e.palette = base_palette(c) + ((c.timer & 2) ? 0 : 1);
      const int r = play(e, upper ? kGlowHigh.data() : kGlowLow.data());
      if (!r) {
        e.palette = base_palette(c) + 1;
        go(e, WAIT);
      }
      if (e.pose == 17 && (r & 0x80)) {
        Enemy fire = companion(c, e, EnemyKind::BonePillarFire, "bone_pillar_fire");
        fire.flip = upper;
        fire.y += fx_from_int(upper ? -14 : 8);
        emit(c, fire);
      }
      break;
    }
    case DEATH: {
      const size_t from = upper ? 0 : 4;
      for (int i = 0; i < 2; ++i) {
        Enemy part;
        part.kind = EnemyKind::BonePillarPart;
        part.anim_set = e.anim_set;
        part.palette = base_palette(c);
        part.z = e.z;
        part.params = i + (upper ? 0 : 2);
        part.x = e.x + fx_from_int(kPartsAt[from + size_t(i) * 2]);
        part.y = e.y + fx_from_int(kPartsAt[from + size_t(i) * 2 + 1]);
        part.flags = eflag::DESTROY_OFF;
        emit(c, part);
      }
      emit(c, make_explosion(px(e), py(e), 2, e.z));
      if (!upper && c.everyone)
        for (Enemy& o : *c.everyone)
          if (!o.gone && o.tag == e.tag && &o != &e &&
              (o.kind == EnemyKind::BonePillarBall || (o.kind == EnemyKind::BonePillar && o.params)))
            o.aux_state = 1;
      noise(c, e, sfx::QUICK_STUTTER_EXPLODE_B);
      e.gone = true;
      break;
    }
    case TUMBLE:
      if (e.step_s == 0) {
        e.frame = 24;
        e.off_back = e.off_y = 0;
        e.vx = FX(-0.75);
        e.vy = FX(-1);
        e.flags |= eflag::DESTROY_OFF;
        e.step_s = 1;
      }
      e.rotate = (e.rotate - 0x20) & 0xFFF;
      e.x += e.vx;
      e.y += e.vy;
      e.vy += FX(0.1875);
      for (int i = 0; i < 4; ++i) {
        const int a = (e.rotate + kTumbleFeel[size_t(i)]) & 0xFFF;
        const Collider k = ground(c, px(e) + ((icos(a) * 14) >> 12), py(e) + ((isin(a) * 14) >> 12));
        if (k.effects & fx_bits::SOLID) {
          noise(c, e, sfx::SKULL_KNOCK_B);
          e.y += fx_from_int(k.top);
          e.vy = -e.vy;
          e.vy -= e.vy / 2;
          break;
        }
      }
      break;
  }
}

// A beaten tumbling skull bursts into a fireball where it is.
bool tumbling_end(Enemy& e, EnemyContext& c) {
  if (!(e.defeated && e.step == TUMBLE)) return false;
  noise(c, e, sfx::QUICK_STUTTER_EXPLODE_B);
  emit(c, make_explosion(px(e), py(e), 1, e.z));
  e.gone = true;
  return true;
}

void update_ball(Enemy& e, EnemyContext& c) {
  if (e.defeated) {
    noise(c, e, sfx::QUICK_STUTTER_EXPLODE_B);
    emit(c, make_explosion(px(e), py(e), 3, e.z));
    e.gone = true;
    return;
  }
  const int pal = base_palette(c);
  switch (e.step) {
    case BALL_SETUP:
      take_look(e, c, BALL_ID, 5);
      e.frame = 22;
      e.half_w = e.half_h = 13;
      e.palette = pal;
      e.alpha = pal + 2;  // the ring of spikes behind it
      e.step = BALL_HELD;
      [[fallthrough]];
    case BALL_HELD:
      if (e.aux_state) {
        e.hp = e.max_hp = 0x7FFF;  // it can't be harmed now
        e.hitbox_state = 1;
        e.vx = FX(-0.75);
        e.vy = FX(-1);
        e.flags |= eflag::DESTROY_OFF;
        e.step = BALL_BOUNCE;
      }
      break;
    case BALL_BOUNCE: {
      e.x += e.vx;
      e.y += e.vy;
      e.rotate = (e.rotate - 0x40) & 0xFFF;
      e.vy += FX(0.25);
      const Collider k = ground(c, px(e), py(e) + 8);
      if (k.effects & fx_bits::SOLID) {
        noise(c, e, e.timer2 ? sfx::METAL_CLANG_B : sfx::PLATE_LORD_BALL_IMPACT);
        e.timer2 = 1;
        e.y += fx_from_int(k.top);
        e.vy = -e.vy;
        e.vy -= e.vy / 2;
        if (std::abs(e.vy) < FX(0.5)) e.step = BALL_ROLL;
      }
      break;
    }
    default:
      enemy_walk(e, c, kBallFeet.data());
      e.rotate = (e.rotate - 0x80) & 0xFFF;
      e.vx = FX(-1.75);
      break;
  }
  if (e.aux_state) {  // loose, it flickers
    const bool lit = c.timer & 2;
    e.palette = pal + (lit ? 0 : 1);
    e.alpha = pal + (lit ? 2 : 3);
  }
}

// The breath: one long tongue of flame slanting down (or up) away from
// the skull, then sparks drifting up and fading.
void update_fire(Enemy& e, EnemyContext& c) {
  switch (e.step) {
    case FIRE_SETUP:
      take_look(e, c, FIRE_ID, 5);
      e.pal2 = e.palette + 0xB;  // the flame's own colours, eleven past the pillar's
      e.frame = 1;
      e.half_w = 21;
      e.half_h = 24;
      e.off_back = -32;
      e.off_y = e.flip ? -24 : 30;
      e.hitbox_state = 1;
      noise(c, e, sfx::FIREBALL_SHOT_A);
      e.step = FIRE_BURN;
      [[fallthrough]];
    case FIRE_BURN:
      if (!play(e, kFlame.data())) {
        e.hitbox_state = 0;
        e.half_w = e.half_h = 0;
        e.step = FIRE_EMBERS_START;
      }
      break;
    case FIRE_EMBERS_START:
      // Sixteen sparks along the flame: x, y, how often each rises, brightness lost.
      e.path.clear();
      for (int i = 0; i < 16; ++i) {
        const int across = (c.rnd() & 0x1F) + 16;
        const int dx = e.flip ? across : -across;
        e.path.push_back(px(e) + dx);
        e.path.push_back(py(e) - dx - (c.rnd() & 0x1F) + 8);
        e.path.push_back((c.rnd() & 7) + 1);
      }
      e.timer = 48;
      e.life = 0;
      e.step = FIRE_EMBERS;
      [[fallthrough]];
    default:
      for (size_t i = 0; i + 3 <= e.path.size(); i += 3)
        if (c.timer % uint32_t(e.path[i + 2]) == 0) --e.path[i + 1];
      e.life += 2;
      if (--e.timer == 0) e.gone = true;
      break;
  }
}

// A piece of a beaten skull: holds a moment (the second piece twice as
// long), drops until it meets the floor, rests, then bursts.
void update_part(Enemy& e, EnemyContext& c) {
  const int which = e.params & 0xF;
  if (e.step == PART_SETUP) {
    e.hitbox_state = 0;
    e.half_w = e.half_h = 0;
    e.frame = 18 + which;
    e.z += which;
    e.timer = 12 << (which & 1);
    e.step = PART_HOLD;
    return;
  }
  const bool falling = e.step == PART_FALL;
  if (!falling) {
    if (--e.timer > 0) return;
    if (e.step == PART_HOLD) {
      e.step = PART_FALL;
    } else {
      emit(c, make_explosion(px(e), py(e), 0, e.z));
      e.gone = true;
    }
    return;
  }
  e.x += e.vx;
  e.y += e.vy;
  e.vy += FX(0.15625);
  const Collider under = ground(c, px(e), py(e) + kPartFoot[size_t(e.params & 3)]);
  if (!(under.effects & fx_bits::SOLID)) return;
  e.y += fx_from_int(under.top);
  e.timer = 14;
  e.step = PART_REST;
}
}  // namespace bone_pillar

// ---------------------------------------------------------------------------
// The Winged Guard (e_winged_guard.c): a skeleton on bat's wings that flies
// straight across toward the side Alucard was on when it came, bobbing
// gently. Beaten, it comes apart into eight pieces that tumble away from
// him, now and then bursting.
namespace winged_guard {
const GameTable<uint8_t> kFlap("dai.winged_guard_flap", 14);
const GameTable<int32_t> kScatter("dai.winged_guard_scatter", 16);  // a piece's push: x, y

void update(Enemy& e, EnemyContext& c) {
  if (!kFlap.loaded()) return;
  if (e.defeated) {
    noise(c, e, sfx::SKELETON_DEATH_C);
    emit(c, make_explosion(px(e), py(e), 2, e.z));
    const int32_t away = he_is_left(e, c) ? FX(0.5) : FX(-0.5);
    for (int i = 0; i < 8; ++i) {
      Enemy p;
      p.kind = EnemyKind::WingedGuardPart;
      p.anim_set = e.anim_set;
      p.palette = e.hit_effect ? e.hit_effect : e.palette;
      p.x = e.x;
      p.y = e.y;
      p.z = e.z;
      p.flip = e.flip;
      p.params = i;
      p.frame = 5 + i;
      p.step = 1;
      const int32_t push = kScatter[size_t(i * 2)];
      p.vx = e.vx + (e.flip ? push : -push) + away;
      p.vy = e.vy + kScatter[size_t(i * 2 + 1)];
      p.hitbox_state = 0;
      p.half_w = p.half_h = 0;
      p.flags = eflag::DESTROY_OFF | eflag::DESTROY_BARELY_OFF;
      emit(c, p);
    }
    e.gone = true;
    return;
  }
  if (e.step == 0) {
    take_look(e, c, 0x080, 8);
    e.off_y = 2;
    e.flip = !he_is_left(e, c);
    e.vx = e.flip ? FX(1) : FX(-1);
    e.flags |= eflag::DESTROY_OFF;
    e.step = 1;
  }
  play(e, kFlap.data());
  if (e.pose_timer == 0 && e.pose == 2) noise(c, e, sfx::WING_FLAP_A);
  e.x += e.vx;
  e.y += e.vy;
  e.vy = isin(e.rotate) << 2;  // a quarter px either way at most
  e.rotate = (e.rotate + 16) & 0xFFF;
}

void update_part(Enemy& e, EnemyContext& c) {
  e.x += e.vx;
  e.y += e.vy;
  e.vy += FX(0.1875);
  e.spin += 128;
  if (e.params == 0) e.rotate = e.spin & 0xFFF;  // the skull turns as it goes
  if ((c.rnd() & 0x3F) == 0) emit(c, make_explosion(px(e), py(e), 0, e.z));
}
}  // namespace winged_guard

// ---------------------------------------------------------------------------
// The tower's birds (e_crow.c). A black crow perches until Alucard comes
// near, then dives at him and climbs back to its perch height, hovers a
// while and dives again; beaten, it tumbles down. A blue raven, once he is
// near, drops or rises to his height (unharmable while it does), hovers a
// moment and darts off at him, curving upward.
namespace crows {
enum : int { SETUP, PERCH, HOVER, DIVE, FALL };
enum : int { DIVE_START, DIVING, CLIMBING };
enum : int { R_SETUP, R_PERCH, R_LEAVE, R_LEVEL, R_HOVER, R_DART };

const GameTable<uint8_t> kPerch("dai.crow_perch", 14);
const GameTable<uint8_t> kHover("dai.crow_hover", 10);
const GameTable<uint8_t> kDive("dai.crow_dive", 10);
const GameTable<uint8_t> kFall("dai.crow_fall", 8);
const GameTable<uint8_t> kRavenPerch("dai.raven_perch", 6);
const GameTable<uint8_t> kRavenLevel("dai.raven_level", 10);
const GameTable<uint8_t> kRavenHover("dai.raven_hover", 10);
const GameTable<int16_t> kBoxes("dai.crow_boxes", 72);  // by picture: x, y, half width, half height

void box(Enemy& e) {
  const size_t at = size_t(std::clamp(e.frame, 0, 17)) * 4;
  e.off_back = kBoxes[at];
  e.off_y = kBoxes[at + 1];
  e.half_w = kBoxes[at + 2];
  e.half_h = kBoxes[at + 3];
}
void face_him(Enemy& e, const EnemyContext& c) { e.flip = !he_is_left(e, c); }
int gap_y(const Enemy& e, const EnemyContext& c) { return std::abs(py(e) - c.player_y); }

// Below its perch height (room y kept in aux_y) or not.
bool below_perch(const Enemy& e) { return e.y > e.aux_y; }
void fly(Enemy& e) { e.x += e.vx; e.y += e.vy; }

// The black crow, one phase a function.
void crow_wait(Enemy& e, EnemyContext& c, const uint8_t* anim, bool ready) {
  if (!play(e, anim)) face_him(e, c);
  if (ready) go(e, DIVE);
}
void crow_dive(Enemy& e, EnemyContext& c) {
  if (e.step_s == DIVE_START) {
    face_him(e, c);
    e.vx = FX(1.5) * (e.flip ? 1 : -1);
    e.vy = FX(4);
    noise(c, e, sfx::CROW_CAW);
    e.step_s = DIVING;
    return;
  }
  fly(e);
  if (e.step_s == DIVING) {
    // Down fast, slowing all the while, then back up past its perch.
    const bool rushing = e.vy < FX(-2);
    play(e, rushing ? kDive.data() : kHover.data());
    if (!rushing) e.vy -= FX(0.125);
    if (e.vy < 0 && !below_perch(e)) {
      e.vx = 0;
      e.step_s = CLIMBING;
    }
    return;
  }
  // Settling back down to the perch height, then a while hovering there.
  play(e, kDive.data());
  e.vy = std::min(FX(0.5), e.vy + FX(0.25));
  if (!below_perch(e)) return;
  e.frame = 1;
  e.timer = 128;
  e.flip = he_is_left(e, c);  // turned away from him, as the original
  go(e, HOVER);
}
bool crow_fall(Enemy& e, EnemyContext& c) {
  fly(e);
  e.vy += FX(0.09375);
  e.rotate = (e.rotate + 64) & 0xFFF;
  if (play(e, kFall.data())) return false;
  emit(c, make_explosion(px(e), py(e), 0, e.z));
  e.gone = true;
  return true;
}

void update_crow(Enemy& e, EnemyContext& c) {
  if (!kBoxes.loaded()) return;
  if (e.defeated && e.step != FALL) {
    noise(c, e, sfx::CROW_DEATH);
    e.hitbox_state = 0;
    e.vy = 0;
    go(e, FALL);
  }
  if (e.step == SETUP) {
    take_look(e, c, 0x073, 10);
    e.frame = 1;
    e.z = 176;
    e.aux_y = e.y;
    e.step = PERCH;
  } else if (e.step == PERCH) {
    crow_wait(e, c, kPerch.data(), gap_x(e, c) < 80 && gap_y(e, c) < 64);
  } else if (e.step == HOVER) {
    const bool done = e.timer == 0;
    if (!done) e.timer -= 1;
    crow_wait(e, c, kHover.data(), done);
  } else if (e.step == DIVE) {
    crow_dive(e, c);
  } else if (crow_fall(e, c)) {
    return;
  }
  box(e);
}

// The blue raven.
void raven_dart(Enemy& e) {
  fly(e);
  e.vy -= FX(0.03125);
  e.vx += FX(0.0625) * (e.flip ? 1 : -1);
}

void update_raven(Enemy& e, EnemyContext& c) {
  if (!kBoxes.loaded()) return;
  const bool levelling = e.step == R_LEVEL;  // can't be beaten while it comes to his height
  if (e.defeated && !levelling) {
    noise(c, e, sfx::CROW_DEATH);
    emit(c, make_explosion(px(e), py(e), 0, e.z));
    e.gone = true;
    return;
  }
  const bool near = gap_x(e, c) < 96 && gap_y(e, c) < 48;
  if (e.step == R_SETUP) {
    take_look(e, c, 0x072, 10);
    e.frame = 11;
    e.z = 176;
    e.step = R_PERCH;
  } else if (e.step == R_PERCH) {
    if (!play(e, kRavenPerch.data())) face_him(e, c);
    if (near) go(e, R_LEAVE);
  } else if (e.step == R_LEAVE) {
    face_him(e, c);
    e.vx = 0;
    e.vy = c.player_y > py(e) ? FX(1) : FX(-1);
    go(e, R_LEVEL);
  } else if (levelling) {
    play(e, kRavenLevel.data());
    fly(e);
    if (gap_y(e, c) < 8) {
      go(e, R_HOVER);
      e.timer = 32;
    }
  } else {
    play(e, kRavenHover.data());
    if (e.step == R_DART) {
      raven_dart(e);
    } else if (--e.timer == 0) {
      noise(c, e, sfx::CROW_CAW);
      e.vx = FX(2) * (e.flip ? 1 : -1);
      e.flags |= eflag::DESTROY_OFF;
      e.step = R_DART;
    }
  }
  box(e);
}
}  // namespace crows

// ---------------------------------------------------------------------------
// The Hunting Girl (e_hunting_girl.h, shared with the Colosseum): a ghost
// girl floating at her own height, a sword as long as she is in her hands,
// her spirit flaring up behind her now and then. She keeps her guard up,
// edges back when Alucard is close and cuts when he comes in range or
// passes behind her, three flurries in turn, each tip leaving a fading
// streak. A blow knocks her back; beaten, she falls burning.
namespace hunting_girl {
enum : int { SETUP, READY, IDLE, GUARD, RECOVER, ATTACK, MOVE, BACK_OFF, HIT, DEATH };
enum : int { SPIRIT_IDLE, SPIRIT_RECOVER, SPIRIT_ATTACK, SPIRIT_HURT };  // her spirit's pictures (hurt: 3 or 4)
constexpr int ID = 0x0E3, kSword = 48, kLines = 31;
constexpr int HALT = 0x7FFF, LOOP = 0xFFF;

const GameTable<uint8_t> kFloat("dai.girl_float", 6);
const GameTable<int16_t> kFeet("dai.girl_feet", 8);
const GameTable<uint8_t> kStreakFade("dai.girl_streak_fade", 3);  // red, green, blue lost a frame
const GameTable<int16_t> kSpirits("dai.girl_spirits", 30);        // u, v, width, height, x, y
const GameTable<int16_t> kMoves("dai.girl_moves", 132);           // patterns of (x, y, angle, frames)
const GameTable<uint32_t> kFlurries("dai.girl_flurries", 3);      // the three cuts, as pattern addresses

// The patterns, in the order they lie: guard, edging back, the turn before
// a cut, the guard after a blow, then the three flurries. Each ends with
// HALT (hold) or LOOP (begin again).
int pattern_start(int n) {
  int at = 0;
  for (int k = 0; k < n && at < 33; ++at)
    if (kMoves[size_t(at * 4)] == HALT || kMoves[size_t(at * 4)] == LOOP) ++k;
  return at;
}
enum : int { P_GUARD, P_BACK, P_WIND, P_REST, P_CUTS };
// Which pattern the flurry in turn (0-2) is: the addresses only say where
// they lie relative to each other, so line them up with the patterns' own.
int flurry(int turn) {
  uint32_t low = kFlurries[0];
  for (size_t i = 1; i < 3; ++i) low = std::min(low, kFlurries[i]);
  for (int base = P_CUTS; base < P_CUTS + 3; ++base) {
    const uint32_t shift = low - uint32_t(pattern_start(base)) * 8;
    int found = -1;
    bool all = true;
    for (int t = 0; t < 3; ++t) {
      int which = -1;
      for (int p = P_CUTS; p < P_CUTS + 3; ++p)
        if (uint32_t(pattern_start(p)) * 8 + shift == kFlurries[size_t(t)]) which = p;
      if (which < 0) all = false;
      if (t == turn) found = which;
    }
    if (all) return found;
  }
  return P_CUTS + turn;
}

int16_t wrap(int a) { return int16_t(a); }
// Where along her sword a point `quarters` / 4 out lies.
void sword_point(const Enemy& e, int quarters, int& x, int& y) {
  const int turn = e.flip ? -e.rotate : e.rotate;
  x = px(e) + ((isin(turn) * -kSword) >> 12) * quarters / 4;
  y = py(e) + ((icos(turn) * kSword) >> 12) * quarters / 4;
}

// Her streaks: in e.path, 8 numbers a line: tip then start, fading (0 no),
// red, green, blue.
void streak_begin(Enemy& e) {
  if (e.path.size() >= size_t(kLines * 8)) return;
  int x, y;
  sword_point(e, 4, x, y);
  e.path.insert(e.path.end(), {x, y, x, y, 0, 192, 64, 128});
}
void streak_follow(Enemy& e) {
  if (e.path.size() < 8 || e.path[e.path.size() - 4] != 0) return;
  sword_point(e, 4, e.path[e.path.size() - 8], e.path[e.path.size() - 7]);
}
void streaks_fade(Enemy& e) {
  std::vector<int> kept;
  for (size_t i = 0; i + 8 <= e.path.size(); i += 8) {
    int* l = &e.path[i];
    if (l[4]) {
      bool lit = false;
      for (int k = 0; k < 3; ++k) {
        l[5 + k] = std::max(0, l[5 + k] - kStreakFade[size_t(k)]);
        lit = lit || l[5 + k] > 0;
      }
      if (!lit && ++l[4] > 2) continue;  // one frame more for the end that trails
    }
    kept.insert(kept.end(), l, l + 8);
  }
  e.path.swap(kept);
}

// One frame of a pattern of moves (x, y over so many frames, turning to an
// angle); true at its end (a loop starts over, a hold stays).
bool sway(Enemy& e, EnemyContext& c, int pattern) {
  const size_t first = size_t(pattern_start(pattern));
  const int16_t* m = &kMoves[(first + size_t(e.sub)) * 4];
  if (e.timer2 == 0) {
    if (m[0] == HALT) return true;
    const int frames = m[3] ? m[3] : 1;
    e.timer2 = frames;
    e.vx = fx_from_int(e.flip ? m[0] : -m[0]) / frames;
    e.vy = fx_from_int(m[1]) / frames;
    int turn = wrap(m[2] - e.rotate);
    if (turn > 0x800) turn -= 0x1000;
    if (turn < -0x800) turn += 0x1000;
    e.spin = turn / frames;
    if (e.turn) {
      noise(c, e, sfx::ANIME_SWORD_B);
      streak_begin(e);
    }
  }
  e.x += e.vx;
  e.y += e.vy;
  e.rotate = wrap(e.rotate + e.spin);
  if (e.turn) streak_follow(e);
  if (--e.timer2 > 0) return false;
  ++e.sub;
  if (e.turn && !e.path.empty()) e.path[e.path.size() - 4] = 1;
  if (kMoves[(first + size_t(e.sub)) * 4] == LOOP) {
    e.sub = 0;
    return true;
  }
  return false;
}

// Her spirit: which picture (alpha: 0 none, else picture + 1), how bright
// (pal2), its rising strength (life) and pulse (crawl); fading while
// aux_x is set. True once it has faded out.
void spirit_show(Enemy& e, int which) {
  e.alpha = which + 1;
  e.pal2 = 0;
  e.life = 0;
  e.aux_x = 0;
}
void spirit_pulse(Enemy& e) {
  e.pal2 = (e.life * std::abs(isin(e.crawl))) >> 12;
  if (e.life < 128) e.life += 16;
  e.crawl = (e.crawl + 64) & 0xFFF;
}
bool spirit_fade(Enemy& e) {
  e.aux_x = 1;
  e.pal2 = std::max(0, e.pal2 - 7);
  if (e.pal2 > 0) return false;
  e.alpha = 0;
  return true;
}

// To `next`, after drifting back to her own height and facing him.
void move_to(Enemy& e, int next) {
  e.sub = 0;
  e.timer2 = 0;
  e.aux_state = next;
  go(e, MOVE);
}
bool he_is_behind(const Enemy& e, const EnemyContext& c) { return e.flip == he_is_left(e, c); }

void update(Enemy& e, EnemyContext& c) {
  if (!kMoves.loaded()) return;
  if ((e.hit_flags & 3) && e.step != HIT && !e.defeated) {
    e.turn = 0;
    go(e, HIT);
  }
  if (e.defeated && e.step < DEATH) go(e, DEATH);
  const int far = gap_x(e, c);
  switch (e.step) {
    case SETUP:
      take_look(e, c, ID, 12);
      e.half_w = e.half_h = 10;
      e.hitbox_state = 2;
      e.z = 176;
      e.rotate = 0;
      e.cycle = 512;
      e.pal2 = 0;
      for (int k = 1; k <= 3; ++k) {
        Enemy b = companion(c, e, EnemyKind::HuntingGirlBlade, "hunting_girl");
        b.params = k;
        b.half_w = b.half_h = 2;
        b.hitbox_state = 1;
        b.anchor = b.contact_damage;
        b.max_hp = b.hp = 0;
        b.frame = 0;
        emit(c, b);
      }
      e.step = READY;
      break;
    case READY:
      if (enemy_land(e, c, kFeet.data()) & 1) {
        e.flip = !he_is_left(e, c);
        e.anchor = py(e);
        move_to(e, IDLE);
      }
      break;
    case IDLE:
      if (e.step_s == 0) {
        spirit_show(e, SPIRIT_IDLE);
        e.step_s = 1;
      }
      if (e.step_s == 1) {
        spirit_pulse(e);
        if (far < 80 && std::abs(py(e) - c.player_y) < 48) e.step_s = 2;
      } else if (spirit_fade(e)) {
        move_to(e, GUARD);
      }
      break;
    case RECOVER:
      if (e.step_s == 0) {
        spirit_show(e, SPIRIT_RECOVER);
        e.timer = 48;
        e.step_s = 1;
      }
      if (e.step_s == 1) {
        sway(e, c, P_REST);
        spirit_pulse(e);
        if (--e.timer == 0) e.step_s = 2;
        if (far < 64) move_to(e, ATTACK);
      } else if (spirit_fade(e)) {
        move_to(e, GUARD);
      }
      break;
    case GUARD:
    case BACK_OFF: {
      const bool guard = e.step == GUARD;
      if (e.step_s == 0) {
        e.timer = guard ? 64 : 16;
        e.step_s = 1;
      }
      sway(e, c, guard ? P_GUARD : P_BACK);
      if (far > 80) --e.cycle;
      if (e.cycle == 0) {
        e.cycle = 512;
        move_to(e, RECOVER);
      }
      if (!guard && far > 96) move_to(e, GUARD);
      if (he_is_behind(e, c)) move_to(e, ATTACK);
      if (e.timer == 0) {
        if (far < 80) move_to(e, ATTACK);
      } else {
        --e.timer;
        if (guard && far < 56) move_to(e, BACK_OFF);
      }
      break;
    }
    case ATTACK:
      if (e.step_s == 0) {
        spirit_show(e, SPIRIT_ATTACK);
        e.step_s = 1;
      }
      if (e.step_s == 1) {
        spirit_pulse(e);
        if (sway(e, c, P_WIND)) e.step_s = 2;
      } else if (e.step_s == 2) {
        if (spirit_fade(e)) {
          e.turn = 1;  // her cuts leave streaks
          e.sub = 0;
          e.timer2 = 0;
          noise(c, e, sfx::HUNTING_GIRL_ATTACK);
          e.step_s = 3;
        }
      } else if (sway(e, c, flurry(e.delay))) {
        e.turn = 0;
        e.delay = (e.delay + 1) % 3;
        move_to(e, GUARD);
      }
      break;
    case MOVE:
      if (e.step_s == 0) {
        const int goal = c.player_bat ? c.player_y : e.anchor;
        if (py(e) == goal) e.step_s = 1;
        else e.y += fx_from_int(py(e) > goal ? -1 : 1);
      } else {
        const bool right = !he_is_left(e, c);
        if (right != e.flip) e.rotate = wrap(-e.rotate);
        e.flip = right;
        go(e, e.aux_state);
      }
      break;
    case HIT:
      if (e.step_s == 0) {
        spirit_show(e, SPIRIT_HURT + (c.rnd() & 1));
        e.vx = he_is_left(e, c) ? FX(1.5) : FX(-1.5);
        e.vy = FX(-3);
        e.turn = 0;
        noise(c, e, sfx::HUNTING_GIRL_PAIN);
        e.step_s = 1;
      }
      if (e.step_s == 1) {
        spirit_pulse(e);
        e.x += e.vx;
        e.y += e.vy;
        e.vx -= e.vx / 32;
        e.vy += FX(0.125);
        if (e.vy > FX(2)) e.step_s = 2;
      } else if (spirit_fade(e)) {
        move_to(e, RECOVER);
      }
      break;
    case DEATH:
      if (e.step_s == 0) {
        e.hitbox_state = 0;
        e.turn = 0;
        spirit_show(e, SPIRIT_HURT + (c.rnd() & 1));
        e.vx = 0;
        e.vy = FX(-3);
        noise(c, e, sfx::HUNTING_GIRL_DEATH);
        e.step_s = 1;
      }
      if (e.step_s == 1) {
        spirit_pulse(e);
        e.y += e.vy;
        e.vy += FX(0.125);
        if (e.vy > 0) e.step_s = 2;
      } else if (e.step_s == 2) {
        if (spirit_fade(e)) {
          e.flags |= eflag::DESTROY_OFF;
          e.step_s = 3;
        }
      } else {
        e.x += e.vx;
        e.y += e.vy;
        e.vy += FX(0.0625);
        if ((c.timer & 7) == 0) {
          noise(c, e, sfx::SMALL_FLAME_IGNITE);
          int x, y;
          sword_point(e, int(c.rnd() & 3), x, y);
          emit(c, make_intense_explosion(x, y, 0, e.z));
        }
      }
      break;
  }
  play(e, kFloat.data());
  streaks_fade(e);
}

// A point along her sword: it hurts, twice as much a bat or a wolf.
void update_blade(Enemy& e, EnemyContext& c) {
  const Enemy* girl = partner(c, e, EnemyKind::HuntingGirl);
  if (!girl || girl->step == DEATH) {
    e.gone = true;
    return;
  }
  e.step = 1;
  e.contact_damage = (c.player_bat || c.player_wolf) ? e.anchor * 2 : e.anchor;
  int x, y;
  sword_point(*girl, e.params, x, y);
  e.x = fx_from_int(x);
  e.y = fx_from_int(y);
}
}  // namespace hunting_girl

// ---------------------------------------------------------------------------
// The Spectral Sword (e_spectral_sword.c): a ghostly blade that, once
// Alucard comes near, calls up a ring of twelve small swords and four large
// ones around it. It drifts to a spot above him again and again, its ring
// spinning faster the more swords it has lost, then stops, spins down and
// flings the ring wide before drawing it back in. Beaten, it and what is
// left of its ring fall burning out of the room.
namespace spectral {
enum : int { SETUP, READY, CALL, HOLD, DRIFT, FLING, DEATH = 8 };
enum : int { D_START, D_PICK, D_TURN, D_GO };
enum : int { F_START, F_WIND, F_STILL, F_WAIT, F_OUT, F_IN };
enum : int { W_SETUP, W_IDLE, W_COME, W_HELD = 4, W_FALL = 16 };
constexpr int ID = 0x088, WEAPON_ID = 0x089, kRing = 48, kWide = 160;
constexpr int kWeapons = 16, kSmall = 12;

const GameTable<int8_t> kReach("dai.spectral_reach", 20);  // by picture: distance out along the blade, size

// Moves `v` toward `goal` by `step`; true once there.
bool ease(int& v, int goal, int step) {
  if (std::abs(v - goal) < step) {
    v = goal;
    return true;
  }
  v += v < goal ? step : -step;
  return false;
}
int16_t turn16(int a) { return int16_t(a); }

// Its ring: e.cycle swords left, e.turn the ring's on, e.aux_state its
// radius, e.spin its own spin, e.timer2 the spin it eases to, e.delay the
// drifts before a fling, (aux_x, aux_y) the spot it drifts to.
void place_ring(Enemy& e, EnemyContext& c) {
  if (!c.everyone) return;
  const int lost = kWeapons - e.cycle;
  e.rotate = turn16(e.rotate + e.spin + (e.spin > 0 ? lost * 2 : -lost * 2));
  for (Enemy& w : *c.everyone) {
    if (w.gone || w.kind != EnemyKind::SpectralWeapon || w.tag != e.tag) continue;
    const bool big = w.params;
    const int radius = big ? e.aux_state : e.aux_state * 2 / 3;
    const int angle = big ? e.rotate / 2 + w.sub * 0x400 : e.rotate + w.sub * 341;
    w.rotate = turn16(angle - 0x400);
    if (w.step == W_FALL) continue;
    w.aux_x = e.x + radius * icos(angle) * 16;
    w.aux_y = e.y + radius * isin(angle) * 16;
  }
}

int weapons_ready(EnemyContext& c, const Enemy& e) {
  int n = 0;
  if (c.everyone)
    for (const Enemy& w : *c.everyone)
      if (!w.gone && w.kind == EnemyKind::SpectralWeapon && w.tag == e.tag && (w.step == W_HELD || w.step == W_FALL)) ++n;
  return n;
}
void tell_weapons(EnemyContext& c, const Enemy& e, int step, int hitbox) {
  if (!c.everyone) return;
  for (Enemy& w : *c.everyone) {
    if (w.gone || w.kind != EnemyKind::SpectralWeapon || w.tag != e.tag) continue;
    if (step >= 0 && w.step != W_FALL) w.step = step;
    if (hitbox >= 0 && w.step != W_FALL) w.hitbox_state = hitbox;
    if (step == W_FALL) w.defeated = true;
  }
}

void update(Enemy& e, EnemyContext& c) {
  if (!kReach.loaded()) return;
  if (e.defeated && e.step < DEATH) go(e, DEATH);
  switch (e.step) {
    case SETUP: {
      take_look(e, c, ID, 13);
      e.frame = 1;
      e.blend = blend_mode::ADD;
      e.off_back = 0;
      e.off_y = 4;
      for (int k = 0; k < kWeapons; ++k) {
        Enemy w = companion(c, e, EnemyKind::SpectralWeapon, "spectral_sword_weapon");
        w.params = k >= kSmall;
        w.sub = w.params ? k - kSmall : k;
        w.flags = e.flags & ~(eflag::COUNTS_KILL | eflag::DROP_A | eflag::DROP_B);
        emit(c, w);
      }
      e.turn = 0;
      e.aux_state = kRing;
      e.cycle = kWeapons;
      e.step = READY;
      break;
    }
    case READY:
      if (gap_x(e, c) < 64) go(e, CALL);
      break;
    case CALL:
      if (e.step_s == 0) {
        e.timer = 128;
        e.turn = 1;
        tell_weapons(c, e, W_COME, -1);
        e.step_s = 1;
      } else if (weapons_ready(c, e) >= kWeapons) {
        tell_weapons(c, e, -1, 3);
        go(e, HOLD);
      }
      break;
    case HOLD:
      if (e.step_s == 0) {
        e.timer = 16;
        e.spin = 0;
        e.step_s = 1;
      }
      if (--e.timer == 0) go(e, DRIFT);
      break;
    case DRIFT:
      if (e.step_s == D_START) {
        e.delay = (c.rnd() & 3) + 3;
        e.turn = 1;
        e.step_s = D_PICK;
      }
      if (e.step_s == D_PICK) {
        // A spot 96 px from him, somewhere above.
        const int a = c.rnd() * 4 + 0x200;
        const int dx = (icos(a) * 96) >> 12, dy = (isin(a) * -96) >> 12;
        e.aux_x = fx_from_int(c.player_x + dx);
        e.aux_y = fx_from_int(c.player_y + dy);
        const int how = int(isqrt(int64_t(dx) * dx + int64_t(dy) * dy));
        e.timer2 = dx < 0 ? -how : how;
        e.timer = 128;
        if (e.cycle) noise(c, e, sfx::PSWORD_TWIRL);
        e.step_s = D_TURN;
      } else if (e.step_s == D_TURN) {
        if (ease(e.spin, e.timer2, 4)) e.step_s = D_GO;
      } else {
        e.x += e.vx;
        e.y += e.vy;
        if (--e.timer == 0) e.step_s = D_PICK;
        const int dx = fx_floor(e.aux_x) - px(e), dy = fx_floor(e.aux_y) - py(e);
        int pace = std::min(48, int(isqrt(int64_t(dx) * dx + int64_t(dy) * dy)) / 2);
        const int a = iatan2(dy, dx);
        e.vx = pace * icos(a);
        e.vy = pace * isin(a);
        if (pace < 6) {
          e.step_s = D_PICK;
          if (--e.delay == 0) go(e, FLING);
        }
        if (dx < 0) pace = -pace;
        ease(e.spin, pace, 4);
      }
      break;
    case FLING:
      switch (e.step_s) {
        case F_START:
          if (e.cycle) noise(c, e, sfx::PSWORD_TWIRL_ATTACK);
          e.step_s = F_WIND;
          [[fallthrough]];
        case F_WIND:
          if (ease(e.spin, 0x80, 2)) e.step_s = F_STILL;
          break;
        case F_STILL:
          if (ease(e.spin, 0, 2)) {
            e.timer = 32;
            e.step_s = F_WAIT;
          }
          break;
        case F_WAIT:
          if (--e.timer == 0) {
            if (e.cycle) noise(c, e, sfx::WEAPON_SCRAPE_ECHO);
            e.step_s = F_OUT;
          }
          break;
        case F_OUT:
          e.aux_state += 8;
          if (e.aux_state > kWide) e.step_s = F_IN;
          break;
        default:
          if (ease(e.aux_state, kRing, 1)) go(e, DRIFT);
          break;
      }
      break;
    case DEATH:
      if (e.step_s == 0) {
        e.hitbox_state = 0;
        tell_weapons(c, e, W_FALL, -1);
        e.rotate = 0;
        e.flags &= ~eflag::DESTROY_OFF;
        e.step_s = 1;
      } else if (e.step_s == 1) {
        e.x += e.vx;
        e.y += e.vy;
        e.vy += FX(0.09375);
        e.rotate = turn16(e.rotate - 4);
        if ((c.timer & 7) == 0) {
          noise(c, e, sfx::EXPLODE_B);
          emit(c, make_explosion(px(e), py(e), 3, e.z));
        }
        if (py(e) - c.cam_y > 352) e.step_s = 2;
      } else {
        bool any = false;
        if (c.everyone)
          for (const Enemy& w : *c.everyone)
            if (!w.gone && w.kind == EnemyKind::SpectralWeapon && w.tag == e.tag && w.frame) any = true;
        if (!any) {
          if (c.everyone)
            for (Enemy& w : *c.everyone)
              if (w.kind == EnemyKind::SpectralWeapon && w.tag == e.tag) w.gone = true;
          e.gone = true;
        }
        e.frame = 0;
      }
      return;
  }
  if (e.cycle == 0) e.turn = 0;
  if (e.turn) place_ring(e, c);
  // It flickers between two colourings, a green edge every other frame.
  if (!e.flash) {
    const auto* own = c.init_for(WEAPON_ID);
    const int edge = own ? own->at(3) : e.palette;
    e.palette = (c.timer & 1) ? edge : edge + 1;
  }
  if ((c.timer & 0xF) == 0) {
    Enemy glow;
    glow.kind = EnemyKind::SpectralAura;
    glow.anim_set = e.anim_set;
    const auto* in = c.init_for(ID);
    glow.palette = (in ? in->at(3) : e.palette) + 13;
    glow.frame = 1;
    glow.x = e.x;
    glow.y = e.y;
    glow.z = e.z;
    glow.tag = e.tag;
    glow.blend = blend_mode::ADD;
    glow.opacity = 128;
    glow.step = 1;
    glow.hitbox_state = 0;
    glow.half_w = glow.half_h = 0;
    emit(c, glow);
  }
}

void update_aura(Enemy& e, EnemyContext& c) {
  if (const Enemy* sword = partner(c, e, EnemyKind::SpectralSword)) {
    e.x = sword->x;
    e.y = sword->y;
  }
  e.scale_x += 6;
  e.scale_y += 6;
  e.opacity -= 4;
  if (e.opacity < 32) e.gone = true;
}

void update_weapon(Enemy& e, EnemyContext& c) {
  if (!kReach.loaded()) return;
  Enemy* sword = partner(c, e, EnemyKind::SpectralSword);
  const auto* own = c.init_for(WEAPON_ID);
  if (own) e.palette = own->at(3);
  if (e.defeated && e.step < W_FALL) go(e, W_FALL);
  switch (e.step) {
    case W_SETUP:
      take_look(e, c, WEAPON_ID, 13);
      e.hitbox_state = 0;
      e.frame = e.params ? 2 : 3;
      e.z += e.params ? 1 : -1;
      e.step = W_IDLE;
      break;
    case W_IDLE:
      break;
    case W_COME: {
      e.x += e.vx;
      e.y += e.vy;
      const int dx = fx_floor(e.aux_x) - px(e), dy = fx_floor(e.aux_y) - py(e);
      const int far = std::min(56, int(isqrt(int64_t(dx) * dx + int64_t(dy) * dy)));
      if (far < 4) e.step = W_HELD;
      const int a = iatan2(dy, dx);
      e.vx = far * icos(a);
      e.vy = far * isin(a);
      break;
    }
    case W_HELD:
      e.x = fx_from_int(fx_floor(e.aux_x));
      e.y = fx_from_int(fx_floor(e.aux_y));
      break;
    case W_FALL:
      if (e.step_s == 0) {
        e.hitbox_state = 0;
        e.flags &= ~eflag::DESTROY_OFF;
        if (sword && sword->cycle > 0) --sword->cycle;
        e.step_s = 1;
      }
      if (e.step_s == 1) {
        e.x += e.vx;
        e.y += e.vy;
        e.vy += FX(0.125);
        if ((c.timer & 7) == 0) {
          noise(c, e, sfx::EXPLODE_FAST_A);
          emit(c, make_explosion(px(e), py(e), 1, e.z));
        }
        if (py(e) - c.cam_y > 320) e.step_s = 2;
      }
      if (e.step_s == 2) e.frame = 0;
      break;
  }
  // Its reach lies out along the blade, by its picture.
  const size_t at = size_t(std::clamp(e.frame, 0, 9)) * 2;
  const int out = kReach[at];
  const int a = e.rotate + 0x400;
  e.half_w = e.half_h = kReach[at + 1];
  e.off_back = e.flip ? -((out * icos(a)) >> 12) : (out * icos(a)) >> 12;
  e.off_y = (out * isin(a)) >> 12;
}
}  // namespace spectral

// ---------------------------------------------------------------------------
// The confessional (e_confessional.c, e_chair.c). Each of its two chairs has
// a ghost on the far side of the screen: sitting in one brings that ghost in,
// fading up as it walks to its seat. A kind one prays a while and leaves (the
// priest now and then leaving Grape Juice behind); a wicked one (half of them)
// draws the curtain and thrusts blades through the screen at him. Standing up
// sends it away.
namespace confessional {
enum : int { SETUP, READY, SEATED, COME, KIND, KIND_GO, WICKED, CURTAIN, SHAKE, PRIEST_CUTS, PENITENT_CUT,
             WICKED_GO, BREAK = 13, DONE };
enum : int { BLADE_SETUP, PRIEST_OUT, PRIEST_BACK, PENITENT_OUT, PENITENT_BACK };
constexpr int PENITENT = 1, WICKED_ONE = 0x100;
constexpr int GRAPE_JUICE = 0x80 + 0x38;  // the priest's gift (an equipment-table item)
constexpr int BLADES_ID = 0x065;

const GameTable<uint8_t> kAnims("dai.confess_anims", 148);    // both ghosts' walks, sittings and leavings
const GameTable<uint32_t> kAnimsOf("dai.confess_anim_of", 8);  // where each starts: priest's four, penitent's four
const GameTable<int16_t> kFeet("dai.confess_feet", 4);
const GameTable<int16_t> kSeat("dai.confess_seat", 8);
const GameTable<int16_t> kBladeAt("dai.confess_blade_at", 15);  // by blade: start x, y, thrust x
const GameTable<int16_t> kGhosts("dai.confess_ghosts", 16);     // by ghost: curtain x0, x1, x2, pace, seat x, curtain pace

const uint8_t* anim(int ghost, int which) {
  return &kAnims[kAnimsOf[size_t(ghost * 4 + which)] - kAnimsOf[0]];
}
int ghost_row(const Enemy& e, int k) { return kGhosts[size_t((e.params & PENITENT) * 8 + k)]; }

// Its screen's offset: the original works in screen px, from where the
// camera stood as it came (path[0], path[1]).
int ox(const Enemy& e) { return e.path.size() > 1 ? e.path[0] : 0; }
int oy(const Enemy& e) { return e.path.size() > 1 ? e.path[1] : 0; }

// e.turn: its chair's x; aux_y/aux_state: the curtain's left and right
// (room px), spin its top, delay the shake of its foot.
void update(Enemy& e, EnemyContext& c) {
  if (!kGhosts.loaded()) return;
  const int who = e.params & PENITENT;
  switch (e.step) {
    case SETUP: {
      // It shares its blades' set and colours; a wicked one's are five on.
      const auto* in = c.init_for(BLADES_ID);
      e.anim_set = in ? in->at(0) : OVL | 2;
      e.palette = (in ? in->at(3) : 0) + (e.params & WICKED_ONE ? 5 : 0);
      e.frame = 0;
      e.opacity = 0;
      e.blend = blend_mode::ADD;
      e.aux_y = ox(e) + ghost_row(e, 0);
      e.aux_state = ox(e) + ghost_row(e, 1);
      e.spin = oy(e) + 122;
      e.step = READY;
      break;
    }
    case READY:
      if (c.player_seat == e.turn) e.step = SEATED;
      break;
    case SEATED:
      if (enemy_land(e, c, &kSeat[0]) & 1) e.step = COME;
      break;
    case COME:
      e.opacity = std::min(e.opacity + 4, 192);
      play(e, anim(who, 0));
      enemy_walk(e, c, &kFeet[0]);
      e.x += ghost_row(e, 3);  // a 16-bit pace: below 0 to the left
      if (px(e) == ox(e) + ghost_row(e, 4)) go(e, e.params & WICKED_ONE ? WICKED : KIND);
      if (!c.player_sitting) go(e, BREAK);
      break;
    case KIND:
      play(e, anim(who, 1));
      if (!who) {
        if (e.step_s == 0) {
          e.timer = 256;
          e.step_s = 1;
        } else if (--e.timer == 0) {
          go(e, KIND_GO);
          break;
        }
        if (!c.player_sitting) {
          e.timer = 1;
          go(e, KIND_GO);
        }
      } else if (!c.player_sitting) {
        go(e, KIND_GO);
      }
      break;
    case KIND_GO:
      play(e, anim(who, 2));
      if (--e.opacity == 0) {
        if (!who && e.timer == 0 && (c.rnd() & 3) == 0) emit(c, make_drop(GRAPE_JUICE, px(e), py(e)));
        e.step = 128;  // nothing more
      }
      break;
    case WICKED:
      if (!play(e, anim(who, 3))) {
        c.sfx(sfx::CONFESS_GHOST_CURTAIN_PULL);
        e.step = CURTAIN;
      }
      break;
    case CURTAIN:
      e.aux_state += ghost_row(e, 5);
      if (e.aux_state == ox(e) + ghost_row(e, 2)) {
        e.timer = 16;
        e.step = SHAKE;
      }
      break;
    case SHAKE:
      if (--e.timer == 0) go(e, who ? PENITENT_CUT : PRIEST_CUTS);
      e.delay = (e.timer & 2) ? -1 : 1;
      return;
    case PRIEST_CUTS:
    case PENITENT_CUT:
      e.delay = 0;
      if (e.step_s == 0) {
        e.timer = 32;
        e.cycle = 0;
        e.step_s = 1;
      } else if (e.step_s == 1 && --e.timer == 0) {
        Enemy b = companion(c, e, EnemyKind::ConfessionalBlade, "confessional_blade");
        b.params = e.step == PENITENT_CUT ? 4 : e.cycle;
        b.path = e.path;
        emit(c, b);
        e.timer = 16;
        if (e.step == PENITENT_CUT || ++e.cycle > 3) {
          e.timer = 128;
          e.step_s = 2;
        }
      } else if (e.step_s == 2 && --e.timer == 0) {
        go(e, WICKED_GO);
      }
      break;
    case WICKED_GO:
      e.opacity -= 32;
      if (e.opacity > 192) e.frame = 0;
      e.aux_state -= ghost_row(e, 5);
      if (e.aux_state == ox(e) + ghost_row(e, 1)) go(e, DONE);
      break;
    case BREAK:
      e.opacity -= 4;
      if (e.opacity > 192) {
        e.frame = 0;
        go(e, DONE);
      }
      break;
    default:
      e.frame = 0;
      break;
  }
}

void update_blade(Enemy& e, EnemyContext& c) {
  if (!kBladeAt.loaded()) return;
  if (e.defeated) {
    emit(c, make_explosion(px(e), py(e), 1, e.z));
    e.gone = true;
    return;
  }
  const size_t row = size_t(std::clamp(e.params, 0, 4)) * 3;
  const int home = ox(e) + kBladeAt[row], reach = ox(e) + kBladeAt[row + 2];
  const bool penitent = e.params == 4;
  const fx pace = penitent ? FX(3.5) : FX(2.5);
  switch (e.step) {
    case BLADE_SETUP: {
      const auto* in = c.init_for(BLADES_ID);
      e.anim_set = in ? in->at(0) : OVL | 2;
      e.palette = in ? in->at(3) : e.palette;
      e.frame = (in ? in->at(1) : 0x25) + e.params;
      e.z = 158;
      e.x = fx_from_int(home);
      e.y = fx_from_int(oy(e) + kBladeAt[row + 1]);
      e.step = penitent ? PENITENT_OUT : PRIEST_OUT;
      for (int k = 0; k < 4; ++k) {
        Enemy chip;
        chip.kind = EnemyKind::ConfessionalChip;
        chip.anim_set = e.anim_set;
        chip.palette = e.palette;
        chip.x = e.x;
        chip.y = e.y;
        chip.params = penitent;
        chip.tag = e.tag;
        chip.hitbox_state = 0;
        chip.half_w = chip.half_h = 0;
        emit(c, chip);
      }
      c.sfx(sfx::EXPLODE_B);
      break;
    }
    case PRIEST_OUT:
    case PENITENT_OUT: {
      e.x += penitent ? pace : -pace;
      const bool there = penitent ? px(e) > reach : px(e) < reach;
      if (there) {
        e.x = fx_from_int(reach);
        e.timer = 96;
        go(e, e.step + 1);
      }
      break;
    }
    default: {
      if (e.timer) {
        --e.timer;
        break;
      }
      e.x += penitent ? -pace : pace;
      if (penitent ? px(e) < home : px(e) > home) e.gone = true;
      break;
    }
  }
}

void update_chip(Enemy& e, EnemyContext& c) {
  if (e.step == 0) {
    e.frame = 42;
    e.z = 158;
    const fx out = fx(c.rnd() << 8) + FX(0.25);
    e.vx = e.params ? out : -out;
    e.vy = -fx(c.rnd() * 256) - FX(1);
    e.timer = (c.rnd() & 0x3F) + 16;
    e.step = 1;
  }
  e.x += e.vx;
  e.y += e.vy;
  e.vy += FX(0.125);
  e.rotate = (e.rotate + (e.params ? 32 : -32)) & 0xFFF;
  if (--e.timer == 0) e.gone = true;
}
}  // namespace confessional
}  // namespace

bool is_chapel_enemy(EnemyKind k) {
  return k == EnemyKind::BoneHalberd || k == EnemyKind::CornerGuard || k == EnemyKind::BonePillar ||
         k == EnemyKind::BlackCrow || k == EnemyKind::BlueRaven || k == EnemyKind::HuntingGirl ||
         k == EnemyKind::SpectralSword;
}

void update_chapel_entity(Enemy& e, EnemyContext& c) {
  switch (e.kind) {
    case EnemyKind::BoneHalberd: return halberd::update(e, c);
    case EnemyKind::BoneHalberdAttack: return halberd::update_reach(e, c);
    case EnemyKind::ChapelPiece: return update_piece(e, c);
    case EnemyKind::ChapelPart: return update_part(e, c);
    case EnemyKind::CornerGuard: return corner_guard::update(e, c);
    case EnemyKind::CornerGuardAttack: return corner_guard::update_blade(e, c);
    case EnemyKind::BonePillar:
      if (!bone_pillar::tumbling_end(e, c)) bone_pillar::update(e, c);
      return;
    case EnemyKind::BonePillarBall: return bone_pillar::update_ball(e, c);
    case EnemyKind::BonePillarFire: return bone_pillar::update_fire(e, c);
    case EnemyKind::BonePillarPart: return bone_pillar::update_part(e, c);
    case EnemyKind::WingedGuard: return winged_guard::update(e, c);
    case EnemyKind::WingedGuardPart: return winged_guard::update_part(e, c);
    case EnemyKind::BlackCrow: return crows::update_crow(e, c);
    case EnemyKind::BlueRaven: return crows::update_raven(e, c);
    case EnemyKind::HuntingGirl: return hunting_girl::update(e, c);
    case EnemyKind::HuntingGirlBlade: return hunting_girl::update_blade(e, c);
    case EnemyKind::SpectralSword: return spectral::update(e, c);
    case EnemyKind::SpectralWeapon: return spectral::update_weapon(e, c);
    case EnemyKind::SpectralAura: return spectral::update_aura(e, c);
    case EnemyKind::ConfessionalGhost: return confessional::update(e, c);
    case EnemyKind::ConfessionalBlade: return confessional::update_blade(e, c);
    case EnemyKind::ConfessionalChip: return confessional::update_chip(e, c);
    default: return;
  }
}

}  // namespace rq
