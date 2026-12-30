#pragma once
// The pause menu's button settings: which button of the controller does each
// of the seven things Alucard has a button for (System, "Button settings").
//
// The platform's own keys and controller buttons come first and never change:
// a key stands for one button of the original's controller (input.h), and the
// set-up only says what that button makes him do. So the menus, the map, the
// shop and the talks keep their buttons whatever is chosen here, as in the
// original, and the choice is kept in the save file with the game it is for.
// The touch screen's buttons show what they do, so they are left out of it
// (InputFrame::direct).
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

#include "requiem/input.h"

namespace rq {

struct ButtonSetup {
  // The controller's buttons in the page's order (its columns).
  enum Pad : int { SQUARE, CIRCLE, CROSS, TRIANGLE, R2, L1, R1, L2, PADS };
  // What needs a button, in the page's order (its rows).
  enum Deed : int { RIGHT_HAND, LEFT_HAND, JUMP, SPECIAL, WOLF, MIST, BAT, DEEDS };

  // Each deed's button. As the game starts, deed n has button n and L2 is free.
  std::array<int, DEEDS> button{{SQUARE, CIRCLE, CROSS, TRIANGLE, R2, L1, R1}};

  bool usual() const { return button == ButtonSetup{}.button; }
  // Whether every deed has a button to itself.
  bool complete() const {
    unsigned taken = 0;
    for (const int b : button) {
      if (b < 0 || b >= PADS || (taken >> b & 1)) return false;
      taken |= 1u << b;
    }
    return true;
  }
  // The button left over: seven deeds have one each of the eight, so there is
  // always one (L2 as the game starts). With the Twin Emblem it swaps the
  // sub-weapons: once the page has a row for that too, all eight are given out,
  // and this one is that row's. So a save needs only the seven.
  int spare() const {
    for (int b = PADS - 1; b > 0; --b)
      if (std::find(button.begin(), button.end(), b) == button.end()) return b;
    return 0;
  }
  bool spare_held(uint16_t pad) const { return (pad & kBit[size_t(spare())]) != 0; }
  // The buttons held on the controller, as the deeds they are for. Directions,
  // Start and Select pass through.
  uint16_t apply(uint16_t pad) const {
    uint16_t out = pad;
    for (const uint16_t bit : kBit) out &= uint16_t(~bit);
    for (size_t deed = 0; deed < button.size(); ++deed)
      if (pad & kBit[size_t(std::clamp(button[deed], 0, PADS - 1))]) out |= kBit[deed];  // (deed n's own bit is button n's)
    return out;
  }

 private:
  static constexpr std::array<uint16_t, PADS> kBit{
      {BTN_ATTACK, BTN_ATTACK2, BTN_JUMP, BTN_BACKDASH, BTN_WOLF, BTN_MIST, BTN_BAT, BTN_L2}};
};

}  // namespace rq
