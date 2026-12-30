// See longer_layer.h.
#include "requiem/longer_layer.h"

#include <algorithm>
#include <cstdlib>

#include "requiem/framebuffer.h"

namespace rq {

namespace {

constexpr int kEdge = 2;             // px of each tile compared where two meet
constexpr int64_t kStep = 2000;      // a tile that no longer sits on its own neighbour below
constexpr int64_t kShort = 400;      // each tile by which a stretch is too short and starts over
constexpr int kStepTiles = 6;        // as far along as two rows are compared

int unlike(uint32_t a, uint32_t b) {
  if (!(a >> 24)) a = 0;
  if (!(b >> 24)) b = 0;
  return std::abs(red(a) - red(b)) + std::abs(green(a) - green(b)) + std::abs(blue(a) - blue(b));
}

}  // namespace

TileLayer longer_layer(const std::vector<uint16_t>& ids, int w, int h, int first, int last, int extra,
                       const std::function<const uint32_t*(int)>& tile) {
  TileLayer out;
  out.w = w + 2 * extra;
  out.h = h;
  out.ids.assign(size_t(out.w) * size_t(h), 0);
  const auto id = [&](int x, int y) { return ids[size_t(y) * size_t(w) + size_t(x)]; };
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x) out.ids[size_t(y * out.w + extra + x)] = id(x, y);
  if (w <= 0 || h <= 0 || extra <= 0) return out;
  const auto bare = [&](int x) {
    for (int y = 0; y < h; ++y)
      if (const uint32_t* t = tile(id(x, y)); t && std::any_of(t, t + 256, [](uint32_t c) { return c >> 24; })) return false;
    return true;
  };
  first = std::clamp(first, 0, w - 1);
  last = std::clamp(last, first, w - 1);
  while (first > 0 && !bare(first - 1)) --first;
  while (last < w - 1 && !bare(last + 1)) ++last;
  const int n = last - first + 1;  // the columns there are to take from
  if (n < 2) return out;

  // How ill tile `a` stands in for tile `b` along the side that faces `way`.
  const auto apart = [&](int a, int b, int way) {
    if (a == b) return int64_t(0);
    const uint32_t *p = tile(a), *q = tile(b);
    int64_t sum = 0;
    for (int y = 0; y < 16; ++y)
      for (int k = 0; k < kEdge; ++k) {
        const size_t at = size_t(y * 16 + (way > 0 ? 15 - k : k));
        sum += unlike(p ? p[at] : 0, q ? q[at] : 0);
      }
    return sum;
  };

  for (const int way : {-1, 1}) {
    const int end = way > 0 ? last : first;
    if (bare(end)) continue;  // it has ended by itself
    const int need = way > 0 ? out.w - extra - 1 - last : extra + first;
    // Place k (1 to n - 1): from the column k back from the end, on toward it.
    // The first column made is `from(k, 0)`; after the end it starts over.
    const auto from = [&](int k, int step) { return end - way * (k - 1 - step % k); };
    const auto place = [&](int k) { return size_t(k - 1); };
    std::vector<std::vector<int>> came(size_t(h), std::vector<int>(size_t(n - 1), 0));
    std::vector<int64_t> cost(size_t(n - 1), 0), next(size_t(n - 1));
    for (int y = 0; y < h; ++y) {
      int cheapest = 1;
      for (int k = 2; k < n; ++k)
        if (cost[place(k)] < cost[place(cheapest)]) cheapest = k;
      for (int k = 1; k < n; ++k) {
        int64_t least = cost[place(k)];
        int best = k;
        if (y > 0 && least > cost[place(cheapest)])
          for (int j = 1; j < n; ++j) {
            if (cost[place(j)] >= least) continue;
            int64_t c = cost[place(j)];
            for (int s = 0; s < std::min(need, kStepTiles) && c < least; ++s) c += id(from(j, s), y) == id(from(k, s), y) ? 0 : kStep;
            if (c < least) least = c, best = j;
          }
        came[size_t(y)][place(k)] = best;
        next[place(k)] = least + apart(id(from(k, 0) - way, y), id(end, y), way) + kShort * std::max(0, need - k);
      }
      std::swap(cost, next);
    }
    int k = 1 + int(std::min_element(cost.begin(), cost.end()) - cost.begin());
    for (int y = h - 1; y >= 0; --y) {
      for (int s = 0; s < need; ++s) out.ids[size_t(y * out.w + extra + end + way * (s + 1))] = id(from(k, s), y);
      k = came[size_t(y)][place(k)];
    }
  }
  return out;
}

}  // namespace rq
