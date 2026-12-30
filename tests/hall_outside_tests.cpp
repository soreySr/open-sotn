// Checks of the outsides of the halls beside the Royal Chapel's towers: whole
// up to the side of any picture, with no seam, and stopped by what the room
// has there. The rooms, pictures and colours are made up.
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>
#include <vector>

#include "requiem/framebuffer.h"
#include "requiem/game.h"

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

static const int kWidths[] = {ORIGINAL_SCREEN_W, 300, 342, 426, 522, 760};
constexpr int kTop = 112;              // of the halls
constexpr int kLeft = 400, kRight = 640;  // where they start: the tower is from 384 to 656
constexpr int kWide = 1040;

// The near wall's strip comes again every 64 columns from its column 1; the
// ones at its two ends belong to other pictures.
static int near_index(int column) {
  if (column < 1 || column > 80) return 15;
  const int k = (column - 1) % 64;
  return k == 0 ? 9 : 1 + k / 8;
}
static int far_index(int column) { return column == 0 ? 9 : 1 + column / 8; }
static uint32_t colour(int index) { return rgb(uint8_t((index * 2) * 255 / 31), 0, 0); }

static void write_picture(const fs::path& p, int w, int h, const std::function<int(int)>& index) {
  std::ofstream f(p, std::ios::binary);
  const auto u16 = [&](int v) { f.put(char(v & 0xFF)).put(char(v >> 8 & 0xFF)); };
  f.write("RQIX", 4);
  for (int v : {2, 0, 0, 1, 0, 0, w, h, 0}) u16(v);
  for (int k = 0; k < w * h; ++k) f.put(char(index(k % w)));
}

static std::string pictures() {
  const fs::path dir = fs::temp_directory_path() / "requiem_hall_outside_test";
  fs::remove_all(dir);
  fs::create_directories(dir);
  write_picture(dir / "dai_castle_wall_1.isprites", 82, 96, near_index);
  write_picture(dir / "dai_castle_wall_2.isprites", 61, 61, far_index);
  std::ofstream f(dir / "dai.palettes", std::ios::binary);
  const auto u16 = [&](int v) { f.put(char(v & 0xFF)).put(char(v >> 8 & 0xFF)); };
  f.write("RQPL", 4);
  u16(2), u16(0);
  for (int palette : {0x74, 0xC8}) {
    u16(palette);
    for (int k = 0; k < 16; ++k) u16(k * 2);
  }
  return dir.string();
}

static Tileset& tiles() {
  static Tileset t = [] {
    Tileset s;
    s.pixels.assign(256, rgb(0, 200, 0));  // tile 1: a tower's stone
    return s;
  }();
  return t;
}

// One screen high, a floor, and a tower's two walls.
static Room towers() {
  Room r;
  r.stage = "dai";
  r.id = "dai_90";
  r.width = kWide / 16, r.height = 16;
  r.codes.assign(size_t(r.width * r.height), 0);
  std::fill(r.codes.end() - 2 * r.width, r.codes.end(), uint8_t(col::BLOCK));
  r.tiles = &tiles();
  r.fg.assign(r.codes.size(), 0);
  for (int y = 0; y < 16; ++y) r.fg[size_t(y * r.width + 384 / 16)] = r.fg[size_t(y * r.width + 640 / 16)] = 1;
  return r;
}

// Which way a hall runs shows by its parameter: the near kind's, or the far
// kind's with its rows.
static Room::Object hall(bool near_wall, int x, int way) {
  return {near_wall ? "castle_wall_1" : "castle_wall_2", x, kTop, near_wall ? int(way > 0) : (way > 0 ? 2 : 0x102)};
}

static void look(Game& g, const Room& r, int width, int x, Framebuffer& fb) {
  static const std::string dir = pictures();
  std::string err;
  CHECK(g.load_sprite_sets(dir, err), "%s", err.c_str());
  g.set_view_width(width);
  g.set_debug_overlay(false);
  g.set_room(r);
  g.place_player(x, 200);
  for (int k = 0; k < 3; ++k) g.step(InputFrame{0});  // (what is near him comes)
  g.render(fb);
}

// The picture's columns from room x `from` to `to` that aren't the hall that
// starts at `start` and runs `way`.
static int unlike(const Game& g, const Framebuffer& fb, bool near_wall, int start, int way, int from, int to) {
  int wrong = 0;
  for (int x = std::max(from, g.view_x()); x < std::min(to, g.view_x() + fb.width()); ++x) {
    const int d = way > 0 ? x - start : start - 1 - x;  // px out from the tower
    const int index = near_wall ? near_index(1 + (79 + 64 * 64 - d) % 64) : far_index(d % 61);
    for (const int y : {kTop + 1, kTop + 50, kTop + (near_wall ? 95 : 90)})
      wrong += (fb.get(x - g.view_x(), y - g.camera_y()) & 0xFFFFFF) != (colour(index) & 0xFFFFFF);
  }
  return wrong;
}

static void test_to_the_side() {
  for (const bool near_wall : {true, false}) {
    Room r = towers();
    r.objects = {hall(near_wall, kLeft, -1), hall(near_wall, kRight, 1)};
    for (const int width : kWidths) {
      // At either door, a little past the tower's edge as he comes in, and in the middle.
      for (const int x : {376, 400, 512, 640, 664}) {
        Game g;
        Framebuffer fb;
        look(g, r, width, x, fb);
        const int left = unlike(g, fb, near_wall, kLeft, -1, 0, kLeft), right = unlike(g, fb, near_wall, kRight, 1, kRight, kWide);
        CHECK(left == 0 && right == 0, "near %d, %d wide, he at %d: whole to the side (%d and %d px not)", near_wall, width, x, left, right);
      }
    }
  }
}

// Another tower with a hall of its own that comes the other way, or without.
static void test_up_to_the_next() {
  for (const bool near_wall : {true, false})
    for (const bool facing : {false, true}) {
      Room r = towers();
      r.objects = {hall(near_wall, kRight, 1)};
      constexpr int kNext = 960;
      for (int y = 0; y < 16; ++y) r.fg[size_t(y * r.width + kNext / 16)] = 1;
      if (facing) r.objects.push_back(hall(near_wall, kNext + 16, -1));
      const int long_ = near_wall ? 144 : 183, meet = facing ? kNext + 16 - long_ : kNext;
      Game g;
      Framebuffer fb;
      look(g, r, 760, 650, fb);
      CHECK(unlike(g, fb, near_wall, kRight, 1, kRight, meet) == 0, "near %d, facing %d: as far as what comes next", near_wall, facing);
      if (facing) {
        CHECK(unlike(g, fb, near_wall, kNext + 16, -1, meet, kNext + 16) == 0, "near %d: and that is left as it is", near_wall);
      } else {
        CHECK(green(fb.get(kNext + 4 - g.view_x(), kTop + 50 - g.camera_y())) == 200, "near %d: the tower's wall stays", near_wall);
        CHECK(red(fb.get(kNext + 20 - g.view_x(), kTop + 50 - g.camera_y())) == 0, "near %d: and nothing beyond", near_wall);
      }
    }
}

// An end that the original's own screen shows is one.
static void test_an_end_that_is_seen() {
  for (const bool near_wall : {true, false}) {
    Room r = towers();
    r.objects = {hall(near_wall, kRight, 1)};
    const int end = kRight + (near_wall ? 144 : 183);
    for (const int width : {ORIGINAL_SCREEN_W, 342}) {
      Game g;
      Framebuffer fb;
      look(g, r, width, 780, fb);
      CHECK(unlike(g, fb, near_wall, kRight, 1, kRight, end) == 0, "near %d: whole", near_wall);
      CHECK(red(fb.get(end - g.view_x(), kTop + 50 - g.camera_y())) == 0, "near %d, %d wide: and ends", near_wall, width);
    }
  }
}

int main() {
  test_to_the_side();
  test_up_to_the_next();
  test_an_end_that_is_seen();
  if (g_failures) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("hall outside tests passed\n");
  return 0;
}
