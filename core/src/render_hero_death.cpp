// How Alucard (and the Doppelganger, who dies as he does) is drawn once he
// has been struck down: tilted, his colours shifting, falling away a dot at
// a time; or, dead as a statue, breaking into pieces. Each takes him already
// drawn in his pose in the middle of a small picture of his own. Behaviour as
// the original's (sotn-decomp: src/dra/71830.c PlayerStepKill, 7E4BC.c
// EntityPlayerDissolves; US), written as our own.
#include <algorithm>
#include <cmath>

#include "render.h"
#include "requiem/trig.h"

namespace rq {
namespace {

constexpr int kInOrder = 139;  // undoes the order's step of 35 (35 * 139 = 1 mod 256)
constexpr int kAcross = 6;     // a statue breaks into 6 x 6 pieces

// The dots of each 16 x 16 square go in the same scattered order.
bool dot_gone(int x, int y, int dots) {
  const int dot = (y & 15) * 16 + ((x >> 1) & 7) * 2 + ((x & 1) ? 0 : 1);
  return ((dot * kInOrder) & 0xFF) < dots;
}

uint8_t lit(int channel, int light) { return uint8_t(std::min(255, channel * light / 128)); }
uint32_t added(uint32_t a, uint32_t b) {
  const auto sum = [](int x, int y) { return uint8_t(std::min(255, x + y)); };
  return rgb(sum(red(a), red(b)), sum(green(a), green(b)), sum(blue(a), blue(b)));
}

}  // namespace

void draw_struck_down(Framebuffer& fb, const Framebuffer& own, int sx, int sy, const StruckDown& how) {
  const int mid = own.width() / 2;
  const double cs = icos(how.turn) / 4096.0, sn = isin(how.turn) / 4096.0;
  for (int y = -mid; y < mid; ++y)
    for (int x = -mid; x < mid; ++x) {
      const int u = int(std::floor((x + 0.5) * cs + (y + 0.5) * sn)) + mid;
      const int v = int(std::floor(-(x + 0.5) * sn + (y + 0.5) * cs)) + mid;
      const uint32_t c = own.get(u, v);
      if (!(c >> 24) || dot_gone(u, v, how.dots_gone)) continue;
      const uint32_t now = rgb(lit(red(c), how.r), lit(green(c), how.g), lit(blue(c), how.b));
      fb.put(sx + x, sy + y, how.glows ? added(fb.get(sx + x, sy + y), now) : now);
    }
}

// The upper pieces come loose first, a beat at a time (every other frame as he
// dies, two in three as he breaks out). Each hangs a moment, even rises, then
// drops faster and faster, thinning out all the while.
void draw_crumbling(Framebuffer& fb, const Framebuffer& own, int sx, int sy, int beats) {
  const int size = own.width(), mid = size / 2;
  int x0 = size, x1 = -1, y0 = size, y1 = -1;
  for (int y = 0; y < size; ++y)
    for (int x = 0; x < size; ++x)
      if (own.get(x, y) >> 24) { x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y); }
  if (x1 < 0) return;
  const int w = x1 - x0 + 1, h = y1 - y0 + 1;
  for (int row = 0; row < kAcross; ++row)
    for (int col = 0; col < kAcross; ++col) {
      const int luck = (row * 7 + col * 11 + row * col * 5) & 3;
      const int loose = beats - (row * 2 + luck);
      if (loose > 32 - 2 * row) continue;  // fallen
      int drop = 0;
      for (int t = 1; t <= loose; ++t) drop += (std::min(t * 2, 56) - 8 + luck + 16) / 16 - 1;
      for (int y = y0 + h * row / kAcross; y < y0 + h * (row + 1) / kAcross; ++y)
        for (int x = x0 + w * col / kAcross; x < x0 + w * (col + 1) / kAcross; ++x) {
          const uint32_t c = own.get(x, y);
          if (c >> 24 && !dot_gone(x, y, beats * 6)) fb.put(sx + x - mid, sy + y - mid + drop, c);
        }
    }
}

}  // namespace rq
