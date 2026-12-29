// Richter and Alucard about the arena's fight; see arena_scene.h.
#include "requiem/arena_scene.h"

#include "requiem/anim_pairs.h"
#include "requiem/cutscene.h"
#include "requiem/input.h"

namespace rq {

namespace {
// The disc's animations: Richter's three, then Alucard looking up and down.
enum : int { RICHTER_WAITS, RICHTER_CALLS, RICHTER_LAST, ALUCARD_UP, ALUCARD_DOWN };
enum : int { COMING, READY, FRONT, CALLING, POINTING, GOING, WHITE };
constexpr int kFull = 0x80, kDim = 8, kWhiteStart = 0x60;

// False once it has ended (or there is none).
bool animate(const CutsceneData& d, int which, int& pose, int& timer, int& picture) {
  if (size_t(which) >= d.anims.size() || d.anims[size_t(which)].size() < 2) return false;
  return play_pairs(pose, timer, picture, d.anims[size_t(which)].data()) != 0;
}
}  // namespace

void ArenaScene::spawn(int id, int room_x, int room_y) {
  if (id == kGuideId) {
    guide = WalkIn;
  } else if (id == kRichterId) {
    here = true;
    step = COMING;
    light = 0;
    x = room_x;
    y = room_y;
    frame = 1;
    pose = pose_timer = 0;
  }
}

void ArenaScene::steer(int player_x, bool grounded, uint16_t form_button, uint32_t frame_count, uint32_t& flags, bool skipping,
                       const CutsceneData& data) {
  const auto look = [&](int g) { guide = g; look_pose_ = look_timer_ = 0; };
  const auto free_him = [&] {
    guide = None;
    picture = 0;
    hold = false;
    let_go = true;
  };
  hold = true;
  switch (guide) {
    case WalkIn:
      if (player_x <= kPlaceX) { hold = false; break; }
      if (form_button) { pad = frame_count & 1 ? form_button : uint16_t(0); break; }
      if (player_x > kRightWayIn || shut) {  // in from the right
        shut |= player_x < kInsideRight;  // (before, the gate would come up in front of him)
        pad = BTN_LEFT;
        if (player_x > kPlaceX + 4) break;
        pad = 0;
      }
      shut = true;
      place_x = kPlaceX;
      flags |= IN_PLACE;
      guide = Placed;
      break;
    case Placed:
      place_x = kPlaceX;
      if (flags & BEGIN) guide = ToMiddle;
      break;
    case ToMiddle:
      pad = BTN_RIGHT;
      if (player_x < kMiddleX) break;
      pad = 0;
      look(LookUp);
      break;
    case LookUp:
      if (grounded) animate(data, ALUCARD_UP, look_pose_, look_timer_, picture);
      if (flags & LOOK_DOWN) look(LookDown);
      break;
    case LookDown:
      if (!animate(data, ALUCARD_DOWN, look_pose_, look_timer_, picture)) free_him();
      break;
    case LastWord:
      if (form_button) { pad = frame_count & 1 ? form_button : uint16_t(0); break; }
      if (!grounded) break;
      flags |= IN_PLACE;
      guide = LastWait;
      break;
    default:
      if (!(flags & SAID)) break;
      guide = None;
      hold = false;
      said = true;
  }
  if (skipping && guide > Placed && guide < LastWord) free_him();
}

void ArenaScene::act(uint32_t flags, bool skipping, const CutsceneData& data) {
  const auto turn = [&](int s) { step = s; pose = pose_timer = 0; };
  if (skipping && step < GOING) turn(GOING);
  switch (step) {
    case COMING:
      if (!(flags & BEGIN)) break;
      animate(data, RICHTER_WAITS, pose, pose_timer, frame);
      if (light < kFull) ++light;
      if (flags & POSE_FRONT) turn(FRONT);
      break;
    case FRONT:
      if (light < kFull) ++light;
      frame = 1;
      if (flags & POSE_CALL) turn(CALLING);
      break;
    case CALLING:
      light = kFull;
      animate(data, RICHTER_CALLS, pose, pose_timer, frame);
      if (flags & POSE_LAST) turn(POINTING);
      break;
    case POINTING:
      animate(data, RICHTER_LAST, pose, pose_timer, frame);
      if (flags & LEAVE) turn(GOING);
      break;
    case GOING:
      if (--light > kDim) break;
      light = kWhiteStart;
      turn(WHITE);
      break;
    default:
      light -= 2;
      if (light <= 0) here = false;
  }
}

void ArenaScene::update(int player_x, bool grounded, uint16_t form_button, uint32_t frame_count, uint32_t& flags, bool skipping,
                        const CutsceneData& data) {
  hold = false;
  pad = 0;
  place_x = -1;
  if (guide != None) steer(player_x, grounded, form_button, frame_count, flags, skipping, data);
  if (here) act(flags, skipping, data);
}

uint32_t ArenaScene::hash() const {
  uint32_t h = uint32_t(guide) | uint32_t(here) << 4 | uint32_t(step) << 5 | uint32_t(light) << 8 | uint32_t(frame) << 16;
  return h ^ uint32_t(picture) * 40503u ^ uint32_t(pose_timer + look_timer_ * 64) * 2654435761u;
}

}  // namespace rq
