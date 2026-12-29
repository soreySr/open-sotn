// Checks of the camera (game_camera.cpp): what keeps up with him, the locks
// and how the view pans to their areas, the way out of the Castle Keep's
// lower corridor, Death's hall, the wider picture and the shakes. The rooms
// and the locks' numbers are made up for the tests.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "requiem/framebuffer.h"
#include "requiem/game.h"
#include "requiem/game_tables.h"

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

static int px(fx v) { return fx_floor(v); }

static void table(const char* id, const std::vector<long long>& v) {
  for (GameTableBase* t : game_tables())
    if (std::string(t->id()) == id) {
      std::vector<long long> all = v;
      all.resize(t->ints(), 0);
      CHECK(t->set(all), "%s takes %zu numbers", id, t->ints());
      return;
    }
  CHECK(false, "no table %s", id);
}

static Room hollow(const char* stage, int w, int h) {
  Room r;
  r.stage = stage;
  r.id = std::string(stage) + "_90";
  r.width = w * 16;
  r.height = h * 16;
  r.codes.assign(size_t(r.width * r.height), 0);
  return r;
}

static Room::Object object(const char* name, int x, int y, int params) {
  Room::Object o;
  o.name = name;
  o.x = x;
  o.y = y;
  o.params = params;
  return o;
}

// He rises 10 px a frame: on foot the view falls behind, as the wolf it stays.
static void test_keeps_up() {
  for (const bool wolf : {false, true}) {
    Game g;
    g.set_room(hollow("test", 2, 8));
    int worst = -999;
    for (int y = 1800; y > 400; y -= 10) {
      g.place_player(128, y);
      if (wolf) { g.mutable_player().state = PlayerState::Wolf; g.mutable_player().sub = sub::WOLF_FALL; }
      g.step(InputFrame{0});
      worst = std::max(worst, g.camera_y() - px(g.player().y));
    }
    if (wolf) CHECK(worst < -100, "the wolf stays in the picture (%d)", worst);
    else CHECK(worst > 0, "on foot he outruns the view (%d)", worst);
  }
}

// The Outer Wall's lift gathers speed all the way up its shaft.
static void test_lift() {
  table("no1.lift_floors", {1900, 1200, 300, 0});
  table("no1.lift_shut", {2, 0x41, 0});
  table("no1.lift_open", {2, 0x40, 0});
  Room r = hollow("no1", 1, 8);
  for (int x = 0; x < 16; ++x) r.codes[size_t(120 * 16 + x)] = 1;
  r.objects.push_back(object("ow_lift", 128, 1900, 0));
  Game g;
  g.set_room(r);
  bool here = false;
  for (const Mechanism& m : g.mechanisms().list) here |= m.kind == Mechanism::Kind::OwLift;
  if (!here) {
    g.place_player(128, 1890);
    for (int i = 0; i < 5; ++i) g.step(InputFrame{0});
    for (const Mechanism& m : g.mechanisms().list) here |= m.kind == Mechanism::Kind::OwLift;
  }
  CHECK(here, "the lift is there");
  const auto cage = [&]() -> const Mechanism* {
    for (const Mechanism& m : g.mechanisms().list)
      if (m.kind == Mechanism::Kind::OwLift) return &m;
    return nullptr;
  };
  bool rode = false;
  int fastest = 0;
  for (int trip = 0; trip < 2; ++trip) {
    for (int f = 0; f < 900; ++f) {
      const Mechanism* c = cage();
      if (!c) break;
      if (c->step == 2) {
        if (f > 60 && rode) break;
        g.mutable_player().x = c->x;
      }
      const int before = px(c->y);
      g.step(InputFrame{uint16_t(c->step == 2 && f % 40 == 39 ? BTN_UP : 0)});
      c = cage();
      if (!c) break;
      if (c->step == 4) {
        rode = true;
        fastest = std::max(fastest, before - px(c->y));
        const int across = px(g.player().y) - g.camera_y();
        CHECK(across >= 0 && across < 240, "he stays in the picture as the lift runs (%d at %d)", across, px(g.player().y));
        if (across < 0) return;
      }
    }
  }
  CHECK(rode && fastest > 4, "it ran, faster than the view follows by itself (%d)", fastest);
}

// A lock between a one-screen passage and a tall hall: the view pans.
static void test_lock_pans() {
  table("camera_lock.nz1_heights", {32, 32, 0, 0});
  table("camera_lock.nz1_bounds", {0, 0, 1024, 512, 0, 0, 1024, 256, 0, 0, 512, 256, 512, 0, 1024, 512});
  Room r = hollow("nz1", 4, 2);
  r.objects.push_back(object("lock_camera", 400, 200, 0));
  Game g;
  g.set_room(r);
  g.set_view_width(ORIGINAL_SCREEN_W);
  for (int i = 0; i < 60; ++i) { g.place_player(500, 200); g.step(InputFrame{0}); }
  CHECK(g.camera_y() == 64, "level with him in the hall (%d)", g.camera_y());
  int last = g.camera_y(), jump = 0, frames = 0;
  for (int x = 420; x > 300; x -= 2) {
    g.place_player(x, 200);
    g.step(InputFrame{0});
    if (g.camera_y() != last) ++frames;
    jump = std::max(jump, std::abs(g.camera_y() - last));
    last = g.camera_y();
  }
  CHECK(last == 4, "at the passage's own height in the end (%d)", last);
  CHECK(frames > 8 && jump <= 64 - 4 - 2 * 14, "and it gets there by panning (%d frames, %d px at most)", frames, jump);
  // Coming in beside a lock: already in place in the first picture.
  Game in;
  Room at = r;
  at.spawn_tx = 24;
  at.spawn_ty = 12;
  in.set_room(at);
  const int first = in.camera_y();
  in.step(InputFrame{0});
  CHECK(std::abs(in.camera_y() - first) <= 4 && first <= 8, "no jump on the first frame (%d, %d)", first, in.camera_y());
}

// The Castle Keep: up through the hole in the lower corridor's ceiling, with
// the lock holding the view down there.
static void test_keep_stairway(bool room_above) {
  table("camera_lock.top_heights", {32, 64, 32, 32, 64});
  table("camera_lock.top_flat", {0, 1, 0, 0, 1});
  std::vector<long long> b;
  for (int k = 0; k < 10; ++k) { const long long low[4] = {0, 0x2FB, 0x800, 0x3FB}; b.insert(b.end(), low, low + 4); }
  table("camera_lock.top_bounds", b);
  Room r = hollow("top", 8, 4);
  r.id = "top_90";
  r.has_map = true;
  r.map_x = r.map_y = 10;
  r.objects.push_back(object("secret_stairs_drop", 0x590, 0x310, 0));
  r.objects.push_back(object("lock_camera", 0x590, 0x350, 1));
  std::vector<Room> world{r};
  if (room_above) {
    Room up = hollow("top", 1, 1);
    up.id = "top_91";
    up.has_map = true;
    up.map_x = 15;
    up.map_y = 12;
    world.push_back(up);
  }
  Game g;
  g.set_world(world, 0);
  CastleFlags f;
  f.set(UpperFlag::KeepStairs);
  g.set_castle_flags(f);
  for (int i = 0; i < 30; ++i) { g.place_player(0x590, 0x350); g.step(InputFrame{0}); }
  CHECK(g.camera_area()[1] == 0x2FB, "the lock holds the view to the corridor (%d)", g.camera_area()[1]);
  const uint32_t changes = g.room_changes();
  int y = 0x350;
  for (; y > 0x240 && g.room_changes() == changes; y -= 4) { g.place_player(0x590, y); g.step(InputFrame{0}); }
  for (int i = 0; i < 30; ++i) g.step(InputFrame{0});
  CHECK(g.room_changes() == changes + 1, "he climbs out once");
  if (room_above) CHECK(g.room().id == "top_91", "into the room above (%s)", g.room().id.c_str());
  else CHECK(g.camera_area()[1] == 0, "and the view is free again (%d)", g.camera_area()[1]);
}

// A picture wider than the original's stops at a lock's edge too.
static void test_wide_picture_keeps_to_area() {
  std::vector<long long> b;
  for (int k = 0; k < 16; ++k) { const long long far[4] = {0x400, 0, 0x800, 0x100}; b.insert(b.end(), far, far + 4); }
  table("camera_lock.lib_bounds", b);
  table("camera_lock.lib_heights", {32, 32, 32, 32, 32, 32, 80, 32});
  Room r = hollow("lib", 8, 1);
  r.objects.push_back(object("lock_camera", 0x420, 128, 0));
  Game g;
  g.set_room(r);
  g.set_view_width(426);
  for (int i = 0; i < 40; ++i) { g.place_player(0x420, 128); g.step(InputFrame{0}); }
  CHECK(g.view_x() == 0x400, "nothing left of the area shows (%d)", g.view_x());
}

static void test_shake() {
  const auto frames = [](CameraShake::Kind k) {
    CameraShake s;
    s.start(k);
    std::vector<int> v;
    for (int i = 0; i < 40; ++i) { s.step(); v.push_back(k == CameraShake::Sideways ? s.dx() : s.dy()); }
    while (!v.empty() && !v.back()) v.pop_back();
    return v;
  };
  const std::vector<int> small = frames(CameraShake::Small);
  CHECK(small.size() == 5 && small[0] == 3 && small[1] == -3 && small[4] == 1, "a small one: five frames, dying away");
  CHECK(frames(CameraShake::Medium).size() == 11 && frames(CameraShake::Sideways).size() == 11, "a middling one: eleven");
  const std::vector<int> heavy = frames(CameraShake::Heavy);
  CHECK(heavy.size() == 23 && heavy[0] == 6, "a heavy one: twenty-three, from 6 px");
}

// Above and below what the original shows of a room there is black, in every
// room and picture shape; next to it the room itself.
static void test_bars() {
  for (const int w : {ORIGINAL_SCREEN_W, 320, 426, 520, 560})
    for (const int screens : {1, 3}) {
      Room r = hollow("test", 4, screens);
      std::fill(r.codes.begin(), r.codes.end(), uint8_t(3));  // rock all over
      for (int y = 6; y < 10; ++y)
        for (int x = 28; x < 36; ++x) r.codes[size_t(y * r.width + x)] = 0;  // but where he stands
      Game g;
      g.set_view_width(w);
      g.set_debug_overlay(false);
      g.set_room(r);
      g.place_player(512, 120);
      Framebuffer fb;
      for (int k = 0; k < 3; ++k) g.step(InputFrame{0});
      g.render(fb);
      int lit = 0, dark = 0;
      const uint32_t black = rgb(0, 0, 0);
      for (int x = 0; x < fb.width(); ++x) {
        for (int y = 0; y < PLAY_TOP; ++y) lit += fb.get(x, y) != black;
        for (int y = PLAY_BOTTOM; y < fb.height(); ++y) lit += fb.get(x, y) != black;
        dark += fb.get(x, PLAY_TOP) == black && fb.get(x, PLAY_TOP + 1) == black;
        dark += fb.get(x, PLAY_BOTTOM - 1) == black && fb.get(x, PLAY_BOTTOM - 2) == black;
      }
      CHECK(fb.width() == w && lit == 0, "%d wide, %d high: black above and below (%d px aren't)", w, screens, lit);
      CHECK(dark < w / 4, "%d wide, %d high: and the room right up to it (%d px black)", w, screens, dark);
    }
}

int main() {
  test_bars();
  test_keeps_up();
  test_lift();
  test_lock_pans();
  test_keep_stairway(true);
  test_keep_stairway(false);
  test_wide_picture_keeps_to_area();
  test_shake();
  if (g_failures) { std::printf("%d camera checks failed\n", g_failures); return 1; }
  std::puts("camera checks passed");
  return 0;
}
