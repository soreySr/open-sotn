// Maria after the Hippogryph: Alucard's guide and Maria; see hip_meeting.h.
#include "requiem/hip_meeting.h"

#include "requiem/cutscene.h"
#include "requiem/input.h"

namespace rq {

void HipMeeting::spawn(int id, int room_x, int room_y) {
  (void)room_x;
  if (id == kGuideId) {
    guide = true;
    guide_step = 0;
  } else if (id == kMariaId) {
    here = true;
    x = fx_from_int(kStartX);
    y = room_y;
    set_step(Waiting);
    frame = 1;
  }
}

// The disc's (frames, picture) pairs: 0xFF holds the last picture, 0 starts over.
bool HipMeeting::animate(const CutsceneData& data, int which) {
  if (size_t(which) >= data.anims.size()) return false;
  const std::vector<uint8_t>& t = data.anims[size_t(which)];
  if (pose_timer > 0) {
    --pose_timer;
    return true;
  }
  if (size_t(pose * 2 + 1) >= t.size() || t[size_t(pose * 2)] == 0xFF) return false;
  if (t[size_t(pose * 2)] == 0) pose = 0;
  pose_timer = t[size_t(pose * 2)] - 1;
  frame = t[size_t(pose * 2 + 1)];
  ++pose;
  return true;
}

void HipMeeting::update(int player_x, bool prize_lying, int cam_x, uint32_t& flags, bool skipping,
                        const CutsceneData& data) {
  hold = false;
  pad = 0;
  stop_x = -1;
  if (guide) {
    switch (guide_step) {
      case 0:  // until the Life Max Up is taken
        if (!prize_lying) {
          flags |= F_PRIZE_TAKEN;
          guide_step = 1;
        }
        break;
      case 1:  // walked right to his place
        hold = true;
        pad = BTN_RIGHT;
        if (player_x > kInsideX) flags |= F_INSIDE;
        if (player_x > kStopX) {
          pad = 0;
          stop_x = kStopX;
          guide_step = 2;
        }
        break;
      default:  // still until she is gone
        hold = true;
        if (flags & F_RELEASE) {
          hold = false;
          guide = false;
        }
        break;
    }
  }

  if (!here) return;
  if (skipping && step < Turning) set_step(Turning);
  if (step == Waiting || step == Holding) {
    frame = step;
    if (flags & (uint32_t(F_FIRST_POSE) << (step - Waiting))) set_step(step + 1);
  } else if (step <= LastAnim) {
    animate(data, step - FirstAnim);
    if (flags & (uint32_t(F_FIRST_POSE) << (step - Waiting))) set_step(step + 1);
  } else if (step == Turning) {
    if (!animate(data, Turning - FirstAnim)) set_step(Walking);
  } else {
    animate(data, Walking - FirstAnim);
    x += kWalkSpeed;
    if (fx_floor(x) - cam_x > kGoneX) {
      flags |= F_RELEASE;
      here = false;
    }
  }
}

uint32_t HipMeeting::hash() const {
  if (!active()) return 0;
  uint32_t h = uint32_t(guide) | uint32_t(guide_step) << 1 | uint32_t(here) << 3 | uint32_t(step) << 4 |
               uint32_t(frame) << 9 | uint32_t(pose) << 16 | uint32_t(pose_timer) << 24;
  return h ^ uint32_t(x) * 2654435761u;
}

}  // namespace rq
