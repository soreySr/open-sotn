#pragma once
#include <cstdint>

namespace rq {

// Logical buttons. Platforms map keyboards/gamepads onto these; the simulation
// never sees raw devices, which keeps replays and scripted tests identical.
enum Button : uint16_t {
  BTN_LEFT   = 1 << 0,
  BTN_RIGHT  = 1 << 1,
  BTN_UP     = 1 << 2,
  BTN_DOWN   = 1 << 3,
  BTN_JUMP   = 1 << 4,
  BTN_ATTACK = 1 << 5,
  BTN_START  = 1 << 6,
  BTN_BACKDASH = 1 << 7,  // Triangle on the original controller
  BTN_BAT    = 1 << 8,    // R1: bat form
  BTN_MIST   = 1 << 9,    // L1: mist form
  BTN_WOLF   = 1 << 10,   // R2: wolf form
  BTN_ATTACK2 = 1 << 11,  // Circle: the left hand's item
  BTN_SELECT = 1 << 12,   // the castle map
  BTN_L2     = 1 << 13,   // L2: swaps the sub-weapons with the Twin Emblem, unless the button settings give it something
};

struct InputFrame {
  uint16_t held = 0;  // buttons held down this frame
  uint16_t direct = 0;  // held on the touch screen: what they show, whatever the button settings say
};

}  // namespace rq
