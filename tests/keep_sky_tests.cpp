// Checks of what stands behind the Castle Keep's open side: the clock tower,
// the moon and the clouds. Every shape and picture here is made up for the test.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "requiem/game.h"
#include "requiem/game_tables.h"
#include "requiem/stage_file.h"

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

static const uint32_t kSky = rgb(24, 0, 40), kBlack = rgb(0, 0, 0);
static const Tileset kNoTiles;

// An open room of the Keep, 160 x 64 tiles, he on a ledge near (x, y).
static Room keep_room(int x, int y) {
  std::string text = "---\n";
  for (int r = 0; r < 64; ++r) {
    std::string row(160, '.');
    if (r == y / 16 + 1) row.replace(size_t(x / 16 - 2), 5, "#####");
    if (r == y / 16) row[size_t(x / 16)] = 'P';
    text += row + "\n";
  }
  Room room;
  std::string err;
  CHECK(parse_room_text(text, room, err), "%s", err.c_str());
  room.id = "top_90";
  room.stage = "top";
  room.tiles = &kNoTiles;
  room.fg.assign(size_t(room.width * room.height), 0);
  return room;
}

static void set_table(const char* id, const std::vector<long long>& v) {
  for (GameTableBase* t : game_tables())
    if (std::string(t->id()) == id) {
      CHECK(t->set(v), "%s holds %zu", id, t->ints());
      return;
    }
  CHECK(false, "no table %s", id);
}

// A tower of two parts: a slab 200 wide and high facing the viewer about its
// middle, and a roof over it. `walls`: the slab's bytes.
static void set_tower(std::vector<long long> walls) {
  std::vector<long long> corners{-100, -100, 0, 0, 100, -100, 0, 0, -100, 100, 0, 0, 100, 100, 0, 0,  // part 0
                                 0, -200, 0, 0, -100, -100, 0, 0, 100, -100, 0, 0};                    // part 1
  corners.resize(328);
  set_table("top.tower_corners", corners);
  std::vector<long long> parts(12, -2000);
  parts[1] = -2000 + 4 * 8;
  set_table("top.tower_parts", parts);
  walls.resize(113, 0xFF);
  set_table("top.tower_walls", walls);
  std::vector<long long> roof{0x80, 1, 2, 0, 1, 2, 3, 0xFF};
  roof.resize(56, 0xFF);
  set_table("top.tower_roof", roof);
  std::vector<long long> roof_cuts, wall_cuts;
  for (int k = 0; k < 3; ++k) roof_cuts.insert(roof_cuts.end(), {8, 0, 0, 15, 15, 15, 0x40, 0});
  for (int k = 0; k < 7; ++k) wall_cuts.insert(wall_cuts.end(), {16 * k, 16, 15, 15, 0x44, 0});
  set_table("top.tower_roof_cuts", roof_cuts);
  set_table("top.tower_wall_cuts", wall_cuts);
}

static uint32_t roof_grey(int cut) { const int g = 50 + 12 * cut; return rgb(uint8_t(g), uint8_t(g), uint8_t(g + 14)); }
static uint32_t wall_grey(int cut) { const int g = 70 + 10 * cut; return rgb(uint8_t(g), uint8_t(g), uint8_t(g + 14)); }

struct View {
  Game g;
  Framebuffer fb;
  int cam_x = 0, cam_y = 0;
  View(const Room& r, int wide = ORIGINAL_SCREEN_W, const std::string& sprites = "") : fb(wide, 240) {
    std::string err;
    if (!sprites.empty()) CHECK(g.load_sprite_sets(sprites, err), "%s", err.c_str());
    g.set_view_width(wide);
    g.set_room(r);
    frame();
  }
  void frame() {
    g.step(InputFrame{0});
    g.render(fb);
  }
  uint32_t at(int x, int y) const { return fb.get(x, y); }
};

// A colour's middle and left edge on the screen, and how much of it there is.
struct Spot { int n = 0, left = 0; double x = 0, y = 0; };
static Spot spot(const Framebuffer& fb, uint32_t c) {
  Spot s;
  for (int y = 0; y < fb.height(); ++y)
    for (int x = 0; x < fb.width(); ++x)
      if (fb.get(x, y) == c) s.left = s.n ? std::min(s.left, x) : x, ++s.n, s.x += x, s.y += y;
  if (s.n) s.x /= s.n, s.y /= s.n;
  return s;
}

static void test_tower() {
  // The camera on the tower's own place: 0x700, 0x3C0.
  Room r = keep_room(0x700, 0x3A0);
  const Room bare = r;
  clear_game_tables();
  View none(bare);
  CHECK(spot(none.fb, kBlack).n > 200 * 240, "black without the objects");
  r.objects.push_back({"clock_tower_3d", 0x700, 0x3A0, 0});
  View box(r);
  CHECK(spot(box.fb, kBlack).n < spot(none.fb, kBlack).n - 2000, "a box without the tables");
  Room elsewhere = r;
  elsewhere.stage = "st0";
  View other(elsewhere);
  CHECK(spot(other.fb, kBlack).n == spot(none.fb, kBlack).n, "only in the Keep");

  set_tower({0x80, 0, 4, 0, 1, 2, 3, 0, 0xFF});
  View v(r);
  const Spot wall = spot(v.fb, wall_grey(4)), roof = spot(v.fb, roof_grey(2));
  // Seen at 768 / 1408 of its size, turned by 144 / 4096: 200 is about 106.
  CHECK(wall.n > 95 * 90 && wall.n < 112 * 112, "the wall (%d dots)", wall.n);
  CHECK(roof.n > 0 && roof.y < wall.y - 50, "the roof over it (%d dots at %g, wall at %g)", roof.n, roof.y, wall.y);

  // Alike in priority, the first of the list lies on top; a higher one always does.
  set_tower({0x80, 0, 4, 0, 1, 2, 3, 2, 5, 0, 1, 2, 3, 2, 0xFF});
  CHECK(spot(View(r).fb, wall_grey(4)).n == wall.n, "the first of two alike");
  set_tower({0x80, 0, 4, 0, 1, 2, 3, 2, 5, 0, 1, 2, 3, 3, 0xFF});
  CHECK(spot(View(r).fb, wall_grey(5)).n == wall.n, "the higher of two");
  // Bytes that make no sense draw nothing, and don't crash.
  set_tower({0x80, 77, 4, 0, 1, 2, 3, 2});
  CHECK(spot(View(r).fb, wall_grey(4)).n == 0, "a part there isn't");
  set_tower({0x80, 0, 99, 0, 1, 2, 3, 2});
  View(r).frame();
  set_tower({0x80, 0, 4, 0, 1, 2, 250, 2});
  CHECK(spot(View(r).fb, wall_grey(4)).n == 0, "a corner there isn't");

  // Farther away than the room: the camera 64 px on moves it about 35.
  set_tower({0x80, 0, 4, 0, 1, 2, 3, 0, 0xFF});
  Room on = keep_room(0x740, 0x3A0);
  on.objects = r.objects;
  const Spot moved = spot(View(on).fb, wall_grey(4));
  CHECK(moved.n && std::abs(wall.left - moved.left - 35) <= 1, "it lags behind the room (%d to %d)", wall.left, moved.left);

  // Pictures only: the same play with and without it.
  const InputFrame right{BTN_RIGHT}, none_held{0};
  Game a, b;
  a.set_room(r), b.set_room(bare);
  for (int k = 0; k < 60; ++k) a.step(k < 30 ? right : none_held), b.step(k < 30 ? right : none_held);
  CHECK(a.player().x == b.player().x && a.player().y == b.player().y && a.enemies().size() == b.enemies().size(), "nothing of it touches play");
  clear_game_tables();
}

static void set_clouds(int kind_over, int kind_under, int height_over = -320, int height_under = 320) {
  std::vector<long long> plans(128, kind_over);
  for (int k = 64; k < 128; ++k) plans[size_t(k)] = kind_under;
  set_table("top.cloud_plans", plans);
  set_table("top.cloud_sheets", {0, 0, height_over, 24, 0, 0, height_under, 28});
}

static void write_set(const std::filesystem::path& p, int pictures, int w, int h, int colour) {
  std::ofstream f(p, std::ios::binary);
  auto u16 = [&](int v) { f.put(char(v & 0xFF)).put(char(v >> 8 & 0xFF)); };
  f.write("RQIX", 4);
  u16(1 + pictures), u16(0);
  u16(0);
  for (int n = 0; n < pictures; ++n) {
    u16(1);
    for (int v : {0, 0, w, h, 0}) u16(v);
    for (int k = 0; k < w * h; ++k) f.put(char(colour));
  }
}

static void test_clouds() {
  clear_game_tables();
  Room r = keep_room(0x500, 0x320);
  r.objects.push_back({"keep_clouds", 0x500, 0x320, 0});
  View bare(r);
  const uint32_t moon = bare.at(125, 61);
  CHECK(bare.at(20, 100) == kSky && moon != kSky, "a violet sky and a moon (%08x %08x)", bare.at(20, 100), moon);
  const Spot disc = spot(bare.fb, moon);
  // (Its middle is at 61, but the rows above PLAY_TOP are never shown.)
  CHECK(std::abs(disc.x - 125) < 1.5 && std::abs(disc.y - 66) < 1.5, "the middle of what shows of the moon (%g, %g)", disc.x, disc.y);

  // One sheet at a time: overhead it hangs down to the horizon's upper edge,
  // below it rises to the lower one; between them the bare sky.
  auto rows = [](const View& v, int x) {
    std::pair<int, int> n{0, 0};
    for (int y = PLAY_TOP; y < PLAY_BOTTOM; ++y)
      if (v.at(x, y) != kSky) ++(y < 160 ? n.first : n.second);
    return n;
  };
  set_clouds(1, 0);
  const auto over = rows(View(r), 225);
  set_clouds(0, 1);
  const auto under = rows(View(r), 225);
  CHECK(over.first > 70 && over.first < 110 && over.second == 0, "the sheet overhead (%d, %d rows)", over.first, over.second);
  CHECK(under.first == 0 && under.second > 7 && under.second < 47, "the sheet below (%d, %d rows)", under.first, under.second);
  set_clouds(1, 1);
  View both(r);
  bool gaps = false;
  for (int x = 0; x < 256; ++x) gaps |= both.at(x, 5) == kSky && both.at(x, 6) == kSky;
  CHECK(!gaps, "cells meet without a gap");

  // They drift, and a wider view shows the same middle.
  set_table("top.cloud_plans", [] {
    std::vector<long long> v;
    for (int k = 0; k < 128; ++k) v.push_back((k * 5 / 3) % 3 ? 1 + k % 8 : 0);
    return v;
  }());
  View narrow(r), wide(r, 400);
  int same = 0;
  for (int y = 0; y < 150; ++y)
    for (int x = 0; x < 256; ++x) same += narrow.at(x, y) == wide.at(x + 72, y);
  CHECK(same > 256 * 150 * 97 / 100, "a wider view's middle is the original's (%d)", same);
  bool left = false, right = false;
  for (int y = 0; y < 100; ++y) left |= wide.at(4, y) != kSky, right |= wide.at(395, y) != kSky;
  CHECK(left && right, "and its sides are filled");
  const Framebuffer before = narrow.fb;
  for (int k = 0; k < 8; ++k) narrow.frame();
  int changed = 0;
  for (int y = 0; y < 110; ++y)
    for (int x = 0; x < 256; ++x) changed += narrow.at(x, y) != before.get(x, y);
  CHECK(changed > 500, "they move (%d)", changed);
  for (int k = 0; k < 9000; ++k) narrow.g.step(InputFrame{0});  // past where their counts wrap
  narrow.g.render(narrow.fb);

  // With pictures: a texel whose top bit is set is averaged with the sky, one
  // without hides it; and the moon's two palettes take turns.
  const std::filesystem::path dir = std::filesystem::temp_directory_path() / "requiem_keep_sky_test";
  set_clouds(1, 0);
  uint32_t seen[2] = {};
  for (int clear = 0; clear < 2; ++clear) {
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    write_set(dir / "top_keep_clouds.isprites", 8, 62, 30, 1);
    write_set(dir / "top_keep_moon.isprites", 1, 102, 124, 1);
    write_set(dir / "top_keep_tower.isprites", 1, 232, 128, 1);
    write_set(dir / "top_ovl1.isprites", 1, 1, 1, 0);
    std::ofstream f(dir / "top.palettes", std::ios::binary);
    f.write("RQPL", 4);
    auto u16 = [&](int v) { f.put(char(v & 0xFF)).put(char(v >> 8 & 0xFF)); };
    const std::pair<int, int> colours[] = {{0x46, 0x001F}, {0x47, 0x03E0}, {0x4A, 31 << 5 | (clear ? 0x8000 : 0)}, {0x4B, 31 << 5 | (clear ? 0x8000 : 0)}};
    u16(4), u16(0);
    for (const auto& [n, c] : colours) {
      u16(n), u16(0), u16(c);
      for (int k = 0; k < 14; ++k) u16(0);
    }
    f.close();
    View p(r, ORIGINAL_SCREEN_W, dir.string());
    seen[clear] = p.at(20, 30);
    if (clear) continue;
    set_clouds(0, 0);
    View m(r, ORIGINAL_SCREEN_W, dir.string());
    m.frame();  // (past the room's first look, which stays for a frame of play)
    const uint32_t one = m.at(125, 61);
    m.frame();
    const uint32_t two = m.at(125, 61);
    m.frame();
    CHECK(one != two && m.at(125, 61) == one && red(one) + red(two) == 255 && green(one) + green(two) == 255, "turn about (%08x %08x)", one, two);
    set_clouds(1, 0);
  }
  // (The second set may stand where the first did: its clouds are its own.)
  // Lit past full, the light stops at full before it is averaged.
  CHECK(red(seen[0]) == 0 && green(seen[0]) == 255 && blue(seen[0]) == 0, "a solid cloud (%08x)", seen[0]);
  CHECK(red(seen[1]) == 12 && green(seen[1]) == 127 && blue(seen[1]) == 20, "a clear one (%08x)", seen[1]);
  // Read again in place, as when a pack changes, a set shows its new pictures.
  View again(r, ORIGINAL_SCREEN_W, dir.string());
  const uint32_t first = again.at(20, 30);
  write_set(dir / "top_keep_clouds.isprites", 8, 62, 30, 0);
  std::string err;
  CHECK(again.g.load_sprite_sets(dir.string(), err), "%s", err.c_str());
  again.g.render(again.fb);
  CHECK(first == seen[1] && again.at(20, 30) == kSky, "the new clouds are see-through (%08x %08x)", first, again.at(20, 30));
  std::filesystem::remove_all(dir);
  clear_game_tables();
}

// The importer reads the pictures as the object's own room leaves them.
static void test_bank() {
  StageFile f;
  auto room = [&](int gfx, int layout, int tiles = 0) {
    StageFile::Room r;
    r.gfx = gfx, r.layout = layout, r.tile_set = tiles;
    f.rooms.push_back(r);
  };
  auto placed = [](int type) { StageFile::Placement p; p.type = type; return p; };
  f.layouts = {{placed(3)}, {placed(4), placed(26)}};
  room(5, 0), room(6, 1, 0xFF), room(0, 1), room(7, 9), room(4, 1), room(9, 1);
  CHECK(f.bank_with_object(26) == 3, "the first real room with it that loads a bank (%d)", f.bank_with_object(26));
  CHECK(f.bank_with_object(3) == 4 && f.bank_with_object(25) == -1, "others");
}

int main() {
  test_tower();
  test_clouds();
  test_bank();
  if (g_failures) { std::printf("%d check(s) failed\n", g_failures); return 1; }
  std::printf("all keep sky tests passed\n");
  return 0;
}
