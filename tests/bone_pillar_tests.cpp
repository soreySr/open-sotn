// The Bone Pillar's breath: a flame with pictures of its own, which the
// importer cuts from the pillar's room and which are stretched over a slant.
// They were taken from the pillar's own set, where the frames of the same
// numbers are its skulls. The disc, its pictures and colours are made up.
#include <algorithm>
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
constexpr int kPillarPalette = 0x216, kFlamePalette = 0x221;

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

// Two rooms, each with a bank of its own: the first has something else where
// the second, the pillar's, has the flames; both have the skulls.
static Bytes chapel_program() {
  Bytes b;
  put(b, 0x10, kBase + 0x100), put(b, 0x14, kBase + 0x200), put(b, 0x1C, kBase + 0x180);
  put(b, 0x20, kBase + 0x1C0), put(b, 0x24, kBase + 0x300);
  for (uint32_t k = 0; k < 2; ++k) put(b, 0x106 + k * 8, k + 1, 1), put(b, 0x107 + k * 8, k, 1);
  put(b, 0x110, 0x40);
  put(b, 0x1C4, 0);
  // Where things stand: a bell in the first room, the pillar in the second.
  for (uint32_t k = 0; k < 2; ++k) {
    size_t at = 0x700 + k * 0x40;
    put(b, 0x180 + k * 4, kBase + uint32_t(at));
    for (const int v : {-2, -2, 0, 0, 0, 100, 100, k ? 41 : 27, 0, 0, -1, -1, 0, 0, 0}) put(b, at, uint32_t(v) & 0xFFFF, 2), at += 2;
  }
  // Set 5, the skulls, and set 6, the flames, with pictures 1 to 11 each. A
  // flame's part names a page of no meaning, every trim and both flips.
  for (uint32_t s = 0; s < 2; ++s) {
    const uint32_t list = 0x400 + s * 0x100;
    put(b, 0x200 + (5 + s) * 4, kBase + list);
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
        const auto texel = [&](int u) { return k == 0 ? kSkull : g == 0 ? kOther : flame_texel(u, i / 64); };
        b[data + size_t(i)] = uint8_t(texel(i % 64 * 2) | texel(i % 64 * 2 + 1) << 4);
      }
    }
    put(b, at, 0xFFFFFFFF);
  }
  return b;
}

// Everything the importer makes of it, with colours of our own: red full, the
// colour's number in green; none of the pillar's own palette is like that.
static void make_pack(const fs::path& dir) {
  fs::remove_all(dir);
  fs::create_directories(dir / "content" / "importer");
  std::ofstream(dir / "content" / "importer" / "rooms.json")
      << R"({"palette_table": "0x90", "dra": {"game_block_x": "0x800A0000", "gfx_lists": "0x800A0000"}})";
  std::ofstream(dir / "content" / "importer" / "sprites.json") << R"({"header": {"sprite_banks": "0x14", "gfx_banks": "0x24"},
      "dra_sprite_banks": "0x800A0000", "dra_sets_with": "none", "dra_sets": {}, "object_sets": {"dra": {}, "stages": {}, "stage_max_frames": 8},
      "stages": {"dai": {"sets": {"5": [null, "0x49"]}, "stretched_sets": {"6": [19, 41]}}}})";
  DiscImage disc;
  std::string err;
  CHECK(disc.open(make_disc(dir / "disc", {{"DRA.BIN", Bytes(0x100, 0)}, {"BIN/F_GAME.BIN", Bytes(0x42000, 0)},
                                           {"ST/DAI/DAI.BIN", chapel_program()}, {"ST/DAI/F_DAI.BIN", Bytes(0x40000, 0)}}), err), "%s", err.c_str());
  CHECK(import_sprite_sets(disc, (dir / "content").string(), (dir / "pack").string(), err), "%s", err.c_str());
  std::vector<uint16_t> flame(16, 0);
  for (int k = 1; k < 16; ++k) flame[size_t(k)] = uint16_t(31 | k << 6);
  std::vector<std::pair<int, std::vector<uint16_t>>> colours{{kFlamePalette, flame}};
  for (int k = 0; k < 5; ++k) colours.push_back({kPillarPalette + k, std::vector<uint16_t>(16, 0x7C1F)});
  CHECK(write_palettes((dir / "pack" / "sprites" / "dai.palettes").string(), colours), "palettes");
}

static Room hall() {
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
  r.stage = "dai";
  r.id = "dai_90";
  return r;
}

// Which of the flame's colours a dot is, or 0.
static int flame_colour(uint32_t c) {
  for (int k = 1; k < 16; ++k)
    if ((c & 0xFFFFFF) == (psx_rgb(uint16_t(31 | k << 6)) & 0xFFFFFF)) return k;
  return 0;
}

// A breath from its first frame to its last: each picture in its turn, in the
// flame's colours, its far end away from the skull and its holes left open.
static void test_breath() {
  const fs::path dir = fs::temp_directory_path() / "requiem_bone_pillar_test";
  make_pack(dir);
  for (GameTableBase* t : game_tables())
    if (t->id() == "dai.pillar_flame") {
      std::vector<long long> play;
      for (int n = 1; n <= kPictures; ++n) play.push_back(3), play.push_back(n);
      play.resize(t->ints(), 0);
      CHECK(t->set(play), "the flame's table");
    }
  for (const bool up : {false, true}) {
    Game g;
    g.set_view_width(256);
    g.set_debug_overlay(false);
    std::string err;
    CHECK(g.load_sprite_sets((dir / "pack" / "sprites").string(), err), "%s", err.c_str());
    Game::StageData chapel;
    chapel.einit = {{0x8005, 0, 0x49, kPillarPalette, 0x0B8}};
    g.set_stage_data("dai", chapel);
    g.set_room(hall());
    for (int f = 0; f < 3; ++f) g.step(InputFrame{0});
    Framebuffer before;
    g.render(before);
    const int x = 110, y = 120;
    g.spawn_enemy(EnemyKind::BonePillarFire, x, y);
    std::vector<int> shown;
    int bad = 0, frames = 0;
    for (int f = 0; f < 60; ++f) {
      auto& all = const_cast<std::vector<Enemy>&>(g.enemies());
      for (Enemy& e : all) e.flip = up;
      g.step(InputFrame{0});
      if (g.enemies().empty() || g.enemies().front().step != 1) break;
      ++frames;
      const Enemy& e = g.enemies().front();
      Framebuffer fb;
      g.render(fb);
      const int mouth = fx_floor(e.x) - g.view_x();
      int own = 0, wrong = 0, far_end = 0, astray = 0;
      for (int sy = 0; sy < fb.height(); ++sy)
        for (int sx = 0; sx < fb.width(); ++sx) {
          if (fb.get(sx, sy) == before.get(sx, sy)) continue;
          const int k = flame_colour(fb.get(sx, sy)), out = up ? sx - mouth : mouth - sx;
          own += k == e.frame;
          far_end += k == kFarEnd;
          wrong += k != e.frame && k != kFarEnd;
          astray += k == kFarEnd && out < 36;
        }
      // The picture's middle, a hole, lies on the line its two triangles share.
      const int hx = mouth + (up ? 30 : -26), hy = fx_floor(e.y) - g.camera_y() + (up ? -20 : 28);
      const bool open = fb.get(hx, hy) == before.get(hx, hy);
      bad += own < 800 || wrong || far_end < 100 || astray || !open;
      if (shown.empty() || shown.back() != e.frame) shown.push_back(e.frame);
      if (bad == 1) std::printf("up %d, picture %d: %d dots its own, %d not, far end %d (%d astray), hole %d\n", up, e.frame, own, wrong, far_end, astray, open);
      if (bad) break;
    }
    CHECK(bad == 0, "up %d: the flame isn't drawn from its picture", up);
    CHECK(frames >= 30 && int(shown.size()) == kPictures, "up %d: %d pictures in %d frames", up, int(shown.size()), frames);
  }
  fs::remove_all(dir);
}

// What the importer is told of it: the page, and the pillar's own number.
static void test_named() {
  std::ifstream f(fs::path(REQUIEM_CONTENT_DIR) / "importer" / "sprites.json", std::ios::binary);
  Json sprites;
  std::string err;
  CHECK(parse_json(std::string((std::istreambuf_iterator<char>(f)), {}), sprites, err), "%s", err.c_str());
  const Json& set = sprites["stages"]["dai"]["stretched_sets"]["6"];
  CHECK(set.a.size() == 2 && set.a[0].as_int() == 19 && set.a[1].as_int() == 41, "the flame's page and its room");
}

int main() {
  test_breath();
  test_named();
  if (g_failures) std::printf("%d failures\n", g_failures);
  else std::printf("all bone pillar tests passed\n");
  return g_failures != 0;
}
