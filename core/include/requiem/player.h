#pragma once
#include <array>
#include <cstdint>
#include <vector>
#include "requiem/collision.h"
#include "requiem/combat.h"
#include "requiem/fixed.h"
#include "requiem/hero_effects.h"
#include "requiem/input.h"
#include "requiem/room.h"
#include "requiem/weapons.h"

namespace rq {

// ---------------------------------------------------------------------------
// Movement constants, taken from the decompilation of the original game
// (github.com/Xeeynamo/sotn-decomp, src/dra). This file and player.cpp are our
// own implementation of the rules described there, not a copy of that code.
// ---------------------------------------------------------------------------
namespace phys {
constexpr fx WALK_SPEED         = FX(1.5);
constexpr fx JUMP_AIR_SPEED     = FX(1.5);
constexpr fx FALL_AIR_SPEED     = FX(0.75);       // steering after walking off a ledge
constexpr fx JUMP_VELOCITY      = FX(4.875);
constexpr fx DOUBLE_JUMP_VELOCITY = FX(4.25);     // Leap Stone
constexpr fx LEDGE_DROP_SPEED   = FX(2.0);
constexpr fx GRAVITY            = FX(22.0 / 128);
constexpr fx GRAVITY_APEX       = FX(22.0 / 640); // 1/5 gravity near the apex while jump is held
constexpr fx APEX_LOW           = FX(-1.0 / 8);   // apex window: -1/8 < vy < 3/8
constexpr fx APEX_HIGH          = FX(3.0 / 8);
constexpr fx MAX_FALL_SPEED     = FX(7.0);
constexpr fx JUMP_CUT_SPEED     = FX(1.0);
constexpr fx CEILING_BOUNCE     = FX(0.25);
constexpr fx AIR_DECEL          = FX(1.0 / 16);
constexpr fx GROUND_DECEL       = FX(1.0 / 8);
constexpr fx HARD_LANDING       = FX(6.875);
constexpr fx KEEP_SLIDE_SPEED   = FX(2.0);
constexpr fx BACKDASH_SPEED     = FX(3.5);        // backwards, decays by GROUND_DECEL
constexpr fx SQUEEZE_SPEED      = FX(0.75);       // shuffling along crouched under a very low ceiling
constexpr fx DIVE_KICK_FALL     = FX(6.0);
constexpr fx DIVE_KICK_SPEED    = FX(4.5);
constexpr fx HIGH_JUMP_VELOCITY = FX(12.0);       // Gravity Boots
constexpr fx HIGH_JUMP_SPEED    = FX(3.0);
constexpr fx HIGH_JUMP_SLOW     = FX(6.0);        // upward speed after the launch phase
constexpr fx HIGH_JUMP_DECEL    = FX(3.0 / 8);
constexpr fx HIGH_JUMP_EXIT     = FX(0.5);
constexpr fx CRUNCH_FALL_ACCEL  = FX(1.0 / 16);
constexpr int LEDGE_JUMP_FRAMES   = 8;
constexpr int DROP_THROUGH_FRAMES = 8;
constexpr int COMBO_WINDOW        = 16;           // frames allowed between combo inputs
// Hit reactions by how hard the hit was (decomp: dra/71830.c,
// AlucardHandleDamage). A light hit (damage kind 2) staggers on the ground
// or knocks up and away in the air; a normal one (kind 3) throws the player
// up and back from any stance but a crouch; a big one (kind 4, at least half
// the maximum HP) flings them hard.
constexpr fx HIT_GROUND_KNOCKBACK = FX(2.5);     // kind 2 standing or walking, kinds 2-3 crouching
constexpr fx HIT_AIR_KNOCKBACK  = FX(1.25);       // kind 2 airborne
constexpr fx HIT_AIR_RISE       = FX(2.0);
constexpr fx HIT_THROW_KNOCKBACK = FX(5.0 / 3);   // kind 3
constexpr fx HIT_THROW_RISE     = FX(4.0);        // kind 3 (1 less from a jump or fall)
constexpr fx HIT_FLING_KNOCKBACK = FX(8.0);       // kind 4
constexpr fx HIT_FLING_RISE     = FX(0.5);
constexpr fx HIT_GRAVITY_APEX   = FX(11.0 / 128); // knockback arc: half gravity near the top
// Invincibility: the whole time the hit reaction lasts, then 12 frames more
// (the original keeps its timer at 12 while in the hit state, func_8010E168).
constexpr int INVINCIBLE_AFTER_HIT = 12;
// Water (decomp: dra/692E8.c, 6FDF8.c): deeper than 40 px (12 as the wolf)
// the player moves at 3/4 speed and falls with a quarter of the gravity.
constexpr int WATER_SLOW_DEPTH = 41, WATER_SLOW_DEPTH_WOLF = 13, WATER_LIGHT_DEPTH = 41;
constexpr int SLOPE_45_FACTOR = 10;               // uphill speed factors, over 16
constexpr int SLOPE_22_FACTOR = 13;
}  // namespace phys

// Collision sensors relative to the body centre. The x offsets are fixed;
// the y offsets change with the form (standing, crouching, bat).
namespace sensors {
struct Point { int x, y; };
constexpr Point FLOOR[4]   = {{0, 29}, {0, 25}, {4, 25}, {-4, 25}};
constexpr Point CEILING[4] = {{0, -22}, {0, -22}, {4, -22}, {-4, -22}};
constexpr int WALL_X = 7;
constexpr int WALL_Y[7] = {24, 17, 9, 1, -7, -14, -21};
constexpr int FEET = 25;
constexpr int HEAD = -22;

struct Set {
  int floor[4];
  int ceiling[4];
  int wall[7];
};
constexpr Set STANDING = {{29, 25, 25, 25}, {-22, -22, -22, -22}, {24, 17, 9, 1, -7, -14, -21}};
constexpr Set CROUCHING = {{29, 25, 25, 25}, {0, 0, 0, 0}, {24, 17, 9, 5, 5, 1, 1}};
constexpr Set SMALL = {{8, 8, 8, 8}, {-8, -8, -8, -8}, {7, 0, 0, 0, 0, 0, -7}};  // bat and mist
}  // namespace sensors

// What Alucard has of the castle's relics. A new game starts with none: they
// lie about the castle. (Tests and the developer tools that need to move
// freely ask for the for_testing() set.)
struct Relics {
  bool leap_stone = false;    // double jump (the dive kick comes from the second jump)
  bool gravity_boots = false; // down, up, jump: high jump
  bool soul_of_bat = false;   // bat form
  bool wing_smash = true;     // the bat's charge: a spell, not a relic, so his from the start (it costs MP)
  bool fire_of_bat = false;   // the bat's fireball
  bool echo_of_bat = false;   // the bat's sonar
  bool force_of_echo = false; // sonar becomes stronger, longer and damaging
  bool form_of_mist = false;  // mist form
  bool power_of_mist = false; // mist lasts until you turn back
  bool soul_of_wolf = false;  // wolf form
  bool power_of_wolf = false; // the wolf's dash keeps accelerating, up to 9 px/frame
  bool skill_of_wolf = false; // wolf charge (it costs MP)
  bool cube_of_zoe = false;   // broken candles drop their items
  bool spirit_orb = false;    // shows the damage done to enemies
  bool holy_symbol = false;   // deep water doesn't hurt
  bool faerie_scroll = false; // names the enemies hit
  bool gas_cloud = false;     // the mist poisons what it touches
  std::array<bool, 5> vlad{}; // heart, tooth, rib, ring, eye: STR, CON, INT, LCK, and no curses
  bool jewel_of_open = false;
  bool merman_statue = false;
  bool twin_emblem = false;   // our own: a second sub-weapon, kept in reserve (Status::second_subweapon)
  // The familiars' cards (relics 18-22, in the familiars' own order: bat,
  // ghost, faerie, demon, sword). Found switched off; one on at a time, and
  // the one switched on is the familiar that is out.
  static constexpr int FIRST_CARD = 18;
  static constexpr int TWIN_EMBLEM = 30;  // (after the original's thirty)
  std::array<bool, 5> cards{};
  int familiar() const {  // 0-4, -1 none
    for (int i = 0; i < 5; ++i) if (cards[size_t(i)]) return i;
    return -1;
  }
  void call_familiar(int which) {
    for (int i = 0; i < 5; ++i) cards[size_t(i)] = i == which;
  }
  bool any_card() const { return (found >> FIRST_CARD) & 0x1F; }
  // Which relics have been found (bit n: the original's relic n). The menu
  // lists only these, and switches each on or off (the flags above).
  uint32_t found = 0;
  bool has(int n) const { return n >= 0 && n < 32 && ((found >> n) & 1); }
  void obtain(int n) { if (bool* r = by_number(n)) { *r = n < FIRST_CARD || n >= FIRST_CARD + 5; found |= 1u << n; } }
  // A relic by the original's number (RELIC_SOUL_OF_BAT = 0 ... RELIC_EYE_OF_VLAD
  // = 29), and the Twin Emblem; null for a number that has none.
  bool* by_number(int n);
  const bool* by_number(int n) const { return const_cast<Relics*>(this)->by_number(n); }
  // Those that move him about, for the tests and the test runs: the bat, its
  // fire and echo, the wolf and its charge, the mist, the Cube of Zoe, the
  // Gravity Boots and the Leap Stone.
  static Relics for_testing() {
    Relics r;
    for (int n : {0, 1, 2, 4, 6, 7, 10, 12, 13}) r.obtain(n);
    return r;
  }
};
inline bool* Relics::by_number(int n) {
  switch (n) {
    case 0: return &soul_of_bat;    case 1: return &fire_of_bat;   case 2: return &echo_of_bat;
    case 3: return &force_of_echo;  case 4: return &soul_of_wolf;  case 5: return &power_of_wolf;
    case 6: return &skill_of_wolf;  case 7: return &form_of_mist;  case 8: return &power_of_mist;
    case 9: return &gas_cloud;
    case 10: return &cube_of_zoe;   case 11: return &spirit_orb;   case 12: return &gravity_boots;
    case 13: return &leap_stone;    case 14: return &holy_symbol;  case 15: return &faerie_scroll;
    case 16: return &jewel_of_open; case 17: return &merman_statue;
    case 18: case 19: case 20: case 21: case 22: return &cards[size_t(n - FIRST_CARD)];
    case 25: case 26: case 27: case 28: case 29: return &vlad[size_t(n - 25)];
    case Relics::TWIN_EMBLEM: return &twin_emblem;
    default: return nullptr;
  }
}

namespace bat {
constexpr fx ENTER_DECEL   = 0x480;       // per frame while transforming
constexpr fx ENTER_MAX_VY  = FX(1.25);
constexpr fx HOVER_DECEL   = 0x1200;
constexpr fx STRAIGHT      = FX(1.25);    // speed flying straight
constexpr fx DIAGONAL      = FX(0.875);   // each axis, diagonally up
constexpr fx DIAGONAL_DOWN = FX(1.75);    // vertical speed, diagonally down
constexpr fx DIAGONAL_DECEL = 0xC00;
constexpr fx SMASH_SPEED   = FX(6.0);
constexpr fx SMASH_STEER   = FX(0.125);
constexpr fx SMASH_MAX_VY  = FX(6.0);
constexpr int SMASH_FRAMES = 64;
constexpr int SMASH_INPUT_WINDOW = 20;
constexpr fx FIRE_DECEL_X  = FX(12.0 / 128);  // while shooting and recoiling
constexpr fx FIRE_DECEL_Y  = FX(28.0 / 128);
constexpr fx FIRE_RECOIL   = FX(1.5);         // pushed backwards once the shot is out
constexpr int FIRE_RECOVER_POSE = 8;          // control returns at this pose of the flap loop
constexpr fx UNMORPH_DECEL = FX(0.125);
constexpr fx UNMORPH_HOP   = FX(1.0);
constexpr int UNMORPH_RAISE = 3;          // px lifted when the hop starts
constexpr int TRANSFORM_LOCKOUT = 24;     // frames before another transformation
// The original waits on its transformation visual effect before the form
// can move (going in) and before the hop (coming out). These frame counts
// are worked out from that effect's fade speed; confirm with a recording.
constexpr int ENTER_STAGE_FRAMES = 17;    // per stage, two stages
constexpr int EXIT_STAGE_FRAMES  = 17;
}  // namespace bat

namespace mist {
constexpr fx SPEED          = FX(0.5);         // straight; doubled by Power of Mist
constexpr fx SPEED_DIAGONAL = FX(5.0 / 16);    // each axis
constexpr fx POWER_SPEED    = FX(1.0);
constexpr fx POWER_DIAGONAL = FX(10.0 / 16);
constexpr fx DECEL          = FX(3.0 / 256);   // straight / no input
constexpr fx DECEL_DIAGONAL = FX(2.0 / 256);
constexpr int FRAMES        = 16;              // without Power of Mist, per the original's code
constexpr fx UNMORPH_DECEL  = 0x200;
constexpr fx GRATE_PUSH     = FX(0.75);        // drifting out of a grate when turning back
// Turning back waits for the mist cloud to finish (PlayerStepUnmorphMist
// waits for EntityMist's step 5): once the body has grown back the cloud is
// told to disperse (its step 3, the same frame), counts 25 frames in step 4
// (timer > 0x18) and reaches step 5; the player sees it the frame after.
constexpr int EXIT_FRAMES   = 26;
}  // namespace mist

namespace wolf {
constexpr fx WALK          = FX(1.0);
constexpr fx RUN_START     = FX(2.0);
constexpr fx RUN_ACCEL     = FX(3.0 / 128);
constexpr fx RUN_MAX       = FX(3.0);         // without Power of Wolf
constexpr fx RUN_MAX_POWER = FX(9.0);
constexpr int RUN_WINDOW   = 12;              // frames to press the direction again for a dash
constexpr int SKID_FRAMES  = 24;
constexpr fx SKID_DECEL    = FX(0.125);
constexpr fx IDLE_DECEL    = FX(0.125);
constexpr fx LEDGE_SLIDE   = FX(1);      // backing off a ledge with the hind legs over nothing
constexpr fx JUMP          = FX(3.5);
constexpr fx HIGH_JUMP     = FX(4.875);       // jumping with up held
constexpr fx GRAVITY       = FX(20.0 / 128);
constexpr fx JUMP_DECEL    = FX(16.0 / 128);  // in a jump without the forward direction held
constexpr fx FALL_DECEL    = FX(4.0 / 128);
constexpr fx BONK_SPEED    = FX(5.0);         // hitting a ceiling faster than this stops dead
constexpr fx CRASH_HARD    = FX(5.5);         // into a wall faster than this: thrown out of wolf form
constexpr fx CRASH_RIGHT   = FX(4.0);         // ...faster than this (right) / CRASH_HARD (left): bounced off
constexpr fx WALL_SLOW     = FX(2.5);
constexpr fx CRASH_BOUNCE_X = FX(1.0);
constexpr fx CRASH_BOUNCE_Y = FX(3.5);
constexpr fx CHARGE_SPEED  = FX(5.0);
constexpr fx CHARGE_DECEL  = 0x400;
constexpr fx CHARGE_MAX_ENTRY = FX(3.0);      // can't start a charge from a faster dash
constexpr fx ENTRY_HOP     = FX(1.5);
constexpr fx DROP_SPEED    = FX(2.0);
constexpr int COMBO_WINDOW = 20;
// The time to change (in and out) waits on the original's transformation
// effect; these counts are worked out from that effect's fade speeds.
constexpr int ENTER_FRAMES = 50;
constexpr int EXIT_FRAMES  = 33;
}  // namespace wolf

// Animations, numbered as in the original (the number the game passes when it
// picks an animation). With the original's animation data loaded from your
// disc (PlayerAnimData), every animation plays exactly as in the game: each
// pose's timer counts down, and special entries loop, stop on the last pose,
// or chain to another animation. Without it, the few animations whose length
// changes what the player can do fall back to built-in copies of their
// timing, and the rest just hold their first pose.
enum class Anim : uint16_t {
  // Looking up while up is held; and a peanut caught in the mouth (ours:
  // three pictures of the same, put together as the file is loaded).
  LookUp = 0x00, LookUpAtLedge = 0x01, Munch = 0x100,
  // Standing (the original picks between these by how you came to a stop).
  StandIdle = 0x04, StandAtLedge = 0x03, StandAfterWalk = 0x0E, StandAfterRun = 0x0F,
  StandAfterLand = 0x1D, StandAfterLandAtLedge = 0x1E,
  WalkStart = 0x07,
  CrouchDown = 0x10, CrouchHold = 0x11, StandUp = 0x13, CrouchTurn = 0x14, HardLand = 0x15,
  JumpStraight = 0x16, JumpMoving = 0x1A, JumpMovingTurn = 0x18, JumpStraightTurn = 0x19,
  JumpFall = 0x1B, Fall = 0x1C, DoubleJump = 0x20, HighJump = 0x21, DiveLand = 0x23,
  Crunch = 0x2B, CrunchFall = 0x2D, HitAir = 0x2E, HitAirB = 0x2F, HitAirC = 0x30, HitGround = 0x31, HitThrown = 0x40,
  WallKick = 0x2C, WallCrash = 0x3F, StoneCrumble = 0x3E, Death = 0xC0, DeathInWater = 0xC1,
  BatFly = 0xC3, BatFlapLoop = 0xC4, BatFireball = 0xC9, FormChange = 0xCA, UnmorphMist = 0xCB,
  Backdash = 0xDB,
  ArmorWalk = 0xCD, ArmorStrike = 0xCE, ArmorEase = 0xCF, ArmorJump = 0xD0, ArmorHit = 0xD1,
  StoneA = 0x38, StoneB = 0x39, StoneCrouched = 0x3A, StoneBreak = 0x3B,
  // Stuck after turning back in a gap too low to stand in ("What?").
  StuckWhat = 0xC7, StuckStruggle = 0xC8, StuckRise = 0xF6,
  WolfIdle = 0xDE, WolfIdleAtLedge = 0xDF, WolfWalk = 0xE0, WolfTurn = 0xE1, WolfRun = 0xE2,
  WolfCrouchDown = 0xE3, WolfStandUp = 0xE4, WolfLand = 0xE5, WolfJump = 0xE6,
  WolfLeap = 0xE7,  // jumping while moving, or running off an edge at a dash
  WolfFall = 0xE8, WolfSit = 0xE9, WolfDrop = 0xEA, WolfCharge = 0xED,
  // Sitting on a chair: leaning back (he nods off in it), or upright.
  ChairLean = 0xF2, ChairUpright = 0xF3,
  // Aliases kept for readability where the code means a specific use.
  BackdashEnd = StandAfterWalk, HitAirEnd = Fall, BatRecoil = BatFly,
};

// Which set of frames an animation's poses refer to. As in the original, the
// bat's and the wolf's animations number their frames in sets of their own.
enum class FrameSet : uint8_t { Alucard, Bat, Wolf };
inline FrameSet frame_set_of(Anim a) {
  const unsigned n = unsigned(a);
  if (n >= 0xC2 && n <= 0xC9) return FrameSet::Bat;
  if (n >= 0xDE && n <= 0xEF) return FrameSet::Wolf;
  return FrameSet::Alucard;
}

// The original's animation data for Alucard (durations, which frame each
// pose shows, hitboxes and each frame's box). Loaded by the game from
// content/player/alucard.anim, written by import_player.cpp from your
// own disc; each frame's picture comes from alucard.sprites beside it, if
// present.
struct PlayerAnimData {
  struct Entry { uint16_t duration, pose; };  // pose: frame (low 9 bits), hitbox (next 7)
  struct Box { int16_t x, y, w, h; };          // relative to the body centre, facing right
  // ARGB, row by row, facing right; alpha 0 is transparent. Fills the frame's box.
  // `index`: the same by palette entry (0-15; empty in an older file), for
  // when his colours change.
  struct Picture { int w = 0, h = 0; std::vector<uint32_t> pixels; std::vector<uint8_t> index; };
  // One rectangle of a wolf frame. Raised parts are drawn above the other
  // pieces of the wolf at the same depth (the original lifts them 4 layers).
  struct Part { Box box; bool raised = false; Picture picture; };
  std::vector<std::vector<Entry>> anims;      // by animation number
  std::vector<Box> hitboxes;
  std::vector<Box> frames;                    // by frame number; w == 0: none
  std::vector<Picture> pictures;              // by frame number; w == 0: none
  std::vector<Box> bat_frames;                // the bat's own frames, laid out like frames
  std::vector<Picture> bat_pictures;
  std::vector<std::vector<Part>> wolf_frames; // the wolf's frames, a few parts each
  bool has(Anim a) const { return size_t(a) < anims.size() && !anims[size_t(a)].empty(); }
};

// The wolf is drawn as fourteen pieces besides the player's own frame (the
// front legs): hind legs, body, hip, head, a tail of nine links and the
// chest, each placed, posed and turned every frame from the player's state,
// the way the original's helper objects do it. Hind legs look for the ground
// behind the wolf so the body tilts on slopes and steps. All of this is
// drawing only, except that the wolf sits down once its body is level.
struct WolfBody {
  enum Piece { HindLegs, Body, Hip, Head, Tail0, Chest = Tail0 + 9, PieceCount };
  struct Pose {
    fx x = 0, y = 0;   // where the piece is drawn (its frame is relative to this)
    int frame = 0;     // in the wolf's frame set; 0: not drawn
    int depth = 0;     // relative to the player's frame; higher is in front
    int turn = 0;      // rotation, 4096 to a full turn; clockwise on screen
    int pivot_x = 0, pivot_y = 0;  // rotation centre, relative to x/y facing right
    bool rotates = false;
  };
  // Dash after-images: copies of the wolf left behind, fading over 32 frames.
  struct Trail { int state = 0, timer = 0; bool facing_left = false; int x = 0, y = 0, left = 0, right = 0; };

  int angle = 0x800;        // body tilt; 0x800 is level, larger tips the head up
  int reach = 14;           // distance from the front legs back to the hind legs
  int tail_phase = 0, tail_target = 0;
  int tail_turn[9] = {};
  int head_pose = 4, head_timer = 1, head_frame = 72;
  int trail_count = 0;
  Trail trails[5];
  uint32_t clock = 0;
  Pose pieces[PieceCount];
  // Where he stood when the pieces were placed. They are drawn as far from him
  // as they were from here, so they go along with whatever moves him after:
  // sliding on while he turns back, a lift, the next room.
  fx from_x = 0, from_y = 0;
  bool started = false;

  void reset() { *this = WolfBody{}; }
  // He was moved this far at once (px), into the next room: the copies go along.
  void shift_trails(int dx, int dy) { for (Trail& t : trails) { t.x += dx; t.y += dy; } }
};

struct AnimTimer {
  Anim anim = Anim::StandIdle;
  int pose = 0;
  int16_t timer = 0;
  const PlayerAnimData* data = nullptr;
  void set(Anim a) { anim = a; pose = 0; timer = 0; }
  void tick();
  // The frame and hitbox the current pose shows (data only; -1 without).
  int frame() const;
  int hitbox() const;
};

enum class PlayerState : uint8_t { Stand, Walk, Crouch, Fall, Jump, HighJump, Hit, Bat, UnmorphBat, Mist, UnmorphMist, Wolf, UnmorphWolf, Stuck, Robbed, Stone, Grabbed, Spell, SwordWarp, Carried,
                                   ArmorStand, ArmorWalk, ArmorJump, ArmorHit, Dying };
const char* player_state_name(PlayerState s);

// Sub-states, numbered like the original's where it has numbers.
namespace sub {
constexpr int STAND = 0, STAND_PRESS_UP = 1, BACKDASH = 3, CHAIR_SIT = 4;
constexpr int CROUCH_HOLD = 0, CROUCH_DOWN = 1, CROUCH_STAND_UP = 2, CROUCH_DIVE_LAND = 3, CROUCH_HARD_LAND = 4,
              CROUCH_SQUEEZE = 5;
constexpr int JUMP_RISE = 0, JUMP_FALL = 1, JUMP_DIVE_KICK = 0x70;
constexpr int HJ_LAUNCH = 0, HJ_SLOWING = 1, HJ_CRUNCH = 2, HJ_LOW_HIT = 3, HJ_CRUNCH_FALL = 4;
constexpr int HIT_START = 0, HIT_AIR = 1, HIT_GROUND = 6, HIT_CROUCH = 7;
// Flung by a heavy blow (HIT_FLUNG, or HIT_HURLED: the crash hurts too), and
// what he meets: dashed against a wall, held under a ceiling, his feet
// against a wall.
constexpr int HIT_FLUNG = 2, HIT_DASHED = 3, HIT_CEILING = 5, HIT_WALL = 14, HIT_HURLED = 15;
// Struck down: falling, dissolving; as stone, rocking, then in pieces; gone.
constexpr int DYING_FALL = 1, DYING_DISSOLVE = 2, DYING_STONE = 3, DYING_CRUMBLE = 4, DYING_GONE = 5;
constexpr int BAT_ENTER = 0, BAT_HOVER = 1, BAT_FLY = 2, BAT_SMASH = 3, BAT_FIRE = 4, BAT_FIRE_RECOVER = 5;
constexpr int UNBAT_GROW = 0, UNBAT_WAIT = 1, UNBAT_STUCK = 2;
constexpr int MIST_START = 0, MIST_MOVE = 1;
constexpr int UNMIST_NORMAL = 0, UNMIST_STUCK = 1;
// Wolf sub-states (the original's numbering) and the mode within each.
constexpr int WOLF_START = 0, WOLF_IDLE = 1, WOLF_MOVE = 2, WOLF_CROUCH = 3, WOLF_JUMP = 4, WOLF_FALL = 5,
              WOLF_DROP = 6, WOLF_SLIDE = 7, WOLF_ENTER = 8, WOLF_SWIM = 9;
constexpr int WOLF_TURNING = 0, WOLF_WALKING = 1, WOLF_RUNNING = 2, WOLF_SKIDDING = 3, WOLF_CHARGING = 4;
// In the Axe Lord armor: at ease or striking; knocked back: thrown, flying, lying.
constexpr int ARMOR_EASE = 0, ARMOR_STRIKE = 1;
constexpr int ARMOR_THROWN = 0, ARMOR_FLYING = 1, ARMOR_DOWN = 2;
constexpr int UNWOLF_GROW = 0, UNWOLF_WAIT = 1, UNWOLF_STUCK = 2;
}  // namespace sub

enum class SlopeKind : uint8_t { None, Up45R, Up22R, Up11R, Up45L, Up22L, Up11L };

// Collision results from the latest pass. `vram` holds them in the original's
// bit layout (1 ground, 2 ceiling, 4 right wall, 8 left wall, 0x20 at an edge,
// 0x80 in water, 0x0100-0x0800 sloped ceiling, 0x1000-0x8000 sloped floor);
// the named fields are derived from it.
struct ContactFlags {
  uint32_t vram = 0;
  bool ground = false;
  bool ceiling = false;
  bool wall_right = false;
  bool wall_left = false;
  bool at_ledge = false;
  bool on_platform = false;  // a floor sensor is in a one-way platform tile
  int ceiling_slope = 0;     // +1 / -1: touching a sloped ceiling whose underside rises right / left
  SlopeKind slope = SlopeKind::None;  // slope under the body centre, if standing on one
};

// The kinds of swing that differ from the rest (WeaponData::Equip::kind).
namespace kind {
constexpr int PLAIN = 0, HELD_TO_END = 5, TWO_HANDED = 17, WIND_UP = 19, DASH = 23, LOOP = 24, FIST_MOVE = 25,
              HOLD_POSE = 26, LUNGE = 27, SHORT_WIND_UP = 28;
}

struct Player {
  fx x = 0, y = 0;  // body centre
  fx vx = 0, vy = 0;
  bool facing_left = false;
  PlayerState state = PlayerState::Fall;
  int sub = 0;
  AnimTimer anim;
  uint32_t state_timer = 0;  // frames in the current state (drawing only)

  ContactFlags contact;
  ContactFlags prev_contact;

  bool land_into_walk = false;  // landing goes straight into a walk
  bool apex_float_off = false;  // no slow-gravity hang this jump
  bool air_move_used = false;   // second jump used; dive kick available
  bool no_air_control = false;  // the hop out of bat form can't be steered
  int input_lock_timer = 0;     // frames of ignored input (after a wing smash)
  uint16_t locked_buttons = 0;  // held for him meanwhile

  int ledge_jump_timer = 0;
  int drop_through_timer = 0;
  int high_jump_timer = 0;
  int combo_stage = 0, combo_timer = 0;  // Gravity Boots input: down, up, jump
  uint16_t prev_held = 0;
  bool turned = false;  // turned around this frame
  int invincible_timer = 0;
  // Down from a blow: the crouch it ends in, until he is up again, is part
  // of the hit's recovery, and stays protected like the reaction itself.
  bool hit_landing = false;
  bool landing_crouch() const {
    return state == PlayerState::Crouch && (sub == sub::CROUCH_DIVE_LAND || sub == sub::CROUCH_HARD_LAND);
  }
  bool hit_pending = false;
  // Flung by a heavy blow (sub::HIT_FLUNG ...): frames left at the wall or
  // the ceiling he met; the edge of the world met in flight (the game's word
  // for a wall there); a crash this frame that shakes the picture (1 down, 2
  // sideways), and one that hurts him again.
  int crash_timer = 0, crash_shake = 0;
  bool edge_met = false, crash_hurts = false;
  bool flung() const { return state == PlayerState::Hit && (sub == sub::HIT_FLUNG || sub == sub::HIT_HURLED); }
  // Struck down (player_death.cpp). What killed him decides his colours; the
  // rest is how far it has got, for the drawing: his tilt (4096 a turn), and
  // frames of dissolving or crumbling.
  enum class DeathBy : uint8_t { Blow, Fire, Thunder, Ice, Water, Stone };
  void die(DeathBy by, bool from_right);
  void rise_again();  // raised by the Life Apple
  bool dead_and_gone() const { return state == PlayerState::Dying && sub == sub::DYING_GONE; }
  bool death_pending = false, death_held = false;  // held: he waits, frozen, to be raised
  DeathBy death_by = DeathBy::Blow;
  int death_turn = 0, death_age = 0, death_dissolve = 0;
  AnimTimer death_pose;  // the statue he was, as it falls to pieces
  // The Axe Lord armor (player_armor.cpp): a shape of its own, that walks,
  // jumps and strikes, and is knocked over by every hit.
  bool armored() const { return state >= PlayerState::ArmorStand && state <= PlayerState::ArmorHit; }
  void put_on_armor();
  void take_off_armor();
  bool armor_struck = false;   // a stroke begins this frame
  int armor_tilt = 0, armor_down = 0, armor_flash = 0;
  Rect armor_axe() const;      // what the stroke hits, room px (empty: nothing)
  // Carried off by the Library Card's light: held as he is until `warp_over`.
  void start_carried();
  bool spike_proof = false;  // spikes don't hurt (the Spike Breaker worn; set by the game each frame)
  // Turned to stone (the original's Player_StatusStone, PlayerStepStoned):
  // wriggles left before he breaks out, the frames a wriggle shakes him,
  // his tilt while it does (4096 a turn), which stone picture (0, 1, or 2
  // the crouched one), and, turned to stone at 0 HP, the frames left once
  // he lands before he crumbles (then `stone_crumbled`).
  int stone_wriggles = 0, stone_shake = -1, stone_tilt = 0, stone_look = 0, stone_doom = 0;
  bool stone_struck = false, stone_crumbled = false, stone_thud = false;
  bool stone_tapped = false;  // this frame, whether or not it counted: the stone cracks (hero_effects.h)
  // The palette he is drawn with: 0 his own, or a palette number (the stone
  // greys, 0x19E and 0x19F).
  int held_picture = 0;  // a scene shows this picture of him instead of his own (0: his own)
  bool cursed = false;   // every swing fumbles (set by the game from Status::curse)
  int tint = 0;
  // What flies off him this frame (hero_effects.h draws it): asked for as he
  // moves, for the game to pick up. Drawing only.
  std::array<EffectCue, 8> effect_cue{};
  int effect_cues = 0;
  uint32_t effect_clock = 0;
  int bubble_wait = 0;
  void cue_effect(int maker, int kind = 0, int dx = 0, int dy = 0);
  // How tall he is drawn (256 as he is; the Secret Boots make him taller),
  // stretched from 24 px below his centre.
  static constexpr int STRETCH_PIVOT = 0x18;
  int stretch = 0x100;
  // His tilt as drawn (4096 a turn), mirrored when he faces left.
  int tilt() const { return facing_left ? -stone_tilt : stone_tilt; }
  bool hit_from_right = false;
  int hit_kind = 2;           // how hard the queued hit is (see hit())
  // How deep the player stands in water (the original's D_80097448: px from
  // the surface to 25 px below the body's centre; 0 out of water). The game
  // works it out from the stage's water before each update.
  bool with_the_fall = false;  // going down with falling water: it doesn't slow him this frame (cavern_works.cpp)
  int water_depth = 0;
  // Under deep water (the original's D_8009744C): bat and mist end and
  // can't be taken; the wolf only with the Holy Symbol. The game sets it.
  bool deep_water = false;
  // How far past that depth he is (the original's D_8009744C itself, 0 when
  // not that deep). The wolf swims with it above 12 (WOLF_SWIM).
  int deep_depth = 0;
  int wolf_swim_lock = 0;   // frames before the wolf can swim again after jumping out of it
  PlayerState state_when_hit = PlayerState::Stand;

  // Transformations.
  sensors::Set sense = sensors::STANDING;  // current sensor offsets
  int transform_stage = 0;    // progress of the transformation effect
  int transform_wait = 0;     // frames until the effect reaches its next stage
  int transform_lockout = 0;
  // ceiling_level() over Alucard, worked out each frame (the original's
  // unk72): nonzero keeps him from standing up or jumping.
  int low_ceiling = 0;
  bool stuck = false;         // turned back in a gap too small to stand in
  int sound = 0;              // a voice or effect this frame (effect id), 0: none
  int bat_drift = 0;          // px still to drift after turning into a bat from a crouch
  int smash_stage = 0, smash_input_timer = 0, smash_timer = 0;
  bool smash_on_attack = false;  // the bat's wing smash at an attack press (the Doppelganger's)
  int mist_timer = 0;
  int wolf_mode = 0;           // mode within the wolf's current sub-state
  int wolf_run_window = 0;     // a second press within this many frames starts a dash
  int wolf_skid_timer = 0;
  int wolf_idle_timer = 0;     // frames standing still before sitting down
  // A chair he stands at (the original's g_Player.unk14: 1-4, how he sits
  // in it; 0 none). A chair sets it for his next update; he clears it.
  int chair = 0;
  int chair_sleep = 0;         // frames left before he nods off in it (and between nods)
  bool nodded = false;         // he nodded off this frame (a Zzz)
  bool wolf_bark = false;      // attack pressed this frame: the head barks
  WolfBody wolf_body;
  uint32_t wolf_old_flags = 0; // ground/slope flags from three collisions ago (slope launches)
  int qcf_stage = 0, qcf_timer = 0;  // down, down-forward, forward (wolf charge)
  bool qcf_facing_left = false;
  bool mist_grown = false;  // unmorphing from mist: sensors back to full size

  // A swing of the weapon in the right hand. With your disc's weapon data
  // and Alucard's animations loaded, it follows the original (weapons.h):
  // the weapon's own animation, the original's lock, hitboxes per pose.
  // Without them, the stand-in sword (attacks::BASIC_SWORD) runs on its own
  // timer: on the ground it locks movement until it ends; in the air the
  // jump carries on. Getting hit or changing form cancels either.
  struct Swing {
    bool active = false;
    int timer = 0;          // frames since the button press
    uint32_t id = 0;        // a new id per swing: each swing hits an enemy once
    bool grounded = false;  // started on the ground (movement locked; stand-in only)
    bool crouch = false;    // started from a crouch (the low swing; stand-in only)
    bool data = false;      // the original's swing (weapon data loaded)
    int item = 0;           // the item swung (data swings)
    bool failed = false;    // Red Rust's fumble: no hit, committed to the end
    int hand = 0;           // 0 the right hand (attack), 1 the left (attack 2)
    int kind = 0;           // the item's kind (WeaponData::Equip), as the swing goes on
    int wait = 0;           // frames left of a wind-up or a loop in the middle (some kinds)
    bool swaps = true;      // can still go from standing to crouching and back early on
  };
  Swing swing;
  uint32_t swing_count = 0;
  bool swing_hits() const;   // in the swing's active frames
  Rect attack_box() const;   // room px; empty when the swing can't hit
  // Your disc's hand equipment and weapon data (null: the stand-in sword),
  // and the item in the right hand.
  const WeaponData* weapons = nullptr;
  int weapon_item = items::ALUCARD_SWORD;
  int weapon_item2 = items::EMPTY_HAND;  // the left hand's
  int swing_sound = 0;       // effect id to play this frame (data swings), 0: none
  int land_sound = 0;        // a landing's footfall, or a crash into a wall, this frame
  // A random number the game sets before each update (the original's rand()
  // for Red Rust's one-in-eight fumble).
  int swing_roll = 1;
  int swing_damage() const;  // what the current swing deals (STAND-IN formula)
  // Sub-weapons (subweapons.h): the game sets the throwing animation when
  // this frame's attack press throws one (0: an ordinary attack); a throw
  // plays it as a swing with nothing to hit with. `threw` says one started.
  int throw_request = 0;
  uint16_t throw_button = 1 << 5;  // the press that uses it (BTN_ATTACK, or BTN_ATTACK2 for the left hand)
  int throw_anim = 0;
  bool threw = false;
  // What this frame's attack press does, decided by the game (game_hands.cpp)
  // when `ordered`: swing an item (or a special move's record), only strike a
  // throwing pose (standing, or with `crouch_pose` crouching two animations
  // on; nothing in his movement changes), or the sword warp. The Doppelganger
  // and the tests leave `ordered` off: a press then swings what he holds.
  struct Order {
    enum Kind : uint8_t { None, Swing, Pose, Warp } kind = None;
    int item = 0, hand = 0, anim = 0;
    bool crouch_pose = false, fumble = false;
  } order;
  bool ordered = false;
  bool obeyed = false;         // this frame's order was carried out
  // His own spells (hand_shots.h makes what they throw): which one, held
  // still in its pose until it ends. The Hellfire beam tells him what to do
  // (`beam`: 1 he may move unseen, 2 comes back, 3 throws, -1 it failed).
  int spell = 0, beam = 0;
  bool vanished = false;       // inside the beam: not drawn, and can't be hit
  bool spell_let_go = false;   // the pose lets the spell go this frame
  void start_spell(int which);
  // The sword warp: held in its pose while the weapon does the moving, until
  // the game says it is over (`warp_over`), then 16 frames more.
  bool warp_over = false;
  // What is seen of him meanwhile: his shadow, dashing out and back.
  struct Shadow { bool on = false, left = false, solid = false; fx x = 0, y = 0; } shadow;
  bool start_throw(int anim_id);
  bool strike_pose(const Order& o, bool stays_down);
  // Death takes the gear (the original's scripted input 0x10000, its
  // player step 48): he reels in animation 0x33, held still, and when it has
  // played out cries "What?!" and stands again.
  void start_robbed();
  // A boss takes hold of him (the original's PlayerStepBossGrab): held still
  // in animation 0x37 until let go, then he drops into a crouch.
  void start_grabbed();
  void end_grabbed();
  // Turned to stone: `wriggles` taps to break free; `roll` (0-63, the
  // original's rand() % 64) picks the picture; `doomed`: at 0 HP.
  void petrify(int wriggles, int roll, bool doomed);
  // Shields (shield.h): a hand holding one guards while its button is held.
  // Pressing it raises the shield; standing he takes the guard pose
  // (animation 0x63, 0x64 at a ledge, 0x65 crouching) and keeps it until
  // he moves or lets go. Walking, jumping and turning carry on as usual with
  // the shield held out. The game sets `shield_lost` while a knocked-away
  // shield is flying (no guarding until it is gone).
  bool guarding = false;
  int guard_hand = 0;
  bool guard_started = false;  // this frame
  bool shield_lost = false;
  bool shield_in_hand(int hand) const;
  void end_guard();
  bool swing_locked() const; // a data swing before its lock pose: committed
  // Where the player can be hit, in room px: the original's per-pose box when
  // your disc's animation data is loaded, otherwise the collision sensors' box.
  Rect hurtbox() const;
  // The middle (x) of a spike that has reached him, or -1: one in the column
  // of tiles he is in, at his own height or a tile above or below, whose
  // middle 8 px are in his hurtbox. (Nothing reaches the mist.)
  int spike_in_him(const Room& room) const;
  bool can_swing() const;
  // The directions an air swing still reads (left/right in Jump or Fall).
  uint16_t air_dirs(uint16_t held) const {
    return (state == PlayerState::Jump || state == PlayerState::Fall) ? uint16_t(held & (BTN_LEFT | BTN_RIGHT)) : 0;
  }

  // Things the player set off this frame, for the game to spawn as effects.
  bool fired_fireball = false;   // the bat's fireball leaves this frame (the end of its pose)
  bool cast_fireball = false;    // the press that starts it: the game spends its MP
  bool fireball_ready = true;    // set by the game: enough MP for the spell (CastSpell)

  // His MP, lent by the game for the frame: forms and moves spend it here.
  // Left alone (tests, the Doppelganger) it never runs out.
  struct MpPurse {
    int left = 1 << 24;
    uint32_t clock = 0;      // the game's frame count: forms drain by it
    int wing_smash = 0, wolf_charge = 0;  // what the spells cost (the spell table)
    bool smashed = false, charged = false;  // a wing smash, a wolf's charge began this frame
  } purse;
  // Whether `form` (BTN_BAT, BTN_MIST, BTN_WOLF) can be kept up with the MP
  // left; `drain`: take its toll when due. The bat costs 1 a second, the
  // wolf 1 every two, mist 10 every 8 frames (2 every half second with Power
  // of Mist), and none may take the last point.
  bool afford_form(uint16_t form, const Relics& relics, bool drain);
  bool spend_mp(int cost) {  // a spell's: all of it or not at all
    if (purse.left < cost) return false;
    purse.left -= cost;
    return true;
  }
  bool sent_sonar = false;

  // Queue a hit (from an enemy, hazard or the debug button) of a damage kind
  // (2 light, 3 normal, 4 big, 5 big and hurting again as he crashes; 7 and
  // 16-18 as 3, the last two to the right and to the left). It takes effect at the start of the next
  // frame, as in the original.
  void hit(bool from_right, int kind = 2);
  bool slowed_by_water() const;

  void spawn(const Room& room);
  void update(uint16_t held, uint16_t pressed, const Room& room, const Relics& relics);

 private:
  bool data_swing_for(int item, const WeaponData::Equip*& equip, const WeaponData::Weapon*& wpn) const;
  int swing_first_anim() const;
  void start_data_swing(uint16_t held, const WeaponData::Equip& e, const WeaponData::Weapon& w, int item, int hand);
  void begin_swing_kind(uint16_t held, int which, int first_anim);
  void step_swing_kind(uint16_t held, uint16_t pressed);
  void step_swing_swap(uint16_t held);
  fx swing_drag() const;
  void raise_dash_dust();
  void step_spell(uint16_t held);
  void step_sword_warp();
  void step_carried();
  int armor_steps(uint16_t held);
  void armor_pose(PlayerState s, int to_sub, Anim a);
  void armor_strikes();
  void armor_leaps(uint16_t held);
  void step_armor(uint16_t held, uint16_t pressed, uint32_t clock);
  void start_armor_hit();
  void finish_data_swing();
  void update_guard(uint16_t held, uint16_t pressed, bool swing_started);
  int check_move_direction(uint16_t held);
  void set_speed_x(fx speed) { vx = facing_left ? -speed : speed; }
  void decelerate_x(fx amount);
  void set_state(PlayerState s, int sub_state);

  void start_stand(fx keep_vx);
  void start_walk();
  void start_jump(uint16_t held, PlayerState frame_start);
  void start_ledge_fall();
  void start_crouch(int sub_state, fx keep_vx);
  bool finish_rising(bool stays_down);
  void start_backdash();
  void start_double_jump();
  void start_high_jump(uint16_t held);
  void land();

  bool physics(uint32_t flags, uint16_t held, uint16_t pressed, const Relics& relics, PlayerState start);
  bool check_gravity_boots(uint16_t held, uint16_t pressed, const Relics& relics);

  void step_stand(uint16_t held, uint16_t pressed, const Relics& r, PlayerState start);
  void sit();
  void step_walk(uint16_t held, uint16_t pressed, const Relics& r, PlayerState start);
  void step_crouch(uint16_t held, uint16_t pressed, const Relics& r, PlayerState start);
  void step_jump(uint16_t held, uint16_t pressed, const Relics& r, PlayerState start);
  void step_fall(uint16_t held, uint16_t pressed, const Relics& r, PlayerState start);
  void step_high_jump();
  void start_hit();
  void step_hit(uint16_t held, const Room& room);
  void step_flung(const Room& room);
  bool held_by_crash();
  void start_death();
  void step_death();

  bool try_transform(uint16_t pressed, const Relics& relics);
  void step_bat(uint16_t held, uint16_t pressed, const Relics& relics);
  void step_unmorph_bat(const Room& room);
  void step_mist(uint16_t held, uint16_t pressed, const Relics& relics);
  void step_unmorph_mist(const Room& room);
  bool drift_out_of_grate(const Room& room);
  void hop_out_of_form();
  void step_wolf(uint16_t held, uint16_t pressed, const Relics& relics, const Room& room);
  void step_unmorph_wolf(const Room& room);
  // How low the ceiling is over the player (the original's probes 0, 8, 16
  // and 22 px above the body's centre): 1 lowest .. 4, 0 for none that low.
  int ceiling_level(const Room& room) const;
  void end_unmorph_stuck(const Room& room);
  bool hold_under_ceiling();
  bool wolf_hind_unsupported(const Room& room) const;
  void step_stuck(uint16_t held, uint16_t pressed, const Room& room);
  void step_robbed();
  void step_stone(uint16_t pressed);
  void check_qcf(uint16_t held);
  void wolf_idle();
  void wolf_start_moving(uint16_t held);
  void wolf_jump(uint16_t held);
  void wolf_fall();
  void wolf_drop();
  void wolf_crouch();
  void wolf_try_charge(uint16_t held, const Relics& relics);
  void wolf_crash(bool thrown_out, const Room& room);
  void finish_wolf();
  void update_wolf_body(const Room& room);
  void place_hind_legs(const Room& room);
  bool wall_upper_contact(const Room& room) const;
  bool check_wing_smash_input(uint16_t held);
  bool push_out_sideways(const Room& room);
  void undo_throw(const Room& room, fx from_x, fx from_y);
  void update_sensors();

  void collide(const Room& room);
  void collide_pass(const Room& room);
  Collider probe(const Room& room, int px, int py) const;
  bool passes_grates() const;

 public:
  // Sensor readings from the latest collision pass (floor, ceiling, and the
  // seven right then seven left wall sensors).
  Collider floor_col[4];
  Collider ceil_col[4];
  Collider wall_col[14];
  uint32_t sink_timer = 0;
};

}  // namespace rq
