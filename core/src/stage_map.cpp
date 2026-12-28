// A map page for a stage off the castle's map; see stage_map.h.
#include "requiem/stage_map.h"

#include <algorithm>
#include <climits>

#include "requiem/castle_map.h"
#include "requiem/collision.h"

namespace rq {

namespace {

constexpr int SIZE = 256, CELL = 4;
constexpr uint8_t FLOOR = 1, SAVE = 4, WALL = 14;  // the castle map's colours for the same things

const Room* room_over(const std::vector<Room>& world, const std::string& stage, int x, int y) {
  for (const Room& r : world)
    if (r.stage == stage && r.has_map && x >= r.map_x && y >= r.map_y && x < r.map_x + r.width / 16 &&
        y < r.map_y + r.height / 16)
      return &r;
  return nullptr;
}

// Whether the room's edge is open somewhere along one side of a square.
bool edge_open(const Room& r, int x, int y, int dx, int dy) {
  const int left = (x - r.map_x) * 256, top = (y - r.map_y) * 256;
  for (int k = 8; k < 256; k += 16) {
    const int px = dx < 0 ? left + 8 : dx > 0 ? left + 248 : left + k;
    const int py = dy < 0 ? top + 8 : dy > 0 ? top + 248 : top + k;
    if (!(classify(r, px, py).effects & fx_bits::BLOCK)) return true;
  }
  return false;
}

// The squares in `seen`, each `page` further on in a picture `width` px wide.
void draw_stage(const std::vector<Room>& world, const std::string& stage, const std::set<std::pair<int, int>>& seen,
                const std::vector<StageTeleport>& ways_out, StagePage page, int width, std::vector<uint8_t>& out) {
  const auto put = [&](int x, int y, uint8_t c) {
    if (x >= 0 && y >= 0 && x < width && y < SIZE) out[size_t(y) * size_t(width) + size_t(x)] = c;
  };
  static constexpr int SIDES[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
  // Rooms first, their walls over them, and the gaps last: neighbours share a wall.
  for (int pass = 0; pass < 3; ++pass)
    for (const auto& [mx, my] : seen) {
      const Room* r = room_over(world, stage, mx, my);
      if (!r) continue;
      const uint8_t colour = r->save_room ? SAVE : FLOOR;
      const int px = (mx + page.x) * CELL, py = (my + page.y) * CELL;
      if (pass == 0) {
        for (int y = 0; y <= CELL; ++y)
          for (int x = 0; x <= CELL; ++x) put(px + x, py + y, colour);
        continue;
      }
      for (const auto& [dx, dy] : SIDES) {
        const int nx = mx + dx, ny = my + dy;
        const Room* n = room_over(world, stage, nx, ny);
        if (n == r) continue;
        if (pass == 1) {
          for (int k = 0; k <= CELL; ++k)
            put(dx ? px + (dx > 0 ? CELL : 0) : px + k, dy ? py + (dy > 0 ? CELL : 0) : py + k, WALL);
          continue;
        }
        const bool out_of_stage = std::any_of(ways_out.begin(), ways_out.end(), [&](const StageTeleport& t) {
          return nx >= t.left && nx <= t.right && ny >= t.top && ny <= t.bottom;
        });
        if (!n && !out_of_stage) continue;
        if (edge_open(*r, mx, my, dx, dy) && (!n || edge_open(*n, nx, ny, -dx, -dy)))
          put(px + CELL / 2 + dx * CELL / 2, py + CELL / 2 + dy * CELL / 2, colour);
      }
    }
}

}  // namespace

StagePage build_stage_page(const std::vector<Room>& world, const std::string& stage,
                           const std::set<std::pair<int, int>>& seen, const std::vector<StageTeleport>& ways_out,
                           std::vector<uint8_t>& out) {
  out.assign(size_t(SIZE) * SIZE, 0);
  int x0 = INT_MAX, y0 = INT_MAX, x1 = INT_MIN, y1 = INT_MIN;
  for (const Room& r : world) {
    if (r.stage != stage || !r.has_map) continue;
    x0 = std::min(x0, r.map_x);
    y0 = std::min(y0, r.map_y);
    x1 = std::max(x1, r.map_x + r.width / 16);
    y1 = std::max(y1, r.map_y + r.height / 16);
  }
  if (x0 > x1) return {};
  const StagePage page{(CastleMap::kSize - (x1 - x0)) / 2 - x0, (CastleMap::kSize - 4 - (y1 - y0)) / 2 - y0};
  draw_stage(world, stage, seen, ways_out, page, SIZE, out);
  return page;
}

void join_stage(const std::vector<Room>& world, const std::string& stage, const std::set<std::pair<int, int>>& seen,
                const std::vector<StageTeleport>& ways_out, int dx, int dy, std::vector<uint8_t>& pic, MapSpan& span) {
  MapSpan wide = span;
  for (const Room& r : world) {
    if (r.stage != stage || !r.has_map) continue;
    wide.left = std::min(wide.left, r.map_x + dx);
    wide.right = std::max(wide.right, r.map_x + r.width / 16 + dx);
  }
  if (wide.width() != span.width()) {
    std::vector<uint8_t> bigger(size_t(wide.width()) * SIZE, 0);
    for (int y = 0; y < SIZE; ++y)
      std::copy_n(pic.begin() + y * span.width(), span.width(),
                  bigger.begin() + y * wide.width() + (span.left - wide.left) * CELL);
    pic = std::move(bigger);
    span = wide;
  }
  draw_stage(world, stage, seen, ways_out, {dx - span.left, dy}, span.width(), pic);
}

int map_place(const MapSpan& span, int view, int at) {
  if (!span.wide()) return (view - SIZE) / 2;
  const int room = view - span.width();  // to spare; less than none: it slides
  if (room >= 0) return room / 2;
  constexpr int kMargin = 16;
  int x = std::clamp((view - SIZE) / 2 + span.left * CELL, room, 0);
  const int his = (at - span.left) * CELL;
  x = std::clamp(x, kMargin - his, view - kMargin - CELL - his);
  return std::clamp(x, room, 0);
}

}  // namespace rq
