// The game on a second screen; see display_out.h.
#include "requiem/display_out.h"

#include <algorithm>
#include <cmath>

namespace rq {

DisplayOut::Step DisplayOut::next(const Seen& seen, uint64_t now_ns) {
  if (shown_ && seen.screen != shown_) {  // gone, or already another one
    shown_ = 0;
    asked_ = 0;
    return Step::Close;
  }
  if (shown_) return Step::None;
  if (seen.screen != asked_) {  // a new one, or none: start afresh
    asked_ = seen.screen;
    tries_ = 0;
    again_ = 0;
  }
  if (!seen.screen || !seen.ready || !seen.active || tries_ >= kTries || now_ns < again_) return Step::None;
  return Step::Open;
}

void DisplayOut::opened(bool ok, uint64_t now_ns) {
  if (ok) {
    shown_ = asked_;
    tries_ = 0;
  } else {
    ++tries_;
    again_ = now_ns + kBetweenTriesNs;
  }
}

TouchRect place_on_display(float w, float h, double shape, int rows) {
  if (w <= 0 || h <= 0 || shape <= 0 || rows <= 0) return {};
  float ph = h, pw = float(h * shape);
  if (pw > w) { pw = w; ph = float(w / shape); }
  const float pixel = ph / float(rows);
  if (w - pw < pixel * 2 && h - ph < pixel * 2) return {0, 0, w, h};  // (a pixel at each side at most)
  pw = std::round(pw);
  ph = std::round(ph);
  return {std::round((w - pw) / 2), std::round((h - ph) / 2), pw, ph};
}

TouchRect inside(float w, float h, const EdgeInsets& in) {
  const float l = std::clamp(in.left, 0.0f, w / 2), t = std::clamp(in.top, 0.0f, h / 2);
  const float r = std::clamp(in.right, 0.0f, w / 2), b = std::clamp(in.bottom, 0.0f, h / 2);
  return {l, t, w - l - r, h - t - b};
}

bool PhoneFace::operator==(const PhoneFace& o) const {
  return w == o.w && h == o.h && controls == o.controls && note == o.note && at.x == o.at.x && at.y == o.at.y &&
         at.w == o.at.w && at.h == o.at.h && pressed == o.pressed;
}

bool PhoneRedraw::wants(const PhoneFace& face, bool visible, uint64_t now_ns) {
  if (!visible) {
    last_.reset();
    return false;
  }
  if (last_ && *last_ == face && now_ns - at_ < kAtLeastNs) return false;
  last_ = face;
  at_ = now_ns;
  return true;
}

}  // namespace rq
