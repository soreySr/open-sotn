#pragma once
// Coloured light on Alucard's own picture: the shimmer that runs over him as
// a drink takes effect, a cure works or a wound heals, and that stays on him
// while he is poisoned or cursed; and the glowing copy of him that swells
// away or closes in. Drawing only.
//
// Behaviour as the original's EntityPlayerBlinkWhite and EntityPlayerOutline
// (sotn-decomp: src/dra/7879C.c; US), written as our own. Which colours each
// kind has, and how long it lasts, are rows of two tables on your disc.
//
// - A shimmer brightens by 10 a frame to 256, stays for its row's time (or
//   as long as its cause: a hit, poison, a curse), and fades by 10 a frame.
//   (That of leaving the mist brightens by 80.)
//   Its light waves along him, each of red, green and blue at its own place
//   in the wave: down eight strips, or (code 0x40 and up) round his edges
//   and dark at the middle. The shimmer of poison weakens as it wears off.
//   Most light is added to his picture; that of poison, a curse and a dark
//   blow is taken away from it: poison's is green, so he turns purple.
// - An outline is him in one colour: eight frames as he is, then growing by
//   8/256 a frame as it dims; or it starts larger and closes on him.
#include <array>
#include <cstdint>
#include <vector>

namespace rq {

struct Player;
enum class PlayerState : uint8_t;

namespace hero_light {  // shimmers by code, as the drinks' cues name them
constexpr int HEAL_A = 0x44, HEAL_B = 0x48, GUARD_A = 0x43, GUARD_B = 0x51, DODGE = 0x58, POISON = 0x16, CURSE = 0x17;
// The blow that struck him, and the one that killed him.
constexpr int CUT_OPEN = 0x42, BURNING = 0x45, SHOCKED = 0x46, DARKENED = 0x62, BLESSED = 0x68, BLESSED_DOUBLE = 0x63, DEATH_FIRE = 0x4F,
              DEATH_THUNDER = 0x59, DEATH_ICE = 0x5A, DEATH_PLAIN = 0x53;
constexpr int GHOST = 0x26;  // the colours of the Talisman's red ghost (hero_effects.h)
// What he does himself, or what is done with him.
constexpr int LEVEL_UP = 0x4A, FROM_MIST = 0x5B, DROWNING = 0x4E, AGUNEA = 0x52, SMASHING = 0x5C, BAT_FIRE = 0x05, SPIRIT = 0x67,
              ROD_EDGES = 0x47, ROD_STRIPS = 0x40;
}

namespace hero_outline {  // outlines by row
constexpr int MAGIC_FULL = 0, FUMBLE = 1, AGUNEA_STRIKES = 2, LEVEL_UP = 10, METAMORPHOSIS = 17, DASH_OUT = 20, DASH_BACK = 21,
              SOUL_STEAL = 22, SWORD_BROTHERS = 23;
}

struct HeroLights {
  struct Shimmer {
    enum Phase : uint8_t { Rising, Holding, Fading };
    int code = 0, level = 0, hold = 0;
    Phase phase = Rising;
    std::array<int, 8> angle{};
  };
  struct Outline {
    int look = 0, light = 0, scale = 0x100, wait = 8;
    enum Phase : uint8_t { Still, Moving, Last } phase = Still;
  };
  std::vector<Shimmer> shimmers;
  std::vector<Outline> outlines;

  bool any() const { return !shimmers.empty() || !outlines.empty(); }
  void clear() { shimmers.clear(); outlines.clear(); }
  void shimmer(int code);  // nothing if the same one is on him already
  void outline(int look);
  // A blow of this element (status.h) landed on him, or killed him; his
  // double takes a holy one otherwise.
  void struck(int element, bool dead, bool as_double = false);
  // What keeps some of them on him, besides what he does.
  struct Causes { int poison = 0, curse = 0; bool in_water = false, agunea = false; };
  // One frame, after his own. What he does by himself (out of the mist, a
  // wing smash or a fireball as a bat, a sword's dash) lights him from here.
  void update(const Player& p, const Causes& why);

 private:
  void watch(const Player& p);
  PlayerState was_{};
  bool smashed_ = false, dashed_back_ = false;
};

// How they look: a shimmer's light at one of its eight steps, 128 = the
// picture as it is; which palette it is made of (0x103 and 0x15F: white) and
// how it is mixed in. False without the tables.
struct HeroLightLook { int palette = 0, blend = 0; };
bool hero_light_look(const HeroLights::Shimmer& s, HeroLightLook& out);
std::array<int, 3> hero_light_at(const HeroLights::Shimmer& s, int step);
bool hero_outline_colour(const HeroLights::Outline& o, std::array<int, 3>& out);

}  // namespace rq
