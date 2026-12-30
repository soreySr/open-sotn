// The view through the Outer Wall's spyglass has no line of dark dots in it:
// the two halves of a quad, and quads side by side, leave no pixel out where
// they meet and draw none twice along a quad's own middle. Without pictures.
#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include "../core/src/render.h"
#include "../core/src/render_quad.h"
#include "requiem/castle_mechanisms.h"
#include "requiem/framebuffer.h"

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

static int apart(uint32_t a, uint32_t b) {
  return std::max({std::abs(red(a) - red(b)), std::abs(green(a) - green(b)), std::abs(blue(a) - blue(b))});
}

// Pixels unlike both their neighbours in the row, which are alike: dots.
static int dots(const Framebuffer& fb) {
  int n = 0;
  for (int y = 0; y < fb.height(); ++y)
    for (int x = 1; x + 1 < fb.width(); ++x) {
      const uint32_t l = fb.get(x - 1, y), c = fb.get(x, y), r = fb.get(x + 1, y);
      n += apart(l, r) <= 4 && apart(l, c) > 4 && apart(r, c) > 4;
    }
  return n;
}

// The whole look: the eyepiece lighting up, the sea drawing near, the shutter.
static void test_the_view() {
  for (const int ox : {0, 37, 85}) {
    int worst = 0, seen = 0, lit = 0;
    const auto look = [&](int rim, int lens, int distance, int shut) {
      Mechanisms ms;
      ms.spyglass.phase = shut ? 3 : 2;
      ms.spyglass.rim = rim;
      ms.spyglass.lens = lens;
      ms.spyglass.distance = distance;
      ms.spyglass.shut = shut;
      ms.spyglass.clear = true;
      Framebuffer fb(256 + 2 * ox, 240);
      draw_spyglass_scene(fb, ms, ox);
      worst = std::max(worst, dots(fb));
      lit += (fb.get(ox + 0x80, 0x90) & 0xFFFFFF) != 0;
      ++seen;
    };
    for (int rim = 0; rim <= 0x30; rim += 4) look(rim, 0, 0xB80, 0);
    for (int lens = 0; lens <= 0x20; lens += 2) look(0x30, lens, 0xB80, 0);
    for (int d = 0xB80; d >= 0x378; d -= 8) look(0x30, 0x20, d, 0);
    for (int shut = 2; shut <= 0x40; shut += 2) look(0x30, 0x20, 0x378, shut);
    CHECK(worst == 0, "%d dots in one picture, its left edge at %d", worst, ox);
    CHECK(lit > seen / 2, "only %d of %d pictures show anything", lit, seen);
  }
}

// Four quads round one corner, at every sort of place and size: inside them
// nothing is left out, and one drawn alone covers each of its pixels once.
static void test_quads_meet() {
  int left_out = 0, twice = 0;
  for (int k = 0; k < 400; ++k) {
    const double x[3] = {3 + k % 7 / 3.0, 40 + k % 11 / 2.0, 90 - k % 13 / 7.0};
    const double y[3] = {2 + k % 5 / 3.0, 30 + k % 17 / 2.0, 80 - k % 19 / 9.0};
    Framebuffer fb(96, 96), one(96, 96);
    fb.clear(rgb(0, 0, 0));
    one.clear(rgb(0, 0, 0));
    for (int n = 0; n < 4; ++n) {
      Corner q[4];
      for (int c = 0; c < 4; ++c) q[c].x = x[n % 2 + (c & 1)], q[c].y = y[n / 2 + (c >> 1)];
      shade_quad(fb, nullptr, q, QUAD_OVER, rgb(200, 200, 200));
      if (n == 0) shade_quad(one, nullptr, q, QUAD_ADD, rgb(100, 100, 100));
    }
    for (int py = int(y[0]) + 1; py < int(y[2]); ++py)
      for (int px = int(x[0]) + 1; px < int(x[2]); ++px) left_out += red(fb.get(px, py)) == 0;
    for (int py = 0; py < 96; ++py)
      for (int px = 0; px < 96; ++px) twice += red(one.get(px, py)) > 110;
  }
  CHECK(left_out == 0, "%d pixels left out", left_out);
  CHECK(twice == 0, "%d pixels drawn twice", twice);
}

int main() {
  test_the_view();
  test_quads_meet();
  if (g_failures) return std::printf("%d failures\n", g_failures), 1;
  std::printf("spyglass tests pass\n");
  return 0;
}
