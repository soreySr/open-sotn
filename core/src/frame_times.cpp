// Where each picture's time goes; see frame_times.h.
#include "requiem/frame_times.h"

#include <algorithm>
#include <cstdio>

namespace rq {
namespace {
constexpr const char* kNames[FrameTimes::PARTS] = {"GAME", "SOUND", "DRAW", "TOUCH", "SCREEN", "WAIT"};
constexpr double kTickMs = 1000.0 / 60;
constexpr double kAway = 3000;  // ms: longer than this the app was away, not slow
double ms_between(uint64_t a, uint64_t b) { return b > a ? double(b - a) / 1e6 : 0; }
}  // namespace

DrawTimes& draw_times() {
  static DrawTimes times;
  return times;
}

bool FrameTimes::slow_build() {
#if defined(__OPTIMIZE__) || (defined(_MSC_VER) && !defined(_DEBUG))
  return false;
#else
  return true;
#endif
}

double FrameTimes::Turn::work() const {
  double all = 0;
  for (int p = 0; p < WAIT; ++p) all += ms[size_t(p)];
  return all;
}

void FrameTimes::begin(uint64_t now_ns, int ticks) {
  if (!started_) {
    started_ = true;
    second_ = now_ns;
  } else {
    const double took = ms_between(began_, now_ns);
    if (ticks >= 2 && took > kTickMs * 1.25 && took < kAway) {  // the turn just over made this one late
      ++late_;
      slow_ = now_;
      slow_ms_ = took;
    }
    for (size_t p = 0; p < PARTS; ++p) sum_[p] += now_.ms[p];
    worst_ = std::max(worst_, now_.work());
    ++turns_;
    if (ms_between(second_, now_ns) >= 1000) {
      for (size_t p = 0; p < PARTS; ++p) mean_[p] = sum_[p] / std::max(1, drawn_);
      rate_ = int(drawn_ * 1000.0 / ms_between(second_, now_ns) + 0.5);
      worst_shown_ = worst_;
      sum_.fill(0);
      turns_ = drawn_ = 0;
      worst_ = 0;
      second_ = now_ns;
    }
  }
  began_ = marked_ = now_ns;
  now_ = Turn{};
  drawn_ += ticks > 0;
}

void FrameTimes::mark(Part part, uint64_t now_ns) {
  now_.ms[size_t(part)] += ms_between(marked_, now_ns);
  marked_ = now_ns;
  if (part == DRAW) now_.draw = draw_times();
}

void FrameTimes::at(const std::string& room, bool entered) {
  now_.room = room;
  std::replace(now_.room.begin(), now_.room.end(), '_', '-');  // (the font has no underscore)
  now_.entered |= entered;
}

std::vector<std::string> FrameTimes::lines() const {
  char b[200];
  std::vector<std::string> out;
  std::string line;
  std::snprintf(b, sizeof b, "%d FPS  WORST %.1f MS ", rate_, worst_shown_);
  line = b;
  for (int p = 0; p < WAIT; ++p) {
    std::snprintf(b, sizeof b, " %s %.1f", kNames[p], mean_[size_t(p)]);
    line += b;
  }
  if (slow_build()) line += "  SLOW BUILD";
  out.push_back(line);
  if (!late_) return out;
  const Turn& t = slow_;
  std::snprintf(b, sizeof b, "LATE %d  LAST %.0f MS %s%s: ", late_, slow_ms_, t.entered ? "ENTERING " : "IN ", t.room.c_str());
  line = b;
  if (t.work() < kTickMs * 0.75) {
    std::snprintf(b, sizeof b, "SCREEN OR SYSTEM (OUR WORK %.1f)", t.work());
    line += b;
  } else {
    const int most = int(std::max_element(t.ms.begin(), t.ms.begin() + WAIT) - t.ms.begin());
    std::snprintf(b, sizeof b, "%s %.1f", kNames[most], t.ms[size_t(most)]);
    line += b;
    if (most == DRAW) {
      std::snprintf(b, sizeof b, " (ROOM %.1f FIGURES %.1f)", t.draw.room, t.draw.figures);
      line += b;
    }
  }
  std::transform(line.begin(), line.end(), line.begin(), [](char c) { return char(c >= 'a' && c <= 'z' ? c - 32 : c); });
  out.push_back(line);
  return out;
}

}  // namespace rq
