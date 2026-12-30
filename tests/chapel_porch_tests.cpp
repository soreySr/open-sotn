// Checks of the room above the Royal Chapel's entrance: the trees behind it
// reach both ends of a wide picture, its night sky, and its torches, whose
// pictures the importer reads though no room has their whole set. Rooms,
// pictures, colours and the disc are made up.
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "made_disc.h"
#include "requiem/disc_image.h"
#include "requiem/framebuffer.h"
#include "requiem/game.h"
#include "requiem/importer.h"
#include "requiem/longer_layer.h"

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

static const int kWidths[] = {ORIGINAL_SCREEN_W, 300, 342, 384, 426, 522, 760, MAX_VIEW_W};
constexpr int kTrees = 7;  // the trees come again every so many tiles
constexpr int kRows = 16;

static uint32_t tree_colour(int column, int row) { return rgb(uint8_t(20 + column * 30), uint8_t(100 + row * 8), 10); }

static Tileset& tiles() {
  static Tileset t = [] {
    Tileset s;
    for (int row = 0; row < kRows; ++row)
      for (int c = 0; c < kTrees; ++c) s.pixels.insert(s.pixels.end(), 256, tree_colour(c, row));
    return s;
  }();
  return t;
}

// 48 tiles wide with a floor, no pictures in front, and trees at half speed
// behind it: as long as the original needs, rows 0 to 3 without any.
static Room porch(int scroll_mode, bool bare_end) {
  Room r;
  r.stage = "dai";
  r.id = "dai_90";
  r.width = 48, r.height = 16;
  r.codes.assign(size_t(r.width * r.height), 0);
  std::fill(r.codes.end() - 2 * r.width, r.codes.end(), uint8_t(col::BLOCK));
  r.tiles = &tiles();
  r.fg.assign(r.codes.size(), 0);
  r.bg_scroll_mode = scroll_mode;
  r.bg_width = bare_end ? 48 : 32, r.bg_height = kRows;
  for (int y = 0; y < kRows; ++y)
    for (int x = 0; x < r.bg_width; ++x) r.bg.push_back(uint16_t(y < 4 || x >= 32 ? 0 : 1 + y * kTrees + x % kTrees));
  return r;
}

static void test_trees() {
  for (const int mode : {3, 5, 7})
    for (const bool bare_end : {false, true})
      for (const int width : kWidths) {
        Game g;
        g.set_view_width(width);
        g.set_debug_overlay(false);
        g.set_room(porch(mode, bare_end));
        for (const int x : {20, 300, 384, 500, 748}) {
          g.place_player(x, 200);
          g.step(InputFrame{0});
          Framebuffer fb;
          g.render(fb);
          // Where the original's screen has the background, and so every column.
          const int at = g.scenery_x() / 2 - (g.scenery_x() - g.view_x());
          int bare = 0, wrong = 0;
          for (int sx = 0; sx < fb.width(); ++sx) {
            const int room_x = g.view_x() + sx;
            if (room_x < 0 || room_x >= 48 * 16 || std::abs(room_x - x) < 40) continue;  // (beyond a small room; he)
            const uint32_t c = fb.get(sx, 100);
            const int column = ((at + sx + 1600 * kTrees) / 16) % kTrees;
            bare += green(c) == 0;
            wrong += red(c) != red(tree_colour(column, 0));
          }
          CHECK(bare == 0 && wrong == 0, "mode %d, %d wide, he at %d, tail %d: trees all along (%d px bare, %d out of step)", mode, width, x,
                bare_end, bare, wrong);
        }
      }
}

// The pattern by itself: a slanting edge, which goes on in no single place.
static void test_longer() {
  Tileset t;
  for (int k = 0; k < 40; ++k) t.pixels.insert(t.pixels.end(), 256, rgb(uint8_t(k * 97), uint8_t(k * 57), uint8_t(k * 151)));
  const auto tile = [&](int id) { return t.tile(id); };
  // Rows with periods of their own, 3 and 5; one that has ended; 12 columns.
  std::vector<uint16_t> ids;
  for (int x = 0; x < 12; ++x) ids.push_back(uint16_t(1 + x % 3));
  for (int x = 0; x < 12; ++x) ids.push_back(uint16_t(10 + x % 5));
  for (int x = 0; x < 12; ++x) ids.push_back(0);
  const TileLayer l = longer_layer(ids, 12, 3, 0, 11, 2, tile);
  CHECK(l.w == 16 && l.h == 3 && l.ids.size() == 48, "two more at each side");
  for (int x = 0; x < 16; ++x) {
    CHECK(l.ids[size_t(x)] == 1 + (x + 1) % 3, "the first row goes on as it was (column %d: %d)", x - 2, l.ids[size_t(x)]);
    CHECK(l.ids[size_t(16 + x)] == 10 + (x + 3) % 5, "and the second (column %d: %d)", x - 2, l.ids[size_t(16 + x)]);
    CHECK(l.ids[size_t(32 + x)] == 0, "and what has ended stays so");
  }
  const std::vector<uint16_t> one(12, 0);
  CHECK(longer_layer(one, 12, 1, 0, 11, 3, tile).ids == std::vector<uint16_t>(18, 0), "nothing out of nothing");
  CHECK(longer_layer({5}, 1, 1, 0, 0, 1, tile).ids == (std::vector<uint16_t>{0, 5, 0}), "one column has nowhere to go on from");
}

static void test_sky() {
  for (const bool stairs : {false, true}) {
    Room r = porch(5, false);
    r.objects.push_back({"clouds", 600, 60, 0});
    if (stairs) r.objects.push_back({"staircase", 700, 60, 0});
    Game g;
    g.set_view_width(342);
    g.set_debug_overlay(false);
    g.set_room(r);
    g.place_player(300, 200);
    g.step(InputFrame{0});
    Framebuffer fb;
    g.render(fb);
    const uint32_t sky = fb.get(170, 50) & 0xFFFFFF, want = (stairs ? rgb(0x10, 0x08, 0x38) : rgb(0x30, 0x28, 0x40)) & 0xFFFFFF;
    CHECK(sky == want, "stairs %d: %06x behind the clouds, not %06x", stairs, want, sky);
  }
}

// --- the torches, off a made-up disc -----------------------------------------

using Bytes = std::vector<uint8_t>;
static void put(Bytes& b, size_t at, uint32_t v, int n = 4) {
  if (b.size() < at + size_t(n)) b.resize(at + size_t(n), 0);
  for (int k = 0; k < n; ++k) b[at + size_t(k)] = uint8_t(v >> (8 * k));
}

// Set 1: picture 1 (area 96) comes with banks 0 and 2, picture 2, the torch
// (area 100), with bank 1, picture 3 (area 0) with none: it can't be anywhere.
static Bytes chapel_program() {
  constexpr uint32_t kBase = 0x80180000;
  Bytes b;
  put(b, 0x10, kBase + 0x100), put(b, 0x14, kBase + 0x200), put(b, 0x18, 0), put(b, 0x24, kBase + 0x300);
  for (uint32_t k = 0; k < 3; ++k) put(b, 0x100 + k * 8, 0), put(b, 0x106 + k * 8, k + 1, 1);
  put(b, 0x118, 0x40);
  put(b, 0x204, kBase + 0x400);  // set 1
  for (uint32_t k = 1; k <= 3; ++k) put(b, 0x400 + k * 4, kBase + 0x500 + k * 0x20);
  put(b, 0x410, 1);  // the list's end: an address that leads nowhere
  const int areas[3] = {96, 100, 0};
  for (uint32_t k = 0; k < 3; ++k) {
    size_t at = 0x520 + k * 0x20;
    for (const int v : {1, 0, -4, -4, 8, 8, 0x20, areas[k], 0, 0, 8, 8}) put(b, at, uint32_t(v) & 0xFFFF, 2), at += 2;
  }
  put(b, 0x30C, 1);
  for (uint32_t g = 0; g < 3; ++g) {
    const uint32_t at = 0x600 + g * 0x20, data = 0x1000 + g * 0x2000;
    put(b, 0x300 + g * 4, kBase + at);
    put(b, at, 1);  // raw, 4 bits a pixel
    put(b, at + 4, uint32_t(g == 1 ? 0x240 : 0x200) << 16 | 0x100);
    put(b, at + 8, 128 << 16 | 128);
    put(b, at + 12, kBase + data);
    put(b, at + 16, 0xFFFFFFFF);
    put(b, data + 0x1FFC, 0);
    std::fill_n(b.begin() + data, 0x2000, uint8_t((g + 1) * 0x11));
  }
  return b;
}

static void test_torches() {
  const fs::path dir = fs::temp_directory_path() / "requiem_porch_test";
  fs::remove_all(dir);
  fs::create_directories(dir / "content" / "importer");
  std::ofstream(dir / "content" / "importer" / "rooms.json")
      << R"({"palette_table": "0x90", "dra": {"game_block_x": "0x800A0000", "gfx_lists": "0x800A0000"}})";
  std::ofstream(dir / "content" / "importer" / "sprites.json") << R"({"header": {"sprite_banks": "0x14", "gfx_banks": "0x24"},
      "dra_sprite_banks": "0x800A0000", "dra_sets_with": "none", "dra_sets": {}, "object_sets": {"dra": {}, "stages": {}, "stage_max_frames": 8},
      "stages": {"dai": {"sets": {"1": [null, "0x0"]}}}})";
  DiscImage disc;
  std::string err;
  CHECK(disc.open(make_disc(dir / "disc", {{"DRA.BIN", Bytes(0x100, 0)}, {"BIN/F_GAME.BIN", Bytes(0x42000, 0)},
                                           {"ST/DAI/DAI.BIN", chapel_program()}, {"ST/DAI/F_DAI.BIN", Bytes(0x40000, 0)}}), err), "%s", err.c_str());
  CHECK(import_sprite_sets(disc, (dir / "content").string(), (dir / "pack").string(), err), "%s", err.c_str());
  // Colours of our own for the pictures' palette: 1 red, 2 green, 3 blue.
  {
    std::ofstream f(dir / "pack" / "sprites" / "dai.palettes", std::ios::binary | std::ios::trunc);
    f.write("RQPL", 4);
    const auto u16 = [&](int v) { f.put(char(v & 0xFF)).put(char(v >> 8 & 0xFF)); };
    u16(1), u16(0), u16(0x20);
    for (int k = 0; k < 16; ++k) u16(k == 1 ? 31 : k == 2 ? 31 << 5 : k == 3 ? 31 << 10 : 0);
  }
  // Two kinds of the stage's breakables, off set 1: pictures 1 and 2.
  Game::StageData d;
  d.breakables.resize(2);
  for (int k = 0; k < 2; ++k) d.breakables[size_t(k)].anim = {{4, 1 + k}}, d.breakables[size_t(k)].set = 0x8001;
  for (const auto& [bank, kind, colour] : {std::tuple{0, 0, rgb(255, 0, 0)}, {1, 1, rgb(0, 255, 0)}, {2, 0, rgb(0, 0, 255)}, {-1, 0, rgb(255, 0, 0)}}) {
    Room r = porch(5, false);
    r.gfx_bank = bank;
    r.objects.push_back({"breakable", 220, 100, kind << 12});
    Game g;
    g.set_debug_overlay(false);
    CHECK(g.load_sprite_sets((dir / "pack" / "sprites").string(), err), "%s", err.c_str());
    g.set_stage_data("dai", d);
    g.set_room(r);
    g.place_player(120, 200);
    g.step(InputFrame{0});
    Framebuffer fb;
    g.render(fb);
    const int x = 220 - g.view_x(), y = 100 - g.camera_y();
    CHECK((fb.get(x, y) & 0xFFFFFF) == (colour & 0xFFFFFF), "a room with bank %d shows %06x for kind %d, not %06x", bank, fb.get(x, y) & 0xFFFFFF, kind,
          colour & 0xFFFFFF);
    CHECK((fb.get(x - 7, y) & 0xFFFFFF) != 0x3C3414 && (fb.get(x - 8, y) & 0xFFFFFF) != 0xF0D250, "and no box");
  }
  fs::remove_all(dir);
}

int main() {
  test_longer();
  test_trees();
  test_sky();
  test_torches();
  if (g_failures) { std::printf("%d porch checks failed\n", g_failures); return 1; }
  std::puts("porch checks passed");
  return 0;
}
