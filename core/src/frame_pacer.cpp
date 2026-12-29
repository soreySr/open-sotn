// Ticks for each picture; see frame_pacer.h.
#include "requiem/frame_pacer.h"

#include <algorithm>
#include <cmath>

namespace rq {
namespace {
constexpr double kShares[] = {2, 1, 0.5, 0.25};     // 30, 60, 120, 240 Hz
constexpr double kNear = 0.015, kStillNear = 0.03;  // to begin, and to stay
constexpr double kOut = 0.75;                       // ticks out before the clock steps in
constexpr double kForgets = 0.98;                   // what is less than that is let go bit by bit
}  // namespace

// The screen's rate from the last gaps: all of them together, counting how
// many pictures' time each took, so neither uneven moments nor a missed
// picture upset it.
void FramePacer::measure() {
  const size_t n = std::min(count_, kWindow);
  if (n < kEnough) return;
  double all = 0;
  for (size_t k = 0; k < n; ++k) all += gaps_[k];
  interval_ = all / double(n);
  double found = 0;
  for (const double share : kShares) {
    double pictures = 0;
    size_t single = 0;
    for (size_t k = 0; k < n; ++k) {
      const double took = std::max(1.0, std::round(gaps_[k] / share));
      pictures += took;
      single += took == 1.0;
    }
    const double off = std::abs(all / pictures / share - 1);
    if (single * 4 < n * 3 || off > (share == share_ ? kStillNear : kNear)) continue;
    found = share;
    interval_ = all / pictures;
    break;
  }
  if (found == share_) return;
  const double owed = phase_ + behind_;
  share_ = found;
  if (found > 0) {  // from here on even shares: what is owed goes into them
    phase_ = std::clamp(std::floor(owed / found) * found, 0.0, 1 - found);
    if (found >= 1) phase_ = 0;
    behind_ = 0;
  } else {
    phase_ = 0;
    behind_ = std::clamp(owed, 0.0, 1.0);
  }
}

int FramePacer::ticks(uint64_t now_ns) {
  if (!started_) {
    started_ = true;
    last_ = now_ns;
    return 0;
  }
  const double gap = std::min(double(now_ns - last_) / tick_ns_, double(kMostTicks));
  last_ = now_ns;
  gaps_[count_++ % kWindow] = gap;
  measure();
  int run = 0;
  if (share_ > 0) {
    phase_ += share_;
    behind_ += gap - share_;
    while (behind_ > kOut) { behind_ -= 1; phase_ += 1; }
    while (behind_ < -kOut && phase_ >= 1) { behind_ += 1; phase_ -= 1; }
    behind_ *= kForgets;
    run = int(phase_);
    phase_ -= run;
  } else {
    behind_ += gap;
    run = int(behind_);
    behind_ -= run;
  }
  return std::min(run, kMostTicks);
}

}  // namespace rq
