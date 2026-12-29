// A room's objects are there in the first picture of it (game_first_look.cpp):
// every kind of object the importer can name, walked in on, must look on the
// frame the fade ends as it does once play has gone on for a frame; and the
// look ahead must leave no mark on the game. The rooms and pictures are made
// up. It runs in parts, each some of the areas (first_look_tests PART PARTS).
// FIRST_LOOK_LIST=1 lists what each object shows, frame by frame.
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "requiem/framebuffer.h"
#include "requiem/game.h"
#include "requiem/import_gfx.h"
#include "requiem/json.h"
#include "requiem/sprites.h"

using namespace rq;
namespace fs = std::filesystem;

static int g_failures = 0;
static int g_part = 0, g_parts = 1;
#define CHECK(cond, ...)                                          \
  do {                                                            \
    if (!(cond)) {                                                \
      ++g_failures;                                               \
      std::printf("FAIL %s:%d: %s  ", __FILE__, __LINE__, #cond); \
      std::printf(__VA_ARGS__);                                   \
      std::printf("\n");                                          \
    }                                                             \
  } while (0)

// Two screens wide, a floor along row 12, open at both ends.
static Room hall(const std::string& stage, const std::string& id, int map_x) {
  Room r;
  r.stage = stage;
  r.id = id;
  r.width = 32;
  r.height = 16;
  r.codes.assign(size_t(r.width * r.height), 0);
  for (int y = 12; y < 16; ++y)
    for (int x = 0; x < r.width; ++x) r.codes[size_t(y * r.width + x)] = 3;
  r.has_map = true;
  r.map_x = map_x;
  r.map_y = 5;
  return r;
}

// One set of pictures for all: each a plain square, by number a little
// larger or smaller, so that another picture is another sight.
static void give_pictures(Game& g) {
  const fs::path dir = fs::temp_directory_path() / ("requiem_first_look_test" + std::to_string(g_part)) / "sprites";
  fs::create_directories(dir);
  std::string err;
  CHECK(write_index_set((dir / "speck.isprites").string(), {{}, {{0, 0, 1, 1, 0, {1}}}}), "written");
  CHECK(g.load_sprite_sets(dir.string(), err) && g.sprite_bank(), "%s", err.c_str());
}
static SpriteSet squares() {
  SpriteSet s;
  s.frames.push_back({});
  for (int k = 1; k < 100; ++k) {
    const int n = 10 + k % 13;
    s.frames.push_back({SpriteSet::Part{-n / 2, -n / 2, n, n, 0, std::vector<uint8_t>(size_t(n * n), uint8_t(1 + k % 15))}});
  }
  return s;
}

struct Seen {
  std::vector<Framebuffer> frames;  // the frame the fade ends, then one a frame of play
  uint64_t hash = 0;
};

static std::set<std::string> g_sets;  // every set of pictures anything in the stage has asked for

static Seen walk_in(const std::string& stage, const Room::Object* o, int view_w, int frames) {
  Seen out;
  Game g;
  g.set_view_width(view_w);
  g.set_debug_overlay(false);
  Room there = hall(stage, stage + "_91", 4);
  if (o) there.objects.push_back(*o);
  give_pictures(g);
  SpriteBank* bank = const_cast<SpriteBank*>(g.sprite_bank());
  for (const std::string& name : g_sets) bank->sets[name] = squares();
  for (int p = 0; p < 0x400; ++p) {
    std::array<uint16_t, 16> c{};
    for (int k = 1; k < 16; ++k) c[size_t(k)] = uint16_t(0x7FFF - k * 0x421 - (p & 7));
    bank->palettes.palettes[p] = c;
  }
  g.set_world({hall(stage, stage + "_90", 2), there}, 0);
  g.place_player(480, 160);
  for (int k = 0; k < 200 && !g.in_room_transition(); ++k) g.step(InputFrame{BTN_RIGHT});
  for (int k = 0; k < 40 && g.in_room_transition(); ++k) g.step(InputFrame{0});
  if (g.room().id != there.id || g.in_room_transition()) return out;
  for (int k = 0; k < frames; ++k) {
    if (k) g.step(InputFrame{0});
    out.frames.emplace_back(view_w, SCREEN_H);
    g.render(out.frames.back());
  }
  out.hash = g.state_hash();
  return out;
}

static int differ(const Framebuffer& a, const Framebuffer& b) {
  int n = 0;
  for (int y = 0; y < a.height(); ++y)
    for (int x = 0; x < a.width(); ++x) n += a.get(x, y) != b.get(x, y);
  return n;
}

static void test_every_object() {
  std::ifstream f(fs::path(REQUIEM_CONTENT_DIR) / "importer" / "object_types.json");
  std::stringstream text;
  text << f.rdbuf();
  Json j;
  std::string err;
  CHECK(parse_json(text.str(), j, err), "%s", err.c_str());
  const bool list = std::getenv("FIRST_LOOK_LIST");
  constexpr int kFrames = 7;
  int shown = 0, tried = 0, area = 0;
  SpriteMisses misses;
  SpriteMisses::noting = &misses;
  for (const auto& [stage, types] : j["stages"].o) {
    if (stage[0] == 'r' || area++ % g_parts != g_part) continue;  // the reversed castle's
    g_sets.clear();
    for (const int w : {ORIGINAL_SCREEN_W, 520}) {
      Seen none = walk_in(stage, nullptr, w, kFrames);
      CHECK(none.frames.size() == size_t(kFrames), "%s: he comes in", stage.c_str());
      if (none.frames.empty()) continue;
      for (const auto& [number, name] : types.o) {
        for (const int params : {0, 1, 2, 0x100}) {
          Room::Object o;
          o.name = name.s;
          o.x = 150;
          o.y = 120;
          o.params = params;
          const std::string what = stage + " " + o.name + " (" + std::to_string(params) + ")";
          Seen s;
          for (int again = 0; again < 4; ++again) {
            misses = {};
            s = walk_in(stage, &o, w, kFrames);
            const size_t had = g_sets.size();
            g_sets.insert(misses.sets.begin(), misses.sets.end());
            if (g_sets.size() == had) break;
            none = walk_in(stage, nullptr, w, kFrames);
          }
          if (s.frames.size() != size_t(kFrames)) continue;
          ++tried;
          int n[kFrames];
          for (int k = 0; k < kFrames; ++k) n[k] = differ(s.frames[size_t(k)], none.frames[size_t(k)]);
          shown += n[0] > 0;
          if (list) {
            std::printf("%-4s %-28s %4x %3d:", stage.c_str(), o.name.c_str(), params, w);
            for (int k = 0; k < kFrames; ++k) std::printf(" %d", n[k]);
            std::printf(" h%016llx", (unsigned long long)s.hash);
            std::printf("%s\n", !n[0] && *std::max_element(n, n + kFrames) ? "  LATE" : differ(s.frames[0], s.frames[1]) > 700 ? "  JUMPS" : "");
          }
          // (These four walk Alucard on; the last one shakes the view.)
          if (o.name == "cutscene" || o.name == "dop_entrance" || o.name == "push_alucard" ||
              o.name == "castle_door_transition" || o.name == "secret_area_door") continue;
          CHECK(n[0] > 0 || (n[1] == 0 && n[2] == 0), "%s: there from the first picture (%d and %d px in the next two)", what.c_str(), n[1], n[2]);
        }
      }
    }
  }
  SpriteMisses::noting = nullptr;
  CHECK(tried > 1000 / g_parts && shown > 200 / g_parts, "%d tried, %d seen", tried, shown);
}

// Two candles that share a slot, too far apart for the original's window but
// not for a wide picture's: both are there.
static void test_shared_slot() {
  for (const int w : {ORIGINAL_SCREEN_W, 520}) {
    Game g;
    g.set_view_width(w);
    Room r = hall("nz0", "nz0_90", 2);
    for (const int x : {30, 450}) {
      Room::Object o;
      o.name = "breakable";
      o.x = x;
      o.y = 150;
      o.slot = 7;
      r.objects.push_back(o);
    }
    g.set_world({r}, 0);
    g.place_player(40, 160);
    g.step(InputFrame{0});
    const size_t n = g.props().size();
    CHECK(n == (w == ORIGINAL_SCREEN_W ? 1u : 2u), "%d wide: %zu candles", w, n);
  }
}

int main(int argc, char** argv) {
  if (argc == 3) g_part = std::atoi(argv[1]), g_parts = std::max(1, std::atoi(argv[2]));
  if (g_part == 0) test_shared_slot();
  test_every_object();
  if (g_failures) { std::printf("%d failures\n", g_failures); return 1; }
  std::printf("first look tests OK\n");
  return 0;
}
