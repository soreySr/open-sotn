// Alucard in the Axe Lord armor; see player.h.
//
// Behaviour as the original's weapon 45 and its player steps (sotn-decomp:
// src/weapon/w_045.c, src/dra/692E8.c, 71830.c, 7E4BC.c; US), written as our
// own. He walks at 2.5 px a frame, jumps at 4 however long the button is
// held, and strikes with the axe where he stands or in the air; there is no
// crouching, dashing, item, sub-weapon, spell or change of shape. Any hit
// throws him on his back, where he lies for 48 frames. The grunts and
// footfalls go out through `sound` and `land_sound`.
#include <algorithm>

#include "requiem/player.h"
#include "requiem/sfx_ids.h"

namespace rq {
namespace {

constexpr fx kWalk = FX(2.5), kLeap = FX(4), kDrift = FX(0.75), kTopFall = FX(7);
constexpr fx kWeight = fx_from_int(11) / 32, kThrownWeight = FX(0.171875);
constexpr fx kGroundDrag = FX(0.125), kAirDrag = FX(0.0625);
constexpr int kLeaning = 0x200, kFlat = 0x380, kLiesFor = 0x30, kSitsUpAt = 5;

fx slowed(fx v, fx by) { return v > 0 ? std::max(0, v - by) : std::min(0, v + by); }

}  // namespace

void Player::armor_pose(PlayerState s, int to_sub, Anim a) {
  state = s;
  sub = to_sub;
  state_timer = 0;
  anim.set(a);
}

void Player::put_on_armor() {
  swing.active = false;
  end_guard();
  vx = vy = 0;
  land_into_walk = apex_float_off = air_move_used = no_air_control = false;
  armor_tilt = armor_flash = 0;
  if (contact.ground) armor_pose(PlayerState::ArmorStand, sub::ARMOR_EASE, Anim::ArmorEase);
  else armor_pose(PlayerState::ArmorJump, sub::ARMOR_EASE, Anim::ArmorWalk);
}

void Player::take_off_armor() {
  armor_tilt = armor_flash = 0;
  if (contact.ground) { start_stand(0); return; }
  set_state(PlayerState::Fall, 0);
  anim.set(Anim::Fall);
}

// Which way he is told to go: 0 nowhere; he turns to it at once.
int Player::armor_steps(uint16_t held) {
  const bool right = held & BTN_RIGHT, left = held & BTN_LEFT;
  if (!right && !left) return 0;
  // With both held he turns about every frame, as the original does.
  const bool to_left = facing_left ? !right : !right && left;
  turned = to_left != facing_left;
  facing_left = to_left;
  return turned ? -1 : 1;
}

void Player::armor_strikes() {
  armor_struck = true;
  sound = sfx::VO_ALU_ATTACK_C;
  anim.set(Anim::ArmorStrike);
}

void Player::armor_leaps(uint16_t held) {
  armor_pose(PlayerState::ArmorJump, sub::ARMOR_EASE, Anim::ArmorJump);
  vy = -kLeap;
  armor_steps(held);
}

void Player::start_armor_hit() {
  vy = -FX(3);
  vx = hit_from_right ? -FX(1.25) : FX(1.25);
  armor_pose(PlayerState::ArmorHit, sub::ARMOR_THROWN, Anim::ArmorHit);
}

void Player::step_armor(uint16_t held, uint16_t pressed, uint32_t clock) {
  const auto walks = [&] {
    armor_pose(PlayerState::ArmorWalk, sub::ARMOR_EASE, Anim::ArmorWalk);
    set_speed_x(kWalk);
  };
  const auto rests = [&] { armor_pose(PlayerState::ArmorStand, sub::ARMOR_EASE, Anim::ArmorEase); };
  const auto falls = [&] { armor_pose(PlayerState::ArmorJump, sub::ARMOR_EASE, Anim::ArmorJump); vy = 0; };
  const bool strikes = pressed & BTN_ATTACK, leaps = (pressed & BTN_JUMP) && !low_ceiling;

  if (state == PlayerState::ArmorStand) {
    vx = slowed(vx, kGroundDrag);
    if (!contact.ground) { vx = 0; falls(); return; }
    if (sub == sub::ARMOR_STRIKE) {
      if (anim.timer < 0) rests();
      return;
    }
    if (armor_steps(held)) { walks(); return; }
    if (strikes) { sub = sub::ARMOR_STRIKE; armor_strikes(); return; }
    if (leaps) { armor_leaps(held); return; }
    // He breathes: in three times, and out.
    if (anim.pose == 1 || anim.pose == 4 || anim.pose == 7) sound = sfx::VO_ALU_ATTACK_A;
    if (anim.pose == 10) sound = sfx::VO_ALU_ATTACK_B;
    return;
  }

  if (state == PlayerState::ArmorWalk) {
    set_speed_x(kWalk);
    if (!contact.ground) { falls(); return; }
    if (!armor_steps(held)) { rests(); vx >>= 1; return; }
    if (strikes) {
      armor_pose(PlayerState::ArmorStand, sub::ARMOR_STRIKE, Anim::ArmorStrike);
      armor_strikes();
      vx >>= 1;
      return;
    }
    if (leaps) { armor_leaps(held); return; }
    if (!(clock & 7)) {
      land_sound = sfx::STOMP_SOFT_A;
      cue_effect(maker::PUFF, 1);
    }
    return;
  }

  if (state == PlayerState::ArmorJump) {
    vy = std::min(vy + kWeight, kTopFall);
    if (contact.ground && vy > 0) {
      land_sound = sfx::STOMP_SOFT_A;
      vy = 0;
      if (sub == sub::ARMOR_STRIKE) {  // the stroke goes on where he lands
        vx = 0;
        state = PlayerState::ArmorStand;
      } else if (armor_steps(held)) {
        walks();
      } else {
        vx = 0;
        rests();
      }
      return;
    }
    vx = slowed(vx, kAirDrag);
    if (armor_steps(held)) set_speed_x(kDrift);
    if (sub == sub::ARMOR_EASE) {
      if (strikes) { sub = sub::ARMOR_STRIKE; armor_strikes(); }
    } else if (anim.timer < 0) {
      sub = sub::ARMOR_EASE;
      anim.set(Anim::ArmorJump);
    }
    return;
  }

  // Knocked over: thrown back leaning, flat on the ground, up again.
  armor_flash += 0x80;
  const int back = hit_from_right == facing_left ? 1 : -1;
  if (sub == sub::ARMOR_THROWN) {
    armor_tilt = back * kLeaning;
    sub = sub::ARMOR_FLYING;
  } else if (sub == sub::ARMOR_FLYING) {
    vy = std::min(vy + kThrownWeight, kTopFall);
    if (contact.ceiling) vy = FX(1);
    if (contact.ground && vy > 0) {
      armor_tilt = back * kFlat;
      sub = sub::ARMOR_DOWN;
      armor_down = kLiesFor;
      vy = 0;
      land_sound = sfx::STOMP_SOFT_A;
      cue_effect(maker::BURST);
    }
  } else {
    if (!contact.ground) { armor_tilt = 0; falls(); return; }
    vx = slowed(vx, kGroundDrag);
    if (armor_down == kSitsUpAt) armor_tilt = back * kLeaning;
    if (--armor_down <= 0) { armor_tilt = 0; vy = 0; rests(); }
  }
}

// The axe is out for the stroke's two pictures: raised, then on the ground.
Rect Player::armor_axe() const {
  if (!armored() || anim.anim != Anim::ArmorStrike) return Rect{};
  const int cx = fx_floor(x) + (facing_left ? -0x1C : 0x1C), cy = fx_floor(y);
  if (anim.pose == 0) return Rect{cx - 12, cy - 12 - 32, 24, 64};
  return Rect{cx - 10, cy + 16 - 10, 20, 20};
}

}  // namespace rq
