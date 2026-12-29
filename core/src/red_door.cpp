// The red doors between areas; see red_door.h.
#include "requiem/red_door.h"

#include <cstdio>
#include <cstdlib>

#include "requiem/input.h"
#include "requiem/player.h"
#include "requiem/room.h"
#include "requiem/sfx_ids.h"

namespace rq {

namespace {
constexpr int kWallCode = 0x03;  // solid (the rooms' own wall code)
constexpr int kOpenCode = 0x00;  // the doorway as the room stores it: clear
constexpr int kSfxVolume = 0x60, kSfxPan = 6;
}  // namespace

RedDoor RedDoor::make(int object, int obj_x, int obj_y, int params, const Player& p) {
  RedDoor d;
  d.object = object;
  d.opens_right = params & 0x100;
  d.inner = params & 0x10;
  d.x = obj_x + (d.opens_right ? -4 : 4);  // 4 px in from its object, away from the way it opens
  d.y = obj_y + 31;
  if (d.within_reach(p)) {  // arriving through it: open, and walk him clear
    d.step = PushOut;
    d.angle = d.open_angle();
  }
  return d;
}

bool RedDoor::within_reach(const Player& p) const {
  return std::abs(fx_floor(p.x) - x) <= kReachX && std::abs(fx_floor(p.y) - y) <= kReachY;
}

void RedDoor::update(const Player& p, Room& room) {
  sound = 0;
  notice = false;
  ++glow;
  pan = opens_right ? kSfxPan : -kSfxPan;
  const uint16_t toward = passing_right() ? BTN_RIGHT : BTN_LEFT;
  const uint16_t away = opens_right ? BTN_LEFT : BTN_RIGHT;
  switch (step) {
    case Closed: {
      pad = 0;
      const bool from_left = both_ways ? fx_floor(p.x) < x : opens_right;
      const bool facing = from_left != p.facing_left;
      if (p.state == PlayerState::Walk && facing && within_reach(p)) {
        if (sealed && !unlocked) {
          if (!told) told = notice = true;
          break;
        }
        sound = sfx::DOOR_OPEN;
        to_right = from_left;
        step = Opening;
      }
      break;
    }
    case Opening:
      pad = 0;  // input locked while it swings open
      angle += opens_right ? -kTurnSpeed : kTurnSpeed;
      if (opens_right ? angle <= open_angle() : angle >= open_angle()) {
        angle = open_angle();
        step = PassThrough;
      }
      break;
    case PassThrough:
      pad = by_actor ? 0 : toward;  // until the room changes (or the actor shuts it)
      if (both_ways && !by_actor && !within_reach(p)) {
        pad = 0;
        sound = sfx::DOOR_OPEN;
        step = Closing;
      }
      break;
    case PushOut:
      pad = away;
      if (!within_reach(p)) { pad = 0; sound = both_ways ? int(sfx::DOOR_OPEN) : 0; step = Closing; }
      break;
    case Closing:
      pad = 0;
      angle += opens_right ? kTurnSpeed : -kTurnSpeed;
      if (opens_right ? angle >= kClosedAngle : angle <= kClosedAngle) {
        angle = kClosedAngle;
        sound = both_ways ? 0 : int(sfx::DOOR_CLOSE_A);  // (those are heard as they start to shut)
        step = Closed;
        by_actor = false;
      }
      break;
  }
  write_wall(room);
}

int RedDoor::tile_x() const { return (x >= 0 ? x : x - 15) / 16; }
int RedDoor::tile_y() const { return (y - 24 >= 0 ? y - 24 : y - 39) / 16; }

// The doorway's four tiles: the shut set while it is closed, the open set
// from the moment it starts to open until it has shut again (the
// original's animCurFrame 1 and 0). Pictures and collision codes come from
// the room's swaps "red_shut_TX_TY" / "red_open_TX_TY" (import_rooms.cpp,
// the stage's red door tile table); the wall below then settles collision.
void RedDoor::write_wall(Room& room) const {
  const bool tiles_open = step != Closed;
  if (tiles_open != tiles_shown_open || !tiles_written) {
    char name[32];
    std::snprintf(name, sizeof name, "%s_%d_%d", tiles_open ? "red_open" : "red_shut", tile_x(), tile_y());
    room.apply_swap(name);
    tiles_shown_open = tiles_open;
    tiles_written = true;
  }
  const int tx = tile_x();
  const int ty0 = tile_y();
  for (int k = 0; k < 4; ++k) {
    const int ty = ty0 + k;
    if (tx < 0 || ty < 0 || tx >= room.width || ty >= room.height) continue;
    uint8_t* cell = &room.codes[size_t(ty) * size_t(room.width) + size_t(tx)];
    *cell = uint8_t(open() ? kOpenCode : kWallCode);
    if (inner && tx > 0) cell[-1] = *cell;
  }
}

}  // namespace rq
