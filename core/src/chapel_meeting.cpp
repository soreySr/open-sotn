// Maria in the Royal Chapel: Alucard's guide and Maria; see chapel_meeting.h.
#include "requiem/chapel_meeting.h"

#include <algorithm>

#include "requiem/anim_pairs.h"
#include "requiem/cutscene.h"
#include "requiem/input.h"
#include "requiem/sfx_ids.h"

namespace rq {
namespace {
enum { ANIM_TURN, ANIM_RUN, ANIM_LEAP, ANIMS };  // cutscene.json "dai", actor_anims
constexpr int WAITING_PICTURE = 10;
constexpr fx RUN_SPEED = FX_ONE * 3 / 2, LEAP_SPEED = -4 * FX_ONE, GRAVITY = FX_ONE * 3 / 16;
// Her run in three stretches: how far each goes, and the height of the step
// she lands on after it (the last one leads out of the picture).
struct Stretch { int end_x, step_y; };
constexpr Stretch STRETCHES[] = {{ChapelMeeting::kPlaceX, 151}, {ChapelMeeting::kPastX, 135}, {ChapelMeeting::kGoneX, 0}};
constexpr int LAST_STRETCH = 2;
}  // namespace

void ChapelMeeting::spawn(int id, int room_x, int room_y) {
  if (id == kGuideId) {
    guide = Guide::Leading;
    pad = 0;
    still = last_x = 0;
    lead = kLeadAlone;
  } else if (id == kMariaId) {
    begin(Act::Waiting);
    leg = 0;
    x = fx_from_int(room_x);
    y = fx_from_int(room_y);
    vy = 0;
    passed = false;
    frame = WAITING_PICTURE;
  }
}

int ChapelMeeting::play(const CutsceneData& data, int which) {
  if (data.anims.size() < ANIMS) return 0;  // no pictures to play: straight on
  const std::vector<uint8_t>& pairs = data.anims[size_t(which)];
  const size_t n = pairs.size();
  const bool ends = n >= 4 && n % 2 == 0 && (pairs[n - 2] == 0 || pairs[n - 2] == 0xFF);  // keeps play_pairs inside
  return ends ? play_pairs(pose, pose_timer, frame, pairs.data()) : 0;
}

void ChapelMeeting::steer(const View& v, uint32_t& flags) {
  pad = 0;
  if (guide == Guide::Leading) {
    // (Where something keeps him from walking there, the talk goes on where he is.)
    still = v.player_x == last_x ? still + 1 : 0;
    last_x = v.player_x;
    const bool kept = still >= kGiveUp;
    if (v.player_x > kPlaceX && !kept) {
      if (!v.form_button) pad = BTN_LEFT;
      else if (v.clock & 1) pad = v.form_button;
      return;
    }
    if (!kept) place_x = kPlaceX;
    flags |= F_IN_PLACE;
    guide = Guide::Showing;
    return;
  }
  const int want = guide == Guide::Showing ? kLeadTogether : kLeadAlone;
  lead += std::clamp(want - lead, -1, 1);
  if (guide == Guide::Showing) {
    if (flags & F_LEAVING) guide = Guide::Returning;
  } else if (lead == want && (passed || !here())) {
    guide = Guide::None;
  }
}

void ChapelMeeting::perform(const View& v, uint32_t& flags, const CutsceneData& data) {
  // Where she stood as the frame began decides what she does next.
  const int at_x = fx_floor(x), at_y = fx_floor(y);
  const Stretch& s = STRETCHES[leg];
  switch (act) {
    case Act::Away:
      break;
    case Act::Waiting:
      if (flags & F_TALKED) begin(Act::Turning);
      break;
    case Act::Turning:
      if (!play(data, ANIM_TURN)) begin(Act::Running);
      break;
    case Act::Running:
      if ((play(data, ANIM_RUN) & 0x80) && pose % 4 == 3)  // a foot comes down (pictures 3 and 7)
        sounds.push_back({sfx::STOMP_SOFT_B, kStepVolume, std::clamp((at_x - v.cam_x - 120) / 16, -8, 8)});
      x += RUN_SPEED;
      if (at_x <= s.end_x) break;
      if (leg == LAST_STRETCH) {
        act = Act::Away;
        break;
      }
      if (leg == 1) {
        flags |= F_PAST;
        passed = true;
      }
      begin(Act::Leaping);
      vy = LEAP_SPEED;
      break;
    case Act::Leaping:
      play(data, ANIM_LEAP);
      vy += GRAVITY;
      x += RUN_SPEED;
      y += vy;
      if (vy > 0 && at_y > s.step_y) {
        y = fx_from_int(s.step_y);
        vy = 0;
        ++leg;
        begin(Act::Running);
      }
      break;
  }
}

void ChapelMeeting::update(const View& v, uint32_t& flags, const CutsceneData& data) {
  sounds.clear();
  place_x = -1;
  if (holding()) steer(v, flags);
  if (here()) perform(v, flags, data);
}

uint32_t ChapelMeeting::hash() const {
  if (!active()) return due ? 1 : 0;
  uint32_t h = uint32_t(guide) | uint32_t(act) << 2 | uint32_t(leg) << 5 | uint32_t(may_skip) << 7 | uint32_t(passed) << 31 | uint32_t(frame) << 8 |
               uint32_t(pose) << 16 | uint32_t(pose_timer) << 24;
  h = h * 31 + uint32_t(lead) + uint32_t(pad) * 65537u;
  if (still) h = h * 31 + uint32_t(still);
  h ^= uint32_t(x) * 2654435761u;
  return h ^ (uint32_t(y) + uint32_t(vy)) * 2246822519u;
}

}  // namespace rq
