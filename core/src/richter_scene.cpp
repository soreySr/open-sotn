// The talks around Richter's fight; see richter_scene.h.
#include "requiem/richter_scene.h"

#include <algorithm>

#include "requiem/anim_pairs.h"
#include "requiem/cutscene.h"
#include "requiem/input.h"
#include "requiem/sfx_ids.h"

namespace rq {

namespace {
// The flags the scripts and the actors trade.
constexpr uint32_t WALKED_IN = 1, TALKED = 2, LAUGHED = 8, SHAFT_GONE = 0x40, FALLEN_SAID = 0x100;
constexpr uint32_t RICHTER_LOOKS = 4, RICHTER_TURNS = 8, MARIA_COMES = 0x10, LET_GO = 0x20, TURN_TO_MARIA = 0x40,
                   MARIA_NEARS = 0x80;
constexpr int STANDING = 0x11, LOOKING = 0x12, MARIA_STILL = 0xC, MARIA_SPEAKS = 0x2C;
constexpr int WALK_IN_TO = 0xC0, FAR_RIGHT = 0xC0, FAR_LEFT = 0x40, JUMP_FROM = 0x270;
// The throne room's guide, step by step.
enum ThroneStep { LISTENS, TURNED, WALKS, LOOKS_UP, LEAVES };
}  // namespace

void RichterScene::spawn(int id, int room_x, int room_y) {
  switch (id) {
    case kWalkIn: case kHalfway: case kThrone:
      guide = id;
      guide_step = wait = 0;
      stranded = false;
      break;
    case kFreed: case kFallen:
      guide = id;
      fade = id;
      guide_step = fade_step = wait = white = 0;
      break;
    case kRichter: case kMaria: {
      Actor& a = id == kRichter ? richter : maria;
      a = Actor{};
      a.here = true;
      a.x = fx_from_int(room_x);
      a.y = room_y;
      a.set = id == kRichter ? 2 : 4;
      a.frame = id == kRichter ? STANDING : 0;
      a.palette = id == kRichter ? kRichterPalette : kMariaPalette;
      a.flip = id == kMaria;
      break;
    }
    default: break;
  }
}

// Out of any other shape first: his form's button tapped every other frame.
bool RichterScene::out_of_shape(const View& v) {
  if (v.form_button && (v.frame & 1)) pad = v.form_button;
  return v.form_button == 0;
}

void RichterScene::steer(const View& v, uint32_t cues) {
  if (!guide) return;
  hold = true;
  pad = 0;
  switch (guide) {
    case kWalkIn:
      if (guide_step == 0) {
        if (v.x > WALK_IN_TO) pad = BTN_LEFT;
        else guide_step = 1;
      } else if (cues & TALKED) {
        guide = 0;
      }
      break;
    case kHalfway: {
      const bool to_right = v.richter_x < 0x80;
      if (cues & LAUGHED) { guide = 0; break; }
      if (!out_of_shape(v)) break;
      if (guide_step == 0) {  // away from him
        if (to_right ? v.x < FAR_RIGHT : v.x > FAR_LEFT) pad = to_right ? BTN_RIGHT : BTN_LEFT;
        else guide_step = 1;
      } else if (guide_step == 1) {  // and round to face him
        if (v.faces_left != to_right) pad = to_right ? BTN_LEFT : BTN_RIGHT;
        else guide_step = 2;
      }
      break;
    }
    case kFreed:
      if (!out_of_shape(v) || !v.grounded || guide_step) break;
      if (v.faces_left != (v.richter_x < v.x)) pad = v.faces_left ? BTN_RIGHT : BTN_LEFT;
      else guide_step = 1;
      break;
    case kFallen: out_of_shape(v); break;
    case kThrone:
      switch (guide_step) {
        case LISTENS:
          if (cues & TURN_TO_MARIA) { pad = BTN_RIGHT; guide_step = TURNED; }
          break;
        case TURNED:
          place_x = kThroneX;
          if (cues & LET_GO) { guide_step = WALKS; wait = 0; }
          break;
        case WALKS:
          if (++wait > kWalkLimit) stranded = true;
          if (!out_of_shape(v)) break;
          if (v.armored && v.grounded && (stranded || v.x < JUMP_FROM)) { guide = 0; stranded = false; break; }
          if (stranded) break;  // stands still, to be sent off
          if (v.x <= kWayUpX) { guide_step = LOOKS_UP; wait = 0; break; }
          pad = v.x < JUMP_FROM ? BTN_LEFT | BTN_JUMP : BTN_LEFT;
          break;
        case LOOKS_UP:
          if (++wait > kLookLimit) stranded = true;
          pad = BTN_UP;
          break;
        default: break;
      }
      break;
    default: break;
  }
  if (!guide) hold = false;
}

void RichterScene::leave() {
  if (guide == kThrone) guide_step = LEAVES;
  stranded = false;
}

void RichterScene::whiten(uint32_t cues) {
  if (!fade) return;
  switch (fade_step) {
    case 0:  // struck down, the picture flickers
      if (fade == kFreed) { fade_step = 2; break; }
      if (wait == 0) sounds.push_back(sfx::WEAPON_APPEAR);
      white = wait & 1 ? 0 : 255;
      if (++wait > 8) { white = 0; fade_step = 2; }
      break;
    case 2:
      if (cues & (fade == kFreed ? SHAFT_GONE : FALLEN_SAID)) fade_step = 3;
      break;
    case 3:
      if (++white >= 255) { white = 255; fade_step = 4; }
      break;
    default: ended = true; break;
  }
}

void RichterScene::walk_maria(uint32_t cues, const CutsceneData* data, int cam_x) {
  Actor& a = maria;
  const auto play = [&](size_t which) {
    if (!data || which >= data->anims.size() || data->anims[which].empty()) return 0;
    return play_pairs(a.pose, a.pose_timer, a.frame, data->anims[which].data());
  };
  const auto on = [&](int step) { a.step = step; a.pose = a.pose_timer = 0; };
  const int x = fx_floor(a.x);
  switch (a.step) {
    case 0:
      a.frame = 0;
      if (cues & MARIA_COMES) on(1);
      break;
    case 1: {
      const int began = play(0);
      if ((began & 0x80) && (a.pose == 3 || a.pose == 7) && x - cam_x < 256 + 32) sounds.push_back(sfx::STOMP_SOFT_B);
      a.x -= FX(1.5);
      if (x < 0x3C0) { a.frame = MARIA_STILL; on(2); }
      break;
    }
    case 2:
      if (cues & MARIA_NEARS) { a.set = 5; a.frame = MARIA_SPEAKS; on(3); }
      break;
    case 3:
      play(2);
      a.x -= FX(0.75);
      if (x < 0x350) on(4);
      break;
    case 4:
      if (play(1)) break;
      a.set = 4;
      a.frame = MARIA_STILL;
      a.flip = false;
      on(5);
      break;
    default: break;
  }
}

void RichterScene::update(const View& v, uint32_t& cues, const CutsceneData* data) {
  sounds.clear();
  hold = false;
  place_x = -1;
  if (guide == kWalkIn && v.x <= WALK_IN_TO) cues |= WALKED_IN;
  steer(v, cues);
  whiten(cues);
  if (!fade && white) white = std::max(0, white - 4);  // the light comes back in the throne room
  if (richter.here) {
    if (richter.step == 0 && (cues & RICHTER_LOOKS)) { richter.frame = LOOKING; richter.step = 1; }
    else if (richter.step == 1 && (cues & RICHTER_TURNS)) { richter.frame = STANDING; richter.step = 2; }
  }
  if (maria.here) walk_maria(cues, data, v.cam_x);
}

uint32_t RichterScene::hash() const {
  uint32_t h = 2166136261u;
  for (int k : {guide, guide_step, fade, fade_step, wait, white, int(pad), int(richter.here), richter.step, int(maria.here),
                maria.step, int(maria.x), maria.pose, maria.pose_timer})
    h = (h ^ uint32_t(k)) * 16777619u;
  return h;
}

}  // namespace rq
