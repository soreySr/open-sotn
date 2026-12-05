#include "requiem/castle_bridge.h"

#include <algorithm>
#include <cmath>

#include "requiem/fixed.h"
#include "requiem/game_tables.h"
#include "requiem/player.h"
#include "requiem/scenery.h"
#include "requiem/trig.h"

namespace rq {
namespace {

// The planks' corner points (first two planks give four, the rest two: each
// plank starts where the last one ended), the chain links' four corners
// each, each piece's texture rectangle (u0, u1, v0, v1), page and priority.
// Read from your disc's NO3.BIN (US): 0x80181808, 0x80181870, 0x80181940,
// 0x80181958, 0x80181988, 0x801819A0.
const GameTable<int16_t> kNearPoints("castle_bridge.near_points", 52);
const GameTable<int16_t> kChainPoints("castle_bridge.chain_points", 104);
const GameTable<uint8_t> kUVs("castle_bridge.u_vs", 24);
const GameTable<int16_t> kUVIndex("castle_bridge.uv_index", 24);
constexpr uint8_t kPages[] = {
    14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14, 14,
    15, 14, 15, 14, 15, 14, 15, 14, 15, 14, 15, 14,
};
constexpr uint16_t kPriorities[] = {
    192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 192, 191,
    192, 191, 192, 191, 192, 191, 192, 191, 192, 191, 192, 191,
};

constexpr int kHingeX = 4563;      // room x of the hinge
constexpr int kHingeRow = 168;     // screen row of the hinge
constexpr int kStartScroll = 3904; // the camera x that sets it moving
constexpr int kPalette = 0x66;

struct P { double x, y; };

// The original's rotation about the z axis (12-bit fixed point), in whole pixels.
P turn(int x, int y, int angle) {
  const int c = icos(angle), s = isin(angle);
  return {double((x * c - y * s) >> 12), double((x * s + y * c) >> 12)};
}

void textured_quad(Framebuffer& fb, const ScenePages::Page& pg, const P (&q)[4], const int (&u)[4], const int (&v)[4]) {
  auto tri = [&](int a, int b, int c) {
    const double area = (q[b].x - q[a].x) * (q[c].y - q[a].y) - (q[c].x - q[a].x) * (q[b].y - q[a].y);
    if (area == 0) return;
    const int x0 = std::max(0, int(std::floor(std::min({q[a].x, q[b].x, q[c].x}))));
    const int x1 = std::min(fb.width() - 1, int(std::ceil(std::max({q[a].x, q[b].x, q[c].x}))));
    const int y0 = std::max(0, int(std::floor(std::min({q[a].y, q[b].y, q[c].y}))));
    const int y1 = std::min(fb.height() - 1, int(std::ceil(std::max({q[a].y, q[b].y, q[c].y}))));
    for (int py = y0; py <= y1; ++py)
      for (int px = x0; px <= x1; ++px) {
        const double cx = px + 0.5, cy = py + 0.5;
        const double w1 = ((q[c].x - q[a].x) * (cy - q[a].y) - (cx - q[a].x) * (q[c].y - q[a].y)) / -area;
        const double w2 = ((cx - q[a].x) * (q[b].y - q[a].y) - (q[b].x - q[a].x) * (cy - q[a].y)) / -area;
        const double w0 = 1 - w1 - w2;
        if (w0 < 0 || w1 < 0 || w2 < 0) continue;
        const int tu = int(w0 * u[a] + w1 * u[b] + w2 * u[c]) & 0xFF;
        const int tv = int(w0 * v[a] + w1 * v[b] + w2 * v[c]) & 0xFF;
        const uint32_t col = pg.pixels[size_t(tv) * 256 + size_t(tu)];
        if (col >> 24) fb.put(px, py, col | 0xFF000000u);
      }
  };
  tri(0, 1, 2);
  tri(1, 3, 2);
}

}  // namespace

int CastleBridge::deck_row(int player_room_x, int /*cam_x*/) const {
  const int s = isin(angle), c = icos(angle);
  int d = ((s * 12) >> 12) + kHingeX - player_room_x;
  if (d < 0 || c == 0) return -1;
  const int row = 172 - ((c * 12) >> 12) - (d * s) / c;
  return (row > 0 && row < 160) ? row : -1;
}

void CastleBridge::update(Player& player, int cam_x, int cam_y) {
  if (!active) return;
  if (step == 0) {
    if (cam_x > kStartScroll) step = 1;
    return;
  }
  if (angle < 1024) angle += 4;
  const int row = deck_row(fx_floor(player.x), cam_x);
  if (row < 0) return;
  const int player_row = fx_floor(player.y) - cam_y;
  switch (hold) {
    case 0:
      if (player.vy < 0) hold = 1;  // jumped: it can land on the deck now
      break;
    case 1:
      if (player.vy >= 0 && row < player_row + 30) {
        player.y = fx_from_int(row - 30 + cam_y);
        player.contact.ground = true;
        player.contact.vram |= 1;
        hold = 2;
      }
      break;
    default:
      player.y = fx_from_int(row - 30 + cam_y);
      player.contact.ground = true;
      player.contact.vram |= 1;
      break;
  }
}

void draw_castle_bridge(Framebuffer& fb, const ScenePages& pages, const CastleBridge& b, int cam_x, int z) {
  if (!b.active) return;
  const double hx = kHingeX - cam_x, hy = kHingeRow;
  auto piece_tex = [&](int i, int (&u)[4], int (&v)[4]) {
    const uint8_t* t = kUVs + kUVIndex[i];
    u[0] = u[2] = t[0]; u[1] = u[3] = t[1];
    v[0] = v[1] = t[2]; v[2] = v[3] = t[3];
  };
  // Planks: each shares its left edge with the previous plank's right edge.
  P left_top{}, left_bottom{};
  int k = 0;
  for (int i = 0; i < 11; ++i) {
    P q[4];
    if (i < 2) {
      const P a = turn(kNearPoints[k], kNearPoints[k + 1], b.angle);
      const P c = turn(kNearPoints[k + 2], kNearPoints[k + 3], b.angle);
      q[0] = {a.x + hx, a.y + hy};
      q[2] = {c.x + hx, c.y + hy};
      k += 4;
    } else {
      q[0] = left_top;
      q[2] = left_bottom;
    }
    const P r1 = turn(kNearPoints[k], kNearPoints[k + 1], b.angle);
    const P r3 = turn(kNearPoints[k + 2], kNearPoints[k + 3], b.angle);
    k += 4;
    q[1] = {r1.x + hx, r1.y + hy};
    q[3] = {r3.x + hx, r3.y + hy};
    left_top = q[1];
    left_bottom = q[3];
    if (kPriorities[i] != z) continue;
    const ScenePages::Page* pg = pages.find(kPages[i] - 8, kPalette, false);
    if (!pg) continue;
    int u[4], v[4];
    piece_tex(i, u, v);
    textured_quad(fb, *pg, q, u, v);
  }
  // Chain: hung from a point on the bridge, turned to point back up to a
  // fixed point (screen 128, -352 above the hinge row).
  const P anchor = turn(-328, -18, b.angle);
  const double ax = anchor.x + hx, ay = anchor.y + hy;
  const int chain_angle = iatan2(-352 - int(anchor.y), -(int(anchor.x) - 128));
  for (int i = 11, p = 0; i < 24; ++i, p += 8) {
    P q[4];
    for (int c = 0; c < 4; ++c) {
      const P r = turn(kChainPoints[p + 2 * c], kChainPoints[p + 2 * c + 1], chain_angle);
      q[c] = {r.x + ax, r.y + ay};
    }
    if (kPriorities[i] != z) continue;
    const ScenePages::Page* pg = pages.find(kPages[i] - 8, kPalette, false);
    if (!pg) continue;
    int u[4], v[4];
    piece_tex(i, u, v);
    textured_quad(fb, *pg, q, u, v);
  }
}

}  // namespace rq
