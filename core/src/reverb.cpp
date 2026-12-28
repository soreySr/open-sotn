#include "requiem/reverb.h"

#include <algorithm>
#include <cmath>

namespace rq {
namespace {

// Where each register is, in the chip's order. Right follows left.
enum Reg {
  APF_BACK = 0,      // two: how far each all-pass stage looks back
  DAMP = 2,          // how readily a wall takes up what reaches it
  COMB_GAIN = 3,     // four
  WALL = 7,          // how much a wall gives back
  APF_GAIN = 8,      // two
  SAME_TO = 10, COMB_1 = 12, COMB_2 = 14, SAME_FROM = 16,
  ACROSS_TO = 18, COMB_3 = 20, COMB_4 = 22, ACROSS_FROM = 24,
  APF_1 = 26, APF_2 = 28, INPUT = 30
};
constexpr int kCombs[] = {COMB_1, COMB_2, COMB_3, COMB_4};
constexpr int kStages[] = {APF_1, APF_2};
constexpr int kSamplesPerUnit = 4;      // 8 bytes
constexpr int kMostUnits = 0x3FFF;      // a quarter of the chip's whole memory of 512 KB
constexpr float kInaudible = 0.5f;      // half the output's smallest step

bool is_place(int reg) { return reg >= SAME_TO && reg < INPUT; }

// The chip's filter between its two rates, 39 taps: the middle one is a
// half, every other one from there is nothing, and these are the rest from
// the outside in, the same on both sides.
constexpr int kReach = 19;
constexpr float kFilter[] = {-1, 2, -10, 35, -103, 266, -616, 1332, -2960, 10246};
constexpr float kFilterOne = 32768.f;

float held(float v) { return std::clamp(v, -32768.f, 32767.f); }

}  // namespace

bool Reverb::usable(const ReverbRegisters& r) {
  if (!r[INPUT] && !r[INPUT + 1]) return false;
  if (!r[SAME_TO] || !r[SAME_TO + 1]) return false;
  for (int k = SAME_TO; k < INPUT; ++k)
    if (r[size_t(k)] > kMostUnits) return false;
  for (int stage = 0; stage < 2; ++stage)
    for (int side = 0; side < 2; ++side)
      if (r[size_t(kStages[stage] + side)] < r[size_t(APF_BACK + stage)]) return false;
  // At full strength a wall or a stage would ring for ever.
  return r[WALL] != 0x8000 && r[APF_GAIN] != 0x8000 && r[APF_GAIN + 1] != 0x8000;
}

void Reverb::set(const ReverbRegisters& r) {
  if (r == registers_) return;
  registers_ = r;
  memory_.clear();
  longest_ = 0;
  if (usable(r)) {
    for (int k = 0; k < 32; ++k) {
      volume_[size_t(k)] = float(int16_t(r[size_t(k)])) / 32768.f;
      place_[size_t(k)] = r[size_t(k)] * kSamplesPerUnit;
      if (is_place(k)) longest_ = std::max(longest_, place_[size_t(k)]);
    }
    size_t cells = 1;
    while (cells < size_t(longest_) + 2) cells *= 2;
    memory_.resize(cells);
  }
  silence();
}

void Reverb::silence() {
  std::fill(memory_.begin(), memory_.end(), 0.f);
  in_.fill({});
  out_.fill({});
  quiet_ = 0;
  awake_ = false;
}

// A wall: takes in the sound and what comes back from `from`, dulled by what
// it held a sample ago, at `to`.
float Reverb::reflect(float in, int from, int to) {
  const float before = cell(place_[size_t(to)] - 1);
  return held(before + (in + cell(place_[size_t(from)]) * volume_[WALL] - before) * volume_[DAMP]);
}

// One side's echo: the walls heard at four distances, then the two all-pass
// stages, which spread each arrival out.
float Reverb::gather(int side) {
  float sum = 0;
  for (int k = 0; k < 4; ++k) sum += cell(place_[size_t(kCombs[k] + side)]) * volume_[size_t(COMB_GAIN + k)];
  for (int k = 0; k < 2; ++k) {
    const float gain = volume_[size_t(APF_GAIN + k)];
    const int at = place_[size_t(kStages[k] + side)];
    const float old = cell(at - place_[size_t(APF_BACK + k)]);
    const float kept = held(sum - gain * old);
    cell(at) = kept;
    sum = kept * gain + old;
  }
  return held(sum);
}

Reverb::Frame Reverb::half_step(Frame in) {
  const float l = in.left * volume_[INPUT], r = in.right * volume_[INPUT + 1];
  // Each side's own wall, then the walls the sides send each other. All are
  // read before any is written.
  const float walls[4] = {reflect(l, SAME_FROM, SAME_TO), reflect(r, SAME_FROM + 1, SAME_TO + 1),
                          reflect(l, ACROSS_FROM + 1, ACROSS_TO), reflect(r, ACROSS_FROM, ACROSS_TO + 1)};
  for (int side = 0; side < 2; ++side) {
    cell(place_[size_t(SAME_TO + side)]) = walls[side];
    cell(place_[size_t(ACROSS_TO + side)]) = walls[2 + side];
  }
  const Frame out{gather(0), gather(1)};
  head_ = int(size_t(head_ + 1) & (memory_.size() - 1));
  return out;
}

Reverb::Frame Reverb::step(Frame in) {
  if (memory_.empty()) return {};
  const bool heard = std::abs(in.left) > kInaudible || std::abs(in.right) > kInaudible;
  if (heard) awake_ = true;
  if (!awake_) return {};

  const auto taken = [this](unsigned ago) -> const Frame& { return in_[(frame_ - ago) % kIn]; };
  in_[frame_ % kIn] = in;
  const unsigned half = frame_ / 2;
  const auto given = [this, half](unsigned ago) -> const Frame& { return out_[(half - ago) % kOut]; };
  Frame echo;
  if (frame_ % 2 == 0) {
    // Down to half the rate, through the echo.
    Frame low{taken(kReach).left * 0.5f, taken(kReach).right * 0.5f};
    for (unsigned k = 0; k < std::size(kFilter); ++k) {
      const Frame &a = taken(2 * k), &b = taken(2 * kReach - 2 * k);
      low.left += (a.left + b.left) * (kFilter[k] / kFilterOne);
      low.right += (a.right + b.right) * (kFilter[k] / kFilterOne);
    }
    out_[half % kOut] = half_step(low);
    // Back up: between two of its samples on these frames.
    for (unsigned k = 0; k < std::size(kFilter); ++k) {
      const Frame &a = given(k), &b = given(kReach - k);
      echo.left += (a.left + b.left) * (2 * kFilter[k] / kFilterOne);
      echo.right += (a.right + b.right) * (2 * kFilter[k] / kFilterOne);
    }
  } else {
    echo = given(kReach / 2);  // on one of them
  }
  ++frame_;

  const bool rings = std::abs(echo.left) > kInaudible || std::abs(echo.right) > kInaudible;
  quiet_ = heard || rings ? 0 : quiet_ + 1;
  if (quiet_ > 2 * (longest_ + kReach + kOut)) silence();  // nothing left anywhere in the memory
  return echo;
}

void EchoDepth::tick() {
  if (seeking_ > 0 && --seeking_ == 0) now_ = kept_;
  if (fading_ > 0 && --fading_ == 0) now_ = 0;
}

}  // namespace rq
