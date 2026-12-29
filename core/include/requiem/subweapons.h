#pragma once
// Sub-weapons: Up + attack throws the one carried, for hearts, as the
// original's table on your disc says (import_extras.cpp:
// subweapons.txt, g_SubwpnDefs): attack, heart cost, element, how many can
// be out at once (chainLimit), the frames an enemy can't be hit again, stun,
// and Alucard's throwing animation. Our own implementation of the rules of
// the original's EntitySubwpnKnife, EntitySubwpnHolyWater (with its
// BreakGlass and Flame), EntityStopWatch and EntityStopWatchExpandingCircle
// (sotn-decomp: src/dra/84B88.c, 8A0A4.c; US). The Castle Entrance's
// candles give these three; the axe, cross, bible, rebound stone, vibhuti
// and agunea come later (they are recorded when picked up and can't be
// thrown yet).
//
// - Dagger: from 9 px above Alucard (level with him crouching) at 8 px a
//   frame, in eight 1 px steps each looking 8 px ahead; a wall knocks it
//   back (1/8 of its speed, 2.5 up) to tumble for 64 frames (gravity 0.125,
//   turning 0x80 a frame), greying from 32 frames left; an enemy hit ends it
//   4 frames later.
// - Holy water: a vial from 8 px below him at 1.25 px a frame and 3.125 up,
//   falling 28/128 a frame while slower than 4; it shatters on a wall or the
//   floor (eight shards, eight drops of colour) and lights four flames on
//   that spot, one every 4 frames; each burns about 63 frames, swaying, 18-33
//   px tall, hitting on one frame in four. The vial itself hits too, in the
//   air and for the 20 frames it lies broken.
// - Each piece hits on its own account: it has one of four numbers (`slot`),
//   the one fewest others have, and an enemy struck is safe for the table's
//   frames from that number only. So something that stands in all four flames
//   is burned by each of them, not by whichever comes first.
// - Stopwatch: stops time (enemies and their spawners stand still) for
//   about 514 frames: it floats up by Alucard, counts down 5 to 0 (81
//   frames a count, ticking), then lets time go; its activation sends a
//   ring out from it.
//
// TODO(verify): the throwing animation in the air and while walking (the
// table's one animation is used everywhere); that Alucard can't throw while
// crouching; which of the eight flame pictures each shows (cycling every 4 frames
// here); the stopwatch's digit pictures (digit n at u 8n assumed).
#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "requiem/collision.h"
#include "requiem/combat.h"
#include "requiem/fixed.h"
#include "requiem/room.h"

namespace rq {

struct Player;

struct SubweaponDef {
  int attack = 0, hearts = 0, element = 0, chain = 0, invincible = 0, stun = 0, anim = 0, blueprint = 0;
  int hit_effect = 0, crash = 0;
};
// A spell's numbers (the original's g_SpellDefs): the bat's fireball is 9.
// The attack it hits with is attack + (INT * 2 + a random 0-11) / 10
// (GetSpellDef; half again with Mojo Mail).
struct SpellDef { int attack = 0, mp = 0, element = 0, invincible = 0, stun = 0, hitbox_state = 0, hit_effect = 0; };
namespace spell {
constexpr int DARK_METAMORPHOSIS = 0, SUMMON_SPIRIT = 1, HELLFIRE = 2, TETRA_SPIRIT = 3, WOLF_CHARGE = 4,
              SOUL_STEAL = 5, WING_SMASH = 6, SWORD_BROTHERS = 7, BAT_FIREBALL = 9;
}
struct SubweaponTable {
  std::array<SubweaponDef, 13> defs{};
  std::array<SpellDef, 32> spells{};
  bool loaded = false, spells_loaded = false;
};
bool load_subweapon_table(const std::string& path, SubweaponTable& out, std::string& error);

namespace subweapon {  // the carried sub-weapon's number (Status::subweapon)
constexpr int DAGGER = 1, AXE = 2, HOLY_WATER = 3, CROSS = 4, BIBLE = 5, STOPWATCH = 6, REBOUND_STONE = 7,
              VIBHUTI = 8, AGUNEA = 9;
}

struct SubShot {
  enum class Kind : uint8_t { Dagger, HolyWater, Flame, Shard, Drop, Stopwatch, Ring };
  Kind kind = Kind::Dagger;
  bool alive = true;
  int weapon = 0;              // which sub-weapon threw it (its table entry)
  fx x = 0, y = 0, vx = 0, vy = 0;
  bool facing_left = false;
  int step = 0, timer = 0, age = 0;
  int rotate = 0;
  int shade = 128;             // its colour (128 as is)
  int height = 0, base = 0, sway = 0, cell = 0;  // flames
  int count = 0, lift = 0;     // the stopwatch's countdown and how far above him it floats (1/16 px)
  int r = 0, g = 0, b = 0;     // flat colours (shards, drops)
  int z = 0x96;
  uint32_t id = 0;             // a new number per shot
  int slot = 0;                // which of an enemy's waits it hits by (Enemy::immune_for)
  bool can_hit = false;
  Rect box;                    // room px, when it can hit
  bool hit_something = false;  // set by the game when it lands a hit
};

class Subweapons {
 public:
  std::vector<SubShot> shots;
  int time_stop = 0;           // frames the stopwatch still holds time (0: running)
  struct Spark { int maker = 0, kind = 0; fx x = 0, y = 0; };
  std::vector<Spark> sparks;   // what flew off them this frame (hero_effects.h; drawing only)
  std::vector<int> sounds;     // effects started this frame

  // The waits all thrown sub-weapons share (hand_shots.h has the others of
  // them): how many of the others' pieces hold each now. The game keeps it.
  static constexpr int FIRST_SLOT = 10;
  std::array<int, 4> held_by_others{};

  void clear() { shots.clear(); time_stop = 0; sounds.clear(); }
  // How many of a sub-weapon's own pieces are out (its chainLimit counts these).
  int out(int weapon) const;
  // Throws it from the player; true if it went.
  bool throw_from(int weapon, const Player& p, uint32_t& next_id);
  // One frame. `random` returns 0-255.
  void update(const Room& room, const Player& p, int cam_x, int cam_y, int view_w,
              const std::function<int()>& random, uint32_t& next_id);
  uint32_t hash() const;

 private:
  int free_slot(const std::vector<SubShot>& made) const;
};

}  // namespace rq
