// How the demon Olrox turns into is put together (olrox_fight.h): where
// every flat piece of him lies for a pose. Worked out as he looks when he
// faces left, from the middle of his hips; facing right he is mirrored. The
// pieces' measures are the original's; olrox_demon.torso is its table.
#include <algorithm>
#include <cmath>

#include "olrox_fight.h"
#include "requiem/game_tables.h"
#include "requiem/trig.h"

namespace rq::olrox {
namespace {

// A row for each torso picture: how far back it sits, its corner on the
// page, then how far and at what angle the neck and the arms are from its
// front top corner.
const GameTable<int16_t> kTorso("olrox_demon.torso", 28);
enum : int { BACK, TORSO_U, TORSO_V, NECK, NECK_ANGLE, ARMS, ARMS_ANGLE, TORSO_ROW };

struct Spot {
  double x = 0, y = 0;
};
// `far` px from a spot; angle 0 is behind him, 0x400 up.
Spot from(Spot p, int angle, double far) { return {p.x + far * icos(angle) / 4096.0, p.y - far * isin(angle) / 4096.0}; }

struct Texel { int u, v; };

class Figure {
 public:
  Figure(const Demon& d, const Enemy& e) : d_(d), mirror_(e.flip), x_(fx_floor(e.x)), y_(fx_floor(e.y)) {}

  std::vector<Panel> panels;
  Spot front_top;  // of the chest, once it is laid out

  Spot local(int fx_x, int fx_y) const { return {(mirror_ ? -1 : 1) * (fx_floor(fx_x) - x_) + 0.0, fx_floor(fx_y) - y_ + 0.0}; }
  int room_x(Spot p) const { return x_ + int(std::lround(mirror_ ? -p.x : p.x)); }
  int room_y(Spot p) const { return y_ + int(std::lround(p.y)); }

  void lay(const Spot (&at)[4], const Texel (&of)[4], int z, bool far_side) {
    Panel p;
    for (size_t k = 0; k < 4; ++k) {
      p.x[k] = x_ + (mirror_ ? -at[k].x : at[k].x);
      p.y[k] = y_ + at[k].y;
      p.u[k] = of[k].u;
      p.v[k] = of[k].v;
    }
    p.z = z;
    p.far_side = far_side;
    panels.push_back(p);
  }

  void leg(int which) {
    const Leg& l = d_.leg[which];
    const int z = which ? 2 : 0;
    const Spot hip{0, 4}, knee = local(l.knee_x, l.knee_y), foot = local(l.foot_x, l.foot_y);
    const int thigh = l.thigh + 0x800, shin = l.shin + 0x800, between = (thigh + shin) / 2;
    // The back of a bent knee is drawn out.
    const double bulge = 12 + 24 * icos(std::min(thigh - shin + 0x800, 0x400)) / 4096.0;
    const Spot front = from(knee, between, 12), back = from(knee, between, -bulge);
    lay({front, from(hip, thigh, 12), back, from(hip, thigh, -12)}, {{0x4C, 0x72}, {0x6C, 0x64}, {0x5C, 0x80}, {0x6C, 0x80}}, z, !which);
    lay({from(foot, shin, 6), front, from(foot, shin, -6), back}, {{0x74, 0x4E}, {0x68, 0x30}, {0x80, 0x46}, {0x76, 0x20}}, z, !which);

    // The foot follows the shin until the floor is in its way.
    const double floor = FLOOR - y_;
    Spot heel = from(from(foot, l.shin, 8), l.shin - 0x400, 4);
    int sole = l.shin;
    if (heel.y >= floor) {
      heel.y = floor;
      sole = 0;
    }
    const Spot heel_top = from(heel, sole + 0x400, 16);
    const auto along = [&](Spot a, double far, int& angle) {
      Spot b = from(a, angle - 0x800, far);
      if (b.y > floor) {
        const double drop = floor - a.y;
        b = {a.x - std::sqrt(std::max(0.0, far * far - drop * drop)), floor};
        angle = iatan2(int((b.y - a.y) * 16), int((a.x - b.x) * 16));
      }
      return b;
    };
    const Spot ball = along(heel, 16, sole), ball_top = from(ball, sole + 0x400, 16);
    const Spot toe = along(ball, 24, sole), toe_top = from(toe, sole + 0x400, 16);
    lay({toe_top, ball_top, toe, ball}, {{0xD8, 0x50}, {0xF0, 0x50}, {0xD8, 0x5E}, {0xF0, 0x5E}}, z + 1, !which);
    lay({ball_top, heel_top, ball, heel}, {{0xF0, 0x50}, {0xFF, 0x50}, {0xF0, 0x5E}, {0xFF, 0x5E}}, z + 1, !which);
  }

  void chest() {
    int16_t row[TORSO_ROW] = {0, 0, 0, 0, 0, 0, 0};
    if (kTorso.loaded())
      for (int n = 0; n < TORSO_ROW; ++n) row[n] = kTorso[size_t(std::clamp(d_.torso, 0, 3) * TORSO_ROW + n)];
    constexpr int kBehind = 8, kBefore = -32;
    const Spot foot{double(row[BACK]), 0};
    const int half = d_.lean / 2;
    const Spot waist = from(foot, half + 0x400, 16), top = from(waist, d_.lean + 0x400, 32);
    const Spot waist_back = from(waist, half, kBehind), waist_front = from(waist, half, kBefore);
    front_top = from(top, d_.lean, kBefore);
    const int u = row[TORSO_U], v = row[TORSO_V], w = 0x28;
    lay({from(top, d_.lean, kBehind), front_top, waist_back, waist_front},
        {{u + w, v}, {u, v}, {u + w, v + 0x20}, {u, v + 0x20}}, -1, false);
    lay({waist_back, waist_front, {foot.x + kBehind, 0}, {foot.x + kBefore, 0}},
        {{u + w, v + 0x20}, {u, v + 0x20}, {u + w, v + 0x30}, {u, v + 0x30}}, -1, false);
    neck = from(front_top, d_.lean + row[NECK_ANGLE], row[NECK]);
    shoulders = from(front_top, d_.lean + row[ARMS_ANGLE], row[ARMS]);
  }
  Spot neck, shoulders;

  // Down to the wrist, which it returns.
  Spot arm(int which) {
    const Arm& a = d_.arm[which];
    const int z = which ? 3 : -3;
    const Spot elbow = from(shoulders, a.upper - 0x400, (a.stretch + 0x100) / 8);
    lay({from(elbow, a.upper, -6), from(shoulders, a.upper, -8), from(elbow, a.upper, 6), from(shoulders, a.upper, 8)},
        {{0xC8, 0x1E}, {0xC8, 0x04}, {0xD4, 0x20}, {0xDA, 0x04}}, z, !which);
    const Spot joint = from(elbow, a.fore + 0x400, 6), wrist = from(joint, a.fore - 0x400, (a.stretch + 0x100) * 24 / 0x100);
    lay({from(wrist, a.fore, -6), from(joint, a.fore, -6), from(wrist, a.fore, 6), from(joint, a.fore, 6)},
        {{0x88, 0x74}, {0x9C, 0x6D}, {0x8C, 0x80}, {0xA2, 0x77}}, z, !which);
    return wrist;
  }

  void tail() {
    constexpr int kSegment = 11, kU = 0x80, kTop = 0x50, kBottom = 0x60;
    const double grown = d_.tail_size / 4096.0;
    Spot at{4, 0}, up[2], down[2];
    for (int n = 0; n <= TAIL_JOINTS; ++n) {
      const int now = d_.tail_at[std::min(n, TAIL_JOINTS - 1)], before = d_.tail_at[std::max(n - 1, 0)];
      const int square = n ? (before + now) / 2 + 0x400 : 0x260;
      const double bend = n ? 6 * icos(square - now) / 4096.0 : 0, thick = (0.5 + grown / 2) * (n ? 1 : 1.5);
      up[1] = from(at, square, (8 + bend) * thick);
      down[1] = from(at, square, -(8 - bend) * thick);
      if (n)
        lay({up[0], up[1], down[0], down[1]},
            {{kU + kSegment * (n - 1), kTop}, {kU + kSegment * n, kTop}, {kU + kSegment * (n - 1), kBottom}, {kU + kSegment * n, kBottom}},
            1, false);
      up[0] = up[1];
      down[0] = down[1];
      at = from(at, now, kSegment * grown);
    }
  }

 private:
  const Demon& d_;
  bool mirror_;
  int x_, y_;
};

}  // namespace

std::vector<Panel> demon_panels(const Demon& d, const Enemy& e) {
  Figure f(d, e);
  f.leg(0);
  f.leg(1);
  f.chest();
  f.tail();
  f.arm(0);
  f.arm(1);
  return f.panels;
}

Torso torso_of(const Demon& d, const Enemy& e) {
  Figure f(d, e);
  f.chest();
  return {f.room_x(f.neck), f.room_y(f.neck), f.room_x(f.shoulders), f.room_y(f.shoulders)};
}

void place_hands(Demon& d, const Enemy& e) {
  Figure f(d, e);
  f.chest();
  int which = 0;
  for (olrox::Arm& a : d.arm) {
    const Spot wrist = f.arm(which++);
    a.hand_x = f.room_x(wrist), a.hand_y = f.room_y(wrist);
  }
}

}  // namespace rq::olrox
