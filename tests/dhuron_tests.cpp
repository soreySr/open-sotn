// The Dhuron's lightning and the flames its pieces end in (Dec 30 2026), and
// the others that turn or burst the same way. Every table, picture and colour
// here is made up for the test.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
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

// How far apart two headings are, the short way round.
static int apart(int a, int b) { return std::abs(((b - a + 0x800) & 0xFFF) - 0x800); }

static uint32_t g_seed = 1;
static int random_byte() {
  g_seed = g_seed * 1664525u + 1013904223u;
  return int(g_seed >> 24);
}

// What the console turned the short way, whichever side of a full circle the
// two headings lie on: the lightning never turns away from where it aims.
static void test_lightning_turns_to_its_mark() {
  int away = 0, aims = 0, arrived = 0, bolts = 0;
  for (int run = 0; run < 2000; ++run) {
    g_seed = uint32_t(run) * 7919u + 1;
    std::vector<Enemy> all(1);
    Enemy& owner = all[0];
    owner.kind = EnemyKind::Dhuron;
    owner.object = 5;
    owner.flip = run & 1;
    owner.x = fx_from_int(200);
    owner.y = fx_from_int(100 + run % 100);
    Enemy bolt;
    bolt.kind = EnemyKind::DhuronBolt;
    bolt.anchor = 5;
    bolt.x = owner.x;
    bolt.y = owner.y;
    EnemyContext c;
    c.random = random_byte;
    c.everyone = &all;
    const int mark_x = 200 + (owner.flip ? -7 : 7), mark_y = 100 + run % 100 - 0x30;
    ++bolts;
    for (int f = 0; f < 60 && bolt.step < 2 && !bolt.gone; ++f) {
      const bool aims_now = bolt.step == 1 && bolt.timer == 0;
      const int was = bolt.turn;
      int want = 0;
      if (aims_now) {
        const size_t n = bolt.path.size();
        want = iatan2(-(mark_y - bolt.path[n - 3]), mark_x - bolt.path[n - 4]);
      }
      bolt.update(c);
      if (!aims_now || bolt.step != 1) continue;
      ++aims;
      away += apart(was + bolt.spin, want) > apart(was, want);
    }
    if (bolt.path.size() < 4) continue;
    const size_t n = bolt.path.size();
    arrived += std::abs(bolt.path[n - 4] - mark_x) < 8 && std::abs(bolt.path[n - 3] - mark_y) < 8;
  }
  std::printf("lightning: %d of %d aims turned away, %d of %d bolts arrived\n", away, aims, arrived, bolts);
  CHECK(aims > 2000 && away == 0, "%d of %d aims turned away from the mark", away, aims);
}

// The Lesser Demon's blast has threads of lightning that steer the same way.
// They keep as near the ball whichever way it flies.
static void test_blast_threads() {
  double off[2] = {0, 0};
  for (int right = 0; right < 2; ++right) {
    int n = 0;
    for (int run = 0; run < 1000; ++run) {
      g_seed = uint32_t(run) * 104729u + 1;
      Enemy blast;
      blast.kind = EnemyKind::DemonBlast;
      blast.flip = right != 0;
      blast.x = fx_from_int(200);
      blast.y = fx_from_int(120);
      EnemyContext c;
      c.random = random_byte;
      for (int f = 0; f < 20 && !blast.gone; ++f) blast.update(c);
      for (size_t k = 2; k + 16 <= blast.path.size(); k += 16, ++n) off[right] += std::abs((blast.path[k + 3] >> 16) - 120);
    }
    off[right] /= std::max(n, 1);
  }
  std::printf("blast: threads %.2f px off its line flying left, %.2f flying right\n", off[0], off[1]);
  CHECK(off[0] > 0 && off[1] < off[0] * 1.05, "%.2f px off its line flying left, %.2f flying right", off[0], off[1]);
}

// ---- drawn, with a room and pictures of our own ----

static void set_table(const std::string& id, const std::vector<long long>& v) {
  for (GameTableBase* t : game_tables())
    if (t->id() == id) {
      std::vector<long long> all(v);
      all.resize(t->ints(), 0);
      CHECK(t->set(all), "%s", id.c_str());
      return;
    }
  CHECK(false, "no table %s", id.c_str());
}

static Room hall(const char* stage) {
  std::string text = "name t\n---\n";
  for (int y = 0; y < 16; ++y) {
    std::string row(32, y < 1 || y >= 12 ? '#' : '.');
    row.front() = row.back() = '#';
    if (y == 11) row[3] = 'P';
    text += row + "\n";
  }
  Room r;
  std::string err;
  CHECK(parse_room_text(text, r, err), "%s", err.c_str());
  r.stage = stage;
  r.id = std::string(stage) + "_90";
  return r;
}

static std::vector<Enemy>& all(Game& g) { return const_cast<std::vector<Enemy>&>(g.enemies()); }

// A piece of the lightning is two triangles, added in: no dot of it is added
// twice where they meet.
static void test_lightning_has_no_seam() {
  Game g;
  g.set_view_width(256);
  g.set_room(hall("lib"));
  for (int f = 0; f < 5; ++f) g.step(InputFrame{0});
  Framebuffer without, with;
  g.render(without);
  Enemy bolt;
  bolt.kind = EnemyKind::DhuronBolt;
  bolt.step = 1;
  bolt.path = {180, 80, 164, 80, 180, 96, 164, 96};
  all(g).assign(1, bolt);
  g.render(with);
  int lit = 0, twice = 0;
  for (int y = 0; y < with.height(); ++y)
    for (int x = 0; x < with.width(); ++x) {
      const int more = red(with.get(x, y)) - red(without.get(x, y));
      lit += more > 0;
      twice += more > 80;
    }
  CHECK(lit == 256 && twice == 0, "%d dots lit, %d of them twice", lit, twice);
}

// Colours nothing else in the picture has.
constexpr uint16_t kFlame = 0x801F, kPiece = 0x03E0, kWrong = 0x7C1F;  // red (added in), green, magenta
constexpr int kPiecePalette = 0x240;

// The small explosion's pictures are 1 to 8, all of flame; the set's others
// are what may not be seen. A piece is green in its own palette and magenta in
// any it doesn't have.
static void write_pictures(const fs::path& dir) {
  fs::create_directories(dir);
  const auto square = [](int colour) { return IndexFrame{{-8, -8, 16, 16, 0, std::vector<uint8_t>(256, uint8_t(colour))}}; };
  std::vector<IndexFrame> shared(1), own(1);
  for (int k = 1; k < 64; ++k) {
    shared.push_back(square(k <= 8 ? 1 : 2));
    own.push_back(square(3));
  }
  write_index_set((dir / "dra2.isprites").string(), shared);
  for (int n = 1; n < 6; ++n) write_index_set((dir / ("lib_ovl" + std::to_string(n) + ".isprites")).string(), own);
  std::vector<uint16_t> plain(16, 0), piece(16, 0);
  plain[1] = kFlame;
  plain[2] = plain[3] = kWrong;
  piece[3] = kPiece;
  write_palettes((dir / "lib.palettes").string(), {{0, plain}, {kPiecePalette, piece}});
}

static int coloured(const Framebuffer& fb, bool (*is)(uint32_t)) {
  int n = 0;
  for (int y = 0; y < fb.height(); ++y)
    for (int x = 0; x < fb.width(); ++x) n += is(fb.get(x, y));
  return n;
}

// Beaten, it falls apart, and each piece turns to flame: at no frame is there
// a piece in colours that aren't its own, or a picture that isn't the flame's.
static void test_pieces_burst_cleanly() {
  set_table("enemy.explode_small", {2, 1, 2, 2, 2, 3, 2, 4, 2, 5, 2, 6, 2, 7, 2, 8, 255, 0});
  set_table("enemy.explode_big", {2, 1, 2, 2, 2, 3, 255, 0});
  std::vector<long long> pieces;
  for (int k = 0; k < 7; ++k) pieces.insert(pieces.end(), {0, k % 3 - 1, 0, -3, 0x40, 20 + k * 6});
  set_table("enemy.dhuron_pieces", pieces);
  const fs::path dir = fs::temp_directory_path() / "requiem_dhuron_test";
  write_pictures(dir);
  Game g;
  g.set_view_width(256);
  std::string err;
  CHECK(g.load_sprite_sets(dir.string(), err), "%s", err.c_str());
  Game::StageData library;
  library.einit = {{0x8003, 1, 0, kPiecePalette, 0x92}};
  g.set_stage_data("lib", library);
  g.set_room(hall("lib"));
  g.spawn_enemy(EnemyKind::Dhuron, 180, 160);
  for (int f = 0; f < 10; ++f) g.step(InputFrame{0});
  for (Enemy& e : all(g))
    if (e.kind == EnemyKind::Dhuron) e.defeated = true;
  int wrong = 0, pieces_seen = 0, flames_seen = 0, frames = 0;
  for (; frames < 200 && !all(g).empty(); ++frames) {
    g.step(InputFrame{0});
    Framebuffer fb;
    g.render(fb);
    pieces_seen += coloured(fb, [](uint32_t c) { return green(c) == 255 && red(c) < 64 && blue(c) < 64; }) > 0;
    flames_seen += coloured(fb, [](uint32_t c) { return red(c) == 255 && blue(c) < 128; }) > 0;
    wrong += coloured(fb, [](uint32_t c) { return red(c) == 255 && blue(c) == 255 && green(c) < 128; }) > 0;
  }
  CHECK(pieces_seen > 20 && flames_seen > 20, "pieces in %d frames, flames in %d", pieces_seen, flames_seen);
  CHECK(wrong == 0, "wrong colours or pictures in %d of %d frames", wrong, frames);
  fs::remove_all(dir);
}

int main() {
  test_lightning_turns_to_its_mark();
  test_blast_threads();
  test_lightning_has_no_seam();
  test_pieces_burst_cleanly();
  if (g_failures) std::printf("%d failures\n", g_failures);
  else std::printf("all dhuron tests passed\n");
  return g_failures != 0;
}
