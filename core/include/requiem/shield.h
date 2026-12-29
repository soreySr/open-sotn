#pragma once
// Shields: the guard, what it blocks, and the shield knocked out of his hand.
//
// What the original does (its shield programs, weapon files 8, 9, 52...):
// - Holding the shield hand's button guards. The shield is its own object
//   playing animations from its weapon file (weapons.h, `wanim`): raising
//   it (10 standing, 11 crouching), holding it (0 standing, 1 crouching, or
//   one of the air's), lowering it (12, 13). Held, it never plays by itself:
//   its step is his pose. On the ground it is held dead still, walking too
//   (the owner's word, Dec 29 2026; the original has steps for the walk, 5 to
//   9 and 3, that swing it with his arm).
// - While up, its hitbox meets only what is marked as stopped by a shield: a
//   projectile that touches it is hit and destroyed, and that is the whole of
//   the original's block. An enemy's body it passes over: no hurt, no flash,
//   no stagger. Here the shots are told by their kind (breaks_on_shield()).
// - A hit while guarding knocks the shield away: it flies up off his
//   current speed, spinning, falls and blinks out.
//
// - Four of them do more: game_shields.cpp (what they give) and shield_fx.h
//   (what shows).
//
// Requiem's addition (not in the original): blocking blows too. An enemy
// whose box overlaps the shield's more than Alucard's body is stopped there:
// no damage, a recoil, the enemy kept from touching again for a moment. One
// whose box lies mostly on his body hurts him as usual and knocks the shield
// away (a big enemy or a blow from behind). See block_share().
// The enemy isn't hurt by it and doesn't act so (the owner's word, Dec 29 2026).
// TODO(verify): the tuning of the melee block is guesswork, to be tried in
// play: the recoil, the pause before the same enemy can touch again.
#include <cstdint>

#include "requiem/combat.h"
#include "requiem/enemy.h"
#include "requiem/fixed.h"
#include "requiem/weapons.h"

namespace rq {

struct Player;

namespace shield_tuning {
constexpr fx LAUNCH_VY = FX(-3.5);      // knocked away: straight up at first
constexpr fx GRAVITY = FX(20.0 / 128);
constexpr int SPIN = 0x80;               // per frame, 0x1000 a full turn
constexpr int FLY_FRAMES = 64;
constexpr int BLINK_FRAMES = 16;         // blinks for its last frames
// Requiem's melee block.
constexpr fx RECOIL = FX(1.5);           // Alucard slides back this fast (on the ground; slows as he stands)
constexpr int BLOCK_PAUSE = 16;          // frames before the same enemy's touch counts again
}  // namespace shield_tuning

// How much of an attack box lies on the shield and on the body (pixel
// areas). Blocked when it touches the shield at least as much as the body.
struct BlockShare {
  int shield = 0, body = 0;
  bool touches() const { return shield > 0 || body > 0; }
  bool blocked() const { return shield > 0 && shield >= body; }
};
BlockShare block_share(const Rect& attack, const Rect& shield, const Rect& body);

// What an enemy has let fly, that goes to pieces on a raised shield. Not the
// enemy, a part of it or a weapon in its hand.
bool breaks_on_shield(EnemyKind k);

struct ShieldState {
  enum class Phase : uint8_t { Off, Raise, Hold, Lower, Flying };
  Phase phase = Phase::Off;
  int item = 0;          // the equipment id held up
  int weapon = -1;       // its weapon number (WeaponData)
  int anim = 0, step = 0, timer = 0;
  bool done = false;     // a holding animation has reached its end
  bool crouch = false;   // raised (or lowered) crouching
  bool facing_left = false;
  int frame = 0, box = 0;  // this frame's picture and hitbox index
  // Knocked away.
  bool launching = false;  // takes the player's speed on its next update
  fx x = 0, y = 0, vx = 0, vy = 0;
  int angle = 0, life = 0;
  // What it stopped last, for the shields that answer it (game_shields.cpp):
  // a blow it turned away, or a shot it broke. And the Herald Shield's wait
  // before the next heart.
  enum class Stopped : uint8_t { Nothing, Turned, Broken };
  Stopped stopped = Stopped::Nothing;
  int heart_wait = 0;
  void stop(bool broken);

  // After the player's update.
  void update(const Player& p, const WeaponData& data);
  void knock_away(const Player& p);
  bool up() const { return phase == Phase::Raise || phase == Phase::Hold; }
  bool flying() const { return phase == Phase::Flying; }
  bool visible() const;
  // The guard's box in room px (empty unless the shield is up).
  Rect hitbox(const Player& p, const WeaponData& data) const;
  uint32_t hash() const;

 private:
  void play(int index, const WeaponData::Weapon& w);
  void tick(const WeaponData::Weapon& w);
  void hold(const Player& p, const WeaponData::Weapon& w);
};

// Which holding animation goes with his: turning in the air 4, the moving
// jump 2, crouching 1, anything else 0.
int shield_hold_index(const Player& p);

}  // namespace rq
