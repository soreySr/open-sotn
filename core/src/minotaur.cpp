// The Minotaur of the arena (arena_fight.h): he charges with lowered horns,
// swings his axe, breathes at Alucard, leaps, and throws the axe up to jump
// after it; most of it together with the Werewolf.
#include "arena_fight.h"
#include "requiem/game_tables.h"
#include "requiem/sfx_ids.h"
#include "requiem/sprites.h"

namespace rq {

using namespace tools;
using namespace arena;

namespace {

const GameTable<int16_t> kWall("minotaur.wall", 4), kGround("minotaur.ground", 8);
constexpr Feelers kPlain(40, 16);
const int16_t* walls() { return kWall.loaded() ? kWall.data() : kPlain.wall; }
const int16_t* floors() { return kGround.loaded() ? kGround.data() : kPlain.ground; }
const GameTable<uint8_t> kWalk("minotaur.walk", 20), kStand("minotaur.stand", 16), kLeap("minotaur.leap", 16), kFall("minotaur.fall", 16),
    kBreathe("minotaur.breathe", 16), kLowerHorns("minotaur.lower_horns", 8), kHalt("minotaur.halt", 20), kWindUp("minotaur.wind_up", 12),
    kSwing("minotaur.swing", 20), kGuard("minotaur.guard", 8), kLunge("minotaur.lunge", 20), kToss("minotaur.toss", 36),
    kCharge("minotaur.charge", 8), kCrouch("minotaur.crouch", 12), kRise("minotaur.rise", 8), kDrop("minotaur.drop", 8),
    kCatch("minotaur.catch", 12), kDeath("minotaur.death", 16), kBreath("minotaur.breath", 28), kAwait("minotaur.await", 8),
    kBatBack("minotaur.bat_back", 12);
const GameTable<int8_t> kBoxes("minotaur.boxes", 136), kAxeBoxes("minotaur.axe_boxes", 156);
const GameTable<uint8_t> kBoxOf("minotaur.box_of", 92), kAxeBoxOf("minotaur.axe_box_of", 92);

constexpr int kId = 0xCB, kAxeId = 0xCC, kBreathId = 0xCD;
constexpr int kHalf = 0x10;
constexpr int HORNS_DOWN = 0x19, FLYING_AXE = 0x42;
constexpr int kBreathLasts = 0x40, kMouthX = 0x26, kMouthY = -4, kBreathTurn = -0x500;
// The axe's own steps.
enum : int { IN_HAND = 1, GOING_UP, OUT_OF_SIGHT, COMING_DOWN };

int colours(const EnemyContext& c) { const auto* in = c.init_for(kId); return in ? in->at(3) : 0x200; }
Enemy* axe_of(EnemyContext& c, const Enemy& e) { return kin(c, e, EnemyKind::MinotaurAxe); }
bool blocked(int walked) { return (walked & 0xF0) != 0; }

void charge(Enemy& e, EnemyContext& c) {
  switch (e.step_s) {
    case 0:
      if (play(e, kLowerHorns)) break;
      give_sign(c, e);
      sub(e, 1);
      break;
    case 1:
      e.vx = ahead(e, FX(4.5));
      e.vy = 0;
      e.frame = HORNS_DOWN;
      noise(c, e, sfx::SCRAPE_A);
      e.step_s = 2;
      [[fallthrough]];
    default:
      if (!blocked(enemy_walk(e, c, walls()))) break;
      play(e, kHalt);
      go(e, MINO_WALK);
  }
}

void breathe(Enemy& e, EnemyContext& c) {
  if (e.step_s == 0) {
    if (play(e, kBreathe)) return;
    e.step_s = 1;
    e.timer = kBreathLasts;
    give_sign(c, e);
    noise(c, e, sfx::MINOTAUR_BREATH_ATTACK);
    return;
  }
  if (c.timer % 4 == 0) {
    Enemy b = breath(c, e, e.flip ? -kBreathTurn : kBreathTurn);
    b.x += ahead(e, fx_from_int(kMouthX));
    b.y += fx_from_int(kMouthY);
    emit(c, b);
  }
  if (--e.timer <= 0) go(e, MINO_WALK);
}

// The Werewolf runs onto the axe and is thrown at Alucard by it.
void swing(Enemy& e, EnemyContext& c) {
  const Enemy* wolf = partner(c, e);
  switch (e.step_s) {
    case 0:
      Fighter{e}.sign(false);
      if (!wolf) return go(e, MINO_LUNGE);
      face(e, px(*wolf));
      e.step_s = 1;
      [[fallthrough]];
    case 1:
      if (!play(e, kWindUp)) sub(e, 2);
      break;
    case 2:
      if (Fighter{e}.sign()) {
        noise(c, e, sfx::MINOTAUR_ATTACK);
        sub(e, 3);
      } else if (!wolf) {
        sub(e, 3);
      }
      break;
    default:
      if (!play(e, kSwing)) go(e, MINO_WALK);
  }
}

void lunge(Enemy& e, EnemyContext& c) {
  if (!e.step_s) {
    e.step_s = 1;
    e.vx = e.vy = 0;
    face_him(e, c);
  }
  enemy_walk(e, c, walls());
  const bool plays = play(e, kLunge);
  if (!partner(c, e)) {  // alone, he slides into it
    e.vx -= e.vx / 8;
    if (ends_pair(e, 7)) {
      noise(c, e, sfx::MINOTAUR_ATTACK);
      e.vx = ahead(e, FX(4));
    }
  }
  if (!plays) go(e, STAND);
}

// Over to the Werewolf's far side. If the Werewolf's wave is for him, he
// strikes it on.
void leap(Enemy& e, EnemyContext& c) {
  switch (e.step_s) {
    case 0:
      e.vx = ahead(e, FX(3));
      e.vy = -FX(6.5);
      Fighter{e}.sign(false);
      e.step_s = 1;
      [[fallthrough]];
    case 1:
      play(e, kLeap);
      enemy_land(e, c, floors());
      if (e.vy <= 0) break;
      noise(c, e, sfx::BOSS_WING_FLAP);
      sub(e, 2);
      break;
    case 2: {
      play(e, kFall);
      if (!(enemy_land(e, c, floors()) & 1)) break;
      Enemy* wolf = partner(c, e);
      if (!wolf || !Fighter{*wolf}.sign()) return go(e, MINO_WALK);
      face(e, px(*wolf));
      sub(e, 3);
      break;
    }
    case 3:
      if (!play(e, kAwait)) sub(e, 4);
      break;
    default:
      if (!Fighter{e}.sign() && partner(c, e)) break;
      if (!play(e, kBatBack)) go(e, MINO_WALK);
  }
}

// The axe goes up, he runs under Alucard, jumps, and catches it as it comes
// down again. All the while he hits twice as hard.
void throw_axe(Enemy& e, EnemyContext& c) {
  Enemy* axe = axe_of(c, e);
  switch (e.step_s) {
    case 0: {
      const bool plays = play(e, kToss);
      if (ends_pair(e, 3)) {
        if (axe) go(*axe, GOING_UP);
        e.attack_timer = e.contact_damage;
        e.contact_damage *= 2;
      }
      if (ends_pair(e, 5)) noise(c, e, sfx::UNK_BO2_789);
      if (!plays) sub(e, 1);
      break;
    }
    case 1:
      e.vx = ahead(e, FX(2.5));
      e.vy = 0;
      e.step_s = 2;
      [[fallthrough]];
    case 2: {
      play(e, kCharge);
      const bool wall = blocked(enemy_walk(e, c, walls()));
      if (!wall && gap_x(e, c) >= 8) break;
      give_sign(c, e);
      if (!wall) noise(c, e, sfx::MINOTAURUS_JUMP_ATTACK);
      sub(e, 3);
      break;
    }
    case 3:
      if (play(e, kCrouch)) break;
      e.vx = 0;
      e.vy = -FX(7);
      sub(e, 4);
      break;
    case 4:
      play(e, e.vy < 0 ? kRise : kDrop);
      if (!(enemy_land(e, c, floors()) & 1)) break;
      noise(c, e, sfx::STOMP_HARD_A);
      if (e.attack_timer) e.contact_damage = e.attack_timer;
      e.attack_timer = 0;
      if (axe) go(*axe, COMING_DOWN);
      sub(e, 5);
      break;
    default:
      play(e, kCatch);
      if (!axe || axe->step == IN_HAND) go(e, MINO_WALK);
  }
}

// He goes up in flames from the feet.
void die(Enemy& e, EnemyContext& c) {
  constexpr int kWide = 0x10, kGap = 8, kFoot = 0x20;
  switch (e.step_s) {
    case 0:
      e.hitbox_state = 0;
      e.vx = e.vy = 0;
      e.opacity = -1;
      e.step_s = 1;
      [[fallthrough]];
    case 1:
      if (!(enemy_land(e, c, floors()) & 1)) break;
      noise(c, e, sfx::EXPLODE_A);
      sub(e, 2);
      e.timer = 0;
      e.sub = -kWide;
      break;
    case 2:
    case 3:
      if (e.step_s == 2) {
        if (!play(e, kDeath)) e.step_s = 3;
        e.timer &= 1;
      }
      if (e.timer & 1) {
        emit(c, puff(e, e.sub, kFoot, std::abs(e.sub) + e.timer / 2));
        e.sub = e.sub >= kWide ? -kWide : e.sub + kGap;
      }
      if (c.timer % 32 == 0) noise(c, e, sfx::FIREBALL_SHOT_B);
      if (e.timer++ > 0x40) e.step_s = 4;
      break;
    default:
      e.gone = true;
  }
}

}  // namespace

void arena::update_minotaur(Enemy& e, EnemyContext& c) {
  if (e.defeated && e.step != MINO_DEATH) go(e, MINO_DEATH);
  switch (e.step) {
    case ARRIVE:
      if (!e.step_s) {
        dress(e, c, kId, 2);
        Enemy axe = child_of(c, e, EnemyKind::MinotaurAxe, "minotaur_axe");
        axe.hitbox_state = 0;
        emit(c, axe);
      }
      play(e, kStand);
      enemy_land(e, c, floors());
      if (!arriving(e, c, colours(c))) go(e, STAND);
      break;
    case STAND: {
      play(e, kStand);
      if (stands(e, c, MINO_WALK) || !faces_him_facing(e, c)) break;
      const int gap = gap_x(e, c);
      int answer = 0;
      if (gap > 0x48 && gap < 0x60 && c.player_striking && he_nears(e, c)) answer = MINO_LUNGE;
      if (c.player_special || c.player_threw) answer = MINO_GUARD;
      if (!answer) break;
      Fighter{e}.ready(false);
      go(e, answer);
      break;
    }
    case MINO_WALK:
      if (walks(e, c, FX(1), kWalk, walls())) go(e, STAND);
      break;
    case MINO_GUARD:
      if (!play(e, kGuard)) go(e, STAND);
      break;
    case MINO_BREATHE: breathe(e, c); break;
    case MINO_CHARGE: charge(e, c); break;
    case MINO_SWING: swing(e, c); break;
    case MINO_LUNGE: lunge(e, c); break;
    case MINO_LEAP: leap(e, c); break;
    case MINO_AXE: throw_axe(e, c); break;
    default: die(e, c); return;
  }
  if (e.hitbox_state && kBoxOf.loaded()) wear_box(e, e.frame, kBoxes, kBoxOf, kBoxOf.size());
  keep_inside(e, kHalf);
}

void arena::update_minotaur_axe(Enemy& e, EnemyContext& c) {
  const Enemy* him = kin(c, e, EnemyKind::Minotaur);
  if (!him || him->defeated) { e.gone = true; return; }
  constexpr int kTurn = 0x100, kAbove = -0x40, kHand = 0x20;
  switch (e.step) {
    case 0:
      dress(e, c, kAxeId, 2);
      e.frame = 0;
      e.step = IN_HAND;
      [[fallthrough]];
    case IN_HAND:  // no picture of its own: only what the axe reaches in this pose
      e.x = him->x;
      e.y = him->y;
      e.flip = him->flip;
      e.hitbox_state = him->hitbox_state ? 1 : 0;
      if (kAxeBoxOf.loaded()) wear_box(e, him->frame, kAxeBoxes, kAxeBoxOf, kAxeBoxOf.size());
      else e.hitbox_state = 0;
      break;
    case GOING_UP:
      if (!e.step_s) {
        e.step_s = 1;
        e.flip = him->flip;
        e.hitbox_state = 0;
        e.frame = FLYING_AXE;
        e.vx = ahead(e, FX(0.25));
        e.vy = -FX(8);
      }
      drift(e);
      e.rotate += kTurn;
      e.vy += FX(0.0625);
      if (c.timer % 16 == 0) noise(c, e, sfx::ARROW_SHOT_A);
      if (py(e) - c.cam_y < kAbove) go(e, OUT_OF_SIGHT);
      break;
    case OUT_OF_SIGHT:
      break;
    default:
      if (!e.step_s) {
        e.step_s = 1;
        e.x = him->x;
        e.vx = 0;
        e.vy = FX(4);
      }
      drift(e);
      e.rotate += kTurn;
      e.vy += FX(0.25);
      if (py(*him) - py(e) >= kHand) break;
      e.frame = 0;
      e.rotate = 0;
      go(e, IN_HAND);
  }
}

Enemy arena::breath(EnemyContext& c, const Enemy& from, int turn) {
  Enemy n = child_of(c, from, EnemyKind::MinotaurBreath, "minotaur_breath");
  n.z = from.z + 1;
  n.rotate = turn + 0x80 - c.rnd();
  n.vx = isin(n.rotate) * 32;
  n.vy = -icos(n.rotate) * 32;
  return n;
}

void arena::update_minotaur_breath(Enemy& e, EnemyContext& c) {
  constexpr int kTurquoise = ALONE | 0x16B;
  if (on(c, LairFight::DYING)) { e.gone = true; return; }
  if (e.step == 0) {
    dress(e, c, kBreathId, 2);
    e.step = 1;
    e.palette = kTurquoise;
    e.blend = blend_mode::ADD;
    e.opacity = 0x80;
    e.scale_x = 0x40;
    e.scale_y = 0x80;
    return;
  }
  drift(e);
  e.scale_x += 0x10;
  e.scale_y += 0xE;
  --e.opacity;
  if (!play(e, kBreath)) e.gone = true;
}

}  // namespace rq
