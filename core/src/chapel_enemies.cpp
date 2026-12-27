// The Royal Chapel's own creatures (decomp: src/st/dai): the Bone Halberd
// and its halberd's reach, and the pieces beaten ones fall apart into.
// Behaviour as the original's; every number it reads from the disc is a
// dai.* game table.
#include <algorithm>
#include <cstdlib>
#include <utility>

#include "requiem/anim_pairs.h"
#include "requiem/collision.h"
#include "requiem/enemy.h"
#include "requiem/game_tables.h"
#include "requiem/room.h"
#include "requiem/sfx_ids.h"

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

}  // namespace

bool is_chapel_enemy(EnemyKind k) { return k == EnemyKind::BoneHalberd; }

void update_chapel_entity(Enemy& e, EnemyContext& c) {
  switch (e.kind) {
    case EnemyKind::BoneHalberd: return halberd::update(e, c);
    case EnemyKind::BoneHalberdAttack: return halberd::update_reach(e, c);
    case EnemyKind::ChapelPiece: return update_piece(e, c);
    default: return;
  }
}

}  // namespace rq
