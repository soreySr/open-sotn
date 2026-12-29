// What some shields give him for what they stop (shield.h keeps count of it).
// Rules as the original's weapon files 10, 23 and 52 (sotn-decomp: src/weapon;
// US), written as our own:
// - the Iron Shield: thunder, lightning, a white light on him, and nothing
//   can hurt him for a while;
// - the Herald Shield: a heart for a shot it breaks, not more often than
//   every 32 frames. One that came too early is paid for when the wait is
//   over, if the shield is still up;
// - the Alucard Shield with its power on: the same light and safety, a heart
//   and some health for all it touches.
#include <algorithm>

#include "requiem/game.h"
#include "requiem/sfx_ids.h"

namespace rq {
namespace {
constexpr int WHITE_LIGHT = 0x15;   // which light (hero_lights.h)
constexpr int KEPT_SAFE = 96 + 14;  // the shield's own frames, then a last few before he can be hurt again
constexpr int HEART_WAIT = 32;
}  // namespace

void Game::shield_keeps_him_safe() {
  hero_lights_.shimmer(WHITE_LIGHT);
  untouchable(KEPT_SAFE);
}

void Game::shield_struck() {
  shield_keeps_him_safe();
  if (status_.hp < status_.hp_max) {
    damage_numbers_.push_back({fx_floor(player_.x), fx_floor(player_.y) - 24, 8, 0, false, true});
    status_.hp = std::min(status_.hp_max, status_.hp + 8);
    hud_.hold();
  }
  give_hearts(1);
}

// Once a frame, after the shield's own update: it answers what it stopped in
// the frame before.
void Game::step_shield_gifts() {
  using Stopped = ShieldState::Stopped;
  if (shield_.up() && shield_.stopped != Stopped::Nothing) {
    if (shield_.item == item::IRON_SHIELD) {
      shield_.stopped = Stopped::Nothing;
      shield_keeps_him_safe();
      play_sfx(sfx::THUNDER_A);
      shield_fx_.strike(shield_);
    } else if (shield_.stopped == Stopped::Broken && !shield_.heart_wait) {
      shield_.stopped = Stopped::Nothing;
      give_hearts(1);
      shield_.heart_wait = HEART_WAIT;
    }
  }
  if (shield_.heart_wait > 0) --shield_.heart_wait;
  shield_fx_.update(shield_, player_, uint32_t(frame_));
}

void Game::draw_shield_fx(FxList& out) const {
  const WeaponData::Equip* e = weapons_ && shield_.phase != ShieldState::Phase::Off ? weapons_->equip(shield_.item) : nullptr;
  if (!e || e->weapon < 0) return;
  const int file = e->weapon / WeaponData::PER_FILE;
  char name[24];
  std::snprintf(name, sizeof name, "weapon%02d", file);
  shield_fx_.draw(out, name, 0x2000 + file * 0x100 + e->clut * 0x20, player_, uint32_t(frame_));
}

}  // namespace rq
