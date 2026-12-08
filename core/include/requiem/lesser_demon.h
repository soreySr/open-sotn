#pragma once
// The Long Library's Lesser Demon fight (decomp: src/st/lib/e_lesser_demon.c
// the demon and its attacks, unk_3B200.c the walls, unk_3B53C.c the fight's
// controller, e_mudman.c the Mudman it calls up).
//
// The flow:
//   - The controller (room object lib_id_41) puts the demon on the floor in
//     the middle of the room and a camera lock over the arena. Walking in far
//     enough (room x 0x170..0x290, y 0x220..0x2C0) starts the fight: eight
//     stone pieces drop one after another, four down each side, each turning
//     its tile solid as it lands, and the boss music starts. Any Flea Armor
//     still in the room falls at once.
//   - The demon walks at Alucard (hopping back from the walls), fires a blast
//     or dives into a punch; or flies up and hovers, dashes, spits poison that
//     rises from the floor as a column, or opens a beam beneath it that calls
//     up a Mudman, a Skeleton or an Ectoplasm.
//   - Beaten, it burns, drops, staggers on and fades. The minions it called
//     fall with it, the walls burst open, the camera is let go, the stage's
//     music comes back, a Life Max Up appears, and the castle remembers.
// Behaviour lives in lesser_demon.cpp; the walls and the demon's attacks are
// enemies of their own kinds that read the fight's flags through EnemyContext.
#include <cstdint>
#include <string>
#include <vector>

namespace rq {

namespace lib_fight {
// EnemyContext::lib_fight: the original's D_us_80181ACC bits, and its wall
// flag D_us_80181AC8 (the walls are down while it is set).
constexpr uint32_t ON = 1, DEMON_DOWN = 2, DEMON_GONE = 4, WALLS = 0x100;
constexpr int BOSS_MUSIC = 0x31D;  // "Festival of Servants" (its loop follows)
// Where the controller puts the demon and the arena's camera lock (room px).
constexpr int DEMON_X = 0x200, DEMON_Y = 0x2A0, LOCK_X = 0x200, LOCK_Y = 0x270, LOCK_PARAMS = 6;
// The demon's steps (Enemy::step).
enum DemonStep { SETUP, DROP, WAIT, WALK, DIVE, HOP, RISE, HOVER, DASH, DESCEND, SPIT, BLAST, SUMMON, DOWN };
}  // namespace lib_fight

// The controller (one per visit, until the demon has been beaten).
struct LibDemonFight {
  bool active = false;
  int step = 0;            // 0 waiting for the player, 1 fighting, 2 the demon down, 3 over
  uint32_t flags = 0;      // lib_fight bits, shared with the entities
  int music = -1;          // -1 the stage's own; else this track
  bool prize_due = false;  // the game drops the Life Max Up this frame
  bool won = false;        // the game records the win in the castle flags
  bool release_camera = false;  // the arena's camera lock lets go (D_us_80181AD0)
  void start();
  void update(int player_x, int player_y);
  uint32_t hash() const { return uint32_t(active) | uint32_t(step) << 1 | flags << 4 | uint32_t(release_camera) << 20; }
};

struct Enemy;
struct EnemyContext;
// One frame of the fight's entities (EnemyKind::LesserDemon .. MudmanPiece).
void update_lib_fight_entity(Enemy& e, EnemyContext& c);
// A Skeleton or Ectoplasm the demon called up (params 0x10): hidden, it
// drops to the floor (with sensors) or not, fades in and flickers, then
// returns true once it may go about its business (the original's
// func_us_801BB8DC). The caller sends it on to its first step.
bool lib_summon_reveal(Enemy& e, EnemyContext& c, const int16_t* sensors);

}  // namespace rq
