// The Long Library's turning bookcase: its shape in perspective (see
// library_shelf.h). Our own implementation of the original's behaviour.
#include "requiem/library_shelf.h"

#include <algorithm>
#include <cstdlib>

#include "requiem/game_tables.h"
#include "requiem/trig.h"

namespace rq::shelf {

namespace {

// The box: eight corners (x, y, z, pad), the slanted normals the light
// falls on at each, the faces (four corners each), and per parameter the
// turn it rests at and how far behind the others it stands.
const GameTable<int16_t> kCorners("lib.shelf_corners", 32);
const GameTable<int32_t> kNormals("lib.shelf_normals", 32);
const GameTable<int32_t> kFaces("lib.shelf_faces", 16);
const GameTable<int16_t> kTurns("lib.shelf_turns", 4);
const GameTable<int16_t> kSetBack("lib.shelf_set_back", 4);

constexpr int kScreen = 0x200;      // the distance to the screen
constexpr int kAway = 0x228;        // how far in front of the viewer it turns
constexpr int kAmbient = 0x580;     // the light everywhere (0x58 of 0xFF; 4.12)
constexpr int kTint = 0x90;         // its colour before the light
constexpr int kFar = 0x40;          // the colour it fades toward further back
constexpr int kFadeFrom = 0x218, kFadeOver = 0x80;  // TODO(verify): the original's depth cue curve

// Turned about the upright by (c, s) (4.12): across and depth.
int turn_x(int x, int z, int c, int s) { return (x * c + z * s) >> 12; }
int turn_z(int x, int z, int c, int s) { return (z * c - x * s) >> 12; }

}  // namespace

Corners place(int turn, int depth) {
  Corners out;
  const int c = icos(turn), s = isin(turn);
  for (int k = 0; k < 8; ++k) {
    const int x = kCorners[size_t(k * 4)], y = kCorners[size_t(k * 4 + 1)], z = kCorners[size_t(k * 4 + 2)];
    const int dist = turn_z(x, z, c, s) + kAway + depth;
    out.x[size_t(k)] = turn_x(x, z, c, s) * kScreen / dist;
    out.y[size_t(k)] = y * kScreen / dist;
    // The light: the turned box's normal against two lights along its own
    // axes (the second at half strength), over the ambient light.
    const int nx = kNormals[size_t(k * 4)] > 0 ? 2896 : -2896, nz = kNormals[size_t(k * 4 + 2)] > 0 ? 2896 : -2896;
    const int first = std::max(0, turn_x(nx, nz, c, s)), second = std::max(0, turn_z(nx, nz, c, s));
    const int lit = std::min(0x7FFF, kAmbient + first + second / 2);
    int colour = std::min(0xFF, kTint * lit >> 12);
    const int fade = std::clamp((dist - kFadeFrom) * 0x1000 / kFadeOver, 0, 0x1000);
    colour += (kFar - colour) * fade >> 12;
    out.shade[size_t(k)] = colour;
  }
  return out;
}

std::array<int, 4> face(int n) {
  std::array<int, 4> f{};
  for (size_t k = 0; k < 4; ++k) f[k] = kFaces[size_t(n * 4) + k];
  return f;
}

int facing_end(int turn) {
  const int t = turn & 0xFFF;
  if (t > 0x480 && t < 0xB80) return 1;
  if (t < 0x380 || t > 0xC80) return 0;
  return -1;
}

int rest_turn(int params) { return params > 0 && params < 4 ? kTurns[size_t(params)] : -0xC0; }
int set_back(int params) { return params > 0 && params < 4 ? kSetBack[size_t(params)] : 0; }
int shadow(int turn) { return std::abs(icos(turn)) * 0x28 / 0x1000; }

}  // namespace rq::shelf

// ---------------------------------------------------------------------------
#include "requiem/castle_mechanisms.h"
#include "requiem/player.h"
#include "requiem/sfx_ids.h"

namespace rq {

void Mechanisms::update_lib_shelf(Mechanism& m, Player& p, CastleFlags& f, uint32_t frame) {
  int kick = 0;
  const int end = m.step == 1 ? shelf::facing_end(m.hand) : -1;
  if (end >= 0) {
    // The end facing him is a wall: kept 10 px off its near edge.
    const shelf::Corners c = shelf::place(m.hand, m.home_x);
    const auto corner = shelf::face(end);
    const int at = fx_floor(m.x), px = fx_floor(p.x);
    const int left = at + c.x[size_t(corner[0])], right = at + c.x[size_t(corner[1])];
    const bool from_left = left > px;
    const int over = from_left ? px + 10 - left : px - 10 - right;
    if (from_left ? over >= 0 : over <= 0) {
      p.x -= fx_from_int(over);
      (from_left ? p.contact.wall_right : p.contact.wall_left) = true;
      const bool gives = f.lib_shelf || --m.timer == 0;
      if (gives) f.lib_shelf = true;
      if (gives && p.vx != 0) {
        if ((frame & 0xF) == 0) sounds.push_back(sfx::STONE_MOVE_B);
        kick = from_left ? -0x600 : 0x600;
      }
    }
    if (std::abs(m.hand_turn) > 0x1000) m.count = 2;  // spun hard: it runs on
  }
  // The spin: the kick, a drag that grows as it slows, and friction.
  m.hand_turn += kick;
  if (m.hand_turn != 0) m.hand_turn -= kick / m.hand_turn;
  m.hand_turn -= m.hand_turn * m.count / 0x100;
  m.hand += m.hand_turn / 0x1000;
}

}  // namespace rq
