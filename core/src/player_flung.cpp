// Alucard flung by a heavy blow; see player.h (sub::HIT_FLUNG ...).
//
// Behaviour as the original's AlucardHandleDamage, damage kinds 4 and 5
// (sotn-decomp: src/dra/71830.c; US), written as our own. A blow that takes
// half his most HP throws him level at 8 px a frame, with no weight, until
// something stops him:
//
// - a wall he meets with his body: his feet land against it, he holds there
//   for 48 frames and drops off it, free to act (kind 4); or he is dashed
//   against it, hurt again, and falls from it (kind 5);
// - a low ledge, or the end of a slope he slid along: he trips over it and
//   tumbles on;
// - a ceiling: he drags along it for 24 frames, then drops, down the wall
//   if he is in a corner. Kind 5 hurts here and at a ledge too.
//
// The second hurt is half of what the blow took, less his defence; the game
// deals it when `crash_hurts` says so.
#include <algorithm>

#include "requiem/hero_effects.h"
#include "requiem/player.h"
#include "requiem/sfx_ids.h"

namespace rq {
namespace {

constexpr int kFeetOnWall = 48, kUnderCeiling = 24, kDashed = 8;
constexpr fx kDashRise = FX(2.5), kDashBack = FX(0.75), kDrag = FX(0.125), kSlip = FX(12.0 / 128);
constexpr int kLowestSensors = 2;  // the wall sensors at his feet and shins
constexpr uint32_t kOnSlope = fx_bits::FLOOR_SLOPE;

// Whether anything above his shins is against a wall, on either side.
bool body_meets_wall(const Collider (&wall)[14]) {
  for (int side = 0; side < 14; side += 7)
    if (std::any_of(wall + side + kLowestSensors, wall + side + 7, [](const Collider& c) { return c.effects & fx_bits::SIDE; }))
      return true;
  return false;
}

}  // namespace

void Player::step_flung(const Room& room) {
  const bool hurled = sub == sub::HIT_HURLED;
  const bool sloped = contact.vram & kOnSlope, was_sloped = prev_contact.vram & kOnSlope;
  const bool at_wall = contact.wall_left || contact.wall_right || edge_met;
  // Richter's room and the nightmare have no ledges to trip on.
  const bool plain_walls = edge_met || room.stage == "bo6" || room.stage == "dre";
  const bool trips = was_sloped && !sloped;
  if (sloped && !(effect_clock & 1)) cue_effect(maker::PUFF, 10);
  edge_met = false;

  if (!trips && contact.ceiling) {
    cue_effect(maker::SPLASH, 1, 3, sensors::HEAD);
    land_sound = sfx::WALL_DEBRIS_B;
    crash_shake = 1;
    crash_hurts = hurled;
    vx /= 2;
    vy = 0;
    crash_timer = kUnderCeiling;
    sub = sub::HIT_CEILING;
    return;
  }
  if (!trips && !at_wall) return;  // still flying

  if (trips || !(plain_walls || body_meets_wall(wall_col))) {
    vy = -phys::HIT_THROW_RISE;
    vx = hit_from_right ? -phys::HIT_AIR_KNOCKBACK : phys::HIT_AIR_KNOCKBACK;
    anim.set(Anim::HitAirB);
    cue_effect(maker::SPLASH, 9, facing_left ? -3 : 3, 0x15);
    land_sound = sfx::WALL_DEBRIS_B;
    crash_shake = 2;
    crash_hurts = hurled;
    sub = sub::HIT_AIR;
    return;
  }

  cue_effect(maker::WALL_DUST, 8);
  if (hurled) {
    crash_timer = kDashed;
    crash_shake = 2;
    crash_hurts = true;
    land_sound = sfx::WALL_DEBRIS_B;
    vy = -kDashRise;
    anim.set(Anim::WallCrash);
    sub = sub::HIT_DASHED;
  } else {
    crash_timer = kFeetOnWall;
    land_sound = sfx::STOMP_HARD_B;
    vx /= 2;
    vy = 0;
    anim.set(Anim::WallKick);
    sub = sub::HIT_WALL;
  }
}

// After the crash; true while he is still held by what he met.
bool Player::held_by_crash() {
  if (crash_timer > 0) --crash_timer;
  switch (sub) {
    case sub::HIT_DASHED:
      if (crash_timer > 0) return true;
      set_speed_x(kDashBack);  // away from the wall: he faces where the blow came from
      return false;
    case sub::HIT_CEILING: {
      decelerate_x(kDrag);
      const bool still = !(effect_clock & 3);
      if (crash_timer > 0) {
        if (contact.ceiling && still) cue_effect(maker::SPLASH, 1, 3, sensors::HEAD);
        return true;
      }
      const bool only_wall = (contact.wall_left || contact.wall_right) && !contact.ground && !contact.ceiling &&
                             !(contact.vram & 0xFF00);
      if (only_wall) {  // down the corner's wall
        vy = std::min(vy + kSlip, phys::MAX_FALL_SPEED);
        if (still) cue_effect(maker::SLIDE, 4);
        return true;
      }
      sub = sub::HIT_AIR;
      anim.set(Anim(int(Anim::HitAir) + (swing_roll & 0xFF) % 3));
      return true;
    }
    case sub::HIT_WALL:
      if (crash_timer > 0) return true;
      // Off the wall, falling, and his own master again.
      land_into_walk = apex_float_off = air_move_used = no_air_control = false;
      vx = -(vx / 2);
      vy = 0;
      anim.set(Anim::Fall);
      set_state(PlayerState::Jump, sub::JUMP_FALL);
      return true;
    default:
      return false;
  }
}

}  // namespace rq
