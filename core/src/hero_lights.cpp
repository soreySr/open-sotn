// The light on Alucard; see hero_lights.h.
#include "requiem/hero_lights.h"

#include <algorithm>

#include "requiem/game_tables.h"
#include "requiem/player.h"
#include "requiem/status.h"
#include "requiem/trig.h"

namespace rq {
namespace {

// Per shimmer: where red, blue and green stand in the wave, the palette,
// what red, blue and green are divided by, how long it stays (0x7000 on: as
// long as its cause), how it is mixed in, how fast the wave runs.
enum { AT_RED, AT_BLUE, AT_GREEN, PALETTE, LESS_RED, LESS_BLUE, LESS_GREEN, STAYS, MIX, RUNS, LOOK_SIZE };
const GameTable<int16_t> kLights("hero.lights", 42 * LOOK_SIZE);
// Per outline: its colour, then two the engine has no use for.
const GameTable<int16_t> kOutlines("hero.outlines", 24 * 5);

constexpr int WHILE_CURSED = 0x7000, WHILE_HIT = 0x7001, WHILE_POISONED = 0x7002, WHILE_DYING = 0x7005,
              WHILE_DYING_TOO = 0x7006, WHILE_HIT_TOO = 0x7007, WHILE_AGUNEA = 0x7003,
              WHILE_IN_WATER = 0x7004, WHILE_UNBATTING = 0x7008;
// (A wing smash's, 0x7009, begins to fade as soon as it is at its full: the
// original's test for the smash runs on into another's, which never holds.)
constexpr int RISES = 10, RISES_FAST = 0x50, FADES = 10;  // a frame, of 0x100

const int16_t* look_of(int code) {
  const size_t row = size_t(code & 0x3F) * LOOK_SIZE;
  return kLights.loaded() && row < kLights.size() ? kLights + row : nullptr;
}

// Those that close in on him; the rest grow.
bool closes_in(int look) { return (look >= 3 && look <= 7) || look == 14 || look == 19 || look == 21; }

}  // namespace

void HeroLights::shimmer(int code) {
  if (!look_of(code)) return;
  for (const Shimmer& s : shimmers)
    if (s.code == code) return;
  Shimmer s;
  s.code = code;
  for (size_t i = 0; i < s.angle.size(); ++i) s.angle[i] = int(i) * 0x200;
  shimmers.push_back(s);
}

void HeroLights::struck(int element, bool dead, bool as_double) {
  using namespace hero_light;
  // Fire, thunder and ice show alone; the rest together.
  constexpr int LOUD = ELEMENT_FIRE | ELEMENT_THUNDER | ELEMENT_ICE;
  if (dead) {
    shimmer(element & ELEMENT_FIRE ? DEATH_FIRE : element & ELEMENT_THUNDER ? DEATH_THUNDER : element & ELEMENT_ICE ? DEATH_ICE : DEATH_PLAIN);
    return;
  }
  if (element & (ELEMENT_CURSE | ELEMENT_POISON)) return;  // (they have lights of their own as long as they last)
  if (element & LOUD) {
    if (element & ELEMENT_FIRE) shimmer(BURNING);
    else if (element & ELEMENT_THUNDER) shimmer(SHOCKED);
    return;
  }
  if (element & ELEMENT_HOLY) shimmer(as_double ? BLESSED_DOUBLE : BLESSED);
  if (element & ELEMENT_DARK) shimmer(DARKENED);
  if (element & ELEMENT_CUT) { if (!as_double) { shimmer(CUT_OPEN); return; } }
  if (!(element & (ELEMENT_HOLY | ELEMENT_DARK | ELEMENT_STONE))) shimmer(DODGE);
}

void HeroLights::outline(int look) {
  if (!kOutlines.loaded() || look < 0 || look >= 24) return;
  Outline o;
  o.look = look;
  o.light = look == 1 ? 0x100 : look == 2 ? 0xC0 : 0x80;
  if (closes_in(look)) o.scale += 0x60;
  outlines.push_back(o);
}

// What he has just begun, seen in how he stands now.
void HeroLights::watch(const Player& p) {
  using S = PlayerState;
  const auto himself = [](S s) {
    return s == S::Stand || s == S::Walk || s == S::Crouch || s == S::Fall || s == S::Jump || s == S::Stuck;
  };
  if (was_ == S::UnmorphMist && himself(p.state)) shimmer(hero_light::FROM_MIST);
  const bool smashing = p.state == S::Bat && p.sub == sub::BAT_SMASH;
  if (smashing && !smashed_) shimmer(hero_light::SMASHING);
  smashed_ = smashing;
  if (p.cast_fireball) shimmer(hero_light::BAT_FIRE);
  if (p.state == S::SwordWarp) {
    const bool back = p.sub > 0;
    if (was_ != S::SwordWarp) outline(hero_outline::DASH_OUT);
    if (back && !dashed_back_) outline(hero_outline::DASH_BACK);
    dashed_back_ = back;
  } else {
    dashed_back_ = false;
  }
  was_ = p.state;
}

void HeroLights::update(const Player& p, const Causes& why) {
  const int poison = why.poison, curse = why.curse;
  watch(p);
  // Nothing of it shows on the mist, in the Axe Lord armor, on stone or on the dead.
  if (p.armored() || p.state == PlayerState::Mist || p.state == PlayerState::UnmorphMist) { clear(); return; }
  if (p.state == PlayerState::Stone || p.state == PlayerState::Dying) outlines.clear();
  const bool transformed = p.state == PlayerState::Bat || p.state == PlayerState::UnmorphBat ||
                           p.state == PlayerState::Wolf || p.state == PlayerState::UnmorphWolf;
  if (transformed) outlines.clear();
  // The ripple he turns back in takes a smash's light with it.
  if (p.state == PlayerState::UnmorphBat) std::erase_if(shimmers, [](const Shimmer& s) { return s.code == hero_light::SMASHING; });
  if (poison > 0) shimmer(hero_light::POISON);
  if (curse > 0) shimmer(hero_light::CURSE);

  for (Shimmer& s : shimmers) {
    const int16_t* look = look_of(s.code);
    for (int& a : s.angle) a += look[RUNS];
    const int stays = uint16_t(look[STAYS]);
    switch (s.phase) {
      case Shimmer::Rising:
        s.level += stays == WHILE_UNBATTING ? RISES_FAST : RISES;
        if (s.level <= 0x100) break;
        s.level = 0x100;
        s.hold = std::max(1, stays);
        s.phase = Shimmer::Holding;
        break;
      case Shimmer::Holding: {
        bool goes_on = false;
        if (stays == WHILE_CURSED) goes_on = curse > 0;
        else if (stays == WHILE_POISONED) goes_on = poison > 0;
        else if (stays == WHILE_HIT || stays == WHILE_HIT_TOO) goes_on = p.state == PlayerState::Hit;
        else if (stays == WHILE_DYING || stays == WHILE_DYING_TOO) goes_on = p.anim.anim == Anim::Death;
        else if (stays == WHILE_AGUNEA) goes_on = why.agunea;
        else if (stays == WHILE_IN_WATER) goes_on = why.in_water;
        else if (stays == WHILE_UNBATTING) goes_on = p.state == PlayerState::UnmorphBat;
        else if (stays < WHILE_CURSED) goes_on = --s.hold > 0;
        if (stays == WHILE_POISONED) s.level = poison * 192 / 0xFFF + 16;
        if (!goes_on) s.phase = Shimmer::Fading;
        break;
      }
      case Shimmer::Fading:
        s.level -= FADES;
        break;
    }
  }
  std::erase_if(shimmers, [](const Shimmer& s) { return s.level < 0; });

  for (Outline& o : outlines) {
    const bool closing = closes_in(o.look);
    switch (o.phase) {
      case Outline::Still:
        if (closing && o.look != 19) o.light += 16;
        if (--o.wait <= 0) o.phase = Outline::Moving;
        break;
      case Outline::Moving:
        if (!closing) {
          o.scale += o.look == 1 ? 2 : 8;
          o.light -= o.look == 1 ? 16 : 5;
        } else if ((o.scale -= 8) <= 0x100) {
          o.scale = 0x100;
          o.wait = 8;
          o.phase = Outline::Last;
        }
        break;
      case Outline::Last:
        if (--o.wait <= 0) o.light = -1;
        break;
    }
  }
  std::erase_if(outlines, [](const Outline& o) { return o.light < 0; });
}

bool hero_light_look(const HeroLights::Shimmer& s, HeroLightLook& out) {
  const int16_t* look = look_of(s.code);
  if (!look) return false;
  // (The draw mode's 0x20 and 0x40 pick one of the console's four ways of
  // mixing, numbered as blend() in render.cpp has them; 0x10 is another flag.)
  out = {look[PALETTE], look[MIX] & 0x60};
  return true;
}

std::array<int, 3> hero_light_at(const HeroLights::Shimmer& s, int step) {
  const int16_t* look = look_of(s.code);
  if (!look) return {};
  auto shade = [&](int at, int less) {
    const int a = s.angle[size_t(step + look[at]) % s.angle.size()];
    return std::clamp(((isin(a) + 0x1000) >> 6) * s.level / std::max<int>(1, look[less]), 0, 255);
  };
  return {shade(AT_RED, LESS_RED), shade(AT_GREEN, LESS_GREEN), shade(AT_BLUE, LESS_BLUE)};
}

bool hero_outline_colour(const HeroLights::Outline& o, std::array<int, 3>& out) {
  if (!kOutlines.loaded()) return false;
  for (size_t k = 0; k < 3; ++k) out[k] = kOutlines[size_t(o.look) * 5 + k] * std::max(0, o.light) / 256;
  return true;
}

}  // namespace rq
