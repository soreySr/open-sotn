// Checks of the second screen (display_out.h): when the window on it opens and
// closes as displays and the app come and go, that the picture fills it at
// every shape a television or monitor has, what its edges hide, and that the
// phone's own picture is drawn only when it changes.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>
#include <vector>

#include "requiem/display_out.h"
#include "requiem/frame_pacer.h"
#include "requiem/framebuffer.h"
#include "requiem/hud.h"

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

using Step = DisplayOut::Step;
constexpr uint64_t kMs = 1'000'000;

static void test_coming_and_going() {
  DisplayOut d;
  uint64_t t = 0;
  CHECK(d.next({0, false, true}, t) == Step::None && !d.on(), "none there");
  // It is there before a window can be opened on it.
  CHECK(d.next({1, false, true}, t += kMs) == Step::None, "not ready");
  CHECK(d.next({1, true, true}, t += kMs) == Step::Open, "ready");
  d.opened(true, t);
  CHECK(d.on(), "open");
  for (int k = 0; k < 100; ++k) CHECK(d.next({1, true, true}, t += kMs) == Step::None, "it stays");
  // The app goes to the back and returns: the window stays with its display.
  CHECK(d.next({1, true, false}, t += kMs) == Step::None && d.on(), "behind");
  CHECK(d.next({1, true, true}, t += kMs) == Step::None && d.on(), "in front again");
  // Taken away: closed at once, once.
  CHECK(d.next({0, false, true}, t += kMs) == Step::Close && !d.on(), "gone");
  CHECK(d.next({0, false, true}, t += kMs) == Step::None, "closed once");
  // And joined again.
  CHECK(d.next({2, true, true}, t += kMs) == Step::Open, "again");
  d.opened(true, t);
  // Another one straight after it, with no moment without: the old window
  // belongs to the old one.
  CHECK(d.next({3, true, true}, t += kMs) == Step::Close, "the old one's window goes");
  CHECK(d.next({3, true, true}, t += kMs) == Step::Open, "then the new one's opens");
}

static void test_joined_from_control_center() {
  // Mirroring is started in Control Center, over the game: the app is not in
  // front then, and nothing may be opened until it is.
  DisplayOut d;
  uint64_t t = 0;
  for (int k = 0; k < 200; ++k) CHECK(d.next({1, true, false}, t += 16 * kMs) == Step::None, "waits");
  CHECK(d.next({1, true, true}, t) == Step::Open, "in front");
  d.opened(true, t);
  // Taken away while the app is behind: closed all the same.
  CHECK(d.next({0, false, false}, t += kMs) == Step::Close, "closed behind");
}

static void test_a_window_that_fails() {
  DisplayOut d;
  uint64_t t = 5 * kMs;
  int asked = 0;
  for (int k = 0; k < 60 * 20; ++k, t += 16 * kMs)
    if (d.next({1, true, true}, t) == Step::Open) { ++asked; d.opened(false, t); }
  CHECK(asked == DisplayOut::kTries && d.failed() && !d.on(), "asked %d times", asked);
  CHECK(d.next({0, false, true}, t) == Step::None && !d.failed(), "nothing to close");
  CHECK(d.next({2, true, true}, t) == Step::Open, "the next display is tried afresh");
}

// The game's picture on displays of every kind, "fit to screen".
static void test_fills() {
  struct Screen { int w, h; };
  for (const Screen s : {Screen{1920, 1080}, {1280, 720}, {3840, 2160}, {2560, 1440}, {1920, 1200}, {1024, 768}, {720, 480},
                         {3440, 1440}, {5120, 1440}, {1366, 768}, {1360, 768}}) {
    // (The width Game::apply_shape chooses.)
    const int w = std::clamp(int(SCREEN_H * (double(s.w) / s.h) / 2 + 0.5) * 2, MIN_VIEW_W, MAX_VIEW_W);
    const TouchRect r = place_on_display(float(s.w), float(s.h), double(w) / SCREEN_H, SCREEN_H);
    CHECK(r.x == 0 && r.y == 0 && r.w == s.w && r.h == s.h, "%dx%d: %g,%g %gx%g", s.w, s.h, r.x, r.y, r.w, r.h);
  }
}

// A shape that was chosen in the options is kept, as large as it goes: at 1080
// rows the picture isn't cut down to four times its size.
static void test_keeps_a_chosen_shape() {
  const TouchRect r = place_on_display(1920, 1080, 4.0 / 3, SCREEN_H);
  CHECK(r.x == 240 && r.y == 0 && r.w == 1440 && r.h == 1080, "%g,%g %gx%g", r.x, r.y, r.w, r.h);
  const TouchRect tall = place_on_display(1080, 1920, 256.0 / SCREEN_H, SCREEN_H);
  CHECK(tall.x == 0 && tall.w == 1080 && tall.y > 0 && tall.y + tall.h < 1920, "%g,%g %gx%g", tall.x, tall.y, tall.w, tall.h);
  CHECK(place_on_display(0, 0, 1.7, SCREEN_H).w == 0, "no size yet");
}

static void test_hidden_edges() {
  const TouchRect all = inside(1920, 1080, {});
  CHECK(all.x == 0 && all.y == 0 && all.w == 1920 && all.h == 1080, "nothing hidden");
  const TouchRect seen = inside(1920, 1080, {48, 27, 48, 27});
  CHECK(seen.x == 48 && seen.y == 27 && seen.w == 1824 && seen.h == 1026, "%g,%g %gx%g", seen.x, seen.y, seen.w, seen.h);
  // The health display moves clear of them.
  const SafeMargins m = safe_margins({0, 0, 1920, 1080}, seen);
  CHECK(m.left == 11 && m.top == 6, "%d %d", m.left, m.top);
}

static PhoneFace face(int controls, std::vector<uint32_t> pressed = {}) {
  PhoneFace f;
  f.w = 2556;
  f.h = 1179;
  f.controls = controls;
  f.pressed = std::move(pressed);
  return f;
}

static void test_phone_drawn_when_it_changes() {
  PhoneRedraw p;
  uint64_t t = 0;
  int drawn = 0;
  auto turns = [&](const PhoneFace& f, int n, bool visible = true) {
    drawn = 0;
    for (int k = 0; k < n; ++k, t += 16 * kMs) drawn += p.wants(f, visible, t);
    return drawn;
  };
  CHECK(turns(face(1), 30) == 1, "%d", drawn);
  CHECK(turns(face(1, {0x20001}), 30) == 1, "a press: %d", drawn);
  CHECK(turns(face(1), 30) == 1, "let go: %d", drawn);
  CHECK(turns(face(-1), 30) == 1, "a gamepad: %d", drawn);
  CHECK(turns(face(-1), 600) >= 8 && drawn <= 11, "about once a second: %d", drawn);
  // Behind other apps nothing can be drawn, and it is owed on the return.
  CHECK(turns(face(2), 30, false) == 0, "%d", drawn);
  CHECK(turns(face(2), 30) == 1, "%d", drawn);
  p.force();
  CHECK(turns(face(2), 30) == 1, "%d", drawn);
}

// The loop waits for the big screen alone. With the phone's rate no longer in
// it, the ticks are even at the rates televisions have; and from 120 Hz on the
// phone to 60 on the television the count starts afresh.
static void test_pace() {
  for (const double hz : {59.94, 60.0, 30.0, 120.0}) {
    FramePacer pacer(60);
    double t = 1e9;
    int run = 0, uneven = 0, last = -1;
    const int each = hz < 45 ? 2 : 1;
    for (int k = 0; k < 6000; ++k) {
      t += 1e9 / hz + ((k * 7919) % 100 - 50) * 2e4;  // 1 ms early or late
      const int n = pacer.ticks(uint64_t(t));
      run += n;
      if (k > 100 && hz < 100 && n != each) ++uneven;
      if (k > 100 && hz > 100 && n == last) ++uneven;
      last = n;
    }
    CHECK(uneven <= 60, "%.2f Hz: %d uneven", hz, uneven);
    CHECK(std::abs(run - 6000 * 60.0 / hz) < 6000 * 0.02, "%.2f Hz: %d ticks", hz, run);
  }
}

int main() {
  test_coming_and_going();
  test_joined_from_control_center();
  test_a_window_that_fails();
  test_fills();
  test_keeps_a_chosen_shape();
  test_hidden_edges();
  test_phone_drawn_when_it_changes();
  test_pace();
  if (g_failures) std::printf("%d failed\n", g_failures);
  else std::printf("display out: all passed\n");
  return g_failures ? 1 : 0;
}
