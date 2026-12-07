// The Outer Wall's small living things; see castle_mechanisms.h.
//
// The mouse: across from the Doppelganger's exit a mouse sits a while,
// then scurries back and forth along a short stretch of floor. Now and then,
// heading left through the middle of it, it hops three times.
//
// Behaviour from the decomp: st/no1/e_mouse.c. This is our own
// implementation of it.
#include <algorithm>

#include "requiem/anim_pairs.h"
#include "requiem/bg_blocks.h"
#include "requiem/castle_mechanisms.h"
#include "requiem/game_tables.h"

namespace rq {

namespace {

using Kind = Mechanism::Kind;

// The mouse's three animations, one after another in a table of 16-bit
// (duration, picture) pairs: sitting and looking about, running, and in
// the air; and its running speeds (right, left; 16.16).
const GameTable<uint16_t> kMouseAnims("no1.mouse_anims", 30);
const GameTable<int32_t> kMouseSpeeds("no1.mouse_speeds", 2);
enum MouseAnim { kMouseSits = 0, kMouseRuns = 18, kMouseHops = 26 };

// Where it lives in its room (room px): the stretch it runs along, the
// middle part where it may hop, and the floor under it.
constexpr int kRunLeft = 0x198, kRunRight = 0x208;
constexpr int kHopLeft = 0x1A0, kHopRight = 0x1E0;
constexpr int kMouseFloor = 0x8DD;
constexpr int kHops = 3;
constexpr fx kHopSpeed = -FX(2.75), kHopFall = FX(7.0 / 32.0);
// How long a run lasts: a 16-bit count started at 0x8000, which only comes
// round to 0 after 32768 frames (the original's own quirk), or a short run.
constexpr int kLongRun = 0x8000;

void mouse_anim(Mechanism& m, int which, int pose) {
  m.count = which;
  m.pose = pose;
  m.pose_timer = 0;
}

void mouse_runs(Mechanism& m) { m.vx = kMouseSpeeds[m.facing_left ? 1 : 0]; }

}  // namespace

void Mechanisms::spawn_outer_wall_ambient(Mechanism& m) {
  switch (m.kind) {
    case Kind::OwMouse:
      m.z = std::max(0, kPlayerZ - 0x10);
      m.facing_left = true;
      mouse_anim(m, kMouseSits, 0);
      m.step = 1;
      break;
    default:
      break;
  }
}

void Mechanisms::update_outer_wall_ambient(Mechanism& m, const std::function<int()>& random) {
  switch (m.kind) {
    case Kind::OwMouse: {
      const int x = fx_floor(m.x);
      switch (m.step) {
        case 1:  // sitting: off it runs once the animation is over
          if (m.pose_timer < 0) {
            mouse_anim(m, kMouseRuns, 0);
            mouse_runs(m);
            m.timer = kLongRun;
            m.step = 2;
          }
          break;
        case 2:
          m.timer = (m.timer - 1) & 0xFFFF;
          if (m.timer == 0) {
            if (!m.facing_left && x > kHopLeft && x < kHopRight) {
              mouse_anim(m, kMouseHops, 0);
              m.sub = kHops;
              m.vy = kHopSpeed;
              m.step = 3;
            } else {
              mouse_anim(m, kMouseSits, 3);
              m.step = 1;
            }
            break;
          }
          m.x += m.vx;
          if ((!m.facing_left && x < kRunLeft) || (m.facing_left && x > kRunRight)) {
            m.facing_left = !m.facing_left;
            mouse_runs(m);
            m.timer = (random() & 3) == 0 ? (random() & 0xF) + 0x18 : kLongRun;
          }
          break;
        case 3:  // hopping
          m.vy += kHopFall;
          m.y += m.vy;
          if (m.vy > 0 && fx_floor(m.y) >= kMouseFloor) {
            m.y = FX(kMouseFloor);
            if (--m.sub > 0) {
              m.vy = kHopSpeed;
              m.pose = m.pose_timer = 0;
            } else {
              mouse_anim(m, kMouseSits, 3);
              m.step = 1;
            }
          }
          break;
      }
      play_frames16(m.pose, m.pose_timer, m.frame, kMouseAnims.data() + m.count);
      break;
    }
    default:
      break;
  }
}

}  // namespace rq
