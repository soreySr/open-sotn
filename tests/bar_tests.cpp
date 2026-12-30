// Checks of the black bars above and below the picture (room_edges.h): they
// cover what the original never shows of a room and nothing else, and are gone
// where the room's tiles fill those rows; and of the scenery that stays with
// the screen, which has to reach the picture's edges now that they show. Rooms
// and pictures are made up for the tests.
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
#include "requiem/hud.h"
#include "requiem/room_edges.h"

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

static const uint32_t kBlack = rgb(0, 0, 0), kGreen = rgb(0, 200, 0), kBlue = rgb(0, 0, 200);

// Tiles: 1 green rock, 2 the same but for one see-through dot in each corner,
// 3 blue wall, 4 rock with the blend bit, 5 blue in its lower half alone.
static Tileset& tiles() {
  static Tileset t = [] {
    Tileset s;
    const auto add = [&](const std::function<uint32_t(int, int)>& at) {
      for (int y = 0; y < 16; ++y)
        for (int x = 0; x < 16; ++x) s.pixels.push_back(at(x, y));
    };
    add([](int, int) { return kGreen; });
    add([](int x, int y) { return x % 15 == 0 && y % 15 == 0 ? 0 : kGreen; });
    add([](int, int) { return kBlue; });
    add([](int, int) { return (kGreen & 0xFFFFFF) | 0x7F000000u; });
    add([](int, int y) { return y < 8 ? 0 : kBlue; });
    return s;
  }();
  return t;
}

// A room of its own tiles, w x h screens: nothing in it but `top` along its
// first two rows, `bottom` along its last two, and walls.
static Room room(int w, int h, int top, int bottom) {
  Room r;
  r.stage = "test";
  r.id = "test_90";
  r.width = w * 16;
  r.height = h * 16;
  r.tiles = &tiles();
  r.codes.assign(size_t(r.width * r.height), 0);
  r.fg.assign(r.codes.size(), 0);
  for (int x = 0; x < r.width; ++x)
    for (int k = 0; k < 2; ++k) {
      r.fg[size_t(k * r.width + x)] = uint16_t(top);
      r.fg[size_t((r.height - 1 - k) * r.width + x)] = uint16_t(bottom);
    }
  return r;
}

struct View {
  Game g;
  Framebuffer fb;
  View(const Room& r, int width = 426) {
    g.set_view_width(width);
    g.set_debug_overlay(false);
    g.set_room(r);
    look(r.pixel_width() / 2, r.pixel_height() / 2);
  }
  // With him there, the camera at rest round him.
  void look(int x, int y) {
    for (int k = 0; k < 80; ++k) g.place_player(x, y), g.step(InputFrame{0});
    g.render(fb);
  }
  // Rows black from side to side at the picture's top and bottom (but for the
  // health display, which stands on the bar in the left corner).
  Bars black() const {
    const auto row = [&](int y) { for (int x = HUD_EDGE + HUD_W + 24; x < fb.width(); ++x) if (fb.get(x, y) != kBlack) return false; return true; };
    Bars b;
    while (b.top < fb.height() && row(b.top)) ++b.top;
    while (b.bottom < fb.height() && row(fb.height() - 1 - b.bottom)) ++b.bottom;
    return b;
  }
};

static void test_one_screen() {
  const struct { int top, bottom; Bars bars; const char* what; } kinds[] = {
      {1, 1, {0, 0}, "rock above and below"}, {1, 2, {0, 13}, "a gap in the floor"},
      {2, 1, {20, 0}, "a gap in the ceiling"}, {2, 2, {20, 13}, "gaps in both"}};
  for (const auto& k : kinds)
    for (const int w : {ORIGINAL_SCREEN_W, 426, 522}) {
      const Room r = room(4, 1, k.top, k.bottom);
      View v(r, w);
      for (const int x : {140, 300, 512, 900}) {
        v.look(x, 120);
        const Bars b = v.black();
        CHECK(b.top == k.bars.top && b.bottom == k.bars.bottom, "%s, %d wide, he at %d: %d and %d rows", k.what, w, x, b.top, b.bottom);
      }
    }
  // One dot is enough, wherever it is.
  Room r = room(4, 1, 1, 1);
  r.fg[size_t(63)] = 2;
  CHECK(!filled_ends(r).top && filled_ends(r).bottom, "a single dot open at the far end");
  // Rows the camera never reaches don't count.
  r = room(4, 1, 1, 1);
  Tileset t = tiles();
  for (int x = 0; x < 16; ++x)
    for (int y = 0; y < 4; ++y) t.pixels[size_t(256 + y * 16 + x)] = 0, t.pixels[size_t(256 + (15 - y) * 16 + x)] = kGreen;
  r.tiles = &t;
  r.fg[5] = 2;
  CHECK(filled_ends(r).top, "nothing in its first four rows");
}

static void test_what_fills() {
  Room r = room(4, 1, 4, 4);
  CHECK(filled_ends(r).top && filled_ends(r).bottom, "rock with the blend bit, solid");
  r.fg_flags = layer::SEMI_TRANS;
  CHECK(!filled_ends(r).top && !filled_ends(r).bottom, "the same, see-through");
  // A wall behind that goes along with the room, but not one that doesn't.
  r = room(4, 1, 2, 2);
  r.bg_width = r.width, r.bg_height = r.height;
  r.bg.assign(r.fg.size(), 3);
  r.bg_scroll_mode = 1;
  CHECK(filled_ends(r).top && filled_ends(r).bottom, "a wall behind the gaps");
  Room open = r;
  open.objects.push_back({"background_trees", 100, 100, 0});
  CHECK(!filled_ends(open).top, "trees before it: they may end in the rows never shown");
  open = r;
  open.bg_scroll_mode = 0;
  CHECK(!filled_ends(open).top, "a far background");
  open = r;
  open.bg_height = 15;
  open.bg.resize(size_t(open.bg_width * open.bg_height));
  CHECK(filled_ends(open).top && !filled_ends(open).bottom, "a wall that ends too soon");
  // Without pictures: from the collision.
  Room plain = room(4, 1, 0, 0);
  plain.fg.clear();
  CHECK(!filled_ends(plain).top, "nothing");
  std::fill(plain.codes.begin(), plain.codes.end(), uint8_t(3));
  CHECK(filled_ends(plain).top && filled_ends(plain).bottom, "rock");
}

// One flat colour along the very edge is there to be hidden, a pillar in it or
// not; stone gone dark is not.
static void test_flat_coat() {
  Tileset t = tiles();
  t.pixels.insert(t.pixels.end(), 256, rgb(0x39, 0x39, 0x10));  // 6: a coat of paint
  t.pixels.insert(t.pixels.end(), 256, rgb(0x10, 0x08, 0x08));  // 7: the dark
  for (int x = 0; x < 16; ++x)
    for (int y = 0; y < 16; ++y) t.pixels.push_back(y & 1 ? kGreen : kBlue);  // 8: a pillar, drawn
  const auto edges = [&](int top, int bottom, int pillar) {
    Room r = room(2, 1, 8, 8);
    r.tiles = &t;
    for (int x = 0; x < r.width; ++x) {
      if (x >= r.width - pillar) continue;
      r.fg[size_t(x)] = uint16_t(top);
      r.fg[size_t((r.height - 1) * r.width + x)] = uint16_t(bottom);
    }
    return filled_ends(r);
  };
  CHECK(!edges(6, 6, 0).top && !edges(6, 6, 0).bottom, "painted over at both ends: bars");
  CHECK(!edges(6, 7, 2).top && edges(6, 7, 2).bottom, "with a pillar at the top, dark at the bottom: one bar");
  CHECK(edges(6, 6, 12).top, "mostly drawn: none");
  Room deep = room(2, 1, 6, 6);  // two rows of it: a wall of one colour
  deep.tiles = &t;
  CHECK(filled_ends(deep).top && filled_ends(deep).bottom, "goes on into the room: none");
}

// A high room: bars at its two ends only, that move with the room.
static void test_high() {
  Room r = room(2, 4, 0, 0);
  r.bg_width = r.width, r.bg_height = r.height;
  r.bg.assign(r.fg.size(), 3);
  r.bg_scroll_mode = 5;  // (at half speed)
  View v(r);
  const Bars middle = v.black();
  CHECK(!middle.top && !middle.bottom, "in the middle: none (%d, %d)", middle.top, middle.bottom);
  // From the middle to the top and on to the bottom, 3 px a frame.
  int tops = 0, bottoms = 0, wrong = 0, jumps = 0;
  Bars last{};
  int y = 512, cam = 0;
  bool first = true;
  for (int way = -3; way <= 3; way += 6)
    for (; way < 0 ? y > 60 : y < 960; y += way) {
      v.g.place_player(256, y);
      v.g.step(InputFrame{0});
      v.g.render(v.fb);
      const Bars b = v.black();
      const int now = v.g.camera_y();
      const int from = 24 - now, to = now + 240 - (r.pixel_height() - 25);
      wrong += b.top != std::max(0, from) || b.bottom != std::max(0, to);
      if (!first) jumps += std::abs(b.top - last.top) > std::abs(now - cam) || std::abs(b.bottom - last.bottom) > std::abs(now - cam);
      tops = std::max(tops, b.top), bottoms = std::max(bottoms, b.bottom);
      last = b, cam = now, first = false;
    }
  CHECK(tops == 20 && bottoms == 13, "at the ends as the original's (%d, %d)", tops, bottoms);
  CHECK(!wrong && !jumps, "each bar lies on the room's unseen rows and moves no faster than it (%d wrong, %d jumps)", wrong, jumps);
  // Ends of rock: none anywhere.
  Room closed = r;
  for (int x = 0; x < closed.width; ++x)
    for (int k = 0; k < 2; ++k) closed.fg[size_t(k * closed.width + x)] = closed.fg[size_t((closed.height - 1 - k) * closed.width + x)] = 1;
  View c(closed);
  for (const int at : {60, 500, 960}) {
    c.look(256, at);
    const Bars b = c.black();
    CHECK(!b.top && !b.bottom, "ends of rock, he at %d: none (%d, %d)", at, b.top, b.bottom);
  }
  // Only what is drawn: play doesn't know.
  Game a, b;
  a.set_room(r), b.set_room(r);
  Framebuffer fb;
  for (int k = 0; k < 60; ++k) a.step(InputFrame{BTN_RIGHT}), a.render(fb), b.step(InputFrame{BTN_RIGHT});
  CHECK(a.state_hash() == b.state_hash(), "drawing changes nothing");
}

// A still background in a high room: 16 rows of tiles, of which the original
// never shows the first and the last.
static void test_background_ends() {
  for (const int mode : {0, 7})
    for (const int w : {ORIGINAL_SCREEN_W, 426}) {
      Room r = room(4, 4, 0, 0);
      r.bg_scroll_mode = mode;
      r.bg_width = mode ? 64 : 16, r.bg_height = 16;
      r.bg.assign(size_t(r.bg_width * r.bg_height), 3);
      const auto fill = [&](int row, int id) { std::fill_n(r.bg.begin() + row * r.bg_width, r.bg_width, uint16_t(id)); };
      View whole(r, w);
      fill(0, 0), fill(15, 0);
      View cut(r, w);
      int differ = 0;
      for (int y = 0; y < SCREEN_H; ++y)
        for (int x = 0; x < w; ++x) differ += cut.fb.get(x, y) != whole.fb.get(x, y);
      CHECK(cut.fb.get(9, 0) == kBlue && cut.fb.get(9, SCREEN_H - 1) == kBlue && !differ, "mode %d, %d wide: carried on to the edges (%d px differ)", mode, w, differ);
      fill(1, 5);  // ends by itself, half way down the first row shown
      View ended(r, w);
      CHECK(ended.fb.get(9, 0) == kBlack && ended.fb.get(9, 19) == kBlack && ended.fb.get(9, 22) == kBlue, "mode %d, %d wide: what has ended isn't", mode, w);
    }
}

static void put16(std::ofstream& f, int v) { f.put(char(v & 0xFF)).put(char(v >> 8 & 0xFF)); }

// A set of one picture, each row a colour of its own: 1 to 15, over and over.
static void write_rows(const std::filesystem::path& p, int w, int h, int pictures = 1) {
  std::ofstream f(p, std::ios::binary);
  f.write("RQIX", 4);
  put16(f, 1 + pictures), put16(f, 0), put16(f, 0);
  for (int n = 0; n < pictures; ++n) {
    put16(f, 1);
    for (const int v : {0, 0, w, h, 0}) put16(f, v);
    for (int k = 0; k < w * h; ++k) f.put(char(1 + k / w % 15));
  }
}

static void write_palettes(const std::filesystem::path& p, const std::vector<int>& ids) {
  std::ofstream f(p, std::ios::binary);
  f.write("RQPL", 4);
  put16(f, int(ids.size())), put16(f, 0);
  for (const int id : ids) {
    put16(f, id);
    for (int k = 0; k < 16; ++k) put16(f, k ? (k * 2) | (31 - k) << 5 | 8 << 10 : 0);
  }
}

static void fill_table(const char* id, const std::vector<long long>& v) {
  for (GameTableBase* t : game_tables())
    if (std::string(t->id()) == id) {
      std::vector<long long> all;
      while (all.size() < t->ints()) all.push_back(v[all.size() % v.size()]);
      CHECK(t->set(all), "%s", id);
      return;
    }
  CHECK(false, "no table %s", id);
}

// The skies drawn from their own pictures: as they were inside the rows the
// original shows, and on to the picture's edges outside, each row there the
// mirror image of one inside.
static void test_skies() {
  const std::filesystem::path dir = std::filesystem::temp_directory_path() / "requiem_bar_tests";
  std::filesystem::remove_all(dir);
  std::filesystem::create_directories(dir);
  write_palettes(dir / "no1.palettes", {0x3C, 0xF8, 0xF9, 0xFF, 0xFA, 0xFB, 0x45, 0x46, 0x3A, 0x3B, 0xFE});
  write_rows(dir / "no1_sky_sea.isprites", 128, 48);
  write_rows(dir / "no1_sky_glow.isprites", 4, 38);
  write_rows(dir / "no1_sky_night.isprites", 5, 51);
  write_palettes(dir / "dai.palettes", {0xC5, 0xC0});
  write_rows(dir / "dai_sky_land.isprites", 62, 29);
  write_palettes(dir / "nz1.palettes", {0});
  write_rows(dir / "nz1_clouds.isprites", 128, 128);
  for (const char* s : {"no1", "dai", "nz1"}) write_rows(dir / (std::string(s) + "_ovl1.isprites"), 1, 1);
  fill_table("no1.sky_spans", {0, 0x7FF});
  fill_table("no1.sky_looks", {1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 3, 5, 7, 0});
  const auto at_edges = [&](const char* stage, const char* object, int objects, const std::function<void(View&, const char*)>& look) {
    Room r = room(4, 4, 0, 0);
    r.stage = stage;
    r.id = std::string(stage) + "_90";
    for (int k = 0; k < objects; ++k) r.objects.push_back({object, 512, 512, 0});
    for (const int w : {ORIGINAL_SCREEN_W, 426}) {
      View v(r, w);
      std::string err;
      CHECK(v.g.load_sprite_sets(dir.string(), err), "%s: %s", stage, err.c_str());
      v.look(512, 512);
      look(v, stage);
    }
  };
  const auto same = [](const View& v, int a, int b) {
    int n = 0;
    for (int x = v.fb.width() / 2; x < v.fb.width() / 2 + 80; ++x) n += v.fb.get(x, a) == v.fb.get(x, b);  // (clear of the HUD)
    return n > 75;  // (a shade more or less where two triangles meet)
  };
  at_edges("no1", "ow_sky", 1, [&](View& v, const char* s) {
    CHECK(same(v, 227, 226) && same(v, 239, 214) && !same(v, 226, 225), "%s: the sea to the bottom", s);
  });
  at_edges("dai", "clouds", 1, [&](View& v, const char* s) {
    CHECK(same(v, 228, 227) && same(v, 239, 216) && !same(v, 227, 224), "%s: the land to the bottom", s);
  });
  at_edges("nz1", "clouds", 1, [&](View& v, const char* s) {
    int bare = 0, shown = 0;
    for (int x = 0; x < v.fb.width(); ++x) bare += v.fb.get(x, 0) == kBlack, shown += v.fb.get(x, 40) != kBlack;
    CHECK(shown == v.fb.width() && bare == 0, "%s: the clouds to the top (%d bare, %d shown lower down)", s, bare, shown);
  });
  std::filesystem::remove_all(dir);
  clear_game_tables();
}

int main() {
  test_one_screen();
  test_what_fills();
  test_flat_coat();
  test_high();
  test_background_ends();
  test_skies();
  if (g_failures) { std::printf("%d bar checks failed\n", g_failures); return 1; }
  std::puts("bar checks passed");
  return 0;
}
