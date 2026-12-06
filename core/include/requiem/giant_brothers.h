#pragma once
// The giant brothers: Gurkha, Hammer and Blade (the second Castle Entrance
// places Gurkha and Blade; Olrox's Quarters all three). Requiem's own code,
// with the original's behaviour as the reference (decomp: src/st/e_gurkha.h,
// e_hammer.h, e_blade.h, giantbro_helpers.h).
//
// Each brother is a jointed body: the brother himself (his pelvis) and a
// limb for every slot of his layout (head, torso, shoulders, upper arms,
// forearms, thighs, shins, feet; Blade also a hip), each a picture hanging
// from its parent joint at a length and turned by an angle, plus his weapon
// held in a hand. The brother plays pose sequences (a pose is a target angle
// for each joint of a list; each step of a sequence turns them there over
// so many frames) and places the joints every frame: while he strides the
// planted shin stays put and the body is placed back from it, so he walks
// by his legs; in the air he hangs everything from his pelvis. Where the
// original solves a two-joint limb for a point (his legs while he stands
// guard, Hammer's back hand on the hammer's haft) so does this.
//
// The limbs are separate enemies sharing the brother's tag: struck, the
// brother takes the hit, and all of him flashes and is stunned together.
// The layouts, pose lists, poses and sequences are game tables read from
// NP3.BIN (enemy.gurkha_rig, enemy.hammer_rig, enemy.blade_rig).
#include "requiem/enemy.h"

namespace rq {

// Updates a brother, one of his limbs or his weapon.
void update_giant_entity(Enemy& e, EnemyContext& c);
// A brother himself (not a limb or weapon).
inline bool is_giant(EnemyKind k) {
  return k == EnemyKind::Gurkha || k == EnemyKind::Hammer || k == EnemyKind::Blade;
}

}  // namespace rq
