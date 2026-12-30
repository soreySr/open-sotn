// See loose_stones.h.
#include "requiem/loose_stones.h"

#include <algorithm>
#include <string>
#include <vector>

namespace rq {

namespace {

constexpr int kWidest = 2, kLowest = 8;  // tiles: what is a strip

bool open_tower(const Room& r) {
  const auto holds = [&](const char* name) {
    return std::any_of(r.objects.begin(), r.objects.end(), [&](const Room::Object& o) { return o.name == name; });
  };
  return r.stage == "dai" && r.has_art() && holds("clouds") && holds("tower_exit");
}

}  // namespace

int clear_loose_stones(Room& r) {
  if (!open_tower(r)) return 0;
  const int w = r.width, h = r.height;
  if (r.fg.size() != size_t(w) * size_t(h)) return 0;
  // A background that goes along with the room is part of the same stonework.
  const bool wall = r.bg_scroll_mode == 1 && !r.bg.empty() && !(r.bg_flags & (layer::WRAP_BG | layer::WRAP_WHOLE));
  const auto shows = [&](int id) {
    const uint32_t* t = r.tiles->tile(id);
    return t && std::any_of(t, t + TILE_SIZE * TILE_SIZE, [](uint32_t c) { return c >> 24; });
  };
  const auto behind = [&](int x, int y) -> uint16_t* {
    return wall && x < r.bg_width && y < r.bg_height ? &r.bg[size_t(y) * size_t(r.bg_width) + size_t(x)] : nullptr;
  };
  std::vector<uint8_t> left(size_t(w) * size_t(h));  // tiles with a picture, not yet looked at
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x) {
      const uint16_t* const b = behind(x, y);
      left[size_t(y * w + x)] = shows(r.fg[size_t(y * w + x)]) || (b && shows(*b));
    }
  int cleared = 0;
  std::vector<int> group;
  for (int start = 0; start < w * h; ++start) {
    if (!left[size_t(start)]) continue;
    // All that hangs together with it, corners included.
    group.assign(1, start);
    left[size_t(start)] = 0;
    int x0 = w, x1 = 0, y0 = h, y1 = 0;
    for (size_t k = 0; k < group.size(); ++k) {
      const int x = group[k] % w, y = group[k] / w;
      x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
      for (int ny = std::max(0, y - 1); ny <= std::min(h - 1, y + 1); ++ny)
        for (int nx = std::max(0, x - 1); nx <= std::min(w - 1, x + 1); ++nx)
          if (uint8_t& there = left[size_t(ny * w + nx)]) there = 0, group.push_back(ny * w + nx);
    }
    if (x1 - x0 >= kWidest || y1 - y0 + 1 < kLowest) continue;
    for (const int at : group) {
      r.fg[size_t(at)] = 0;
      if (uint16_t* const b = behind(at % w, at / w)) *b = 0;
    }
    cleared += int(group.size());
  }
  return cleared;
}

}  // namespace rq
