// The wolf's body: the pieces drawn around the player's own frame.
//
// The original draws the wolf as the player's frame (front legs) plus helper
// objects for the hind legs, body, hip, head, nine tail links and chest. Each
// frame they are placed from the player's state, in this order, each from the
// one before: hind legs (searching the ground behind the wolf), body, hip on
// the hind legs, head on the body, tail from the hip, chest on the hip. The
// behaviour follows the decompilation's description of those objects; the
// code is our own. Everything here only affects drawing, except the hind
// legs' height, which the idle wolf checks before sitting down.
#include <cstdlib>

#include "requiem/game_tables.h"
#include "requiem/player.h"
#include "requiem/trig.h"

namespace rq {
namespace {

using namespace fx_bits;

// Hind-leg frames for each wolf animation (0xDE onwards), by pose. A list
// ends with 0 (draw nothing past here) or -1 (hold the previous frame).
constexpr int kHindStand[]     = {69, 0};
constexpr int kHindStandEdge[] = {49, 0};
constexpr int kHindSlope[]     = {48, 0};
const GameTable<int> kHindWalk("wolf_body.hind_walk", 9);
const GameTable<int> kHindRun("wolf_body.hind_run", 9);
const GameTable<int> kHindTurn("wolf_body.hind_turn", 7);
constexpr int kHindDown[]      = {52, 53, -1};
constexpr int kHindUp[]        = {53, 52, -1};
constexpr int kHindLand[]      = {52, 54, 52, -1};
const GameTable<int> kHindJump("wolf_body.hind_jump", 7);
const GameTable<int> kHindLeap("wolf_body.hind_leap", 12);
const GameTable<int> kHindFall("wolf_body.hind_fall", 8);
constexpr int kHindSit[]       = {53, -1};
const GameTable<int> kHindDrop("wolf_body.hind_drop", 8);
const GameTable<int> kHindSwim("wolf_body.hind_swim", 9);
const int* const kHindFrames[] = {
    kHindStand, kHindStandEdge, kHindRun, kHindTurn, kHindWalk, kHindDown, kHindUp, kHindLand,
    kHindJump, kHindLeap, kHindFall, kHindSit, kHindDrop, kHindLeap, kHindSwim, kHindLeap, kHindSlope,
};
constexpr int kHindFrameLists = int(sizeof kHindFrames / sizeof kHindFrames[0]);

int hind_frame(int list, int pose) {
  if (list < 0 || list >= kHindFrameLists) return 0;
  const int* f = kHindFrames[list];
  int i = 0;
  while (i < pose && f[i] > 0) ++i;
  if (f[i] < 0) return i > 0 ? f[i - 1] : 0;
  return f[i];
}

// Per-pose offsets (8 poses: one walk or run cycle).
const GameTable<int> kTurnReach("wolf_body.turn_reach", 6);  // the hind legs close up while turning
const GameTable<int> kWalkReach("wolf_body.walk_reach", 8);
const GameTable<int> kRunReach("wolf_body.run_reach", 8);
const GameTable<int> kBodyWalkBob("wolf_body.body_walk_bob", 8);
const GameTable<int> kBodyRunBob("wolf_body.body_run_bob", 8);
const GameTable<int> kBodyChargeBob("wolf_body.body_charge_bob", 8);
const GameTable<int> kHipWalkBob("wolf_body.hip_walk_bob", 8);
constexpr int kHipRunBob[8]   = {0, 1, 1, 0, 0, 1, 1, 0};
const GameTable<int> kHipChargeBob("wolf_body.hip_charge_bob", 8);
const GameTable<int> kHeadRunReach("wolf_body.head_run_reach", 8);
const GameTable<int> kTailWeight("wolf_body.tail_weight", 9);
const GameTable<int> kTailFrames("wolf_body.tail_frames", 9);

// The bark: head frames and how long each shows; ends holding the last.
struct HeadPose { int frames, frame; };
}  // namespace
template <> struct detail::TableEntry<HeadPose> : detail::IntFields<HeadPose, 2> {};
namespace {
const GameTable<HeadPose> kBark("wolf_body.bark", 6);
const GameTable<int> kBarkNudge("wolf_body.bark_nudge", 6);  // head pushed forward while barking

template <class Table>
int at(const Table& t, int pose) { return t[pose < 0 ? 0 : (pose > 7 ? 7 : pose)]; }

// rcos/rsin scaled to a distance in pixels, rounding like the original
// (drop 4 bits, multiply, drop 8).
int polar_x(int angle, int dist) { return ((icos(angle) >> 4) * dist) >> 8; }
int polar_y(int angle, int dist) { return ((isin(angle) >> 4) * dist) >> 8; }

int abs_i(int v) { return v < 0 ? -v : v; }
void add_pixels(fx& v, int px) { v += fx_from_int(px); }  // keeps the sub-pixel part

}  // namespace

// Hind legs: hold them `reach` px behind the front legs, on whatever ground
// is there, and set the body's tilt from where they end up.
void Player::place_hind_legs(const Room& room) {
  WolfBody& w = wolf_body;
  const int px = fx_floor(x), py = fx_floor(y) + 25;  // py: the front feet
  const bool on_ground = contact.ground;
  int hx = px, hy = py, angle = w.angle;
  int foot = 0;  // 0 none, 1 flat ground, 2 slope rising away, 3 slope falling away

  auto slope_kind = [&](uint32_t e) {
    if (!(e & FLOOR_SLOPE)) return 1;
    const bool rises_left = e & RISES_LEFT;
    return (facing_left == rises_left) ? 2 : 3;
  };
  auto far_enough = [&](int x1, int y1) {
    const int64_t dx = px - x1, dy = py - y1;
    return isqrt(dx * dx + dy * dy) >= w.reach;
  };

  if (!on_ground) {
    // In the air the hind legs swing on the body's tilt.
    angle = facing_left ? 0x800 - w.angle : w.angle;  // (turned back below: the tilt stays as it is)
    hx = px + polar_x(angle, w.reach);
    hy = py - polar_y(angle, w.reach);
  } else {
    // Walk back from the front feet, a pixel at a time and stepping down,
    // until the ground there is far enough away; within the first 5 px with
    // no ground at all, fall back to the slope the wolf stands on.
    int back = 1;
    hy = py + 2;
    bool found = false;
    for (int guard = 0; guard < 256 && !found; ++guard) {
      hx = facing_left ? px + back : px - back;
      hy += 2;
      const Collider c1 = classify(room, hx, hy);
      if (c1.effects & SOLID) {
        const Collider c2 = classify(room, hx, hy + c1.top - 1);
        if (!(c2.effects & SOLID)) {
          hy += c1.top;  // on the surface
          if (far_enough(hx, hy)) {
            foot = slope_kind(c1.effects);
            angle = iatan2(-(hy - py), hx - px);
            found = true;
            break;
          }
          ++back;
          continue;
        }
        if ((c2.effects & (FLOOR_SLOPE | BLOCK)) != (FLOOR_SLOPE | SOLID)) continue;
        hy += c1.top - 1 + c2.top;  // the slope above
        if (far_enough(hx, hy)) {
          foot = slope_kind(c1.effects | FLOOR_SLOPE);  // standing on the slope
          angle = iatan2(-(hy - py), hx - px);
          found = true;
          break;
        }
        ++back;
        continue;
      }
      if (back < 5) { ++back; hy -= 2; continue; }
      break;
    }
    if (!found) {
      // Nothing behind: tilt by the slope under the wolf.
      switch (contact.vram & 0xF000) {
        case 0xE000: angle = 0x760; break;
        case 0xD000: angle = 0x6D2; break;
        case 0xC000: angle = 0x600; break;
        case 0x8000: angle = 0xA00; break;
        case 0x9000: angle = 0x92E; break;
        case 0xA000: angle = 0x8A0; break;
        default:     angle = 0x800; break;
      }
      if (facing_left) angle -= 0x800;
      hx = px + polar_x(angle, w.reach);
      hy = py - polar_y(angle, w.reach);
      foot = 0;
      // The original also nudges the wolf off a ledge here when its hind
      // legs hang over nothing; that movement isn't modelled yet.
    }
  }

  // At the room's edge (where the original's screen edge is) the hind legs
  // stay level with the front.
  if (!facing_left) {
    if (px - w.reach < 0) { hx = px - w.reach; hy = py; angle = 0x800; }
    w.angle = angle;
  } else {
    if (px + w.reach > room.pixel_width()) { hx = px + w.reach; hy = py; angle = 0; }
    w.angle = 0x800 - angle;
  }
  w.angle &= 0xFFF;

  WolfBody::Pose& p = w.pieces[WolfBody::HindLegs];
  p = WolfBody::Pose{};
  p.x = fx_from_int(hx) | (x & (FX_ONE - 1));
  p.y = fx_from_int(hy - 23) | (y & (FX_ONE - 1));
  p.depth = -2;

  int list = int(anim.anim) - 0xDE;
  if (sub == sub::WOLF_IDLE && wolf_mode == 0) {
    if (foot == 2) list = 1;
    if (foot == 1) list = 0;
    if (foot == 3) list = 16;
  }
  p.frame = hind_frame(list, anim.pose);
}

void Player::update_wolf_body(const Room& room) {
  WolfBody& w = wolf_body;
  using P = WolfBody;
  ++w.clock;
  w.from_x = x;
  w.from_y = y;
  if (!w.started) {
    w.started = true;
    for (int& t : w.tail_turn) t = w.angle;
    w.tail_phase = 0;
    w.head_pose = 4;
    w.head_timer = 1;
    w.head_frame = 72;
    for (auto& t : w.trails) t = WolfBody::Trail{};
    w.trail_count = 0;
  }
  const int cur = anim.frame();  // the front legs' frame (-1 without the disc's data)
  const int pose = anim.pose;
  const int mode = wolf_mode;
  const int dir = facing_left ? -1 : 1;

  // --- hind legs: reach and tilt for this state --------------------------
  w.reach = 14;
  if (anim.anim == Anim::WolfTurn) w.reach = kTurnReach[pose < 0 ? 0 : (pose > 5 ? 5 : pose)];
  switch (sub) {
    case sub::WOLF_IDLE:
      if (mode == 1) w.reach = 8;
      break;
    case sub::WOLF_MOVE:
      if (mode == sub::WOLF_WALKING || mode == sub::WOLF_SKIDDING) w.reach -= at(kWalkReach, pose);
      if (mode == sub::WOLF_RUNNING) w.reach -= at(kRunReach, pose);
      break;
    case sub::WOLF_JUMP:
      if (vy < 0) { if (w.angle > 0x700) w.angle -= 0x20; w.reach = 10; }
      else        { if (w.angle < 0x7C0) w.angle += 0x20; w.reach = 12; }
      break;
    case sub::WOLF_FALL:
    case sub::WOLF_ENTER:
      w.reach = 12;
      break;
    default:
      break;
  }
  place_hind_legs(room);
  const P::Pose& hind = w.pieces[P::HindLegs];

  // --- body: on the front legs, tilted with the hind legs ----------------
  P::Pose& body = w.pieces[P::Body];
  body = P::Pose{};
  body.x = x;
  body.y = y;
  body.frame = 1;
  body.rotates = true;
  body.pivot_x = 0;
  body.pivot_y = 9;
  body.turn = 0x800 - w.angle;
  switch (sub) {
    case sub::WOLF_IDLE:
      if (mode == 1) body.turn -= 0x180;
      break;
    case sub::WOLF_MOVE: {
      int bob = 0;
      if (mode == sub::WOLF_TURNING) {
        if (cur == 33) body.frame = 31;
        if (cur == 34) body.frame = 32;
      } else if (mode == sub::WOLF_WALKING || mode == sub::WOLF_SKIDDING) {
        bob = at(kBodyWalkBob, pose); body.turn -= bob << 5;
      } else if (mode == sub::WOLF_RUNNING) {
        bob = at(kBodyRunBob, pose); body.turn -= bob << 5;
      } else if (mode == sub::WOLF_CHARGING) {
        bob = at(kBodyChargeBob, pose);
      }
      add_pixels(body.y, bob);
      if (contact.vram & 0x8000) add_pixels(body.y, 2);
      break;
    }
    case sub::WOLF_CROUCH:
      if (cur == 18) add_pixels(body.y, 4);
      if (cur == 19 || cur == 20) add_pixels(body.y, 8);
      break;
    default:
      break;
  }
  if (w.angle == 0xA00) add_pixels(body.y, 2);

  // --- hip: on the hind legs, tilted half as much ------------------------
  P::Pose& hip = w.pieces[P::Hip];
  hip = P::Pose{};
  hip.x = hind.x;
  hip.y = hind.y;
  hip.frame = 0x23;
  hip.depth = -2;
  hip.rotates = true;
  hip.pivot_x = 1;
  hip.pivot_y = 8;
  hip.turn = -((w.angle - 0x800) / 2);
  switch (sub) {
    case sub::WOLF_IDLE:
      if (mode == 1) { hip.turn -= 0x100; add_pixels(hip.y, 8); }
      if (w.angle < 0x601) add_pixels(hip.y, 2);
      break;
    case sub::WOLF_MOVE:
      if (mode == sub::WOLF_TURNING) {
        if (cur == 33) hip.frame = 65;
        if (cur == 34) hip.frame = 66;
      } else if (mode == sub::WOLF_WALKING || mode == sub::WOLF_SKIDDING) {
        add_pixels(hip.y, at(kHipWalkBob, pose));
      } else if (mode == sub::WOLF_RUNNING) {
        add_pixels(hip.y, at(kHipRunBob, pose));
      } else if (mode == sub::WOLF_CHARGING) {
        add_pixels(hip.y, at(kHipChargeBob, pose));
      }
      if (w.angle < 0x701) add_pixels(hip.y, 1);
      if (w.angle < 0x601) add_pixels(hip.y, 2);
      break;
    case sub::WOLF_CROUCH:
      if (cur == 0x12) add_pixels(hip.y, 4);
      if (cur == 0x13 || cur == 0x14) add_pixels(hip.y, 8);
      if (w.angle <= 0x600) add_pixels(hip.y, 2);
      break;
    case sub::WOLF_JUMP:
      if (mode == 0) { add_pixels(hip.y, 1); hip.turn -= 0x180; }
      break;
    default:
      break;
  }

  // --- head: out in front of the body, nodding with the tilt -------------
  P::Pose& head = w.pieces[P::Head];
  head = P::Pose{};
  head.x = body.x;
  head.y = body.y + fx_from_int(4);
  head.depth = 2;
  bool head_animates = true;
  {
    int tilt = w.angle - 0x800;
    if (w.angle > 0x980) tilt = 0x180;
    if (w.angle < 0x680) tilt = -0x180;
    int a = tilt, len = 11;
    bool fixed_frame = false;
    switch (sub) {
      case sub::WOLF_IDLE:
        if (mode == 1) a += 0x100;
        break;
      case sub::WOLF_MOVE:
        if (mode == sub::WOLF_TURNING && (cur == 33 || cur == 34)) {
          // Looking over its shoulder mid-turn: a fixed frame, no bark.
          if (cur == 33) add_pixels(head.x, 4 * dir);
          w.head_frame = cur == 33 ? 73 : 74;
          head_animates = false;
          fixed_frame = true;
        } else if (mode == sub::WOLF_RUNNING) {
          len += at(kHeadRunReach, pose);
          a -= 0x80;
          if (w.angle == 0xA00 || w.angle == 0x600) a += 0x80;
        }
        break;
      case sub::WOLF_CROUCH:
        a -= 0x100;
        if (a < -0x180) a = -0x180;
        break;
      case sub::WOLF_JUMP:
        if (mode == 2) a -= 0x40;
        break;
      default:
        break;
    }
    if (!fixed_frame) {
      len -= a >> 7;
      if (facing_left) a = 0x800 - a;
      add_pixels(head.x, polar_x(a, len));
      add_pixels(head.y, -polar_y(a, len));
      if (sub != sub::WOLF_ENTER && sub != sub::WOLF_START && wolf_bark && w.head_timer == -1) {
        w.head_pose = 0;
        w.head_timer = 0;
      }
      const int shown = w.head_pose > 0 ? w.head_pose - 1 : 0;
      add_pixels(head.x, kBarkNudge[shown > 5 ? 5 : shown] * dir);
    }
  }
  if (head_animates && w.head_timer >= 0 && (w.head_timer == 0 || --w.head_timer == 0)) {
    // The bark ends at its table's end marker (or, without the disc's
    // tables, at the table's end).
    if (w.head_pose < 0 || size_t(w.head_pose) >= kBark.size() || kBark[size_t(w.head_pose)].frames < 0) {
      w.head_timer = -1;  // done: hold the last frame
    } else {
      const HeadPose& hp = kBark[size_t(w.head_pose)];
      w.head_frame = hp.frame;
      w.head_timer = hp.frames;
      ++w.head_pose;
    }
  }
  head.frame = w.head_frame;

  // --- tail: nine links from the hip, each easing towards its share of a
  // swaying target angle -----------------------------------------------------
  int link = 2;
  if (cur == 33) link = 1;
  if (cur == 34) link = 0;
  {
    const int phase = w.tail_phase;
    int sway = 0, offset = 0;
    switch (sub) {
      case sub::WOLF_IDLE:
        w.tail_phase += 0x18; sway = 0x100; offset = mode == 1 ? -0x80 : 0x80;
        break;
      case sub::WOLF_MOVE:
        if (mode == sub::WOLF_TURNING) {
          offset = -0x300;
        } else if (mode == sub::WOLF_WALKING || mode == sub::WOLF_SKIDDING) {
          w.tail_phase += 0x100; sway = 0x40; offset = -0x200;
        } else if (mode == sub::WOLF_RUNNING) {
          w.tail_phase += 0x100; sway = 0x40; offset = -0x100;
          int lift = (abs_i(vx) - FX(3)) >> 10;
          if (lift > 0x100) lift = 0x100;
          offset += lift;
        }
        break;
      case sub::WOLF_CROUCH:
        w.tail_phase += 0x10; sway = 0x40; offset = 0x80;
        break;
      case sub::WOLF_JUMP:
        if (mode == 0) offset = vy < 0 ? 0x600 : -0x200;
        else { sway = 0x20; offset = vy < 0 ? 0x100 : -0x100; }
        break;
      case sub::WOLF_FALL:
      case sub::WOLF_ENTER:
      case sub::WOLF_DROP:
        offset = -0x200;
        break;
      default:
        break;
    }
    w.tail_target = w.angle + offset + (((isin(phase) >> 8) * sway) >> 4);
  }
  fx base_x = hip.x + (facing_left ? FX(3) : -FX(3));
  fx base_y = hip.y + FX(7);
  for (int i = 0; i < 9; ++i) {
    P::Pose& t = w.pieces[P::Tail0 + i];
    t = P::Pose{};
    t.frame = kTailFrames[i];
    t.depth = -3;
    const int want = (w.tail_target - w.angle) * kTailWeight[i] / 256 + w.angle;
    if (want < w.tail_turn[i]) w.tail_turn[i] -= 0x20;
    if (w.tail_turn[i] < want) w.tail_turn[i] += 0x20;
    const int a = facing_left ? 0x800 - w.tail_turn[i] : w.tail_turn[i];
    t.x = base_x + icos(a) * link * 16;
    t.y = base_y - isin(a) * link * 16;
    base_x = t.x;
    base_y = t.y;
  }

  // --- chest: on the hip, turned with the body ---------------------------
  P::Pose& chest = w.pieces[P::Chest];
  chest = P::Pose{};
  chest.frame = 80;
  chest.x = hip.x + fx_from_int(8 * dir);
  chest.y = hip.y + fx_from_int(3);
  chest.depth = facing_left ? 5 : -5;
  chest.rotates = true;
  chest.pivot_x = -8;
  chest.turn = body.turn;
  if (sub == sub::WOLF_IDLE && mode == 1) {
    add_pixels(chest.y, -2);
    add_pixels(chest.x, -8 * dir);
  }
  if (sub == sub::WOLF_MOVE && mode == sub::WOLF_TURNING) {
    // (The original's shifts here are the same sign facing either way.)
    if (cur == 33) { chest.frame = 81; add_pixels(chest.x, facing_left ? 6 : 3); }
    if (cur == 34) { chest.frame = 82; add_pixels(chest.x, facing_left ? 13 : 3); }
  }

  // --- dash after-images ---------------------------------------------------
  // Above 2.5 px/frame, every 6th frame one of five copies is left behind;
  // each fades out over 32 frames, its far end first.
  int spawn = -1;
  if (abs_i(vx) > FX(2.5) && w.clock % 6 == 0) spawn = w.trail_count++ % 5;
  for (int i = 0; i < 5; ++i) {
    WolfBody::Trail& t = w.trails[i];
    if (i == spawn && t.state) t.state = 2;
    switch (t.state) {
      case 0:
        t.state = 1;
        break;
      case 2:
        t.facing_left = facing_left;
        t.x = fx_floor(x) + (facing_left ? -0x14 : -0x2C);
        t.y = fx_floor(y) - 0x18;
        t.left = t.right = 0x80;
        t.timer = 0x20;
        t.state = 3;
        break;
      case 3: {
        int& lead = t.facing_left ? t.right : t.left;   // the end the wolf ran from
        int& trail = t.facing_left ? t.left : t.right;
        lead = lead > 12 ? lead - 12 : 0;
        trail = trail > 12 ? trail - 6 : 0;
        if (--t.timer == 0) t.state = 1;
        break;
      }
      default:
        break;
    }
  }
}

}  // namespace rq
