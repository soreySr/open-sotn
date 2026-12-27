// The clock room's meeting: Alucard's guide and Maria; see clock_meeting.h.
#include "requiem/clock_meeting.h"

#include <algorithm>

#include "requiem/cutscene.h"
#include "requiem/input.h"
#include "requiem/sfx_ids.h"

namespace rq {
namespace {
// What Maria shows in each step from Waiting to LastPose: one of the disc's
// animations, or a single picture held.
struct Pose { int anim, picture; };
constexpr Pose kPoses[] = {
    {-1, 1}, {-1, 2}, {2, 0}, {3, 0}, {4, 0}, {-1, 19}, {-1, 18}, {7, 0}, {8, 0}, {9, 0}, {10, 0},
};
constexpr int kTurnAnim = 11, kRunAnim = 12, kLeapAnim = 13;
}  // namespace

void ClockMeeting::spawn(int id, int screen_x, int screen_y) {
  if (id == kGuideId) {
    guide = true;
    guide_step = 0;
  } else if (id == kMariaId) {
    here = true;
    x = fx_from_int(screen_x);
    y = fx_from_int(screen_y);
    vx = vy = 0;
    set_step(Waiting);
    frame = kPoses[0].picture;
  }
}

// One frame of an animation: (frames to hold, picture) pairs, 0xFF holding
// the last picture and 0 starting over.
ClockMeeting::Played ClockMeeting::animate(const CutsceneData& data, int which) {
  if (size_t(which) >= data.anims.size()) return Played::Ended;
  const std::vector<uint8_t>& t = data.anims[size_t(which)];
  const auto pair = [&t](int i) { return size_t(i * 2 + 1) < t.size() ? &t[size_t(i * 2)] : nullptr; };
  Played result = Played::Holding;
  if (!pose_timer) {
    const uint8_t* now = pair(pose);
    if (!now || now[0] == 0xFF) return Played::Ended;
    const bool over = now[0] == 0;
    if (over) now = pair(pose = 0);
    pose_timer = now[0];
    frame = now[1];
    ++pose;
    if (over) return Played::Ended;  // the first picture gets one frame more
    result = Played::NewPose;
  }
  --pose_timer;
  return result;
}

// Running, her feet heard from where she is.
void ClockMeeting::run(const CutsceneData& data) {
  if (animate(data, kRunAnim) == Played::NewPose && (pose == 3 || pose == 7))
    sounds.push_back({sfx::STOMP_SOFT_B, kStepVolume, std::clamp((fx_floor(x) - 120) / 16, -8, 8)});
  x += vx;
}

void ClockMeeting::update(int player_x, uint32_t& flags, bool skipping, const CutsceneData& data) {
  sounds.clear();
  statue_due = false;

  if (guide) {
    pad = 0;
    if (guide_step == 0) {
      pad = BTN_RIGHT;
      guide_step = 1;
    } else if (guide_step == 1) {
      if (player_x >= kInsideX) flags |= F_INSIDE;
      pad = player_x >= kTurnX ? BTN_LEFT : BTN_RIGHT;
      if (player_x >= kTurnX) guide_step = 2;
    } else if (flags & F_RELEASE) {
      guide = false;
      statue_due = true;
    }
  }

  if (!here) return;
  if (skipping && step < Turning) set_step(Turning);
  switch (step) {
    case Turning:
      if (animate(data, kTurnAnim) == Played::Ended) {
        set_step(Running);
        vx = kRunSpeed;
      }
      break;
    case Running:
      run(data);
      if (fx_floor(x) > kLeapX) {
        set_step(Leaping);
        vy = kLeapSpeed;
      }
      break;
    case Leaping:
      animate(data, kLeapAnim);
      vy += kGravity;
      x += vx;
      y += vy;
      if (vy > 0 && fx_floor(y) > kLedgeY) {
        vy = 0;
        set_step(RunningOff);
      }
      break;
    case RunningOff:
      run(data);
      if (fx_floor(x) > kOffX) flags |= F_GONE;
      if (fx_floor(x) > kGoneX) here = false;
      break;
    default: {
      const Pose& p = kPoses[step - Waiting];
      if (p.anim < 0) frame = p.picture;
      else animate(data, p.anim);
      if (flags & (uint32_t(F_FIRST_POSE) << (step - Waiting))) set_step(step + 1);
      break;
    }
  }
}

uint32_t ClockMeeting::hash() const {
  if (!active()) return 0;
  uint32_t h = uint32_t(guide) | uint32_t(guide_step) << 1 | uint32_t(here) << 3 | uint32_t(step) << 4 |
               uint32_t(frame) << 8 | uint32_t(pose) << 16 | uint32_t(pose_timer) << 24;
  h ^= uint32_t(x) * 2654435761u;
  return h ^ uint32_t(y) * 2246822519u;
}

}  // namespace rq
