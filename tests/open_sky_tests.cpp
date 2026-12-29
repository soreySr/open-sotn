// Checks of the skies seen past a wall's edge, at every place of the camera
// and in every width of the picture: the Outer Wall's (its sky begins at a
// place in the room, and the picture stops at the room's end while the
// original's screen moves on), its rain, the Clock Tower's clouds; and of the
// "Obtained" box, which is one blue. Rooms, pictures and numbers are made up;
// the first room is laid out like the Outer Wall's: a tower with a way in at
// its left, open sky right of it.
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <set>
#include <string>
#include <tuple>
#include <vector>

#include "requiem/castle_mechanisms.h"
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

// 4:3 of the original, the owner's screen (1.42 to 1), 16:9, wider, the widest.
static const int kWidths[] = {ORIGINAL_SCREEN_W, 300, 320, 342, 384, 426, 522, 576, 760, MAX_VIEW_W};
static const uint32_t kBrick = rgb(120, 40, 40), kBehind = rgb(3, 5, 7);

static void put16(std::ofstream& f, int v) { f.put(char(v & 0xFF)).put(char(v >> 8 & 0xFF)); }

// A set of one picture, all of colour 1.
static void write_picture(const fs::path& p, int w, int h) {
  std::ofstream f(p, std::ios::binary);
  f.write("RQIX", 4);
  put16(f, 2), put16(f, 0), put16(f, 0), put16(f, 1);
  for (const int v : {0, 0, w, h, 0}) put16(f, v);
  for (int k = 0; k < w * h; ++k) f.put(1);
}

// Palettes whose colours are all one.
static void write_palettes(const fs::path& p, const std::vector<int>& ids) {
  std::ofstream f(p, std::ios::binary);
  f.write("RQPL", 4);
  put16(f, int(ids.size())), put16(f, 0);
  for (const int id : ids) {
    put16(f, id);
    for (int k = 0; k < 16; ++k) put16(f, k ? 20 | 10 << 5 : 0);
  }
}
static bool is_sky(uint32_t c) { return red(c) > 150 && green(c) > 70 && green(c) < 100 && blue(c) == 0; }
static bool is_rain(uint32_t c) { return blue(c) == 0x4F && red(c) == green(c); }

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

constexpr int kTower = 272;  // its right edge

static Tileset& tiles() {
  static Tileset t = [] {
    Tileset s;
    s.pixels.assign(256, kBrick);
    return s;
  }();
  return t;
}

static Room room(const char* stage, int w, int h, int bricks) {
  Room r;
  r.stage = stage;
  r.id = std::string(stage) + "_90";
  r.width = w * 16, r.height = h * 16;
  r.tiles = &tiles();
  r.codes.assign(size_t(r.width * r.height), 0);
  r.fg.assign(r.codes.size(), 0);
  for (int y = 0; y < r.height; ++y)
    for (int x = 0; x < bricks / 16; ++x) r.fg[size_t(y * r.width + x)] = 1;
  return r;
}

struct View {
  Game g;
  Framebuffer fb;
  View(const Room& r, int width, const fs::path& sprites) {
    g.set_view_width(width);
    g.set_debug_overlay(false);
    std::string err;
    if (!sprites.empty()) CHECK(g.load_sprite_sets(sprites.string(), err), "%s", err.c_str());
    g.set_room(r);
  }
  void at(int x, int y, int frames = 1) {
    for (int k = 0; k < frames; ++k) g.place_player(x, y), g.step(InputFrame{0});
    g.render(fb);
  }
  int left() const { return g.camera_x() - g.view_offset(); }
};

// Which of row y's columns are none of `good`, from the room's x `from` to
// `to`; what is in front of the picture (he, the display) lies elsewhere.
static int bare(const View& v, int y, int from, int to, bool (*good)(uint32_t)) {
  int n = 0;
  for (int x = std::max(0, from - v.left()); x < std::min(v.fb.width(), to - v.left()); ++x) n += !good(v.fb.get(x, y));
  return n;
}

static void test_outer_wall(const fs::path& dir) {
  write_palettes(dir / "no1.palettes", {0x3C, 0xF8, 0xF9, 0xFF, 0xFA, 0xFB, 0x45, 0x46, 0x3A, 0x3B, 0xFE});
  for (const auto& [name, w, h] : {std::tuple{"sky_sea", 128, 48}, {"sky_glow", 4, 38}, {"sky_night", 5, 51}, {"sky_moon", 88, 96}, {"sky_clouds", 128, 104}, {"ovl1", 1, 1}})
    write_picture(dir / (std::string("no1_") + name + ".isprites"), w, h);
  // Open from the tower's edge; from a place further on, with a strip before it.
  fill_table("no1.sky_spans", {kTower, 0x7000, 544, 240, 528, 240, 0, 0x7000, 400, 240, 256, 0x7000});
  fill_table("no1.sky_looks", {1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, red(kBehind), green(kBehind), blue(kBehind), 0});
  fill_table("no1.rain_angles", {0xB80});
  fill_table("no1.rain_lengths", {40});
  const auto wet = [](uint32_t c) { return c != kBehind && c != kBrick; };  // (rain, and the moon at its dimmest, included)
  for (const int weather : {0, 1})
    for (const int w : kWidths) {
      Room r = room("no1", 5, 3, kTower);
      r.objects = {{"ow_sky", 150, 300, 0}, {"ow_weather", 160, 300, 0}};
      View v(r, w, dir);
      CastleFlags f;
      f.no1_weather = weather;
      v.g.set_castle_flags(f);
      v.at(20, 300, 60);
      // In from the door, across the room and back, 3 px a frame.
      int missing = 0, worst = 0, over = 0, shown = 0;
      std::vector<int> drops(size_t(r.pixel_width() / 32), 0), seen(drops);
      const auto look = [&](int x) {
        v.at(x, 300);
        int n = 0;
        // The clouds or the night's glow, the horizon's or the clouds, the sea
        // (he stands at rows 112 to 160, a line of words at 218).
        for (const int y : {60, weather ? 100 : 168, 184, 200, 208}) n += bare(v, y, kTower, r.pixel_width(), +wet);
        missing += n, worst = std::max(worst, n);
        over += bare(v, 200, 0, kTower, +[](uint32_t c) { return c == kBrick; });
        shown += v.left() + w > kTower;
        for (int px = 0; px < w; ++px) {
          const int at = v.left() + px;
          if (at < 0 || at >= r.pixel_width()) continue;
          ++seen[size_t(at / 32)];
          for (const int y : {60, 200, 208}) drops[size_t(at / 32)] += is_rain(v.fb.get(px, y));
        }
      };
      for (int x = 20; x < r.pixel_width() - 20; x += 3) look(x);
      for (int x = r.pixel_width() - 20; x > 20; x -= 3) look(x);
      CHECK(shown > 100 && !missing, "weather %d, %d wide: sky right up to the tower and the edge (%d px bare, %d at worst)", weather, w, missing, worst);
      CHECK(!over, "weather %d, %d wide: the tower is in front (%d px)", weather, w, over);
      // As much rain over every stretch of the sky as over the others.
      int least = 1 << 30, most = 0;
      for (size_t k = size_t(kTower / 32 + 2); k + 2 < drops.size(); ++k) {
        const int rate = seen[k] ? drops[k] * 10000 / seen[k] : 0;
        least = std::min(least, rate), most = std::max(most, rate);
      }
      CHECK(weather ? !most : least > 0 && least * 5 > most, "weather %d, %d wide: rain all over (%d to %d)", weather, w, least, most);
    }
  // An opening of two parts, whose places in the room hold at every camera and
  // width; what is between is sky only where the original's screen has both.
  for (const int w : kWidths) {
    Room r = room("no1", 5, 3, 0);
    r.objects = {{"ow_sky", 150, 300, 1}};
    View v(r, w, dir);
    v.at(20, 300, 60);
    int wrong = 0, joined = 0;
    for (int x = 20; x < r.pixel_width() - 20; x += 5) {
      v.at(x, 300);
      const int sx = v.g.scenery_x();
      const bool both = 544 < sx + ORIGINAL_SCREEN_W && 240 + 32 > sx;
      joined += both;
      for (int px = 0; px < w; ++px) {
        const int at = v.left() + px;
        const bool part = (at >= 240 && at <= 272) || at >= 544;
        if (at < 0 || at >= r.pixel_width()) continue;
        wrong += is_sky(v.fb.get(px, 208)) != (part || (both && at > 240));
      }
    }
    CHECK(!wrong, "%d wide: two parts (%d px wrong)", w, wrong);
  }
  // Lower down it is open all along.
  for (const int w : kWidths) {
    Room r = room("no1", 5, 4, 0);
    r.objects = {{"ow_sky", 150, 700, 2}};
    View v(r, w, dir);
    v.at(20, 700, 120);
    int missing = 0;
    for (int x = 20; x < r.pixel_width() - 20; x += 40) v.at(x, 700), missing += bare(v, 208, 0, r.pixel_width(), +is_sky);
    CHECK(v.g.camera_y() > 0x1B0 && !missing, "%d wide: open from end to end (%d px bare)", w, missing);
  }
}

// The clouds drift: at no moment do they leave a side of the picture bare.
static void test_clock_tower(const fs::path& dir) {
  write_palettes(dir / "nz1.palettes", {0});
  write_picture(dir / "nz1_clouds.isprites", 128, 128);
  write_picture(dir / "nz1_ovl1.isprites", 1, 1);
  for (const int w : kWidths) {
    Room r = room("nz1", 5, 3, 0);
    r.objects = {{"clouds", 300, 300, 0}};
    View v(r, w, dir);
    int missing = 0;
    for (int k = 0; k < 200; ++k) v.at(300, 300), missing += k ? bare(v, 60, 0, r.pixel_width(), +is_sky) : 0;
    CHECK(!missing, "%d wide: clouds from side to side (%d px bare)", w, missing);
  }
}

// The box: one colour at every moment of its opening, and once open the same
// one whatever lies behind it, edges of floors and walls included.
static void test_relic_box() {
  for (const int w : {ORIGINAL_SCREEN_W, 342, 426, 760}) {
    std::set<uint32_t> open;
    for (const int kind : {0, 1, 2}) {
      Room r = room("test", 5, 1, kind == 1 ? 5 * 256 : 0);
      if (kind == 2)  // a floor's edge right behind it, and a wall's
        for (int y = 0; y < r.height; ++y)
          for (int x = 0; x < r.width; ++x) r.fg[size_t(y * r.width + x)] = uint16_t(y >= 10 && x % 7 < 4);
      r.objects = {{"relic_orb", 640, 60, 3}};
      View v(r, w, {});
      std::vector<Framebuffer> frames;
      v.at(500, 60, 60);
      for (int k = 0; k < 130; ++k) v.at(k ? 600 : 640, 60), frames.push_back(v.fb);
      int boxes = 0, mixed = 0, green_ones = 0;
      for (size_t k = 0; k < frames.size(); ++k) {
        // What differs from the room about the picture's middle is the box.
        // (He is above it; the last frame shows the room without it.)
        std::set<uint32_t> shades;
        const Framebuffer &now = frames[k], &after = frames.back();
        const int mid = w / 2;
        int cells = 0;
        for (const int from : {156, 172})  // over the letters and under them
          for (int y = from; y < from + 6; ++y)
            for (int x = mid - 94; x < mid + 94; ++x)
              if (now.get(x, y) != after.get(x, y)) ++cells, shades.insert(now.get(x, y));
        if (!cells) continue;
        ++boxes;
        if (kind < 2) mixed += shades.size() != 1;
        if (cells == 12 * 188 && k > 20) {
          mixed += shades.size() != 1;
          open.insert(shades.begin(), shades.end());
        }
        for (const uint32_t c : shades) green_ones += kind == 0 && (green(c) || red(c));
      }
      CHECK(boxes > 100, "%d wide, room %d: there (%d frames)", w, kind, boxes);
      CHECK(!mixed && !green_ones, "%d wide, room %d: one blue (%d frames of more, %d not blue)", w, kind, mixed, green_ones);
    }
    CHECK(open.size() == 1, "%d wide: the same blue in every room (%zu)", w, open.size());
    for (const uint32_t c : open) CHECK(!red(c) && !green(c) && blue(c) >= 40 && blue(c) <= 80, "a dark blue: %06x", c & 0xFFFFFF);
  }
}

int main() {
  const fs::path dir = fs::temp_directory_path() / "requiem_open_sky_tests";
  fs::remove_all(dir);
  fs::create_directories(dir);
  test_outer_wall(dir);
  test_clock_tower(dir);
  test_relic_box();
  fs::remove_all(dir);
  clear_game_tables();
  if (g_failures) { std::printf("%d open sky checks failed\n", g_failures); return 1; }
  std::puts("open sky checks passed");
  return 0;
}
