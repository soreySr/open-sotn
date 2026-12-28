// Checks of the normal castle's last small details, with made-up rooms,
// scripts and numbers: the view and the balloons in the talk after the
// Hippogryph.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "requiem/cutscene.h"
#include "requiem/framebuffer.h"
#include "requiem/game.h"
#include "requiem/game_tables.h"
#include "requiem/hip_meeting.h"
#include "requiem/hippogryph.h"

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

static int px(const Game& g) { return fx_floor(g.player().x); }
static void run(Game& g, int frames, uint16_t held = 0) {
  for (int k = 0; k < frames; ++k) g.step(InputFrame{held});
}
static GameTableBase* table(const char* id) {
  for (GameTableBase* t : game_tables())
    if (std::string(t->id()) == id) return t;
  std::printf("no table %s\n", id);
  std::exit(1);
}
// A hall `wide` by `high` tiles with a floor and ends, him on the floor at tile `at`.
static Room hall(int wide, int high, int at) {
  std::string text = "name t\n---\n";
  for (int y = 0; y < high; ++y) {
    std::string row(size_t(wide), y < high - 2 ? '.' : '#');
    row.front() = row.back() = '#';
    if (y == high - 3) row[size_t(at)] = 'P';
    text += row + "\n";
  }
  Room r;
  std::string err;
  CHECK(parse_room_text(text, r, err), "%s", err.c_str());
  return r;
}

// ---- the talk after the Hippogryph ----

static void test_hip_view() {
  using M = HipMeeting;
  const CutsceneData data;
  M m;
  uint32_t flags = 0;
  m.spawn(M::kGuideId, 0, 0);
  for (int k = 0; k < 50; ++k) m.update(100, true, 0, flags, false, data);
  CHECK(!m.hold && m.lead == M::kLeadAlone, "he is left alone while the prize lies there");
  int x = 200, last = m.lead, most = 0;
  for (int k = 0; k < 200 && m.guide_step < 2; ++k, x += 2) {
    m.update(x, false, 0, flags, false, data);
    if (x <= M::kLeadFromX) CHECK(m.lead == M::kLeadAlone, "nothing yet at %d", x);
    most = std::max(most, std::abs(m.lead - last));
    last = m.lead;
  }
  CHECK(m.stop_x == M::kStopX && most == 1 && m.lead > 64, "in his place, the view a pixel a frame behind (%d)", m.lead);
  for (int k = 0; k < 64; ++k) m.update(M::kStopX, false, 0, flags, false, data);
  CHECK(m.lead == 64 && m.hold, "it goes on until he stands at 64 (%d)", m.lead);
  flags |= M::F_RELEASE;
  int back = 0;
  while (m.guide && back < 500) {
    m.update(M::kStopX, false, 0, flags, false, data);
    if (m.guide) CHECK(m.hold && !m.pad, "held while it comes back");
    ++back;
  }
  CHECK(back == 65 && m.lead == M::kLeadAlone && !m.hold, "back in 64 frames, then he is let go (%d)", back);
}

static void test_balloons() {
  using M = HipMeeting;
  using Balloon = M::Balloon;
  const CutsceneData data;
  uint32_t flags = 0;
  M m;
  m.spawn(M::kMariaId, 0, 100);
  M alone = m;
  m.spawn(M::kBalloonId + M::Trevor, 0, 0);
  CHECK(!m.balloons[M::Richter].shown() && m.balloons[M::Trevor].shown(), "the one asked for");
  int frames = 0;
  std::vector<int> opened(Balloon::kPieces, -1), gone(Balloon::kPieces, -1);
  while (m.balloons[M::Trevor].shown() && frames < 1000) {
    m.update(0, false, 0, flags, false, data);
    alone.update(0, false, 0, flags, false, data);
    CHECK(m.hash() == alone.hash(), "nothing of it in the hash");
    ++frames;
    for (int n = 0; n < Balloon::kPieces; ++n) {
      const Balloon::Size s = m.balloons[M::Trevor].piece(n);
      const int full = n < 2 ? 4 : n == 2 ? 8 : 16, high = n == 3 ? 20 : full;
      CHECK(s.w >= 0 && s.w <= full && s.h <= high, "piece %d is %d x %d", n, s.w, s.h);
      if (s.w == full && s.h == high && opened[size_t(n)] < 0) opened[size_t(n)] = frames;
      if (!s.w && opened[size_t(n)] >= 0 && gone[size_t(n)] < 0) gone[size_t(n)] = frames;
    }
  }
  CHECK(frames == Balloon::kGone, "%d frames", frames);
  for (int n = 0; n < Balloon::kPieces; ++n)
    CHECK(opened[size_t(n)] == 8 * (n + 1) && gone[size_t(n)] == 224 + 8 * (4 - n), "piece %d open at %d, gone at %d", n, opened[size_t(n)], gone[size_t(n)]);
  m.spawn(M::kBalloonId, 0, 0);
  m.update(0, false, 0, flags, true, data);
  CHECK(!m.balloons[M::Richter].shown(), "skipped, it goes");
}

// The whole scene: the prize falls, he takes it, Maria comes and goes.
static void test_hip_scene() {
  CutsceneData d;
  const uint32_t script = 0x80181D5C, events = 0x80182000;
  std::vector<uint8_t> bytes = {12, 0x82, 0, 0, 0, 16, 0};
  for (uint8_t bit = 2; bit <= 13; ++bit) { bytes.push_back(17); bytes.push_back(bit); }
  bytes.push_back(18);
  bytes.push_back(0);
  d.segments.push_back({script, bytes});
  d.segments.push_back({events, {0, 1, 0, 1, 0x2B, 0, 0, 0, 0, 0, 1, 0, 2, 0x2C, 0x10, 0, 0x0B, 0,
                                 0, 1, 0, 3, 0x2D, 0, 0, 0, 0, 0xFF, 0xFF}});
  d.scripts.push_back(script);
  d.speakers.push_back({0x258, 0x1A1, {}});
  d.sweep.assign(72, 40);
  Room r = hall(32, 16, 4);
  r.id = "bo5_00";
  r.stage = "bo5";
  r.objects.push_back({"hippogryph", 490, 200, 0});  // (the boss, too far off to stir)
  GameTableBase* const places = table("bo5.balloon_places");
  std::vector<long long> at(places->ints(), 0);
  for (size_t k = 0; k < at.size(); k += 2) { at[k] = 40 + 20 * int(k % 8) / 2; at[k + 1] = 60; }
  Game g;
  g.set_view_width(ORIGINAL_SCREEN_W);
  g.set_cutscene("bo5", d);
  g.set_world({r}, 0);
  for (int k = 0; k < 600 && px(g) < 330; ++k) g.step(InputFrame{BTN_RIGHT});  // the boss is there, and hasn't seen him
  Enemy end = make_enemy(EnemyKind::Hippogryph, 40, 60);  // another at its very last moment
  end.step = 36;
  end.step_s = 8;
  end.hitbox_state = 0;
  g.add_entity(end);
  run(g, 5);
  CHECK(g.dialogue().active, "its prize is out and the script runs");
  int f = 0, least = 1000, drawn = 0;
  bool led = false, back = false, let_go = false;
  Framebuffer with(ORIGINAL_SCREEN_W, SCREEN_H), without(ORIGINAL_SCREEN_W, SCREEN_H);
  for (; f < 3000 && !let_go; ++f) {
    const bool guided = g.hip_meeting().guide && g.hip_meeting().guide_step > 0;
    g.step(InputFrame{uint16_t(guided ? BTN_RIGHT | BTN_JUMP : px(g) > 250 ? BTN_LEFT : 0)});
    led |= guided;
    let_go = led && !g.hip_meeting().guide;
    back |= g.hip_meeting().guide_step == 3;
    if (led) least = std::min(least, px(g) - g.camera_x());
    if (f % 20) continue;
    const uint64_t before = g.state_hash();
    places->set({});
    g.render(without);
    places->set(at);
    g.render(with);
    drawn += !std::equal(with.data(), with.data() + ORIGINAL_SCREEN_W * SCREEN_H, without.data());
    CHECK(g.state_hash() == before, "drawing leaves the scene alone");
  }
  CHECK(led && let_go && back, "led in and let go in %d frames", f);
  CHECK(least == 64 && px(g) - g.camera_x() == 128, "the view takes them both in, and comes back (%d, %d)", least, px(g) - g.camera_x());
  CHECK(drawn >= 5, "a balloon seen in %d pictures", drawn);
  CHECK(!g.hip_meeting().here && g.castle_flags().has(UpperFlag::MetMariaHip), "she is gone, and remembered");
  places->set({});
}

int main() {
  test_hip_view();
  test_balloons();
  test_hip_scene();
  if (g_failures) std::printf("%d failures\n", g_failures);
  else std::printf("all detail tests passed\n");
  return g_failures != 0;
}
