// Checks of what is under the Royal Chapel's long staircase: brown all the
// way down and to both ends of a wide picture, in the tiles' own brown, and
// never over the ground. The room, its pictures and its colours are made up.
#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include "requiem/collision.h"
#include "requiem/framebuffer.h"
#include "requiem/game.h"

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

static const int kWidths[] = {ORIGINAL_SCREEN_W, 300, 342, 384, 426, 522, 760, MAX_VIEW_W};
constexpr int kW = 120, kH = 80;       // the room, in tiles
constexpr int kFoot = 40, kFloor = 72; // the stairs' first column; the floor's row
constexpr int kBand = 9;               // rows of tiles from the stairs down
static const uint32_t kStone = rgb(10, 200, 10), kBrown = rgb(65, 57, 49);  // (the brown is 8 7 6 of 31)

// The row with the ground's surface in a column.
static int surface_row(int column) { return column < kFoot ? kFloor : std::max(0, kFloor - 1 - (column - kFoot)); }

static Tileset& tiles() {
  static Tileset t = [] {
    Tileset s;
    s.pixels.assign(256, kStone);
    return s;
  }();
  return t;
}

static Room stairs(int object_x, int object_y) {
  Room r;
  r.stage = "dai";
  r.id = "dai_91";
  r.width = kW, r.height = kH;
  r.codes.assign(size_t(kW * kH), 0);
  r.fg.assign(r.codes.size(), 0);
  r.tiles = &tiles();
  for (int x = 0; x < kW; ++x) {
    const int top = surface_row(x);
    for (int y = top; y < std::min(kH, top + (x < kFoot ? kH : kBand)); ++y) {
      const size_t at = size_t(y * kW + x);
      r.codes[at] = x < kFoot ? col::BLOCK : y == top ? col::SLOPE45_R : y == top + 1 ? col::UNDER_FLOOR_SLOPE : col::EMPTY;
      r.fg[at] = 1;
    }
  }
  r.objects.push_back({"staircase", object_x, object_y, 0});
  return r;
}

// Where his middle is when he stands in the middle of a column.
static int stands_x(int column) { return column * 16 + 8; }
static int stands_y(int column) { return surface_row(column) * 16 + (column < kFoot ? 0 : 8) - 24; }

static void look(int width, int column, Game& g, Framebuffer& fb) {
  const int x = stands_x(column), y = stands_y(column);
  g.set_view_width(width);
  g.set_debug_overlay(false);
  g.set_room(stairs(x, y));
  g.place_player(x, y);
  for (int k = 0; k < 4; ++k) g.step(InputFrame{0});  // (the first picture is a room's first look)
  g.render(fb);
}

static uint32_t plain(uint32_t c) { return c & 0xFFFFFF; }

static bool brownish(uint32_t c) { return std::abs(red(c) - 65) < 3 && std::abs(green(c) - 57) < 3 && std::abs(blue(c) - 49) < 3; }

static void test_on_the_stairs() {
  for (const int width : kWidths)
    for (const int column : {kFoot + 20, kFoot + 40, kFoot + 55}) {
      Game g;
      Framebuffer fb;
      look(width, column, g, fb);
      // The original showed rows 20 to 226 of 240.
      const bool original = width == ORIGINAL_SCREEN_W;
      int holes = 0, over = 0, brown = 0, other = 0, at_x = -1, at_y = -1;
      for (int sx = 0; sx < fb.width(); ++sx) {
        const int room_x = g.view_x() + sx;
        if (room_x < kFoot * 16 || room_x >= kW * 16 || std::abs(room_x - stands_x(column)) < 40) continue;
        for (int sy = 0; sy < (original ? 227 : fb.height()); ++sy) {
          if (sx > fb.width() - 24 && sy > 210 && sy < 230) continue;  // (his gold)
          const int row = (g.camera_y() + sy) >> 4, top = surface_row(room_x >> 4);
          const uint32_t c = plain(fb.get(sx, sy));
          brown += brownish(c);
          other += brownish(c) && c != plain(kBrown);
          over += row < top && brownish(c);
          if (row >= top + kBand && !brownish(c)) {
            if (!holes++) at_x = sx, at_y = sy;
          }
        }
      }
      CHECK(holes == 0, "%d wide, column %d: brown under the stairs (%d px not, the first at %d %d)", width, column, holes, at_x, at_y);
      CHECK(over == 0, "%d wide, column %d: none over the stairs (%d px)", width, column, over);
      CHECK(brown > 1000, "%d wide, column %d: there is some (%d px)", width, column, brown);
      CHECK(other == 0, "%d wide, column %d: in the tiles' own brown (%d px not)", width, column, other);
    }
}

// On the flat before the stairs, a wide picture adds none over the ground.
static void test_before_the_stairs() {
  for (const int width : kWidths)
    for (const int column : {3, 12, kFoot - 10}) {
      Game g;
      Framebuffer fb;
      look(width, column, g, fb);
      const int screen = g.view_offset();
      int over = 0;
      for (int sx = 0; sx < fb.width(); ++sx) {
        const int room_x = g.view_x() + sx;
        if ((sx >= screen && sx < screen + ORIGINAL_SCREEN_W) || room_x < 0 || room_x >= kW * 16) continue;
        for (int sy = 0; sy < fb.height(); ++sy)
          over += (g.camera_y() + sy) >> 4 < surface_row(room_x >> 4) && plain(fb.get(sx, sy)) == plain(kBrown);
      }
      CHECK(over == 0, "%d wide, column %d: none over the ground (%d px)", width, column, over);
    }
}

int main() {
  test_on_the_stairs();
  test_before_the_stairs();
  if (g_failures) { std::printf("%d stair shade checks failed\n", g_failures); return 1; }
  std::puts("stair shade checks passed");
  return 0;
}
