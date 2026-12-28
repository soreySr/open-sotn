#pragma once
// What four of the shields do beyond guarding, to look at: the lightning over
// him as the Iron Shield stops a blow, and the Fire Shield's changing colours
// with the copies it leaves behind. Drawing only, so none of it is in the
// state's hash. What they give him (safety, hearts) is in game_shields.cpp.
//
// Behaviour as the original's weapon files 10 and 29 (sotn-decomp:
// src/weapon/w_010.c, w_029.c, func_ptr_80170004 of each; US), written as our
// own. The lightning's poses and both runs of colours are tables on your disc.
//
// - A bolt stands on him, facing as the shield did, until its poses are
//   through. It goes early when the shield does.
// - The Fire Shield takes the next of its five palettes every other frame,
//   also while it flies off. Held, it leaves a copy where it is on every
//   fifth frame. A copy stays put for 20 frames, sinking to a dark red, in
//   palettes of its own, and goes with the shield.
#include <cstdint>
#include <string>
#include <vector>

#include "requiem/fx_draw.h"
#include "requiem/shield.h"

namespace rq {

struct Player;

struct ShieldFx {
  static constexpr int COPY_EVERY = 5, COPY_LIFE = 20;
  struct Bolt { bool left = false; int age = 0; };
  struct Copy { int x = 0, y = 0, frame = 0, age = 0; bool left = false; };
  std::vector<Bolt> bolts;
  std::vector<Copy> copies;

  void clear() { bolts.clear(); copies.clear(); }
  void strike(const ShieldState& s) { bolts.push_back({s.facing_left, 0}); }
  // Once a frame, after the shield's own update; `clock` counts the game's frames.
  void update(const ShieldState& s, const Player& p, uint32_t clock);
  // Adds what shows now, in front of him. `set` and `palette`: the shield's
  // own pictures and the first of its colours.
  void draw(FxList& out, const std::string& set, int palette, const Player& p, uint32_t clock) const;

  static int copy_light(int age);  // 128: the colours as they are
};

// How far past its first palette the Fire Shield is now (0 without the disc).
int fire_shield_colour(uint32_t clock);

}  // namespace rq
