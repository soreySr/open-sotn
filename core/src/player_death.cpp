// Alucard struck down; see player.h (PlayerState::Dying).
//
// Behaviour as the original's PlayerStepKill and PlayerStepKillWater
// (sotn-decomp: src/dra/71830.c; US), written as our own. Whatever shape he
// was in, he is himself again: thrown up and back, he hangs in the air,
// sinking slowly and tipping over backwards while his colours change, and
// when his falling pose has played out he dissolves in 64 frames. Dead as a
// statue, he rocks for 80 frames and falls to pieces. The colours, the
// dissolving and the pieces are drawing (render.cpp); the game fades the
// picture once he is gone.
#include <algorithm>

#include "requiem/hero_effects.h"
#include "requiem/player.h"
#include "requiem/sfx_ids.h"

namespace rq {
namespace {

constexpr fx kUp = FX(3.25), kBack = FX(1.25), kWeight = FX(11.0 / 128), kDrag = FX(1.0 / 64);
constexpr fx kUpInWater = FX(1.625), kWeightInWater = FX(1.0 / 16), kSinkMost = FX(0.25), kSinkAgain = FX(1.0 / 16);
constexpr int kFallFrames = 120;  // the falling pose, without your disc's timing
constexpr int kLongestFall = 300;
constexpr int kDissolve = 64, kRocks = 80, kCrumbles = 96;
constexpr int kTipFrom = 15, kTipJolt = 22, kTipMost = -0x280;

}  // namespace

void Player::die(DeathBy by, bool from_right) {
  if (state == PlayerState::Dying) return;
  death_pending = true;
  death_by = by;
  hit_from_right = from_right;
  hit_pending = false;
}

void Player::start_death() {
  death_pending = false;
  hit_pending = hit_landing = stuck = false;
  guarding = false;
  swing.active = false;
  land_into_walk = apex_float_off = air_move_used = no_air_control = false;
  transform_stage = 0;
  bat_drift = 0;
  mist_grown = false;
  wolf_body.reset();
  armor_tilt = armor_flash = 0;
  held_picture = 0;
  vanished = false;
  stretch = 0x100;
  stone_tilt = 0;
  death_turn = death_age = death_dissolve = 0;
  death_held = false;
  if (death_by == DeathBy::Stone) {
    vx = vy = 0;
    crash_timer = kRocks;
    set_state(PlayerState::Dying, sub::DYING_STONE);
    return;
  }
  tint = 0;
  const bool drowned = death_by == DeathBy::Water;
  vx = hit_from_right ? -kBack : kBack;
  vy = drowned ? -kUpInWater : -kUp;
  if (drowned) { vx = 0; death_turn = 0x200; }
  if (low_ceiling) vy = 0;
  anim.set(drowned ? Anim::DeathInWater : Anim::Death);
  set_state(PlayerState::Dying, sub::DYING_FALL);
}

void Player::step_death() {
  invincible_timer = std::max(invincible_timer, phys::INVINCIBLE_AFTER_HIT);
  if (death_held) {  // frozen in his pose
    vx = vy = 0;
    if (anim.timer >= 0) anim.timer = 4;
    return;
  }
  const bool posed = anim.data && anim.data->has(anim.anim);
  const auto played_out = [&](int without) { return posed ? anim.timer < 0 : death_age > without; };
  switch (sub) {
    case sub::DYING_STONE:
      if (crash_timer % 16 == 7) sound = sfx::STONE_MOVE_B;
      if (--crash_timer > 0) return;
      death_pose = anim;
      death_age = 0;
      anim.set(Anim::StoneCrumble);
      cue_effect(maker::CLOUD, 3);
      sub = sub::DYING_CRUMBLE;
      return;
    case sub::DYING_CRUMBLE:
      ++death_dissolve;
      if (++death_age > 1 && played_out(kCrumbles)) sub = sub::DYING_GONE;
      return;
    case sub::DYING_GONE:
      vx = vy = 0;
      if (death_by == DeathBy::Stone) ++death_dissolve;  // the last pieces fall
      return;
    case sub::DYING_FALL:
      ++death_age;
      vy += death_by == DeathBy::Water ? kWeightInWater : kWeight;
      if (vy > kSinkMost) vy = kSinkAgain;
      if (played_out(kFallFrames) || death_age > kLongestFall) sub = sub::DYING_DISSOLVE;
      break;
    case sub::DYING_DISSOLVE:
      if (++death_dissolve >= kDissolve) { vy = 0; sub = sub::DYING_GONE; }
      break;
  }
  decelerate_x(kDrag);
  if (anim.pose >= kTipFrom && !(death_by == DeathBy::Water && sub == sub::DYING_FALL)) {
    if (anim.pose == kTipJolt && anim.timer == 1) death_turn -= 0x100;
    death_turn = std::max(death_turn - 6, kTipMost);
  }
}

// The faerie's Life Apple: on his feet where he hangs, or falling to them.
void Player::rise_again() {
  death_pending = death_held = false;
  death_turn = death_age = death_dissolve = 0;
  vx = vy = 0;
  tint = 0;
  if (contact.ground) { start_stand(0); return; }
  set_state(PlayerState::Fall, 0);
  anim.set(Anim::Fall);
}

}  // namespace rq
