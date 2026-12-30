// Checks of the forest behind the Royal Chapel where its layer stops short
// behind a wall: a wide picture sees past the wall, and the trees go on there
// as they repeat; what ends by itself stays as it is. Rooms and pictures are
// made up.
#include <algorithm>
#include <cstdio>
#include <vector>

#include "requiem/framebuffer.h"
#include "requiem/game.h"
#include "requiem/longer_layer.h"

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

constexpr int kTrees = 4;                       // the trees come again every so many tiles
constexpr int kStone = 1, kTree = 2;            // tiles: stone, then the trees' columns,
constexpr int kTop = kTree + kTrees;            // a tree's outline, open at both sides,
constexpr int kOnce = kTop + 1;                 // and pictures that come but once
constexpr int kWide = 64, kHigh = 16, kWall = 16;  // the room, and its solid ends

static uint32_t tree_colour(int column) { return rgb(uint8_t(40 + column * 50), 150, 10); }

static Tileset& tiles() {
  static Tileset t = [] {
    Tileset s;
    s.pixels.assign(256, rgb(200, 0, 0));
    for (int c = 0; c < kTrees; ++c) s.pixels.insert(s.pixels.end(), 256, tree_colour(c));
    for (int k = 0; k < 256; ++k) s.pixels.push_back(k % 16 >= 6 && k % 16 < 10 ? tree_colour(0) : 0);
    for (int c = 0; c < 20; ++c) s.pixels.insert(s.pixels.end(), 256, rgb(uint8_t(c * 9), 60, 200));
    return s;
  }();
  return t;
}

// A corridor between two thick walls four tiles lower than the room, the sky
// open over all of it. The trees are where the original's screen, he being
// at either wall, comes to need them: bare columns are left at both ends.
static Room corridor(const char* stage) {
  Room r;
  r.stage = stage;
  r.id = std::string(stage) + "_91";
  r.width = kWide, r.height = kHigh;
  r.tiles = &tiles();
  for (int y = 0; y < kHigh; ++y)
    for (int x = 0; x < kWide; ++x) {
      const bool stone = y >= kHigh - 2 || (y >= 4 && (x < kWall || x >= kWide - kWall));
      r.codes.push_back(stone ? col::BLOCK : 0);
      r.fg.push_back(stone ? kStone : 0);
    }
  r.bg_scroll_mode = 5;
  r.bg_width = kWide, r.bg_height = kHigh;
  // Its screen's left goes from 128 to 640 px, so it sees the layer's 64 to 575.
  for (int y = 0; y < kHigh; ++y)
    for (int x = 0; x < kWide; ++x) r.bg.push_back(uint16_t(x < 4 || x > 35 ? 0 : kTree + x % kTrees));
  r.objects.push_back({"clouds", 300, 60, 0});
  return r;
}

static void test_views() {
  for (const int width : {ORIGINAL_SCREEN_W, 300, 342, 384, 426, 522, 760, MAX_VIEW_W}) {
    Game g;
    g.set_view_width(width);
    g.set_debug_overlay(false);
    g.set_room(corridor("dai"));
    for (int x = kWall * 16 + 8; x <= (kWide - kWall) * 16 - 8; x += 9) {
      g.place_player(x, 200);
      g.step(InputFrame{0});
      Framebuffer fb;
      g.render(fb);
      const int at = g.scenery_x() / 2 - (g.scenery_x() - g.view_x());
      int bare = 0, wrong = 0;
      for (int sx = 0; sx < fb.width(); ++sx) {
        const int room_x = g.view_x() + sx;
        if (room_x < 0 || room_x >= kWide * 16) continue;
        const uint32_t c = fb.get(sx, 50);  // over the walls, under the meters
        bare += green(c) != 150;
        wrong += green(c) == 150 && red(c) != red(tree_colour(((at + sx + 1600 * kTrees) / 16) % kTrees));
      }
      CHECK(bare == 0 && wrong == 0, "%d wide, he at %d: trees all along (%d px bare, %d out of step)", width, x, bare, wrong);
    }
  }
}

// Only in the chapel: another stage's backgrounds are as they were.
static void test_elsewhere() {
  Game g;
  g.set_view_width(342);
  g.set_debug_overlay(false);
  g.set_room(corridor("no9"));
  g.place_player(kWall * 16 + 8, 200);
  g.step(InputFrame{0});
  Framebuffer fb;
  g.render(fb);
  CHECK(green(fb.get(2, 50)) != 150, "no trees put into another stage");
}

using Row = std::vector<uint16_t>;
static Row mended(const Row& ids, int h, int reach) {
  return mended_rows(ids, int(ids.size()) / h, h, reach, [](int id) { return tiles().tile(id); });
}

static void test_rows() {
  const uint16_t a = kTree, b = kTree + 1, c = kTree + 2, top = kTop, one = kOnce;
  CHECK(mended({0, 0, 0, b, c, a, b, c}, 1, 2) == (Row{0, c, a, b, c, a, b, c}), "on to the left, two at most");
  CHECK(mended({a, b, c, a, b, 0, 0, 0}, 1, 9) == (Row{a, b, c, a, b, c, a, b}), "and to the right, to the end");
  CHECK(mended({a, b, a, b, 0, 0, 0, a, b, a}, 1, 9) == (Row{a, b, a, b, b, a, b, a, b, a}), "and between two pieces");
  CHECK(mended({a, b, a, b, 0, 0, 0, a, b, a, 0, 0, 0, 0}, 1, 0) == (Row{a, b, a, b, 0, 0, 0, a, b, a, 0, 0, 0, 0}), "or not at all");
  // An outline, a thing that is there once, and one with nothing beside it.
  for (const Row& r : {Row{0, 0, top, a, top, a, top, 0, 0}, Row{0, one, uint16_t(one + 1), uint16_t(one + 2), 0, 0}, Row{0, 0, one, 0, 0}, Row{0, 0, 0}})
    CHECK(mended(r, 1, 4) == r, "what ends by itself stays (%d tiles)", int(r.size()));
  // A slope of trees: each row from where it is cut. The outline over them,
  // cut at the same place as three rows of trees, goes on too.
  CHECK(mended({0, 0, a, b, a, b, a, b, 0, 0, 0, 0, a, b, a, b}, 2, 2) == (Row{a, b, a, b, a, b, a, b, 0, 0, a, b, a, b, a, b}), "a slope");
  CHECK(mended({0, 0, top, a, top, a, 0, 0, a, b, a, b, 0, 0, a, b, a, b, 0, 0, a, b, a, b}, 4, 2) ==
            (Row{top, a, top, a, top, a, a, b, a, b, a, b, a, b, a, b, a, b, a, b, a, b, a, b}),
        "treetops go along with their trees");
}

int main() {
  test_rows();
  test_views();
  test_elsewhere();
  if (g_failures) { std::printf("%d forest checks failed\n", g_failures); return 1; }
  std::puts("forest checks passed");
  return 0;
}
