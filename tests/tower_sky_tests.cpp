// Checks of the open sky round the Royal Chapel's towers: its clouds reach
// every edge of a picture of any width, in dots no larger at its top than
// they are lower down, and the strip of stonework that hangs beside the tall
// tower is gone. Rooms, pictures and planes are made up.
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>
#include <vector>

#include "requiem/framebuffer.h"
#include "requiem/game.h"
#include "requiem/game_tables.h"
#include "requiem/loose_stones.h"

using namespace rq;
namespace fs = std::filesystem;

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

static const uint32_t kSky = rgb(0x30, 0x28, 0x40);
static const int kWidths[] = {ORIGINAL_SCREEN_W, 300, 342, 426, 522, 760, MAX_VIEW_W};

static void set_table(const char* id, const std::vector<long long>& v) {
  for (GameTableBase* t : game_tables())
    if (std::string(t->id()) == id) {
      CHECK(t->set(v), "%s holds %zu", id, t->ints());
      return;
    }
  CHECK(false, "no table %s", id);
}

// Cloud pictures 62 x 29, `inked` dots white, and the colours they need.
static fs::path pictures(const std::function<bool(int, int)>& inked) {
  const fs::path dir = fs::temp_directory_path() / "requiem_tower_sky_test";
  fs::remove_all(dir);
  fs::create_directories(dir);
  const auto u16 = [](std::ofstream& f, int v) { f.put(char(v & 0xFF)).put(char(v >> 8 & 0xFF)); };
  for (const auto& [name, count] : {std::pair{"dai_sky_clouds", 6}, std::pair{"dai_ovl1", 1}}) {
    std::ofstream f(dir / (std::string(name) + ".isprites"), std::ios::binary);
    f.write("RQIX", 4);
    u16(f, 1 + count), u16(f, 0), u16(f, 0);
    for (int n = 0; n < count; ++n) {
      u16(f, 1);
      for (const int v : {0, 0, 62, 29, 0}) u16(f, v);
      for (int y = 0; y < 29; ++y)
        for (int x = 0; x < 62; ++x) f.put(char(inked(x, y)));
    }
  }
  std::ofstream f(dir / "dai.palettes", std::ios::binary);
  f.write("RQPL", 4);
  u16(f, 1), u16(f, 0), u16(f, 0xC0), u16(f, 0), u16(f, 0x7FFF);
  for (int k = 0; k < 14; ++k) u16(f, 0);
  return dir;
}

// Three planes with a cloud in every cell; only the first two overhead, or
// only the one below.
static void set_planes(bool over, bool under) {
  std::vector<long long> grids(192, 0);
  for (int k = 0; k < 192; ++k) grids[size_t(k)] = (k < 128 ? over : under) ? 1 + k % 6 : 0;
  set_table("chapel.cloud_grids", grids);
  set_table("chapel.cloud_planes", {0, 0, -264, 0x1C, 0, 0, -264, 0x1C, 0, 0, 264, 0x18});
}

static Tileset& tiles() {
  static Tileset t = [] {
    Tileset s;
    s.pixels.assign(256, rgb(200, 0, 0));       // 1 stone
    s.pixels.insert(s.pixels.end(), 256, 0);    // 2 a tile with nothing on it
    return s;
  }();
  return t;
}

// 48 x 32 tiles of open air over a floor.
static Room open_room() {
  Room r;
  r.stage = "dai";
  r.id = "dai_90";
  r.width = 48, r.height = 32;
  r.codes.assign(size_t(r.width * r.height), 0);
  std::fill(r.codes.end() - 2 * r.width, r.codes.end(), uint8_t(col::BLOCK));
  r.tiles = &tiles();
  r.fg.assign(r.codes.size(), 0);
  r.objects.push_back({"clouds", 300, 60, 0});
  return r;
}

struct View {
  Game g;
  Framebuffer fb;
  View(const Room& r, int width, const std::string& sprites, int x) {
    std::string err;
    if (!sprites.empty()) CHECK(g.load_sprite_sets(sprites, err), "%s", err.c_str());
    g.set_view_width(width);
    g.set_debug_overlay(false);
    g.set_room(r);
    g.place_player(x, 300);
    g.step(InputFrame{0});
  }
  void draw() { g.render(fb); }
  bool sky(int x, int y) const { return (fb.get(x, y) & 0xFFFFFF) == (kSky & 0xFFFFFF); }
};

// Clouds without a hole in them leave no sky up to the horizon's haze. The
// planes roll 5 and 3 a frame, so 64 looks 7 frames apart pass every place.
static void test_edges() {
  const std::string dir = pictures([](int, int) { return true; }).string();
  for (const bool over : {true, false}) {
    set_planes(over, !over);
    for (const int width : kWidths) {
      View v(open_room(), width, dir, 300);
      int bare = 0, first_x = -1, first_y = -1;
      for (int look = 0; look < 64; ++look) {
        for (int k = 0; k < 7; ++k) v.g.step(InputFrame{0});
        v.draw();
        // (Clear of the bars, the health corner and him, at the middle.)
        for (int y = over ? 0 : 195; y < (over ? 126 : 212); ++y)
          for (int x = 0; x < width; ++x) {
            if (over ? x < 110 && y < 40 : std::abs(x - width / 2) < 40) continue;
            if (!v.sky(x, y)) continue;
            if (!bare++) first_x = x, first_y = y;
          }
      }
      CHECK(bare == 0, "%d wide, %s: %d dots of bare sky, the first at %d,%d", width, over ? "overhead" : "below", bare, first_x, first_y);
    }
  }
}

// How large a cloud's dots are where it is nearest: striped pictures, and the
// longest run.
static void test_dots() {
  set_planes(true, false);
  for (const bool upright : {true, false}) {
    const std::string dir = pictures([&](int x, int y) { return (upright ? x : y) % 2 == 1; }).string();
    // One plane alone, or the other would fill its stripes.
    std::vector<long long> one(192, 0);
    std::fill(one.begin(), one.begin() + 64, 1);
    set_table("chapel.cloud_grids", one);
    View v(open_room(), 342, dir, 300);
    int longest = 0;
    for (int look = 0; look < 32; ++look) {
      for (int k = 0; k < 7; ++k) v.g.step(InputFrame{0});
      v.draw();
      const int lines = upright ? 60 : 342, dots = upright ? 342 : 60;
      for (int a = 0; a < lines; ++a)
        for (int b = 0, run = 0; b < dots; ++b) {
          const int x = upright ? b : a, y = upright ? a : b;
          run = (x < 110 && y < 40) || v.sky(x, y) ? 0 : run + 1;
          longest = std::max(longest, run);
        }
    }
    CHECK(longest >= 2 && longest <= 4, "a dot is at most 4 px %s, not %d", upright ? "across" : "high", longest);
  }
}

// A wider picture shows the original's screen in its middle.
static void test_middle() {
  const std::string dir = pictures([](int x, int y) { return (x * 7 + y * 5) % 11 < 5; }).string();
  set_planes(true, true);
  View narrow(open_room(), ORIGINAL_SCREEN_W, dir, 384), wide(open_room(), 342, dir, 384);
  narrow.draw(), wide.draw();
  int other = 0;
  for (int y = 50; y < 210; ++y)
    for (int x = 0; x < ORIGINAL_SCREEN_W; ++x) other += narrow.fb.get(x, y) != wide.fb.get(x + 43, y);
  CHECK(other == 0, "%d dots differ", other);
}

static void block(Room& r, int x0, int x1, int y0, int y1) {
  for (int y = y0; y <= y1; ++y)
    for (int x = x0; x <= x1; ++x) r.fg[size_t(y * r.width + x)] = 1;
}

static void test_strip() {
  Room r = open_room();
  r.objects.push_back({"tower_exit", 128, 400, 0});
  block(r, 8, 23, 0, 31);   // the tower
  block(r, 30, 31, 8, 26);  // the strip
  Room bare = open_room();
  bare.objects = r.objects;
  block(bare, 8, 23, 0, 31);
  // Round the strip, tiles that show nothing: they join it to nothing.
  for (int y = 0; y < 32; ++y)
    for (int x = 24; x < 48; ++x)
      if (uint16_t& t = r.fg[size_t(y * 48 + x)]; !t) t = 2;
  r.codes[size_t(20 * 48 + 30)] = uint8_t(col::BLOCK);
  const std::vector<uint8_t> codes = r.codes;

  // In play: he stands by the tower's right wall, as in the owner's video.
  for (const int width : kWidths) {
    View v(r, width, "", 360);
    v.draw();
    int stone = 0, tower = 0;
    for (int x = 0; x < width; ++x) {
      const int room_x = v.g.view_x() + x;
      const bool red_dot = red(v.fb.get(x, 100)) == 200;
      if (room_x >= 24 * 16) stone += red_dot;
      else if (room_x >= 8 * 16) tower += red_dot;
    }
    CHECK(stone == 0 && tower > 100, "%d wide: %d dots of the strip, %d of the tower", width, stone, tower);
  }

  Room now = r;
  CHECK(clear_loose_stones(now) == 2 * 19, "the strip's tiles go");
  CHECK(now.codes == codes, "and nothing he can touch");
  for (int y = 0; y < 32; ++y)
    for (int x = 0; x < 24; ++x) CHECK(now.fg[size_t(y * 48 + x)] == bare.fg[size_t(y * 48 + x)], "the tower stays (%d, %d)", x, y);
  CHECK(clear_loose_stones(now) == 0, "once is enough");

  // As part of a background that goes along with the room, too.
  Room back = bare;
  back.bg_scroll_mode = 1, back.bg_width = 48, back.bg_height = 32;
  back.bg = r.fg;
  CHECK(clear_loose_stones(back) == 2 * 19 && back.bg[size_t(10 * 48 + 30)] == 0, "in the background");

  // What is anything else stays.
  const auto stays = [&](const char* what, const std::function<void(Room&)>& change) {
    Room other = bare;
    change(other);
    const std::vector<uint16_t> fg = other.fg;
    CHECK(clear_loose_stones(other) == 0 && other.fg == fg, "%s", what);
  };
  stays("a wall three wide", [](Room& o) { block(o, 30, 32, 8, 26); });
  stays("a low piece", [](Room& o) { block(o, 30, 31, 8, 14); });
  stays("one that meets the tower at a corner", [](Room& o) { block(o, 24, 25, 8, 26); });
  stays("one that hangs from a ledge", [](Room& o) { block(o, 30, 31, 8, 26), block(o, 30, 34, 7, 7); });
  stays("another area", [](Room& o) { block(o, 30, 31, 8, 26), o.stage = "top"; });
  stays("no tower", [](Room& o) { block(o, 30, 31, 8, 26), o.objects.pop_back(); });
  stays("no open sky", [](Room& o) { block(o, 30, 31, 8, 26), o.objects.erase(o.objects.begin()); });
}

int main() {
  clear_game_tables();
  test_strip();
  test_edges();
  test_dots();
  test_middle();
  fs::remove_all(fs::temp_directory_path() / "requiem_tower_sky_test");
  if (g_failures) return std::printf("%d failures\n", g_failures), 1;
  std::printf("tower_sky_tests: all passed\n");
  return 0;
}
