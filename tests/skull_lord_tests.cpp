// The Skull Lord's eye (Dec 30 2026): the black of the socket, its red pupil
// over that, and the skull over both. Every picture and colour here is made up
// for the test.
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "requiem/enemy.h"
#include "requiem/framebuffer.h"
#include "requiem/game.h"
#include "requiem/game_tables.h"
#include "requiem/import_gfx.h"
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

// Alucard stands at column `at`.
static Room hall(int at) {
  std::string text = "name t\n---\n";
  for (int y = 0; y < 16; ++y) {
    std::string row(16, y < 1 || y >= 12 ? '#' : '.');
    row.front() = row.back() = '#';
    if (y == 11) row[size_t(at)] = 'P';
    text += row + "\n";
  }
  Room r;
  std::string err;
  CHECK(parse_room_text(text, r, err), "%s", err.c_str());
  r.stage = "nz1";
  r.id = "nz1_90";
  return r;
}

// Colours nothing else in the picture has: the pupil red, the eye blue (it is
// black on the disc), the skull's one bar green. The outline stays unseen.
constexpr uint16_t kRed = 0x001F, kBlue = 0x7C00, kGreen = 0x03E0;
constexpr int kSkullPalette = 0x200, kEyePalette = 0x1CF, kPupilPalette = 0x16D;

static IndexFrame block(int x, int y, int w, int h) {
  return IndexFrame{{x, y, w, h, 0, std::vector<uint8_t>(size_t(w * h), uint8_t(1))}};
}

// Frames 1 and 2, the skull with its jaw shut and open: a bar across the top
// of the socket. Frame 4: the eye, 16 px square about its middle.
static void write_pictures(const fs::path& dir) {
  fs::create_directories(dir);
  std::vector<IndexFrame> own(12);
  own[1] = block(-16, -20, 32, 14);
  own[2] = block(-16, -24, 32, 14);
  own[4] = block(-8, -8, 16, 16);
  write_index_set((dir / "nz1_ovl3.isprites").string(), own);
  std::vector<IndexFrame> pupil(2);
  pupil[1] = block(0, 0, 8, 8);
  write_index_set((dir / "nz1_skull_eye.isprites").string(), pupil);
  const auto one = [](uint16_t c) { std::vector<uint16_t> p(16, 0); p[1] = c; return p; };
  std::vector<std::pair<int, std::vector<uint16_t>>> colours{{kPupilPalette, one(kRed)}, {kEyePalette, one(kBlue)}};
  for (int k = 0; k < 5; ++k) colours.push_back({kSkullPalette + k, one(kGreen)});
  write_palettes((dir / "nz1.palettes").string(), colours);
}

static bool is_red(uint32_t c) { return red(c) > 200 && green(c) < 64 && blue(c) < 64; }
static bool is_blue(uint32_t c) { return blue(c) > 200 && green(c) < 64 && red(c) < 64; }
static bool is_green(uint32_t c) { return green(c) > 200 && red(c) < 64 && blue(c) < 64; }

static const Enemy* find(const Game& g, EnemyKind kind) {
  for (const Enemy& e : g.enemies())
    if (!e.gone && e.kind == kind) return &e;
  return nullptr;
}

static void set_table(const std::string& id, std::vector<long long> v) {
  for (GameTableBase* t : game_tables())
    if (t->id() == id) {
      v.resize(t->ints(), 0);
      CHECK(t->set(v), "%s", id.c_str());
      return;
    }
  CHECK(false, "no table %s", id.c_str());
}

// With his pictures: at every frame, jaw shut or open, wherever Alucard is, the
// pupil lies whole over the eye but for what the skull covers, 6 px square.
static void test_pupil_over_the_eye() {
  const fs::path dir = fs::temp_directory_path() / "requiem_skull_lord_test";
  write_pictures(dir);
  set_table("nz1.skull_lord_outline", {4, 6, 0, 0});  // (a picture must be named: 0 leaves outlines without end)
  for (const bool from_left : {false, true}) {
    Game g;
    g.set_view_width(256);
    std::string err;
    CHECK(g.load_sprite_sets(dir.string(), err), "%s", err.c_str());
    Game::StageData tower;
    tower.einit = {{0x8003, 1, 0, kSkullPalette, 0x105}};
    g.set_stage_data("nz1", tower);
    g.set_room(hall(from_left ? 13 : 3));
    for (int f = 0; f < 5; ++f) g.step(InputFrame{0});
    const int px = fx_floor(g.player().x);
    g.spawn_enemy(EnemyKind::SkullLord, from_left ? px - 170 : px + 170, 60);
    int seen = 0, shut = 0, open = 0, bad = 0, frames_with_blue = 0;
    for (int f = 0; f < 400; ++f) {
      for (Enemy& e : const_cast<std::vector<Enemy>&>(g.enemies()))
        if (e.kind == EnemyKind::SkullLord) e.vx = 0;  // kept off Alucard, who is drawn over him
      g.step(InputFrame{0});
      const Enemy *skull = find(g, EnemyKind::SkullLord), *eye = find(g, EnemyKind::SkullLordEye);
      if (!skull || !eye || eye->step != 1) continue;
      Framebuffer fb;
      g.render(fb);
      (skull->frame == 1 ? shut : open) += 1;
      const int bar_bottom = fx_floor(skull->y) + (skull->frame == 1 ? -6 : -10);  // first row under the skull's bar
      const int rows = std::clamp(eye->death_y + 3 - bar_bottom, 0, 6);
      int reds = 0, blues = 0, x0 = 9999, x1 = -1;
      for (int y = 0; y < fb.height(); ++y)
        for (int x = 0; x < fb.width(); ++x) {
          const uint32_t c = fb.get(x, y);
          blues += is_blue(c);
          if (!is_red(c)) continue;
          ++reds;
          x0 = std::min(x0, x);
          x1 = std::max(x1, x);
        }
      ++seen;
      frames_with_blue += blues > 0;
      bad += reds != rows * 6 || x1 - x0 != 5;
    }
    CHECK(seen > 300 && shut > 0 && open > 0, "%d frames with him, %d shut, %d open", seen, shut, open);
    CHECK(frames_with_blue == seen, "the eye shows in %d of %d frames", frames_with_blue, seen);
    CHECK(bad == 0, "the pupil isn't whole over the eye in %d of %d frames", bad, seen);
  }
  fs::remove_all(dir);
}

// Without a disc: the stand-in for the pupil shows over the one for the eye.
static void test_stand_in() {
  Game g;
  g.set_view_width(256);
  g.set_room(hall(3));
  for (int f = 0; f < 5; ++f) g.step(InputFrame{0});
  Enemy eye;
  eye.kind = EnemyKind::SkullLordEye;
  eye.x = fx_from_int(180);
  eye.y = fx_from_int(100);
  eye.step = 1;
  eye.frame = 4;
  eye.age = 9;
  eye.death_x = 180;
  eye.death_y = 100;
  const_cast<std::vector<Enemy>&>(g.enemies()).assign(1, eye);
  Framebuffer fb;
  g.render(fb);
  int reds = 0;
  for (int y = 0; y < fb.height(); ++y)
    for (int x = 0; x < fb.width(); ++x) reds += fb.get(x, y) == rgb(0xD0, 0x20, 0x20);
  CHECK(reds == 36, "%d dots of the pupil", reds);
}

// The pupil is cut from the page as his own room (object 50) leaves it:
// another bank may hold something else there.
static void test_same_bank() {
  std::ifstream f(fs::path(REQUIEM_CONTENT_DIR) / "importer" / "sprites.json", std::ios::binary);
  const std::string text((std::istreambuf_iterator<char>(f)), {});
  Json sprites;
  std::string err;
  CHECK(parse_json(text, sprites, err), "%s", err.c_str());
  const Json& bank = sprites["stages"]["nz1"]["rect_banks"]["skull_eye"];
  CHECK(bank.as_string() == "object 50", "the pupil's bank");
}

int main() {
  test_pupil_over_the_eye();
  test_stand_in();
  test_same_bank();
  if (g_failures) std::printf("%d failures\n", g_failures);
  else std::printf("all skull lord tests passed\n");
  return g_failures != 0;
}
