// Checks of what the Royal Chapel's fixes share a picture in: the clouds, the
// halls' outsides, the loose strip of wall and the brown under the staircase,
// all drawn by one frame of one room. The rooms, pictures and colours are
// made up.
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "requiem/framebuffer.h"
#include "requiem/game.h"
#include "requiem/game_tables.h"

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

static const int kWidths[] = {ORIGINAL_SCREEN_W, 342, 426, 522, 760};

static void write_u16(std::ofstream& f, int v) { f.put(char(v & 0xFF)).put(char(v >> 8 & 0xFF)); }

// Pictures of one colour each: the hall pure red, the clouds pure blue.
static void write_picture(const fs::path& p, int count, int w, int h) {
  std::ofstream f(p, std::ios::binary);
  f.write("RQIX", 4);
  for (const int v : {1 + count, 0, 0}) write_u16(f, v);
  for (int n = 0; n < count; ++n) {
    for (const int v : {1, 0, 0, w, h, 0}) write_u16(f, v);
    for (int k = 0; k < w * h; ++k) f.put(1);
  }
}

static std::string pictures(const fs::path& dir) {
  fs::remove_all(dir);
  fs::create_directories(dir);
  write_picture(dir / "dai_castle_wall_1.isprites", 1, 82, 96);
  write_picture(dir / "dai_sky_clouds.isprites", 6, 62, 29);
  std::ofstream f(dir / "dai.palettes", std::ios::binary);
  f.write("RQPL", 4);
  write_u16(f, 2), write_u16(f, 0);
  for (const auto& [palette, ink] : {std::pair{0x74, 0x001F}, std::pair{0xC0, 0x7C00}}) {
    write_u16(f, palette), write_u16(f, 0), write_u16(f, ink);
    for (int k = 0; k < 14; ++k) write_u16(f, 0);
  }
  return dir.string();
}

// A cloud in every cell of all three planes.
static void set_planes() {
  const std::vector<long long> grids(192, 1), planes{0, 0, -264, 0x1C, 0, 0, -264, 0x1C, 0, 0, 264, 0x18};
  for (GameTableBase* t : game_tables()) {
    if (std::string(t->id()) == "chapel.cloud_grids") CHECK(t->set(grids), "the grids");
    if (std::string(t->id()) == "chapel.cloud_planes") CHECK(t->set(planes), "the planes");
  }
}

static Tileset& tiles() {
  static Tileset t = [] {
    Tileset s;
    s.pixels.assign(256, rgb(0, 200, 0));
    return s;
  }();
  return t;
}

static Room room_of(int w, int h) {
  Room r;
  r.stage = "dai";
  r.id = "dai_92";
  r.width = w, r.height = h;
  r.codes.assign(size_t(w * h), 0);
  r.fg.assign(r.codes.size(), 0);
  r.tiles = &tiles();
  return r;
}

static bool hall(uint32_t c) { return red(c) > 200 && !green(c) && !blue(c); }
static bool cloud(uint32_t c) { return !red(c) && !green(c) && blue(c) > 60; }
static bool stone(uint32_t c) { return !red(c) && green(c) == 200 && !blue(c); }
static bool brown(uint32_t c) { return (c & 0xFFFFFF) == (rgb(65, 57, 49) & 0xFFFFFF); }

static void look(Game& g, const Room& r, const std::string& dir, int width, int x, int y, Framebuffer& fb) {
  std::string err;
  CHECK(g.load_sprite_sets(dir, err), "%s", err.c_str());
  g.set_view_width(width);
  g.set_debug_overlay(false);
  g.set_room(r);
  g.place_player(x, y);
  for (int k = 0; k < 4; ++k) g.step(InputFrame{0});
  g.render(fb);
}

// A tower with a hall to its right, and past the end of the original's panels
// the loose strip. The strip would have stopped the hall. With its pictures
// gone the hall goes on through its place, with clouds over it.
static void test_hall_past_the_strip(const std::string& dir) {
  constexpr int kW = 64, kH = 32, kEdge = 24 * 16, kTop = 272, kStrip = 34;
  Room r = room_of(kW, kH);
  std::fill(r.codes.end() - 2 * kW, r.codes.end(), uint8_t(col::BLOCK));
  for (int y = 0; y < kH; ++y)
    for (int x = 0; x < kW; ++x)
      if ((x >= 8 && x < 24) || (x >= kStrip && x < kStrip + 2 && y >= 8 && y < 27)) r.fg[size_t(y * kW + x)] = 1;
  r.objects = {{"clouds", 300, 60, 0}, {"tower_exit", 128, 400, 0}, {"castle_wall_1", kEdge, kTop, 1}};
  for (const int width : kWidths) {
    Game g;
    Framebuffer fb;
    look(g, r, dir, width, kEdge - 20, 330, fb);
    const int hall_y = kTop - g.camera_y(), first = kEdge - g.view_x();
    CHECK(first > 0 && first < width - 60 && hall_y > 60 && hall_y + 96 < fb.height(), "%d wide: it is in view (%d, %d)", width, first, hall_y);
    int holes = 0, no_cloud = 0, strip = 0, tower = 0;
    for (int x = first; x < width; ++x) {
      for (int y = hall_y + 1; y < hall_y + 95; ++y) holes += !hall(fb.get(x, y)), strip += stone(fb.get(x, y));
      for (int y = 45; y < std::min(hall_y, 120); ++y) no_cloud += !cloud(fb.get(x, y)), strip += stone(fb.get(x, y));
    }
    for (int x = std::max(0, first - 200); x < first; ++x) tower += stone(fb.get(x, 60));
    CHECK(holes == 0, "%d wide: the hall is whole to the side (%d px not)", width, holes);
    CHECK(strip == 0, "%d wide: nothing of the strip (%d px)", width, strip);
    CHECK(no_cloud == 0, "%d wide: clouds over the hall (%d px not)", width, no_cloud);
    CHECK(tower > 60, "%d wide: the tower stands (%d px)", width, tower);
  }
}

// The staircase under an open sky: clouds over the stairs to every edge, and
// none of them under the tiles, where it is brown.
static void test_stairs_under_clouds(const std::string& dir) {
  constexpr int kW = 120, kH = 80, kFoot = 10, kFloor = 78, kBand = 9;
  Room r = room_of(kW, kH);
  const auto surface = [](int x) { return x < kFoot ? kFloor : std::max(0, kFloor - 1 - (x - kFoot)); };
  for (int x = 0; x < kW; ++x)
    for (int y = surface(x); y < std::min(kH, surface(x) + kBand); ++y) {
      const int under = y - surface(x);
      r.codes[size_t(y * kW + x)] = x < kFoot ? col::BLOCK : under == 0 ? col::SLOPE45_R : under == 1 ? col::UNDER_FLOOR_SLOPE : col::EMPTY;
      r.fg[size_t(y * kW + x)] = 1;
    }
  constexpr int kColumn = 50, kX = kColumn * 16 + 8;
  const int at_y = surface(kColumn) * 16 + 8 - 24;
  r.objects = {{"clouds", kX, at_y, 0}, {"staircase", kX, at_y, 0}};
  for (const int width : kWidths) {
    Game g;
    Framebuffer fb;
    look(g, r, dir, width, kX, at_y, fb);
    int clouds_under = 0, not_brown = 0, brown_over = 0, under = 0, clouds_over = 0;
    const int rows = width == ORIGINAL_SCREEN_W ? 227 : fb.height();  // (what the original showed)
    for (int x = 0; x < width; ++x) {
      const int room_x = g.view_x() + x;
      if (std::abs(room_x - kX) < 40) continue;
      for (int y = 45; y < rows; ++y) {
        if (x > width - 24 && y > 210 && y < 230) continue;  // (his gold)
        const int row = (g.camera_y() + y) >> 4, top = surface(room_x >> 4);
        const uint32_t c = fb.get(x, y);
        if (row >= top + kBand) ++under, clouds_under += cloud(c), not_brown += !brown(c);
        if (row < top) brown_over += brown(c), clouds_over += cloud(c);
      }
    }
    CHECK(under > 1000 && clouds_under == 0 && not_brown == 0, "%d wide: all brown under the stairs (%d px, %d of cloud, %d not brown)", width, under,
          clouds_under, not_brown);
    CHECK(brown_over == 0 && clouds_over > 1000, "%d wide: and clouds over them (%d px brown, %d of cloud)", width, brown_over, clouds_over);
  }
}

int main() {
  clear_game_tables();
  set_planes();
  const fs::path dir = fs::temp_directory_path() / "requiem_chapel_together_test";
  const std::string sprites = pictures(dir);
  test_hall_past_the_strip(sprites);
  test_stairs_under_clouds(sprites);
  fs::remove_all(dir);
  if (g_failures) return std::printf("%d failures\n", g_failures), 1;
  std::puts("chapel_together_tests: all passed");
  return 0;
}
