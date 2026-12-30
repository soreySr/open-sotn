// The Hunting Girl's spirit, the picture that glows about her and that starts
// out of her at a blow. It was cut from whichever graphics bank first fills
// her place in video memory, which can be another creature's, and it took the
// colours of the flash while a blow made her flash. And a streak of her sword
// that a blow cut short stayed in the air. The disc, its pictures, colours
// and numbers are made up.
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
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
constexpr int kId = 0x0E3, kFlashA = 0x170, kFlashB = 0x172;
constexpr int kNearEdge = 6, kOther = 13, kBody = 14;  // colours 1 to 5: the spirit of that number

// Where she is met: her set, the number of her object, her colours (the
// spirit's are the ones before).
struct Place {
  const char* stage;
  int set, object, palette;
};
static const Place kPlaces[] = {{"dai", 12, 61, 0x232}, {"are", 10, 58, 0x21D}};

// The five spirits: where on the page, how large, and where from her.
struct Spirit { int u, v, w, h, x, y; };
static const Spirit kSpirits[5] = {{0, 0, 20, 30, 6, -20}, {24, 0, 20, 30, -9, -30}, {48, 0, 24, 20, -30, -12}, {0, 40, 31, 45, -20, -10}, {40, 40, 37, 25, -28, -30}};
static bool hole(const Spirit& s, int x, int y) { return x >= s.w / 2 && x < s.w / 2 + 3 && y >= 8 && y < 11; }

static void put(Bytes& b, size_t at, uint32_t v, int n = 4) {
  if (b.size() < at + size_t(n)) b.resize(at + size_t(n), 0);
  for (int k = 0; k < n; ++k) b[at + size_t(k)] = uint8_t(v >> (8 * k));
}

// Her quarter of the page: each spirit in its colour, the edge nearest her
// column 0 in another, a hole in it; and her own picture, a small block.
static int texel(int u, int v) {
  if (u >= 112 && v < 8) return kBody;
  for (int n = 0; n < 5; ++n) {
    const Spirit& s = kSpirits[n];
    const int x = u - s.u, y = v - s.v;
    if (x >= 0 && y >= 0 && x < s.w && y < s.h) return hole(s, x, y) ? 0 : x < 3 ? kNearEdge : n + 1;
  }
  return 0;
}

// Two rooms, each with a bank of its own: the first has something else in her
// quarter of the page, she is in the second.
static Bytes stage_program(const Place& where) {
  Bytes b;
  put(b, 0x10, kBase + 0x100), put(b, 0x14, kBase + 0x200), put(b, 0x1C, kBase + 0x180);
  put(b, 0x20, kBase + 0x1C0), put(b, 0x24, kBase + 0x300);
  for (uint32_t k = 0; k < 2; ++k) put(b, 0x106 + k * 8, k + 1, 1), put(b, 0x107 + k * 8, k, 1);
  put(b, 0x110, 0x40);
  put(b, 0x1C4, 0);
  for (uint32_t k = 0; k < 2; ++k) {
    size_t at = 0x700 + k * 0x40;
    put(b, 0x180 + k * 4, kBase + uint32_t(at));
    for (const int v : {-2, -2, 0, 0, 0, 100, 100, k ? where.object : 27, 0, 0, -1, -1, 0, 0, 0}) put(b, at, uint32_t(v) & 0xFFFF, 2), at += 2;
  }
  put(b, 0x200 + uint32_t(where.set) * 4, kBase + 0x400);
  for (uint32_t n = 1; n <= 2; ++n) {
    size_t at = 0x1000 + n * 0x20;
    put(b, 0x400 + n * 4, kBase + uint32_t(at));
    for (const int w : {1, 0, -4, -4, 8, 8, 0, 0, 112, 0, 120, 8}) put(b, at, uint32_t(w) & 0xFFFF, 2), at += 2;
  }
  put(b, 0x40C, 1);  // the list's end
  for (uint32_t g = 0; g < 2; ++g) {
    size_t at = 0x600 + g * 0x40;
    put(b, 0x300 + g * 4, kBase + uint32_t(at));
    put(b, at, 1), at += 4;  // raw, 4 bits a pixel
    const uint32_t data = 0x4000 + g * 0x2000;
    put(b, at, 0x140u << 16 | 0x100), put(b, at + 4, 128 << 16 | 128), put(b, at + 8, kBase + data), at += 12;
    put(b, data + 0x1FFC, 0);
    for (int i = 0; i < 0x2000; ++i)
      b[data + size_t(i)] = g ? uint8_t(texel(i % 64 * 2, i / 64) | texel(i % 64 * 2 + 1, i / 64) << 4) : uint8_t(kOther * 0x11);
    put(b, at, 0xFFFFFFFF);
  }
  return b;
}

// The spirit's colours let what is behind them through.
static uint16_t spirit_colour(int k) { return uint16_t(0x8000 | (k * 4) | (31 - k * 3) << 5 | (8 + k) << 10); }

static std::string content() {
  std::ifstream f(fs::path(REQUIEM_CONTENT_DIR) / "importer" / "sprites.json", std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(f)), {});
}

// Everything the importer makes of it, told where the spirit is as it is told
// of the real one.
static void make_pack(const fs::path& dir, const Place& where) {
  fs::remove_all(dir);
  fs::create_directories(dir / "content" / "importer");
  Json real;
  std::string err;
  CHECK(parse_json(content(), real, err), "%s", err.c_str());
  std::string rects;
  for (const Spirit& s : kSpirits) {
    char text[64];
    std::snprintf(text, sizeof text, "%s[21, %d, %d, %d, %d, \"0x100\"]", rects.empty() ? "" : ", ", s.u, s.v, s.w, s.h);
    rects += text;
  }
  std::ofstream(dir / "content" / "importer" / "rooms.json")
      << R"({"palette_table": "0x90", "dra": {"game_block_x": "0x800A0000", "gfx_lists": "0x800A0000"}})";
  std::ofstream(dir / "content" / "importer" / "sprites.json") << R"({"header": {"sprite_banks": "0x14", "gfx_banks": "0x24"},
      "dra_sprite_banks": "0x800A0000", "dra_sets_with": "none", "dra_sets": {}, "object_sets": {"dra": {}, "stages": {}, "stage_max_frames": 8},
      "stages": {")" << where.stage << R"(": {"sets": {")" << where.set << R"(": [null, "0x54"]}, "rects": {"girl_spirit": [)" << rects
      << R"(]}, "rect_banks": {"girl_spirit": ")" << real["stages"][where.stage]["rect_banks"]["girl_spirit"].s << "\"}}}}";
  Bytes dra(0x100, 0);
  put(dra, 0, 928, 2);
  std::string up(where.stage);
  for (char& c : up) c = char(std::toupper(static_cast<unsigned char>(c)));
  DiscImage disc;
  CHECK(disc.open(make_disc(dir / "disc", {{"DRA.BIN", dra}, {"BIN/F_GAME.BIN", Bytes(0x42000, 0)}, {"ST/" + up + "/" + up + ".BIN", stage_program(where)},
                                           {"ST/" + up + "/F_" + up + ".BIN", Bytes(0x40000, 0)}}), err), "%s", err.c_str());
  CHECK(import_sprite_sets(disc, (dir / "content").string(), (dir / "pack").string(), err), "%s", err.c_str());
  std::vector<uint16_t> own(16, 0);
  for (int k = 1; k < 16; ++k) own[size_t(k)] = spirit_colour(k);
  std::vector<std::pair<int, std::vector<uint16_t>>> colours{{where.palette - 1, own}, {where.palette, std::vector<uint16_t>(16, 0x001F)}};
  for (int k = -1; k <= 0; ++k)
    for (const int flash : {kFlashA, kFlashB}) colours.push_back({flash + k, std::vector<uint16_t>(16, 0xFFFF)});
  CHECK(write_palettes((dir / "pack" / "sprites" / (std::string(where.stage) + ".palettes")).string(), colours), "palettes");
}

// (Two files can each hold a table of the same name.)
static void set(const char* id, std::vector<long long> v) {
  int found = 0;
  for (GameTableBase* t : game_tables())
    if (std::string(t->id()) == id) {
      v.resize(t->ints(), 0);
      found += t->set(v);
    }
  CHECK(found, "%s", id);
}
static void make_tables() {
  set("dai.girl_float", {1, 1, 1, 2, 0, 0});
  set("dai.girl_feet", {0, 20, 0, 4, 4, -4, -8, 0});
  set("dai.girl_streak_fade", {6, 6, 6});
  std::vector<long long> spirits;
  for (const Spirit& s : kSpirits)
    for (const int v : {s.u, s.v, s.w, s.h, s.x, s.y}) spirits.push_back(v);
  set("dai.girl_spirits", spirits);
  // Guard, back, wind up, rest; then her three cuts: one long sweep each.
  constexpr int kHold = 0x7FFF, kAgain = 0xFFF;
  std::vector<long long> moves;
  std::vector<long long> cuts;
  for (const int last : {kAgain, kAgain, kHold, kHold, kHold, kHold, kHold}) {
    if (moves.size() / 8 >= 4) cuts.push_back(0x80181000 + long(moves.size()) * 2);
    for (const int v : {0, 0, moves.size() / 8 >= 4 ? 0x700 : 0x200, moves.size() / 8 >= 4 ? 40 : 6, last, 0, 0, 0}) moves.push_back(v);
  }
  set("dai.girl_moves", moves);
  set("dai.girl_flurries", cuts);
  std::vector<long long> flash;
  for (int k = 0; k < 11; ++k) flash.push_back(0x8000 | kFlashA), flash.push_back(0x8000 | kFlashB);
  set("game.hit_palettes", flash);
}

static Room hall(const std::string& stage, int player_at) {
  std::string text = "name t\n---\n";
  for (int y = 0; y < 16; ++y) {
    std::string row(16, y < 1 || y >= 14 ? '#' : '.');
    row.front() = row.back() = '#';
    if (y == 13) row[size_t(player_at)] = 'P';
    text += row + "\n";
  }
  Room r;
  std::string err;
  CHECK(parse_room_text(text, r, err), "%s", err.c_str());
  r.stage = stage;
  r.id = stage + "_90";
  return r;
}

struct Scene {
  Game g;
  Framebuffer before;
  Scene(const fs::path& dir, const Place& where, bool right) {
    g.set_view_width(256);
    g.set_debug_overlay(false);
    std::string err;
    CHECK(g.load_sprite_sets((dir / "pack" / "sprites").string(), err), "%s", err.c_str());
    Game::StageData data;
    for (int k = 0; k <= kId; ++k) data.einit.push_back({0x8000 | where.set, 0, 0x54, where.palette, kId});
    g.set_stage_data(where.stage, data);
    g.set_room(hall(where.stage, right ? 14 : 1));
    for (int f = 0; f < 3; ++f) g.step(InputFrame{0});
    g.render(before);
    g.spawn_enemy(EnemyKind::HuntingGirl, right ? 90 : 166, 200);
    her().hp = her().max_hp = 100;
  }
  Enemy& her() {
    for (const Enemy& e : g.enemies())
      if (e.kind == EnemyKind::HuntingGirl) return const_cast<Enemy&>(e);
    static Enemy none;
    CHECK(false, "she is gone");
    return none;
  }
  // As a blow leaves her (Game::hit_enemy).
  void strike(bool last) {
    Enemy& e = her();
    e.hit_flags = 1;
    if (!e.hit_effect) e.hit_effect = e.palette;
    e.flash = 15;
    if (last) e.hp = 0, e.defeated = true;
  }
  // Whether the picture is what was there and her spirit's light over it, no
  // more: its number, or 0 with none, or -1.
  int look(const char* what) {
    Framebuffer fb;
    g.render(fb);
    const Enemy& e = her();
    const int cx = fx_floor(e.x) - g.view_x(), cy = fx_floor(e.y) - g.camera_y();
    const bool shown = e.alpha > 0 && e.pal2 > 0;
    int wrong = 0, lit = 0;
    for (int y = 0; y < fb.height(); ++y)
      for (int x = 0; x < fb.width(); ++x) {
        if (std::abs(x - cx) < 8 && std::abs(y - cy) < 8) continue;  // herself
        const uint32_t was = before.get(x, y), c = fb.get(x, y);
        int k = 0;
        if (shown) {
          const Spirit& s = kSpirits[e.alpha - 1];
          const int u = (e.flip ? cx - 1 - x : x - cx) - s.x, v = y - cy - s.y;
          if (u >= 0 && v >= 0 && u < s.w && v < s.h && !hole(s, u, v)) k = u < 3 ? kNearEdge : e.alpha;
        }
        const uint32_t own = k ? psx_rgb(spirit_colour(k)) : 0;
        const auto sum = [&](int under, int over) { return std::min(255, under + over * e.pal2 / 128); };
        wrong += red(c) != sum(red(was), red(own)) || green(c) != sum(green(was), green(own)) || blue(c) != sum(blue(was), blue(own));
        lit += k != 0;
      }
    if (wrong) {
      std::printf("%s: picture %d, light %d, flash %d: %d of its %d dots and those round it wrong\n", what, e.alpha, e.pal2, e.flash, wrong, lit);
      return -1;
    }
    return shown ? e.alpha : 0;
  }
};

// She stands glowing; is struck, again and again; and falls. Every picture
// is the spirit's own, in its own light, whichever way she looks.
static void test_spirit(const fs::path& dir, const Place& where) {
  for (const bool right : {false, true}) {
    Scene s(dir, where, right);
    int glowing = 0;
    bool good = true;
    for (int f = 0; f < 90 && good; ++f) {
      s.g.step(InputFrame{0});
      const int n = s.look("glow");
      good = n == 0 || n == 1;
      glowing += n == 1;
    }
    CHECK(good && glowing >= 60 && s.her().flip == right, "%s, right %d: her glow, %d frames", where.stage, right, glowing);
    std::set<int> seen;
    good = true;
    for (int blow = 0; (blow < 2 || seen.size() < 2) && blow < 40 && good; ++blow) {
      s.her().x = fx_from_int(right ? 90 : 166);
      s.strike(false);
      int flashing = 0;
      for (int f = 0; f < 70 && good; ++f) {
        s.g.step(InputFrame{0});
        const int n = s.look("hit");
        good = n >= 0 && (n == 0 || n >= 4 || f > 40);  // (she is herself again, and glows)
        if (n >= 4) seen.insert(n), flashing += s.her().flash > 0;
      }
      good = good && flashing >= 10;
    }
    CHECK(good && seen.size() == 2, "%s, right %d: struck, %d pictures", where.stage, right, int(seen.size()));
    s.strike(true);
    int dying = 0;
    good = true;
    for (int f = 0; f < 20 && good; ++f) {
      s.g.step(InputFrame{0});
      const int n = s.look("death");
      good = n == 0 || n >= 4;
      dying += n > 0;
    }
    CHECK(good && dying >= 15, "%s, right %d: beaten, %d frames", where.stage, right, dying);
  }
}

// A blow in the middle of a cut puts out the streak of it.
static void test_streak(const fs::path& dir, const Place& where) {
  for (const bool last : {false, true}) {
    Scene s(dir, where, true);
    for (int f = 0; f < 10; ++f) s.g.step(InputFrame{0});
    s.her().x = s.g.player().x - fx_from_int(40);
    int f = 0;
    for (; f < 400 && s.her().path.empty(); ++f) s.g.step(InputFrame{0});
    for (int k = 0; k < 8; ++k) s.g.step(InputFrame{0});
    CHECK(!s.her().path.empty(), "she never cuts");
    s.strike(last);
    s.g.step(InputFrame{0});
    CHECK(s.her().path.empty(), "%s: a streak stays in the air when she is %s", where.stage, last ? "beaten" : "struck");
  }
}

int main() {
  make_tables();
  const fs::path dir = fs::temp_directory_path() / "requiem_girl_spirit_test";
  for (const Place& where : kPlaces) {
    make_pack(dir, where);
    test_spirit(dir, where);
    test_streak(dir, where);
  }
  fs::remove_all(dir);
  if (g_failures) std::printf("%d failures\n", g_failures);
  else std::printf("all girl spirit tests passed\n");
  return g_failures != 0;
}
