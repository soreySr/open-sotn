// What bobs in the air and stays right side up (Dec 30 2026): the Royal
// Chapel's Winged Guard, whose skull tumbles only once it is beaten, and the
// sub-weapon floating in a glass cloche. Every number and picture here is made
// up for the test.
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

#include "requiem/enemy.h"
#include "requiem/framebuffer.h"
#include "requiem/game.h"
#include "requiem/game_tables.h"
#include "requiem/import_gfx.h"
#include "requiem/trig.h"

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

// A hall two screens wide; Alucard stands at column `at`.
static Room hall(int at) {
  std::string text = "name t\n---\n";
  for (int y = 0; y < 16; ++y) {
    std::string row(32, y < 1 || y >= 12 ? '#' : '.');
    row.front() = row.back() = '#';
    if (y == 11) row[size_t(at)] = 'P';
    text += row + "\n";
  }
  Room r;
  std::string err;
  CHECK(parse_room_text(text, r, err), "%s", err.c_str());
  r.stage = "dai";
  r.id = "dai_90";
  return r;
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

static IndexPart block(int x, int y, int w, int h, uint8_t colour) {
  return {x, y, w, h, 0, std::vector<uint8_t>(size_t(w * h), colour)};
}

// The guard: a red head above a blue body, so that a look at the picture says
// which way up it is. Its pieces (frames 5 on) are red bars.
constexpr int kPalette = 0x200, kHead = 8, kBody = 24;
static void write_pictures(const fs::path& dir) {
  fs::create_directories(dir);
  std::vector<IndexFrame> own(13);
  for (int f = 1; f < 5; ++f) own[size_t(f)] = IndexFrame{{block(-4, -kHead - 8, 8, kHead, 1), block(-4, -8, 8, kBody, 2)}};
  for (int f = 5; f < 13; ++f) own[size_t(f)] = IndexFrame{{block(-8, -2, 16, 4, 1)}};
  write_index_set((dir / "dai_ovl8.isprites").string(), own);
  std::vector<uint16_t> p(16, 0);
  p[1] = 0x001F;
  p[2] = 0x7C00;
  // The sub-weapons, item 3 on: head and body again. The cloche itself is left
  // out of the picture, so that nothing lies over what it holds.
  std::vector<IndexFrame> prizes(0x22);
  for (int f = 0x1A; f < 0x22; ++f) prizes[size_t(f)] = IndexFrame{{block(-4, -kHead - 8, 8, kHead, 1), block(-4, -8, 8, 16, 2)}};
  for (IndexFrame& f : prizes) for (IndexPart& part : f) part.palette = kPalette;
  write_index_set((dir / "dra3.isprites").string(), prizes);
  write_index_set((dir / "dai_ovl12.isprites").string(), std::vector<IndexFrame>(16));
  write_palettes((dir / "dai.palettes").string(), {{kPalette, p}});
}

static bool is_red(uint32_t c) { return red(c) > 200 && green(c) < 64 && blue(c) < 64; }
static bool is_blue(uint32_t c) { return blue(c) > 200 && green(c) < 64 && red(c) < 64; }

struct Box {
  int x0 = 9999, y0 = 9999, x1 = -1, y1 = -1, dots = 0;
  void add(int x, int y) {
    x0 = std::min(x0, x); x1 = std::max(x1, x);
    y0 = std::min(y0, y); y1 = std::max(y1, y);
    ++dots;
  }
};

static std::vector<Enemy>& everyone(Game& g) { return const_cast<std::vector<Enemy>&>(g.enemies()); }
static Enemy* find(Game& g, EnemyKind kind, int params = 0) {
  for (Enemy& e : everyone(g))
    if (!e.gone && e.kind == kind && e.params == params) return &e;
  return nullptr;
}

// Sets out a guard high over Alucard, clear of him and of the walls.
static void set_out(Game& g, const std::string& dir, bool to_the_right) {
  g.set_view_width(256);
  std::string err;
  CHECK(g.load_sprite_sets(dir, err), "%s", err.c_str());
  Game::StageData chapel;
  for (int k = 0; k < 256; ++k) chapel.einit.push_back({0x8008, 1, 0, kPalette, 0x080});
  g.set_stage_data("dai", chapel);
  g.set_room(hall(16));
  for (int f = 0; f < 5; ++f) g.step(InputFrame{0});
  const int px = fx_floor(g.player().x);
  g.spawn_enemy(EnemyKind::WingedGuard, to_the_right ? px - 30 : px + 30, 60);
}

// Two whole bobs, either way: the head whole and right above the body in
// every picture, and the flight the same gentle wave as ever.
static void test_right_side_up(const std::string& dir) {
  for (const bool to_the_right : {false, true}) {
    Game g;
    set_out(g, dir, to_the_right);
    int seen = 0, tipped = 0, off_course = 0, high = 9999, low = -9999;
    fx y = 0;
    for (int f = 0; f < 512; ++f) {
      g.step(InputFrame{0});
      Enemy* e = find(g, EnemyKind::WingedGuard);
      if (!e) break;
      CHECK(e->flip == to_the_right, "it turns about");
      e->x = fx_from_int(fx_floor(g.player().x) + (to_the_right ? -30 : 30));  // kept in the picture
      // Its height each frame: a quarter px at most either way, 256 frames a wave.
      if (f == 0) y = e->y;
      else y += isin(((f - 1) * 16) & 0xFFF) << 2;
      off_course += e->y != y;
      high = std::min(high, fx_floor(e->y));
      low = std::max(low, fx_floor(e->y));
      Framebuffer fb;
      g.render(fb);
      Box head, body;
      for (int py = 0; py < 160; ++py)
        for (int px = 40; px < fb.width(); ++px) {
          if (is_red(fb.get(px, py))) head.add(px, py);
          if (is_blue(fb.get(px, py))) body.add(px, py);
        }
      ++seen;
      tipped += head.dots != 8 * kHead || body.dots != 8 * kBody || head.y1 + 1 != body.y0 || head.x0 != body.x0 ||
                head.x1 != body.x1;
    }
    const char* way = to_the_right ? "right" : "left";
    CHECK(seen == 512, "flying %s, seen in %d frames", way, seen);
    CHECK(tipped == 0, "flying %s, not upright in %d of %d frames", way, tipped, seen);
    CHECK(off_course == 0, "flying %s, off its wave in %d of %d frames", way, off_course, seen);
    CHECK(low - high > 10, "flying %s, it bobs by %d px", way, low - high);
  }
}

// Beaten, its skull turns as it falls and the other pieces don't.
static void test_the_skull_still_tumbles(const std::string& dir) {
  Game g;
  set_out(g, dir, true);
  for (int f = 0; f < 70; ++f) g.step(InputFrame{0});  // a quarter of a wave in, where it lay on its side
  Enemy* e = find(g, EnemyKind::WingedGuard);
  CHECK(e, "no guard");
  if (!e) return;
  e->defeated = true;
  g.step(InputFrame{0});
  const Enemy* skull = find(g, EnemyKind::WingedGuardPart, 0);
  CHECK(skull, "no skull");
  if (!skull) return;
  const int before = skull->rotate;
  for (int f = 0; f < 4; ++f) g.step(InputFrame{0});
  skull = find(g, EnemyKind::WingedGuardPart, 0);
  CHECK(skull && skull->rotate == before + 4 * 128, "the skull turns");
  for (int k = 1; k < 8; ++k) {
    const Enemy* piece = find(g, EnemyKind::WingedGuardPart, k);
    CHECK(piece && piece->rotate == 0, "piece %d", k);
  }
}

// In its cloche for two whole bobs, then let go as the glass breaks: upright
// from first to last, and lying upright on the floor.
static void test_what_a_cloche_holds(const std::string& dir) {
  Game g;
  set_out(g, dir, true);
  everyone(g).clear();
  g.spawn_enemy(EnemyKind::Cloche, fx_floor(g.player().x) - 60, 190);
  int seen = 0, tipped = 0, landed = 0, high = 9999, low = -9999;
  for (int f = 0; f < 256 + 40 + 120; ++f) {  // broken 40 frames into a bob, a third of the way round
    if (f == 256 + 40) {
      Enemy* glass = find(g, EnemyKind::Cloche);
      CHECK(glass, "no cloche");
      if (!glass) return;
      glass->step = 2;
    }
    g.step(InputFrame{0});
    const Enemy* prize = find(g, EnemyKind::PrizeDrop);
    if (!prize || prize->frame <= 0) continue;
    if (prize->held) {
      high = std::min(high, fx_floor(prize->y));
      low = std::max(low, fx_floor(prize->y));
    }
    landed += prize->step == 3;
    const int cx = fx_floor(prize->x) - g.camera_x(), cy = fx_floor(prize->y) - g.camera_y();
    Framebuffer fb;
    g.render(fb);
    Box head, body;
    for (int y = std::max(0, cy - 20); y < std::min(fb.height(), cy + 20); ++y)
      for (int x = std::max(0, cx - 20); x < std::min(fb.width(), cx + 20); ++x) {
        if (is_red(fb.get(x, y))) head.add(x, y);
        if (is_blue(fb.get(x, y))) body.add(x, y);
      }
    ++seen;
    // (its picture may blink white, or be under a drop of the liquid, but never leans)
    if (head.dots)
      tipped += head.x1 - head.x0 > 7 || head.y1 - head.y0 >= kHead || (body.dots && head.y1 >= body.y0);
    else
      tipped += prize->held;
  }
  CHECK(seen > 350 && landed > 20, "seen in %d frames, %d of them on the floor", seen, landed);
  CHECK(low > high, "it bobs by %d px", low - high);
  CHECK(tipped == 0, "what the cloche holds isn't upright in %d of %d frames", tipped, seen);
}

int main() {
  set_table("dai.winged_guard_flap", {4, 1, 4, 2, 4, 3, 4, 4, 0, 0});
  set_table("dai.winged_guard_scatter", std::vector<long long>(16, -0x8000));
  set_table("enemy.cloche_item", std::vector<long long>(9, 3));
  const fs::path dir = fs::temp_directory_path() / "requiem_upright_test";
  write_pictures(dir);
  test_right_side_up(dir.string());
  test_the_skull_still_tumbles(dir.string());
  test_what_a_cloche_holds(dir.string());
  fs::remove_all(dir);
  if (g_failures) std::printf("%d failures\n", g_failures);
  else std::printf("all upright tests passed\n");
  return g_failures != 0;
}
