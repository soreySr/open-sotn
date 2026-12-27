// The Succubus's two talks (succubus.h): who walks where, how the camera
// leans, and the white and black over the picture. Behaviour as the
// original's (decomp: src/st/dre/e_cutscene_actors.c).
#include <cstdlib>

#include "requiem/game_tables.h"
#include "requiem/input.h"
#include "requiem/sfx_ids.h"
#include "requiem/anim_pairs.h"
#include "requiem/succubus.h"

namespace rq {

namespace {
const GameTable<uint8_t> kReels("suc.alucard_reels", 24);

// Alucard's marks on the floor (room px) and the screen's.
constexpr int kNearX = 256, kFirstMark = 288, kSecondMark = 352;
constexpr int kLeanLead = 0x20;      // leaning right, to show her
constexpr int kSettleFrames = 128;   // he stands before walking in
constexpr int kFarFromHer = 80, kTalkGap = 64;
constexpr int kHumFrames = 0x200;    // her arrival's hum starts over
}  // namespace

void DreamScene::spawn(int id) {
  if (id == kWalkIn || id == kWalkToHer) {
    walk = id;
    walk_step = 0;
    wait = kSettleFrames;
    pad = 0;
  } else if (id == kWhiteOut || id == kWakeUp) {
    fade = id;
    fade_step = ring = white = black = 0;
    solid = false;
  }
}

void DreamScene::leave_quietly() {
  spawn(kWakeUp);
  quiet = true;
}

void DreamScene::update(const Alucard& a, const DreamFight& f, uint32_t& cues, bool skipping) {
  sounds.clear();
  leave = false;
  place_x = -1;
  reel_picture = 0;
  if (walk == kWalkIn) walk_in(a, cues, skipping);
  else if (walk == kWalkToHer) walk_to_her(a, f, cues);
  if (quiet && (cues & dream::after::SHE_LANDED)) {
    cues |= dream::after::WHITE_OUT;
    leave = (cues & dream::after::BLACK) != 0;
  }
  if (fade == kWhiteOut) white_out(cues);
  else if (fade == kWakeUp) wake_up(cues);
}

// Out of any other shape first: his form's button tapped every other frame.
bool DreamScene::turn_back(const Alucard& a) {
  if (!a.form_button) return false;
  if (a.frame & 1) pad = a.form_button;
  return true;
}

// The camera leans a pixel a frame.
void DreamScene::pan(int to) {
  if (std::abs(to - lead) <= 1) lead = to;
  else lead += to > lead ? 1 : -1;
}

void DreamScene::walk_in(const Alucard& a, uint32_t& cues, bool skipping) {
  using namespace dream;
  enum { SETTLE, APPROACH, LOOK, CLOSER, TALK, RECOIL, STARE, RELEASE };
  if (skipping) walk_step = RELEASE;
  pad = 0;
  if ((walk_step == APPROACH || walk_step == CLOSER) && a.x > kNearX) cues |= before::NEAR;
  switch (walk_step) {
    case SETTLE:
      if (wait) --wait;
      if (turn_back(a) || wait) break;
      walk_step = APPROACH;
      pad = BTN_RIGHT;
      break;
    case APPROACH:
      if (a.x > kFirstMark) {
        place_x = kFirstMark;
        walk_step = LOOK;
      } else {
        pad = BTN_RIGHT;
      }
      break;
    case LOOK:
      pan(kLeanLead);
      if (cues & before::WALK_ON) walk_step = CLOSER;
      break;
    case CLOSER:
      // The camera stays where it is while he crosses the screen.
      if (a.x > kSecondMark) {
        place_x = kSecondMark;
        walk_step = TALK;
      } else {
        pad = BTN_RIGHT;
      }
      lead = (place_x >= 0 ? place_x : a.x) - kNearX;
      break;
    case TALK:
      if (!(cues & before::HE_REELS)) break;
      walk_step = RECOIL;
      reel_next = reel_timer = 0;
      break;
    case RECOIL:
      if (!kReels.loaded() || !play_pairs(reel_next, reel_timer, reel_picture, kReels)) {
        reel_picture = 0;
        walk_step = STARE;
      }
      break;
    case STARE:
      if (cues & before::FIGHT) walk_step = RELEASE;
      break;
    case RELEASE:
      pan(kLead);
      if (lead == kLead) walk = 0;
      break;
  }
}

void DreamScene::walk_to_her(const Alucard& a, const DreamFight& f, uint32_t& cues) {
  using namespace dream;
  enum { LAND, PAST_HER, BACK_PAST_HER, TALK, GONE };
  const int gap = a.x - f.boss_x;
  const auto face = [&](uint16_t way) {  // a single tap turns him toward her
    pad = way;
    walk_step = TALK;
  };
  pad = 0;
  switch (walk_step) {
    case LAND:
      if (turn_back(a) || !a.grounded || !(cues & after::SHE_LANDED)) break;
      if (std::abs(gap) > kFarFromHer) {
        face(gap < 0 ? BTN_RIGHT : BTN_LEFT);
      } else {  // too near: on to the side she looks to
        walk_step = f.boss_faces_right ? PAST_HER : BACK_PAST_HER;
        pad = f.boss_faces_right ? BTN_RIGHT : BTN_LEFT;
      }
      break;
    case PAST_HER:
      if (gap > kTalkGap) face(BTN_LEFT);
      else pad = BTN_RIGHT;
      break;
    case BACK_PAST_HER:
      if (gap < -kTalkGap) face(BTN_RIGHT);
      else pad = BTN_LEFT;
      break;
    case TALK:
      cues |= after::HE_STANDS;
      if (cues & after::RELEASE) walk_step = GONE;
      break;
    case GONE:
      leave = true;
      break;
  }
}

// His mother burns away in white, and it clears on the Succubus.
void DreamScene::white_out(uint32_t& cues) {
  using namespace dream;
  switch (fade_step) {
    case 0:
      if (!(cues & before::WHITE_OUT)) break;
      sounds.push_back(sfx::FM_EXPLODE_A);
      fade_step = 1;
      break;
    case 1:
      white += 4;
      if (white <= 240) break;
      cues |= before::UNMASKED;
      sounds.push_back(sfx::SUC_APPEAR);
      ring = kHumFrames;
      fade_step = 2;
      break;
    case 2:
      white -= 2;
      if (white >= 4) break;
      white = 0;
      fade_step = 3;
      break;
    case 3:
      if (cues & before::FIGHT) { fade = ring = 0; }
      break;
  }
  if (ring && --ring == 0) sounds.push_back(sfx::SUC_APPEAR);
}

// The dream ends: white over everything, then into the dark.
void DreamScene::wake_up(uint32_t& cues) {
  using namespace dream;
  switch (fade_step) {
    case 0:
      if (cues & after::WHITE_OUT) fade_step = 1;
      break;
    case 1:
      white += 2;
      if (white <= 252) break;
      solid = true;
      fade_step = 2;
      break;
    case 2:
      black += 8;
      if (black <= 240) break;
      cues |= after::BLACK;
      fade_step = 3;
      break;
  }
}

uint32_t DreamScene::hash() const {
  return uint32_t(walk) | uint32_t(walk_step) << 6 | uint32_t(lead) << 10 | uint32_t(fade) << 18 | uint32_t(fade_step) << 24 ^
         uint32_t(white) << 3 ^ uint32_t(black) << 11 ^ uint32_t(wait) << 5;
}

}  // namespace rq
