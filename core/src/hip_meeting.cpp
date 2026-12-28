// Maria after the Hippogryph: Alucard's guide and Maria; see hip_meeting.h.
#include "requiem/hip_meeting.h"

#include <algorithm>

#include "requiem/cutscene.h"
#include "requiem/game_tables.h"
#include "requiem/input.h"

namespace rq {
namespace {
const GameTable<int16_t> kBalloonPlaces("bo5.balloon_places", 2 * HipMeeting::Balloon::kPieces * 2);  // x, y of Richter's four, then Trevor's
}  // namespace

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
  } else if (id == kBalloonId || id == kBalloonId + 1) {
    balloons[size_t(id - kBalloonId)].age = 0;
  }
}

// Each piece has eight frames to open in, once the one before it is open, and
// eight to close in, last first. The dots grow a pixel each way every other
// frame, the puff one a frame, the picture two, and half as much again in height.
HipMeeting::Balloon::Size HipMeeting::Balloon::piece(int n) const {
  if (!shown()) return {};
  const int opened = std::clamp(age - n * kStep, 0, kStep);
  const int closed = std::clamp(age - (kPieces * kStep + kStay) - (kPieces - 1 - n) * kStep, 0, kStep);
  const int whole = opened - closed, half = opened / 2 - closed / 2;
  if (n < 2) return {half, half};
  if (n == 2) return {whole, whole};
  return {2 * whole, 2 * whole + half};
}

bool HipMeeting::balloon_place(int whose, int piece, int& sx, int& sy) {
  if (!kBalloonPlaces.loaded()) return false;
  const size_t at = size_t(whose * Balloon::kPieces + piece) * 2;
  sx = kBalloonPlaces[at];
  sy = kBalloonPlaces[at + 1];
  return true;
}

// The view goes ahead of him by as much as he is past kLeadFromX.
void HipMeeting::lead_to(int player_x) {
  const int wanted = kLeadAlone - (std::clamp(player_x, kLeadFromX, kStopX) - kLeadFromX);
  lead += std::clamp(wanted - lead, -1, 1);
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
  for (Balloon& b : balloons)
    if (b.shown() && (skipping || ++b.age >= Balloon::kGone)) b.age = -1;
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
        lead_to(player_x);
        if (player_x > kInsideX) flags |= F_INSIDE;
        if (player_x > kStopX) {
          pad = 0;
          stop_x = kStopX;
          guide_step = 2;
        }
        break;
      case 2:  // still until she is gone
        hold = true;
        lead_to(kStopX);
        if (flags & F_RELEASE) guide_step = 3;
        break;
      default:  // the view comes back to him
        hold = true;
        lead_to(kLeadFromX);
        if (lead == kLeadAlone) hold = guide = false;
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
  return h ^ uint32_t(x) * 2654435761u ^ uint32_t(kLeadAlone - lead) << 12;
}

}  // namespace rq
