#pragma once
// The button commands for his weapons' special moves and his spells: the
// direction buttons in a certain order, each soon enough after the last,
// then an attack button. The commands themselves are the game's published
// ones (its Spells page shows them); how strictly each step is read and how
// long it may take follow the original (sotn-decomp: src/dra/704D0.c; US).
// Our own reader: every command is a list of steps, all read the same way.
//
// "Forward" and "back" are fixed when a command begins, so turning round in
// the middle of one doesn't lose it.
#include <cstddef>
#include <array>
#include <cstdint>

namespace rq {

class HandCommands {
 public:
  enum Id { BACK_FORWARD, QUARTER_CIRCLE, DARK_METAMORPHOSIS, SUMMON_SPIRIT, HELLFIRE, TETRA_SPIRIT, SOUL_STEAL, SWORD_BROTHERS, COUNT };
  // One frame of the pad.
  void update(uint16_t held, uint16_t pressed, bool facing_left, bool low_ceiling);
  // The directions are done: an attack now does it.
  bool ready(Id id) const;
  void used(Id id) { track_[size_t(id)] = Track{}; }
  void clear() { track_ = {}; }
  bool any() const;
  uint32_t hash() const;

 private:
  struct Track { int step = 0, left_frames = 0; bool facing_left = false; };
  std::array<Track, COUNT> track_{};
};

}  // namespace rq
