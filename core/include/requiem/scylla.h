#pragma once
// Scylla and her Wyrm, in the flooding rooms below the Underground Caverns
// (stage bo3; decomp: src/boss/bo3/).
//
// The rooms, in the order Alucard meets them:
//   - The Wyrm's room (bo3_01): as he comes near, its three gates drop and a
//     Wyrm (a head on a body of eleven joints) lunges at him from the wall
//     until it is beaten, once and for all.
//   - The passage (bo3_02): a gate drops behind him and the water starts to
//     rise, a pixel every four frames, up through the ceiling.
//   - Scylla's room (bo3_00): the water has followed him into its pits. She
//     waits in the wall with her wolf's head and tentacles; three more Wyrms
//     come out beside her. Beaten, she burns, the gates rise, a Life Max Up
//     drops and the water drains away.
//   - The room behind her (bo3_03) holds an item.
// The water, the gates and the fight's flags last as long as he stays in the
// stage; that she and the Wyrm were beaten is kept with the save.
//
// The fight's entities (EnemyKind::Scylla .. ScyllaDebris) are in scylla.cpp,
// their special drawing in render_scylla.cpp.
#include <cstdint>
#include <string>
#include <vector>

#include "requiem/water_effects.h"

namespace rq {

struct Room;
struct Enemy;
struct EnemyContext;

namespace scylla {
// ScyllaFight::flags, what the entities tell one another.
constexpr uint32_t ON = 1, DOWN = 2, TENTACLES_BURN = 4, TENTACLES_GONE = 8, WOLF_BURNS = 0x10, WOLF_GONE = 0x20,
                   OVER = 0x40;
constexpr int BEATEN_EVENT = 5;       // her place in Status::time_attack
constexpr int BOSS_MUSIC = 0x31D;     // "Festival of Servants"
constexpr int CAVERN_MUSIC = 0x30B;   // "Crystal Teardrops"
constexpr int PRIZE_X = 0xC0, PRIZE_Y = 0x80;
constexpr int FULL = 0xD0;            // how high the water rises, px
constexpr int REST = 0xD8;            // the surface before it does, room y
constexpr int GATE_HALF_W = 16, GATE_HALF_H = 32, GATE_OFF = 8;  // what a moving gate pushes with
constexpr int WYRM_JOINTS = 11;       // between its root and its head
constexpr int WYRM_HEAD = WYRM_JOINTS + 1;
}  // namespace scylla

struct ScyllaFight {
  uint32_t flags = 0;       // scylla:: bits
  uint32_t gates = 0;       // bit n: gate n is to be down
  bool boss_beaten = false, wyrm_beaten = false;  // as the castle remembers (the game copies them in and out)
  bool met = false;         // the fight has begun (the game marks her met)
  bool prize_due = false;   // the game drops the Life Max Up this frame
  int music = scylla::CAVERN_MUSIC;  // what plays now (0 quiet)

  std::vector<WaterMark> splashes;   // rocks meeting the water this frame (the game takes them)

  int level = 0;            // how far the water has risen
  int moved = 0;            // and moved this frame, px down the screen
  bool stirred = false;     // it has moved at all

  // Into one of the stage's rooms.
  void enter(const Room& room);
  // One frame, after the entities.
  void update(int player_x);

  // The stage's water areas (WaterEffects::read), at their present height.
  std::vector<WaterArea> water() const;
  // How high (room y) the row of the caverns' surface and tint tables is
  // drawn (cavern_scenery.h), or `y` for one the water here doesn't move.
  int surface_y(int row, int y) const;
  int tint_y(int row, int y) const;

  uint32_t hash() const;

 private:
  enum class Tide : uint8_t { None, Waiting, Starting, Rising, High, Draining, Still };
  Tide tide_ = Tide::None;
  int wait_ = 0;
  bool her_room_ = false, wyrm_room_ = false;
  int passage_top() const;
  int pit_top() const;
};

// The Wyrm at a spot: its root, joints and head, sharing `tag`, in the order
// they update. params 0: the one with its own room; 1-3: Scylla's.
std::vector<Enemy> make_wyrm(const EnemyContext& c, int x, int y, int z, int tag, int params);
// One frame of any of the fight's entities.
void update_scylla_entity(Enemy& e, EnemyContext& c);
// Who takes the blow when this one is struck: the wolf's head's falls on
// Scylla, a joint's or the head's on the Wyrm's root.
bool scylla_part(const Enemy& e);
bool scylla_body(const Enemy& e);
bool is_scylla_kind(const Enemy& e);

}  // namespace rq
