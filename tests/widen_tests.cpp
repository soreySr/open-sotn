// Checks of how a still background goes on beside itself in a wide picture
// (widen.h), on made-up clouds with a dither of their own: nothing but the
// picture's own pixels, its middle untouched, no strip of dithering unlike
// the rest, no join that stands out, the same clouds in a flash of lightning
// and in the dark, and no bare sides at any width.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <string>
#include <vector>

#include "requiem/framebuffer.h"
#include "requiem/game.h"
#include "requiem/widen.h"

using namespace rq;

static int g_failures = 0;
#define CHECK(cond, ...)                                          \
  do {                                                            \
    if (!(cond)) {                                                \
      ++g_failures;                                               \
      std::printf("FAIL %s:%d: %s  ", __FILE__, __LINE__, #cond); \
      std::printf(__VA_ARGS__);                                   \
      std::printf("\n");                                          \
    }                                                             \
  } while (0)

constexpr int kSize = 256;

// Clouds: smooth noise at four sizes, in eleven colours, dithered in checks
// of 4 x 4; where they are thinnest the sky shows through.
static std::vector<uint32_t> clouds(uint32_t seed) {
  std::mt19937 random(seed);
  const auto next = [&random] { return double(random()) / 4294967296.0; };
  std::vector<double> sum(kSize * kSize, 0);
  const struct { double much; int across, down; } kLayers[] = {{0.5, 96, 40}, {0.27, 40, 18}, {0.15, 18, 9}, {0.08, 8, 5}};
  for (const auto& l : kLayers) {
    const int gw = kSize / l.across + 3, gh = kSize / l.down + 3;
    std::vector<double> grid(size_t(gw * gh));
    for (double& g : grid) g = next();
    for (int y = 0; y < kSize; ++y)
      for (int x = 0; x < kSize; ++x) {
        const int gx = x / l.across, gy = y / l.down;
        const auto ease = [](double t) { return t * t * (3 - 2 * t); };
        const double u = ease(double(x % l.across) / l.across), v = ease(double(y % l.down) / l.down);
        const auto g = [&](int i, int j) { return grid[size_t((gy + j) * gw + gx + i)]; };
        sum[size_t(y * kSize + x)] += l.much * ((g(0, 0) * (1 - u) + g(1, 0) * u) * (1 - v) + (g(0, 1) * (1 - u) + g(1, 1) * u) * v);
      }
  }
  static constexpr int kChecks[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
  std::vector<uint32_t> px(kSize * kSize, 0);
  for (int y = 0; y < kSize; ++y)
    for (int x = 0; x < kSize; ++x) {
      const double f = std::clamp((sum[size_t(y * kSize + x)] - 0.3) * 2.2, 0.0, 1.0);
      if (f < 0.12) continue;
      const int n = std::min(10, int(f * 10 + (kChecks[(y & 3) * 4 + (x & 3)] + 0.5) / 16));
      px[size_t(y * kSize + x)] = rgb(uint8_t(8 + n * 13), uint8_t(8 + n * 12), uint8_t(40 + n * 17));
    }
  return px;
}

// Lone dots: solid with see-through on both sides, or the other way round,
// along a row. The clouds' own edges have few, a dithered fade many.
static double dots(const Framebuffer& fb, int x0, int x1, uint32_t sky) {
  int n = 0;
  for (int y = PLAY_TOP; y < PLAY_BOTTOM; ++y)
    for (int x = std::max(1, x0); x < std::min(fb.width() - 1, x1); ++x) {
      const bool a = fb.get(x - 1, y) == sky, b = fb.get(x, y) == sky, c = fb.get(x + 1, y) == sky;
      n += a == c && b != a;
    }
  return 1000.0 * n / ((x1 - x0) * (PLAY_BOTTOM - PLAY_TOP));
}

// How much the picture, its dither smoothed, changes from one 4 px square to
// the next along a row: the mean of the sharpest hundredth.
static double sharpest(const Framebuffer& fb, int x0, int x1) {
  std::vector<double> all;
  const auto square = [&](int x, int y) {
    double s = 0;
    for (int v = 0; v < 4; ++v) for (int u = 0; u < 4; ++u) s += green(fb.get(x + u, y + v));
    return s / 16;
  };
  for (int y = PLAY_TOP; y + 4 <= PLAY_BOTTOM; y += 4)
    for (int x = x0; x + 8 <= x1; ++x) all.push_back(std::abs(square(x, y) - square(x + 4, y)));
  std::sort(all.rbegin(), all.rend());
  const size_t n = std::max<size_t>(1, all.size() / 100);
  double s = 0;
  for (size_t k = 0; k < n; ++k) s += all[k];
  return s / double(n);
}

static void test_plan() {
  for (const uint32_t seed : {1u, 2u, 3u}) {
    const std::vector<uint32_t> px = clouds(seed);
    const WidePlan plan = widen(px, kSize, kSize, 192, rgb(16, 8, 56));
    CHECK(plan.width() == kSize + 384 && plan.from.size() == size_t(plan.width() * kSize), "its size");
    int moved = 0, bad = 0, off = 0;
    for (int y = 0; y < kSize; ++y)
      for (int x = 0; x < plan.width(); ++x) {
        const uint32_t from = plan.from[size_t(y * plan.width() + x)];
        const int at = x - 192;
        if (from >= px.size()) { ++bad; continue; }
        moved += at >= WidePlan::kReach && at < kSize - WidePlan::kReach && from != uint32_t(y * kSize + at);
        off += std::abs(int(from) / kSize - y) > 60;
      }
    CHECK(bad == 0, "every pixel is one of the picture's (%d aren't)", bad);
    CHECK(moved == 0, "its middle stays as it is (%d px moved)", moved);
    CHECK(off == 0, "nothing comes from far above or below (%d px)", off);
    CHECK(widen(px, kSize, kSize, 192, rgb(16, 8, 56)).from == plan.from, "the same each time");
  }
  // Pictures too small to cut up, or of other shapes, still give something.
  for (const auto& [w, h] : {std::pair{16, 16}, {64, 16}, {128, 256}, {256, 40}}) {
    const std::vector<uint32_t> px(size_t(w * h), rgb(1, 2, 3));
    const WidePlan plan = widen(px, w, h, 100, 0);
    CHECK(std::all_of(plan.from.begin(), plan.from.end(), [&](uint32_t f) { return f < px.size(); }), "%d x %d", w, h);
  }
}

// A room of nothing but clouds, over the night sky of the lightning.
struct Sky {
  Tileset tiles, lit;
  Room room;
  explicit Sky(const std::vector<uint32_t>& px, int wide = 4) {
    room.id = "sky_90";
    room.stage = "test";
    room.width = wide * 16;
    room.height = 16;
    room.codes.assign(size_t(room.width * 16), 0);
    room.fg.assign(room.codes.size(), 0);
    room.bg_width = room.bg_height = 16;
    room.lightning = true;
    for (int ty = 0; ty < 16; ++ty)
      for (int tx = 0; tx < 16; ++tx) {
        room.bg.push_back(uint16_t(room.bg.size() + 1));
        for (int y = 0; y < 16; ++y)
          for (int x = 0; x < 16; ++x) {
            const uint32_t c = px[size_t((ty * 16 + y) * kSize + tx * 16 + x)];
            tiles.pixels.push_back(c);
            lit.pixels.push_back(c ? rgb(255, green(c), 255) : 0);  // (the green says which it was)
          }
      }
    room.tiles = &tiles;
    room.lit_tiles = &lit;
  }
};

static Framebuffer shown(const Room& room, int w) {
  Framebuffer fb(w, SCREEN_H);
  draw_still_background(fb, room);
  return fb;
}

static void test_looks_the_same() {
  const uint32_t sky = rgb(0x10, 0x08, 0x38);
  for (const uint32_t seed : {1u, 2u, 3u, 4u}) {
    const Sky s(clouds(seed));
    for (const int w : {426, 522}) {
      const int edge = (w - kSize) / 2;
      const Framebuffer now = shown(s.room, w);
      set_old_widening(true);
      const Framebuffer before = shown(s.room, w);
      set_old_widening(false);
      const double own = dots(now, edge + 40, w - edge - 40, sky);
      const double sides = (dots(now, 0, edge + 40, sky) + dots(now, w - edge - 40, w, sky)) / 2;
      const double old = (dots(before, 0, edge + 40, sky) + dots(before, w - edge - 40, w, sky)) / 2;
      CHECK(sides < own + 6, "clouds %u, %d wide: dots %.1f in a thousand at the sides, %.1f in the middle (before: %.1f)", seed, w, sides, own, old);
      CHECK(old > own + 6, "clouds %u, %d wide: and the measure sees the old way's (%.1f)", seed, w, old);
      const double joins = std::max(sharpest(now, 0, edge + 40), sharpest(now, w - edge - 40, w)), middle = sharpest(now, edge + 40, w - edge - 40);
      CHECK(joins < middle * 1.6 + 4, "clouds %u, %d wide: no join stands out (%.1f, in the middle %.1f)", seed, w, joins, middle);
      if (std::getenv("WIDEN_LIST")) std::printf("%u %d: dots %.1f / %.1f before %.1f; sharpest %.1f / %.1f\n", seed, w, sides, own, old, joins, middle);
    }
  }
}

// In the game: no bare sides, whatever the width, and the same clouds in a
// flash of lightning.
static void test_in_the_room() {
  std::vector<uint32_t> px = clouds(5);
  for (uint32_t& c : px) if (!c) c = rgb(8, 8, 40);  // no sky shows through
  const Sky s(px);
  for (const int w : {ORIGINAL_SCREEN_W, 320, 426, 522, 640, 700, MAX_VIEW_W}) {
    Game g;
    g.set_view_width(w);
    g.set_debug_overlay(false);
    g.set_room(s.room);
    g.place_player(300, 120);
    Framebuffer fb, flash;
    int seen = 0;
    for (int f = 0; f < 40 && seen != 3; ++f) {
      g.step(InputFrame{0});
      Framebuffer now;
      g.render(now);
      const bool lit = red(now.get(w / 2, 100)) == 255;
      if (lit && !(seen & 2)) flash = now, seen |= 2;
      if (!lit && !(seen & 1)) fb = now, seen |= 1;
    }
    CHECK(seen == 3, "%d wide: ordinary and in a flash", w);
    if (seen != 3) continue;
    int bare = 0, other = 0;
    for (int y = PLAY_TOP; y < 60; ++y)
      for (int x = 0; x < w; ++x) {
        bare += fb.get(x, y) == rgb(0x10, 0x08, 0x38) || fb.get(x, y) == rgb(0, 0, 0);
        other += green(fb.get(x, y)) != green(flash.get(x, y));
      }
    CHECK(bare == 0, "%d wide: clouds all over (%d px bare)", w, bare);
    CHECK(other == 0, "%d wide: the same clouds in the flash (%d px differ)", w, other);
  }
  // At the original's width it is the original's picture.
  const Framebuffer plain = shown(s.room, ORIGINAL_SCREEN_W + 2);
  int differ = 0;
  for (int y = 0; y < SCREEN_H; ++y)
    for (int x = 41; x < 217; ++x) differ += plain.get(x, y) != px[size_t((y + 4) * kSize + x - 1)];
  CHECK(differ == 0, "its middle as it was (%d px differ)", differ);
}

static void test_ahead() {
  std::vector<Sky> skies;
  for (uint32_t k = 10; k < 13; ++k) skies.emplace_back(clouds(k));
  std::vector<Room> rooms;
  for (Sky& s : skies) { s.room.tiles = &s.tiles; rooms.push_back(s.room); }
  rooms.push_back(rooms[0]);
  prepare_backgrounds(rooms, 426);
  prepare_backgrounds(rooms, 426);  // (asked again meanwhile)
  const Framebuffer a = shown(rooms[1], 426);
  CHECK(red(a.get(5, 120)) || blue(a.get(5, 120)), "drawn while the rest is still being worked out");
}

int main() {
  test_plan();
  test_looks_the_same();
  test_in_the_room();
  test_ahead();
  if (g_failures) { std::printf("%d failures\n", g_failures); return 1; }
  std::printf("widen tests OK\n");
  return 0;
}
