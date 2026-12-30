// Player movement: a model of the original's grounded, airborne, crouch,
// backdash and relic movement. Each frame runs in the original's order:
//
//   1. clear per-frame flags, count down timers
//   2. check button combos (Gravity Boots)
//   3. run the current state's logic, which reads LAST frame's collision flags
//   4. advance the animation timer
//   5. move, then resolve collision with sensor points
//
// Constants, sensors and the meaning of each sub-state are in player.h.
// All player character sprites and animations are allowed to be imported for the
//test purpose of this project
#include "requiem/player.h"
#include "requiem/game_tables.h"
#include "requiem/sfx_ids.h"
#include "requiem/status.h"
#include "requiem/subweapons.h"

#include <cstdlib>

namespace rq {
namespace {

int abs_fx(fx v) { return v < 0 ? -v : v; }
void add_pixels(fx& v, int px) { v += fx_from_int(px); }  // keeps the sub-pixel part
void clear_fraction(fx& v) { v &= ~(FX_ONE - 1); }

// --- built-in animation timing ----------------------------------------------
// Copies of the original's timing for the animations whose length changes
// what the player can do, used when the disc's animation data isn't loaded
// (for example in the tests). They match the data exactly. END stops on the
// last pose (timer -1), LOOP0 repeats, jump_to chains to another animation.
constexpr int END = 100000, LOOP0 = 100001, JUMP_BASE = 200000;
constexpr int jump_to(Anim a) { return JUMP_BASE + int(a); }

constexpr int kHold[]        = {255, LOOP0};  // anything not timed here
constexpr int kCrouchDown[]  = {2, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, END};
constexpr int kCrouchHold[]  = {255, END};
constexpr int kStandUp[]     = {1, 3, 3, 3, END};
constexpr int kCrouchTurn[]  = {4, 4, 4, 4, 4, 4, 4, jump_to(Anim::CrouchHold)};
constexpr int kHardLand[]    = {1, 1, 1, 1, 1, 1, 1, END};
constexpr int kDiveLand[]    = {2, 2, 2, 2, 16, 2, 2, 1, 1, END};
constexpr int kBackdash[]    = {2, 2, 3, 3, 3, jump_to(Anim::BackdashEnd)};
constexpr int kBackdashEnd[] = {4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, jump_to(Anim::StandIdle)};
constexpr int kCrunch[]      = {3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 4, 4, 5, 7, 5, 4, 4, 4, 4, 4, 4, 4, 4, 255, 255, END};
constexpr int kCrunchFall[]  = {5, 6, 6, END};
// Hit reactions. The original picks one of a few variants at random (they
// differ by a frame or two); we always use the first so runs stay repeatable.
constexpr int kHitGround[]   = {9, 2, 2, 3, 3, 3, 17, 3, 4, 4, END};
constexpr int kHitAir[]      = {48, END};
constexpr int kFall[]        = {8, 5, 5, 5, 65, END};  // also the end of an air hit
constexpr int kBatFireball[] = {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 4, END};
constexpr int kBatFly[]      = {1, 1, 1, 1, 1, 1, 1, 1, 1, 2, 2, 2, 2, 2, 2, 3, 3, 3, jump_to(Anim::BatFlapLoop)};
constexpr int kBatFlapLoop[] = {3, 4, 6, 6, 5, 4, 4, 3, 3, 3, LOOP0};
constexpr int kWolfTurn[]    = {3, 3, 1, 1, 3, 3, END};
constexpr int kWolfDown[]    = {2, 2, END};
constexpr int kWolfUp[]      = {2, 2, END};
constexpr int kWolfLand[]    = {4, 16, 4, END};
constexpr int kWolfCharge[]  = {2, 2, 2, 8, 2, 2, 2, 2, END};
constexpr int kWolfFall[]    = {4, 4, 4, 4, 4, 6, 6, END};  // the change into the wolf holds pose 4

const int* frames_of(Anim a) {
  switch (a) {
    case Anim::CrouchDown:  return kCrouchDown;
    case Anim::CrouchHold:  return kCrouchHold;
    case Anim::CrouchTurn:  return kCrouchTurn;
    case Anim::StandUp:     return kStandUp;
    case Anim::StuckRise:   return kStandUp;  // STAND-IN timing: without an end he would stay stuck under a low ceiling
    case Anim::HardLand:    return kHardLand;
    case Anim::DiveLand:    return kDiveLand;
    case Anim::Backdash:    return kBackdash;
    case Anim::BackdashEnd: return kBackdashEnd;
    case Anim::Crunch:      return kCrunch;
    case Anim::CrunchFall:  return kCrunchFall;
    case Anim::HitGround:   return kHitGround;
    case Anim::HitAir:      return kHitAir;
    case Anim::HitAirB: case Anim::HitAirC: case Anim::WallCrash:
    case Anim::HitThrown:   return kHitAir;  // STAND-IN timing without your disc's animations
    case Anim::Fall:        return kFall;
    case Anim::BatFireball: return kBatFireball;
    case Anim::BatFly:      return kBatFly;
    case Anim::BatFlapLoop: return kBatFlapLoop;
    case Anim::WolfTurn:    return kWolfTurn;
    case Anim::WolfCrouchDown: return kWolfDown;
    case Anim::WolfStandUp: return kWolfUp;
    case Anim::WolfLand:    return kWolfLand;
    case Anim::WolfCharge:  return kWolfCharge;
    case Anim::WolfFall:    return kWolfFall;
    default:                return kHold;
  }
}

// Shared-physics flags (which parts of the common per-state handler run).
enum : uint32_t {
  F_LAND          = 1u << 0,   // land if moving down onto ground
  F_FALL_OFF_EDGE = 1u << 2,   // start falling if there's no ground
  F_MOVE_DIR      = 1u << 3,   // turn around if the opposite direction is held
  F_JUMP          = 1u << 4,   // jump on press
  F_DOUBLE_JUMP   = 1u << 5,   // Leap Stone jump on press
  F_CROUCH        = 1u << 13,  // crouch while down is held
  F_GRAVITY       = 1u << 15,
  F_GRAVITY_APEX  = 1u << 16,  // gravity with the slow hang near the apex
  F_BACKDASH      = 1u << 18,
};
constexpr uint32_t GROUND_FLAGS = F_FALL_OFF_EDGE | F_MOVE_DIR | F_JUMP | F_CROUCH | F_BACKDASH;
constexpr uint32_t JUMP_FLAGS   = F_GRAVITY_APEX | F_DOUBLE_JUMP | F_MOVE_DIR | F_LAND;
constexpr uint32_t FALL_FLAGS   = F_GRAVITY | F_DOUBLE_JUMP | F_MOVE_DIR | F_LAND;
constexpr uint32_t CROUCH_FLAGS = F_FALL_OFF_EDGE | F_MOVE_DIR;

}  // namespace

void AnimTimer::tick() {
  if (data && data->has(anim)) {
    // The original's rules (its PlayAnimation): sub-sequences are already
    // expanded in the data, so a pose is just an index into the list.
    auto entry = [&](Anim a, int p) {
      const auto& list = data->anims[size_t(a)];
      return list[size_t(p < 0 ? 0 : (p >= int(list.size()) ? int(list.size()) - 1 : p))];
    };
    if (timer == -1) return;
    if (timer == 0) { timer = int16_t(entry(anim, pose).duration); return; }
    if (--timer != 0) return;
    ++pose;
    const PlayerAnimData::Entry e = entry(anim, pose);
    if (e.duration == 0) {                 // loop back to a pose
      pose = e.pose;
      timer = int16_t(entry(anim, pose).duration);
    } else if (e.duration == 0xFFFF) {     // stop on the last pose
      --pose;
      timer = -1;
    } else if (e.duration == 0xFFFE) {     // chain to another animation
      anim = Anim(e.pose & 0xFF);
      pose = e.pose >> 8;
      timer = data->has(anim) ? int16_t(entry(anim, pose).duration) : int16_t(0);
    } else {
      timer = int16_t(e.duration);
    }
    return;
  }

  if (timer == -1) return;
  const int* f = frames_of(anim);
  if (timer == 0) {
    timer = int16_t(f[pose]);
    return;
  }
  if (--timer != 0) return;
  ++pose;
  const int entry = f[pose];
  if (entry == END) {
    --pose;
    timer = -1;
  } else if (entry == LOOP0) {
    pose = 0;
    timer = int16_t(f[0]);
  } else if (entry >= JUMP_BASE) {
    anim = Anim(entry - JUMP_BASE);
    pose = 0;
    timer = int16_t(frames_of(anim)[0]);
  } else {
    timer = int16_t(entry);
  }
}

int AnimTimer::frame() const {
  if (!data || !data->has(anim)) return -1;
  const auto& list = data->anims[size_t(anim)];
  const int p = pose < 0 ? 0 : (pose >= int(list.size()) ? int(list.size()) - 1 : pose);
  const auto& e = list[size_t(p)];
  if (e.duration == 0 || e.duration >= 0xFFFE) return -1;
  return e.pose & 0x1FF;
}

int AnimTimer::hitbox() const {
  if (!data || !data->has(anim)) return -1;
  const auto& list = data->anims[size_t(anim)];
  const int p = pose < 0 ? 0 : (pose >= int(list.size()) ? int(list.size()) - 1 : pose);
  const auto& e = list[size_t(p)];
  if (e.duration == 0 || e.duration >= 0xFFFE) return -1;
  return (e.pose >> 9) & 0x7F;
}

const char* player_state_name(PlayerState s) {
  switch (s) {
    case PlayerState::Stand:    return "STAND";
    case PlayerState::Walk:     return "WALK";
    case PlayerState::Crouch:   return "CROUCH";
    case PlayerState::Fall:     return "FALL";
    case PlayerState::Jump:     return "JUMP";
    case PlayerState::HighJump: return "HIGHJUMP";
    case PlayerState::Hit:      return "HIT";
    case PlayerState::Bat:      return "BAT";
    case PlayerState::UnmorphBat: return "UNBAT";
    case PlayerState::Mist:     return "MIST";
    case PlayerState::UnmorphMist: return "UNMIST";
    case PlayerState::Wolf:     return "WOLF";
    case PlayerState::UnmorphWolf: return "UNWOLF";
    case PlayerState::Stuck: return "STUCK";
    case PlayerState::Robbed: return "ROBBED";
    case PlayerState::Grabbed: return "GRABBED";
    case PlayerState::Spell: return "SPELL";
    case PlayerState::SwordWarp: return "SWORD WARP";
    case PlayerState::Carried: return "CARRIED";
    case PlayerState::ArmorStand: return "ARMOR STAND";
    case PlayerState::ArmorWalk: return "ARMOR WALK";
    case PlayerState::ArmorJump: return "ARMOR JUMP";
    case PlayerState::ArmorHit: return "ARMOR HIT";
    case PlayerState::Dying: return "DYING";
    case PlayerState::Stone: return "STONE";
  }
  return "?";
}

void Player::spawn(const Room& room) {
  const PlayerAnimData* data = anim.data;
  const WeaponData* held_weapons = weapons;
  const int item = weapon_item;
  *this = Player{};
  anim.data = data;
  weapons = held_weapons;
  weapon_item = item;
  x = fx_from_int(room.spawn_tx * TILE_SIZE + TILE_SIZE / 2);
  y = fx_from_int((room.spawn_ty + 1) * TILE_SIZE - sensors::FEET);
}

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

int Player::check_move_direction(uint16_t held) {
  const bool right = held & BTN_RIGHT, left = held & BTN_LEFT;
  if (facing_left) {
    if (right) { facing_left = false; turned = true; return -1; }
    if (left) return 1;
  } else {
    if (right) return 1;
    if (left) { facing_left = true; turned = true; return -1; }
  }
  return 0;
}

void Player::decelerate_x(fx amount) {
  if (vx < 0) { vx += amount; if (vx > 0) vx = 0; }
  else        { vx -= amount; if (vx < 0) vx = 0; }
}

void Player::set_state(PlayerState s, int sub_state) {
  if (s != state) state_timer = 0;
  state = s;
  sub = sub_state;
}

// The original's table of standing animations, in pairs (normal, at a ledge).
constexpr Anim kStandAnims[10] = {
    Anim::StandIdle, Anim(0x05), Anim(0x0A), Anim(0x0B), Anim::StandAfterWalk, Anim::StandAfterRun,
    Anim::StandAfterLand, Anim::StandAfterLandAtLedge, Anim::StandIdle, Anim::StandAtLedge};

void Player::start_stand(fx keep_vx) {
  const PlayerState from = state;
  const Anim was = anim.anim;
  vx = keep_vx;
  vy = 0;
  set_state(PlayerState::Stand, sub::STAND);
  int pick = 8;
  if (from == PlayerState::Walk) pick = was == Anim::WalkStart ? 0 : 4;
  else if (from == PlayerState::UnmorphBat) pick = 4;
  else if (from == PlayerState::Jump || from == PlayerState::Fall) pick = abs_fx(vx) > FX(2.5) ? 4 : 6;
  anim.set(kStandAnims[pick + (contact.at_ledge ? 1 : 0)]);
}

// Something flies off him: `dx` is forward. Kept until the next update.
void Player::cue_effect(int maker, int kind, int dx, int dy) {
  if (size_t(effect_cues) >= effect_cue.size()) return;
  effect_cue[size_t(effect_cues++)] = {uint8_t(maker), uint8_t(kind), int8_t(facing_left ? -dx : dx), int8_t(dy)};
}

void Player::start_walk() {
  set_speed_x(phys::WALK_SPEED);
  vy = 0;
  cue_effect(maker::STEPS, 5);
  const PlayerState from = state;
  set_state(PlayerState::Walk, 0);
  anim.set(Anim::WalkStart);
  // Later starting poses exist only in the original's data (the built-in
  // stand-in has a single pose).
  const bool posed = anim.data && anim.data->has(Anim::WalkStart);
  if (posed && contact.at_ledge) anim.pose = 1;
  if (posed && from == PlayerState::Crouch) anim.pose = 4;
}

void Player::start_jump(uint16_t held, PlayerState frame_start) {
  if (low_ceiling) {
    // No room to jump: the original turns it into a fall (which lands at
    // once). TODO(verify): the fall's own speeds (func_8010E7AC).
    set_state(PlayerState::Fall, 0);
    anim.set(Anim::Fall);
    vy = 0;
    air_move_used = false;
    no_air_control = false;
    return;
  }
  if (check_move_direction(held)) set_speed_x(phys::JUMP_AIR_SPEED);
  else vx = 0;
  land_into_walk = frame_start == PlayerState::Walk;
  apex_float_off = false;
  air_move_used = false;
  no_air_control = false;
  vy = -phys::JUMP_VELOCITY;
  set_state(PlayerState::Jump, sub::JUMP_RISE);
  anim.set(vx != 0 ? Anim::JumpMoving : Anim::JumpStraight);
}

void Player::start_ledge_fall() {
  if (state != PlayerState::Walk) anim.set(Anim::Fall);  // walking off keeps the walk going
  set_state(PlayerState::Fall, 0);
  vx = 0;
  vy = phys::LEDGE_DROP_SPEED;
  ledge_jump_timer = prev_contact.ground ? phys::LEDGE_JUMP_FRAMES : 0;
  land_into_walk = true;
  apex_float_off = false;
  air_move_used = false;
  no_air_control = false;
}

void Player::start_crouch(int sub_state, fx keep_vx) {
  vx = keep_vx;
  vy = 0;
  set_state(PlayerState::Crouch, sub_state);
  switch (sub_state) {
    case sub::CROUCH_HOLD:       anim.set(Anim::CrouchHold); break;
    case sub::CROUCH_DOWN:       anim.set(Anim::CrouchDown); break;
    case sub::CROUCH_DIVE_LAND:  anim.set(Anim::DiveLand); break;
    case sub::CROUCH_HARD_LAND:  anim.set(Anim::HardLand); break;
    default:                     anim.set(Anim::CrouchHold); break;
  }
}

// An attack, a throw or a guard begun as he rises from a crouch finds him on
// his feet, unless a low ceiling keeps him down. (Begun crouching, it would
// put him back down each time.) So does one begun in the frame before, with
// Down let go. (`stays_down`: held; a data swing swaps to standing by itself.)
bool Player::finish_rising(bool stays_down) {
  if (state != PlayerState::Crouch || low_ceiling) return false;
  if (sub != sub::CROUCH_STAND_UP && (sub != sub::CROUCH_HOLD || stays_down)) return false;
  start_stand(vx);
  return true;
}

void Player::start_backdash() {
  set_state(PlayerState::Stand, sub::BACKDASH);
  set_speed_x(-phys::BACKDASH_SPEED);
  vy = 0;
  anim.set(Anim::Backdash);
  cue_effect(maker::BURST);
  sound = sfx::SCRAPE_C;  // (his double's is silent)
}

// The second jump keeps the current state (a double jump out of a ledge drop
// stays a "fall", with fall steering), and turns off the apex hang.
void Player::start_double_jump() {
  air_move_used = true;
  apex_float_off = true;
  anim.set(Anim::DoubleJump);
  sub = 0;
  vy = -phys::DOUBLE_JUMP_VELOCITY;
}

void Player::start_high_jump(uint16_t held) {
  if (check_move_direction(held)) set_speed_x(phys::HIGH_JUMP_SPEED);
  else vx = 0;
  if (state == PlayerState::Jump) {
    air_move_used = true;
  } else {
    land_into_walk = apex_float_off = air_move_used = false;
  }
  set_state(PlayerState::HighJump, sub::HJ_LAUNCH);
  vy = -phys::HIGH_JUMP_VELOCITY;
  anim.set(Anim::HighJump);
  high_jump_timer = 0;
}

void Player::land() {
  // The landing's footfall (func_8010FDF8): a hard stomp from a fast fall
  // or a running landing, otherwise a soft one.
  const bool heavy = vy > phys::HARD_LANDING || (!swing.active && !land_into_walk && abs_fx(vx) > FX(2));
  land_sound = heavy ? sfx::STOMP_HARD_B : sfx::STOMP_SOFT_B;
  if (heavy) cue_effect(maker::BURST);  // the hard one raises dust
  if (vy > phys::HARD_LANDING) {
    if (sub == sub::JUMP_DIVE_KICK || state == PlayerState::Jump)
      start_crouch(sub::CROUCH_DIVE_LAND, vx / 2);  // keeps half the speed (C-style truncation)
    else
      start_crouch(sub::CROUCH_HARD_LAND, 0);
  } else if (land_into_walk) {
    start_walk();
  } else if (abs_fx(vx) > phys::KEEP_SLIDE_SPEED) {
    start_stand(vx);
  } else {
    start_stand(0);
  }
}

// The handler every state shares. Returns true if it changed state.
bool Player::physics(uint32_t flags, uint16_t held, uint16_t pressed, const Relics& relics, PlayerState start) {
  // The original turns here only while no attack is running (unk46 == 0).
  if ((flags & F_MOVE_DIR) && !(swing.active && swing.data)) check_move_direction(held);

  fx g = 0;
  if (flags & F_GRAVITY) g = phys::GRAVITY;
  if (flags & F_GRAVITY_APEX) {
    const bool hang = vy < phys::APEX_HIGH && vy > phys::APEX_LOW && !apex_float_off && (held & BTN_JUMP);
    g = hang ? phys::GRAVITY_APEX : phys::GRAVITY;
  }
  if (water_depth >= phys::WATER_LIGHT_DEPTH) g /= 4;  // lighter in deep water
  vy += g;
  if (vy > phys::MAX_FALL_SPEED) vy = phys::MAX_FALL_SPEED;

  if (vy >= 0 && (flags & F_LAND) && contact.ground) { land(); return true; }
  if ((flags & F_FALL_OFF_EDGE) && !contact.ground) { start_ledge_fall(); return true; }
  if ((flags & F_JUMP) && (pressed & BTN_JUMP)) { start_jump(held, start); return true; }
  if ((flags & F_DOUBLE_JUMP) && relics.leap_stone && (pressed & BTN_JUMP) && !air_move_used) {
    start_double_jump();
    return true;
  }
  if ((flags & F_CROUCH) && (held & BTN_DOWN)) { start_crouch(sub::CROUCH_DOWN, 0); return true; }
  if ((flags & F_BACKDASH) && anim.anim != Anim::Backdash && (pressed & BTN_BACKDASH)) {
    start_backdash();
    return true;
  }
  return false;
}

// Gravity Boots: down (with nothing else held the frame before), up, then
// jump, each within 16 frames, while crouching or during a second jump.
bool Player::check_gravity_boots(uint16_t held, uint16_t pressed, const Relics& relics) {
  // The Gravity Boots take down, up, jump. combo_stage counts the parts done
  // so far and combo_timer is what is left of the window for the next part.
  // Down only counts from a standstill of the buttons.
  auto next_part = [this](int done) { combo_stage = done; combo_timer = phys::COMBO_WINDOW; };
  auto window_closed = [this] {
    if (combo_timer != 0 && --combo_timer == 0) combo_stage = 0;
    return combo_stage == 0;
  };
  if (combo_stage == 0) {
    if ((pressed & BTN_DOWN) && prev_held == 0) next_part(1);
    return false;
  }
  if (combo_stage == 1) {
    if (pressed & BTN_UP) next_part(2);
    else window_closed();
    return false;
  }
  if (combo_stage != 2 || window_closed()) return false;  // the jump must come before the window shuts
  const bool can_launch = state == PlayerState::Crouch || (state == PlayerState::Jump && air_move_used);
  if (!relics.gravity_boots || !(pressed & BTN_JUMP) || !can_launch) return false;
  if (purse.left <= 4) return false;  // the Gravity Boots cost 4 MP and won't take the last point
  purse.left -= 4;
  start_high_jump(held);
  combo_stage = 0;
  return true;
}

// ---------------------------------------------------------------------------
// States
// ---------------------------------------------------------------------------

void Player::step_stand(uint16_t held, uint16_t pressed, const Relics& r, PlayerState start) {
  decelerate_x(swing_drag());
  // A dash carries on over an edge until its fifth pose (step_swing_kind).
  const bool dashing = swing_drag() != phys::GROUND_DECEL;
  if (physics(dashing ? GROUND_FLAGS & ~F_FALL_OFF_EDGE : GROUND_FLAGS, held, pressed, r, start)) return;
  raise_dash_dust();

  int local = 3;  // 1: may start walking, 2: may press up, 4: return to plain standing
  if (sub == sub::BACKDASH) {
    local = 0;
    if (anim.pose >= 4 || anim.anim == Anim::BackdashEnd) local = 1;
    if (anim.pose >= 7 || anim.timer < 0) local = 7;
  } else if (sub == sub::STAND_PRESS_UP) {
    // Holding up (the original's Player_Stand_PressUp: what the save coffin
    // and the like wait for); letting go goes back to plain standing. At a
    // chair, he sits down instead.
    local = 1;
    if (chair) sit();
    else if (!(held & BTN_UP)) local = 5;
  } else if (sub == sub::CHAIR_SIT) {
    // Sitting until he moves. Leaning back, he nods off after 6144 frames,
    // then every 512.
    if (anim.anim == Anim::ChairLean && --chair_sleep == 0) {
      nodded = true;
      chair_sleep = 0x200;
    }
    local = 1;
  }
  if (local & 4) start_stand(0);
  if ((local & 1) && check_move_direction(held)) { start_walk(); return; }
  if ((local & 2) && (held & BTN_UP) && state == PlayerState::Stand && sub == sub::STAND) {
    sub = sub::STAND_PRESS_UP;
    anim.set(contact.at_ledge ? Anim::LookUpAtLedge : Anim::LookUp);
    if (chair) sit();
  }
}

// Down into the chair he stands at, facing the way it says.
void Player::sit() {
  anim.set(chair <= 2 ? Anim::ChairLean : Anim::ChairUpright);
  facing_left = chair == 2 || chair >= 4;
  sub = sub::CHAIR_SIT;
  chair_sleep = 0x1800;
}

// The rising pose held at the ceiling's level, as in the stuck step: pose 0
// at level 1 and, once the pose has got that far, 1, 2 or 3 at levels 2-4.
// True when held.
bool Player::hold_under_ceiling() {
  const int level = low_ceiling;
  const bool hold = level == 1 || (level == 2 && anim.pose > 0) || (level == 3 && anim.pose >= 2) ||
                    (level == 4 && anim.pose >= 3);
  if (hold) {
    anim.pose = level - 1;
    anim.timer = 3;
  }
  return hold;
}

void Player::step_walk(uint16_t held, uint16_t pressed, const Relics& r, PlayerState start) {
  if (physics(GROUND_FLAGS, held, pressed, r, start)) return;
  set_speed_x(phys::WALK_SPEED);
  if (check_move_direction(held) == 0) start_stand(0);  // walking stops dead
}

void Player::step_crouch(uint16_t held, uint16_t pressed, const Relics& r, PlayerState start) {
  if (pressed & BTN_JUMP) {
    if ((held & BTN_DOWN) && contact.on_platform) {  // down + jump on a thin floor: drop through
      drop_through_timer = phys::DROP_THROUGH_FRAMES;
      return;
    }
    if (!low_ceiling) {  // under a low ceiling the jump button does nothing here
      start_jump(held, start);
      return;
    }
  }
  if (physics(CROUCH_FLAGS, held, pressed, r, start)) return;
  decelerate_x(phys::GROUND_DECEL);

  int local = 0;  // 1: may walk, 2: may turn, 4: may stand up, 0x20: settle into crouch
  switch (sub) {
    case sub::CROUCH_HOLD:
      local = 6;
      break;
    case sub::CROUCH_DOWN:
      if (!(held & BTN_DOWN)) {
        local = 1;
        if (anim.pose >= 4) {  // far enough down: stand back up from partway
          anim.set(Anim::StandUp);
          anim.pose = 2;
          sub = sub::CROUCH_STAND_UP;
          return;
        }
      } else if (anim.timer < 0) {
        local = 0x20;
      }
      break;
    case sub::CROUCH_STAND_UP:
      local = 1;
      if (held & BTN_DOWN) start_crouch(sub::CROUCH_HOLD, vx);
      else if (low_ceiling) hold_under_ceiling();  // rises only as far as the ceiling lets him
      else if (anim.timer < 0) start_stand(0);
      break;
    case sub::CROUCH_DIVE_LAND:
    case sub::CROUCH_HARD_LAND:
      if (anim.timer < 0) local = 0x20;
      break;
    case sub::CROUCH_SQUEEZE:
      // Shuffling along under the ceiling (from being stuck, or a tap of a
      // direction in a very low gap): back to the crouch once the rising
      // pose meets the ceiling's level or plays out.
      if (low_ceiling == anim.pose || anim.timer < 0) start_crouch(sub::CROUCH_HOLD, 0);
      return;
  }

  if (local & 0x20) start_crouch(sub::CROUCH_HOLD, 0);
  if ((local & 2) && turned) { anim.set(Anim::CrouchTurn); sub = sub::CROUCH_HOLD; }
  if ((local & 4) && !(held & BTN_DOWN)) { anim.set(Anim::StandUp); sub = sub::CROUCH_STAND_UP; }
  if (local & 1) {
    if (low_ceiling == 1 || low_ceiling == 2) {
      // Too low to walk: a tapped direction shuffles him along instead.
      if ((pressed & (BTN_LEFT | BTN_RIGHT)) && check_move_direction(held)) {
        sub = sub::CROUCH_SQUEEZE;
        anim.set(Anim::StuckRise);
        set_speed_x(phys::SQUEEZE_SPEED);
      }
    } else if (check_move_direction(held)) {
      start_walk();
    }
  }
}

void Player::step_jump(uint16_t held, uint16_t pressed, const Relics& r, PlayerState start) {
  decelerate_x(phys::AIR_DECEL);
  if (vy < -phys::JUMP_CUT_SPEED) {
    if (!(held & BTN_JUMP)) vy = -phys::JUMP_CUT_SPEED;
    if (contact.ceiling) {
      vy = -phys::CEILING_BOUNCE;
      apex_float_off = true;
    }
  }
  if (physics(JUMP_FLAGS, held, pressed, r, start)) return;

  int dir = 0;
  if ((sub == sub::JUMP_RISE || sub == sub::JUMP_FALL) && swing.active && swing.data) {
    // PlayerStepJump's attack sub-steps: no turning round and no dive kick;
    // a held direction sets the full air speed, so the swing doesn't slow
    // him (with none held, the usual air slowdown above).
    if (held & BTN_LEFT) vx = -phys::JUMP_AIR_SPEED;
    if (held & BTN_RIGHT) vx = phys::JUMP_AIR_SPEED;
    if (sub == sub::JUMP_RISE && vy > 0) sub = sub::JUMP_FALL;
  } else if (sub == sub::JUMP_RISE || sub == sub::JUMP_FALL) {
    dir = check_move_direction(held);
    if (dir != 0) set_speed_x(phys::JUMP_AIR_SPEED);
    if (dir <= 0) land_into_walk = false;
    if (sub == sub::JUMP_RISE) {
      const bool swinging = swing.active && swing.data;  // the swing's animation plays on
      if (swinging) {
      } else if (dir != 0) {
        if (anim.anim == Anim::JumpStraight || anim.anim == Anim::JumpStraightTurn) anim.set(Anim::JumpMovingTurn);
      } else if (anim.anim == Anim::JumpMoving || anim.anim == Anim::JumpMovingTurn) {
        anim.set(Anim::JumpStraightTurn);
      }
      if (vy > 0) {
        if (anim.anim != Anim::JumpFall && !swinging) anim.set(Anim::JumpFall);
        sub = sub::JUMP_FALL;
      }
    }

    // Dive kick: down + jump, only during a second jump.
    if (air_move_used && (held & BTN_DOWN) && (pressed & BTN_JUMP)) {
      sub = sub::JUMP_DIVE_KICK;
      vy = phys::DIVE_KICK_FALL;
      if (dir != 0) set_speed_x(phys::DIVE_KICK_SPEED);
    }
  }
  if (no_air_control) vx = 0;
}

void Player::step_fall(uint16_t held, uint16_t pressed, const Relics& r, PlayerState start) {
  if (ledge_jump_timer && (pressed & BTN_JUMP)) { start_jump(held, start); return; }
  // Walking off a ledge carries the walk into the fall (the original's
  // func_8010E7AC leaves the animation alone when coming from a walk), so a
  // small step down stays a walk. Once the late-jump window has closed he is
  // really falling: the falling pose, and a landing that plays the landing
  // animation instead of walking straight on.
  // TODO(verify): when the original switches; its fall step wasn't found.
  // (Not over a swing begun meanwhile: that goes on to its end.)
  if (anim.anim != Anim::Fall && !ledge_jump_timer && land_into_walk) {
    if (!swing.active) anim.set(Anim::Fall);
    land_into_walk = false;
  }
  if (physics(FALL_FLAGS, held, pressed, r, start)) return;
  decelerate_x(phys::AIR_DECEL);
  if (check_move_direction(held)) set_speed_x(phys::FALL_AIR_SPEED);
}

// Gravity Boots: a fixed-speed launch with no gravity, then a quick slowdown.
// Hitting a ceiling after the first few frames pins the player there
// ("crunch") until 56 frames have passed in total.
void Player::step_high_jump() {
  const int t = ++high_jump_timer;
  // Running into a ceiling on the way up. While still launching: after the
  // first 4 frames hard enough to crunch against it (drawn upside down),
  // sooner just a bump. While slowing it simply sticks there.
  const bool rising = sub == sub::HJ_LAUNCH || sub == sub::HJ_SLOWING;
  if (rising && contact.ceiling) {
    cue_effect(maker::SPLASH, 1, 3, sensors::HEAD);
    if (sub == sub::HJ_LAUNCH && t <= 4) {
      sub = sub::HJ_LOW_HIT;
    } else {
      if (sub == sub::HJ_LAUNCH) {
        facing_left = !facing_left;
        anim.set(Anim::Crunch);
      }
      sub = sub::HJ_CRUNCH;
    }
    return;
  }
  if (sub == sub::HJ_SLOWING) vy += phys::HIGH_JUMP_DECEL;
  if (sub == sub::HJ_CRUNCH_FALL) vy += phys::CRUNCH_FALL_ACCEL;
  // The launch lasts 28 frames; the crunch holds until frame 56, then drops
  // (turned back the right way up).
  if (sub == sub::HJ_LAUNCH && t > 28) {
    sub = sub::HJ_SLOWING;
    vy = -phys::HIGH_JUMP_SLOW;
    anim.set(Anim::JumpFall);
    return;
  }
  if (sub == sub::HJ_CRUNCH && t > 56) {
    anim.set(Anim::CrunchFall);
    facing_left = !facing_left;
    sub = sub::HJ_CRUNCH_FALL;
    return;
  }
  // Back to an ordinary fall: once slowed enough, 20 frames after a bump,
  // or when the crunch's falling pose has played out.
  const bool crunch_over = sub == sub::HJ_CRUNCH_FALL && anim.timer < 0;
  const bool over = crunch_over || (sub == sub::HJ_SLOWING && vy > phys::HIGH_JUMP_EXIT) ||
                    (sub == sub::HJ_LOW_HIT && t > 20);
  if (!over) return;
  if (crunch_over) anim.set(Anim::Fall);
  set_state(PlayerState::Jump, sub::JUMP_FALL);
}

// ---------------------------------------------------------------------------
// Getting hit (a normal hit, the kind most enemies and hazards deal)
// ---------------------------------------------------------------------------

void Player::hit(bool from_right, int kind) {
  if (invincible_timer > 0 || hit_pending || state == PlayerState::Hit || state == PlayerState::ArmorHit ||
      state == PlayerState::Dying || death_pending) return;
  hit_pending = true;
  hit_from_right = kind == 17 ? false : kind == 18 ? true : from_right;
  hit_kind = kind;
}

bool Player::slowed_by_water() const {
  return water_depth >= phys::WATER_SLOW_DEPTH || (state == PlayerState::Wolf && water_depth >= phys::WATER_SLOW_DEPTH_WOLF);
}

// The reaction depends on what the player was doing: standing or walking
// staggers backwards on the ground, crouching staggers in a crouch, anything
// else is knocked up and away.
void Player::start_hit() {
  hit_pending = false;
  invincible_timer = phys::INVINCIBLE_AFTER_HIT;
  state_when_hit = state;
  if (armored()) { start_armor_hit(); return; }
  land_into_walk = apex_float_off = air_move_used = no_air_control = false;
  // A hit in bat, wolf or mist form (or while changing back) ends the form at
  // once: the knockback is Alucard's own, knocked up and away (the default
  // case below), and the sensors return to his with the Hit state.
  stuck = false;
  hit_landing = false;
  transform_stage = 0;
  bat_drift = 0;
  mist_grown = false;
  wolf_body.reset();
  const fx away = hit_from_right ? -1 : 1;  // knocked away from the source
  set_state(PlayerState::Hit, sub::HIT_START);
  const bool crouching = state_when_hit == PlayerState::Crouch;
  const bool grounded = state_when_hit == PlayerState::Stand || state_when_hit == PlayerState::Walk;
  const bool flung = hit_kind == 4 || hit_kind == 5, tossed = hit_kind >= 16;
  if (flung) {
    // A big hit: flung away level, facing where it came from, until he
    // crashes into something (player_flung.cpp).
    y -= 1;
    vy = low_ceiling ? 0 : -phys::HIT_FLING_RISE;
    vx = away * phys::HIT_FLING_KNOCKBACK;
    facing_left = !hit_from_right;
    crash_timer = 0;
    edge_met = false;
    sub = hit_kind == 5 ? sub::HIT_HURLED : sub::HIT_FLUNG;
    anim.set(Anim::HitAir);
  } else if (crouching && !tossed) {
    vy = 0;
    cue_effect(maker::BURST);
    vx = away * phys::HIT_GROUND_KNOCKBACK;
    sub = sub::HIT_CROUCH;
    anim.set(Anim::DiveLand);
  } else if (hit_kind == 3 || hit_kind == 7 || tossed) {
    // Thrown up and back (1 px/frame less up from a jump or a fall).
    const bool airborne = state_when_hit == PlayerState::Jump || state_when_hit == PlayerState::Fall;
    vy = -phys::HIT_THROW_RISE + (airborne ? FX(1) : 0);
    vx = away * phys::HIT_THROW_KNOCKBACK;
    sub = sub::HIT_AIR;
    anim.set(Anim::HitThrown);
  } else if (grounded) {
    vy = 0;
    cue_effect(maker::BURST, 6);
    vx = away * phys::HIT_GROUND_KNOCKBACK;
    sub = sub::HIT_GROUND;
    anim.set(Anim::HitGround);
  } else {
    vy = -phys::HIT_AIR_RISE;
    vx = away * phys::HIT_AIR_KNOCKBACK;
    sub = sub::HIT_AIR;
    anim.set(Anim::HitAir);
  }
}

void Player::step_hit(uint16_t held, const Room& room) {
  (void)held;
  if (flung()) { step_flung(room); return; }
  if (held_by_crash()) return;
  switch (sub) {
    case sub::HIT_DASHED:
    case sub::HIT_AIR: {
      // Knockback arc: half gravity near the top, capped against ceilings,
      // and landing always goes into the landing crouch, keeping its speed.
      const bool near_top = vy < phys::APEX_HIGH && vy > phys::APEX_LOW;
      vy += (near_top ? phys::HIT_GRAVITY_APEX : phys::GRAVITY) / (water_depth >= phys::WATER_LIGHT_DEPTH ? 4 : 1);
      if (vy > phys::MAX_FALL_SPEED) vy = phys::MAX_FALL_SPEED;
      if (contact.ceiling && vy < -phys::JUMP_CUT_SPEED) vy = -phys::JUMP_CUT_SPEED;
      // (The original's movement flag 0x20000: its crouch routine, mode 3.)
      // However gently he comes down from a blow, it is a hard landing, stomp and dust.
      if (vy >= 0 && contact.ground) {
        land_sound = sfx::STOMP_HARD_B;
        cue_effect(maker::BURST);
        start_crouch(sub::CROUCH_DIVE_LAND, vx);
        hit_landing = true;
        return;
      }
      if ((anim.anim == Anim::HitAir || anim.anim == Anim::HitAirB || anim.anim == Anim::HitAirC || anim.anim == Anim::HitThrown) &&
          anim.timer < 0) {
        anim.set(Anim::HitAirEnd);
        facing_left = !facing_left;  // tumbles round to face the other way
      }
      break;
    }
    case sub::HIT_GROUND:
    case sub::HIT_CROUCH:
      decelerate_x(phys::GROUND_DECEL);
      if (!contact.ground) start_ledge_fall();
      if (anim.timer < 0) {
        if (sub == sub::HIT_GROUND) start_stand(0);
        else { start_crouch(sub::CROUCH_HOLD, vx); hit_landing = true; }
      }
      break;
  }
}

// ---------------------------------------------------------------------------
// Bat form
// ---------------------------------------------------------------------------

bool Player::afford_form(uint16_t form, const Relics& relics, bool drain) {
  int toll = 1;
  uint32_t every = 60;
  if (form == BTN_WOLF) every = 120;
  if (form == BTN_MIST) {
    toll = relics.power_of_mist ? 2 : 10;
    every = relics.power_of_mist ? 30 : 8;
  }
  if (purse.left <= toll) return false;
  if (drain && purse.clock % every == 0) purse.left -= toll;
  return true;
}

bool Player::try_transform(uint16_t pressed, const Relics& relics) {
  if (transform_lockout) return false;
  const bool human = state == PlayerState::Stand || state == PlayerState::Walk || state == PlayerState::Crouch ||
                     state == PlayerState::Fall || state == PlayerState::Jump || state == PlayerState::HighJump;
  // Mist is checked first. In deep water (D_8009744C) neither mist nor bat
  // can be taken, and the wolf only with the Holy Symbol.
  if (deep_water) pressed &= uint16_t(~(BTN_MIST | BTN_BAT));
  if (deep_water && !relics.holy_symbol) pressed &= uint16_t(~BTN_WOLF);
  for (const uint16_t form : {uint16_t(BTN_MIST), uint16_t(BTN_BAT), uint16_t(BTN_WOLF)})
    if ((pressed & form) && !afford_form(form, relics, false)) pressed &= uint16_t(~form);
  if ((pressed & BTN_MIST) && relics.form_of_mist &&
      (human || (state == PlayerState::Bat && sub != sub::BAT_ENTER) ||
       (state == PlayerState::Wolf && sub != sub::WOLF_START && sub != sub::WOLF_ENTER))) {
    set_state(PlayerState::Mist, sub::MIST_START);
    anim.set(Anim::FormChange);
    return true;
  }
  const bool wolf_ok = state == PlayerState::Wolf && sub != sub::WOLF_START && sub != sub::WOLF_ENTER;
  if ((pressed & BTN_BAT) && relics.soul_of_bat && (human || state == PlayerState::Mist || wolf_ok)) {
    // falls through to the bat setup below
  } else if ((pressed & BTN_WOLF) && relics.soul_of_wolf &&
             (human || state == PlayerState::Mist || (state == PlayerState::Bat && sub != sub::BAT_ENTER))) {
    set_state(PlayerState::Wolf, sub::WOLF_START);
    anim.set(Anim::FormChange);
    return true;
  } else {
    return false;
  }
  if (state == PlayerState::Crouch) bat_drift = 12;
  set_state(PlayerState::Bat, sub::BAT_ENTER);
  anim.set(Anim::BatFly);
  transform_stage = 0;
  smash_stage = 0;
  return true;
}

// Wing smash input: with jump held, roll the d-pad up, up-back, back,
// down-back, down, down-forward, forward (each within 20 frames), then let go
// of jump. Exact d-pad matches only, as in the original.
bool Player::check_wing_smash_input(uint16_t held) {
  const uint16_t dirs = held & (BTN_UP | BTN_DOWN | BTN_LEFT | BTN_RIGHT);
  const uint16_t fwd = facing_left ? BTN_LEFT : BTN_RIGHT;
  const uint16_t back = facing_left ? BTN_RIGHT : BTN_LEFT;
  const uint16_t seq[7] = {BTN_UP, uint16_t(back | BTN_UP), back, uint16_t(back | BTN_DOWN), BTN_DOWN,
                           uint16_t(BTN_DOWN | fwd), fwd};
  if (smash_stage < 7 && dirs == seq[smash_stage]) {
    ++smash_stage;
    smash_input_timer = bat::SMASH_INPUT_WINDOW;
  } else if (--smash_input_timer == 0) {
    smash_stage = 0;
  }
  if (!(held & BTN_JUMP) && smash_stage != 7) smash_stage = 0;
  return smash_stage == 7;
}

namespace {
void decel(fx& v, fx amount) {
  if (v < 0) { v += amount; if (v > 0) v = 0; }
  else       { v -= amount; if (v < 0) v = 0; }
}
}  // namespace

void Player::step_bat(uint16_t held, uint16_t pressed, const Relics& relics) {
  // Turning back (R1 again), at any time after the bat has formed.
  auto finish = [&]() {
    set_state(PlayerState::UnmorphBat, sub::UNBAT_GROW);
    anim.set(Anim::FormChange);
    transform_stage = 0;
    stuck = false;
    vy >>= 1;
  };
  if (sub != sub::BAT_ENTER && ((pressed & BTN_BAT) || deep_water || !afford_form(BTN_BAT, relics, true))) {
    finish();
    return;
  }

  uint16_t dirs = held & (BTN_UP | BTN_DOWN | BTN_LEFT | BTN_RIGHT);
  const bool jump_held = held & BTN_JUMP;

  // Specials, checked in the original's order: wing smash, sonar, fireball.
  if (sub != sub::BAT_SMASH) {
    const bool flying = sub == sub::BAT_HOVER || sub == sub::BAT_FLY;
    // The Doppelganger's bat charges at a press of attack (his CheckWingSmashInput).
    const bool smash = smash_on_attack ? (pressed & BTN_ATTACK) != 0
                                       : check_wing_smash_input(held) && !jump_held && relics.wing_smash;
    if (smash && sub != sub::BAT_ENTER && spend_mp(purse.wing_smash)) {
      set_speed_x(bat::SMASH_SPEED);
      sub = sub::BAT_SMASH;
      purse.smashed = true;
      smash_timer = bat::SMASH_FRAMES;
    } else if ((pressed & BTN_BACKDASH) && flying && relics.echo_of_bat) {
      sent_sonar = true;  // purely a visual wave; it doesn't change movement
    } else if ((pressed & BTN_ATTACK) && flying && relics.fire_of_bat && fireball_ready) {
      // CastSpell(9): the MP is spent now; the fireball leaves when the
      // pose has played out (below).
      anim.set(Anim::BatFireball);
      sub = sub::BAT_FIRE;
      cast_fireball = true;
    }
  }

  switch (sub) {
    case sub::BAT_ENTER:
      if (transform_stage == 0) { transform_stage = 1; transform_wait = bat::ENTER_STAGE_FRAMES; }
      decel(vx, bat::ENTER_DECEL);
      decel(vy, bat::ENTER_DECEL);
      if (vy > bat::ENTER_MAX_VY) vy = bat::ENTER_MAX_VY;
      if (vy < -bat::ENTER_MAX_VY) vy = -bat::ENTER_MAX_VY;
      if (transform_stage < 3) {
        if (--transform_wait == 0) { ++transform_stage; transform_wait = bat::ENTER_STAGE_FRAMES; }
        return;
      }
      check_move_direction(held);
      sub = sub::BAT_HOVER;
      break;

    case sub::BAT_HOVER:
      if (!dirs || jump_held) {
        decel(vx, bat::HOVER_DECEL);
        decel(vy, bat::HOVER_DECEL);
        break;
      }
      sub = sub::BAT_FLY;
      [[fallthrough]];
    case sub::BAT_FLY: {
      if (jump_held) dirs = 0;
      auto toward = [](fx& v, fx target, fx d) {  // speed up to target at once, slow down gradually
        if (target > 0 ? v > target : v < target) decel(v, d);
        else v = target;
      };
      switch (dirs) {
        case BTN_UP:    toward(vy, -bat::STRAIGHT, bat::HOVER_DECEL); decel(vx, bat::HOVER_DECEL); break;
        case BTN_DOWN:  toward(vy, bat::STRAIGHT, bat::HOVER_DECEL);  decel(vx, bat::HOVER_DECEL); break;
        case BTN_RIGHT: facing_left = false; toward(vx, bat::STRAIGHT, bat::HOVER_DECEL); decel(vy, bat::HOVER_DECEL); break;
        case BTN_LEFT:  facing_left = true;  toward(vx, -bat::STRAIGHT, bat::HOVER_DECEL); decel(vy, bat::HOVER_DECEL); break;
        case BTN_RIGHT | BTN_UP:
          facing_left = false;
          toward(vx, bat::DIAGONAL, bat::DIAGONAL_DECEL); toward(vy, -bat::DIAGONAL, bat::DIAGONAL_DECEL); break;
        case BTN_LEFT | BTN_UP:
          facing_left = true;
          toward(vx, -bat::DIAGONAL, bat::DIAGONAL_DECEL); toward(vy, -bat::DIAGONAL, bat::DIAGONAL_DECEL); break;
        case BTN_RIGHT | BTN_DOWN:
          facing_left = false;
          toward(vx, bat::DIAGONAL, bat::DIAGONAL_DECEL); toward(vy, bat::DIAGONAL_DOWN, bat::DIAGONAL_DECEL); break;
        case BTN_LEFT | BTN_DOWN:
          facing_left = true;
          toward(vx, -bat::DIAGONAL, bat::DIAGONAL_DECEL); toward(vy, bat::DIAGONAL_DOWN, bat::DIAGONAL_DECEL); break;
        default:
          sub = sub::BAT_HOVER;
          break;
      }
      break;
    }

    case sub::BAT_FIRE:
      decel(vx, bat::FIRE_DECEL_X);
      decel(vy, bat::FIRE_DECEL_Y);
      if (anim.timer < 0) {
        fired_fireball = true;
        set_speed_x(-bat::FIRE_RECOIL);
        anim.set(Anim::BatRecoil);
        sub = sub::BAT_FIRE_RECOVER;
      }
      break;

    case sub::BAT_FIRE_RECOVER:
      decel(vx, bat::FIRE_DECEL_X);
      decel(vy, bat::FIRE_DECEL_Y);
      if (anim.anim == Anim::BatFlapLoop && anim.pose == bat::FIRE_RECOVER_POSE) {
        sub = sub::BAT_HOVER;
        anim.set(Anim::BatFly);
      }
      break;

    case sub::BAT_SMASH: {
      const bool hit_wall = facing_left ? contact.wall_left : contact.wall_right;
      if (hit_wall || --smash_timer == 0) {
        finish();
        if (hit_wall) { vx = 0; land_sound = sfx::WALL_DEBRIS_B; crash_shake = 2; cue_effect(maker::SPLASH, 9); }
        input_lock_timer = 32;  // the original takes the controls away briefly
        return;
      }
      if (effect_clock % 3 == 0) {
        cue_effect(maker::SMASH_SHAPE);
        if (contact.ground) cue_effect(maker::PUFF, 9);
        if (contact.ceiling) cue_effect(maker::SPLASH, 1, 3, -8);
      }
      if (dirs & BTN_UP) vy -= bat::SMASH_STEER;
      if (dirs & BTN_DOWN) vy += bat::SMASH_STEER;
      if (!(dirs & (BTN_UP | BTN_DOWN))) decel(vy, bat::SMASH_STEER);
      // Follow sloped ceilings and floors: dive along a ceiling that slopes
      // down ahead, climb a floor that slopes up ahead.
      const uint32_t v = contact.vram;
      if ((v & fx_bits::CEIL_SLOPE) && (facing_left == bool(v & 0x400))) vy = bat::SMASH_MAX_VY;
      if ((v & fx_bits::FLOOR_SLOPE) && (facing_left == bool(v & fx_bits::RISES_LEFT))) vy = -bat::SMASH_MAX_VY;
      if (vy < -bat::SMASH_MAX_VY) vy = -bat::SMASH_MAX_VY;
      if (vy > bat::SMASH_MAX_VY) vy = bat::SMASH_MAX_VY;
      break;
    }
  }

  // Turning into a bat from a crouch drifts down to the bat's height.
  if (bat_drift != 0) {
    if (vx > 0) vx = 0;
    if (bat_drift > 0) { --bat_drift; add_pixels(y, 1); }
    else { ++bat_drift; add_pixels(y, -1); }
  }
}

// Wide probes just past the body at foot height; if one is in a wall whose
// face is within reach and the space beyond it is open, slide clear of it.
bool Player::push_out_sideways(const Room& room) {
  using namespace fx_bits;
  const int cx = fx_floor(x), py = fx_floor(y) + sensors::STANDING.floor[1] - 2;
  auto wallish = [](uint32_t t, bool right) {
    t &= FLOOR_SLOPE | RISES_LEFT | CEIL_SLOPE | BLOCK;
    if (right)
      return t == (FLOOR_SLOPE | RISES_LEFT | SOLID) || t == (FLOOR_SLOPE | RISES_LEFT | BLOCK) ||
             t == (RISES_LEFT | CEIL_SLOPE | SOLID) || t == (RISES_LEFT | CEIL_SLOPE | BLOCK) ||
             t == (FLOOR_SLOPE | BLOCK) || t == (CEIL_SLOPE | BLOCK) || t == BLOCK;
    return t == (FLOOR_SLOPE | SOLID) || t == (FLOOR_SLOPE | BLOCK) || t == (CEIL_SLOPE | SOLID) ||
           t == (CEIL_SLOPE | BLOCK) || t == (FLOOR_SLOPE | RISES_LEFT | BLOCK) ||
           t == (RISES_LEFT | CEIL_SLOPE | BLOCK) || t == BLOCK;
  };
  // (Past the room's edge its floor and walls go on: else, turning back in a
  // doorway, he is pushed out of the floor into the room he came from.)
  auto open = [&](int px) {
    Collider c = classify(room, std::clamp(px, 0, std::max(0, room.pixel_width() - 1)), py);
    if (c.effects & MIST_ONLY) c.effects = 0;  // this check ignores grates, as in the original
    return !(c.effects & SOLID);
  };
  Collider c = classify(room, cx + 9, py);
  if (c.effects & MIST_ONLY) c.effects = 0;
  if (wallish(c.effects, true) && open(cx + 8 + c.raw_left)) { add_pixels(x, c.raw_left); return true; }
  c = classify(room, cx - 9, py);
  if (c.effects & MIST_ONLY) c.effects = 0;
  if (wallish(c.effects, false) && open(cx - 9 + c.raw_right + 1)) { add_pixels(x, c.raw_right); return true; }
  return false;
}

// In a gap too low, or where a sloped ceiling meets another shape, a single
// frame's collision can move him a tile or two, through the floor or a wall and
// into a place with no way out: as mist or bat, or as the body grows back.
// (The original's rules do it too, as far as they are known; here he mustn't be
// lost.) He is then set at the nearest place that holds him, standing or else
// crouching, in sight of where he was; without one, or in another shape, he
// stays where he was.
void Player::undo_throw(const Room& room, fx from_x, fx from_y) {
  constexpr int FAR_X = 10, FAR_Y = 12, LOOK = 24;
  const int ox = fx_floor(from_x), oy = fx_floor(from_y);
  if (std::abs(fx_floor(x) - ox) <= FAR_X + std::abs(fx_floor(vx)) && std::abs(fx_floor(y) - oy) <= FAR_Y + std::abs(fx_floor(vy))) return;
  const auto open = [&](int px, int py) {
    const uint32_t e = classify(room, px, py).effects;
    return !(e & fx_bits::SOLID) || (e & (fx_bits::FROM_ABOVE | fx_bits::FROM_BELOW));
  };
  const auto holds = [&](int px, int py, int top) {
    for (int dy = top;; dy = std::min(dy + 8, 24)) {
      if (!open(px - 7, py + dy) || !open(px, py + dy) || !open(px + 7, py + dy)) return false;
      if (dy == 24) return true;
    }
  };
  const auto in_sight = [&](int px, int py) {
    const int n = std::max({1, std::abs(px - ox), std::abs(py - oy)});
    for (int k = 0; k <= n; ++k)
      for (const int side : {-3, 3})  // (not between two corners that touch)
        if (!open(ox + (px - ox) * k / n + side, oy + (py - oy) * k / n)) return false;
    return true;
  };
  // (Off the edge of a floor he is pushed up to a tile, and may be: only not through anything.)
  const int nx = fx_floor(x), ny = fx_floor(y);
  if (in_sight(nx, ny) && open(nx, ny - 7) && open(nx, ny + 7) && open(nx - 6, ny) && open(nx + 6, ny)) return;
  x = from_x;
  y = from_y;
  vx = vy = 0;
  if (state == PlayerState::Bat || state == PlayerState::Mist || state == PlayerState::Wolf) return;
  // (Himself again already, he can't stand up here: he is stuck, as when he turned back between floor and ceiling.)
  const auto stay_low = [&] {
    if (state != PlayerState::Jump && state != PlayerState::Fall && state != PlayerState::Stand && state != PlayerState::Walk) return;
    set_state(PlayerState::Stuck, 0);
    anim.set(Anim::StuckWhat);
  };
  for (const int top : {sensors::STANDING.ceiling[1], sensors::CROUCHING.ceiling[1]}) {
    int best = LOOK * 2 + 1, bx = 0, by = 0;
    for (int dy = -LOOK; dy <= LOOK; ++dy)
      for (int dx = -LOOK; dx <= LOOK; ++dx) {
        const int d = std::abs(dx) + std::abs(dy);
        if (d < best && holds(ox + dx, oy + dy, top) && in_sight(ox + dx, oy + dy)) { best = d; bx = dx; by = dy; }
      }
    if (best > LOOK * 2) continue;
    add_pixels(x, bx);
    add_pixels(y, by);
    if (top == sensors::CROUCHING.ceiling[1]) stay_low();
    return;
  }
  stay_low();
}

// Turning back: the bat's small sensors grow back to full size one pixel per
// frame, then (after the effect finishes) Alucard hops out with a short,
// unsteerable jump that counts as a second jump.
void Player::step_unmorph_bat(const Room& room) {
  decel(vx, bat::UNMORPH_DECEL);
  if (contact.ceiling || contact.ground) vy = 0;
  decel(vy, bat::UNMORPH_DECEL);

  switch (sub) {
    case sub::UNBAT_GROW: {
      int done = 0;
      for (int i = 0; i < 4; ++i) {
        if (sense.floor[i] < sensors::STANDING.floor[i]) ++sense.floor[i]; else ++done;
        if (sense.ceiling[i] > sensors::STANDING.ceiling[i]) --sense.ceiling[i]; else ++done;
        if (i == 0 && !stuck && contact.slope != SlopeKind::None) add_pixels(y, -1);
      }
      if (contact.ceiling && contact.ground) { stuck = true; vx = vy = 0; }
      if (done == 8) {
        sub = stuck ? sub::UNBAT_STUCK : sub::UNBAT_WAIT;
        transform_stage = 1;
        transform_wait = bat::EXIT_STAGE_FRAMES;
      }
      break;
    }
    case sub::UNBAT_WAIT:
    case sub::UNBAT_STUCK:
      if (--transform_wait > 0) break;
      if (sub == sub::UNBAT_STUCK) {
        transform_lockout = bat::TRANSFORM_LOCKOUT;
        end_unmorph_stuck(room);
        break;
      }
      hop_out_of_form();
      break;
  }
  if (push_out_sideways(room)) vx = 0;
}

// ---------------------------------------------------------------------------
// Mist form
// ---------------------------------------------------------------------------

void Player::step_mist(uint16_t held, uint16_t pressed, const Relics& relics) {
  const fx straight = relics.power_of_mist ? mist::POWER_SPEED : mist::SPEED;
  const fx diagonal = relics.power_of_mist ? mist::POWER_DIAGONAL : mist::SPEED_DIAGONAL;

  // Ends on L1 again, or when time runs out without Power of Mist.
  if (sub != sub::MIST_START) {
    bool done = (pressed & BTN_MIST) || deep_water || !afford_form(BTN_MIST, relics, true);
    if (!done && !relics.power_of_mist) {
      if (mist_timer) --mist_timer;
      done = mist_timer == 0;
    }
    if (done) {
      check_move_direction(held);
      set_state(PlayerState::UnmorphMist, sub::UNMIST_NORMAL);
      anim.set(Anim::UnmorphMist);
      mist_grown = false;
      transform_wait = mist::EXIT_FRAMES;
      return;
    }
  }

  const uint16_t dirs = held & (BTN_UP | BTN_DOWN | BTN_LEFT | BTN_RIGHT);
  auto toward = [](fx& v, fx target, fx d) {
    if (target > 0 ? v > target : v < target) decel(v, d);
    else v = target;
  };
  switch (sub) {
    case sub::MIST_START:
      check_move_direction(held);
      land_into_walk = apex_float_off = air_move_used = no_air_control = false;
      // Keep the direction of travel, at mist speed.
      if (vx > 0) vx = straight;
      if (vx < 0) vx = -straight;
      if (vy > 0) vy = straight;
      if (vy < 0) vy = -straight;
      mist_timer = relics.power_of_mist ? 100000 : mist::FRAMES;
      sub = sub::MIST_MOVE;
      break;
    case sub::MIST_MOVE:
      switch (dirs) {
        case BTN_UP:    toward(vy, -straight, mist::DECEL); decel(vx, mist::DECEL); break;
        case BTN_DOWN:  toward(vy, straight, mist::DECEL);  decel(vx, mist::DECEL); break;
        case BTN_RIGHT: facing_left = false; toward(vx, straight, mist::DECEL); decel(vy, mist::DECEL); break;
        case BTN_LEFT:  facing_left = true;  toward(vx, -straight, mist::DECEL); decel(vy, mist::DECEL); break;
        case BTN_UP | BTN_RIGHT:
          facing_left = false;
          toward(vx, diagonal, mist::DECEL_DIAGONAL); toward(vy, -diagonal, mist::DECEL_DIAGONAL); break;
        case BTN_UP | BTN_LEFT:
          facing_left = true;
          toward(vx, -diagonal, mist::DECEL_DIAGONAL); toward(vy, -diagonal, mist::DECEL_DIAGONAL); break;
        case BTN_DOWN | BTN_RIGHT:
          facing_left = false;
          toward(vx, diagonal, mist::DECEL_DIAGONAL); toward(vy, diagonal, mist::DECEL_DIAGONAL); break;
        case BTN_DOWN | BTN_LEFT:
          facing_left = true;
          toward(vx, -diagonal, mist::DECEL_DIAGONAL); toward(vy, diagonal, mist::DECEL_DIAGONAL); break;
        default:
          decel(vx, mist::DECEL);
          decel(vy, mist::DECEL);
          break;
      }
      break;
  }

  if (bat_drift != 0) {
    if (bat_drift > 0) { --bat_drift; add_pixels(y, 1); }
    else { ++bat_drift; add_pixels(y, -1); }
  }
}

// Still inside a grate as the mist re-forms: drift sideways out of it at 0.75.
bool Player::drift_out_of_grate(const Room& room) {
  // Which sides of the body (7 px either way) are in a mist-only grate.
  const int cx = fx_floor(x), cy = fx_floor(y);
  auto grate = [&](int dx) { return (classify(room, cx + dx, cy).effects & fx_bits::MIST_ONLY) != 0; };
  const bool left_in = grate(-7), right_in = grate(7);
  if (!left_in && !right_in) return false;
  if (left_in && right_in) set_speed_x(mist::GRATE_PUSH);  // wholly inside: drift the way it faces
  else vx = left_in ? mist::GRATE_PUSH : -mist::GRATE_PUSH;  // half in: out through the open side
  return true;
}

// The hop out of bat or mist form: a second jump that can't be steered.
void Player::hop_out_of_form() {
  transform_lockout = bat::TRANSFORM_LOCKOUT;
  start_jump(0, state);
  air_move_used = true;
  add_pixels(y, -bat::UNMORPH_RAISE);
  if (contact.slope == SlopeKind::None) vy = -bat::UNMORPH_HOP;
  no_air_control = true;
}

void Player::step_unmorph_mist(const Room& room) {
  if (contact.ground && vy > 0) vy = 0;
  if (contact.ceiling && vy < 0) vy = 0;
  decel(vx, mist::UNMORPH_DECEL);
  decel(vy, mist::UNMORPH_DECEL);

  int done = 0;
  for (int i = 0; i < 4; ++i) {
    if (sense.floor[i] < sensors::STANDING.floor[i]) ++sense.floor[i]; else ++done;
    if (sense.ceiling[i] > sensors::STANDING.ceiling[i]) --sense.ceiling[i]; else ++done;
    if (i == 0) {
      if (sub == sub::UNMIST_STUCK) { if (bat_drift < 12) ++bat_drift; }
      else if (contact.slope != SlopeKind::None) add_pixels(y, -1);
    }
  }
  if (contact.ceiling && contact.ground) { sub = sub::UNMIST_STUCK; vx = vy = 0; }

  if (done == 8) {
    if (drift_out_of_grate(room)) return;
    mist_grown = true;
    if (--transform_wait <= 0) {
      if (sub == sub::UNMIST_STUCK) end_unmorph_stuck(room);
      else hop_out_of_form();
      return;
    }
  }
  if (push_out_sideways(room)) vx = 0;
}

// ---------------------------------------------------------------------------
// Wolf form
//
// The wolf walks at 1 px/frame; pressing the direction again within 12 frames
// of starting to walk breaks into a dash that builds from 2 up to 3 px/frame
// (9 with Power of Wolf). Letting go while dashing skids to a walk. Running
// into a wall too fast bounces the wolf off, or throws Alucard out of the form.
// Jumps are fixed-height (higher with up held), with no hang at the top, and a
// dash jump up a 45 degree slope adds the dash speed to the jump.
// ---------------------------------------------------------------------------

namespace {
uint32_t ground_code(const ContactFlags& c) { return c.vram & 0xF001; }
}  // namespace

// Quarter circle forward: down, down-forward, forward, each within 20 frames.
// "Forward" is the facing direction when the motion started.
void Player::check_qcf(uint16_t held) {
  const uint16_t dirs = held & (BTN_UP | BTN_DOWN | BTN_LEFT | BTN_RIGHT);
  const uint16_t fwd = qcf_facing_left ? BTN_LEFT : BTN_RIGHT;
  switch (qcf_stage) {
    case 0:
      qcf_facing_left = facing_left;
      if (dirs == BTN_DOWN) { qcf_timer = wolf::COMBO_WINDOW; qcf_stage = 1; break; }
      if (--qcf_timer == 0) qcf_stage = 0;
      break;
    case 1:
      if (dirs == (BTN_DOWN | fwd)) { qcf_timer = wolf::COMBO_WINDOW; qcf_stage = 2; break; }
      if (--qcf_timer == 0) qcf_stage = 0;
      break;
    case 2:
      if (dirs == fwd) { qcf_timer = wolf::COMBO_WINDOW; qcf_stage = 3; break; }
      if (--qcf_timer == 0) qcf_stage = 0;
      break;
    default:  // complete: stays ready for a while
      if (qcf_timer && --qcf_timer == 0) { qcf_stage = 0; qcf_facing_left = facing_left; }
      break;
  }
}

void Player::wolf_idle() {
  sub = sub::WOLF_IDLE;
  wolf_mode = 0;
  anim.set(contact.at_ledge ? Anim::WolfIdleAtLedge : Anim::WolfIdle);
  wolf_idle_timer = 0x200;
  vx /= 2;
  vy = 0;
}

void Player::wolf_start_moving(uint16_t held) {
  sub = sub::WOLF_MOVE;
  const bool back = facing_left ? (held & BTN_RIGHT) : (held & BTN_LEFT);
  if (back) {
    anim.set(Anim::WolfTurn);
    wolf_mode = sub::WOLF_TURNING;
    wolf_run_window = 0;
  } else if (wolf_run_window != 0) {
    anim.set(Anim::WolfRun);
    wolf_mode = sub::WOLF_RUNNING;
    set_speed_x(wolf::RUN_START);
  } else {
    anim.set(Anim::WolfWalk);
    wolf_mode = sub::WOLF_WALKING;
    wolf_run_window = wolf::RUN_WINDOW;
  }
}

void Player::wolf_jump(uint16_t held) {
  vy = -wolf::JUMP;
  if (sub == sub::WOLF_MOVE && wolf_mode == sub::WOLF_RUNNING) {
    // A dash jump up a 45 degree slope adds the dash speed; down one, it's tiny.
    const SlopeKind s = contact.ground ? contact.slope : SlopeKind::None;
    const bool uphill = facing_left ? s == SlopeKind::Up45L : s == SlopeKind::Up45R;
    const bool downhill = facing_left ? s == SlopeKind::Up45R : s == SlopeKind::Up45L;
    if (uphill) vy = -(abs_fx(vx) + wolf::JUMP);
    if (downhill) vy = -FX(0.5);
    wolf_mode = 2;
    anim.set(Anim::WolfLeap);
  } else if ((held & (BTN_LEFT | BTN_RIGHT)) && !(sub == sub::WOLF_MOVE && wolf_mode == sub::WOLF_TURNING)) {
    wolf_mode = 1;
    anim.set(Anim::WolfLeap);
    if (held & BTN_UP) vy = -wolf::HIGH_JUMP;
  } else {
    wolf_mode = 0;
    anim.set(Anim::WolfJump);
    if (held & BTN_UP) vy = -wolf::HIGH_JUMP;
  }
  sub = sub::WOLF_JUMP;
  wolf_body.angle += 0x80;  // the body tips up as it leaves the ground
}

void Player::wolf_fall() {
  // Dashing off an edge keeps the dash speed and leaps; anything else drops
  // at walking speed. Either way the body dips going over.
  const bool dashing = sub == sub::WOLF_MOVE && wolf_mode == sub::WOLF_RUNNING;
  if (!dashing) set_speed_x(wolf::WALK);
  wolf_mode = dashing ? 1 : 0;
  anim.set(dashing ? Anim::WolfLeap : Anim::WolfFall);
  sub = sub::WOLF_FALL;
  wolf_body.angle -= 0x100;
  ledge_jump_timer = phys::LEDGE_JUMP_FRAMES;
  vy = 0;
}

void Player::wolf_drop() {
  anim.set(Anim::WolfDrop);
  wolf_mode = 0;
  vx = 0;
  sub = sub::WOLF_DROP;
  ledge_jump_timer = phys::LEDGE_JUMP_FRAMES;
}

void Player::wolf_crouch() {
  sub = sub::WOLF_CROUCH;
  anim.set(Anim::WolfCrouchDown);
  wolf_mode = 0;
}

void Player::wolf_try_charge(uint16_t held, const Relics& relics) {
  if (qcf_stage == 3 && relics.skill_of_wolf && spend_mp(purse.wolf_charge)) {
    check_move_direction(held);
    sub = sub::WOLF_MOVE;
    wolf_mode = sub::WOLF_CHARGING;
    purse.charged = true;
    set_speed_x(wolf::CHARGE_SPEED);
    vy = 0;
    anim.set(Anim::WolfCharge);
  }
}

void Player::finish_wolf() {
  set_state(PlayerState::UnmorphWolf, sub::UNWOLF_GROW);
  anim.set(Anim::FormChange);
  stuck = false;
  vy >>= 1;
}

// Any of the upper wall sensors (4th to 7th) against a wall, either side.
bool Player::wall_upper_contact(const Room& room) const {
  (void)room;
  for (int i = 3; i < 7; ++i)
    if ((wall_col[i].effects & fx_bits::SIDE) || (wall_col[i + 7].effects & fx_bits::SIDE)) return true;
  return false;
}

// Hitting a wall at speed: the controls lock for 32 frames, and the wolf is
// either thrown out of the form or bounced (back, or up and over if nothing
// is in the way higher up).
void Player::wolf_crash(bool thrown_out, const Room& room) {
  vx = 0;
  land_sound = sfx::WALL_DEBRIS_B;
  crash_shake = 2;
  cue_effect(maker::SPLASH, 9);
  input_lock_timer = 32;
  if (thrown_out) { finish_wolf(); return; }
  const bool clear_above = !wall_upper_contact(room);
  set_speed_x(wolf::CRASH_BOUNCE_X);
  wolf_mode = 0;
  if (clear_above) {
    wolf_fall();
    set_speed_x(wolf::CRASH_BOUNCE_X);
  } else {
    wolf_drop();
    set_speed_x(-wolf::CRASH_BOUNCE_X);
  }
  vy = -wolf::CRASH_BOUNCE_Y;
}

void Player::step_wolf(uint16_t held, uint16_t pressed, const Relics& relics, const Room& room) {
  if (sub != sub::WOLF_START && sub != sub::WOLF_ENTER && (pressed & BTN_WOLF)) { finish_wolf(); return; }
  // Deep water turns him back unless he has the Holy Symbol (WolfFormFinished).
  if (sub != sub::WOLF_START && sub != sub::WOLF_ENTER && deep_water && !relics.holy_symbol) { finish_wolf(); return; }
  if (sub != sub::WOLF_START && sub != sub::WOLF_ENTER && !afford_form(BTN_WOLF, relics, true)) { finish_wolf(); return; }
  if (wolf_swim_lock) --wolf_swim_lock;
  // Swimming (the original's wolf step 9, its "glide"): in water more than
  // 12 px past the deep mark, off the ground, with the Holy Symbol and the
  // Skill of Wolf, holding the backdash button.
  if (sub != sub::WOLF_START && sub != sub::WOLF_ENTER && sub != sub::WOLF_SWIM && deep_depth > 12 &&
      relics.holy_symbol && relics.skill_of_wolf && !contact.ground && (held & BTN_BACKDASH) && !wolf_swim_lock) {
    sub = sub::WOLF_SWIM;
    anim.set(Anim(0xEC));
  }
  if (wolf_run_window) --wolf_run_window;
  wolf_bark = sub != sub::WOLF_START && sub != sub::WOLF_ENTER && (pressed & BTN_ATTACK);

  const uint16_t dirs = held & (BTN_UP | BTN_DOWN | BTN_LEFT | BTN_RIGHT);
  const bool fwd_held = facing_left ? (held & BTN_LEFT) : (held & BTN_RIGHT);
  const bool back_held = facing_left ? (held & BTN_RIGHT) : (held & BTN_LEFT);
  const bool charge = pressed & BTN_ATTACK;
  const fx max_run = relics.power_of_wolf ? wolf::RUN_MAX_POWER : wolf::RUN_MAX;
  const bool into_right = contact.wall_right, into_left = contact.wall_left;
  auto crashing = [&](bool& thrown) {
    if ((into_right && vx > wolf::CRASH_HARD) || (into_left && vx < -wolf::CRASH_HARD)) { thrown = true; return true; }
    // As in the original, the right-hand threshold is lower than the left.
    if ((into_right && vx > wolf::CRASH_RIGHT) || (into_left && vx < -wolf::CRASH_HARD)) { thrown = false; return true; }
    return false;
  };

  switch (sub) {
    case sub::WOLF_START:
      wolf_fall();  // sets up the falling pose; then hold still while the change finishes
      wolf_body.reset();  // level body, fresh tail and head
      anim.pose = 4;
      anim.timer = 4;
      vx = vy = 0;
      sub = sub::WOLF_ENTER;
      land_into_walk = apex_float_off = air_move_used = no_air_control = false;
      wolf_run_window = 0;
      transform_wait = wolf::ENTER_FRAMES;
      break;

    case sub::WOLF_ENTER:
      for (int i = 0; i < 4; ++i)
        if (sense.floor[i] < sensors::STANDING.floor[i]) ++sense.floor[i];
      vy = 0;
      anim.timer = 4;  // the falling pose waits until the change is done
      if (--transform_wait > 0) break;
      sub = sub::WOLF_FALL;
      vy = -wolf::ENTRY_HOP;
      break;

    case sub::WOLF_IDLE:
      decel(vx, wolf::IDLE_DECEL);
      if (pressed & BTN_JUMP) { wolf_jump(held); break; }
      if (!contact.ground) { wolf_fall(); break; }
      if (charge) { wolf_try_charge(held, relics); break; }
      if (held & (BTN_LEFT | BTN_RIGHT)) { wolf_start_moving(held); break; }
      if (held & BTN_DOWN) { wolf_crouch(); break; }
      // Standing still long enough with the body level: sit down.
      if (wolf_mode == 0 && std::abs(fx_floor(y) - fx_floor(wolf_body.pieces[WolfBody::HindLegs].y)) < 4 &&
          --wolf_idle_timer == 0) {
        wolf_mode = 1;
        anim.set(Anim::WolfSit);
      }
      break;

    case sub::WOLF_MOVE: {
      if (wolf_mode != sub::WOLF_CHARGING) {
        if (pressed & BTN_JUMP) { wolf_jump(held); break; }
        if (!contact.ground) { wolf_fall(); break; }
        if (held & BTN_DOWN) { wolf_crouch(); break; }
      }
      switch (wolf_mode) {
        case sub::WOLF_TURNING:
          if (charge) { wolf_try_charge(held, relics); break; }
          if (anim.pose >= 3) {
            if (anim.timer < 0) {
              wolf_start_moving(held);
              if (!(dirs & (BTN_LEFT | BTN_RIGHT))) { wolf_idle(); break; }
            }
            set_speed_x(wolf::WALK);
            break;
          }
          if (anim.timer == 1 && anim.pose == 2) facing_left = !facing_left;  // turns mid-animation
          set_speed_x(-wolf::WALK);
          break;
        case sub::WOLF_WALKING:
          if (charge) { wolf_try_charge(held, relics); break; }
          set_speed_x(wolf::WALK);
          if (back_held) { wolf_mode = sub::WOLF_TURNING; anim.set(Anim::WolfTurn); }
          if (!(dirs & (BTN_LEFT | BTN_RIGHT))) wolf_idle();
          break;
        case sub::WOLF_RUNNING: {
          if (charge && abs_fx(vx) < wolf::CHARGE_MAX_ENTRY) { wolf_try_charge(held, relics); break; }
          if (effect_clock % 6 == 0) cue_effect(maker::PUFF, 1);
          if (vx > 0) {
            vx += wolf::RUN_ACCEL;
            if (vx > max_run) vx = max_run;
          }
          if (vx < 0) {
            vx -= wolf::RUN_ACCEL;
            if (vx < -wolf::RUN_MAX_POWER) vx = -wolf::RUN_MAX_POWER;
            // The original's leftward cap compares against +3 rather than -3,
            // so without Power of Wolf a leftward dash snaps straight to 3.
            if (!relics.power_of_wolf) vx = -wolf::RUN_MAX;
          }
          bool thrown = false;
          if (crashing(thrown)) { wolf_crash(thrown, room); break; }
          if ((into_right && vx > 0) || (into_left && vx < 0) || !(dirs & (BTN_LEFT | BTN_RIGHT))) {
            wolf_mode = sub::WOLF_SKIDDING;
            wolf_skid_timer = wolf::SKID_FRAMES;
            break;
          }
          // Cresting a 45 degree slope at a dash launches the wolf a little.
          const uint32_t now = ground_code(prev_contact), before = wolf_old_flags;
          const uint32_t up_slope = facing_left ? 0xC001 : 0x8001, down_slope = facing_left ? 0x8001 : 0xC001;
          if (now == 1 && before == up_slope) { wolf_jump(held); vy /= 4; }
          else if (now == down_slope && before == 1) { wolf_jump(held); vy /= 2; }
          break;
        }
        case sub::WOLF_SKIDDING:
          if (charge && abs_fx(vx) < wolf::CHARGE_MAX_ENTRY) { wolf_try_charge(held, relics); break; }
          if (abs_fx(vx) > wolf::WALK) decel(vx, wolf::SKID_DECEL);
          if (back_held) { wolf_mode = sub::WOLF_TURNING; anim.set(Anim::WolfTurn); }
          if (--wolf_skid_timer == 0) { wolf_mode = sub::WOLF_WALKING; wolf_run_window = wolf::RUN_WINDOW; }
          break;
        case sub::WOLF_CHARGING:
          decel(vx, wolf::CHARGE_DECEL);
          if (effect_clock % 2 == 0) cue_effect(maker::PUFF, 1);
          if (anim.timer >= 0) break;
          if (fwd_held) {
            wolf_mode = sub::WOLF_RUNNING;
            anim.set(Anim::WolfRun);
            if (abs_fx(vx) < wolf::RUN_START) set_speed_x(wolf::RUN_START);
          } else {
            wolf_idle();
            vx = 0;
          }
          break;
      }
      break;
    }

    case sub::WOLF_CROUCH: {
      const int pose_before = anim.pose;
      decel(vx, wolf::IDLE_DECEL);
      if (pressed & BTN_JUMP) {
        if ((held & BTN_DOWN) && contact.on_platform) {
          drop_through_timer = phys::DROP_THROUGH_FRAMES;
          wolf_fall();
          vx = 0;
          vy = wolf::DROP_SPEED;
          break;
        }
        wolf_jump(held);
        break;
      }
      if (!contact.ground) { wolf_fall(); break; }
      if (charge && wolf_mode != 3) { wolf_try_charge(held, relics); break; }
      const bool down = held & BTN_DOWN;
      switch (wolf_mode) {
        case 0:  // crouching down
          if (!down) { anim.set(Anim::WolfStandUp); wolf_mode = 2; if (pose_before == 0) anim.pose = 1; }
          else if (anim.timer < 0) wolf_mode = 1;
          break;
        case 1:  // crouched
          if (!down) { anim.set(Anim::WolfStandUp); wolf_mode = 2; }
          break;
        case 2:  // standing up
          if (down) { anim.set(Anim::WolfCrouchDown); wolf_mode = 0; if (pose_before == 0) anim.pose = 1; }
          else if (anim.timer < 0) wolf_idle();
          break;
        case 3:  // hard landing
          if (anim.timer < 0) wolf_idle();
          break;
      }
      break;
    }

    case sub::WOLF_JUMP: {
      if (!fwd_held) decel(vx, wolf::JUMP_DECEL);
      if (contact.ground) {
        if (wolf_mode == 2) { sub = sub::WOLF_MOVE; wolf_mode = sub::WOLF_RUNNING; anim.set(Anim::WolfRun); }
        else if (vy > phys::HARD_LANDING || wolf_mode == 3) { sub = sub::WOLF_CROUCH; wolf_mode = 3; anim.set(Anim::WolfLand); cue_effect(maker::BURST); }
        else if (wolf_mode == 0) wolf_idle();
        else if (wolf_mode == 1) wolf_start_moving(held);
        vy = 0;
        break;
      }
      if (vy < -phys::JUMP_CUT_SPEED && contact.ceiling) {
        if (vy < -wolf::BONK_SPEED) { cue_effect(maker::SPLASH, 1, 3); vx = vy = 0; wolf_fall(); break; }
        vy = 0;
      }
      switch (wolf_mode) {
        case 0:
          check_move_direction(held);
          if (fwd_held && abs_fx(vx) < wolf::WALK) set_speed_x(wolf::WALK);
          break;
        case 1:
          check_move_direction(held);
          if (fwd_held) {
            if (abs_fx(vx) < wolf::WALK) set_speed_x(wolf::WALK);
            else decel(vx, wolf::JUMP_DECEL);
          }
          break;
        case 2: {
          bool thrown = false;
          if (crashing(thrown)) { wolf_crash(thrown, room); return; }
          // (The original checks the left wall twice here; the right is never tested.)
          if (into_left) wolf_mode = 1;
          if (abs_fx(vx) < wolf::WALK) wolf_mode = 1;
          if (back_held) { check_move_direction(held); wolf_mode = 1; set_speed_x(wolf::WALK); }
          break;
        }
      }
      vy += water_depth > 12 ? wolf::GRAVITY / 4 : wolf::GRAVITY;  // lighter in water
      if (vy > phys::MAX_FALL_SPEED) vy = phys::MAX_FALL_SPEED;
      break;
    }

    case sub::WOLF_SWIM: {
      // Out of it: letting go, the water too shallow, or no Skill of Wolf:
      // airborne again at 1 px a frame forward.
      if (!relics.skill_of_wolf || !(held & BTN_BACKDASH) || deep_depth == 0) {
        wolf_fall();
        set_speed_x(FX(1));
        vy = 0;
        break;
      }
      if (pressed & BTN_JUMP) { wolf_jump(held); wolf_swim_lock = 0x10; break; }
      if (contact.ground) { wolf_idle(); vy = 0; break; }
      // Half a pixel a frame which way is held (forward when neither),
      // rising half a pixel a frame while deep.
      if (held & (BTN_LEFT | BTN_RIGHT)) check_move_direction(held);
      set_speed_x(FX(0.5));
      vy = deep_depth > 12 ? -FX(0.5) : 0;
      break;
    }

    case sub::WOLF_FALL:
    case sub::WOLF_DROP: {
      if (ledge_jump_timer && (pressed & BTN_JUMP)) { wolf_jump(held); break; }
      if (sub == sub::WOLF_FALL) {
        if (!fwd_held) decel(vx, wolf::FALL_DECEL);
      } else {
        vy += water_depth > 12 ? wolf::GRAVITY / 4 : wolf::GRAVITY;  // lighter in water
        if (vy > phys::MAX_FALL_SPEED) vy = phys::MAX_FALL_SPEED;
      }
      if (contact.ground) {
        if (sub == sub::WOLF_FALL && wolf_mode == 1) { sub = sub::WOLF_MOVE; wolf_mode = sub::WOLF_RUNNING; anim.set(Anim::WolfRun); }
        else if (vy > phys::HARD_LANDING) { sub = sub::WOLF_CROUCH; wolf_mode = 3; anim.set(Anim::WolfLand); cue_effect(maker::BURST); }
        else wolf_idle();
        vy = 0;
        break;
      }
      if (sub == sub::WOLF_DROP) break;
      if (wolf_mode == 0) {
        check_move_direction(held);
      } else {
        bool thrown = false;
        if (crashing(thrown)) { wolf_crash(thrown, room); return; }
        if ((into_right && vx > wolf::WALL_SLOW) || (into_left && vx < -wolf::WALL_SLOW)) decel(vx, FX(0.125));
      }
      vy += water_depth > 12 ? wolf::GRAVITY / 4 : wolf::GRAVITY;  // lighter in water
      if (vy > phys::MAX_FALL_SPEED) vy = phys::MAX_FALL_SPEED;
      break;
    }

    case sub::WOLF_SLIDE:
      // Sliding backwards off a ledge (set below); the speed is kept as it
      // is, so he slides until he drops or the player moves him on.
      if (pressed & BTN_JUMP) { wolf_jump(held); break; }
      if (!contact.ground) { wolf_drop(); break; }
      if (dirs & (BTN_LEFT | BTN_RIGHT)) { wolf_start_moving(held); break; }
      // TODO(verify): the original settles back into idling on a collision
      // flag (unk04 & 0x40) not identified yet; Requiem does so once ground
      // is back under the hind legs.
      if (effect_clock % 6 == 0) cue_effect(maker::PUFF, 1);
      if (!wolf_hind_unsupported(room)) wolf_idle();
      break;
  }

  // Idling or crouching with the hind legs over nothing: the wolf slides
  // back off the ledge at a pixel a frame (the original's rear-part entity).
  // TODO(verify): the original also needs the probe to be on screen.
  if ((sub == sub::WOLF_IDLE || sub == sub::WOLF_CROUCH) && contact.ground && wolf_hind_unsupported(room)) {
    vx = facing_left ? wolf::LEDGE_SLIDE : -wolf::LEDGE_SLIDE;
    vy = 0;
    sub = sub::WOLF_SLIDE;
    wolf_mode = 0;
    anim.set(Anim::WolfIdle);
  }
}

// Whether there's nothing under the hind legs: no ground within a tile below
// the feet, 15 px behind the centre (9 while sitting).
// TODO(verify): the original's probe is a single point 23 px below the centre,
// which on Requiem's floor (25 px below) is always open; Requiem looks from
// the feet down one tile instead, so a 45 degree slope behind still holds him.
bool Player::wolf_hind_unsupported(const Room& room) const {
  const int reach = (sub == sub::WOLF_IDLE && wolf_mode == 1) ? 8 : 14;
  const int bx = fx_floor(x) + (facing_left ? reach + 1 : -reach - 1);
  for (int dy = sensors::FEET; dy <= sensors::FEET + 16; dy += 4)
    if (classify(room, bx, fx_floor(y) + dy).effects & fx_bits::SOLID) return false;
  return true;
}

// Turning back from the wolf: the head (ceiling sensors) rises back to full
// height a pixel per frame, then the same unsteerable hop as the other forms.
void Player::step_unmorph_wolf(const Room& room) {
  decel(vx, FX(0.125));
  if (contact.ceiling || contact.ground) vy = 0;
  decel(vy, FX(0.125));
  switch (sub) {
    case sub::UNWOLF_GROW: {
      int done = 0;
      for (int i = 0; i < 4; ++i) {
        if (sense.ceiling[i] > sensors::STANDING.ceiling[i]) --sense.ceiling[i]; else ++done;
      }
      if (contact.ceiling && contact.ground) { stuck = true; vx = vy = 0; }
      if (done == 4) {
        sub = stuck ? sub::UNWOLF_STUCK : sub::UNWOLF_WAIT;
        transform_wait = wolf::EXIT_FRAMES;
      }
      break;
    }
    case sub::UNWOLF_WAIT:
    case sub::UNWOLF_STUCK:
      if (--transform_wait > 0) break;
      transform_lockout = bat::TRANSFORM_LOCKOUT;
      if (sub == sub::UNWOLF_STUCK) { end_unmorph_stuck(room); break; }
      start_jump(0, state);
      air_move_used = true;
      if (contact.slope == SlopeKind::None) vy = -bat::UNMORPH_HOP;
      no_air_control = true;
      break;
  }
}

void Player::update(uint16_t held, uint16_t pressed, const Room& room, const Relics& relics) {
  if (input_lock_timer > 0) { --input_lock_timer; held = locked_buttons; pressed = 0; }
  else locked_buttons = 0;
  const bool stays_down = held & BTN_DOWN;  // by his own choice (a crouching swing holds Down for him below)
  sound = 0;
  land_sound = 0;
  nodded = false;
  effect_cues = 0;
  crash_shake = 0;
  crash_hurts = false;
  ++effect_clock;
  // Breath under water: from his mouth, deeper while he is upright; the
  // wolf's from his muzzle, more often.
  if (bubble_wait > 0) {
    --bubble_wait;
  } else if (state == PlayerState::Wolf && water_depth > 0x18) {
    cue_effect(maker::SPLASH, 13, 16, 2);
    bubble_wait = 0x40;
  } else if (state == PlayerState::Crouch && water_depth > 0x18) {
    cue_effect(maker::SPLASH, 13, 12, 2);
    bubble_wait = 0x60;
  } else if (state == PlayerState::Stand && water_depth > 0x30) {
    cue_effect(maker::SPLASH, 13, 4, -16);
    bubble_wait = 0x60;
  }

  swing_sound = 0;
  if (swing.active && (hit_pending || death_pending || !can_swing())) swing.active = false;
  // The original's swing (weapons.h), when your disc's data is loaded.
  const WeaponData::Equip* equip = nullptr;
  const WeaponData::Weapon* wpn = nullptr;
  const bool data_swing = data_swing_for(weapon_item, equip, wpn);
  // The left hand's weapon swings on the second attack button.
  const WeaponData::Equip* equip2 = nullptr;
  const WeaponData::Weapon* wpn2 = nullptr;
  const bool data_swing2 = (pressed & BTN_ATTACK2) && data_swing_for(weapon_item2, equip2, wpn2);
  bool started = false;
  threw = obeyed = false;
  if (ordered) {
    const WeaponData::Equip* oe = nullptr;
    const WeaponData::Weapon* ow = nullptr;
    if (order.kind == Order::Swing && !hit_pending && can_swing() && !swing_locked() && data_swing_for(order.item, oe, ow)) {
      start_data_swing(held, *oe, *ow, order.item, order.hand);
      started = obeyed = true;
    } else if (order.kind == Order::Pose && !hit_pending && can_swing()) {
      started = strike_pose(order, stays_down);
      obeyed = true;
    } else if (order.kind == Order::Warp && !hit_pending && can_swing()) {
      swing.active = false;
      vx = vy = 0;
      set_state(PlayerState::SwordWarp, 0);
      anim.set(Anim(order.anim));
      warp_over = false;
      obeyed = true;
    }
  } else if (throw_request && (pressed & throw_button) && !hit_pending && can_swing() && !swing_locked() &&
      start_throw(throw_request)) {
    started = true;
  } else if (data_swing && (pressed & BTN_ATTACK) && !hit_pending && can_swing() && !swing_locked()) {
    start_data_swing(held, *equip, *wpn, weapon_item, 0);
    started = true;
  } else if (data_swing2 && !hit_pending && can_swing() && !swing_locked()) {
    start_data_swing(held, *equip2, *wpn2, weapon_item2, 1);
    started = true;
  }
  if (swing.active && swing.data && !started) step_swing_kind(held, pressed);
  if (swing.active && swing.data) {
    if (started) {
      // The swing's first frame: the original's attack check returns before
      // the rest of the step, so a held direction can't turn the swing
      // straight back into a walk (the running attack).
      // (A thrower holding Up goes on holding it: letting go ends the pose.)
      const uint16_t kept = swing.item < 0 ? BTN_JUMP | BTN_UP : BTN_JUMP;
      held = state == PlayerState::Crouch ? uint16_t(BTN_DOWN) : uint16_t(held & (kept | air_dirs(held)));
      pressed = 0;
    } else if (swing_locked()) {
      step_swing_swap(held);
      // Committed: no walking, jumping or other moves. A crouching swing
      // keeps the crouch; in the air, holding jump still makes a higher
      // jump and a held direction keeps Alucard's air speed (PlayerStepJump's
      // attack sub-steps set it, without turning him round).
      held = state == PlayerState::Crouch ? uint16_t(BTN_DOWN) : uint16_t(held & (BTN_JUMP | air_dirs(held)));
      pressed = 0;
    }
  }
  update_guard(held, pressed, started);
  // The stand-in sword: start on the press, then hold movement while a ground
  // swing runs (a crouching swing keeps the crouch).
  const bool plain = ordered ? order.kind == Order::Swing && !obeyed : !data_swing && (pressed & BTN_ATTACK);
  if (plain && !swing.active && !hit_pending && can_swing() && !shield_in_hand(0)) {
    finish_rising(stays_down);
    swing = Swing{};
    swing.active = true;
    swing.id = ++swing_count;
    swing.crouch = state == PlayerState::Crouch;
    swing.grounded = contact.ground && (state == PlayerState::Stand || state == PlayerState::Walk || swing.crouch);
    if (swing.grounded && state == PlayerState::Walk) vx = 0;
  }
  if (swing.active && !swing.data && swing.grounded) {
    held = swing.crouch ? BTN_DOWN : 0;
    pressed = 0;
  }
  turned = armor_struck = false;
  fired_fireball = cast_fireball = sent_sonar = false;
  if (ledge_jump_timer > 0) --ledge_jump_timer;
  if (drop_through_timer > 0) --drop_through_timer;
  if (invincible_timer > 0) --invincible_timer;
  // Held while the reaction lasts, and through the crouch it ends in (a
  // landing's, or a crouching stagger's), a swing begun down there included;
  // the countdown starts as he begins to rise, and doesn't run out before he
  // is up. Without this a foe still touching him lands a second hit on a
  // crouching Alucard, whose stagger keeps him crouched, again and again.
  // Down held keeps him there by choice, and unprotected.
  // TODO(verify): the original's own post-hit invincibility (ALU_T_INVINCIBLE)
  // isn't set in its damage handler; find where, and its length.
  const bool rising = state == PlayerState::Crouch && sub == sub::CROUCH_STAND_UP && !low_ceiling;
  if (hit_landing && !(state == PlayerState::Crouch && (sub == sub::CROUCH_DIVE_LAND ||
                                                        ((sub == sub::CROUCH_HOLD || rising) && !stays_down))))
    hit_landing = false;
  if (state == PlayerState::Hit || state == PlayerState::ArmorHit || hit_landing)
    invincible_timer = std::max(invincible_timer, rising ? 1 : phys::INVINCIBLE_AFTER_HIT);

  switch (state) {
    case PlayerState::Stand: case PlayerState::Walk: case PlayerState::Crouch: case PlayerState::Fall:
    case PlayerState::Jump: case PlayerState::HighJump: case PlayerState::Hit: case PlayerState::Stuck:
    case PlayerState::Robbed: case PlayerState::Stone: case PlayerState::Grabbed:
    case PlayerState::Spell: case PlayerState::SwordWarp: case PlayerState::Carried:
    case PlayerState::ArmorStand: case PlayerState::ArmorWalk: case PlayerState::ArmorJump: case PlayerState::ArmorHit:
      low_ceiling = ceiling_level(room);
      break;
    default:
      low_ceiling = 0;
      break;
  }

  const PlayerState start = state;
  const uint32_t timer_before = state_timer;
  const fx start_x = x, start_y = y;
  if (death_pending) {
    start_death();
  } else if (hit_pending) {
    start_hit();  // the hit's setup replaces this frame's normal step
  } else {
    if (state != PlayerState::Hit && state != PlayerState::Dying && state != PlayerState::Stone && state != PlayerState::Spell &&
        state != PlayerState::SwordWarp && state != PlayerState::Carried && !armored()) {
      if (!check_gravity_boots(held, pressed, relics)) check_qcf(held);
    }
    if (transform_lockout > 0) --transform_lockout;
    if (state != PlayerState::Stone && state != PlayerState::Dying && state != PlayerState::Spell && state != PlayerState::SwordWarp &&
        state != PlayerState::Carried && !armored()) try_transform(pressed, relics);
    switch (state) {
      case PlayerState::Stand:    step_stand(held, pressed, relics, start); break;
      case PlayerState::Walk:     step_walk(held, pressed, relics, start); break;
      case PlayerState::Crouch:   step_crouch(held, pressed, relics, start); break;
      case PlayerState::Jump:     step_jump(held, pressed, relics, start); break;
      case PlayerState::Fall:     step_fall(held, pressed, relics, start); break;
      case PlayerState::HighJump: step_high_jump(); break;
      case PlayerState::Hit:      step_hit(held, room); break;
      case PlayerState::Bat:      step_bat(held, pressed, relics); break;
      case PlayerState::UnmorphBat: step_unmorph_bat(room); break;
      case PlayerState::Mist:     step_mist(held, pressed, relics); break;
      case PlayerState::UnmorphMist: step_unmorph_mist(room); break;
      case PlayerState::Wolf:     step_wolf(held, pressed, relics, room); break;
      case PlayerState::UnmorphWolf: step_unmorph_wolf(room); break;
      case PlayerState::Dying:    step_death(); break;
      case PlayerState::Stuck:    step_stuck(held, pressed, room); break;
      case PlayerState::Robbed:   step_robbed(); break;
      case PlayerState::Stone:    step_stone(pressed); break;
      case PlayerState::Grabbed:  vx = vy = 0; break;
      case PlayerState::Spell:    step_spell(held); break;
      case PlayerState::SwordWarp: step_sword_warp(); break;
      case PlayerState::Carried: step_carried(); break;
      case PlayerState::ArmorStand: case PlayerState::ArmorWalk: case PlayerState::ArmorJump: case PlayerState::ArmorHit:
        step_armor(held, pressed, purse.clock);
        break;
    }
  }
  if (state == start && state_timer == timer_before) ++state_timer;
  if (swing.active && swing.data) {
    ++swing.timer;
    if (!can_swing() || state == PlayerState::Hit) swing.active = false;
  } else if (swing.active) {
    if (!can_swing() || state == PlayerState::Hit) swing.active = false;
    else if (++swing.timer >= attacks::BASIC_SWORD.total()) swing.active = false;
    // Walked or knocked off a ledge mid-swing: it finishes as an air swing.
    if (swing.grounded && (state == PlayerState::Jump || state == PlayerState::Fall)) swing.grounded = false;
  }

  if (state == PlayerState::Wolf) {
    wolf_old_flags = ground_code(prev_contact);
    if (wolf_body.angle < 0x600) wolf_body.angle = 0x600;
    if (wolf_body.angle > 0xA00) wolf_body.angle = 0xA00;
  }
  anim.tick();
  if (swing.active && swing.data) finish_data_swing();
  collide(room);
  if (state != PlayerState::Carried && state != PlayerState::SwordWarp && state != PlayerState::Dying && state != PlayerState::Grabbed) undo_throw(room, start_x, start_y);
  if (state == PlayerState::Wolf) update_wolf_body(room);
  chair = 0;
  prev_held = held;
}

// ---------------------------------------------------------------------------
// Collision
//
// Built on classify() (collision.h), which answers "what is at this pixel"
// using the original's collision type codes. Each pass:
//   1. moves horizontally (not into a wall touched last pass; slower uphill)
//      and vertically,
//   2. probes the floor, ceiling and wall sensors,
//   3. resolves the floor, then the ceiling, then the right and left walls,
//      setting contact flags in the original's bit layout (see ContactFlags).
// A sensor inside something solid is moved to its surface only if the pixel
// beyond that surface is open; otherwise it's inside a larger shape and
// another sensor deals with it. On slopes only the two centre floor sensors
// set the height, so the body's centre follows the slope.
// ---------------------------------------------------------------------------
namespace {

using namespace fx_bits;
constexpr uint32_t V_GROUND = 0x1, V_CEILING = 0x2, V_WALL_R = 0x4, V_WALL_L = 0x8, V_LEDGE = 0x20, V_WATER = 0x80;

SlopeKind slope_from_vram(uint32_t v) {
  if (!(v & FLOOR_SLOPE)) return SlopeKind::None;
  const bool left = v & RISES_LEFT;
  if (v & GENTLE) return left ? SlopeKind::Up22L : SlopeKind::Up22R;
  if (v & GENTLER) return left ? SlopeKind::Up11L : SlopeKind::Up11R;
  return left ? SlopeKind::Up45L : SlopeKind::Up45R;
}

}  // namespace

void Player::update_sensors() {
  switch (state) {
    case PlayerState::Bat:
    case PlayerState::Mist:       sense = sensors::SMALL; break;
    case PlayerState::UnmorphBat:
    case PlayerState::UnmorphMist: break;  // grown back by hand, a pixel per frame
    case PlayerState::Crouch:
    case PlayerState::Stuck:      sense = sensors::CROUCHING; break;
    case PlayerState::Wolf:
      if (sub == sub::WOLF_START || sub == sub::WOLF_ENTER) {  // floor grows back by hand
        for (int i = 0; i < 4; ++i) sense.ceiling[i] = sensors::CROUCHING.ceiling[i];
        for (int i = 0; i < 7; ++i) sense.wall[i] = sensors::CROUCHING.wall[i];
      } else {
        sense = sensors::CROUCHING;  // the wolf is as low as a crouching Alucard
      }
      break;
    case PlayerState::UnmorphWolf: break;  // the head rises back by hand
    default:                      sense = sensors::STANDING; break;
  }
}

// Fast movement (2 px/frame or more sideways, or a Gravity Boots jump) is
// resolved as eight small steps of 1/8 the velocity. Afterwards "last
// frame's" flags are those from before the eight steps, as in the original.
void Player::collide(const Room& room) {
  update_sensors();
  // Deep water: the move is made at 3/4 of the speed, and the speed scaled
  // back up by 4/3 after it (as the original does, so rounding can shave a
  // little off).
  const bool slowed = slowed_by_water() && !with_the_fall;
  if (slowed) { vx = vx * 3 / 4; vy = vy * 3 / 4; }
  if (abs_fx(vx) >= fx_from_int(2) || state == PlayerState::HighJump) {
    const ContactFlags before = contact;
    vx >>= 3;
    vy >>= 3;
    for (int i = 0; i < 8; ++i) collide_pass(room);
    vx *= 8;
    vy *= 8;
    prev_contact = before;
  } else {
    collide_pass(room);
  }
  if (slowed) { vx = vx * 4 / 3; vy = vy * 4 / 3; }
  with_the_fall = false;
}

Collider Player::probe(const Room& room, int px, int py) const {
  Collider c = classify(room, px, py);
  if (passes_grates() && (c.effects & MIST_ONLY)) c.effects &= ~BLOCK;
  return c;
}

bool Player::passes_grates() const {
  return state == PlayerState::Mist || (state == PlayerState::UnmorphMist && !mist_grown);
}

// How far up a switch or the like lifts him as he walks into it, in pixels.
constexpr int kStepOnto = 8;

void Player::collide_pass(const Room& room) {
  prev_contact = contact;
  const uint32_t prev = prev_contact.vram;
  uint32_t v = 0;
  const bool mist = passes_grates();
  const bool small_form = state == PlayerState::Bat || state == PlayerState::Mist;      // bat/mist status
  const bool morphed = small_form;                                                        // ignores one-way floors
  const bool transformed = small_form || state == PlayerState::Wolf;

  // 1. Move.
  fx speed = vx;
  const uint32_t slope_bits = prev & 0xF000;
  if (vx < 0 && !(prev & V_WALL_L)) {
    if (slope_bits == 0xC000) speed = speed * phys::SLOPE_45_FACTOR / 16;
    if (slope_bits == 0xD000) speed = speed * phys::SLOPE_22_FACTOR / 16;
    x += speed;
  }
  if (vx > 0 && !(prev & V_WALL_R)) {
    if (slope_bits == 0x8000) speed = speed * phys::SLOPE_45_FACTOR / 16;
    if (slope_bits == 0x9000) speed = speed * phys::SLOPE_22_FACTOR / 16;
    x += speed;
  }
  y += vy;

  auto X = [&] { return fx_floor(x); };
  auto Y = [&] { return fx_floor(y); };

  // 2. Floor sensors, and the floor.
  for (int i = 0; i < 4; ++i) {
    const int px = X() + sensors::FLOOR[i].x, py = Y() + sense.floor[i];
    Collider c = probe(room, px, py);
    if (drop_through_timer && (c.effects & FROM_ABOVE)) {
      if (!(classify(room, px, py + 12).effects & SOLID)) c.effects = 0;  // dropping through
    }
    if (morphed && (c.effects & (FROM_ABOVE | FROM_BELOW))) c.effects = 0;
    floor_col[i] = c;
  }
  [&] {
    int extra = 0, i = 1;
    if (vy == 0 && (prev & V_GROUND) && !small_form) { extra = 4; i = 0; }  // stay stuck to the ground
    for (; i < 4; ++i, extra = 0) {
      Collider& fc = floor_col[i];
      if (fc.effects & FROM_BELOW) continue;
      if (!((fc.effects & SIDE) || vy >= 0 || transformed || abs_fx(vx) >= fx_from_int(2))) continue;
      const int px = X() + sensors::FLOOR[i].x, py = Y() + sense.floor[i];
      const uint32_t kind = fc.effects & (FLOOR_SLOPE | CEIL_SLOPE | SOLID);
      if (kind == SOLID || (kind & CEIL_SLOPE)) {
        if (small_form && !(kind & SOLID)) continue;
        Collider above = probe(room, px, py + fc.top - 1);
        // Something standing on the floor: he walks into a switch, and it lifts
        // him on top if that is no more than a small step up. Nothing of the
        // kind is ever in the way of the floor under it.
        if (above.object) {
          const int rise = 1 - fc.top - above.top;  // from the sensor to its top (the first is `extra` below his feet)
          if ((above.effects & FROM_ABOVE) && !morphed && vy >= 0 && rise - extra <= kStepOnto && !(probe(room, px, py - rise - 1).effects & SOLID)) {
            add_pixels(y, extra - rise);
            v |= V_GROUND;
            return;
          }
          above.effects = 0;
        }
        if (!(above.effects & SOLID)) {  // open above the surface: stand on it
          if ((fc.effects != SOLID && fc.effects != (FROM_ABOVE | SOLID)) || vy >= 0) {
            add_pixels(y, extra + ((kind & CEIL_SLOPE) ? fc.raw_top : fc.top));
            v |= V_GROUND;
            return;
          }
          continue;
        }
        if ((above.effects & (FLOOR_SLOPE | BLOCK)) == (FLOOR_SLOPE | SOLID)) {  // a slope sits on top
          if (i < 2) {
            v |= (above.effects & (RISES_LEFT | GENTLER | GENTLE)) | FLOOR_SLOPE | V_GROUND;
            add_pixels(y, fc.raw_top + above.top - 1 + extra);
            return;
          }
          if (i == 2 && (above.effects & (FLOOR_SLOPE | RISES_LEFT | SOLID)) == (FLOOR_SLOPE | SOLID)) {
            fc.effects = above.effects;
            fc.raw_bottom = fc.raw_top;
          }
          if (i == 3 && (above.effects & (FLOOR_SLOPE | RISES_LEFT | SOLID)) == (FLOOR_SLOPE | RISES_LEFT | SOLID)) {
            fc.effects = above.effects;
            fc.raw_bottom = fc.raw_top;
          }
        }
      }
      if (kind != (FLOOR_SLOPE | SOLID) || i >= 2) continue;
      v |= fc.effects & (FLOOR_SLOPE | RISES_LEFT | GENTLER | GENTLE | SOLID);  // on a slope
      add_pixels(y, extra + fc.top);
      return;
    }
    if (floor_col[1].effects & SINK) {
      v |= 0x11;
      if ((sink_timer++ & 3) == 0) add_pixels(y, 1);
      return;
    }
    if (floor_col[1].effects & WATER) v |= V_WATER;
    if (vy < 0) return;
    // Nothing under the centre: an edge sensor over the high end of a slope
    // that falls away can still catch it.
    if (probe(room, X() + sensors::FLOOR[0].x, Y() + sense.floor[0] + 10).effects & (FLOOR_SLOPE | SOLID)) return;
    for (int k = 2; k < 4; ++k) {
      if ((floor_col[3].effects & FLOOR_SLOPE) && (floor_col[2].effects & FLOOR_SLOPE)) return;
      const Collider& fc = floor_col[k];
      const uint32_t bits = (fc.effects & (RISES_LEFT | GENTLER | GENTLE)) | FLOOR_SLOPE | V_GROUND;
      if (!(fc.effects & FLOOR_SLOPE)) continue;
      const uint32_t want = (k == 2) ? RISES_LEFT : 0;
      const int shift = (k == 2) ? fc.raw_left : fc.raw_right;
      const int reach = (k == 2) ? shift + 8 : 8 - shift;
      const int px = shift + X() + sensors::FLOOR[k].x, py = Y() + sense.floor[k];
      if ((fc.effects & RISES_LEFT) == want) {
        const Collider c = probe(room, px, py);
        if (c.effects & SOLID) { add_pixels(y, c.top); v |= bits; return; }
        continue;
      }
      if (reach <= 0 || !(fc.effects & SOLID)) continue;
      const Collider c = probe(room, px, py + fc.raw_bottom);
      if (c.effects & SOLID) { add_pixels(y, c.top + fc.raw_bottom); v |= bits; return; }
    }
  }();

  // 3. Ceiling sensors, and the ceiling.
  for (int i = 0; i < 4; ++i) {
    Collider c = probe(room, X() + sensors::CEILING[i].x, Y() + sense.ceiling[i]);
    if (morphed && (c.effects & (FROM_ABOVE | FROM_BELOW))) c.effects = 0;
    ceil_col[i] = c;
  }
  [&] {
    auto slope_flags = [](uint32_t e) { return CEIL_SLOPE | V_CEILING | ((e >> 4) & 0x700); };
    for (int i = 1; i < 4; ++i) {
      const Collider& cc = ceil_col[i];
      if (cc.effects & FROM_ABOVE) continue;
      const int px = X() + sensors::CEILING[i].x, py = Y() + sense.ceiling[i];
      const uint32_t kind = cc.effects & (FLOOR_SLOPE | CEIL_SLOPE | SOLID);
      if (kind == SOLID || (kind & FLOOR_SLOPE)) {
        if (small_form && !(kind & SOLID)) continue;
        const Collider below = probe(room, px, py + cc.raw_bottom + 1);
        if (!(below.effects & SOLID)) {  // open below the underside
          if (cc.effects != SOLID || vy <= 0) {
            v |= V_CEILING;
            if (!(v & V_GROUND)) add_pixels(y, (cc.effects & FLOOR_SLOPE) ? cc.raw_bottom : cc.bottom);
            return;
          }
          continue;
        }
        if ((below.effects & (CEIL_SLOPE | BLOCK)) == (CEIL_SLOPE | SOLID)) {  // a sloped ceiling hangs below
          if (i < 2) {
            v |= slope_flags(below.effects);
            if (!(v & V_GROUND)) add_pixels(y, cc.raw_bottom + below.bottom + 1);
            return;
          }
          // (As in the original, these two write to the floor sensors' records.)
          if (i == 2 && (below.effects & (RISES_LEFT | CEIL_SLOPE | SOLID)) == (CEIL_SLOPE | SOLID)) {
            floor_col[2].effects = below.effects;
            floor_col[2].raw_top = floor_col[2].raw_bottom;
          }
          if (i == 3 && (below.effects & (RISES_LEFT | CEIL_SLOPE | SOLID)) == (RISES_LEFT | CEIL_SLOPE | SOLID)) {
            floor_col[3].effects = below.effects;
            floor_col[3].raw_top = floor_col[3].raw_bottom;
          }
        }
        if (!(below.effects & CEIL_SLOPE)) {
          v |= slope_flags(below.effects);
          if (!(v & V_GROUND)) add_pixels(y, cc.raw_bottom + below.bottom + 1);
          return;
        }
      }
      if (kind == (CEIL_SLOPE | SOLID) && i < 2) {
        v |= slope_flags(cc.effects);
        if (!(v & V_GROUND)) add_pixels(y, cc.bottom);
        return;
      }
    }
    if (vy > 0) return;
    if (probe(room, X() + sensors::CEILING[0].x, Y() + sense.ceiling[0] - 10).effects & SOLID) return;
    for (int k = 2; k < 4; ++k) {
      if ((ceil_col[3].effects & CEIL_SLOPE) && (ceil_col[2].effects & CEIL_SLOPE)) return;
      const Collider& cc = ceil_col[k];
      if (!(cc.effects & CEIL_SLOPE)) continue;
      const uint32_t bits = slope_flags(cc.effects);
      const uint32_t want = (k == 2) ? RISES_LEFT : 0;
      const int shift = (k == 2) ? cc.raw_left : cc.raw_right;
      const int reach = (k == 2) ? shift + 8 : 8 - shift;
      const int px = shift + X() + sensors::CEILING[k].x, py = Y() + sense.ceiling[k];
      if ((cc.effects & RISES_LEFT) == want) {
        const Collider c = probe(room, px, py);
        if (c.effects & SOLID) { v |= bits; if (!(v & V_GROUND)) add_pixels(y, c.bottom); return; }
      } else if (reach > 0 && (cc.effects & SOLID)) {
        const Collider c = probe(room, px, py + cc.raw_top);
        if (c.effects & SOLID) { if (!(v & V_GROUND)) add_pixels(y, c.bottom + cc.raw_top); v |= bits; return; }
      }
    }
  }();
  if ((v & V_GROUND) && vy >= 0) clear_fraction(y);
  if ((v & V_CEILING) && vy <= 0) clear_fraction(y);

  // 4. Wall sensors, and the walls.
  for (int i = 0; i < 7; ++i) {
    wall_col[i] = probe(room, X() + sensors::WALL_X, Y() + sense.wall[i]);
    wall_col[i + 7] = probe(room, X() - sensors::WALL_X, Y() + sense.wall[i]);
  }
  const uint32_t WALL_MASK = FLOOR_SLOPE | RISES_LEFT | CEIL_SLOPE | BLOCK;
  [&] {  // right
    const uint32_t wedged = prev & (WALL_MASK | 0x400);
    if (wedged == (FLOOR_SLOPE | BLOCK) || wedged == (CEIL_SLOPE | BLOCK) || wedged == (FLOOR_SLOPE | CEIL_SLOPE | BLOCK)) {
      v |= V_WALL_R;
      return;
    }
    for (int i = 0; i < 7; ++i) {
      const Collider& wc = wall_col[i];
      const uint32_t t = wc.effects & WALL_MASK;
      if (t == (FLOOR_SLOPE | RISES_LEFT | SOLID) || t == (FLOOR_SLOPE | RISES_LEFT | BLOCK) ||
          t == (RISES_LEFT | CEIL_SLOPE | SOLID) || t == (RISES_LEFT | CEIL_SLOPE | BLOCK) ||
          t == (FLOOR_SLOPE | BLOCK) || t == (CEIL_SLOPE | BLOCK) || t == BLOCK) {
        if (!(probe(room, X() + sensors::WALL_X + wc.raw_left - 1, Y() + sense.wall[i]).effects & SOLID)) {
          v |= V_WALL_R;
          add_pixels(x, wc.raw_left);
          return;
        }
      }
      if (!(v & V_GROUND)) {  // in the air, slopes catch on their tall side
        const uint32_t sh = t & (FLOOR_SLOPE | RISES_LEFT | CEIL_SLOPE);
        const uint32_t bottom = wall_col[0].effects, top = wall_col[6].effects;
        if ((sh == FLOOR_SLOPE && i != 0 && ((bottom & CEIL_SLOPE) || !(bottom & (FLOOR_SLOPE | CEIL_SLOPE | SIDE)))) ||
            (sh == CEIL_SLOPE && i != 6 && ((top & FLOOR_SLOPE) || !(top & (FLOOR_SLOPE | CEIL_SLOPE | SIDE))))) {
          v |= V_WALL_R;
          add_pixels(x, wc.raw_left);
          return;
        }
      }
    }
  }();
  [&] {  // left
    const uint32_t wedged = prev & (WALL_MASK | 0x400);
    if (wedged == (FLOOR_SLOPE | RISES_LEFT | BLOCK) || wedged == (CEIL_SLOPE | 0x400 | BLOCK) ||
        wedged == (FLOOR_SLOPE | RISES_LEFT | CEIL_SLOPE | 0x400 | BLOCK)) {
      v |= V_WALL_L;
      return;
    }
    for (int i = 7; i < 14; ++i) {
      const Collider& wc = wall_col[i];
      const uint32_t t = wc.effects & WALL_MASK;
      if (t == (FLOOR_SLOPE | SOLID) || t == (FLOOR_SLOPE | BLOCK) || t == (CEIL_SLOPE | SOLID) ||
          t == (CEIL_SLOPE | BLOCK) || t == (FLOOR_SLOPE | RISES_LEFT | BLOCK) ||
          t == (RISES_LEFT | CEIL_SLOPE | BLOCK) || t == BLOCK) {
        if (!(probe(room, X() - sensors::WALL_X + wc.raw_right + 1, Y() + sense.wall[i - 7]).effects & SOLID)) {
          v |= V_WALL_L;
          add_pixels(x, wc.raw_right);
          return;
        }
      }
      if (!(v & V_GROUND)) {
        const uint32_t sh = t & (FLOOR_SLOPE | RISES_LEFT | CEIL_SLOPE);
        const uint32_t bottom = wall_col[7].effects, top = wall_col[13].effects;
        if ((sh == (FLOOR_SLOPE | RISES_LEFT) && i != 7 &&
             ((bottom & CEIL_SLOPE) || !(bottom & (FLOOR_SLOPE | CEIL_SLOPE | SIDE)))) ||
            (sh == (RISES_LEFT | CEIL_SLOPE) && i != 13 &&
             ((top & FLOOR_SLOPE) || !(top & (FLOOR_SLOPE | CEIL_SLOPE | SIDE))))) {
          v |= V_WALL_L;
          add_pixels(x, wc.raw_right);
          return;
        }
      }
    }
  }();
  if ((v & V_WALL_R) && vx > 0) clear_fraction(x);
  if ((v & V_WALL_L) && vx < 0) clear_fraction(x);

  if (v & FLOOR_SLOPE) v |= V_LEDGE;
  if (!(floor_col[1].effects & SOLID) || !(floor_col[2].effects & SOLID) || !(floor_col[3].effects & SOLID)) v |= V_LEDGE;

  // Derived flags for the rest of the code.
  contact = ContactFlags{};
  contact.vram = v;
  contact.ground = v & V_GROUND;
  contact.ceiling = v & V_CEILING;
  contact.wall_right = v & V_WALL_R;
  contact.wall_left = v & V_WALL_L;
  contact.at_ledge = v & V_LEDGE;
  contact.slope = slope_from_vram(v);
  if (v & CEIL_SLOPE) contact.ceiling_slope = (v & 0x400) ? -1 : 1;
  for (const Collider& c : floor_col) if ((c.effects & FROM_ABOVE) && !c.object) contact.on_platform = true;
}

}  // namespace rq

namespace rq {

bool Player::can_swing() const {
  switch (state) {
    case PlayerState::Stand:
    case PlayerState::Walk:
    case PlayerState::Crouch:
    case PlayerState::Jump:
    case PlayerState::Fall:
      return true;
    default:
      return false;
  }
}

namespace {
// The bare fist: the empty hand's own record names the punch's first player
// animation (0x24 for Alucard; variants follow it like a weapon's) but no
// weapon file, so there is no weapon picture and no hitbox list from the
// disc. A record standing in for that file: the arm swings out, is at full
// stretch for three poses, and strikes at the height each punch is drawn at.
// The boxes are ours, a pixel more all round than what the original strikes
// (EntityUnarmedAttack); attack_box() takes them on to the drawn fist.
// TODO(verify): its sound (the ordinary weapons' swish, 0x60b, here).
const WeaponData::Weapon& fist_weapon(int first_anim) {
  static WeaponData::Weapon w;
  if (!w.present || w.first_anim != first_anim) {
    w = WeaponData::Weapon{};
    w.present = true;
    w.first_anim = first_anim;
    w.sound = 0x60b;
    w.sound_pose = 2;
    enum { None, StandOut, Stand, CrouchOut, Crouch, AirOut, Air, FallOut, Fall, Plunge };
    w.boxes.resize(Plunge + 1);
    w.boxes[StandOut] = {18, -12, 6, 8};
    w.boxes[Stand] = {18, -11, 18, 8};
    w.boxes[CrouchOut] = {11, 5, 6, 8};
    w.boxes[Crouch] = {13, 7, 17, 8};
    w.boxes[AirOut] = {15, -13, 6, 8};
    w.boxes[Air] = {18, -10, 20, 8};
    w.boxes[FallOut] = {7, -10, 13, 8};
    w.boxes[Fall] = {19, 6, 9, 9};
    w.boxes[Plunge] = {21, 12, 12, 10};
    w.poses[0] = w.poses[1] = {None, StandOut, Stand, Stand, Stand, None, None, None, None};
    w.poses[2] = w.poses[3] = {None, CrouchOut, Crouch, Crouch, Crouch, CrouchOut, None, None};
    w.poses[4] = {AirOut, Air, Air, Air, AirOut};
    w.poses[5] = {FallOut, Fall, Fall, Fall, FallOut};
    w.poses[6] = {None, Plunge, None, None, None, None, None, None, None};
  }
  return w;
}
// Only his own pose: no blade to draw and nothing that strikes.
const WeaponData::Weapon& empty_swing(int first_anim) {
  static WeaponData::Weapon w;
  if (!w.present || w.first_anim != first_anim) {
    w = WeaponData::Weapon{};
    w.present = true;
    w.first_anim = first_anim;
  }
  return w;
}
}  // namespace

bool Player::data_swing_for(int item, const WeaponData::Equip*& equip, const WeaponData::Weapon*& wpn) const {
  equip = weapons ? weapons->equip(item) : nullptr;
  wpn = equip ? weapons->weapon(equip->weapon) : nullptr;
  if (equip && !wpn && equip->weapon < 0 && equip->category == item::FIST && equip->player_anim > 0)
    wpn = &fist_weapon(equip->player_anim);
  // Throwing both Heaven Swords is a swing to him, though the file has no
  // blade of its own for it: what flies is all of it (hand_shots_thrown.cpp).
  if (equip && !wpn && equip->weapon >= 0 && equip->kind < 128 && equip->player_anim > 0)
    wpn = &empty_swing(equip->player_anim);
  // Ordinary swings only for now (the original's kinds below 128; thrown,
  // food, medicine and shields behave differently). TODO: special kinds
  // (Shotel, Muramasa, Estoc's lunge...) and two-handed weapons.
  return wpn && equip->kind < 128 && anim.data && anim.data->has(Anim(wpn->first_anim));
}

int Player::swing_first_anim() const {
  const WeaponData::Equip* e = nullptr;
  const WeaponData::Weapon* w = nullptr;
  return data_swing_for(swing.item, e, w) ? w->first_anim : 0;
}

bool Player::swing_locked() const {
  if (!swing.active || !swing.data || !weapons) return false;
  if (swing.failed || swing.kind == kind::HELD_TO_END || swing.kind == kind::TWO_HANDED) return true;
  const WeaponData::Equip* e = weapons->equip(swing.item);
  return e && anim.pose < e->lock;
}

// What is special about some kinds of swing (Equip::kind; the original gives
// each a sub-step of its own in PlayerStepStand, ..Crouch and ..Jump).
namespace {
constexpr Anim kDashInAir = Anim(0x6C);  // a dash that left the ground
}

// A swing begins: the wind-ups, the dashes and the ones that loop.
void Player::begin_swing_kind(uint16_t held, int which, int first_anim) {
  swing.kind = which;
  swing.swaps = which != kind::HELD_TO_END && which != kind::TWO_HANDED &&
                (which < kind::WIND_UP || which > kind::SHORT_WIND_UP || which == kind::FIST_MOVE);
  switch (which) {
    case kind::HELD_TO_END:
      // From the ground only, and always on his feet.
      if (state == PlayerState::Crouch) { const AnimTimer keep = anim; start_stand(0); anim = keep; }
      anim.set(Anim(first_anim + (contact.at_ledge ? 1 : 0)));
      swing.swaps = false;
      vx = 0;
      break;
    case kind::WIND_UP: case kind::WIND_UP + 1: case kind::WIND_UP + 2: case kind::WIND_UP + 3:
    case kind::SHORT_WIND_UP: case kind::HOLD_POSE: case kind::DASH: case kind::LUNGE: case kind::LOOP: {
      const bool air = state == PlayerState::Jump || state == PlayerState::Fall;
      // All but the ones made for the air end up on his feet.
      if (air && (which == kind::LOOP || which == kind::LUNGE)) {
        set_state(PlayerState::Jump, sub::JUMP_FALL);
      } else {
        start_stand(0);
        anim.set(Anim(first_anim + (contact.at_ledge ? 1 : 0)));
      }
      swing.crouch = false;
      if (which == kind::LUNGE && air) anim.set(Anim(first_anim + (contact.at_ledge ? 1 : 0)));
      if (which == kind::DASH || which == kind::LUNGE) {
        check_move_direction(held);
        set_speed_x(which == kind::DASH ? FX(5) : FX(2));
        if (!air) vy = 0;
      } else {
        vx = vy = 0;
      }
      swing.wait = which == kind::SHORT_WIND_UP ? 10 : which == kind::LOOP ? 0x80 : 40;
      break;
    }
    default: break;
  }
}

// Each later frame, before his own step. The clock numbers are the ones of
// the frame before: a pose with 1 frame left moves on this frame.
void Player::step_swing_kind(uint16_t held, uint16_t pressed) {
  if (swing.failed || swing.item < 0) return;
  const uint16_t button = swing.hand ? BTN_ATTACK2 : BTN_ATTACK;
  const bool back = held & (facing_left ? BTN_RIGHT : BTN_LEFT);
  const bool air = state == PlayerState::Jump || state == PlayerState::Fall;
  const bool last = anim.timer == 1;
  switch (swing.kind) {
    case kind::PLAIN: case kind::FIST_MOVE:  // the arm stays out while the button is held
      if (!air && anim.pose == 7 && (held & button)) anim.timer = 2;
      break;
    case 7: case 9:
      if (!air && anim.pose == 6 && (held & button)) anim.timer = 2;
      break;
    case kind::WIND_UP: case kind::WIND_UP + 1: case kind::WIND_UP + 2: case kind::WIND_UP + 3: case kind::SHORT_WIND_UP:
      if (state == PlayerState::Stand && anim.pose == 0) anim.timer = --swing.wait == 0 ? 1 : 2;
      break;
    case kind::DASH: case kind::LUNGE:
      if (last && anim.pose == 4 && (air || !contact.ground) && anim.anim != kDashInAir) {
        // Off the ground: the rest of it is one falling pose.
        if (!air) { const fx keep = vx; set_state(PlayerState::Jump, sub::JUMP_FALL); vx = keep; }
        const AnimTimer keep = anim;
        anim.anim = kDashInAir;
        anim.pose = 5;
        anim.timer = keep.timer;
      }
      break;
    case kind::LOOP: {
      if (swing.wait > 0) --swing.wait;
      const int from = air ? 3 : 4, to = air ? 1 : 2;
      if (last && anim.pose == from && swing.wait) anim.pose = to;
      const bool stop = air ? (pressed & (BTN_DOWN | BTN_UP)) != 0 : (pressed & BTN_DOWN) || back;
      if (stop || anim.pose == from + (air ? 1 : 2)) swing.kind = kind::PLAIN;
      break;
    }
    case kind::HOLD_POSE:
      if (swing.wait > 0) --swing.wait;
      if (last && anim.pose == 6 && swing.wait) anim.timer = 2;
      if (anim.pose == 10 || (pressed & (BTN_DOWN | BTN_UP)) || back) swing.kind = kind::WIND_UP - 3;
      break;
    default: break;
  }
}

// In a swing's first poses on the ground he can still turn round, or go from
// standing to crouching and back at the same point of it.
void Player::step_swing_swap(uint16_t held) {
  const int until = swing.kind == kind::PLAIN || swing.kind == kind::FIST_MOVE ? 2 : 3;
  if (swing.failed || !swing.swaps || anim.pose >= until) return;
  const AnimTimer keep = anim;
  if (state == PlayerState::Stand || state == PlayerState::Walk) {
    check_move_direction(held);
    if (held & BTN_DOWN) {
      start_crouch(sub::CROUCH_HOLD, vx);
      anim = keep;
      anim.anim = Anim(swing_first_anim() + 2);
    }
  } else if (state == PlayerState::Crouch) {
    check_move_direction(held);
    if (!(held & BTN_DOWN) && !low_ceiling) {
      start_stand(vx);
      anim = keep;
      anim.anim = Anim(swing_first_anim() + (contact.at_ledge ? 1 : 0));
    }
  }
}

// How fast a standing swing slows him down: the dashes slide on.
fx Player::swing_drag() const {
  const bool dash = swing.active && swing.data && (swing.kind == kind::DASH || swing.kind == kind::LUNGE);
  return dash && anim.pose < 5 ? FX(1.0 / 16) : phys::GROUND_DECEL;
}

// A dash and a lunge scuff up dust behind his feet every other frame, but
// only on the ground and until six poses before he may move again. The frame
// that starts one raises none. (PlayerStepStand, sub-steps 0x57 and 0x5B.)
void Player::raise_dash_dust() {
  constexpr int kSettling = 6;
  if (!swing.active || !swing.data || swing.timer == 0 || !contact.ground || !(effect_clock & 1)) return;
  if (swing.kind != kind::DASH && swing.kind != kind::LUNGE) return;
  const WeaponData::Equip* e = weapons ? weapons->equip(swing.item) : nullptr;
  if (e && anim.pose + kSettling < e->lock) cue_effect(maker::PUFF, 1);
}

// Throwing something lets the rest of him carry on: only standing still (or,
// for hand weapons, crouching) does he strike a pose, and not over a swing.
bool Player::strike_pose(const Order& o, bool stays_down) {
  threw = true;
  if (swing_locked() || !anim.data) return false;
  int pose = -1;
  finish_rising(stays_down);
  if (state == PlayerState::Stand) pose = o.anim + (contact.at_ledge ? 1 : 0);
  else if (state == PlayerState::Crouch && o.crouch_pose) pose = o.anim + 2;
  if (pose < 0 || !anim.data->has(Anim(pose))) return false;
  // Landing, he strikes it once and then gets up, however fast he throws.
  if (landing_crouch() && anim.anim != Anim::DiveLand && anim.anim != Anim::HardLand) return false;
  anim.set(Anim(pose));
  swing = Swing{};
  swing.active = swing.data = true;
  swing.item = -1;
  swing.id = ++swing_count;
  swing.crouch = state == PlayerState::Crouch;
  swing.grounded = contact.ground;
  throw_anim = pose;
  return true;
}

// ---------------------------------------------------------------------------
// His spells. What they throw is in hand_shots.cpp; he holds a pose.
// ---------------------------------------------------------------------------

void Player::start_spell(int which) {
  swing.active = false;
  guarding = false;
  set_state(PlayerState::Spell, 0);
  vx = vy = 0;
  spell = which;
  beam = 0;
  vanished = spell_let_go = false;
  int pose = 1;
  if (which == spell::DARK_METAMORPHOSIS) pose = 0xBA;
  if (which == spell::SOUL_STEAL) pose = 0xDA;
  if (which == spell::SUMMON_SPIRIT) pose = 0xF0;
  if (which == spell::TETRA_SPIRIT || which == spell::SWORD_BROTHERS) pose = 0xF1;
  anim.set(Anim(pose));
}

void Player::step_spell(uint16_t held) {
  spell_let_go = false;
  const bool posed = anim.data && anim.data->has(anim.anim);
  const bool over = posed ? anim.timer < 0 : state_timer >= 60;
  if (spell != spell::HELLFIRE) {
    vx = vy = 0;
    if (spell == spell::SOUL_STEAL) spell_let_go = posed ? anim.pose == 7 && anim.timer == 1 : state_timer == 30;
    if (!over) return;
    if (spell == spell::SUMMON_SPIRIT || spell == spell::TETRA_SPIRIT || spell == spell::SWORD_BROTHERS) start_crouch(sub::CROUCH_HOLD, 0);
    else start_stand(0);
    return;
  }
  // Hellfire: gone while the beam is shut (he can be steered along the floor
  // meanwhile), then back with his arms out.
  bool done = beam == -1;
  switch (sub) {
    case 0: vx = 0; if (beam == 1) sub = 1; break;
    case 1:
      vx = 0;
      if (check_move_direction(held) && !contact.at_ledge) set_speed_x(FX(3));
      if (beam == 2) { vx = 0; anim.set(Anim(0x3D)); sub = 2; }
      break;
    case 2:
      check_move_direction(held);
      if (beam == 3) {
        anim.set(Anim(0x3C));
        state_timer = 0;
        sub = 3;
        done = held & BTN_DOWN;
      }
      break;
    default:
      spell_let_go = posed ? anim.pose == 10 && anim.timer == 1 : state_timer == 30;
      if (over && (posed || state_timer >= 60)) done = true;
      break;
  }
  if (done) {
    vanished = false;
    start_stand(0);
    if (anim.data && anim.data->has(Anim(0x3D))) anim.set(Anim(0x3D));
  }
}

void Player::start_carried() {
  constexpr int kRaisesCard = 0xF4;
  swing.active = false;
  vx = vy = 0;
  set_state(PlayerState::Carried, 0);
  warp_over = false;
  if (!anim.data || anim.data->has(Anim(kRaisesCard))) anim.set(Anim(kRaisesCard));
}

void Player::step_carried() {
  vx = vy = 0;
  if (warp_over) start_stand(0);
}

void Player::step_sword_warp() {
  vx = vy = 0;
  if (sub == 0) { if (warp_over) sub = 1; return; }
  if (++sub > 16) start_stand(0);
}

// The original's choice of swing animation, from what the player is doing.
void Player::start_data_swing(uint16_t held, const WeaponData::Equip& e, const WeaponData::Weapon& w, int item,
                              int hand) {
  int variant = 0;
  switch (state) {
    case PlayerState::Walk:
      vx /= 2;  // half the speed, then the standing slowdown (C-style truncation)
      start_stand(vx);
      variant = contact.at_ledge ? 1 : 0;
      break;
    case PlayerState::Stand:
      vx /= 2;
      variant = contact.at_ledge ? 1 : 0;
      break;
    case PlayerState::Crouch:
      variant = 2 + ((held & (BTN_LEFT | BTN_RIGHT)) ? 1 : 0);
      // Rising out of the crouch: the standing swing instead, unless a low
      // ceiling keeps him down.
      if (finish_rising(true)) variant = contact.at_ledge ? 1 : 0;
      // The swing takes the landing's place (the original gives it a sub-step
      // of its own): he rises as soon as it lets him. Left as a landing, which
      // waits for its animation to end, he stayed down for as long as the
      // button was held or pressed again.
      if (landing_crouch()) sub = sub::CROUCH_HOLD;
      break;
    case PlayerState::Jump:
    case PlayerState::Fall:
      variant = 4;
      if (vy > 0) {
        ++variant;
        const bool down = e.kind == 0 ? (held & (BTN_LEFT | BTN_RIGHT)) && (held & BTN_DOWN) : (held & BTN_DOWN);
        if (down) ++variant;
      }
      break;
    default:
      return;
  }
  // Red Rust (the original's kind 13) fumbles one swing in eight: Alucard
  // stumbles with a grunt and the weapon can't hit.
  // The Muramasa (29) fumbles the same way while its attack is below 11 (the
  // game says so in its order).
  // Cursed, he fumbles with everything.
  const bool fumble = (cursed || (ordered ? order.fumble : e.kind == 13 && (swing_roll & 7) == 0)) &&
                      anim.data->has(Anim(0xB5)) && anim.data->has(Anim(0xB6)) && anim.data->has(Anim(0xB7));
  if (fumble) {
    if (state == PlayerState::Fall) state = PlayerState::Jump;
    anim.set(Anim(state == PlayerState::Crouch ? 0xB6 : (state == PlayerState::Jump ? 0xB7 : 0xB5)));
    swing_sound = sfx::VO_ALU_PAIN_A;
  } else {
    anim.set(Anim(w.first_anim + variant));
  }
  swing = Swing{};
  swing.failed = fumble;
  swing.active = true;
  swing.data = true;
  swing.item = item;
  swing.hand = hand;
  swing.id = ++swing_count;
  swing.crouch = state == PlayerState::Crouch;
  swing.grounded = contact.ground;
  if (!fumble) begin_swing_kind(held, e.kind, w.first_anim);
}

// A sub-weapon's throw: its animation, held like a swing (no turning, no
// walking; in the air he keeps going). Not from a crouch (up and down can't
// both be held). TODO(verify): the original's own throwing poses in the air.
bool Player::shield_in_hand(int hand) const {
  const WeaponData::Equip* e = weapons ? weapons->equip(hand ? weapon_item2 : weapon_item) : nullptr;
  return e && e->shield();
}

namespace {
constexpr Anim kGuard = Anim(0x63), kGuardAtLedge = Anim(0x64), kGuardCrouch = Anim(0x65);
}

void Player::end_guard() {
  if (!guarding) return;
  guarding = false;
  // Out of the guard pose; any other animation (walking, jumping) goes on.
  if (anim.anim == kGuard || anim.anim == kGuardAtLedge) anim.set(contact.at_ledge ? Anim::StandAtLedge : Anim::StandIdle);
  else if (anim.anim == kGuardCrouch) anim.set(Anim::CrouchHold);
}

// The guard (shield.h). Started by a press of the shield hand's button when
// he could swing; ended by letting go, a swing, a hit, leaving the forms
// that can swing or the shield being knocked away.
// TODO(verify): whether the original lets the other hand swing during a
// guard (here a swing ends it) and whether walking keeps it (here it does:
// the shield's own animations follow the walk, see shield.cpp).
void Player::update_guard(uint16_t held, uint16_t pressed, bool swing_started) {
  guard_started = false;
  if (guarding) {
    const uint16_t button = guard_hand ? BTN_ATTACK2 : BTN_ATTACK;
    if (!(held & button) || !shield_in_hand(guard_hand) || hit_pending || !can_swing() || swing_started ||
        swing.active || shield_lost)
      end_guard();
    return;
  }
  if (hit_pending || shield_lost || !can_swing() || swing.active) return;
  for (int h = 0; h < 2; ++h) {
    if (!(pressed & (h ? BTN_ATTACK2 : BTN_ATTACK)) || !shield_in_hand(h)) continue;
    guarding = true;
    guard_hand = h;
    guard_started = true;
    const auto pose = [&](Anim a) { if (!anim.data || anim.data->has(a)) anim.set(a); };
    finish_rising(held & BTN_DOWN);
    if (state == PlayerState::Stand) {
      vx = 0;
      pose(contact.at_ledge ? kGuardAtLedge : kGuard);
    } else if (state == PlayerState::Crouch) {
      sub = sub::CROUCH_HOLD;
      pose(kGuardCrouch);
    }
    return;
  }
}

bool Player::start_throw(int anim_id) {
  if (state == PlayerState::Crouch) return false;
  if (anim.data && !anim.data->has(Anim(anim_id))) return false;
  if (state == PlayerState::Walk && contact.ground) { vx = 0; start_stand(0); }
  if (anim.data) anim.set(Anim(anim_id));
  swing = Swing{};
  swing.active = true;
  swing.data = true;
  swing.item = -1;
  swing.id = ++swing_count;
  swing.grounded = contact.ground;
  throw_anim = anim_id;
  threw = true;
  return true;
}

// After the animation has moved on: the sound, and the end of the swing
// (its animation finished, or something else replaced it).
void Player::finish_data_swing() {
  const WeaponData::Equip* e = nullptr;
  const WeaponData::Weapon* w = nullptr;
  const int a = int(anim.anim);
  if (swing.item < 0) {  // a throw: over when its animation ends or something replaces it
    if (!anim.data) {  // without your disc's animations: a stand-in 16 frames
      if (swing.timer >= 16) { swing.active = false; if (state == PlayerState::Stand) start_stand(vx); }
      return;
    }
    if (a != throw_anim) { swing.active = false; return; }
    if (anim.timer != -1) return;
    swing.active = false;
    if (state == PlayerState::Stand) start_stand(vx);
    return;
  }
  if (swing.failed) {
    if (a < 0xB5 || a > 0xB7) { swing.active = false; return; }
  } else if (!data_swing_for(swing.item, e, w) ||
             ((a < w->first_anim || a >= w->first_anim + 7) && anim.anim != kDashInAir)) {
    swing.active = false;
    return;
  }
  if (!swing.failed && anim.pose == w->sound_pose && anim.timer == 1 && w->sound) swing_sound = w->sound;
  if (anim.timer != -1) return;
  swing.active = false;  // finished: back to the ordinary poses
  if (state == PlayerState::Stand) start_stand(vx);
  else if (state == PlayerState::Crouch) { sub = sub::CROUCH_HOLD; anim.set(Anim::CrouchHold); }
  else if (state == PlayerState::Jump) {  // back to falling, or to the end of the rise
    const bool falling = vy > FX(1);
    sub = falling ? sub::JUMP_FALL : sub::JUMP_RISE;
    anim.set(falling ? Anim(31) : Anim::JumpFall);
  } else if (state == PlayerState::Fall) {
    anim.set(Anim::Fall);
  }
}

int Player::swing_damage() const {
  // STAND-IN: the weapon's attack value alone. The original adds strength
  // and other bonuses and takes off the enemy's defence.
  if (swing.data && weapons)
    if (const WeaponData::Equip* e = weapons->equip(swing.item)) return e->attack;
  return damage::SWORD;
}

bool Player::swing_hits() const {
  if (swing.data) return swing.active && !attack_box().empty();
  const AttackSpec& a = attacks::BASIC_SWORD;
  return swing.active && swing.timer >= a.startup && swing.timer < a.startup + a.active;
}

Rect Player::attack_box() const {
  if (swing.active && swing.data) {
    // The weapon's hitbox for the player's current pose; past the end of its
    // list the weapon is gone.
    const WeaponData::Equip* e = nullptr;
    const WeaponData::Weapon* w = nullptr;
    if (swing.failed || !data_swing_for(swing.item, e, w)) return Rect{};
    const int variant = int(anim.anim) - w->first_anim;
    if (variant < 0 || variant > 6) return Rect{};
    const auto& list = w->poses[variant];
    if (anim.pose < 0 || anim.pose >= int(list.size())) return Rect{};
    const WeaponData::Box& b = w->boxes[list[size_t(anim.pose)]];
    if (b.w <= 0 || b.h <= 0) return Rect{};
    // The Star Flail's move reaches 14 px further at full stretch.
    constexpr int kStarFlailMove = 5 * WeaponData::PER_FILE + 1;
    const int further = e->weapon == kStarFlailMove && (anim.pose == 6 || anim.pose == 7) ? 14 : 0;
    Rect box{b.x - b.w, b.y - b.h, 2 * b.w + further, 2 * b.h};
    // A punch strikes as far as the fist is drawn (the owner's word, Dec 29
    // 2026): to the front edge of the pose's frame, a number like the box
    // itself, so it is the same with and without the pictures.
    constexpr int kLongestArm = 44;
    if (e->category == item::FIST && anim.data) {
      const int f = anim.frame();
      if (f >= 0 && f < int(anim.data->frames.size()) && anim.data->frames[size_t(f)].w > 0) {
        const PlayerAnimData::Box& drawn = anim.data->frames[size_t(f)];
        box.w = std::max(box.right(), std::min(drawn.x + drawn.w, kLongestArm)) - box.x;
      }
    }
    return place(box, fx_floor(x), fx_floor(y), facing_left);
  }
  if (swing.data || !swing_hits()) return Rect{};
  const AttackSpec& a = attacks::BASIC_SWORD;
  return place(swing.crouch ? a.crouch_box : a.box, fx_floor(x), fx_floor(y), facing_left);
}

Rect Player::hurtbox() const {
  if (vanished && state == PlayerState::Spell) return Rect{};
  const int cx = fx_floor(x), cy = fx_floor(y);
  const int hb = anim.hitbox();
  if (anim.data && anim.data->has(anim.anim) && hb >= 0 && hb < int(anim.data->hitboxes.size())) {
    // The pose's own box; a pose without one can't be hit (the mist, the
    // moment of changing form), as in the original.
    const PlayerAnimData::Box b = anim.data->hitboxes[size_t(hb)];
    if (b.w <= 0 || b.h <= 0) return Rect{};
    const int hx = facing_left ? cx - b.x : cx + b.x;
    return Rect{hx - b.w, cy + b.y - b.h, b.w * 2, b.h * 2};
  }
  // Without your disc's data: the mist can't be hit, anything else by the
  // collision sensors' box.
  if (state == PlayerState::Mist || state == PlayerState::UnmorphMist) return Rect{};
  const int top = sense.ceiling[1], bottom = sense.floor[1];
  return Rect{cx - sensors::WALL_X, cy + top, sensors::WALL_X * 2 + 1, bottom - top};
}

int Player::spike_in_him(const Room& room) const {
  constexpr int REACH = 4;
  const int column = fx_floor(x) >> 4, row = fx_floor(y) >> 4, middle = column * 16 + 8;
  const Rect him = hurtbox();
  if (him.empty()) return -1;
  for (int at = row - 1; at <= row + 1; ++at) {
    const int code = room.code(column, at);
    if (code >= col::SPIKES && code < col::SPIKES + 4 && overlaps(him, Rect{middle - REACH, at * 16 + 8 - REACH, REACH * 2, REACH * 2}))
      return middle;
  }
  return -1;
}


// ---------------------------------------------------------------------------
// Stuck: turned back into Alucard in a gap too low to stand in
// ---------------------------------------------------------------------------

int Player::ceiling_level(const Room& room) const {
  static constexpr int kProbeY[4] = {0, -8, -16, -22};
  const int cx = fx_floor(x), cy = fx_floor(y);
  for (int i = 0; i < 4; ++i)
    for (int dx : {0, 4, -4}) {
      const Collider c = classify(room, cx + dx, cy + kProbeY[i]);
      if (c.object) continue;  // only the room's own tiles keep him down (not the lift cage's roof)
      if ((c.effects & (fx_bits::SOLID | fx_bits::FROM_ABOVE)) == fx_bits::SOLID) return i + 1;
    }
  return 0;
}

// The end of turning back after the growing sensors met both floor and
// ceiling: with the ceiling at the two lowest levels the player is stuck
// ("What?"); otherwise just crouching.
void Player::end_unmorph_stuck(const Room& room) {
  const int level = ceiling_level(room);
  const bool pinned = level >= 1 && level <= 2;
  if (!pinned) return start_crouch(sub::CROUCH_HOLD, 0);
  vx = vy = 0;
  sound = sfx::VO_ALU_WHAT;
  set_state(PlayerState::Stuck, 0);
  anim.set(Anim::StuckWhat);
}

void Player::start_robbed() {
  swing.active = false;
  guarding = false;
  set_state(PlayerState::Robbed, 0);
  vx = vy = 0;
  anim.set(Anim(0x33));
}

// The original's PlayerStepUnk48: the reeling pose plays out (it ends by
// holding its last pose), then the cry and back to standing.
void Player::step_robbed() {
  vx = vy = 0;
  const bool ended = anim.data ? anim.timer < 0 : state_timer >= 45;
  if (!ended) return;
  sound = sfx::VO_ALU_WHAT;
  start_stand(0);
}


void Player::start_grabbed() {
  swing.active = false;
  guarding = false;
  hit_pending = false;
  set_state(PlayerState::Grabbed, 0);
  vx = vy = 0;
  anim.set(Anim(0x37));
}

// Let go, he drops as from a blow, still in the same pose, and lands in a crouch.
void Player::end_grabbed() {
  if (state == PlayerState::Grabbed) set_state(PlayerState::Hit, sub::HIT_AIR);
}


// ---------------------------------------------------------------------------
// Turned to stone (decomp: dra/71830.c PlayerStepStoned). Thrown up (4 px a
// frame, 2 if he was in the air) and back 1.25 px, he lands as a statue with
// a thud: one of two standing poses, or one time in 64 crouched. Each tap of
// a direction, or a hit, is a wriggle: he rocks for 16 frames (the tilt
// from player.stone_wobble), and the last breaks him out into the ground
// stagger. Turned to stone at 0 HP, he starts to crumble 32 frames after landing
// (player_death.cpp).
// Crouched, nothing can hit him.
// ---------------------------------------------------------------------------
namespace {
const GameTable<int16_t> kStoneWobble("player.stone_wobble", 16);
constexpr int STONE_FLY = 1, STONE_STILL = 2, STONE_ROCK = 3;
constexpr fx STONE_GRAVITY = FX(44.0 / 256);
}  // namespace

void Player::petrify(int wriggles, int roll, bool doomed) {
  swing.active = false;
  guarding = false;
  hit_pending = false;
  stuck = false;
  transform_stage = 0;
  bat_drift = 0;
  mist_grown = false;
  wolf_body.reset();
  set_state(PlayerState::Stone, STONE_FLY);
  vy = contact.ground ? FX(-4) : FX(-2);
  vx = facing_left ? FX(1.25) : FX(-1.25);  // backwards
  anim.set(Anim::HitAir);
  tint = 0x19E;  // TODO(verify): the original's colour effect while he turns (PAL_CC_STONE_EFFECT)
  stone_wriggles = wriggles;
  stone_shake = -1;
  stone_tilt = 0;
  stone_doom = doomed ? 0x20 : 0;
  // The picture: one of the two standing poses, or (1 in 64) crouched;
  // at 0 HP always the first.
  stone_look = doomed ? 0 : (roll ? (roll & 1) : 2);
  stone_struck = stone_crumbled = false;
  if (invincible_timer < 4) invincible_timer = 4;
}

void Player::step_stone(uint16_t pressed) {
  const bool struck = stone_struck;
  stone_struck = stone_thud = false;
  stone_tapped = struck || (pressed & (BTN_UP | BTN_DOWN | BTN_LEFT | BTN_RIGHT));
  const auto keep_safe = [this](int frames) { if (invincible_timer < frames) invincible_timer = frames; };
  switch (sub) {
    case STONE_FLY: {
      keep_safe(4);
      const bool near_top = vy < phys::APEX_HIGH && vy > phys::APEX_LOW;
      vy += (near_top ? phys::HIT_GRAVITY_APEX : phys::GRAVITY) / (water_depth >= phys::WATER_LIGHT_DEPTH ? 4 : 1);
      if (vy > phys::MAX_FALL_SPEED) vy = phys::MAX_FALL_SPEED;
      if (!(vy >= 0 && contact.ground)) break;
      vx = vy = 0;
      sound = sfx::STOMP_HARD_B;  // the stomp and dust of any fall after a blow, under the stone's own
      land_sound = sfx::WALL_DEBRIS_B;
      stone_thud = true;
      cue_effect(maker::BURST);
      static constexpr Anim kLooks[3] = {Anim::StoneA, Anim::StoneB, Anim::StoneCrouched};
      cue_effect(maker::SHELL);
      cue_effect(stone_look == 2 ? maker::LOW_CLOUD : maker::CLOUD, stone_look == 2 ? 7 : 3);
      anim.set(kLooks[stone_look]);
      tint = 0x19E + (stone_look == 1 ? 1 : 0);
      sub = STONE_STILL;
      break;
    }
    case STONE_STILL: {
      if (!contact.ground) {
        vy += water_depth > 0x28 ? STONE_GRAVITY / 4 : STONE_GRAVITY;
        if (vy > FX(7)) vy = FX(7);
        keep_safe(4);
        break;
      }
      if (!prev_contact.ground) { land_sound = sfx::WALL_DEBRIS_B; stone_thud = true; }
      vy = 0;
      if (stone_doom > 0) {
        if (--stone_doom == 0) {
          stone_crumbled = true;
          die(DeathBy::Stone, hit_from_right);
          start_death();
          return;
        }
        keep_safe(4);
        break;
      }
      if (stone_tapped) {
        --stone_wriggles;
        stone_shake = 0x10;
        sound = sfx::STONE_MOVE_B;
        if (stone_wriggles <= 0) {
          // The same dust from all three statues: the original asks which one
          // he was only once his pose has changed, so the crouched one's own
          // burst (maker 32) is never seen.
          cue_effect(maker::CLOUD, 3);
          anim.set(Anim::StoneBreak);
          land_sound = sound;  // the stone moves as he cries out
          sound = sfx::VO_ALU_PAIN_A;
          tint = 0;
          stone_tilt = 0;
          set_state(PlayerState::Hit, sub::HIT_GROUND);
          vx = 0;
          return;
        }
        cue_effect(maker::RUBBLE, stone_look == 2 ? 8 : 3);
        cue_effect(stone_look == 2 ? maker::LOW_DUST : maker::WALL_DUST, stone_look == 2 ? 7 : 3);
        keep_safe(0x1C);
        sub = STONE_ROCK;
      }
      break;
    }
    case STONE_ROCK:
      if (--stone_shake < 0) { sub = STONE_STILL; stone_tilt = 0; break; }
      stone_tilt = kStoneWobble.loaded() ? kStoneWobble[stone_shake & 15] >> 4 : 0;
      break;
  }
  if (stone_look == 2 && sub != STONE_FLY) keep_safe(4);  // crouched: nothing reaches him
}

// Stuck, following the original: drops if the floor goes; otherwise, once the
// "What?" pose has played, rises as far as the ceiling allows, and crouches
// once there's crouching room. Tapping a direction struggles.
void Player::step_stuck(uint16_t held, uint16_t pressed, const Room& room) {
  const int cx = fx_floor(x), cy = fx_floor(y);
  int floor_hits = 0;
  for (int dx : {0, 4, -4})
    if (classify(room, cx + dx, cy + 0x19).effects & fx_bits::SOLID) ++floor_hits;
  if (contact.ground) ++floor_hits;  // TODO: the original also needs its 0x40 sensor flag here
  check_move_direction(held);
  if (floor_hits == 0) {
    set_state(PlayerState::Fall, 0);
    anim.set(Anim::Fall);
    vx = 0;
    vy = FX(2);
    return;
  }
  const bool timed = anim.data && anim.data->has(anim.anim);
  switch (sub) {
    case 0:
      // The pose finishes (the built-in stand-in holds for half a second).
      if (anim.timer == -1 || (!timed && state_timer >= 30)) {
        anim.set(Anim::StuckRise);
        sub = 1;
      }
      break;
    case 1: {
      if (pressed & (BTN_UP | BTN_DOWN | BTN_LEFT | BTN_RIGHT)) {
        anim.set(Anim::StuckStruggle);
        sound = sfx::VO_ALU_ATTACK_A;
        sub = 0;
        state_timer = 0;
        break;
      }
      if (!timed) {  // the built-in stand-in has no rising poses
        if (low_ceiling != 1 && low_ceiling != 2) start_crouch(sub::CROUCH_HOLD, 0);
      } else if (hold_under_ceiling() && low_ceiling >= 3) {
        // Room to crouch: the rising pose carries on as the crouch's
        // shuffle step, which settles into the crouch.
        set_state(PlayerState::Crouch, sub::CROUCH_SQUEEZE);
      } else if (low_ceiling == 0 && anim.timer < 0) {
        // TODO(verify): the original has no branch for a clear ceiling here
        // (the rising pose just ends); Requiem crouches once it has.
        start_crouch(sub::CROUCH_HOLD, 0);
      }
      break;
    }
  }
}

}  // namespace rq
