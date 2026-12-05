#pragma once
// Item drops and pickups, following the original's rules for breakables
// (sotn-decomp: st_common.h ReplaceBreakableWithItemDrop, e_collect.h):
//
// - A broken candle drops its item only once the player has the Cube of
//   Zoe relic; without it, nothing drops.
// - The candle's own parameter (low 12 bits) picks the item: under 0x80 a
//   prize: 0 small heart (+1 heart), 1 big heart (+5 hearts), 2-11 money
//   ($1, $25, $50, $100, $250, $400, $700, $1000, $2000, $5000). Other
//   prizes (sub-weapons, vessels) and equipment drops are TODO.
// - Touching it collects it.
//
// STAND-IN (ours until the original's drop code is worked through): how it
// falls (a small heart pops up 1 px a frame and drifts down slowly, the rest
// drop at the player's gravity), its life (6 s, blinking in the last 1.5 s),
// and its look: plain icons, because the US version's prize animation
// tables aren't located yet (the decomp's addresses are another build's).
// Not done: the pickup sounds and the money text in the corner.
#include <cstdint>
#include <vector>
#include "requiem/combat.h"
#include "requiem/fixed.h"
#include "requiem/framebuffer.h"

namespace rq {

struct Room;

struct Pickup {
  int item = 0;
  fx x = 0, y = 0;   // room px (its foot)
  fx vy = 0;
  bool on_ground = false;
  int life = 360;
  Rect box() const { return Rect{fx_floor(x) - 5, fx_floor(y) - 10, 10, 10}; }
};

// The money a money item gives (item 2-11); 0 otherwise.
int pickup_gold(int item);
// Whether this item is one the engine handles yet.
bool pickup_known(int item);

// Moves a pickup one frame against the room; false once it should vanish.
bool update_pickup(Pickup& p, const Room& room);
// Adds what it gives to the stats.
void collect_pickup(const Pickup& p, PlayerStats& stats);
void draw_pickup(Framebuffer& fb, const Pickup& p, int cam_x, int cam_y, uint32_t frame);

}  // namespace rq
