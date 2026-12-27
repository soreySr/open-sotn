#pragma once
// The Hippogryph's fight in the Royal Chapel's gallery (decomp: src/boss/bo5
// e_hippogryph.c the boss, its fire, eggs and feathers; e_rbo3door.c the
// gargoyle gates; e_play_boss_music.c).
//
// The flow:
//   - It stands at the gallery's middle until Alucard comes within 128 px.
//     Then the fight is on: the gargoyle gates at both ends drop shut (their
//     columns of tiles solid) and "Death Ballad" starts.
//   - It flaps up and across the gallery, lands, and picks its next move by
//     how far off he is: breathing fire, running at him, charging up into a
//     glide, laying eggs that hatch into birds, or taking off again. Flying
//     far from him it may hover, then swoop down. Struck while standing,
//     rearing or running, it is knocked back.
//   - Beaten, it drops, bursts in feathers, shines out in rays and sparks and
//     fades. A Life Max Up appears in the middle; once it is taken the gates
//     open, the music comes back and the castle remembers.
// (Its code also has a swoop that snatches Alucard up and squeezes him, but
// no move leads to it, so it is left out.)
// Behaviour lives in hippogryph.cpp; the gates and attacks are enemies of
// their own kinds that read the fight's flags through EnemyContext.
#include <cstdint>

namespace rq {

namespace hip_fight {
// HippogryphFight::flags: the fight is on (gates shut); it has been beaten
// (its fire and eggs vanish); its prize is out.
constexpr uint32_t ON = 1, DOWN = 2, PRIZE = 4;
constexpr int BOSS_MUSIC = 0x334;          // "Death Ballad"
constexpr int PRIZE_X = 0x100, PRIZE_Y = 0x80;  // where the Life Max Up appears (room px)
}  // namespace hip_fight

struct HippogryphFight {
  bool active = false;
  uint32_t flags = 0;
  int music = -1;           // -1 the stage's own; 0 quiet; else this track
  bool won = false;         // its prize has been taken: the gates open
  void start() { *this = HippogryphFight{}; active = true; }
  uint32_t hash() const { return uint32_t(active) | flags << 1 | uint32_t(won) << 8; }
};

struct Enemy;
struct EnemyContext;
// One frame of the fight's entities (EnemyKind::Hippogryph .. HipGate).
void update_hippogryph_entity(Enemy& e, EnemyContext& c);

}  // namespace rq
