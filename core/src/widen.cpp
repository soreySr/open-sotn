#include "requiem/widen.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <future>
#include <limits>
#include <map>
#include <mutex>
#include <tuple>

namespace rq {

namespace {

constexpr int kBlockW = 80, kBlockH = 64;
constexpr int kOverlap = 32;   // what a block shares with its neighbours
constexpr int kDrift = 24;     // how far from its own height a block may come
constexpr int kStepX = 2, kStepY = 4;  // blocks move by these (a dither's pattern stays in step)
constexpr int kFinalists = 24; // the best at first sight, whose joining lines are compared

using Colour = std::array<float, 3>;
float unlike(const Colour& a, const Colour& b) {
  const float r = a[0] - b[0], g = a[1] - b[1], l = a[2] - b[2];
  return r * r + g * g + l * l;
}

// The picture as the eye takes it, its dither smoothed: each px the mean of
// the nine about it.
std::vector<Colour> smoothed(const std::vector<uint32_t>& px, int w, int h, uint32_t behind) {
  std::vector<Colour> out(px.size());
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x) {
      Colour sum{};
      for (int v = y - 1; v <= y + 1; ++v)
        for (int u = x - 1; u <= x + 1; ++u) {
          uint32_t c = px[size_t(std::clamp(v, 0, h - 1) * w + std::clamp(u, 0, w - 1))];
          if (!(c >> 24)) c = behind;
          sum[0] += red(c), sum[1] += green(c), sum[2] += blue(c);
        }
      for (float& s : sum) s /= 9;
      out[size_t(y * w + x)] = sum;
    }
  return out;
}

// The cheapest way through `price` (rows of `across`) from the first row to
// the last, a step aside at most each row: its place in each row, and what it costs.
float cheapest(std::vector<float>& price, int across, std::vector<int>& way) {
  const int rows = int(price.size()) / across;
  for (int r = 1; r < rows; ++r)
    for (int k = 0; k < across; ++k) {
      const float* up = &price[size_t((r - 1) * across)];
      float least = up[k];
      if (k > 0) least = std::min(least, up[k - 1]);
      if (k + 1 < across) least = std::min(least, up[k + 1]);
      price[size_t(r * across + k)] += least;
    }
  way.assign(size_t(rows), 0);
  const float* last = &price[size_t((rows - 1) * across)];
  int k = int(std::min_element(last, last + across) - last);
  const float total = last[k];
  for (int r = rows - 1; r >= 0; --r) {
    way[size_t(r)] = k;
    if (!r) break;
    const float* up = &price[size_t((r - 1) * across)];
    int next = std::max(0, k - 1);
    for (int t = next + 1; t <= std::min(across - 1, k + 1); ++t)
      if (up[t] < up[next]) next = t;
    k = next;
  }
  return total;
}

// The picture and `extend` px beyond its right side, as pixels of the picture.
std::vector<uint32_t> beyond(const std::vector<Colour>& look, int w, int h, int extend) {
  const int block_w = std::min(kBlockW, w), whole = w + extend + block_w;
  constexpr uint32_t kNone = ~0u;
  std::vector<uint32_t> from(size_t(whole * h), kNone);
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x) from[size_t(y * whole + x)] = uint32_t(y * w + x);
  const auto there = [&](int x, int y) { return from[size_t(y * whole + x)]; };

  struct Block { int x, y; };
  struct Choice { float cost; Block at; };
  std::vector<Block> used;
  std::vector<Choice> choices;
  std::vector<float> price;
  std::vector<int> side, top, best_side, best_top;
  const int reach = std::min(WidePlan::kReach, w / 4);
  const int lap = std::min(kOverlap, block_w / 2);
  for (int x = w - reach; x < w + extend; x += block_w - lap) {
    const int share = x == w - reach ? reach : lap;  // with what is on its left
    for (int y = 0; y < h;) {
      const int bh = std::min(kBlockH, h - y);
      // Blocks used already count for less, so that none is seen to repeat.
      const auto again = [&](const Block& b) {
        return float(std::count_if(used.begin(), used.end(), [&](const Block& u) {
          return std::abs(u.x - b.x) < block_w / 2 && std::abs(u.y - b.y) < bh / 2;
        }));
      };
      choices.clear();
      for (int sy = std::max(0, y - kDrift); sy <= std::min(h - bh, y + kDrift); sy += kStepY)
        for (int sx = 0; sx + block_w <= w; sx += kStepX) {
          if (std::abs(sx - x) < 8 && std::abs(sy - y) < 8) continue;  // where it is already
          float sum = 0;
          for (int v = 0; v < bh; v += 4)
            for (int u = 0; u < block_w; u += 4)
              if (const uint32_t t = there(x + u, y + v); t != kNone) sum += unlike(look[t], look[size_t((sy + v) * w + sx + u)]);
          const Block b{sx, sy};
          choices.push_back({sum * (1 + 0.35f * again(b)), b});
        }
      if (choices.empty()) choices.push_back({0, {0, std::min(y, h - bh)}});
      const size_t finalists = std::min(choices.size(), size_t(kFinalists));
      std::partial_sort(choices.begin(), choices.begin() + std::ptrdiff_t(finalists), choices.end(), [](const Choice& a, const Choice& b) {
        return a.cost != b.cost ? a.cost < b.cost : a.at.y != b.at.y ? a.at.y < b.at.y : a.at.x < b.at.x;
      });
      float least = std::numeric_limits<float>::max();
      Block best = choices[0].at;
      const int over = std::min(kOverlap, bh);  // shared with the block above
      for (size_t n = 0; n < finalists; ++n) {
        const Block b = choices[n].at;
        const auto differs = [&](int u, int v) {
          const uint32_t t = there(x + u, y + v);
          return t == kNone ? 0.0f : unlike(look[t], look[size_t((b.y + v) * w + b.x + u)]);
        };
        price.clear();
        for (int v = 0; v < bh; ++v)
          for (int u = 0; u < share; ++u) price.push_back(differs(u, v));
        float cost = cheapest(price, share, side);
        top.clear();
        if (y > 0) {
          price.clear();
          for (int u = 0; u < block_w; ++u)
            for (int v = 0; v < over; ++v) price.push_back(differs(u, v));
          cost += cheapest(price, over, top);
        }
        cost *= 1 + 0.25f * again(b);
        if (cost < least) { least = cost; best = b; best_side = side; best_top = top; }
      }
      used.push_back(best);
      for (int v = 0; v < bh; ++v)
        for (int u = 0; u < block_w; ++u) {
          uint32_t& t = from[size_t((y + v) * whole + x + u)];
          if (t == kNone || (u >= best_side[size_t(v)] && (best_top.empty() || v >= best_top[size_t(u)])))
            t = uint32_t((best.y + v) * w + best.x + u);
        }
      if (y + bh >= h) break;
      y = std::max(y + 1, std::min(y + kBlockH - kOverlap, h - 48));
    }
  }
  return from;
}

// How badly the joins show: over every two neighbours that aren't neighbours
// in the picture, how unlike each is to what the other has beside it there.
float how_joins_show(const std::vector<uint32_t>& from, const std::vector<Colour>& look, int w, int h, int whole, int x0, int y0,
                    int x1, int y1) {
  const auto pair = [&](uint32_t a, uint32_t b, bool down) {
    const int ax = int(a) % w, ay = int(a) / w, bx = int(b) % w, by = int(b) / w;
    const int step = down ? w : 1;
    if (down ? ax == bx && by == ay + 1 : ay == by && bx == ax + 1) return 0.0f;
    float sum = 0;
    if (down ? ay + 1 < h : ax + 1 < w) sum += unlike(look[a + size_t(step)], look[b]);
    if (down ? by > 0 : bx > 0) sum += unlike(look[a], look[b - size_t(step)]);
    return sum;
  };
  float sum = 0;
  for (int y = y0; y < y1; ++y)
    for (int x = x0; x < x1; ++x) {
      const uint32_t here = from[size_t(y * whole + x)];
      if (x > 0) sum += pair(from[size_t(y * whole + x - 1)], here, false);
      if (y > 0) sum += pair(from[size_t((y - 1) * whole + x)], here, true);
    }
  return sum;
}

// Where a join still shows, a smaller block is let in over it, joined all
// round, if the joins then show less: the worst places first.
void mend(std::vector<uint32_t>& from, const std::vector<Colour>& look, int w, int h, int extend) {
  constexpr int kSize = 48, kRim = 14, kGrid = 12, kPlaces = 48;
  if (w < kSize * 2 || h < kSize) return;
  const int whole = w + extend + std::min(kBlockW, w), left = w - std::min(WidePlan::kReach, w / 4), right = w + extend;
  struct Place { float shows; int x, y; };
  std::vector<Place> places;
  for (int y = 0; y + kSize <= h; y += kGrid)
    for (int x = left; x + kSize <= right; x += kGrid) places.push_back({0, x, y});
  std::vector<uint32_t> kept(size_t(kSize * kSize)), best(kept.size());
  std::vector<float> price;
  std::vector<int> way;
  for (int turn = 0; turn < kPlaces && !places.empty(); ++turn) {
    if (turn % 8 == 0)
      for (Place& p : places) p.shows = how_joins_show(from, look, w, h, whole, p.x + kRim, p.y + kRim, p.x + kSize - kRim, p.y + kSize - kRim);
    const auto worst = std::max_element(places.begin(), places.end(), [](const Place& a, const Place& b) { return a.shows < b.shows; });
    const Place p = *worst;
    places.erase(worst);
    if (p.shows <= 0) break;
    const auto now = [&](int u, int v) -> uint32_t& { return from[size_t((p.y + v) * whole + p.x + u)]; };
    struct Choice { float cost; int x, y; };
    std::vector<Choice> choices;
    for (int sy = std::max(0, p.y - kDrift); sy <= std::min(h - kSize, p.y + kDrift); sy += kStepY)
      for (int sx = 0; sx + kSize <= w; sx += kStepX) {
        float sum = 0;
        for (int v = 1; v < kSize; v += 3)
          for (int u = 1; u < kSize; u += 3)
            if (u < kRim || v < kRim || u >= kSize - kRim || v >= kSize - kRim)
              sum += unlike(look[now(u, v)], look[size_t((sy + v) * w + sx + u)]);
        choices.push_back({sum, sx, sy});
      }
    const size_t finalists = std::min(choices.size(), size_t(16));
    std::partial_sort(choices.begin(), choices.begin() + std::ptrdiff_t(finalists), choices.end(), [](const Choice& a, const Choice& b) {
      return a.cost != b.cost ? a.cost < b.cost : a.y != b.y ? a.y < b.y : a.x < b.x;
    });
    for (int v = 0; v < kSize; ++v)
      for (int u = 0; u < kSize; ++u) kept[size_t(v * kSize + u)] = now(u, v);
    const auto put = [&](const std::vector<uint32_t>& what) {
      for (int v = 0; v < kSize; ++v)
        for (int u = 0; u < kSize; ++u) now(u, v) = what[size_t(v * kSize + u)];
    };
    const auto shows = [&] { return how_joins_show(from, look, w, h, whole, p.x, p.y, p.x + kSize + 1, std::min(h, p.y + kSize + 1)); };
    const float before = shows();
    float least = before;
    for (size_t n = 0; n < finalists; ++n) {
      const Choice c = choices[n];
      std::vector<uint8_t> in(kept.size(), 1);
      for (int edge = 0; edge < 4; ++edge) {  // left, right, top, bottom; none at the picture's own top and bottom
        if ((edge == 2 && p.y == 0) || (edge == 3 && p.y + kSize == h)) continue;
        const auto place = [&](int along, int deep) {
          const int d = edge % 2 ? kSize - 1 - deep : deep;
          return edge < 2 ? along * kSize + d : d * kSize + along;
        };
        price.clear();
        for (int a = 0; a < kSize; ++a)
          for (int d = 0; d < kRim; ++d) {
            const int at = place(a, d);
            price.push_back(unlike(look[kept[size_t(at)]], look[size_t((c.y + at / kSize) * w + c.x + at % kSize)]));
          }
        cheapest(price, kRim, way);
        for (int a = 0; a < kSize; ++a)
          for (int d = 0; d < way[size_t(a)]; ++d) in[size_t(place(a, d))] = 0;
      }
      std::vector<uint32_t> tried = kept;
      for (size_t at = 0; at < tried.size(); ++at)
        if (in[at]) tried[at] = uint32_t((c.y + int(at) / kSize) * w + c.x + int(at) % kSize);
      put(tried);
      if (const float after = shows(); after < least) { least = after; best = tried; }
    }
    put(least < before ? best : kept);
  }
}

}  // namespace

WidePlan widen(const std::vector<uint32_t>& px, int w, int h, int extend, uint32_t behind) {
  WidePlan plan;
  plan.w = w;
  plan.h = h;
  plan.extend = extend;
  const std::vector<Colour> look = smoothed(px, w, h, behind);
  // The left side is the right side of the picture seen in a mirror.
  std::vector<Colour> mirror(look.size());
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x) mirror[size_t(y * w + x)] = look[size_t(y * w + w - 1 - x)];
  const int whole = w + extend + std::min(kBlockW, w);
  std::vector<uint32_t> right = beyond(look, w, h, extend), left = beyond(mirror, w, h, extend);
  mend(right, look, w, h, extend);
  mend(left, mirror, w, h, extend);
  plan.from.resize(size_t(plan.width() * h));
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < plan.width(); ++x) {
      const int at = x - extend;  // in the picture
      uint32_t& to = plan.from[size_t(y * plan.width() + x)];
      if (at >= w / 2) { to = right[size_t(y * whole + at)]; continue; }
      const uint32_t m = left[size_t(y * whole + w - 1 - at)];
      to = m / uint32_t(w) * uint32_t(w) + uint32_t(w) - 1 - m % uint32_t(w);
    }
  return plan;
}

namespace {
using PlanKey = std::tuple<uint64_t, int, int, int, uint32_t>;
PlanKey key_of(const StillPicture& p) {
  uint64_t h = 1469598103934665603ull;  // FNV-1a
  for (const uint32_t c : p.px) h = (h ^ c) * 1099511628211ull;
  return {h, p.w, p.h, p.extend, p.behind};
}
std::mutex g_plans_lock;  // held while one is made, so that none is made twice
std::map<PlanKey, std::shared_ptr<const WidePlan>> g_plans;

// The work done ahead; at the program's end it stops after the one in hand.
struct Ahead {
  std::atomic<bool> stop{false};
  std::future<void> work;
  ~Ahead() { stop = true; }
};
}  // namespace

std::shared_ptr<const WidePlan> wide_plan(const StillPicture& p) {
  const PlanKey key = key_of(p);
  const std::lock_guard<std::mutex> hold(g_plans_lock);
  std::shared_ptr<const WidePlan>& plan = g_plans[key];
  if (!plan) plan = std::make_shared<const WidePlan>(widen(p.px, p.w, p.h, p.extend, p.behind));
  return plan;
}

void plan_ahead(std::vector<StillPicture> pictures) {
  static Ahead ahead;
  if (pictures.empty()) return;
  if (ahead.work.valid()) {
    ahead.stop = true;
    ahead.work.wait();
    ahead.stop = false;
  }
  ahead.work = std::async(std::launch::async, [all = std::move(pictures)] {
    for (const StillPicture& p : all) {
      if (ahead.stop) return;
      wide_plan(p);
    }
  });
}

}  // namespace rq
