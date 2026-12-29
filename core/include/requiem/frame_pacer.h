#pragma once
// How many ticks of the game to run for each picture the screen shows.
//
// The game runs at 60 ticks a second, the screen shows pictures at its own
// rate, and the moments a program sees between them are never quite even. Run
// by the clock alone, a 60 Hz screen's pictures get one tick each until the
// clock sits near the edge of a tick: then a hair's breadth decides, one
// picture gets none and the next one two, and the game jerks for no reason to
// be seen. So where the screen's rate goes with the game's (30, 60, 120 or
// 240 Hz, within 1.5%), every picture gets its even share, and the clock only
// steps in once it is three quarters of a tick out: a picture was missed. At
// any other rate the clock decides, as before.
#include <array>
#include <cstddef>
#include <cstdint>

namespace rq {

class FramePacer {
 public:
  explicit FramePacer(int ticks_per_second = 60) : tick_ns_(1e9 / ticks_per_second) {}
  static constexpr int kMostTicks = 5;  // after a longer stall the rest is let go
  // A picture is about to be made at this time: how many ticks to run first.
  int ticks(uint64_t now_ns);
  // Whether the screen's rate goes with the game's, and the time between its
  // pictures as measured, in ticks (0: not known yet).
  bool even() const { return share_ > 0; }
  double interval() const { return interval_; }

 private:
  static constexpr size_t kWindow = 32, kEnough = 8;
  double tick_ns_;
  uint64_t last_ = 0;
  bool started_ = false;
  std::array<double, kWindow> gaps_{};  // the last pictures' gaps, in ticks
  size_t count_ = 0;
  double share_ = 0;     // ticks a picture (0: by the clock)
  double phase_ = 0;     // of a tick handed out so far
  double behind_ = 0.5;  // ticks the clock is ahead of what was run (by the clock: all of it)
  double interval_ = 0;
  void measure();
};

}  // namespace rq
