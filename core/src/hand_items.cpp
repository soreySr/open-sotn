// Food and the healing drinks; see hand_items.h.
#include "requiem/hand_items.h"

#include <algorithm>

#include "requiem/collision.h"
#include "requiem/player.h"

namespace rq {

bool HandItems::usable(int item) {
  using namespace hand_item;
  if (item >= FIRST_FOOD && item <= LAST_FOOD)
    return item != PEANUTS && item != TOADSTOOL && item != MEAL_TICKET;
  return item == POTION || item == HIGH_POTION || item == ELIXIR || item == MANNA_PRISM;
}

int HandItems::anim_for(int item) {
  return item >= hand_item::FIRST_FOOD && item <= hand_item::LAST_FOOD ? hand_item::ANIM_TOSS : hand_item::ANIM_DRINK;
}

void HandItems::use(int item, int heal, const Player& p, const std::function<int()>& random) {
  if (item >= hand_item::FIRST_FOOD && item <= hand_item::LAST_FOOD) {
    ThrownFood f;
    f.item = item;
    f.heal = heal;
    f.facing_left = p.facing_left;
    f.x = p.x;
    f.y = p.y - fx_from_int(4);
    const fx speed = FX(0.875) + (random() << 6);  // 0.875 to 1.125
    f.vx = p.facing_left ? -speed : speed;
    f.vy = -FX(2.0);
    food.push_back(f);
    return;
  }
  drink.item = item;
  drink.timer = kDrinkFrames;
}

void HandItems::update(const Room& room, const Rect& hurtbox, int player_x, int player_y) {
  restores.clear();
  if (drink.item && --drink.timer <= 0) {
    Restore r;
    r.x = player_x;
    r.y = player_y - 24;
    switch (drink.item) {
      case hand_item::POTION: r.hp = 50; break;
      case hand_item::HIGH_POTION: r.hp = 100; break;
      case hand_item::ELIXIR: r.full_hp = true; break;
      case hand_item::MANNA_PRISM: r.full_mp = true; break;
      default: break;
    }
    restores.push_back(r);
    drink = Drink{};
  }
  for (ThrownFood& f : food) {
    if (!f.alive) continue;
    const int x = fx_floor(f.x), y = fx_floor(f.y);
    if (!f.landed) {
      f.vy += FX(20.0 / 128);
      const int dir = f.vx < 0 ? -1 : 1;
      if (f.vx && (classify(room, x + 4 * dir, y).effects & fx_bits::SIDE)) f.vx = -f.vx / 2;  // a wall
      if (f.vy < 0 && (classify(room, x, y - 4).effects & fx_bits::SOLID)) { f.vy = FX(1.0); f.vx /= 2; }  // a ceiling
      f.x += f.vx;
      f.y += f.vy;
      const Collider c = classify(room, fx_floor(f.x), fx_floor(f.y) + 4);
      if (f.vy > 0 && (c.effects & (fx_bits::SOLID | fx_bits::FROM_ABOVE))) {
        f.y += fx_from_int(c.top);  // onto the surface
        f.vy = 0;
        f.landed = true;
        f.timer = 128;
      }
    } else {
      if (f.vx > 0) f.vx = std::max(0, f.vx - FX(36.0 / 128));
      else if (f.vx < 0) f.vx = std::min(0, f.vx + FX(36.0 / 128));
      f.x += f.vx;
      if (--f.timer <= 0) { f.alive = false; continue; }
    }
    // Eating it: touching it, in the air only once it falls at 2 or more.
    const Rect box{fx_floor(f.x) - 4, fx_floor(f.y) - 4, 8, 8};
    if ((f.landed || f.vy >= FX(2.0)) && overlaps(box, hurtbox)) {
      Restore r;
      r.hp = f.heal;
      r.x = player_x;
      r.y = player_y - 24;
      restores.push_back(r);
      f.alive = false;
    }
  }
  food.erase(std::remove_if(food.begin(), food.end(), [](const ThrownFood& f) { return !f.alive; }), food.end());
}

uint32_t HandItems::hash() const {
  uint32_t h = 2166136261u ^ uint32_t(drink.item) ^ uint32_t(drink.timer) << 16;
  for (const ThrownFood& f : food) { h = (h ^ uint32_t(f.x)) * 16777619u; h = (h ^ uint32_t(f.y + f.timer)) * 16777619u; }
  return h;
}

}  // namespace rq
