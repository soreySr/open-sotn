#pragma once
// Hand items that don't swing: food and the healing drinks. Pressing a
// hand's attack button with one held uses it (one from the inventory; the
// hand empties when the last is gone), with Alucard's animation for it from
// your disc (96 tossing food, 190 drinking), held like a swing.
//
// - Food (weapon file 21; decomp: src/weapon/w_021.c): tossed from 4 px
//   above him, 0.875-1.125 px a frame his way and 2 up, falling 20/128 a
//   frame; a wall turns it back at half speed, a ceiling sends it down at 1;
//   on the floor it stops, slides to rest (36/128 a frame) and lies there 128
//   frames, blinking for the last 24. Touching it (in the air only once it
//   falls at 2 or more) eats it: HP back by the item's attack value (Pot
//   Roast 50, Turkey 80). Its picture is the file's frame food + 1.
// - Drinks (decomp: src/dra/7E4BC.c, EntityPlayerPinkEffect): the Potion
//   gives back 50 HP, the High Potion 100, the Elixir all of it, the Manna
//   Prism all MP, after the effect's wait.
//
// TODO(verify): when the drinks' effect lands (kDrinkFrames after the
// drink, here) and their pink glow (not drawn); whether eating plays a
// sound and how the HP regained is shown (a green number here). Not yet:
// the Peanuts (caught in the mouth), the Toadstool, the Meal Ticket, the
// other drinks (cures, stat and resistance potions, the Heart Refresh, the
// Life Apple, the Library Card), shields' guard, and thrown hand items
// (kinds 129, 130: shuriken, boomerangs, vials, the Runesword...).
#include <cstdint>
#include <functional>
#include <vector>

#include "requiem/combat.h"
#include "requiem/fixed.h"
#include "requiem/room.h"

namespace rq {

struct Player;

namespace hand_item {
constexpr int FIRST_FOOD = 29, LAST_FOOD = 70;   // Orange .. Meal ticket (food number = item - 29)
constexpr int PEANUTS = 35, TOADSTOOL = 36, MEAL_TICKET = 70;
constexpr int POTION = 159, HIGH_POTION = 160, ELIXIR = 161, MANNA_PRISM = 162;
constexpr int FOOD_FILE = 21, FOOD_WEAPON = 168;  // weapon file and record (file * 8)
constexpr int ANIM_TOSS = 96, ANIM_DRINK = 190;
}  // namespace hand_item

struct ThrownFood {
  bool alive = true;
  int item = 0;          // what it is
  int heal = 0;          // HP it gives back
  fx x = 0, y = 0, vx = 0, vy = 0;
  bool facing_left = false;
  bool landed = false;
  int timer = 0;         // frames left lying on the floor
};

class HandItems {
 public:
  static constexpr int kDrinkFrames = 64;  // TODO(verify): see above
  std::vector<ThrownFood> food;
  struct Drink { int item = 0, timer = 0; } drink;
  // Health given back this frame (the game applies and shows it).
  struct Restore { int hp = 0, mp = 0, x = 0, y = 0; bool full_hp = false, full_mp = false; };
  std::vector<Restore> restores;

  void clear() { food.clear(); drink = Drink{}; restores.clear(); }
  // Usable here (the foods and drinks above); the animation it plays.
  static bool usable(int item);
  static int anim_for(int item);
  // Uses it from the player: `heal` is the item's attack value (food).
  void use(int item, int heal, const Player& p, const std::function<int()>& random);
  void update(const Room& room, const Rect& hurtbox, int player_x, int player_y);
  uint32_t hash() const;
};

}  // namespace rq
