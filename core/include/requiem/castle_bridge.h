#pragma once
// The drawbridge at the end of the Castle Entrance approach (room object
// "castle_bridge"), following the original (sotn-decomp: no3/e_outdoor_ents.c,
// EntityCastleBridge). Our own implementation of its rules:
//
// - It waits until the camera has scrolled past x 3904, then rises: its angle
//   grows by 4 a frame (of a 4096 turn) up to 1024, a quarter turn.
// - It is drawn as 24 textured pieces (palette 0x66, the stage's pages 0xE and
//   0xF): eleven planks turning about the hinge at room x 4563, screen row
//   168, each sharing its edge with the next; then thirteen chain links hung
//   from a point on the bridge, pointing back towards a fixed point, so the
//   chain swings as the bridge rises. Draw priority 191-192: in front of the
//   player.
// - While it rises it holds the player up: the deck's height above the player
//   is worked out from the angle, and once the player has jumped (moving up)
//   and comes down onto the deck, the player is put on it and stays on it.
//
// Its positions are on screen, as in the original (screen = room - camera).
#include <cstdint>
#include "requiem/framebuffer.h"

namespace rq {

struct Room;
struct Player;
struct ScenePages;

struct CastleBridge {
  bool active = false;  // the room has the bridge and it is alive
  int step = 0;         // 0 waiting for the camera, 1 rising
  int angle = 0;        // 0..1024 (a 4096 turn)
  int hold = 0;         // 0 waiting for a jump, 1 waiting to land, 2 standing on it

  // One frame, after the player has moved. `cam_x`/`cam_y`: the camera now.
  void update(Player& player, int cam_x, int cam_y);
  // The deck's height at the player's x, in screen rows, or -1 where the
  // player isn't over the deck. Part of update; exposed for tests.
  int deck_row(int player_room_x, int cam_x) const;
};

// The pieces whose draw priority is exactly z (191 or 192).
void draw_castle_bridge(Framebuffer& fb, const ScenePages& pages, const CastleBridge& b, int cam_x, int z);

}  // namespace rq
