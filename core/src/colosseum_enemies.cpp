// The creatures of the Colosseum and of Olrox's Quarters that are theirs
// alone (decomp: src/st/are, src/st/no2 and the headers they share). Our own
// implementation of the original's rules; every number it stores as data is
// a game table read from the disc.
#include <algorithm>
#include <cstdlib>

#include "requiem/anim_pairs.h"
#include "requiem/collision.h"
#include "requiem/enemy.h"
#include "requiem/game_tables.h"
#include "requiem/room.h"
#include "requiem/sfx_ids.h"
#include "requiem/sprites.h"
#include "enemy_tools.h"

namespace rq {
namespace {

using namespace tools;

bool toward_him(const Enemy& e, const EnemyContext& c) { return !he_is_left(e, c); }
fx ahead(const Enemy& e, fx v) { return e.flip ? v : -v; }

// A row of (offset back, offset down, half width, half height).
template <class T>
void wear(Enemy& e, const GameTable<T>& boxes, size_t row) {
  if (!boxes.loaded() || (row + 1) * 4 > boxes.size()) return;
  e.off_back = boxes[row * 4];
  e.off_y = boxes[row * 4 + 1];
  e.half_w = boxes[row * 4 + 2];
  e.half_h = boxes[row * 4 + 3];
}

// Keeps a second box on its owner; false once the owner is gone.
bool ride(Enemy& e, const Enemy* owner) {
  if (!owner || owner->defeated) {
    e.gone = true;
    return false;
  }
  e.x = owner->x;
  e.y = owner->y;
  e.flip = owner->flip;
  return true;
}

// ---------------------------------------------------------------------------
// The Valhalla Knight (e_valhalla_knight.h): a rider who charges up and down
// a stretch of floor. He gallops past his post, wheels round and comes back;
// when Alucard is off the ground near by, or a gap opens before the horse, he
// spurs it into a leap. The horse and the lance are boxes of their own.
namespace valhalla {
constexpr int ID = 0x85;
const GameTable<int16_t> kGround("valhalla.ground", 8), kAhead("valhalla.ahead", 4), kBlasts("valhalla.blasts", 6);
const GameTable<uint8_t> kRun("valhalla.run", 12), kGallop("valhalla.gallop", 12), kTurn("valhalla.turn", 10);
const GameTable<uint8_t> kSettle("valhalla.settle", 16);
const GameTable<int8_t> kBoxes("valhalla.boxes", 12), kPartBoxes("valhalla.part_boxes", 36), kLanceBoxes("valhalla.lance_boxes", 20);
const GameTable<uint8_t> kPartBoxOf("valhalla.part_box_of", 20), kLanceBoxOf("valhalla.lance_box_of", 20);
const GameTable<int32_t> kPieces("valhalla.pieces", 39);
constexpr int kPieceCount = 13, kFirstPiece = 18;
enum : int { SETUP, DROP, CHARGE, WHEEL, SPUR, DYING };
enum Spur : int { START, RACE, JUMP, RISING, FALLING, SETTLE };

// The horse's pictures look the other way: flipped, it runs left.
fx onward(const Enemy& e, fx v) { return e.flip ? -v : v; }
int strayed(const Enemy& e) { return e.flip ? e.anchor - px(e) : px(e) - e.anchor; }

void dust(Enemy& e, EnemyContext& c) {
  const int way = e.flip ? -4 : 4;
  for (int k = 0; k < 5; ++k) {
    Enemy p = shade(e, EnemyKind::GreyPuff, k);
    p.flip = false;
    p.x += fx_from_int(way - k * way);
    p.y += fx_from_int(40);
    ++p.z;
    emit(c, p);
  }
}

void fall_apart(Enemy& e, EnemyContext& c) {
  for (size_t k = 0; k < 3 && kBlasts.loaded(); ++k)
    emit(c, make_explosion(px(e) + (e.flip ? -kBlasts[k * 2] : kBlasts[k * 2]), py(e) + kBlasts[k * 2 + 1], 3, e.z));
  for (int k = 0; k < kPieceCount; ++k) {
    const size_t at = size_t(k) * 3;
    Enemy p = shade(e, EnemyKind::ValhallaPiece, k);
    p.frame = kFirstPiece + k;
    p.z += k;
    p.flags = eflag::DESTROY_OFF | eflag::DESTROY_BARELY_OFF;
    p.vx = e.vx + (e.flip ? -kPieces[at] : kPieces[at]);
    p.vy = e.vy + kPieces[at + 1];
    p.spin = int16_t(kPieces[at + 2]);
    emit(c, p);
  }
  c.sfx(sfx::EXPLODE_A);
  e.gone = true;
}

void spur(Enemy& e, EnemyContext& c) {
  switch (e.step_s) {
    case START:
      e.vx = onward(e, FX(2.5));
      e.timer = 0x10;
      e.step_s = RACE;
      [[fallthrough]];
    case RACE:
      if (!play(e, kRun.data())) noise(c, e, sfx::VALHALLA_KNIGHT_GALLOP);
      enemy_walk(e, c, kAhead.data());
      if (e.timer) --e.timer;
      else if (gap_x(e, c) < 0x50) e.step_s = JUMP;
      if (strayed(e) > e.life) go(e, WHEEL);
      break;
    case JUMP:
      e.vy = -FX(3);
      e.vx = onward(e, FX(3.5));
      e.frame = 15;
      e.step_s = RISING;
      [[fallthrough]];
    case RISING:
      enemy_land(e, c, kGround.data());
      e.vy -= FX(0.15625);  // it hangs in the air
      if (e.vy > -FX(0.75)) e.frame = 16;
      if (e.vy > FX(0.75)) {
        e.frame = 17;
        e.step_s = FALLING;
      }
      break;
    case FALLING:
      if (!(enemy_land(e, c, kGround.data()) & 1)) break;
      c.sfx(sfx::STOMP_HARD_B);
      dust(e, c);
      e.vx = onward(e, FX(2.5));
      sub(e, SETTLE);
      break;
    case SETTLE:
      enemy_walk(e, c, kAhead.data());
      if (!play(e, kSettle.data())) go(e, CHARGE);
      break;
  }
}

void update(Enemy& e, EnemyContext& c) {
  if (!kPieces.loaded() || !kSettle.loaded()) return;
  if (e.defeated) go(e, DYING);
  switch (e.step) {
    case SETUP: {
      dress(e, c, ID, 5);
      e.frame = 1;
      e.anchor = px(e);
      const bool arena = c.room && c.room->stage == "are";
      e.life = arena ? 0x70 : 0x60;  // how far past his post he goes
      e.sub = arena;
      emit(c, child_of(c, e, EnemyKind::ValhallaPart, "valhalla_knight_horse", 0));
      emit(c, child_of(c, e, EnemyKind::ValhallaPart, "valhalla_knight_lance", 1));
      e.step = DROP;
      [[fallthrough]];
    }
    case DROP:
      if (!(enemy_land(e, c, kGround.data()) & 1)) break;
      e.flip = e.sub ? e.params & 1 : he_is_left(e, c);
      go(e, CHARGE);
      break;
    case CHARGE: {
      if (!play(e, kGallop.data())) noise(c, e, sfx::VALHALLA_KNIGHT_GALLOP);
      const int floor = enemy_walk(e, c, kAhead.data());
      e.vx = onward(e, FX(2.5));
      if (floor == 0x80) {
        go(e, SPUR);
        e.step_s = JUMP;
      }
      if (strayed(e) > e.life) go(e, WHEEL);
      break;
    }
    case WHEEL:
      if (!e.step_s) {
        noise(c, e, sfx::VALHALLA_KNIGHT_NEIGH);
        e.step_s = 1;
      }
      enemy_walk(e, c, kAhead.data());
      ease(e.vx, 0x20);
      if (!e.pose_timer) dust(e, c);
      if (play(e, kTurn.data())) break;
      e.flip = !e.flip;
      if (!c.player_grounded && gap_x(e, c) < 0x80) {
        go(e, SPUR);
        e.frame = 1;
      } else {
        go(e, CHARGE);
        e.frame = 6;
      }
      break;
    case SPUR:
      spur(e, c);
      break;
    case DYING:
      return fall_apart(e, c);
  }
  wear(e, kBoxes, e.frame == 11 || e.frame == 12 ? 1 : e.frame == 13 || e.frame == 14 ? 2 : 0);
}

void part(Enemy& e, EnemyContext& c) {
  const Enemy* owner = kin(c, e, EnemyKind::ValhallaKnight);
  if (!ride(e, owner) || owner->frame < 0 || owner->frame >= 20 || !kPartBoxOf.loaded() || !kLanceBoxOf.loaded()) return;
  if (e.params) wear(e, kLanceBoxes, kLanceBoxOf[size_t(owner->frame)]);
  else wear(e, kPartBoxes, kPartBoxOf[size_t(owner->frame)]);
}

void piece(Enemy& e, EnemyContext& c) {
  e.step = 1;  // begun: from now on it is removed once off the screen
  drift(e);
  e.vy += FX(0.0625);
  e.rotate = (e.rotate + e.spin) & 0xFFF;
  if (e.params & 3) return;
  if (((c.timer - uint32_t(e.params >> 2)) & 7) == 0) emit(c, make_explosion(px(e), py(e), c.rnd() & 1, e.z + 1));
  if (!e.params && !(c.timer & 7)) c.sfx(sfx::EXPLODE_FAST_B);
}
}  // namespace valhalla

// ---------------------------------------------------------------------------
// The Blade Soldier (e_blade_soldier.c): a skeleton that waits, crouching,
// paces to and fro before Alucard once he is near, and every so often winds
// itself up and shoots forward behind its blade. It hops out of a corner.
namespace soldier {
constexpr int ID = 0x7C;
const GameTable<int16_t> kGround("blade_soldier.ground", 8), kAhead("blade_soldier.ahead", 4), kSides("blade_soldier.sides", 6);
const GameTable<uint8_t> kWalk("blade_soldier.walk", 14), kBack("blade_soldier.back", 14), kCrouch("blade_soldier.crouch", 10);
const GameTable<uint8_t> kLand("blade_soldier.land", 12), kIdle("blade_soldier.idle", 12), kStab("blade_soldier.stab", 42);
const GameTable<uint8_t> kTwirl("blade_soldier.twirl", 30), kFinish("blade_soldier.finish", 14), kWaits("blade_soldier.waits", 8);
const GameTable<int16_t> kPieceSpin("blade_soldier.piece_spin", 8), kPieceX("blade_soldier.piece_x", 8), kPieceY("blade_soldier.piece_y", 8);
const GameTable<uint8_t> kPieceLife("blade_soldier.piece_life", 8);
const GameTable<int32_t> kPieceVx("blade_soldier.piece_vx", 8), kPieceVy("blade_soldier.piece_vy", 8);
const GameTable<int8_t> kBoxOf("blade_soldier.box_of", 8), kBoxes("blade_soldier.boxes", 20);
constexpr int kFirstPiece = 0x23, kThrust = 0xF, kBladeOut = 0xF;
enum : int { SETUP, DROP, WAIT, CLOSE_IN, PACE, STAB, HOP, DYING };

// `timer`: until the next stab; `cycle`: how many there have been;
// `backward`: the way it is walking (right).
void look_about(Enemy& e, EnemyContext& c) {
  if (enemy_walk(e, c, kAhead.data()) == 0x80) {
    if (wall_ahead(e, c, kSides.data(), 3)) go(e, HOP);
  } else if (e.timer) {
    --e.timer;
  } else if (gap_x(e, c) < 0x40 && e.flip == toward_him(e, c)) {
    go(e, STAB);
  }
}

void stab(Enemy& e, EnemyContext& c) {
  constexpr int kWinding = 0x20;
  switch (e.step_s) {
    case 0:
      e.flip = toward_him(e, c);
      e.delay = kWinding;
      e.vx = e.vy = 0;
      e.step_s = 1;
      [[fallthrough]];
    case 1:
      // The last picture is held for a while before the blade comes back.
      if (!play(e, kStab.data()) && --e.delay == 0) e.step_s = 2;
      if (e.frame == kThrust) e.vx = ahead(e, FX(2));
      if (ends_pair(e, 15)) noise(c, e, sfx::BLADE_SOLDIER_CHARGE_STAB);
      enemy_walk(e, c, kAhead.data());
      break;
    case 2:
      e.held = c.rnd() & 1;  // now and then a flourish
      sub(e, 3);
      break;
    case 3: {
      const bool playing = play(e, e.held ? kTwirl.data() : kFinish.data());
      enemy_walk(e, c, kAhead.data());
      if (std::abs(e.vx) > FX(1)) {
        Enemy d = make_intense_explosion(px(e) + (e.flip ? -4 : 4), py(e) + 0x14, 0x10, e.z + 2);
        d.scale_x = d.scale_y = 0x80;
        emit(c, d);
      }
      ease(e.vx, 16);
      // Going left, it doesn't wait to have slowed (as in the original).
      if (!playing && e.vx < FX(0.25)) e.step_s = 4;
      break;
    }
    case 4:
      e.cycle = (e.cycle + 1) & 7;
      e.timer = kWaits[size_t(e.cycle)];
      go(e, PACE);
      break;
  }
}

void update(Enemy& e, EnemyContext& c) {
  if (!kBoxes.loaded() || !kPieceVy.loaded()) return;
  if (e.defeated) go(e, DYING);
  switch (e.step) {
    case SETUP:
      dress(e, c, ID, 4);
      emit(c, child_of(c, e, EnemyKind::BladeSoldierBlade, "blade_soldier_blade"));
      e.step = DROP;
      break;
    case DROP:
      if (enemy_land(e, c, kGround.data())) go(e, WAIT);
      break;
    case WAIT:
      e.flip = toward_him(e, c);
      play(e, kIdle.data());
      if (gap_x(e, c) < 0x60) go(e, PACE);
      break;
    case CLOSE_IN:
      if (!play(e, kWalk.data())) e.flip = toward_him(e, c);
      e.backward = e.flip;
      e.vx = ahead(e, FX(0.5));
      if (gap_x(e, c) < 0x4C) e.step = PACE;
      look_about(e, c);
      break;
    case PACE:
      if (!play(e, kBack.data())) e.flip = toward_him(e, c);
      e.backward = !e.flip;
      e.vx = -ahead(e, FX(0.5));
      if (gap_x(e, c) > 0x5C) e.step = CLOSE_IN;
      look_about(e, c);
      break;
    case STAB:
      stab(e, c);
      break;
    case HOP:
      if (e.step_s == 0) {
        if (play(e, kCrouch.data())) break;
        const bool right = (c.rnd() & 3) ? e.backward : !e.backward;
        e.vx = right ? FX(2) : -FX(2);
        e.vy = -FX(3);
        sub(e, 1);
      } else if (e.step_s == 1) {
        if (enemy_land(e, c, kGround.data())) {
          noise(c, e, sfx::STOMP_HARD_C);
          e.step_s = 2;
        }
        out_of_wall(e, c, kSides.data(), 2);
      } else if (!play(e, kLand.data())) {
        go(e, PACE);
      }
      break;
    case DYING:
      for (size_t k = 0; k < 8; ++k) {
        Enemy p = shade(e, EnemyKind::ChapelPiece, int(k));
        p.frame = kFirstPiece + int(k);
        p.flags = eflag::DESTROY_OFF | eflag::DESTROY_BARELY_OFF;
        p.x += fx_from_int(e.flip ? -kPieceX[k] : kPieceX[k]);
        p.y += fx_from_int(kPieceY[k]);
        p.vx = e.flip ? -kPieceVx[k] : kPieceVx[k];
        p.vy = kPieceVy[k];
        p.spin = kPieceSpin[k];
        p.timer = kPieceLife[k];
        emit(c, p);
      }
      noise(c, e, sfx::SKELETON_DEATH_B);
      e.gone = true;
      break;
  }
}

void blade(Enemy& e, EnemyContext& c) {
  const Enemy* owner = kin(c, e, EnemyKind::BladeSoldier);
  if (!ride(e, owner) || !kBoxOf.loaded()) return;
  e.hitbox_state = 1;
  const int at = owner->frame - kBladeOut;
  wear(e, kBoxes, size_t(kBoxOf[at >= 0 && at <= 5 ? size_t(at) : 0]));
}
}  // namespace soldier

// ---------------------------------------------------------------------------
// The Blade Master (e_blade_master.c): a swordsman who watches what Alucard
// does. He steps to and fro; coming close earns a great slash. If Alucard
// walks at him he goes on guard: he slides under a standing blow, hops over a
// crouching one, dashes in when Alucard turns away, and somersaults over his
// head when he keeps on coming.
namespace master {
constexpr int ID = 0x7A;
const GameTable<int16_t> kGround("blade_master.ground", 8), kAhead("blade_master.ahead", 4);
const GameTable<uint8_t> kWalk("blade_master.walk", 14), kBack("blade_master.back", 14), kSlash("blade_master.slash", 36);
const GameTable<uint8_t> kCharge("blade_master.charge", 50), kSlide("blade_master.slide", 40), kFlip("blade_master.flip", 14);
const GameTable<uint8_t> kLand("blade_master.land", 14), kHop("blade_master.hop", 16), kDash("blade_master.dash", 8);
const GameTable<uint8_t> kSkid("blade_master.skid", 18), kIdle("blade_master.idle", 6), kBoxOf("blade_master.box_of", 58);
const GameTable<int8_t> kBoxes("blade_master.boxes", 64);
const GameTable<int16_t> kChargeBoxes("blade_master.charge_boxes", 16), kSlashBoxes("blade_master.slash_boxes", 16);
const GameTable<int32_t> kPieces("blade_master.pieces", 4);
constexpr int GUARDING = 0xA, TUCKED = 0x2D, HEAD = 0x34, BODY = 0x2C;
constexpr int kSlashFrom = 0x10, kChargeFrom = 0x1D;  // the pictures before the ones the blade cuts in
enum : int { SETUP, DROP, WAIT, STEP_IN, STEP_BACK, SOMERSAULT, HOP, SLIDE, DASH, CHARGE, SLASH, LANDED, SKID, GUARD, DYING };

// Is Alucard coming (or hidden from view) behind his own back? Both face the
// same way on screen only when he looks at the master.
bool faces_me(const Enemy& e, const EnemyContext& c) { return c.player_facing_left == e.flip; }

// `sub`: frames Alucard has been walking at him.
void size_up(Enemy& e, EnemyContext& c) {
  e.flip = toward_him(e, c);
  const int gap = gap_x(e, c);
  if (gap >= 0x71) return;
  e.sub = faces_me(e, c) && c.player_walking ? e.sub + 1 : 0;
  if (e.sub > 2) {
    e.sub = 0;
    go(e, GUARD);
  } else if (gap < 0x2C) {
    go(e, CHARGE);
  }
}

void stride(Enemy& e, EnemyContext& c, bool in) {
  if (!e.step_s) {
    e.flip = toward_him(e, c);
    e.cycle = in ? 2 : 1;
    e.vx = ahead(e, in ? FX(1.5) : -FX(1.5));
    e.step_s = 1;
  }
  const bool playing = play(e, in ? kWalk.data() : kBack.data());
  if (e.pose < 4) enemy_walk(e, c, kAhead.data());
  if (!playing) --e.cycle;
  if (!e.cycle) go(e, in ? STEP_BACK : STEP_IN);
  size_up(e, c);
}

void on_guard(Enemy& e, EnemyContext& c) {
  e.frame = GUARDING;
  if (!faces_me(e, c)) {
    e.sub = 0;
    return go(e, DASH);
  }
  if (c.player_walking) ++e.sub;
  if (e.sub > 0x18) {
    e.sub = 0;
    go(e, SOMERSAULT);
  }
  if (c.player_attacking) go(e, c.player_crouching ? HOP : SLIDE);
}

void dash(Enemy& e, EnemyContext& c) {
  if (!e.step_s) {
    e.vx = ahead(e, FX(2.5));
    e.vy = 0;
    noise(c, e, sfx::QUIET_STEPS);
    e.step_s = 1;
  }
  enemy_walk(e, c, kAhead.data());
  play(e, kDash.data());
  const int gap = e.flip ? c.player_x - px(e) : px(e) - c.player_x;
  if (faces_me(e, c)) go(e, SOMERSAULT);
  else if (gap < 0) go(e, SKID);
  else if (gap < 0x30) go(e, SLASH);
}

void update(Enemy& e, EnemyContext& c) {
  if (!kBoxes.loaded() || !kBoxOf.loaded() || !kPieces.loaded()) return;
  if (e.defeated) go(e, DYING);
  switch (e.step) {
    case SETUP:
      dress(e, c, ID, 3);
      emit(c, child_of(c, e, EnemyKind::BladeMasterBlade, "blade_master_blade"));
      e.step = DROP;
      break;
    case DROP:
      if (enemy_land(e, c, kGround.data()) & 1) go(e, WAIT);
      break;
    case WAIT:
      e.flip = toward_him(e, c);
      play(e, kIdle.data());
      if (gap_x(e, c) < 0x80) go(e, STEP_IN);
      break;
    case STEP_IN:
    case STEP_BACK:
      stride(e, c, e.step == STEP_IN);
      break;
    case CHARGE:
      if (!play(e, kCharge.data())) go(e, STEP_BACK);
      if (ends_pair(e, 11)) noise(c, e, sfx::WHIP_TWIRL_SWISH);
      break;
    case GUARD:
      on_guard(e, c);
      break;
    case SOMERSAULT:
      if (!e.step_s) {
        e.vx = ahead(e, FX(2));
        e.vy = -FX(7);
        e.frame = TUCKED;
        e.step_s = 1;
        break;
      }
      if (e.vy > -FX(1)) play(e, kFlip.data());
      if (enemy_land(e, c, kGround.data()) & 1) {
        noise(c, e, sfx::STOMP_HARD_B);
        go(e, LANDED);
      }
      break;
    case HOP:
      if (!e.step_s) {
        e.vx = ahead(e, FX(1.5));
        e.vy = -FX(5);
        e.step_s = 1;
        break;
      }
      play(e, kHop.data());
      if (enemy_land(e, c, kGround.data()) & 1) {
        noise(c, e, sfx::STOMP_HARD_C);
        go(e, LANDED);
      }
      break;
    case LANDED:
      if (!play(e, kLand.data())) go(e, STEP_BACK);
      break;
    case SLIDE:
      if (!e.step_s) {
        e.vx = ahead(e, FX(4));
        noise(c, e, sfx::SCRAPE_B);
        e.step_s = 1;
      }
      play(e, kSlide.data());
      enemy_walk(e, c, kAhead.data());
      ease(e.vx, 32);
      if (std::abs(e.vx) < FX(0.375)) go(e, STEP_BACK);
      break;
    case DASH:
      dash(e, c);
      break;
    case SKID:
      if (!play(e, kSkid.data())) go(e, STEP_BACK);
      enemy_walk(e, c, kAhead.data());
      ease(e.vx, 8);
      break;
    case SLASH:
      if (!e.step_s) {
        e.held = true;  // the short cut's boxes, not the great one's
        e.step_s = 1;
      }
      if (!play(e, kSlash.data())) go(e, STEP_BACK);
      if (ends_pair(e, 7)) noise(c, e, sfx::BONE_THROW);
      if (e.frame == 0x15) e.held = false;
      enemy_walk(e, c, kAhead.data());
      ease(e.vx, 16);
      break;
    case DYING:
      for (int k = 0; k < 2; ++k) {
        Enemy p = shade(e, EnemyKind::BladeMasterPiece, k);
        p.frame = k ? BODY : HEAD;
        p.flags = eflag::DESTROY_OFF;
        p.vx = toward_him(e, c) ? -kPieces[size_t(k) * 2] : kPieces[size_t(k) * 2];
        p.vy = kPieces[size_t(k) * 2 + 1];
        p.timer = 0x18;
        emit(c, p);
      }
      noise(c, e, sfx::SKELETON_DEATH_B);
      e.gone = true;
      return;
  }
  if (e.frame >= 0 && size_t(e.frame) < kBoxOf.size()) wear(e, kBoxes, kBoxOf[size_t(e.frame)]);
}

void blade(Enemy& e, EnemyContext& c) {
  const Enemy* owner = kin(c, e, EnemyKind::BladeMaster);
  if (!ride(e, owner)) return;
  const int at = owner->frame - (owner->held ? kSlashFrom : kChargeFrom);
  wear(e, owner->held ? kSlashBoxes : kChargeBoxes, at > 0 && at <= 3 ? size_t(at) : 0);
}

// The head (params 0) bursts in the air as the body falls; where the body
// strikes the floor, fires rise for a while.
void piece(Enemy& e, EnemyContext& c) {
  if (!e.step) {
    drift(e);
    e.vy += e.params ? FX(0.21875) : FX(0.1875);
    if (!e.params) {
      if (--e.timer) return;
      emit(c, make_explosion(px(e), py(e), 1, e.z));
      e.gone = true;
    } else if (solid(ground(c, px(e), py(e) + 0x10))) {
      e.frame = 0;
      e.y += fx_from_int(0x10);
      e.timer = 0x60;
      e.step = 1;
    }
    return;
  }
  if (!(e.timer & 0xF)) {
    Enemy f = shade(e, EnemyKind::BladeMasterFire, 0);
    f.anim_set = 2;
    f.palette = 0;
    f.blend = blend_mode::ADD;
    f.vy = -FX(3);
    ++f.z;
    emit(c, f);
  }
  if (!(e.timer & 7)) noise(c, e, c.rnd() & 1 ? sfx::EXPLODE_E : sfx::EXPLODE_F);
  if (!--e.timer) e.gone = true;
}
void fire(Enemy& e) {
  constexpr int kFirst = 0x2B, kPictures = 24;  // two frames each
  e.y += e.vy;
  e.frame = kFirst + e.timer / 2;
  if (++e.timer > kPictures * 2) e.gone = true;
}
}  // namespace master

// ---------------------------------------------------------------------------
// The Paranthropus (e_paranthropus.h): a great skeleton that lumbers after
// Alucard and by turns throws its bone, brings it down on him and flings
// itself on its belly. Its skull will bear his weight. Beaten, it falls to
// pieces that a black hole draws in; only the skull is left.
namespace giant {
constexpr int ID = 0xD3;
const GameTable<int16_t> kGround("paranthropus.ground", 8), kSkullGround("paranthropus.skull_ground", 8);
const GameTable<uint8_t> kWalk("paranthropus.walk", 14), kSwing("paranthropus.swing", 28), kThrow("paranthropus.throw", 18);
const GameTable<uint8_t> kDive("paranthropus.dive", 40), kRise("paranthropus.rise", 30), kDeath("paranthropus.death", 26);
const GameTable<int16_t> kDiveAt("paranthropus.dive_at", 10), kDiveSize("paranthropus.dive_size", 10);
const GameTable<int16_t> kWalkSteps("paranthropus.walk_steps", 5), kSwingSteps("paranthropus.swing_steps", 10);
const GameTable<int16_t> kThrowSteps("paranthropus.throw_steps", 10), kClubAt("paranthropus.club_at", 66);
const GameTable<int16_t> kClubSize("paranthropus.club_size", 66), kSkullAt("paranthropus.skull_at", 68);
constexpr int kSoles = 0x1B, kNear = 0x60, kSkullPicture = 0x2A, kFirstDive = 0x1D, kLastDive = 0x21;
constexpr int kHoleFull = 0x39;
enum : int { SETUP, DROP, RISE, WALK, THROW, SWING, DIVE, FALLING, CRUMBLE, DRAWN_IN };

// `cycle`: the attack that is next, of the three; `sub`: rounds of its walk;
// `held`: this step's first frame is over.
void begin(Enemy& e, int step) {
  go(e, step);
  e.sub = 0;
  e.held = false;
}

// Its pictures shift under it: as each new one starts it is moved along.
void shuffle(Enemy& e, const GameTable<int16_t>& steps, int first) {
  const int at = e.frame - first;
  if (e.held && !e.pose_timer && at >= 0 && size_t(at) < steps.size()) e.x += fx_from_int(e.flip ? steps[size_t(at)] : -steps[size_t(at)]);
}

void walk(Enemy& e, EnemyContext& c) {
  if (!e.step_s) {
    e.flip = toward_him(e, c);
    e.step_s = 1;
  }
  shuffle(e, kWalkSteps, 0);
  if (e.held && !e.pose_timer) {
    if (e.pose == 3 || e.pose == 6) noise(c, e, sfx::STOMP_HARD_B);
    e.y += fx_from_int(4);
    const Collider floor = ground(c, px(e), py(e) + kSoles);
    if (solid(floor)) e.y += fx_from_int(floor.top);
  }
  e.held = true;
  if (!play(e, kWalk.data())) {
    e.flip = toward_him(e, c);
    ++e.sub;
  }
  if (e.sub <= 1 || gap_x(e, c) >= kNear) return;
  if (e.cycle == 2) {
    e.vx = ahead(e, FX(2));
    e.vy = -FX(6.25);
  }
  begin(e, THROW + e.cycle);
}

void belly_flop(Enemy& e, EnemyContext& c) {
  if (!(enemy_land(e, c, kGround.data()) & 1)) {
    play(e, kDive.data());
    return;
  }
  // Dust all along under it, thickest at its head.
  static constexpr int kDust[7][3] = {{5, 32, 4}, {4, 24, 4}, {3, 16, 4}, {2, 8, 4}, {2, 0, 4}, {2, 0, -4}, {5, -8, -4}};
  const int way = e.flip ? 1 : -1;
  for (const auto& d : kDust) enemy_puffs(c, e, d[0], 3, d[1] * way, kSoles, 0, d[2] * way);
  if (c.shake) *c.shake = true;
  noise(c, e, sfx::EXPLODE_D);
  begin(e, RISE);
}

// The hole opens under the heap a step every other frame, then closes and
// takes the heap with it. `alpha`: how dark and how wide it is.
void drawn_in(Enemy& e, EnemyContext& c) {
  if (++e.sub & 1) return;
  if (!e.held) {
    if (++e.alpha >= kHoleFull) {
      noise(c, e, sfx::NOISE_SWEEP_DOWN_A);
      e.held = true;
    }
    return;
  }
  if (e.scale_x > 8) {
    e.scale_x -= 8;
    e.y += FX(0.8125);
    e.x += ahead(e, FX(0.8125));
  }
  e.scale_y = e.scale_x;
  if (--e.alpha <= 0) e.gone = true;
}

void update(Enemy& e, EnemyContext& c) {
  if (!kSkullAt.loaded() || !kDeath.loaded()) return;
  const bool was = e.flip;
  if (e.defeated && e.step < FALLING) {
    begin(e, FALLING);
    e.hitbox_state = 0;
    Enemy skull = shade(e, EnemyKind::ParanthropusSkull, 0);
    skull.frame = kSkullPicture;
    skull.flags = eflag::DESTROY_OFF | eflag::DESTROY_BARELY_OFF;
    skull.x += ahead(e, fx_from_int(0x10));
    skull.y -= fx_from_int(0x18);
    ++skull.z;
    emit(c, skull);
  }
  switch (e.step) {
    case SETUP:
      dress(e, c, ID, 11);
      e.flip = toward_him(e, c);
      emit(c, child_of(c, e, EnemyKind::ParanthropusClub, "paranthropus_club"));
      e.step = DROP;
      return;
    case DROP:
      enemy_land(e, c, kGround.data());
      e.flip = toward_him(e, c);
      if (gap_x(e, c) < kNear) begin(e, WALK);
      break;
    case RISE:
      if (play(e, kRise.data())) break;
      e.cycle = 0;
      begin(e, WALK);
      break;
    case WALK:
      walk(e, c);
      break;
    case THROW:
      shuffle(e, kThrowSteps, 0x10);
      e.held = true;
      if (!play(e, kThrow.data())) {
        e.cycle = 1;
        begin(e, WALK);
      }
      if (e.frame != 0x17) {
        e.sub = 0;
      } else if (!e.sub) {
        e.sub = 1;
        noise(c, e, sfx::BONE_THROW);
        Enemy bone = child_of(c, e, EnemyKind::ParanthropusBone, "paranthropus_bone");
        bone.flip = e.flip;
        bone.x += ahead(e, fx_from_int(0x18));
        bone.y -= fx_from_int(0x20);
        emit(c, bone);
      }
      break;
    case SWING:
      shuffle(e, kSwingSteps, 6);
      e.held = true;
      if (ends_pair(e, 7)) noise(c, e, sfx::EXPLODE_B);
      if (!play(e, kSwing.data())) {
        e.cycle = 2;
        begin(e, WALK);
      }
      break;
    case DIVE:
      belly_flop(e, c);
      break;
    case FALLING: {
      drift(e);
      e.vy += FX(0.25);
      const Collider floor = ground(c, px(e), py(e) + kSoles);
      if (!solid(floor)) break;
      e.y += fx_from_int(floor.top);
      noise(c, e, sfx::SKELETON_DEATH_A);
      begin(e, CRUMBLE);
      break;
    }
    case CRUMBLE:
      if (play(e, kDeath.data())) break;
      begin(e, DRAWN_IN);
      e.alpha = 1;
      e.death_x = px(e) + (e.flip ? kSoles : -kSoles);
      e.death_y = py(e) + 0x18;
      break;
    case DRAWN_IN:
      drawn_in(e, c);
      break;
  }
  if (e.flip != was) e.x += fx_from_int(e.flip ? -0x10 : 0x10);  // it turns about its spine
  if (e.frame >= kFirstDive && e.frame <= kLastDive) {
    const size_t at = size_t(e.frame - kFirstDive) * 2;
    e.off_back = kDiveAt[at];
    e.off_y = kDiveAt[at + 1];
    e.half_w = kDiveSize[at];
    e.half_h = kDiveSize[at + 1];
  } else {
    e.off_back = e.off_y = 0;
    e.half_w = 0x12;
    e.half_h = 0x18;
  }
}

void club(Enemy& e, EnemyContext& c) {
  const Enemy* owner = kin(c, e, EnemyKind::Paranthropus);
  if (!ride(e, owner) || !kClubSize.loaded()) return;
  const size_t at = owner->frame >= 0 && owner->frame <= 0x1D ? size_t(owner->frame) * 2 : 0;
  e.off_back = kClubAt[at];
  e.off_y = kClubAt[at + 1];
  e.half_w = kClubSize[at] / 2;
  e.half_h = kClubSize[at + 1] / 2;
}

void bone(Enemy& e, const EnemyContext& c) {
  if (!e.step) {
    const auto* in = c.init_for(0xD5);
    e.frame = in ? in->at(1) : 0x36;
    if (in) e.palette = in->at(3);
    e.vx = ahead(e, FX(2));
    e.vy = -FX(6);
    e.step = 1;
    return;
  }
  drift(e);
  e.rotate = (e.rotate - 0x100) & 0xFFF;
  e.vy += FX(0.25);
}

void skull(Enemy& e, const EnemyContext& c) {
  e.step = 1;  // begun: from now on it is removed once off the screen
  if (kSkullGround.loaded() && !enemy_land(e, c, kSkullGround.data())) e.rotate = (e.rotate + 0x10) & 0xFFF;
}
}  // namespace giant

// ---------------------------------------------------------------------------
// The Spectral Sword of Olrox's Quarters (e_spectral_sword.c), another than
// the chapel's: a haunted sword with fifteen different weapons, all out of
// sight until Alucard comes near. They wheel round it flat, then as a ring
// tilting in depth while it hunts him; then they fall into line on either
// side and fly at him one after another. The fewer are left, the wider and
// faster the ring.
namespace armory {
constexpr int ID = 0x81, WEAPON_ID = 0x82, WEAPONS = 15;
const GameTable<int8_t> kReach("armory.reach", 32);    // by weapon: out along the blade, size
const GameTable<int16_t> kPoints("armory.points", 16);  // by weapon: the way its picture points
enum : int { SETUP, WAIT, CALL, HUNT = 4, VOLLEY, DYING = 8 };
enum : int { W_SETUP, W_LINED_UP, W_FOLLOW, W_FLY, W_FALL = 16 };
enum Shape : int { LOOSE, WHEEL, LINE, RING };

int turn_toward(int from, int to, int most) {
  const int off = ((to - from + 0x800) & 0xFFF) - 0x800;
  return (from + std::clamp(off, -most, most)) & 0xFFF;
}
int length(int dx, int dy) { return int(isqrt(int64_t(dx) * dx + int64_t(dy) * dy)); }

template <class F>
void each_weapon(EnemyContext& c, const Enemy& e, F f) {
  if (!c.everyone) return;
  for (Enemy& w : *c.everyone)
    if (!w.gone && !w.defeated && w.kind == EnemyKind::ArmoryWeapon && w.tag == e.tag) f(w);
}
void order(EnemyContext& c, const Enemy& e, int step) {
  each_weapon(c, e, [&](Enemy& w) { w.step = step; });
}

// `held` weapons stand where the shape says. sub: the shape; cycle: how many
// are left; spin and delay: the wheel's and the ring's turn; art: its tilt.
void array_weapons(Enemy& e, EnemyContext& c) {
  if (e.cycle <= 0) e.sub = LOOSE;
  if (e.sub == LOOSE) return;
  const int lost = WEAPONS - e.cycle, radius = lost * 8 + 0x40, apart = 0x1000 / e.cycle, pace = lost * 4 + 8;
  int nth = 0, line = px(e) - (e.cycle / 2 + 1) * 16;
  if (e.sub == WHEEL) e.spin = (e.spin + pace) & 0xFFF;
  if (e.sub == RING) {
    e.delay = (e.delay + pace) & 0xFFF;
    e.art = (e.art + 8) & 0xFFF;
  }
  each_weapon(c, e, [&](Enemy& w) {
    if (e.sub == WHEEL) {
      const int at = (w.params - 1) * apart + e.spin;
      w.aux_x = e.x + radius * icos(at) * 16;
      w.aux_y = e.y + radius * isin(at) * 16;
    } else if (e.sub == RING) {
      // A ring tipped back by `art`, seen from 0x400 away.
      const int at = e.delay + apart * nth++;
      const int across = -radius * isin(at) >> 12, up = radius * icos(at) >> 12;
      const int deep = up * isin(e.art) >> 12, far = 0x400 + deep;
      w.aux_x = e.x + fx_from_int(across * 0x400 / far);
      w.aux_y = e.y + fx_from_int((up * icos(e.art) >> 12) * 0x400 / far);
      w.z = std::max(0xAA, e.z - deep / 4);
    } else {
      line += 16;
      if (line == px(e)) line += 16;
      w.aux_x = fx_from_int(line);
      w.aux_y = e.y;
    }
  });
}

void hunt(Enemy& e, EnemyContext& c) {
  if (e.step_s == 0) {
    e.timer2 = 0x200;
    e.sub = RING;
    order(c, e, W_FOLLOW);
    e.step_s = 1;
  }
  if (e.step_s == 1) {  // a spot 96 px from him, above
    const int a = c.rnd() * 8;
    e.death_x = c.player_x + (icos(a) * 0x60 >> 12);
    e.death_y = c.player_y + (isin(a) * -0x60 >> 12);
    e.timer = 0x80;
    e.step_s = 2;
  }
  const int dx = e.death_x - px(e), dy = e.death_y - py(e);
  if (--e.timer == 0 || (std::abs(dx) < 8 && std::abs(dy) < 8)) e.step_s = 1;
  if (--e.timer2 == 0) go(e, VOLLEY);
  drift(e);
  e.anchor = turn_toward(e.anchor, iatan2(dy, dx), 0x20);
  e.vx = icos(e.anchor) * 16;
  e.vy = isin(e.anchor) * 16;
}

// It hangs over the middle of the screen while they line up and fly.
void volley(Enemy& e, EnemyContext& c) {
  switch (e.step_s) {
    case 0:
      e.sub = LINE;
      e.timer = 0x100;
      order(c, e, W_FOLLOW);
      e.step_s = 1;
      [[fallthrough]];
    case 1:
      if (--e.timer) break;
      if (gap_x(e, c) >= 0x40) {
        go(e, HUNT);
        break;
      }
      order(c, e, W_LINED_UP);
      e.sub = WHEEL;
      e.timer2 = 0x20;
      e.params = 0;
      e.step_s = 2;
      [[fallthrough]];
    case 2: {
      if (--e.timer2) break;
      e.timer2 = 0x20;
      Enemy* next = nullptr;
      each_weapon(c, e, [&](Enemy& w) { if (w.params > e.params && (!next || w.params < next->params)) next = &w; });
      if (next) {
        e.params = next->params;
        next->held = true;
      } else {
        e.timer = 0x40;
        e.step_s = 3;
      }
      break;
    }
    default:
      if (--e.timer == 0) go(e, HUNT);
      break;
  }
  drift(e);
  const int dx = c.cam_x + 0x80 - px(e), dy = c.player_y - 0x60 - py(e);
  const int pace = std::min(0x30, length(dx, dy) / 2), way = iatan2(dy, dx);
  e.vx = pace * icos(way);
  e.vy = pace * isin(way);
}

void update(Enemy& e, EnemyContext& c) {
  if (!kReach.loaded() || !kPoints.loaded()) return;
  if (e.defeated && e.step < DYING) go(e, DYING);
  switch (e.step) {
    case SETUP:
      dress(e, c, ID, 4);
      e.frame = 1;
      e.blend = blend_mode::ADD;
      e.off_back = 0;
      e.off_y = 4;
      e.z = 0xB0;
      for (int k = 1; k <= WEAPONS; ++k) {
        Enemy w = child_of(c, e, EnemyKind::ArmoryWeapon, "poltergeist", k);
        w.flags &= ~(eflag::COUNTS_KILL | eflag::DROP_A | eflag::DROP_B | eflag::DESTROY_OFF | eflag::DESTROY_BARELY_OFF);
        emit(c, w);
      }
      e.cycle = WEAPONS;
      e.sub = LOOSE;
      e.step = WAIT;
      break;
    case WAIT:
      if (gap_x(e, c) < 0x40 && gap_y(e, c) < 0x60) go(e, CALL);
      break;
    case CALL:
      if (!e.step_s) {
        e.timer = 0x100;
        e.sub = WHEEL;
        each_weapon(c, e, [&](Enemy& w) {  // up from below the screen
          w.y = fx_from_int(c.cam_y + 0x120);
          w.frame = w.params + 1;
          w.step = W_FOLLOW;
        });
        e.step_s = 1;
      }
      if (--e.timer == 0) go(e, HUNT);
      break;
    case HUNT:
      hunt(e, c);
      break;
    case VOLLEY:
      volley(e, c);
      break;
    case DYING:
      if (!e.step_s) {
        e.hitbox_state = 0;
        each_weapon(c, e, [](Enemy& w) { w.defeated = true; });
        e.rotate = 0;
        noise(c, e, sfx::STUTTER_EXPLODE_A);
        e.step_s = 1;
        return;
      }
      drift(e);
      e.vy += FX(0.09375);
      e.rotate = (e.rotate - 4) & 0xFFF;
      if (!(c.timer & 7)) emit(c, make_explosion(px(e), py(e), 3, e.z));
      e.flags |= eflag::DESTROY_OFF;
      return;
  }
  array_weapons(e, c);
  const auto* in = c.init_for(ID);
  const int own = in ? in->at(3) : e.palette;
  if (!e.flash) e.palette = own + (c.timer & 1 ? 0 : 1);
  if (!(c.timer & 0xF)) {
    Enemy glow = shade(e, EnemyKind::ArmoryAura, 0);
    glow.palette = own + 2;
    glow.frame = 1;
    glow.blend = blend_mode::ADD;
    glow.opacity = 0x80;
    emit(c, glow);
  }
}

void aura(Enemy& e, EnemyContext& c) {
  if (const Enemy* sword = kin(c, e, EnemyKind::Armory)) {
    e.x = sword->x;
    e.y = sword->y;
  }
  e.scale_x += 6;
  e.scale_y += 6;
  e.opacity -= 4;
  if (e.opacity < 0x20) e.gone = true;
}

void fly(Enemy& e, EnemyContext& c) {
  if (e.step_s == 0) {
    e.anchor = iatan2(c.player_y - py(e), c.player_x - px(e)) & 0xFFF;
    e.step_s = 1;
  }
  if (e.step_s == 1) {  // it swings its point round to him
    const int want = (e.anchor - kPoints[size_t(e.params)]) & 0xFFF;
    e.rotate = turn_toward(e.rotate, want, 0x100);
    if (e.rotate != want) return;
    e.vx = icos(e.anchor) * 64;
    e.vy = isin(e.anchor) * 64;
    e.timer = 0x30;
    noise(c, e, sfx::BONE_THROW);
    e.step_s = 2;
  }
  drift(e);
  if (--e.timer == 0 || py(e) - c.cam_y > 0xE0) go(e, W_FOLLOW);
}

// `held`: told to fly.
void weapon(Enemy& e, EnemyContext& c) {
  if (!kReach.loaded() || !kPoints.loaded()) return;
  if (e.defeated && e.step < W_FALL) go(e, W_FALL);
  switch (e.step) {
    case W_SETUP:
      dress(e, c, WEAPON_ID, 4);
      e.frame = 0;  // out of sight until it is called
      e.hitbox_state = 0;
      e.timer = 0x40;
      e.step = W_LINED_UP;
      break;
    case W_LINED_UP:
      if (!e.held) break;
      e.held = false;
      go(e, W_FLY);
      break;
    case W_FOLLOW: {
      drift(e);
      const int off = e.rotate >= 0x800 ? e.rotate - 0x1000 : e.rotate;
      e.rotate = (std::abs(off) < 8 ? 0 : off > 0 ? off - 8 : off + 8) & 0xFFF;
      const int dx = fx_floor(e.aux_x) - px(e), dy = fx_floor(e.aux_y) - py(e);
      if (e.timer > 0 && --e.timer == 0) e.hitbox_state = 3;
      const int pace = std::min(0x38, length(dx, dy)), way = iatan2(dy, dx);
      e.vx = pace * icos(way);
      e.vy = pace * isin(way);
      break;
    }
    case W_FLY:
      fly(e, c);
      break;
    case W_FALL:
      if (!e.step_s) {
        if (Enemy* sword = kin(c, e, EnemyKind::Armory); sword && sword->cycle > 0) --sword->cycle;
        e.hitbox_state = 0;
        noise(c, e, sfx::EXPLODE_B);
        e.step_s = 1;
      }
      drift(e);
      e.vy += FX(0.125);
      if (!(c.timer & 7) && e.frame) emit(c, make_explosion(px(e), py(e), 1, e.z));
      if (!e.frame || py(e) - c.cam_y > 0x140) e.gone = true;
      break;
  }
  const size_t at = size_t(e.params) & 15;
  const int out = kReach[at * 2], way = e.rotate + kPoints[at];
  e.half_w = e.half_h = kReach[at * 2 + 1];
  e.off_back = out * icos(way) >> 12;
  e.off_y = out * isin(way) >> 12;
}
}  // namespace armory

}  // namespace

bool paranthropus_skull(const Enemy& e, int& x, int& y) {
  if (e.kind != EnemyKind::Paranthropus || e.gone || !e.step || e.step >= giant::FALLING || !giant::kSkullAt.loaded()) return false;
  const size_t at = e.frame >= 0 && e.frame < 0x21 ? size_t(e.frame) * 2 : 0;
  x = px(e) + (e.flip ? -giant::kSkullAt[at] : giant::kSkullAt[at]);
  y = py(e) + giant::kSkullAt[at + 1];
  return true;
}

bool is_colosseum_enemy(EnemyKind k) {
  return k == EnemyKind::ValhallaKnight || k == EnemyKind::BladeSoldier || k == EnemyKind::BladeMaster || k == EnemyKind::Paranthropus ||
         k == EnemyKind::Armory;
}

void update_colosseum_entity(Enemy& e, EnemyContext& c) {
  switch (e.kind) {
    case EnemyKind::ValhallaKnight: return valhalla::update(e, c);
    case EnemyKind::ValhallaPart: return valhalla::part(e, c);
    case EnemyKind::ValhallaPiece: return valhalla::piece(e, c);
    case EnemyKind::BladeSoldier: return soldier::update(e, c);
    case EnemyKind::BladeSoldierBlade: return soldier::blade(e, c);
    case EnemyKind::BladeMaster: return master::update(e, c);
    case EnemyKind::BladeMasterBlade: return master::blade(e, c);
    case EnemyKind::BladeMasterPiece: return master::piece(e, c);
    case EnemyKind::BladeMasterFire: return master::fire(e);
    case EnemyKind::Paranthropus: return giant::update(e, c);
    case EnemyKind::ParanthropusClub: return giant::club(e, c);
    case EnemyKind::ParanthropusBone: return giant::bone(e, c);
    case EnemyKind::ParanthropusSkull: return giant::skull(e, c);
    case EnemyKind::Armory: return armory::update(e, c);
    case EnemyKind::ArmoryWeapon: return armory::weapon(e, c);
    case EnemyKind::ArmoryAura: return armory::aura(e, c);
    default: return;
  }
}

}  // namespace rq
