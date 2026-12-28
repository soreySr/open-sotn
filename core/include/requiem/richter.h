#pragma once
// Richter in the throne room (decomp: src/boss/bo6 richter.c his moves and
// his mind, us_39144.c what starts each move, us_3E79C.c his weapons;
// src/ric for the parts he shares with the playable Richter).
//
// He is a player character: his mind (think) presses buttons and his body
// answers them, much as Alucard's answers yours. The flow:
//   - Alucard walks in and they talk (richter_scene.h). Shaft's orb appears
//     over Richter and he opens with the cross item crash.
//   - Near, he whips, ducks, slides, leaps or dashes out of a corner; far
//     off he throws the cross, the axe or the holy water. A spell from
//     Alucard is answered with the axe crash.
//   - At half his strength he laughs and his whip catches fire for good;
//     from then on he also kicks out of slides and uses the hydro storm,
//     the bible and the agunea.
//   - Beaten, he falls: the bad ending. If the orb is broken instead (only
//     seen and struck with the Holy Glasses on), he is set free.
// The original also gives him the high jump, the daggers and a flame whip
// item crash, but nothing in his mind ever asks for them: left out.
//
// The room is one screen, so room and screen positions are the same.
#include <array>
#include <cstdint>
#include <vector>

#include "requiem/fixed.h"

namespace rq {

struct Enemy;
struct EnemyContext;

namespace ric {

constexpr int BOSS_MUSIC = 0x336;
constexpr int FLOOR = 179, CEILING = 40, LEFT_WALL = 8, RIGHT_WALL = 248;

// What his mind presses.
enum Pad : uint16_t { LEFT = 1, RIGHT = 2, UP = 4, DOWN = 8, JUMP = 16, ATTACK = 32, CRASH = 64, DASH = 128 };

enum class Move : uint8_t {
  Stand, Walk, Run, Crouch, Jump, Fall, Slide, Kick, Dash, Hurt, Fallen,
  Hover,   // held in the air by the axe or cross crash
  Storm,   // the hydro storm
  Point,   // the bible and agunea crashes
  Laugh,   // half his strength gone
  Freed,
};
// What his hands are doing.
enum class Arms : uint8_t { None, Whip, Hold, Throw, Crash, Dash };

// The sub-weapon or item crash asked for.
enum class Weapon : uint8_t { Axe, HolyWater, Cross, Bible, Agunea };

// RicArm's params (low byte); the rest counts copies.
enum Arm : int {
  A_LINK, A_DASH, A_SLIDE, A_KICK, A_CROSS, A_FLASK, A_FLAME, A_AXE, A_STORM, A_CRASH_AXE, A_PILLAR, A_GREAT_CROSS,
  A_BOOK, A_BEAM, A_AGUNEA,
};
// RicFx's params (low byte).
enum Fx : int { F_PUFF, F_FLAME, F_SHARD, F_SHARD_PUFF, F_HAND };

constexpr int LINKS = 8;      // the whip's own links; its other seven are drawn between them
constexpr int COPIES = 6;     // his fading copies

// Things drawn without a picture: specks, rings of light, sweeps of colour.
struct Light {
  enum Kind : uint8_t { Speck, Ring, PowerRing, Sweep, White } kind = Speck;
  uint8_t look = 0, size = 1;
  int age = 0, life = 1;
  fx x = 0, y = 0, vx = 0, vy = 0, fall = 0;
  int r = 0, g = 0, b = 0, fade = 4;
};
struct Link { fx x = 0, y = 0, was_x = 0, was_y = 0, vx = 0, vy = 0; int reach = 0x500, wait = 0; };
struct Copy { int x = 0, y = 0, frame = 0, bright = 0, tint = 0; bool flip = false; };

}  // namespace ric

struct RichterFight {
  bool active = false;
  // Told by the game each frame.
  uint32_t* cues = nullptr;     // the scene's flags (g_CutsceneFlags)
  bool glasses = false;         // Alucard wears the Holy Glasses
  // Asked of the game.
  int script = -1;              // a talk to start: 0 before the fight, 1 half his strength, 2 fallen, 3 freed
  bool spare = false;           // nothing hurts Alucard this frame
  bool shake = false;
  enum class End : uint8_t { None, Fallen, Freed } end = End::None;
  int music = -1;               // -1 the talk's own; else this track

  // His body.
  ric::Move move = ric::Move::Stand;
  ric::Arms arms = ric::Arms::None;
  int sub = 0;                  // the move's own step
  int anim = 0;                 // where his poses are in ric.anims
  int rest_frame = 0;
  uint16_t pad = 0, held = 0, tapped = 0;
  ric::Weapon asked = ric::Weapon::Cross;
  bool ground = true, wall_left = false, wall_right = false, ceiling = false;
  bool ran = false, hopping = false, still = false, bumped = false, keep_speed = false;  // how this jump began
  int walk_again = 0, run_wait = 0, coyote = 0, tint_left = 0, shimmer = 0, safe = 0, no_copies = 0;
  int tint = 0x8220;
  int knocked = 1;              // the side a blow throws him to
  bool crash_done = false;
  bool struck_him = false;      // his slide kick has landed
  bool flame = false;           // his whip burns (half his strength gone)
  int whip_glow = 0, whip_wait = 0, rattle = 0, aim = 0;
  std::array<ric::Link, ric::LINKS> links{};
  std::array<ric::Copy, ric::COPIES> copies{};
  int copy_at = 0;
  int dissolve = 0;             // steps left of his fading away
  int red = 0x80, others = 0x80;  // his colours as he fades

  // His mind.
  int plan = 0, stage = 0, wait = 0;
  int last_hp = 0, half = 0;
  int scene = 0;                // how far a scripted scene is

  // Shaft's orb.
  bool orb_out = false, orb_broken = false;
  int shade = 0, shade_wait = 0;  // Shaft's shade: 0 not yet, 1 there, 2 going, 3 gone
  int shade_dim = 0, shade_w = 0x100, shade_h = 0x100;

  std::vector<ric::Light> lights;

  bool cue(uint32_t bit) const { return cues && (*cues & bit); }
  void start() { *this = RichterFight{}; active = true; }
  uint32_t hash() const;
};

// One frame of the fight's entities (EnemyKind::Richter .. ShaftOrb).
void update_richter_entity(Enemy& e, EnemyContext& c);

namespace ric {
// richter_weapons.cpp: what his body calls on.
void swing_whip(Enemy& me, RichterFight& f, EnemyContext& c);       // a new swing
void move_whip(const Enemy& me, RichterFight& f, EnemyContext& c);  // each frame while his hands hold it
void reach_out(const Enemy& me, RichterFight& f, EnemyContext& c, Arm arm);  // his body as a weapon
bool throw_weapon(const Enemy& me, RichterFight& f, EnemyContext& c);
void start_crash(const Enemy& me, RichterFight& f, EnemyContext& c, Weapon w);
void puffs(const Enemy& me, EnemyContext& c, int style, int count);  // 0 at his feet, 1 a skid, 2 the slide's, 5 the run's
void flames(const Enemy& me, EnemyContext& c, int count);
void specks(RichterFight& f, EnemyContext& c, int look, fx x, fx y);
void glow(RichterFight& f, Light::Kind kind, int look, fx x, fx y, int life);
void step_lights(RichterFight& f);
void update_arm(Enemy& e, RichterFight& f, EnemyContext& c);
void update_effect(Enemy& e, RichterFight& f, EnemyContext& c);
void update_orb(Enemy& e, RichterFight& f, EnemyContext& c);
void call_orb(const Enemy& me, RichterFight& f, EnemyContext& c);
const Enemy* boss_of(const EnemyContext& c);
}  // namespace ric

}  // namespace rq
