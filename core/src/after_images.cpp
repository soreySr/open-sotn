// The fading copies behind Alucard; see after_images.h.
#include "requiem/after_images.h"

#include <algorithm>

#include "requiem/game_tables.h"

namespace rq {
namespace {

// As they wear off, stage by stage: how long the stage lasts, how much light
// an image loses each frame, and the light at which it is gone (your disc's).
const GameTable<uint8_t> kFrames("hero.after_frames", 20);
const GameTable<uint8_t> kDims("hero.after_dims", 16);
const GameTable<uint8_t> kGone("hero.after_gone", 16);

constexpr int kEvery = 3;         // frames from one image to the next
constexpr int kBlueFrom = 112, kBlueStep = 6, kBluest = 240;
constexpr int kSheerFrom = 88;

// Poses (numbered as the original's) during which no new image is left,
// though those out go on fading.
bool still_pose(int anim) { return anim == 0x5D || anim == 0x5E || (anim >= 0x60 && anim <= 0x62); }

void fade(AfterImages::Image& im, int stage) {
  if (im.frame <= 0) return;
  const int gone = kGone[stage];
  if (im.light > gone) im.light -= kDims[stage];
  if (im.light < kBlueFrom && im.blue < kBluest) im.blue += kBlueStep;
  im.sheer = im.light < kSheerFrom;
  if (im.light <= gone) im.frame = 0;
}

}  // namespace

void AfterImages::stop(int frames) {
  for (Image& im : images) im.frame = 0;
  stage = LAST;
  off = std::max(4, frames);
}

void AfterImages::shift(int dx, int dy) {
  for (Image& im : images) {
    im.x += dx;
    im.y += dy;
  }
  last_x += dx;
  last_y += dy;
}

void AfterImages::update(const Player& p, bool buttons, bool allowed, bool forced) {
  ++clock;
  const int from_x = last_x, from_y = last_y;
  last_x = fx_floor(p.x);
  last_y = fx_floor(p.y);
  if (off > 0) --off;
  if (!allowed) stop(4);
  if (off > 0 || !kFrames.loaded() || !kDims.loaded() || !kGone.loaded()) return;

  bool leaving = !still_pose(int(p.anim.anim));
  if (!leaving) {
    stage = LAST;
  } else if (forced || buttons || p.vy > FX(0.5)) {
    stage = stage_left = 0;
  } else if (stage >= LAST) {
    leaving = false;
  } else {
    if (stage_left == 0) stage_left = kFrames[stage];
    if (--stage_left == 0) stage_left = kFrames[++stage];
  }
  if (leaving && --wait <= 0) {
    wait = kEvery;
    Image& im = images[size_t(next)];
    im = Image{from_x, from_y, p.held_picture ? p.held_picture : p.anim.frame(),
               p.held_picture ? FrameSet::Alucard : frame_set_of(p.anim.anim), p.facing_left, p.tint, 128, 128, false};
    next = (next + 1) % int(images.size());
  }
  for (Image& im : images) fade(im, stage);
}

bool leaves_after_images(const Player& p) {
  switch (p.state) {
    case PlayerState::Stand: return p.sub != sub::CHAIR_SIT;
    case PlayerState::Walk:
    case PlayerState::Crouch:
    case PlayerState::Fall:
    case PlayerState::Jump: return !p.vanished;
    default: return false;
  }
}

}  // namespace rq
