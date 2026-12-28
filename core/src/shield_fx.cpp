// The shields' lightning and fire; see shield_fx.h.
#include "requiem/shield_fx.h"

#include <algorithm>

#include "requiem/game_tables.h"
#include "requiem/player.h"
#include "requiem/status.h"

namespace rq {
namespace {

// Pairs of {frames, box << 9 | picture}, ended by 0xFFFF.
const GameTable<uint16_t> kBolt("weapon.iron_shield_thunder", 14);
const GameTable<uint16_t> kHeld("weapon.dragon_shield", 5), kLeft("weapon.dragon_glow", 5);

constexpr int BOLT_COLOURS = 0x8000 | 0x194;  // a palette all pictures share
constexpr int PLAIN_BOLT_LIFE = 12;           // without the disc: a plain shape

// The bolt's picture at this age; -1 once it is over.
int bolt_picture(int age) {
  if (!kBolt.loaded()) return age < PLAIN_BOLT_LIFE ? 0 : -1;
  for (size_t i = 0; i + 1 < kBolt.size() && kBolt[i] && kBolt[i] != 0xFFFF; i += 2) {
    if (age < kBolt[i]) return kBolt[i + 1] & 0x1FF;
    age -= kBolt[i];
  }
  return -1;
}

int colour_now(const GameTable<uint16_t>& run, uint32_t clock) { return run.loaded() ? run[clock / 2 % run.size()] : 0; }

}  // namespace

int fire_shield_colour(uint32_t clock) { return colour_now(kHeld, clock); }

int ShieldFx::copy_light(int age) {
  constexpr int FULL = 0x80, LESS = 7;
  return FULL - LESS * std::min(age, FULL / LESS);
}

void ShieldFx::update(const ShieldState& s, const Player& p, uint32_t clock) {
  const bool out = s.phase != ShieldState::Phase::Off;
  if (!out || s.item != item::IRON_SHIELD) bolts.clear();
  if (!out || s.item != item::FIRE_SHIELD) copies.clear();
  for (Bolt& b : bolts) ++b.age;
  std::erase_if(bolts, [](const Bolt& b) { return bolt_picture(b.age - 1) < 0; });
  for (Copy& c : copies) ++c.age;
  std::erase_if(copies, [](const Copy& c) { return c.age >= COPY_LIFE; });
  if (out && !s.flying() && s.frame && s.item == item::FIRE_SHIELD && clock % COPY_EVERY == 0)
    copies.push_back({fx_floor(p.x), fx_floor(p.y), s.frame, 0, s.facing_left});
}

void ShieldFx::draw(FxList& out, const std::string& set, int palette, const Player& p, uint32_t clock) const {
  for (const Copy& c : copies) {
    SpriteDraw d;
    d.palette = palette + colour_now(kLeft, clock);
    d.flip = c.left;
    d.opacity = copy_light(c.age);
    d.mask_r = true;
    FxPrim& shape = out.sprite(set, c.frame, c.x, c.y, d);
    shape.w = 8;
    shape.h = 24;
  }
  for (const Bolt& b : bolts) {
    SpriteDraw d;
    d.palette = BOLT_COLOURS;
    d.flip = b.left;
    FxPrim& shape = out.sprite(set, bolt_picture(std::max(0, b.age - 1)), fx_floor(p.x), fx_floor(p.y), d);
    shape.w = 24;
    shape.h = 48;
  }
}

}  // namespace rq
