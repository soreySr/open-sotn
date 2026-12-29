#pragma once
// The Doppelganger: Alucard's double, met in the Outer Wall's boss room
// (BO4). He is a second Player, with Alucard's own moves and physics, whose
// buttons come from a small mind of his own instead of a pad. What he does
// follows the original (decomp: boss/bo4, DopplegangerThinking and the
// Dop_* steps); the structure here is Requiem's.
//
// A blow of stone turns him into a statue, as it does Alucard: he rocks free
// in eight taps, and each blow on him counts as one.
//
// The room (the original's EntityUnkId1B and EntityUnkId18-1D):
//   - Walking in, Alucard is walked a little way from the door, and stone
//     blocks drop one by one into both doorways and seal them.
//   - Near the middle of the room he is turned back from any other form and
//     held still for a while. A door in the far wall opens, layer after
//     layer; a light swells to white and the Doppelganger stands in it.
//     As the hold ends his theme starts and the fight is on.
//   - Beaten, he is thrown back, drawn into the middle of the room and
//     dissolves. The time attack records it (so the way in never leads here
//     again), the stage's music returns, the door closes and a Life Max Up
//     appears; the blocks slide out of the doorways.
//
// His moves: he walks at Alucard and keeps near him, cuts at him when close
// with one of two blades of light (low when ducking), throws knives from further off, jumps clear when
// Alucard swings or ducks, leaps at him when he is above or throwing
// things, backs off with a backdash, and, cornered against a wall, turns
// into a bat and charges across the room with a wing smash. When Alucard
// casts a spell he turns to mist until it passes.
//
// He is drawn with Alucard's own pictures (his stage's palette 0x200), the
// room from the stage's sprite set 15 (render_doppelganger.cpp); without
// pictures, as a plain stand-in shape over his body's box.
#include <array>
#include <cstdint>
#include <string>
#include <vector>
#include "requiem/fixed.h"
#include "requiem/after_images.h"
#include "requiem/hero_lights.h"
#include "requiem/mist_cloud.h"
#include "requiem/player.h"
#include "requiem/transform_fx.h"

namespace rq {

struct Room;
struct Enemy;
struct EnemyContext;
struct WeaponData;

namespace dop {
constexpr int BOSS_MUSIC = 0x31D;   // his theme (its loop follows)
constexpr int STAGE_MUSIC = 0x313;  // the Outer Wall's, back once he is beaten
constexpr int DEFEAT_EVENT = 2;     // the time attack's event (TIMEATTACK_EVENT_DOPPLEGANGER_10_DEFEAT)
// What his entity shows (Enemy::frame).
enum Pose : int { P_NONE, P_BODY, P_DYING, P_DISSOLVING };
}  // namespace dop

// A stone block that seals a doorway: drops into place, stands as a solid,
// and slides out sideways once the fight is over.
struct DopBlock {
  int x = 0;           // middle across (room px)
  fx y = 0, vy = 0;    // middle down, as its picture is drawn from
  fx slide = 0;        // how far it has slid out
  int target = 0;      // where its middle comes to rest
  int dir = 0;         // which way it slides out (-1 left, +1 right)
  int step = 0;        // 0 waiting, 1 shaking, 2 falling, 3 in place, 4 sliding out, 5 gone
  int timer = 0;
  bool armed = false;  // the block before it has landed
};

// A layer of the door in the far wall: pairs that part outward, upright
// and sideways in turn, the next pair fading in as one opens.
struct DopDoorPiece {
  int pair = 0;        // 1-5
  bool reverse = false;// the second of the pair: parts the other way
  int step = 0;        // 0 waiting, 1 shaking, 2 charging, 3 parting, 4 spinning away, 5 gone
  int timer = 0;
  int charge = 0;      // the lightning colour climbing (0-9)
  fx dist = 0, speed = 0;
  int opacity = 0x80;
  int turn = 0;        // how it lies (4096 a turn): on its side in odd pairs; it spins as it flies off
  int size = 0x100;    // its scale (0x100: as is)
  int flicker = 0;     // frames it has been moving: its two pictures alternate
  bool armed = false;
  int dx() const;      // where it has moved to (px from the door's middle)
  int dy() const;
};

struct DopFight {
  bool active = false;
  int x = 256, y = 128;   // the room's middle, where the door and the light are
  int room_w = 512;

  // The way in: Alucard walked in from the door, then the blocks.
  int enter_step = 0;     // 0 off, 1 walking in, 2 sealing, 3 sealed
  int enter_timer = 0;
  uint16_t enter_dir = 0;
  std::array<DopBlock, 8> blocks{};

  // The room's own steps (EntityUnkId18).
  int step = 0;           // see doppelganger.cpp
  int timer = 0;
  int hold = 0;           // frames the player's buttons stay held (the original's demo_timer)
  uint16_t pad = 0;       // the buttons the player is given while held
  std::array<DopDoorPiece, 10> door{};
  int light_step = 0, light = 0;  // the light in the doorway: its step and brightness (8-248)
  int flash = 0;          // the white flash as he appears (fading)
  bool lit = false;       // he has come: the doorway stays white, then a disc of turning colours
  int phase = 0, turning = 0;  // the disc's pulse and its colours' turn (4096 a turn)
  int swirl = 0;          // the swirl round the door (0 off; then frames; -1 over)
  int swirl_fade = 0;     // and its shrinking once he stands there
  int music = -1;         // -1 the stage's own; 0 silence; else this track
  int close = -1;         // the door closing again after the fight: frames since (-1 not yet)

  // The Doppelganger.
  Player body;
  Relics relics;
  bool present = false;
  bool spawn_due = false;  // the game makes his entity this frame
  uint16_t prev_pad = 0;
  int plan = 0, plan_timer = 0, swing_wait = 0;
  int hp_seen = 0;
  int knives = 0;          // his knives in flight
  int throw_anim = 0;      // the throwing animation (the dagger's, from the sub-weapon table)
  const WeaponData* weapons = nullptr;
  // His attacks' numbers (his definition: the two blades, knife, wing smash).
  int blade_attack = 0, blade2_attack = 0, blade_element = 0, blade2_element = 0;
  int knife_attack = 0, knife_element = 0, smash_attack = 0, smash_element = 0;
  // How he looks: the colours a hit leaves on him, his changes of form and
  // the mist's cloud (each his own, as Alucard has).
  int tint = 0, tint_left = 0;  // palette (0: his own) and frames left of it
  int cursed = 0;               // frames a curse's light stays on him (it does nothing else)
  TransformFx change;
  HeroLights lights;            // the light a blow sends over him
  HeroEffects effects;          // dust, blood, flames... as Alucard's
  AfterImages images;           // the copies he leaves behind him
  MistCloud cloud;
  int frame_before = -1;        // his picture as he last was himself, for the cloud
  // Beaten: thrown back, drawn into the middle, dissolving.
  int dying = 0;           // 0 alive; else frames since
  fx die_x = 0, die_y = 0, die_vx = 0, die_vy = 0;
  bool beaten = false;     // flag 2: he has fallen
  bool dissolved = false;  // flag 4: he is gone
  bool pulled_in = false;
  bool dissolving = false; // his falling pose is over
  int dissolve = 0;        // frames of dissolving (0-64)
  int die_turn = 0;        // how far he has tipped over (4096 a turn)
  bool crumbling = false;  // beaten as a statue: he rocks, then falls to pieces

  // What the game does with this frame.
  std::vector<int> sounds;
  std::vector<std::string> swaps;  // the room's tiles to change: a block in place, or gone
  bool record_due = false;  // the time attack records his defeat
  bool prize_due = false;   // the Life Max Up appears at (x, y)
  bool hold_player = false; // the player's buttons are `pad` this frame
  bool hide_hud = false;

  void start(int room_x, int room_y, int width);
  void start_entrance(int player_x);
  // The room's step for the frame, after the entities have run. `form`:
  // the player's form button to press to turn back (0: he is himself).
  void update(int player_x, uint16_t form, uint32_t frame);
  // The doorway blocks in place, as solids for the next frame's collision.
  void write_solids(Room& room) const;
  uint32_t hash() const;
};

// His two blades as weapons (items 1 and 2; item 0 is empty): Alucard's
// swings 0x41 and 0xA7 with the blades' own hitboxes and pictures from your
// disc. Null without them; he then fights with the stand-in sword.
const WeaponData* dop_blades(const DopFight& f);

// One frame of the Doppelganger's entity or his knife (EnemyKind::Doppelganger,
// DopKnife). The game hands him the fight in the context.
void update_dop_entity(Enemy& e, EnemyContext& c);

}  // namespace rq
