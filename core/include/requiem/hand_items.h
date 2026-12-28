#pragma once
// Hand items that don't swing: food, and what a drink does once it is drunk.
// Pressing a hand's attack button with one held uses it (one from the
// inventory; the hand empties when the last is gone; the Duplicator keeps
// them all), with Alucard's animation for it from your disc (96 tossing
// food, 190 drinking).
//
// - Food (weapon file 21; decomp: src/weapon/w_021.c): tossed from 4 px
//   above him, 0.875-1.125 px a frame his way and 2 up, falling 20/128 a
//   frame; a wall turns it back at half speed, a ceiling sends it down at 1;
//   on the floor it stops, slides to rest (36/128 a frame) and lies there 128
//   frames, blinking for the last 24. Touching it (in the air only once it
//   falls at 2 or more) eats it: HP back by the item's attack value (Pot
//   Roast 50, Turkey 80). Its picture is the file's frame food + 1.
// - The Peanuts fly up at 5.5 from 8 px before him, hop at half the speed
//   each time and are gone once it is under 1, or at a wall. They are caught
//   in his mouth: looking up, 16-24 px above him and within 4 px across.
// - The Toadstool gives nothing: he loses hold of himself for 20 frames, and
//   12 frames after eating it is poisoned.
// - The Meal Ticket turns into any of the 41 foods where he stood.
// - Drinks (decomp: src/dra/7E4BC.c, EntityPlayerPinkEffect): each has a row
//   of cues on your disc (hand_shots_rod.cpp), one drink at a time. The stat
//   and resist potions work at once and last 0x1000 frames; the rest at the
//   end of their cues, and nothing touches him for the first 64 frames.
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
constexpr int ANTIVENOM = 144, UNCURSE = 145, LIFE_APPLE = 146, HAMMER = 147;
constexpr int POTION = 159, HIGH_POTION = 160, ELIXIR = 161, MANNA_PRISM = 162, LIBRARY_CARD = 166;
constexpr int FOOD_FILE = 21, FOOD_WEAPON = 168;  // weapon file and record (file * 8)
constexpr int ANIM_TOSS = 96, ANIM_DRINK = 190;
}  // namespace hand_item

struct ThrownFood {
  bool alive = true;
  int item = 0;          // what it is
  int hand = 0;          // the hand it left
  fx x = 0, y = 0, vx = 0, vy = 0;
  bool facing_left = false;
  bool landed = false;
  int timer = 0;         // frames left lying on the floor
  int hop = 0;           // the Peanuts' last speed up from the floor
  int wait = 0;          // a Meal Ticket still making up its mind
  int sick = 0;          // a Toadstool eaten: frames until it tells
};

class HandItems {
 public:
  static constexpr int kDrinkFrames = 64;  // without your disc's cues
  std::vector<ThrownFood> food;
  struct Drink { int item = 0, timer = 0; } drink;
  int drunk = 0;  // the drink that took effect this frame
  // What was eaten this frame (the game gives him its HP).
  struct Eaten { int item = 0, x = 0, y = 0; };
  std::vector<Eaten> eaten;
  bool sickened = false;   // the Toadstool tells
  int dazed = 0;           // eaten this frame: he can't be steered for so long,
  bool ducking = false;    // and ducks (caught in the air)

  void clear() { *this = HandItems{}; }
  static bool is_food(int item) { return item >= hand_item::FIRST_FOOD && item <= hand_item::LAST_FOOD; }
  static bool is_drink(int item);
  static bool usable(int item) { return is_food(item) || is_drink(item); }
  static int anim_for(int item) { return is_food(item) ? hand_item::ANIM_TOSS : hand_item::ANIM_DRINK; }
  int out(int item, int hand) const;  // foods of a hand still about
  void toss(int item, int hand, const Player& p, const std::function<int()>& random);
  void update(const Room& room, Player& player, const std::function<int()>& random);
  uint32_t hash() const;
};

}  // namespace rq
