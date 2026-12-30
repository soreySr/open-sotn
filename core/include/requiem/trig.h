#pragma once
// Integer trigonometry on a 4096-step circle, in the units the original uses
// for angles: isin/icos return -4096..4096, iatan2 returns 0..4095. The sine
// table is worked out at compile time, so nothing here uses floats at run
// time and results are the same on every machine.
#include <array>
#include <cstdint>

namespace rq {
namespace trig_detail {

// sin(x) by its series, for x in [0, pi/2] (compile time only).
constexpr double series_sin(double x) {
  double term = x, sum = x;
  for (int n = 1; n < 12; ++n) {
    term *= -x * x / double((2 * n) * (2 * n + 1));
    sum += term;
  }
  return sum;
}

constexpr std::array<int16_t, 1025> make_quarter() {
  std::array<int16_t, 1025> t{};
  for (int i = 0; i <= 1024; ++i) {
    const double v = series_sin(double(i) * 3.14159265358979323846 / 2048.0) * 4096.0;
    t[size_t(i)] = int16_t(v + 0.5);
  }
  return t;
}

inline constexpr std::array<int16_t, 1025> kQuarter = make_quarter();

}  // namespace trig_detail

constexpr int isin(int a) {
  a &= 0xFFF;
  if (a < 0x400) return trig_detail::kQuarter[size_t(a)];
  if (a < 0x800) return trig_detail::kQuarter[size_t(0x800 - a)];
  if (a < 0xC00) return -trig_detail::kQuarter[size_t(a - 0x800)];
  return -trig_detail::kQuarter[size_t(0x1000 - a)];
}
constexpr int icos(int a) { return isin(a + 0x400); }

// Angle of (x, y), 0..4095, measured from +x towards +y.
constexpr int iatan2(int y, int x) {
  if (x == 0 && y == 0) return 0;
  const int64_t ax = x < 0 ? -int64_t(x) : x, ay = y < 0 ? -int64_t(y) : y;
  const bool steep = ay > ax;
  const int64_t lo = steep ? ax : ay, hi = steep ? ay : ax;
  // Smallest angle t in 0..512 with tan(t) >= lo / hi.
  int a = 0, b = 512;
  while (a < b) {
    const int m = (a + b) / 2;
    if (int64_t(isin(m)) * hi >= int64_t(icos(m)) * lo) b = m; else a = m + 1;
  }
  int t = steep ? 0x400 - a : a;  // first quadrant
  if (x < 0) t = 0x800 - t;
  if (y < 0) t = 0x1000 - t;
  return t & 0xFFF;
}

// How far to turn from one heading to another, the short way round: -0x800
// to 0x7FF. (iatan2 counts from 0 to a full turn, the console's from half a
// turn back to half a turn on, so a plain difference can be the long way.)
constexpr int turn_between(int from, int to) { return ((to - from + 0x800) & 0xFFF) - 0x800; }

constexpr int64_t isqrt(int64_t v) {
  if (v <= 0) return 0;
  int64_t r = 0, bit = int64_t(1) << 62;
  while (bit > v) bit >>= 2;
  while (bit) {
    if (v >= r + bit) { v -= r + bit; r = (r >> 1) + bit; } else { r >>= 1; }
    bit >>= 2;
  }
  return r;
}

}  // namespace rq
