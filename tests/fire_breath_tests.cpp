// The breath of the Bone Pillar and of the Fishhead: a flame with pictures of
// its own, which the importer cuts from its page and which are stretched over
// a shape. The pillar's were taken from its own set, where the frames of the
// same numbers are its skulls; the Fishhead's was a plain box, and stayed so
// while its embers rose; its bubbles were solid dots. The disc, its pictures and colours are made up.
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "made_disc.h"
#include "requiem/disc_image.h"
#include "requiem/enemy.h"
#include "requiem/framebuffer.h"
#include "requiem/game.h"
#include "requiem/game_tables.h"
#include "requiem/import_gfx.h"
#include "requiem/importer.h"
#include "requiem/json.h"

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

using Bytes = std::vector<uint8_t>;
constexpr uint32_t kBase = 0x80180000;
constexpr int kPictures = 11, kFarEnd = 12, kOther = 13, kSkull = 14;  // colours 1 to 11: the flame's picture of that number
constexpr int kW = 32, kH = 16;                                        // a flame's picture, four in a row on the page

// Who breathes: where, off which set, and the shape's corners as it looks left
// (`up`: right), of which only some points are asked about here.
struct Breath {
  EnemyKind kind;
  const char *stage, *table;
  int own_set, flame_set, object, id, palette, flame_palette;
  bool shared;  // its page is the game's own, 128 px to the right on it; else its room's bank has it
  int middle[2][2];  // from its place to the middle of the picture, looking left and right
  const char* config;
};
static const Breath kBreaths[] = {
    {EnemyKind::BonePillarFire, "dai", "dai.pillar_flame", 5, 6, 41, 0x0B8, 0x216, 0x221, false, {{-26, 28}, {30, -20}}, "[19, 41]"},
    {EnemyKind::FishheadFlame, "no4", "no4.fishhead_breath", 4, 5, 63, 0x117, 0x2D0, 0x2E0, true, {{-32, -2}, {32, -2}}, "[30, 63, 128]"},
};

static void put(Bytes& b, size_t at, uint32_t v, int n = 4) {
  if (b.size() < at + size_t(n)) b.resize(at + size_t(n), 0);
  for (int k = 0; k < n; ++k) b[at + size_t(k)] = uint8_t(v >> (8 * k));
}

// What the page of flames holds at (u, v): picture n in colour n, its first
// four columns (the far end) in another, a hole in its middle.
static int flame_texel(int u, int v) {
  const int n = v / kH * 4 + u / kW + 1, x = u % kW, y = v % kH;
  if (n > kPictures) return 0;
  if (x < 4) return kFarEnd;
  return x >= 12 && x < 20 && y >= 6 && y < 10 ? 0 : n;
}

// The page's quarter with the flames, 4 bits a pixel.
static uint8_t flame_byte(int i) { return uint8_t(flame_texel(i % 64 * 2, i / 64) | flame_texel(i % 64 * 2 + 1, i / 64) << 4); }

// Two rooms, each with a bank of its own: the first has something else where
// the second, the pillar's, has the flames; both have the skulls.
static Bytes stage_program(const Breath& who) {
  Bytes b;
  put(b, 0x10, kBase + 0x100), put(b, 0x14, kBase + 0x200), put(b, 0x1C, kBase + 0x180);
  put(b, 0x20, kBase + 0x1C0), put(b, 0x24, kBase + 0x300);
  for (uint32_t k = 0; k < 2; ++k) put(b, 0x106 + k * 8, k + 1, 1), put(b, 0x107 + k * 8, k, 1);
  put(b, 0x110, 0x40);
  put(b, 0x1C4, 0);
  // Where things stand: something else in the first room, who breathes in the second.
  for (uint32_t k = 0; k < 2; ++k) {
    size_t at = 0x700 + k * 0x40;
    put(b, 0x180 + k * 4, kBase + uint32_t(at));
    for (const int v : {-2, -2, 0, 0, 0, 100, 100, k ? who.object : 27, 0, 0, -1, -1, 0, 0, 0}) put(b, at, uint32_t(v) & 0xFFFF, 2), at += 2;
  }
  // Its own set, the skulls, and the flames', with pictures 1 to 11 each. A
  // flame's part names a page of no meaning, every trim and both flips.
  for (uint32_t s = 0; s < 2; ++s) {
    const uint32_t list = 0x400 + s * 0x100;
    put(b, 0x200 + uint32_t(s ? who.flame_set : who.own_set) * 4, kBase + list);
    for (int n = 1; n <= kPictures; ++n) {
      size_t at = 0x2000 + s * 0x400 + size_t(n) * 0x20;
      put(b, list + uint32_t(n) * 4, kBase + uint32_t(at));
      const int u = s ? (n - 1) % 4 * kW : 0, v = s ? (n - 1) / 4 * kH : 0;
      for (const int w : {1, s ? 0x3F : 0, -16, -8, kW, kH, 0, s ? 7 : 0, u, v, u + kW, v + kH}) put(b, at, uint32_t(w) & 0xFFFF, 2), at += 2;
    }
    put(b, list + (kPictures + 1) * 4, 1);  // the list's end
  }
  put(b, 0x2FF, 0, 1);
  put(b, 0x308, 1);
  for (uint32_t g = 0; g < 2; ++g) {
    size_t at = 0x600 + g * 0x40;
    put(b, 0x300 + g * 4, kBase + uint32_t(at));
    put(b, at, 1), at += 4;  // raw, 4 bits a pixel
    for (uint32_t k = 0; k < 2; ++k) {
      const uint32_t data = 0x4000 + (g * 2 + k) * 0x2000;
      put(b, at, (k ? 0xC0u : 0xA0u) << 16 | 0x100), put(b, at + 4, 128 << 16 | 128), put(b, at + 8, kBase + data), at += 12;
      put(b, data + 0x1FFC, 0);
      for (int i = 0; i < 0x2000; ++i) {
        b[data + size_t(i)] = k == 0 ? kSkull * 0x11 : g == 0 || who.shared ? kOther * 0x11 : flame_byte(i);
      }
    }
    put(b, at, 0xFFFFFFFF);
  }
  return b;
}

// Everything the importer makes of it, with colours of our own: red full, the
// colour's number in green; none of the creature's own palette is like that.
static void make_pack(const fs::path& dir, const Breath& who) {
  fs::remove_all(dir);
  fs::create_directories(dir / "content" / "importer");
  std::ofstream(dir / "content" / "importer" / "rooms.json")
      << R"({"palette_table": "0x90", "dra": {"game_block_x": "0x800A0000", "gfx_lists": "0x800A0000"}})";
  std::ofstream(dir / "content" / "importer" / "sprites.json") << R"({"header": {"sprite_banks": "0x14", "gfx_banks": "0x24"},
      "dra_sprite_banks": "0x800A0000", "dra_sets_with": "none", "dra_sets": {}, "object_sets": {"dra": {}, "stages": {}, "stage_max_frames": 8},
      "stages": {")" << who.stage << R"(": {"sets": {")" << who.own_set << R"(": [null, "0x49"]}, "stretched_sets": {")" << who.flame_set
      << "\": " << who.config << "}}}}";
  // The game's own graphics: its first block is the right half of page 30.
  Bytes dra(0x100, 0), game(0x42000, 0);
  put(dra, 0, 928, 2);
  for (int i = 0; i < 0x2000; ++i) game[size_t(i)] = who.shared ? flame_byte(i) : uint8_t(kOther * 0x11);
  std::string up(who.stage);
  for (char& c : up) c = char(std::toupper(static_cast<unsigned char>(c)));
  DiscImage disc;
  std::string err;
  CHECK(disc.open(make_disc(dir / "disc", {{"DRA.BIN", dra}, {"BIN/F_GAME.BIN", game}, {"ST/" + up + "/" + up + ".BIN", stage_program(who)},
                                           {"ST/" + up + "/F_" + up + ".BIN", Bytes(0x40000, 0)}}), err), "%s", err.c_str());
  CHECK(import_sprite_sets(disc, (dir / "content").string(), (dir / "pack").string(), err), "%s", err.c_str());
  std::vector<uint16_t> flame(16, 0);
  for (int k = 1; k < 16; ++k) flame[size_t(k)] = uint16_t(31 | k << 6);
  std::vector<std::pair<int, std::vector<uint16_t>>> colours{{who.flame_palette, flame}};
  for (int k = 0; k < 5; ++k) colours.push_back({who.palette + k, std::vector<uint16_t>(16, 0x7C1F)});
  CHECK(write_palettes((dir / "pack" / "sprites" / (std::string(who.stage) + ".palettes")).string(), colours), "palettes");
}

static Room hall(const std::string& stage) {
  std::string text = "name t\n---\n";
  for (int y = 0; y < 16; ++y) {
    std::string row(16, y < 1 || y >= 14 ? '#' : '.');
    row.front() = row.back() = '#';
    if (y == 13) row[13] = 'P';
    text += row + "\n";
  }
  Room r;
  std::string err;
  CHECK(parse_room_text(text, r, err), "%s", err.c_str());
  r.stage = stage;
  r.id = stage + "_90";
  return r;
}

// Which of the flame's colours a dot is, or 0.
static int flame_colour(uint32_t c) {
  for (int k = 1; k < 16; ++k)
    if ((c & 0xFFFFFF) == (psx_rgb(uint16_t(31 | k << 6)) & 0xFFFFFF)) return k;
  return 0;
}

// A breath from its first frame to its last: each picture in its turn, in the
// flame's colours, its far end away from the mouth and its holes left open;
// then its embers, nothing but dots of light. No frame between goes bare.
static void test_breath(const Breath& who) {
  const fs::path dir = fs::temp_directory_path() / "requiem_fire_breath_test";
  make_pack(dir, who);
  for (GameTableBase* t : game_tables())
    if (std::string(t->id()) == who.table) {
      std::vector<long long> play;
      for (int n = 1; n <= kPictures; ++n) play.push_back(3), play.push_back(n);
      play.push_back(0xFF);
      play.resize(t->ints(), 0);
      CHECK(t->set(play), "the flame's table");
    }
  for (const bool right : {false, true}) {
    Game g;
    g.set_view_width(256);
    g.set_debug_overlay(false);
    std::string err;
    CHECK(g.load_sprite_sets((dir / "pack" / "sprites").string(), err), "%s", err.c_str());
    Game::StageData data;
    data.einit = {{0x8000 | who.own_set, 0, 0x49, who.palette, who.id}};
    g.set_stage_data(who.stage, data);
    g.set_room(hall(who.stage));
    for (int f = 0; f < 3; ++f) g.step(InputFrame{0});
    Framebuffer before;
    g.render(before);
    g.spawn_enemy(who.kind, 110, 120);
    std::vector<int> shown;
    int frames = 0, ember_frames = 0, bare = 0;
    bool good = true;
    for (int f = 0; f < 120 && good; ++f) {
      for (Enemy& e : const_cast<std::vector<Enemy>&>(g.enemies())) e.flip = right;
      g.step(InputFrame{0});
      if (g.enemies().empty()) break;
      const Enemy& e = g.enemies().front();
      Framebuffer fb;
      g.render(fb);
      const int mouth = fx_floor(e.x) - g.view_x();
      int own = 0, wrong = 0, far_end = 0, astray = 0, changed = 0, darker = 0;
      for (int sy = 0; sy < fb.height(); ++sy)
        for (int sx = 0; sx < fb.width(); ++sx) {
          const uint32_t c = fb.get(sx, sy), was = before.get(sx, sy);
          if (c == was) continue;
          const int k = flame_colour(c), out = right ? sx - mouth : mouth - sx;
          ++changed;
          own += k == e.frame;
          far_end += k == kFarEnd;
          wrong += k != e.frame && k != kFarEnd;
          astray += k == kFarEnd && out < 36;
          darker += red(c) < red(was) || green(c) < green(was) || blue(c) < blue(was);
        }
      bare += changed == 0;
      if (changed <= 16) {  // the embers
        ++ember_frames;
        good = darker == 0 && frames > 0;
        if (!good) std::printf("%s, right %d, frame %d: %d embers, %d of them darker than what is behind\n", who.stage, right, f, changed, darker);
        continue;
      }
      ++frames;
      const int hx = mouth + who.middle[right][0], hy = fx_floor(e.y) - g.camera_y() + who.middle[right][1];
      const bool open = fb.get(hx, hy) == before.get(hx, hy);
      good = own >= 800 && !wrong && far_end >= 100 && !astray && open && !ember_frames;
      if (!good)
        std::printf("%s, right %d, frame %d, picture %d: %d dots its own, %d not, far end %d (%d astray), hole %d\n", who.stage, right, f, e.frame,
                    own, wrong, far_end, astray, open);
      if (shown.empty() || shown.back() != e.frame) shown.push_back(e.frame);
    }
    CHECK(good, "%s, right %d: the flame isn't drawn from its picture, or its embers aren't light", who.stage, right);
    CHECK(frames >= 33 && frames <= 35 && int(shown.size()) == kPictures, "%s, right %d: %d pictures in %d frames", who.stage, right, int(shown.size()), frames);
    CHECK(ember_frames >= 45 && ember_frames <= 48 && bare == 0, "%s, right %d: embers for %d frames, %d bare", who.stage, right, ember_frames, bare);
  }
  fs::remove_all(dir);
}

// A Fishhead's bubble over a wall that isn't black: one dot, lighter than the
// wall in each colour by what that has left, and then gone.
static void test_bubble() {
  Game g;
  g.set_view_width(256);
  g.set_debug_overlay(false);
  g.set_room(hall("no4"));
  for (int f = 0; f < 3; ++f) g.step(InputFrame{0});
  Framebuffer before;
  g.render(before);
  g.spawn_enemy(EnemyKind::FishheadBubble, 110, 120);
  for (Enemy& e : const_cast<std::vector<Enemy>&>(g.enemies())) e.half_w = e.half_h = 0, e.vx = e.vy = 0;  // as a head makes one
  int frames = 0;
  for (int f = 1; f <= 60; ++f) {
    g.step(InputFrame{0});
    if (g.enemies().empty()) break;
    Framebuffer fb;
    g.render(fb);
    int dots = 0, wrong = 0;
    for (int y = 0; y < fb.height(); ++y)
      for (int x = 0; x < fb.width(); ++x) {
        const uint32_t c = fb.get(x, y), was = before.get(x, y);
        if (c == was) continue;
        ++dots;
        const auto left = [f](int from) { return std::max(0, from - 4 * f); };
        wrong += red(c) != std::min(255, red(was) + left(0x60)) || green(c) != std::min(255, green(was) + left(0x40)) ||
                 blue(c) != std::min(255, blue(was) + left(0xC0));
      }
    ++frames;
    CHECK(dots == 1 && wrong == 0, "frame %d: %d dots, %d not the bubble's light", f, dots, wrong);
  }
  CHECK(frames == 47, "a bubble for %d frames", frames);
}

// What the importer is told of each.
static void test_named() {
  std::ifstream f(fs::path(REQUIEM_CONTENT_DIR) / "importer" / "sprites.json", std::ios::binary);
  Json sprites;
  std::string err;
  CHECK(parse_json(std::string((std::istreambuf_iterator<char>(f)), {}), sprites, err), "%s", err.c_str());
  for (const Breath& who : kBreaths) {
    const Json& set = sprites["stages"][who.stage]["stretched_sets"][std::to_string(who.flame_set)];
    std::string got;
    for (const Json& v : set.a) got += (got.empty() ? "[" : ", ") + std::to_string(v.as_int());
    CHECK(got + "]" == who.config, "%s: %s]", who.stage, got.c_str());
  }
}

int main() {
  for (const Breath& who : kBreaths) test_breath(who);
  test_bubble();
  test_named();
  if (g_failures) std::printf("%d failures\n", g_failures);
  else std::printf("all fire breath tests passed\n");
  return g_failures != 0;
}
