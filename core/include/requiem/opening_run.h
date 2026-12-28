#pragma once
// The scripted opening run through the Castle Entrance approach (room object
// "push_alucard"), following the original (sotn-decomp: no3/e_outdoor_ents.c,
// EntityPushAlucard). Our own implementation of its rules. While it runs the
// player's own input is ignored and the run supplies the buttons instead:
//
//   0. Start: the player is put at the screen's left edge and hidden, and the
//      camera keeps the player 0 px from the screen's left.
//   1. The camera sweeps right: the player is carried 6 px a frame, no
//      buttons, until the camera passes x 0x800.
//   2. The player appears and runs right (holding right) with an extra 8.5 px
//      a frame, while the player's place on screen moves from 0 to 192 px
//      (4 a frame).
//   3. The extra push drops to 3.5 while that place eases back to 128, one px
//      a frame, then becomes 4.5.
//   4. Extra 4.5 px a frame until the camera passes x 0xF80, then jump.
//   5. Keep jumping right (4.5 extra); the first frame the player falls,
//      right is let go for that one frame.
//
// The game leaves fading copies behind him all through it (after_images.h)
// and gives the shout as he leaps.
#include <cstdint>

namespace rq {

struct Player;

struct OpeningRun {
  bool active = false;
  int step = 0;
  int lead = 128;        // the player's place on screen, px from the left
  int32_t push = 0;      // extra speed, 16.16
  bool released = false; // step 5: right let go once
  uint16_t pad = 0;      // buttons the run holds for the player
  bool hide_player = false;

  // One frame, after the player has moved. `cam_x`: the camera now.
  void update(Player& player, int cam_x);
};

// The push through the castle door (room object "castle_door_transition"),
// following the original (EntityCastleDoorTransition): unless the opening is
// already over, the player starts 8 px from the screen's left, holding right
// and carried an extra 2.5 px a frame until past room x 120; then the buttons
// are let go and the extra speed runs down by 5/32 a frame to nothing (16
// frames), kicking up a puff of dust at each, and the player has control.
struct DoorPush {
  bool active = false;
  int step = 0;
  int32_t speed = 0;     // 16.16
  uint16_t pad = 0;
  bool dusty = false;    // it kicks up dust this frame, where he stood:
  int32_t dust_x = 0;    // room x, 16.16
  bool finished = false; // the opening is over (the original's PROLOGUE_COMPLETE)

  void update(Player& player, int cam_x);
};

}  // namespace rq
