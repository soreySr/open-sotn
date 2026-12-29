// The camera: where the original's screen stands over the room, the area it
// keeps to (the room, or what a camera lock or a scene sets), and the wider
// picture round it. Behaviour from the decomp: dra/5087C.c (func_800F0CD8),
// st/e_lock_camera.h, st/top/e_secret_stairs.c.
#include <algorithm>
#include <array>
#include <cstdlib>

#include "requiem/collision.h"
#include "requiem/game.h"
#include "requiem/game_tables.h"

namespace rq {

// The picture centred on the original's screen, kept inside the area the
// camera keeps to, or at least inside the room; a room narrower than the
// picture sits in the middle of it.
int Game::view_x() const {
  const int w = room_.pixel_width();
  if (w <= view_w_) return (w - view_w_) / 2;
  int left = 0, right = w;
  if (cam_bounds_[2] > 0) {
    left = std::clamp(cam_bounds_[0], 0, w);
    right = std::clamp(cam_bounds_[2], left, w);
  }
  if (right - left < view_w_) return std::clamp((left + right - view_w_) / 2, 0, w - view_w_);
  return std::clamp(cam_x_ - view_extra() / 2, left, right - view_w_);
}

// The camera locks (the original's EntityLockCamera, entity_lock_camera.h):
// touching one sets the area the camera keeps to, by which side of it
// Alucard is on, from the stage's table (left, top, right, bottom; eight
// numbers a lock). Locks 4 and 5 only act while the area starts at the
// room's left edge. The view doesn't jump to the new area: along the way the
// lock parts the room its limits start at the view's own edges and move 2 px
// a frame, for 16 frames at most (Marble Gallery's lock 4: at once).
const GameTable<uint16_t> kNo0LockBounds("camera_lock.no0_bounds", 48);
const GameTable<uint8_t> kNo0LockHeights("camera_lock.no0_heights", 8);
// The Long Library's: seven locks (6 the Lesser Demon's arena, which the
// fight's controller places and lets go).
const GameTable<uint16_t> kLibLockBounds("camera_lock.lib_bounds", 56);
const GameTable<uint8_t> kLibLockHeights("camera_lock.lib_heights", 8);
// The Clock Tower's two, in room 9: 1 lies flat under the way up, so it goes
// by whether he is above or below it.
const GameTable<uint16_t> kNz1LockBounds("camera_lock.nz1_bounds", 16);
const GameTable<uint8_t> kNz1LockHeights("camera_lock.nz1_heights", 4);
// The Castle Keep's five: 1 and 4 lie flat. Until Richter has been saved,
// 0 and 1 are 3 and 4 once he has.
const GameTable<uint16_t> kTopLockBounds("camera_lock.top_bounds", 40);
const GameTable<uint8_t> kTopLockHeights("camera_lock.top_heights", 5);
const GameTable<uint8_t> kTopLockFlat("camera_lock.top_flat", 5);

void Game::apply_camera_locks() {
  if (camera_locks_.empty()) return;
  const bool no0 = room_.stage == "no0", lib = room_.stage == "lib", nz1 = room_.stage == "nz1";
  const bool top = room_.stage == "top";
  const GameTable<uint16_t>& bounds = top ? kTopLockBounds : lib ? kLibLockBounds : nz1 ? kNz1LockBounds : kNo0LockBounds;
  const GameTable<uint8_t>& heights = top ? kTopLockHeights : lib ? kLibLockHeights : nz1 ? kNz1LockHeights : kNo0LockHeights;
  if (!(no0 || lib || nz1 || top) || !bounds.loaded()) return;
  constexpr int kPanFrames = 16, kPanSpeed = 2;
  const int last = top ? 4 : lib ? 6 : nz1 ? 1 : 5;
  const int px = fx_floor(player_.x), py = fx_floor(player_.y);
  for (CameraLock& c : camera_locks_) {
    int p = std::clamp(c.params, 0, last);
    if (top && p < 2 && castle_flags_.has(UpperFlag::SavedRichter)) p += 3;
    // By where he is, not his hit box: the mist has none.
    const bool flat = (nz1 && p == 1) || (top && kTopLockFlat.loaded() && kTopLockFlat[size_t(p)]);
    const int reach = int(heights[size_t(p)]);
    const bool touching = std::abs(px - c.x) <= (flat ? reach : 20) && std::abs(py - c.y) <= (flat ? 20 : reach) &&
                          !(no0 && (p == 4 || p == 5) && cam_bounds_[0] != 0);
    const int side = !touching ? -1 : (flat ? c.y > py : c.x > px) ? 1 : 0;
    if (touching && side != c.side) {
      for (size_t k = 0; k < 4; ++k) c.to[k] = bounds[size_t(p * 8 + side * 4) + k];
      const std::array<int, 4> view{cam_x_, cam_y_ - 4, cam_x_ + ORIGINAL_SCREEN_W, cam_y_ + 252};
      c.moving = 0;
      for (int k = 0; k < 4; ++k) {
        const bool pans = (k % 2 == 0) == flat;  // a flat one parts above from below, so it pans across
        cam_bounds_[size_t(k)] = pans ? view[size_t(k)] : c.to[size_t(k)];
        if (cam_bounds_[size_t(k)] != c.to[size_t(k)]) c.moving |= 1 << k;
      }
      c.pan = c.moving ? kPanFrames : 0;
      if (no0 && p == 4 && c.pan) c.pan = 1;
      // (No other lock goes on pulling at it.)
      for (CameraLock& other : camera_locks_)
        if (&other != &c) other.pan = 0;
    }
    c.side = side;
    if (!c.pan) continue;
    if (--c.pan == 0) {
      cam_bounds_ = c.to;
      continue;
    }
    for (size_t k = 0; k < 4; ++k) {
      const int left = c.to[k] - cam_bounds_[k];
      if (std::abs(left) < kPanSpeed) cam_bounds_[k] = c.to[k], c.moving &= ~(1 << k);
      else cam_bounds_[k] += left > 0 ? kPanSpeed : -kPanSpeed;
    }
    if (!c.moving) c.pan = 0;
  }
}

// The original lets a new room's locks act before it is shown: he may have
// come in within reach of one.
void Game::settle_camera() {
  if (camera_locks_.empty()) return;
  apply_camera_locks();
  for (CameraLock& c : camera_locks_)
    if (c.pan) cam_bounds_ = c.to, c.pan = 0;
  update_camera(true);
  spawn_objects(false);  // what the settled view shows and the first didn't, now and not a frame into play
}

// Whether the view stays level with him as he rises: as the wolf, in the
// bat's charge, and riding the Outer Wall's lift, which are all faster than
// the 4 px a frame it follows at otherwise.
bool Game::camera_keeps_up() const {
  if (player_.state == PlayerState::Wolf) return true;
  if (player_.state == PlayerState::Bat && player_.sub == sub::BAT_SMASH) return true;
  return std::any_of(mechanisms_.list.begin(), mechanisms_.list.end(), [](const Mechanism& m) {
    return m.kind == Mechanism::Kind::OwLift && !m.gone && !m.called && (m.step == 4 || m.step == 5);
  });
}

void Game::update_camera(bool snap) {
  const int px = fx_floor(player_.x), py = fx_floor(player_.y);
  // The area the camera keeps to: the room, or what a camera lock set.
  const int w = room_.pixel_width(), h = room_.pixel_height();
  const bool own = cam_bounds_[2] > 0;  // no area set yet: the room
  const int left = own ? cam_bounds_[0] : 0, top = own ? cam_bounds_[1] : 0;
  const int right = own ? cam_bounds_[2] : w, bottom = own ? cam_bounds_[3] : h;
  const int max_x = right - ORIGINAL_SCREEN_W > left ? right - ORIGINAL_SCREEN_W : left;
  const int max_y = bottom - 252 > top + 4 ? bottom - 252 : top + 4;

  const int lead = run_.active ? run_.lead : dream_.active ? dream_scene_.lead : hip_meeting_.guide ? hip_meeting_.lead : chapel_meeting_.lead;  // the opening run moves the player's place on screen
  if (px < left + lead) cam_x_ = left;
  else if (px - lead > max_x) cam_x_ = max_x;
  else cam_x_ = px - lead;

  const int target = py - 136;
  if (snap || camera_keeps_up()) {
    cam_y_ = py < top + 140 ? top + 4 : (target > max_y ? max_y : target);
  } else if (py < top + 140) {
    if (cam_y_ - target >= 4 && cam_y_ > top + 8) cam_y_ -= 4;
    else if (cam_y_ < top && top != 0) cam_y_ += 4;  // a lock lowered the top: the camera follows down
    else cam_y_ = top + 4;
  } else if (target > max_y) {
    cam_y_ = max_y;
  } else if (cam_y_ - target >= 4) {
    cam_y_ -= 4;
  } else {
    cam_y_ = target;
  }
  if (h < 256) cam_y_ = h > SCREEN_H ? (cam_y_ > h - SCREEN_H ? h - SCREEN_H : cam_y_) : 0;  // small test rooms
}

}  // namespace rq
