#include "requiem/opening_run.h"

#include "requiem/input.h"
#include "requiem/player.h"

namespace rq {

void OpeningRun::update(Player& player, int cam_x) {
  if (!active) return;
  if (step == 0) {  // set up: at the screen's left edge, hidden, no buttons
    pad = 0;
    lead = 0;
    player.x = fx_from_int(cam_x);
    hide_player = true;
    step = 1;
    return;
  }
  // Part 3 eases the player's lead back from 192 px to 128, a pixel a
  // frame, carrying them a little slower while it does.
  if (step == 3) {
    const bool easing = lead > 128;
    if (easing) --lead;
    push = easing ? FX(3.5) : FX(4.5);
  }
  // How far the run carries the player this frame, besides their own steps.
  static constexpr fx kCarry[5] = {0, FX(6), FX(8.5), 0, FX(4.5)};
  player.x += step == 3 ? push : step < 5 ? kCarry[step] : FX(4.5);

  // Moving on: in sight (camera past 0x800) the player appears and runs;
  // the lead grows 4 px a frame to 192; once eased back the run holds
  // steady to the gate (camera past 0xF80), where it jumps, letting go of
  // right once on the way down.
  if (step == 1 && cam_x > 0x800) {
    pad = BTN_RIGHT;
    hide_player = false;
    step = 2;
  } else if (step == 2 && (lead += 4) == 192) {
    push = FX(4.5);
    step = 3;
  } else if (step == 3 && push == FX(4.5)) {
    step = 4;
  } else if (step == 4 && cam_x > 0xF80) {
    pad = BTN_RIGHT | BTN_JUMP;
    released = false;
    step = 5;
  } else if (step >= 5) {
    const bool let_go = player.vy > 0 && !released;
    if (let_go) released = true;
    pad = let_go ? uint16_t(BTN_JUMP) : uint16_t(BTN_RIGHT | BTN_JUMP);
  }
}

void DoorPush::update(Player& player, int cam_x) {
  dusty = false;
  if (!active) return;
  if (step == 0) {  // 8 px in from the screen's left, holding right, carried 2.5 px a frame
    pad = BTN_RIGHT;
    speed = FX(2.5);
    player.x = fx_from_int(cam_x + 8);
    step = 1;
    return;
  }
  if (step == 1) {  // until past room x 120, then the buttons are let go
    player.x += speed;
    if (fx_floor(player.x) <= 120) return;
    pad = 0;
    step = 2;
    return;
  }
  // The carry runs down by 5/32 a frame; when it's gone, control returns.
  if (speed == 0) {
    active = false;
    finished = true;
    return;
  }
  dusty = true;
  dust_x = player.x;
  speed -= FX(5.0 / 32);
  player.x += speed;
}

}  // namespace rq
