// Food and drinks; see hand_items.h.
#include "requiem/hand_items.h"

#include <algorithm>
#include <cstdlib>

#include "requiem/collision.h"
#include "requiem/player.h"

namespace rq {
namespace {

constexpr int kFoods = 41, kGrain = 65536;
constexpr int kLookingUp = 0x7B;  // his picture with his mouth open to the sky

int any(const std::function<int()>& random, int n) { return ((random() << 8) | random()) % n; }

void set_off(ThrownFood& f, const Player& p, const std::function<int()>& random) {
  const int way = f.facing_left ? -1 : 1;
  f.y -= fx_from_int(4);
  if (f.item == hand_item::PEANUTS) {
    f.x += way * fx_from_int(8);
    f.vx = way * (kGrain / 16 + any(random, kGrain / 16));
    f.vy = f.hop = -FX(5.5);
  } else {
    f.vx = way * (FX(0.875) + (random() << 6));  // 0.875 to 1.125
    f.vy = -FX(2.0);
  }
  (void)p;
}

// In his mouth, or in his hands.
bool reaches(const ThrownFood& f, const Player& p) {
  const int x = fx_floor(f.x), y = fx_floor(f.y);
  if (f.item == hand_item::PEANUTS) {
    const int up = fx_floor(p.y) - y;
    return p.anim.frame() == kLookingUp && up >= 16 && up <= 24 && std::abs(x - fx_floor(p.x)) <= 4;
  }
  return overlaps(Rect{x - 8, y - 8, 16, 16}, p.hurtbox());
}

}  // namespace

bool HandItems::is_drink(int item) {
  using namespace hand_item;
  return item >= ANTIVENOM && item <= MANNA_PRISM && item != LIFE_APPLE && item != HAMMER;
}

int HandItems::out(int item, int hand) const {
  return int(std::count_if(food.begin(), food.end(), [&](const ThrownFood& f) { return f.alive && f.item == item && f.hand == hand; }));
}

void HandItems::toss(int item, int hand, const Player& p, const std::function<int()>& random) {
  ThrownFood f;
  f.item = item;
  f.hand = hand;
  f.facing_left = p.facing_left;
  f.x = p.x;
  f.y = p.y;
  if (item == hand_item::MEAL_TICKET) f.wait = 2;
  else set_off(f, p, random);
  food.push_back(f);
}

void HandItems::update(const Room& room, Player& player, const std::function<int()>& random) {
  eaten.clear();
  sickened = ducking = false;
  drunk = dazed = 0;
  if (drink.item && --drink.timer <= 0) {
    drunk = drink.item;
    drink = Drink{};
  }
  for (ThrownFood& f : food) {
    if (f.wait > 0) {
      if (--f.wait > 0) continue;
      f.item = hand_item::FIRST_FOOD + any(random, kFoods);
      set_off(f, player, random);
      continue;
    }
    if (f.sick > 0) {
      if (--f.sick == 0) { sickened = true; f.alive = false; }
      continue;
    }
    const bool nut = f.item == hand_item::PEANUTS;
    if (!f.landed) {
      const int x = fx_floor(f.x), y = fx_floor(f.y);
      f.vy += FX(20.0 / 128);
      const int dir = f.vx < 0 ? -1 : 1;
      if (f.vx && (classify(room, x + 4 * dir, y).effects & fx_bits::SIDE)) {  // a wall
        if (nut) { f.alive = false; continue; }
        f.vx = -f.vx / 2;
      }
      if (f.vy < 0 && (classify(room, x, y - (nut ? 4 : 8)).effects & fx_bits::SOLID)) { f.vy = FX(1.0); f.vx /= 2; }  // a ceiling
      f.x += f.vx;
      f.y += f.vy;
      const Collider c = classify(room, fx_floor(f.x), fx_floor(f.y) + 8);
      if (f.vy > 0 && (c.effects & (fx_bits::SOLID | fx_bits::FROM_ABOVE))) {
        f.y += fx_from_int(c.top);  // onto the surface
        if (nut) {
          f.vy = f.hop /= 2;
          if (f.vy > -FX(1.0)) { f.alive = false; continue; }
        } else {
          f.vy = 0;
          f.landed = true;
          f.timer = 128;
        }
      }
    } else {
      if (f.vx > 0) f.vx = std::max(0, f.vx - FX(36.0 / 128));
      else if (f.vx < 0) f.vx = std::min(0, f.vx + FX(36.0 / 128));
      f.x += f.vx;
      if (--f.timer <= 0) { f.alive = false; continue; }
    }
    // Eating it: touching it, in the air only once it falls at 2 or more.
    if (!(f.landed || f.vy >= FX(2.0)) || !reaches(f, player)) continue;
    if (f.item == hand_item::TOADSTOOL) {
      ducking = !f.landed;
      dazed = 20;
      f.sick = 12;
      continue;
    }
    if (nut) player.anim.set(Anim::Munch);
    eaten.push_back({f.item, fx_floor(player.x), fx_floor(player.y) - 24});
    f.alive = false;
  }
  std::erase_if(food, [](const ThrownFood& f) { return !f.alive; });
}

uint32_t HandItems::hash() const {
  uint32_t h = 2166136261u ^ uint32_t(drink.item) ^ uint32_t(drink.timer) << 16;
  for (const ThrownFood& f : food) { h = (h ^ uint32_t(f.x)) * 16777619u; h = (h ^ uint32_t(f.y + f.timer + f.wait + f.sick)) * 16777619u; }
  return h;
}

}  // namespace rq
