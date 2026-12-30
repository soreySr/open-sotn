// The Armor Lord's fire: its two pictures are cut from the page as his own
// room leaves it. Rooms that come before his load other creatures over part
// of the same page, and one of those was taken for his. The disc, its
// pictures and colours are made up; what the importer is told is the real list.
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
constexpr int kRooms = 4, kHis = 3;    // his is the last
constexpr int kFire = 2, kOther = 15;  // his fire's colour, and one its palettes leave unused: green, as on the disc
constexpr int kLight = 0x160;

struct Home {
  const char* stage;
  int set, object, flame_palette;
};
static const Home kHomes[] = {{"are", 9, 54, 0x21A}, {"no1", 11, 74, 0x220}};

static void put(Bytes& b, size_t at, uint32_t v, int n = 4) {
  if (b.size() < at + size_t(n)) b.resize(at + size_t(n), 0);
  for (int k = 0; k < n; ++k) b[at + size_t(k)] = uint8_t(v >> (8 * k));
}

// Rooms with a bank each: nothing of his pages, their second quarter (a door),
// their third (another creature), and all four, his.
static Bytes stage_program(const Home& home) {
  constexpr uint32_t kPlaces[4] = {0x100u << 16 | 0x180, 0x120u << 16 | 0x180, 0x140u << 16 | 0x100, 0x160u << 16 | 0x100};
  Bytes b;
  put(b, 0x10, kBase + 0x100), put(b, 0x14, kBase + 0x200), put(b, 0x1C, kBase + 0x180);
  put(b, 0x20, kBase + 0x1C0), put(b, 0x24, kBase + 0x300);
  put(b, 0x1C4, 0);
  for (uint32_t k = 0; k < kRooms; ++k) {
    put(b, 0x106 + k * 8, k + 1, 1), put(b, 0x107 + k * 8, k, 1);
    size_t at = 0x700 + k * 0x40;
    put(b, 0x180 + k * 4, kBase + uint32_t(at));
    for (const int v : {-2, -2, 0, 0, 0, 100, 100, k == kHis ? home.object : 27, 0, 0, -1, -1, 0, 0, 0}) put(b, at, uint32_t(v) & 0xFFFF, 2), at += 2;
  }
  put(b, 0x100 + kRooms * 8, 0x40);
  // His set: a picture off each quarter.
  put(b, 0x200 + uint32_t(home.set) * 4, kBase + 0x400);
  for (uint32_t n = 1; n <= 4; ++n) {
    size_t at = 0x500 + n * 0x20;
    put(b, 0x400 + n * 4, kBase + uint32_t(at));
    for (const int w : {1, 0, -8, -8, 16, 16, 0, int(n) - 1, 0, 0, 16, 16}) put(b, at, uint32_t(w) & 0xFFFF, 2), at += 2;
  }
  put(b, 0x414, 1);  // the list's end
  for (uint32_t g = 0; g < kRooms; ++g) {
    size_t at = 0x1000 + g * 0x40;
    put(b, 0x300 + g * 4, kBase + uint32_t(at));
    put(b, at, 1), at += 4;  // raw, 4 bits a pixel
    for (uint32_t q = 0; q < 4; ++q) {
      if (g != kHis && (g != q || !g)) continue;
      put(b, at, kPlaces[q]), put(b, at + 4, 128 << 16 | 128), put(b, at + 8, kBase + (g == kHis ? 0x2000 : 0x4000)), at += 12;
    }
    put(b, at, 0xFFFFFFFF);
  }
  b.resize(0x6000, 0);
  for (size_t i = 0; i < 0x2000; ++i) b[0x2000 + i] = kFire * 0x11, b[0x4000 + i] = kOther * 0x11;
  return b;
}

static std::string list(const Json& v) {
  if (v.is_string()) return "\"" + v.s + "\"";
  if (v.is_number()) return std::to_string(v.as_int());
  if (!v.is_array()) return "null";
  std::string out;
  for (const Json& e : v.a) out += (out.empty() ? "" : ", ") + list(e);
  return "[" + out + "]";
}

// The pack the importer makes of it by what the real list says of him there.
static void make_pack(const fs::path& dir, const Home& home) {
  fs::remove_all(dir);
  fs::create_directories(dir / "content" / "importer");
  std::ifstream f(fs::path(REQUIEM_CONTENT_DIR) / "importer" / "sprites.json", std::ios::binary);
  Json real;
  std::string err;
  CHECK(parse_json(std::string((std::istreambuf_iterator<char>(f)), {}), real, err), "%s", err.c_str());
  const Json& s = real["stages"][home.stage];
  const std::string set = std::to_string(home.set);
  std::ofstream(dir / "content" / "importer" / "rooms.json")
      << R"({"palette_table": "0x90", "dra": {"game_block_x": "0x800A0000", "gfx_lists": "0x800A0000"}})";
  std::ofstream(dir / "content" / "importer" / "sprites.json") << R"({"header": {"sprite_banks": "0x14", "gfx_banks": "0x24"},
      "dra_sprite_banks": "0x800A0000", "dra_sets_with": "none", "dra_sets": {}, "object_sets": {"dra": {}, "stages": {}, "stage_max_frames": 8},
      "stages": {")" << home.stage << R"(": {"sets": {")" << set << "\": " << list(s["sets"][set])
      << "}, \"rects\": {\"lord_flame\": " << list(s["rects"]["lord_flame"]) << ", \"lord_light\": " << list(s["rects"]["lord_light"])
      << "}, \"rect_banks\": {\"lord_flame\": " << list(s["rect_banks"]["lord_flame"]) << ", \"lord_light\": " << list(s["rect_banks"]["lord_light"])
      << "}}}}";
  std::string up(home.stage);
  for (char& c : up) c = char(std::toupper(static_cast<unsigned char>(c)));
  // The game's own graphics, under it all, are of the unused colour too.
  Bytes dra(0x100, 0);
  for (size_t k = 0; k < 32; ++k) put(dra, k * 2, 0x160, 2);
  DiscImage disc;
  CHECK(disc.open(make_disc(dir / "disc", {{"DRA.BIN", dra}, {"BIN/F_GAME.BIN", Bytes(0x42000, kOther * 0x11)},
                                           {"ST/" + up + "/" + up + ".BIN", stage_program(home)},
                                           {"ST/" + up + "/F_" + up + ".BIN", Bytes(0x40000, 0)}}), err), "%s", err.c_str());
  CHECK(import_sprite_sets(disc, (dir / "content").string(), (dir / "pack").string(), err), "%s", err.c_str());
  std::vector<uint16_t> fire(16, 0);
  fire[kFire] = 0x8000 | 31 | 8 << 5, fire[kOther] = 0x03E0;
  CHECK(write_palettes((dir / "pack" / "sprites" / (std::string(home.stage) + ".palettes")).string(), {{home.flame_palette, fire}, {kLight, fire}}), "palettes");
}

static Room hall(const std::string& stage) {
  std::string text = "name t\n---\n";
  for (int y = 0; y < 16; ++y) {
    std::string row(16, y < 1 || y >= 12 ? '#' : '.');
    row.front() = row.back() = '#';
    if (y == 11) row[13] = 'P';
    text += row + "\n";
  }
  Room r;
  std::string err;
  CHECK(parse_room_text(text, r, err), "%s", err.c_str());
  r.stage = stage;
  r.id = stage + "_90";
  return r;
}

static Enemy& first(Game& g) { return const_cast<std::vector<Enemy>&>(g.enemies()).front(); }

// What one picture has changed: dots, those more green than red, and
// those darker than what is behind.
struct Look { int dots = 0, green = 0, darker = 0; };
static Look look(Game& g, const Framebuffer& before) {
  Framebuffer fb;
  g.render(fb);
  Look l;
  for (int y = 0; y < fb.height(); ++y)
    for (int x = 0; x < fb.width(); ++x) {
      const uint32_t c = fb.get(x, y), was = before.get(x, y);
      if (c == was) continue;
      ++l.dots;
      l.green += green(c) > red(c);
      l.darker += red(c) < red(was) || green(c) < green(was) || blue(c) < blue(was);
    }
  return l;
}

// His wave on the floor, whole, and the fire he ends in, by the frames since
// he fell: red from first to last, never the unused green.
static void test_fire(const Home& home) {
  const fs::path dir = fs::temp_directory_path() / "requiem_lord_fire_test";
  make_pack(dir, home);
  for (GameTableBase* t : game_tables())
    if (std::string(t->id()) == "armor_lord.walk") CHECK(t->set(std::vector<long long>(t->ints(), 1)), "his table");
  for (const bool ending : {false, true}) {
    Game g;
    g.set_view_width(256);
    g.set_debug_overlay(false);
    std::string err;
    CHECK(g.load_sprite_sets((dir / "pack" / "sprites").string(), err), "%s", err.c_str());
    g.set_room(hall(home.stage));
    for (int f = 0; f < 3; ++f) g.step(InputFrame{0});
    Framebuffer before;
    g.render(before);
    g.spawn_enemy(ending ? EnemyKind::ArmorLord : EnemyKind::ArmorLordFlame, 80, 192);
    Enemy& e = first(g);
    e.half_w = e.half_h = 0;
    if (ending) {
      constexpr int FADES = 9;
      e.y -= fx_from_int(40);
      e.step = FADES, e.opacity = 0x80, e.frame = 0, e.hitbox_state = 0, e.contact_damage = 0;
    } else {
      e.step = 1, e.params = 2, e.alpha = 0, e.flip = true, e.contact_damage = 0;
      e.death_x = fx_floor(e.x) - 32;
    }
    int frames = 0, most = 0, greens = 0, dark = 0;
    for (int f = 0; f < 400 && !g.enemies().empty(); ++f) {
      // Dying down, a column's light has its green wrap round to full, as the
      // original's does: only its rise is asked about.
      bool rising = true;
      for (const Enemy& c : g.enemies()) rising &= ending || c.step == 1;
      const Look l = look(g, before);
      frames += l.dots > 0;
      most = std::max(most, l.dots);
      if (rising) greens += l.green;
      if (rising && !ending) dark += l.darker;
      g.step(InputFrame{0});
    }
    CHECK(frames > (ending ? 200 : 80) && most > 600, "%s, %s: fire for %d frames, %d dots at most", home.stage, ending ? "his end" : "the wave", frames, most);
    CHECK(greens == 0, "%s, %s: %d green dots", home.stage, ending ? "his end" : "the wave", greens);
    CHECK(dark == 0, "%s: the wave darkens %d dots", home.stage, dark);
  }
  fs::remove_all(dir);
}

int main() {
  for (const Home& home : kHomes) test_fire(home);
  if (g_failures) std::printf("%d failures\n", g_failures);
  else std::printf("all lord fire tests passed\n");
  return g_failures != 0;
}
