#pragma once
// Karasuman's fight at the top of the Clock Tower (decomp: src/st/nz1/
// bossfight.c the controller and the sliding doors, e_karasuman.c the boss
// and its attacks).
//
// The flow:
//   - Entering the room (its controller, room object boss_door_trigger)
//     puts Karasuman crouched on the floor in the middle of the room, starts
//     the fight at once, slides a door in from each side (each turning its
//     column of tiles solid once in place) and starts the boss music.
//   - He wakes, spreads his wings and leaps up. Flying, he drifts toward
//     Alucard for 48 frames, then by turns either fans feathers out from
//     his wings or calls up four orbs that home in on Alucard. After either
//     he settles back to the floor, gathers ravens to him, leaps up again
//     and sends them flying out. Struck while flying or settling, he
//     flinches back in a burst of feathers.
//   - Beaten, he bursts into feathers, drops, his ravens scatter from him,
//     and he burns away. The music fades, the doors open, a Life Max Up
//     appears and the castle remembers.
// Behaviour lives in karasuman.cpp; the doors and attacks are enemies of
// their own kinds that read the fight's flags through EnemyContext.
#include <cstdint>

namespace rq {

namespace kara_fight {
// EnemyContext::kara_fight: the original's g_BossFlag bits, and its door
// flag g_bossDoorsLocked.
constexpr uint32_t ON = 1, DOWN = 2, GONE = 4, LOCKED = 0x100;
constexpr int BOSS_X = 128, BOSS_Y = 176;  // where he crouches (room px)
// Where the doors start, off each side (room px), and the columns of tiles
// they fill once in place.
constexpr int DOOR_Y = 128, DOOR_LEFT_X = -8, DOOR_RIGHT_X = 264;
constexpr int BOSS_MUSIC = 0x31D;  // "Festival of Servants"
}  // namespace kara_fight

// The controller (one per visit, until Karasuman has been beaten).
struct KarasumanFight {
  bool active = false;
  int step = 0;
  uint32_t flags = 0;       // kara_fight bits, shared with the entities
  int music = -1;           // -1 the stage's own; 0 quiet; else this track
  bool doors_due = false;   // the game puts the two doors in this frame
  bool prize_due = false;   // the game drops the Life Max Up this frame
  bool won = false;         // the game records the win in the castle flags
  void start();
  void update();
  uint32_t hash() const { return uint32_t(active) | uint32_t(step) << 1 | flags << 5; }
};

struct Enemy;
struct EnemyContext;
// One frame of the fight's entities (EnemyKind::Karasuman .. KaraDoor).
void update_karasuman_entity(Enemy& e, EnemyContext& c);

}  // namespace rq
