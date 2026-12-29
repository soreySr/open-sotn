#pragma once
// The game on a second screen: a television or monitor joined to a phone or
// tablet by cable or AirPlay. The big screen shows the game in its own shape,
// the phone keeps the touch controls. What is decided here knows nothing of
// any system: when to open and close the picture out there, where it goes, and
// when the phone's own picture must be drawn again. The iOS app asks it
// (platform/sdl3/main.cpp, ios/external_display.h).
#include <cstdint>
#include <optional>
#include <vector>

#include "requiem/touch_controls.h"

namespace rq {

// Follows the big screen as it comes and goes, also while the app is away.
class DisplayOut {
 public:
  struct Seen {
    int screen = 0;       // the one joined now (0: none); every joining has a number of its own
    bool ready = false;   // a window can be opened on it
    bool active = true;   // the app is in front (nothing may be drawn, so nothing opened, behind)
  };
  enum class Step { None, Open, Close };
  static constexpr int kTries = 5;
  static constexpr uint64_t kBetweenTriesNs = 1'000'000'000;

  // What to do now. After Open, tell `opened` whether it worked: if not, it is
  // asked for again a second later, a few times. After Close the window must
  // go before anything more is drawn on it.
  Step next(const Seen& seen, uint64_t now_ns);
  void opened(bool ok, uint64_t now_ns);
  bool on() const { return shown_ != 0; }
  // Given up on the screen that is there: the system goes on mirroring.
  bool failed() const { return shown_ == 0 && tries_ >= kTries; }

 private:
  int shown_ = 0, asked_ = 0;
  int tries_ = 0;
  uint64_t again_ = 0;
};

// The picture's place on a screen of its own: as large as fits in its shape
// (width over height; `rows` high in its own pixels), in the middle. What is
// left over from rounding the picture's width to whole pixels, one of them at each
// side at most, is not left black: the picture then takes all of the screen.
TouchRect place_on_display(float w, float h, double shape, int rows);

// What a television hides at its edges, or a safe area keeps free, as the part
// of a `w` x `h` screen that is all there.
struct EdgeInsets { float left = 0, top = 0, right = 0, bottom = 0; };
TouchRect inside(float w, float h, const EdgeInsets& in);

// The phone's own picture while the game is on the big screen: the controls and
// a line of text, which seldom change. It is drawn only when they do. Drawing it
// with every picture would make the loop wait for two screens in turn, each with
// its own rate, and the game's pace would suffer.
struct PhoneFace {
  int w = 0, h = 0;
  int controls = -1;                // the pictures of the controls shown (-1: none)
  int note = 0;                     // which text
  TouchRect at;                     // where it is
  std::vector<uint32_t> pressed;    // the controls held, and how
  bool operator==(const PhoneFace& o) const;
};

class PhoneRedraw {
 public:
  static constexpr uint64_t kAtLeastNs = 1'000'000'000;  // now and then all the same
  // Whether to draw now (and it is taken as drawn). `visible`: the phone's
  // window can be drawn on; what is asked for while it can't is not forgotten.
  bool wants(const PhoneFace& face, bool visible, uint64_t now_ns);
  void force() { last_.reset(); }

 private:
  std::optional<PhoneFace> last_;
  uint64_t at_ = 0;
};

}  // namespace rq
