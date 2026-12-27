// The Underground Caverns' ferry (castle_mechanisms.h, Kinds FerryBoat,
// FerryGate, BoatLift, BoatLiftChains). Our own implementation of the
// rules of the original's st/no4 ferryman entities (sotn-decomp:
// e_ferryman.c; US), and the Ferryman's talk with Alucard (cutscene.h,
// the compact box).
//
// - The boat (ferryman_controller): waits where it is placed, facing away
//   from Alucard as he comes in, the Ferryman standing in it. In room 23
//   (parameter 0) it is only there with the Merman Statue on. It is a deck
//   0x48 px wide that he stands on, with a post at either end that nudges
//   him back 2 px a frame. Stepping on bobs it (and him) down and up over 8
//   frames. The first time he steps on, the Ferryman talks to him (the
//   game plays it; the boat waits for the cutscene's bit 7, holding
//   Alucard and the enemies still). Then the Ferryman rows: while his oar
//   pulls (pictures 2 to 4 of the stroke) the boat speeds up, 0.09375 a
//   frame to 1.5 px a frame, and between strokes it slows. Alucard aboard
//   goes with it, unless a wall stops him.
//   Room 23: rowing right, it raises the gate (FERRYMAN_GATE_OPEN) once
//   past x 0xAA0 and drifts to a stop after 0xBE0; rowing left it stops
//   after 0x120.
//   Room 25 (parameter 1): from the left it rows on to x 480, drifts on to
//   624 and goes over the waterfall: it pitches forward, falls, splashes
//   down at y 288 and settles, then rows to 928 and stops at the foot of
//   the right-hand lift, which takes it up and over to drop it into the
//   upper stream at y 176; it rows on to 1792. From the right it does the
//   same the other way (stopping by the left lift at 864).
// - The lifts (boat_elevator_controller, parameter 0 the right-hand one at
//   x 0x422, 1 the left at 0x2CE): a cradle hung by two links from a hook.
//   Called by the boat, or stood on by Alucard alone (unless the boat is
//   on its way to the other lift), it climbs from y 0xF0 at a pixel a
//   frame for 0xA2 frames, then runs across for 230 more, carrying the
//   boat once it is clear of the water (y < 0xDF), rattling every 10
//   frames. Each start and stop kicks it swinging: its swing halves at
//   each pass through the middle until it is slow enough to stop. At the
//   far end it waits 128 frames, opens its floor to drop the boat, shuts it
//   and goes back the way it came.
// - The chains (boat_elevator_chains): three gears and ten runs of chain
//   per lift, turning while it climbs (out) and comes back (in).
// - The gate (ferryman_gate_controller, room 23): once the flag is set it
//   rises a pixel a frame, grinding every 16 frames, pushing Alucard out of
//   its way, until it is gone; its tiles open the way. With the flag
//   already set it is open from the start.
//
// Every picture is the stage's animation set 1 (the boat 0x21, the
// Ferryman's stroke, the lift's cradle 5 and its floor opening, the gate
// 24); the lifts' hangers and the chains are quads cut from texture page
// 0xF (<stage>_ferry). Tables are no4.ferry_* game tables.
//
// Its splashes and bow waves are the water's own (water_effects.h).
// TODO(verify) against the original: the gate's spray.
#include <algorithm>
#include <cstdlib>

#include "requiem/anim_pairs.h"
#include "requiem/castle_mechanisms.h"
#include "requiem/enemy.h"
#include "requiem/game_tables.h"
#include "requiem/input.h"
#include "requiem/player.h"
#include "requiem/sfx_ids.h"
#include "requiem/trig.h"

namespace rq {

namespace {

using Kind = Mechanism::Kind;

const GameTable<uint8_t> kRow("no4.ferry_row", 12);            // the Ferryman's stroke, over and over
const GameTable<uint8_t> kLastStroke("no4.ferry_last_stroke", 16);  // one more, then he rests
const GameTable<int32_t> kBob("no4.ferry_bob", 8);              // the bob as he steps on (read from the end)
const GameTable<uint16_t> kChainPieces("no4.ferry_chain_pieces", 16);  // gear (0) or chain (1), per quad
const GameTable<int16_t> kGears("no4.ferry_gears", 12);         // per lift, three gears' (x, y)
const GameTable<int16_t> kChainRuns("no4.ferry_chain_runs", 60);  // per lift, ten runs' (way, x, y)
const GameTable<uint8_t> kLiftPieces("no4.ferry_lift_pieces", 25);  // per hanger quad: u0 u1 v0 v1, priority
const GameTable<int16_t> kLiftCorners("no4.ferry_lift_corners", 40);  // per hanger quad: four corners (x, y)
const GameTable<uint8_t> kFloorOpen("no4.ferry_floor_open", 8);
const GameTable<uint8_t> kFloorShut("no4.ferry_floor_shut", 8);

// Room 23's turns (parameter 0) and room 25's (1), room px.
constexpr int kGateRaise = 0xAA0, kStop23Right = 0xBE0, kStop23Left = 0x120;
constexpr int kDrift25Right = 480, kDrift25Left = 1232;
constexpr int kFall25Right = 624, kFall25Left = 0x480, kTip25Right = 560, kTip25Left = 1216;
constexpr int kLower = 288, kUpper = 176;  // the two streams' surfaces
constexpr int kLand25Right = 928, kLand25Left = 864, kEnd25Right = 1792, kEnd25Left = 864;
constexpr fx kTopPull = FX(-1.5), kStroke = FX(0.09375);
// The lifts: where they hook on below and up top, room px.
constexpr int kLiftBottom = 0xF0, kLiftTop = 0x4E, kClimb = 0xA2, kRun = 0x188;
constexpr int kLiftX[2] = {0x422, 0x2CE};
// The boat's wave flags (Mechanism::floor; for its bow waves): none near
// the falls, and which stream it is on.
constexpr int kNoWaves = 1, kLowStream = 2;
constexpr int kCradleFrame = 5, kCradleZ = 0x9C, kOpenZ = 0x82;
constexpr int kBoatFrame = 0x21, kFerrymanFrame = 0x1C, kBoatZ = 0x9A, kGateFrame = 24;

int animate(Mechanism& m, const uint8_t* f, int& picture) { return play_pairs(m.pose, m.pose_timer, picture, f); }

// Alucard pushed out of a box (half sizes w, h about cx, cy, room px)
// sideways, or with `below` down out of its underside, the way the
// original's GetPlayerCollisionWith does it (his own half sizes added);
// `nudge` keeps a side push to 2 px. -1 pushed left, 1 right, 2 down, 0 not.
int shove(Player& p, int cx, int cy, int w, int h, bool below, bool nudge) {
  constexpr int kHalfH = sensors::FEET - 1;
  const int pw = w + (p.state == PlayerState::Wolf ? sensors::WALL_X - 2 : sensors::WALL_X), ph = h + kHalfH;
  const int rx = fx_floor(p.x) - cx, ry = fx_floor(p.y) - cy;
  if (std::abs(rx) > pw || std::abs(ry) > ph) return 0;
  if (below && std::abs(rx) != pw && ry > 0 && p.vy <= 0 && ph - ry < 16) {
    p.y += fx_from_int(ph - ry);
    return 2;
  }
  if (std::abs(ry) == ph) return 0;
  int out = pw - std::abs(rx);
  if (nudge) out = std::min(out, 2);
  if (rx > 0) { p.x += fx_from_int(out); return 1; }
  p.x -= fx_from_int(out);
  return -1;
}

bool in_form(const Player& p) { return p.state == PlayerState::Bat || p.state == PlayerState::Mist; }

// Alucard on a deck's top (its standing box; his width added as the
// original adds it), feet down on it.
bool stands_on(const Player& p, const Mechanism& m) {
  if (!m.solid_w || !p.contact.ground || in_form(p)) return false;
  const int feet = fx_floor(p.y) + sensors::FEET, top = fx_floor(m.y) + m.solid_dy - m.solid_h;
  return std::abs(feet - top) <= 2 && std::abs(fx_floor(p.x) - fx_floor(m.x)) <= m.solid_w + sensors::WALL_X;
}

// Stroke pictures 2 to 4 pull the boat along; between them it slows by
// `ease` a frame (toward 0 or, with `floor`, to no slower than it).
void row(Mechanism& b, fx ease, bool to_rest = true, fx floor = 0) {
  if (b.pose > 1 && b.pose < 5) {
    if (b.pull > kTopPull) b.pull -= kStroke;
  } else if (to_rest) {
    if (b.pull != 0) b.pull += ease;
  } else if (b.pull < floor) {
    b.pull += ease;
  }
}

// A lift's hangers: the hook straight, the first link and the second hook
// leaning half the swing, the second link and the cradle leaning it all.
// Calls each(quad index, its centre x, y, sine, cosine) and returns where
// the cradle hangs (its x, y, and the point the boat rides at, before the
// cradle's own offset).
struct Hanging { int x = 0, y = 0, cx = 0, cy = 0, s = 0, c = 0; };
template <class F>
Hanging hang(int hx, int hy, int angle, F each) {
  const int half = int(uint16_t(angle)) / 2;
  const int hs = isin(half), hc = icos(half), s = isin(angle), c = icos(angle);
  int x = hx, y = hy;
  each(0, x, y, 0, 4096);
  each(1, x, y, hs, hc);
  x -= hs * 22 >> 12;
  y += hc * 22 >> 12;
  each(2, x, y, hs, hc);
  x -= hs * 8 >> 12;
  y += hc * 8 >> 12;
  each(3, x, y, s, c);
  Hanging h;
  h.x = x - (s * 4 >> 12);
  h.y = y + (c * 4 >> 12);
  h.cx = x;
  h.cy = y;
  h.s = s;
  h.c = c;
  x -= s * 22 >> 12;
  y += c * 22 >> 12;
  each(4, x, y, s, c);
  return h;
}

}  // namespace

Mechanism* Mechanisms::ferry_part(Kind kind, int params) {
  for (Mechanism& q : list)
    if (!q.gone && q.kind == kind && (params < 0 || q.params == params)) return &q;
  return nullptr;
}

bool Mechanisms::spawn_ferry(Mechanism& m, Room& room, const Player& p, const CastleFlags& f) {
  switch (m.kind) {
    case Kind::FerryBoat:
      if (!m.params && !merman_statue) return true;  // not here without the statue
      m.facing_left = fx_floor(p.x) < fx_floor(m.x);
      m.frame = kBoatFrame;
      m.oar_frame = kFerrymanFrame;
      m.z = kBoatZ;
      m.rotating = true;
      m.solid_w = 0x24;
      m.solid_h = 5;
      m.step = 1;
      break;
    case Kind::FerryGate:
      if (f.ferry_gate) {
        room.apply_swap("ferry_gate_open");
        return true;
      }
      m.frame = kGateFrame;
      m.step = 1;
      break;
    case Kind::BoatLift:
      m.frame = kCradleFrame;
      m.z = kCradleZ;
      m.rotating = true;
      m.swing = 0x8000;
      m.solid_w = 0x20;
      m.solid_h = 5;
      m.solid_dy = 0x2C;
      m.lift_x = kLiftX[m.params & 1];
      m.lift_y = kLiftBottom;
      m.step = 1;
      break;
    case Kind::BoatLiftChains:
      m.rotate = 0x200;
      m.z = 0x80;
      m.step = 1;
      break;
    default:
      return false;
  }
  list.push_back(m);
  return true;
}

void Mechanisms::update_ferry(Mechanism& m, Room& room, Player& p, CastleFlags& f) {
  if (m.kind == Kind::BoatLiftChains) {
    if (m.turning) {
      m.count += m.turning < 0 ? 1 : -1;
      m.rotate += m.turning < 0 ? 16 : -16;
    }
    m.count &= 15;
    return;
  }

  if (m.kind == Kind::FerryGate) {
    if (m.step == 1) {
      if (!f.ferry_gate) return;
      shove(p, fx_floor(m.x), fx_floor(m.y), 16, 56, true, false);
      room.apply_swap("ferry_gate_open");
      m.step = 2;
      m.count = 0;
      return;
    }
    if (!(m.count++ & 15)) sounds.push_back(sfx::STONE_MOVE_C);
    m.y -= FX(1);
    shove(p, fx_floor(m.x), fx_floor(m.y), 16, 60, true, false);
    if (fx_floor(m.y) < 36) m.gone = true;
    return;
  }

  // A lift.
  const int side = m.params & 1;
  Mechanism* chains = ferry_part(Kind::BoatLiftChains, side);
  Mechanism* boat = ferry_part(Kind::FerryBoat, -1);
  bool on = false;
  if (!m.floor_open) {
    if (m.ignore > 0) {
      --m.ignore;
    } else {
      on = stands_on(p, m);
      if (!on && m.stood_on) m.ignore = 4;
    }
    m.stood_on = on;
  } else {
    m.stood_on = false;
  }
  // A kick sets it swinging (unless it already is), with a bang.
  auto kick = [&](int speed) {
    if (m.swinging) return;
    sounds.push_back(sfx::LEVER_METAL_BANG);
    m.swing_v = speed;
    m.swing_a = -(speed / 16);
    m.swinging = true;
  };
  auto rattle = [&]() {
    if (m.rattle % 10 == 0) {
      m.rattle = 0;
      sounds.push_back(sfx::METAL_RATTLE_A);
    }
    ++m.rattle;
  };
  const int way = side ? -1 : 1;  // across: the right-hand lift goes right
  // Where its hook is, `n` frames out.
  auto hook_at = [&](int n) {
    if (n > kClimb) {
      m.lift_x = kLiftX[side] + way * (n - kClimb);
      m.lift_y = kLiftTop;
    } else {
      m.lift_x = kLiftX[side];
      m.lift_y = kLiftBottom - n;
    }
  };
  bool carry = false;
  switch (m.step) {
    case 1: {
      if (chains) chains->turning = 0;
      // Alucard alone sends it, unless the boat is under way to the other one.
      bool free = true;
      if (boat && boat->facing_left == (side == 0)) free = boat->step < 4 || boat->step > 12;
      if ((free && m.stood_on) || m.called) {
        m.step = 2;
        kick(-0x40000);
      }
      hook_at(0);
      break;
    }
    case 2:
      if (chains) chains->turning = 1;
      ++m.count;
      hook_at(m.count);
      if (m.count == kClimb) kick(way * 0x80000);
      if (m.count == kRun) {
        kick(-way * 0x80000);
        m.step = 3;
        m.timer = 0x80;
      }
      if (m.lift_y < 0xDF && m.called) {
        if (m.lift_y == 0xDE) kick(-way * 0x50000);
        carry = true;
      }
      rattle();
      break;
    case 3:
      if (chains) chains->turning = 0;
      if (--m.timer == 0) {
        m.step = 4;
        sounds.push_back(sfx::LEVER_METAL_BANG);
      }
      carry = true;
      break;
    case 4:  // at the far end: the floor opens and the boat drops
      m.z = kOpenZ;
      m.floor_open = true;
      m.called = false;
      if (!animate(m, kFloorOpen, m.frame)) {
        m.pose = m.pose_timer = 0;
        m.step = 5;
      }
      break;
    case 5:
      if (!animate(m, kFloorShut, m.frame)) {
        kick(way * 0x50000);
        m.step = 6;
        m.timer = 0x40;
      }
      if (m.pose == 2) {
        m.floor_open = false;
        m.z = kCradleZ;
      }
      break;
    case 6:
      if (--m.timer == 0) {
        kick(-way * 0x80000);
        m.step = 7;
      }
      break;
    case 7:  // back the way it came
      if (chains) chains->turning = -1;
      if (--m.count == 0) {
        m.step = 1;
        m.pose = m.pose_timer = 0;
      }
      if (m.count == kClimb + 1) kick(way * 0x80000);
      hook_at(m.count);
      rattle();
      break;
  }
  if (!m.called) carry = false;
  // The swing: each pass through the middle halves it, until it stops.
  if (m.swinging) {
    m.swing_v += m.swing_a;
    const int was = m.swing;
    m.swing += m.swing_v;
    if ((was < 0 && m.swing >= 0) || (was > 0 && m.swing <= 0)) {
      m.swing_v /= 2;
      if (std::abs(m.swing_v) < 0x20000) {
        m.swing = 0;
        m.swinging = false;
      } else {
        m.swing_a = -m.swing_a / 2;
      }
    }
  }
  const int angle = int16_t(uint32_t(m.swing) >> 16);
  const Hanging h = hang(m.lift_x, m.lift_y, angle, [](int, int, int, int, int) {});
  if (boat) {
    boat->lifted |= carry;
    if (carry) {
      const int bx = boat->facing_left ? 2 : -3;
      boat->rotate = boat->facing_left ? (-angle & 0xFFF) : angle;
      boat->lift_x = h.cx + ((h.c * bx - h.s * 0x22) >> 12);
      boat->lift_y = h.cy + ((h.s * bx + h.c * 0x22) >> 12);
    }
  }
  if (m.stood_on) {  // he rides the cradle
    const int dx = h.x - fx_floor(m.x), dy = h.y - fx_floor(m.y);
    if (dx > 0 ? !p.contact.wall_right : !p.contact.wall_left) p.x += fx_from_int(dx);
    p.y += fx_from_int(dy);
  }
  m.x = fx_from_int(h.x);
  m.y = fx_from_int(h.y);
  m.rotate = angle;
  m.solid_w = m.floor_open ? 0 : 0x20;
}

void Mechanisms::update_boat(Mechanism& m, Player& p, CastleFlags& f) {
  // Aboard: the deck, and the posts at either end nudging him back in.
  bool aboard = stands_on(p, m);
  bool wall_left = p.contact.wall_left, wall_right = p.contact.wall_right;
  if (aboard) {
    for (int post : {0x28, -0x28}) {
      const int pushed = shove(p, fx_floor(m.x) + post, fx_floor(m.y), 4, 9, false, true);
      if (pushed == 1) wall_left = true;
      if (pushed == -1) wall_right = true;
    }
  }
  // Stepping on bobs it.
  if (m.step && !m.lifted) {
    if (aboard && !m.count && !m.aboard) m.count = 8;
    if (m.count) {
      const int dy = kBob[size_t(--m.count)];
      m.y += fx_from_int(dy);
      if (aboard) p.y += fx_from_int(dy);
    }
  }
  m.aboard = aboard;
  const int x = fx_floor(m.x), y = fx_floor(m.y);
  const bool right = m.facing_left;  // facing away from him: it goes right when facing left
  // The splash where it comes down on a stream: one now, three more along it.
  auto splash = [&](int surface, int dx) {
    water_marks.push_back({x + (right ? dx : -dx), surface, surface == kLower ? 0 : 2, false});
  };
  // Every ninth frame under way a wave at the bow, and one astern while the
  // oar is in the water.
  auto raise_waves = [&]() {
    if (m.wave_wait) { --m.wave_wait; return; }
    if (m.floor & kNoWaves) return;
    const int surface = m.floor & kLowStream ? kLower : kUpper, bow = right ? 1 : -1, at = fx_floor(m.x);
    water_marks.push_back({at + bow * 40, surface, 0, true});
    if (m.oar_frame == kFerrymanFrame + 2 || m.oar_frame == kFerrymanFrame + 3)
      water_marks.push_back({at - bow * 56, surface, 0, true});
    m.wave_wait = 8;
  };
  // The move: its speed (or the lift's hold), carrying him along.
  auto move = [&]() {
    const int ox = fx_floor(m.x), oy = fx_floor(m.y);
    if (m.lifted) {
      m.x = fx_from_int(m.lift_x);
      m.y = fx_from_int(m.lift_y);
    } else {
      m.x += m.vx;
      m.y += m.vy;
    }
    const int dx = fx_floor(m.x) - ox, dy = fx_floor(m.y) - oy;
    if (dx && !m.lifted) raise_waves();
    if (aboard) {
      if (dx > 0 ? !wall_right : !wall_left) p.x += fx_from_int(dx);
      p.y += fx_from_int(dy);
    }
  };
  auto set_speed = [&]() { m.vx = right ? -m.pull : m.pull; };
  // Coming down on a stream (step 7 over the falls, 12 off a lift): falls
  // to its surface, splashes, sinks in and rises back.
  auto come_down = [&](int surface, bool tipped, int next) {
    switch (m.sub) {
      case 0:
        if (tipped) m.vx += right ? FX(0.03125) : -FX(0.03125);
        if (m.vy < FX(4)) m.vy += FX(0.25);
        if (y > surface - (tipped ? 24 : 16)) {
          splash(surface, 0x28);
          m.timer = 3;
          if (tipped) m.rotate += 48;
          ++m.sub;
        } else if (tipped && m.rotate > -1024) {
          m.rotate -= 8;
        }
        break;
      case 1:
        if (m.timer) {
          --m.timer;
          splash(surface, m.timer * 0x16 - 0x1A);
        }
        if (y >= surface) {
          m.vx = 0;
          m.vy -= FX(0.625);
          ++m.sub;
        }
        if (tipped) m.rotate += 48;
        break;
      case 2:
        m.vy -= FX(0.625);
        if (y <= surface) {
          m.y = fx_from_int(surface);
          m.vy = 0;
          m.pull = 0;
          m.step = next;
          m.floor = surface == kLower ? kLowStream : 0;
          m.sub = 0;
          m.pose = m.pose_timer = 0;
        }
        if (tipped) m.rotate = std::max(0, m.rotate - 8);
        break;
    }
    move();
  };
  auto stroke = [&](const uint8_t* anim) {
    if ((animate(m, anim, m.oar_frame) & 0x80) && m.pose == 2) sounds.push_back(sfx::OAR_ROW);
  };

  switch (m.step) {
    case 1:
      if (aboard) {
        m.step = 2;
        ferry_talk = m.params;
      }
      break;
    case 2:
      if (cutscene_flags & 0x80) {  // he has met the Ferryman before
        m.step = 4;
        break;
      }
      pad = p.state == PlayerState::Wolf ? BTN_WOLF : 0;
      pad_active = no_pause = hold_enemies = true;
      m.step = 3;
      break;
    case 3:
      pad = 0;
      pad_active = true;
      if (cutscene_flags & 0x80) {
        m.step = 4;
      } else {
        no_pause = hold_enemies = true;
      }
      break;
    case 4:  // rowing
      stroke(kRow);
      row(m, FX(0.0234375));
      if (m.pose == 5) {
        if (!m.params) {
          if (right) {
            if (x > kGateRaise) f.ferry_gate = true;
            if (x > kStop23Right) m.step = 5;
          } else if (x < kStop23Left) {
            m.step = 5;
          }
        } else if (right ? x > kDrift25Right : x < kDrift25Left) {
          m.step = 6;
        }
      }
      set_speed();
      move();
      break;
    case 5:  // the last strokes, coming to rest
      stroke(kLastStroke);
      row(m, FX(0.01171875));
      set_speed();
      move();
      break;
    case 6:  // drifting to the falls
      animate(m, kLastStroke, m.oar_frame);
      row(m, FX(0.01171875), false, FX(-1));
      if (right ? x > kTip25Right : x <= kTip25Left) m.floor |= kNoWaves;
      if (right ? x > kFall25Right : x < kFall25Left) m.step = 7;
      set_speed();
      move();
      break;
    case 7:  // over the falls
      come_down(kLower, true, 8);
      break;
    case 8:  // rowing to the lift
    case 13:  // and on along the upper stream
      stroke(kRow);
      row(m, FX(0.02345));
      if (m.pose == 5) {
        const int goal = m.step == 8 ? (right ? kLand25Right : kLand25Left) : (right ? kEnd25Right : kEnd25Left);
        if (right ? x > goal : x < goal) ++m.step;
      }
      set_speed();
      move();
      break;
    case 9:  // easing in under the lift, then calling it
      stroke(kLastStroke);
      if (m.pose > 1 && m.pose < 5) {
        if (m.pull > kTopPull) m.pull -= kStroke;
      } else {
        m.pull += FX(0.0127);
        if (m.pull > 0) {
          m.pull = 0;
          m.step = 10;
          if (Mechanism* lift = ferry_part(Kind::BoatLift, right ? 0 : 1)) lift->called = true;
        }
      }
      set_speed();
      move();
      break;
    case 10:  // waiting for the lift to take it
      move();
      if (m.lifted) m.step = 11;
      break;
    case 11:  // carried, until it lets go
      move();
      if (!m.lifted) m.step = 12;
      break;
    case 12:
      come_down(kUpper, false, 13);
      break;
    case 14:  // the end of the journey
      stroke(kLastStroke);
      if (m.pose > 1 && m.pose < 5) {
        if (m.pull > kTopPull) m.pull -= kStroke;
      } else {
        m.pull = std::min<fx>(0, m.pull + (right ? FX(0.0068359375) : FX(0.0126953125)));
      }
      set_speed();
      move();
      break;
  }
  m.lifted = false;
}

int ferry_quads(const Mechanism& m, MechQuad* out, int max) {
  int n = 0;
  auto put = [&](const int (&qx)[4], const int (&qy)[4], int piece, int z) {
    if (n >= max) return;
    MechQuad& q = out[n++];
    for (int k = 0; k < 4; ++k) { q.x[k] = qx[k]; q.y[k] = qy[k]; }
    q.piece = piece;
    q.z = z;
  };
  if (m.kind == Kind::BoatLiftChains) {
    if (!kGears.loaded() || !kChainRuns.loaded()) return 0;
    const int side = m.params & 1;
    for (int i = 0; i < 13; ++i) {
      const int piece = int(kChainPieces[size_t(i)]);
      if (i < 3) {  // a gear: a square turning about its middle
        const int gx = kGears[size_t(side * 6 + i * 2)], gy = kGears[size_t(side * 6 + i * 2 + 1)];
        const int turn = side ? -m.rotate : m.rotate;
        const int s = isin(turn) * 0x1A >> 12, c = icos(turn) * 0x1A >> 12;
        put({gx - c, gx + s, gx - s, gx + c}, {gy - s, gy - c, gy + c, gy + s}, piece, m.z);
        continue;
      }
      const size_t at = size_t(side * 30 + (i - 3) * 3);
      const int run = kChainRuns[at], cx = kChainRuns[at + 1], cy = kChainRuns[at + 2];
      if (run < 2) {  // up and down: its links creep along with the phase
        const int top = cy + (run == 0 ? m.count : -m.count);
        put({cx - 4, cx + 4, cx - 4, cx + 4}, {top, top, top + 0x60, top + 0x60}, piece, m.z);
      } else {  // across
        const int left = cx + (run == 2 ? -m.count : m.count);
        put({left, left, left + 0x60, left + 0x60}, {cy + 4, cy - 4, cy + 4, cy - 4}, piece, m.z);
      }
    }
    return n;
  }
  if (m.kind == Kind::BoatLift) {
    if (!kLiftCorners.loaded()) return 0;
    hang(m.lift_x, m.lift_y, m.rotate, [&](int i, int x, int y, int s, int c) {
      int qx[4], qy[4];
      for (int k = 0; k < 4; ++k) {
        const int dx = kLiftCorners[size_t(i * 8 + k * 2)], dy = kLiftCorners[size_t(i * 8 + k * 2 + 1)];
        qx[k] = x + ((dx * c - dy * s) >> 12);
        qy[k] = y + ((dx * s + dy * c) >> 12);
      }
      // Its pictures in the order the table cuts them: hook, link, hook, link, cradle.
      static constexpr int kPiece[5] = {2, 3, 2, 3, 4};
      put(qx, qy, kPiece[i], kLiftPieces[size_t(i * 5 + 4)]);
    });
    return n;
  }
  return 0;
}

}  // namespace rq
