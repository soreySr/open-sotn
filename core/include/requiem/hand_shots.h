#pragma once
// Everything that leaves Alucard's hands: sub-weapons, thrown weapons, the
// pieces a swing or a special move throws off, the Shield Rod's spells and
// his own spells. Each is a small object with a kind, a step and a timer;
// its behaviour is one function (hand_shots*.cpp). They follow the rules of
// the original's (sotn-decomp: src/dra/84B88.c, 8A0A4.c, src/weapon/w_*.c;
// US), re-implemented with our own code; numbers and lists that are game
// content come from the disc as GameTables ("weapon.*").
//
// The dagger, holy water and stopwatch are in subweapons.h.
//
// - An object attacks with a box (offset and half size, mirrored when he
//   faces left) and the numbers of the item, sub-weapon or spell it came
//   from (HitStats). The game tells it what happened in `hit` before its
//   next update.
// - Enemies count their wait after a hit per attacker. The original gives
//   each object one of four numbers, the least used; `slot` is ours.
// - How many of an item's own pieces are out limits throwing more (its
//   record's limit); pieces that don't count are marked `loose`.
// - What it draws goes in a list filled anew each update (fx_draw.h).
#include <cstdint>
#include <deque>
#include <functional>
#include <vector>

#include "requiem/combat.h"
#include "requiem/fixed.h"
#include "requiem/fx_draw.h"
#include "requiem/room.h"

namespace rq {

struct Player;
struct WeaponData;

struct HitStats {
  int attack = 0, element = 0x20, crit = 0, stun = 0, invincible = 16, hit_effect = 0;
  int hitbox_state = 2;  // 0x80 set: strikes everything on the screen
};

enum class ShotKind : uint8_t {
  None, Ghost, Puff, Spark, Drip, Orb, Blood, Burst,
  // Sub-weapons and spells (hand_shots.cpp).
  Knife, Axe, Cross, CrossMote, Bible, BibleGlow, Stone, Vibhuti, Agunea, Bolt,
  Hellfire, SmallFire, BigFire, Summon, Spirit, SoulSteal, RedGlow, Aura,
  // Thrown weapons (hand_shots_thrown.cpp).
  Star, StarFlame, Tnt, TntBlast, Bwaka, Boomerang, Javelin, IronBall, Runesword, RuneEcho, HeavenSword, HeavenPair,
  HeavenCopy, Slash, ShotelThrow, Pentagram, BatPentagram, BatBurst, Buffalo, Coin, CoinTails, Angel, Feather, Missile, MissileHit,
  Vial, VialMonster, VialShot, VialBat, VialThrow, Dynamite, Blast, HolbeinCut, HolbeinArc,
  // What swings and moves throw off (hand_shots_moves.cpp).
  Katana, KatanaDash, Flurry, FistFire, MoonStar, FlailStar, GoldPuffs, GoldCoin, Thrusts, Zigzag,
  WarpSlash, Wheel, BladeLightning, SkyLightning, FireOrb, BladeFlames, FrostPull, IceLines, BladeSmoke, Wave, Terminus,
  // The Sword of Dawn's (hand_shots_dawn.cpp).
  DawnSword, DawnWarrior, DawnArrow, DawnBlade, DawnOrb,
  // The Shield Rod's spells and the Heart Refresh (hand_shots_rod.cpp).
  RodShield, RodSpear, RodKnight, RodRise, RodHalo, RodStar, RodMist, RodStone, RodLaser, LaserHit, RodBeam, RodDragon,
  DragonHit, RodCards, HeartRefresh, Blessing, BlessingRing,
  Count
};

struct HandShot {
  ShotKind kind = ShotKind::None;
  bool alive = true, left = false;
  bool loose = false;          // doesn't count towards its item's limit
  bool blocking = false;       // keeps the world standing still
  bool pinned = false;         // to the screen: it goes along when the view moves
  int item = 0, hand = 0;      // the record it came from
  int sub = 0;                 // or the sub-weapon
  int param = 0, index = 0;
  int step = 0, t = 0, age = 0;
  fx x = 0, y = 0, vx = 0, vy = 0;
  int angle = 0, turn = 0, speed = 0, radius = 0, scale = 0x100, shade = 0x80;
  int a = 0, b = 0, n = 0;     // spare counters, named where they are used
  int pose = 0, pose_t = 0, frame = 0;  // its animation
  bool posed_out = false;      // which has ended
  HitStats stats;
  int slot = 0;
  int bx = 0, by = 0, bw = 0, bh = 0;   // its box; bw 0: none
  int hit = 0;                 // since its last update: 1 struck something, 2 bounced off
  uint32_t target = 0;         // the enemy it is after
  struct Grain { fx x = 0, y = 0, vx = 0, vy = 0; int a = 0, b = 0, c = 0; };
  std::vector<Grain> grains;
  FxPrim image;                // Ghost: what it is a fading copy of

  bool can_hit() const { return alive && bw > 0 && bh > 0; }
  Rect box() const;
};

struct HandTarget { uint32_t id = 0; int x = 0, y = 0; };

// What a Shield Rod's spell can leave him with (HandContext::blessing): 20
// more defence, attack or INT, or half the hurt of an element, for a while;
// or the Alucard Shield's power to strike.
namespace blessing { enum { DEFENCE, ATTACK, WITS, FIRE, THUNDER, DARK, SHIELD_POWER }; }

struct HandSound { int id = 0, volume = 0x7F; };

// What a drink does, from its cues on your disc: a number under 0x80 is the
// buff it gives (Status::Buff) as it starts, the others come at the end of
// `frames`. (No frames: no such drink, or no disc.)
namespace drink { enum { ANTIVENOM = 0x80, UNCURSE, LIFE_APPLE, HAMMER, POTION, HIGH_POTION, ELIXIR, MANNA }; }
struct DrinkEffect { int does = 0, frames = 0; };
DrinkEffect drink_effect(int which);

// What the objects can see and do for one frame.
struct HandContext {
  const Room* room = nullptr;
  Player* player = nullptr;
  const WeaponData* weapons = nullptr;
  int cam_x = 0, cam_y = 0, view_w = 256;  // the view's left edge and top
  uint32_t clock = 0;
  uint16_t held = 0, pressed = 0;
  std::function<int()> random;              // 0-255
  std::function<HitStats(int item, int hand)> item_stats;
  std::function<HitStats(int sub)> sub_stats;
  std::function<HitStats(int spell)> spell_stats;
  std::function<bool(int cost)> pay_hearts;  // spends them if he has enough
  std::vector<HandTarget> targets;           // what can be aimed at
  bool metamorphosis = false;                // Dark Metamorphosis is on
  // What they ask of the game.
  std::vector<HandSound> sounds;
  int shake = 0;             // frames (1 small, 2 medium, 3 heavy: see game.cpp)
  int flash = 0;             // frames of a lit screen
  FxColour flash_colour;
  int hearts = 0, gold = 0, heal = 0;
  int protect = 0;           // frames he can't be hurt
  int blessing = -1;         // a Shield Rod blessing taking effect (blessing::)
  bool blink = false;        // he flashes white
  std::vector<int> shimmers, outlines;  // the light on him that starts (hero_lights.h)
  std::vector<int> given;    // the buffs (Status::Buff) whose show has just ended
  int stretch_metamorphosis = 0;  // at least this many frames of it left
  void sound(int id, int volume = 0x7F) { sounds.push_back({id, volume}); }
};

class HandShots {
 public:
  std::vector<HandShot> shots;
  FxList fx;                   // what they look like this frame
  int thrown = 0;              // counts throws: the vials and blades vary in turn
  int hellfire = 0;            // the Hellfire beam's signal to him (1 hide, 2 come back, 3 fire, -1 failed)

  void clear();
  bool any() const { return !shots.empty(); }
  bool holds_world() const;    // a spell is keeping everything else still
  int out(int item, int hand) const;  // pieces counting towards an item's limit
  int out_sub(int sub) const;
  // How many pieces hold each of the four waits the sub-weapons share.
  std::array<int, 4> sub_slots() const;
  // Throws a sub-weapon, an item's pieces or a spell's. False: nothing made.
  bool throw_sub(int sub, HandContext& c);
  bool use_item(int item, int hand, HandContext& c);
  void cast(int spell, HandContext& c);
  // A blessing's rings of light; for the Alucard Shield's power, its end.
  void bless(int which, HandContext& c);
  // The same show for a drink, by its number (drink_effect).
  void drink(int which, HandContext& c);
  void soul_orb(int x, int y, HandContext& c);
  void blood(int x, int y, HandContext& c);
  // Once a frame: what the swing under way throws off, then every object.
  void update(HandContext& c);
  uint32_t hash() const;

  HandShot& add(ShotKind kind, HandContext& c);  // at his place, facing his way
  // Aiming (the original's target finder): first an enemy nothing else has
  // been sent at, then round again.
  uint32_t find_target(HandContext& c);

 private:
  std::deque<HandShot> made_;   // new this frame: they join `shots` next update
  std::vector<FxPrim> still_;   // the pictures of what a held world keeps still
  std::vector<uint32_t> aimed_;
  int cam_x_ = 0, cam_y_ = 0;   // the view last frame
  uint32_t swing_seen_ = 0;
  int swing_pose_ = -1;
  int swing_left_ = 0;
  void take_slot(HandShot& s, bool child);
  void step(HandShot& s, HandContext& c);
  void swing(HandContext& c);
};

}  // namespace rq
