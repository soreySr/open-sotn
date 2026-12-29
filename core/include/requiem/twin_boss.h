#pragma once
// Twin boss fights: two bosses fought together in a sealed room, a ground
// fighter and a flyer that work as a team.
//
// The flow (Requiem's own design, modelled on how the classic games stage
// a two-boss room):
//   - Walking into the room shuts it: stone blocks slide out of the walls
//     and the music stops.
//   - Walking far enough in, or striking either boss, starts the fight and
//     its music.
//   - The ground boss paces at a distance, thrusts its weapon or fires a
//     shot from it, and when struck is knocked up into the air. While it is
//     falling, the flyer may swoop in, carry it to the top of the screen, follow the
//     player and drop it in a stomp that shakes the room. Below a quarter
//     of its HP it loses its weapon and fights bare-handed.
//   - The flyer swoops toward the player, strafes with small shots, lands
//     and fires from the ground. Below half its HP it crashes, recovers in
//     a rage, and from then on flies twice as fast and fires big shots.
//   - With both beaten the blocks slide back, the stage's music returns, a
//     Life Max Up appears, and the room stays won (CastleFlags, the save).
//
// The first meeting (the second Castle Entrance, np3, as the original
// stages it there) is the same pair without the sealed room: no blocks, no
// change of music, no prize. Each waits until the player comes near. The
// ground boss isn't thrown up when struck, only flinches, so the flyer never
// catches it. At a quarter of its HP the ground boss drops its weapon; at
// half of its HP the flyer, if it's near the middle of the screen, crashes and
// rises in a rage. Either one ends the meeting: both turn untouchable, the
// flyer picks its partner up and they fly off upwards, and the castle
// remembers it (CastleFlags::np3_twins) so they never come back here.
//
// Behaviour lives in enemy.cpp (EnemyKind::TwinGround, TwinFlyer and their
// shots); the two talk through a TwinLink the game hands them each frame.
// Without pictures for them, both are drawn as plain stand-in shapes.
#include <cstdint>
#include <vector>
#include "requiem/fixed.h"

namespace rq {

struct Room;

namespace twin {
// TwinLink::flags
constexpr uint32_t DOORS_CLOSED = 1, FIGHT_BEGIN = 2, GROUND_DEAD = 4, FLYER_DEAD = 8, DOORS_OPEN = 16;
// The first meeting: both are leaving; the flyer has started for its partner
// (the castle remembers it from here); they have flown out of sight.
constexpr uint32_t RETREAT = 32, RETREATED = 64, GONE = 128;
constexpr int BOSS_MUSIC = 0x31D;  // the stage's boss theme (its loop follows)
}  // namespace twin

// Where the bosses may go (room pixels). The defaults fit the Alchemy
// Laboratory's boss room (1024 x 512).
struct TwinArena {
  int ground_min_x = 64, ground_max_x = 896;
  int floor_y = 416;                       // the ground boss's centre when standing
  int flyer_min_x = 96, flyer_max_x = 784, flyer_max_y = 420;
  int ground_start_x = 640, ground_start_y = 416;
  int flyer_start_x = 672, flyer_start_y = 352;
  int close_min_x = 24, close_max_x = 968; // the player inside: the room shuts
  int begin_min_x = 544, begin_max_x = 832;// the player this far in: the fight begins
  int prize_x = 128, prize_y = 384;        // where the Life Max Up appears (screen x, room y)
};

// What the two bosses share from frame to frame.
struct TwinLink {
  uint32_t flags = 0;
  TwinArena arena;
  // The ground boss: where it is, which way it faces, its pose, and whether
  // it can be caught (high in a knockback arc) or has lost its weapon.
  fx ground_x = 0, ground_y = 0;
  bool ground_flip = false;
  int ground_pose = 0;
  bool ground_catchable = false;
  bool ground_disarmed = false;
  bool ground_alive = false;
  // The flyer: lifting the ground boss (it holds still and can't act), or
  // carrying it (the game sets its position each frame).
  bool lifting = false;
  bool carrying = false;
  fx carry_x = 0, carry_y = 0;
  bool shake = false;  // the stomp: the game shakes the camera
  bool meeting = false;  // the first meeting (see above), not the sealed-room fight
  uint32_t hash() const;
};

// A stone block that seals the room: slides 16 px out of the wall when the
// room shuts, stands as a solid, and slides back when the fight is won.
struct TwinBlock {
  fx x = 0;
  int y = 0;
  int dir = 1;     // +1 slides right to shut (the left wall's), -1 left
  int step = 0;    // 0 waiting, 1 shutting, 2 shut, 3 opening, 4 gone
  int timer = 0;
  int half = 8;
};

// The fight's manager (one per room visit).
struct TwinBossFight {
  bool active = false;
  int step = 0;            // 0 waiting for the player, 1 shut, 2 starting music, 3 fighting, 4 won, 5 done
  int timer = 0;
  int music = -1;          // -1 the stage's own; 0 silence; else this track
  bool prize_due = false;  // the game drops the Life Max Up this frame
  bool won = false;        // the game records the win in the castle flags
  std::vector<TwinBlock> blocks;
  std::vector<int> sounds;
  TwinLink link;

  // Sets up the fight in a room (blocks on the walls; the bosses are the
  // game's to spawn at link.arena's start points).
  void start(int room_width);
  // Sets up the first meeting: no blocks, the stage's own music, no prize.
  void start_meeting(const TwinArena& arena);
  // The manager's step for the frame, after the entities have run.
  void update(int player_x, uint32_t frame);
  // The shut blocks as solids for the next frame's collision (appended).
  void write_solids(Room& room) const;
  uint32_t hash() const;
};

namespace twin_tuning {
// Ground boss
constexpr fx WALK = FX(0.75);
constexpr int NEAR = 72, FAR = 112;        // keeps between these from the player
constexpr int WALK_TIME = 128;             // frames of pacing before an attack
constexpr fx KNOCK_VY = FX(-4.0), KNOCK_VX = FX(0.5);
constexpr fx KNOCK_GRAV = FX(7.0 / 64);    // the arc's pull (lighter than a fall)
constexpr fx CATCH_BELOW = FX(1.5);        // catchable once rising slower than this
constexpr fx FALL = FX(0.25);
constexpr fx SHOT_SPEED = FX(4.0);
constexpr int SHOT_AHEAD = 68, SHOT_DY = -6;
constexpr int STOMP_PAUSE = 16;
constexpr int DYING_TIME = 64;
// Flyer
constexpr fx FLY_ACCEL = FX(5.0 / 128), FLY_MAX = FX(2.0);
constexpr int APPROACH_TIME = 96, STRAFE_TIME = 80;
constexpr int STRAFE_SIDE = 96, STRAFE_ABOVE = 128;
constexpr fx LAND_FALL = FX(12.0 / 128);
constexpr int GROUND_FIRE_TIME = 64;
constexpr fx SMALL_SHOT = FX(2.5), BIG_SHOT = FX(3.5);
constexpr fx GRAB_ACCEL = FX(0.5), GRAB_MAX = FX(3.5);
constexpr int CARRY_BELOW = 28;            // the ground boss hangs this far under it
constexpr fx LIFT_MAX = FX(-2.0);
constexpr int LIFT_TOP = 16;               // it stops lifting above this row of the SCREEN, not of the room
constexpr int AIM_TIME = 96;
constexpr int RAGE_CYCLES = 6;
// The first meeting
constexpr int MEET_NEAR = 96;              // each starts once the player is this close
constexpr int MEET_MIDDLE = 96;            // the flyer crashes only this near the screen's middle
constexpr int LEAVE_ABOVE = 96;            // gone once this far above the top of the view
constexpr int CRUMBLE_TIME = 96;
}  // namespace twin_tuning

// What a twin entity is showing (its Enemy::frame): the stand-in renderer
// shapes and tints by it, and the weapon reads the ground boss's.
namespace twin_pose {
enum : int {
  P_NONE, P_STAND, P_STEP, P_TAUNT, P_WINDUP, P_THRUST, P_AIM, P_RECOIL, P_HURT, P_STAGGER, P_CLAW_WIND, P_CLAW,
  P_PLUNGE, P_DYING,
  F_GLIDE = 32, F_FLAP, F_SHOOT, F_DROP, F_LAND, F_CROUCH_FIRE, F_BIG, F_CARRY, F_DOWN, F_RAGE, F_CRUMBLE,
  W_HELD = 64, W_THROWN, S_GROW, S_FLY, S_SMALL, S_BIG, S_TRAIL,
};
}  // namespace twin_pose

struct Enemy;
struct EnemyContext;
// One frame of a twin entity (EnemyKind::TwinGround .. TwinTrail).
void update_twin_entity(Enemy& e, EnemyContext& c);
// Once the camera has moved for the frame: a flyer above the row where its
// lift stops comes down to it, with what it carries, so that neither is out
// of sight over the top of the picture. (Not when they leave for good.)
void keep_twins_in_view(std::vector<Enemy>& enemies, TwinLink& link, int cam_y);

}  // namespace rq
