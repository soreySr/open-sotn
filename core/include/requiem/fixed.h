#pragma once
// 16.16 fixed-point math.
//
// The original game keeps positions and velocities as 32-bit fixed-point values
// (16 bits of whole pixels, 16 bits of fraction). Using the same representation,
// with no floats anywhere in the simulation, is what makes 1:1 movement and
// bit-exact replays possible on every platform and compiler.
#include <cstdint>

namespace rq {

using fx = int32_t;

constexpr int FX_SHIFT = 16;
constexpr fx  FX_ONE   = 1 << FX_SHIFT;

// Compile-time literal helper: FX(1.5) == 0x18000. Only use with constants.
consteval fx FX(double v) { return static_cast<fx>(v * 65536.0 + (v >= 0 ? 0.5 : -0.5)); }

constexpr fx  fx_from_int(int v) { return static_cast<fx>(v * FX_ONE); }
constexpr int fx_floor(fx v)     { return v >> FX_SHIFT; }  // arithmetic shift (defined in C++20)
constexpr int fx_ceil(fx v)      { return (v + FX_ONE - 1) >> FX_SHIFT; }
constexpr int fx_frac(fx v)      { return v & (FX_ONE - 1); }

constexpr fx fx_min(fx a, fx b) { return a < b ? a : b; }
constexpr fx fx_max(fx a, fx b) { return a > b ? a : b; }

}  // namespace rq
