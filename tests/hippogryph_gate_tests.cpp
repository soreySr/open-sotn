// The gates of the Hippogryph's room, each a tall piece above the doorway and
// a short one below it, slide into the room's stone: they show in the doorway
// and in the open air over it, and never on the stone. Before, during and
// after the fight. A made-up room and pictures.
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

#include "requiem/enemy.h"
#include "requiem/framebuffer.h"
#include "requiem/game.h"
#include "requiem/hippogryph.h"
#include "requiem/import_gfx.h"
#include "requiem/input.h"
#include "requiem/room.h"
#include "requiem/sprites.h"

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

constexpr int kWide = 32, kHigh = 16, kColour = 0x3F0;
constexpr int kSkyFoot = 80, kDoorTop = 96, kDoorFoot = 160;  // room px: stone between, and below the doorway
enum Picture : uint16_t { AIR, STONE, CLEAR };                // CLEAR: solid, with nothing to see

static const Tileset& tiles() {
  static Tileset t;
  if (t.pixels.empty())
    for (uint32_t c : {0xFF604020u, 0u}) t.pixels.insert(t.pixels.end(), 256, c);
  return t;
}

static Room gallery() {
  Room r;
  r.id = "bo5_90";
  r.name = "gallery";
  r.stage = "bo5";
  r.width = kWide;
  r.height = kHigh;
  r.codes.assign(kWide * kHigh, 0);
  r.fg.assign(kWide * kHigh, AIR);
  r.tiles = &tiles();
  r.fg_z = 0x60;
  r.has_map = true;
  r.spawn_tx = 12;
  r.spawn_ty = 11;
  for (int y = 0; y < kHigh; ++y)
    for (int x = 0; x < kWide; ++x) {
      const bool end = x < 3 || x >= kWide - 3;
      const int foot = y * 16;
      if (end ? (foot >= kSkyFoot && foot < kDoorTop) || foot >= kDoorFoot : y >= 12) {
        r.codes[size_t(y * kWide + x)] = col::BLOCK;
        r.fg[size_t(y * kWide + x)] = STONE;
      }
    }
  for (int right : {0, 1})
    for (int y = kDoorTop / 16; y < kDoorFoot / 16; ++y) {
      const std::string name = "hip_gate_" + std::to_string(right);
      r.swaps.push_back({name, right ? 30 : 1, y, col::BLOCK, CLEAR});
      r.swaps.push_back({name + "_open", right ? 30 : 1, y, 0, AIR});
    }
  r.objects.push_back({"rbo3door", 16, 32, 0});
  r.objects.push_back({"rbo3door", 464, 32, 1});
  r.objects.push_back({"hippogryph", 256, 150, 0});
  return r;
}

static SpriteSet::Part slab(int x, int y, int w, int h) {
  SpriteSet::Part p;
  p.x = x;
  p.y = y;
  p.w = w;
  p.h = h;
  p.palette = kColour;
  p.index.assign(size_t(w * h), 1);
  return p;
}

struct Seen { int air = 0, stone_above = 0, door = 0, stone_below = 0; };

struct Fight {
  Game g;
  Framebuffer fb;
  Fight(const fs::path& dir, int view) {
    g.set_view_width(view);
    g.set_debug_overlay(false);
    std::string error;
    CHECK(g.load_sprite_sets(dir.string(), error) && g.sprite_bank(), "%s", error.c_str());
    SpriteBank* bank = const_cast<SpriteBank*>(g.sprite_bank());
    SpriteSet set;
    set.frames.resize(15);
    set.frames[12].push_back(slab(1, 3, 14, 58));   // the left tall piece
    set.frames[13].push_back(slab(17, 3, 14, 58));  // the right one, 16 px from its middle
    set.frames[14].push_back(slab(1, 2, 14, 30));   // a short piece
    bank->sets["bo5_ovl1"] = set;
    bank->palettes.palettes[kColour] = {0, 0x7C1F};
    bank->shared.palettes[kColour] = {0, 0x7C1F};
    g.set_world({gallery()}, 0);
  }
  // Where the gate at one end shows, with the view there (a frame goes by).
  Seen look(bool right) {
    const fx x = g.player().x, y = g.player().y;
    g.place_player(right ? 440 : 72, fx_floor(y));
    step(1);
    g.render(fb);
    Seen s;
    const uint32_t colour = psx_rgb(0x7C1F);
    for (int sy = 0; sy < fb.height(); ++sy)
      for (int sx = 0; sx < fb.width(); ++sx) {
        const int rx = sx + g.view_x(), ry = sy + g.camera_y();
        if (fb.get(sx, sy) != colour || (rx < 256) == right) continue;
        ++(ry < kSkyFoot ? s.air : ry < kDoorTop ? s.stone_above : ry < kDoorFoot ? s.door : s.stone_below);
      }
    g.place_player(fx_floor(x), fx_floor(y));
    return s;
  }
  void step(int frames, uint16_t held = 0) {
    for (int k = 0; k < frames; ++k) g.step(InputFrame{held});
  }
  const Enemy* piece(int params) const {
    for (const Enemy& e : g.enemies())
      if (e.kind == EnemyKind::HipGate && e.params == params) return &e;
    return nullptr;
  }
  void check(const char* when, bool shut) {
    for (bool right : {false, true}) {
      const Seen s = look(right);
      const char* const end = right ? "right" : "left";
      CHECK(s.stone_above == 0 && s.stone_below == 0, "%s, %s end: %d px of the gate on the stone above, %d below", when, end,
            s.stone_above, s.stone_below);
      CHECK(shut ? s.door >= 14 * 60 : s.door == 0, "%s, %s end: %d px of it in the doorway", when, end, s.door);
      CHECK(s.air > 0 || shut, "%s, %s end: held up in the open air", when, end);
    }
  }
};

static void test_gates(const fs::path& dir, int view) {
  Fight f(dir, view);
  for (int x : {440, 100}) {  // (each end comes to be as he gets near)
    f.g.place_player(x, 180);
    f.step(4);
  }
  CHECK(f.piece(0) && f.piece(1) && f.piece(2) && f.piece(3), "view %d: two pieces at each end", view);
  f.check("before the fight", false);

  f.g.place_player(200, 180);
  bool moving = false;
  for (int k = 0; k < 200 && !(f.piece(0) && f.piece(0)->step == 3 && f.piece(2)->step == 3); ++k) {
    f.step(1);
    if (!f.piece(0) || f.piece(0)->step != 2) continue;
    moving = true;
    for (bool right : {false, true}) {
      const Seen s = f.look(right);
      CHECK(s.stone_above + s.stone_below == 0, "view %d, closing: %d px on the stone", view, s.stone_above + s.stone_below);
    }
  }
  CHECK(moving, "view %d: the gates close", view);
  f.check("shut", true);

  // Beaten, and its prize taken.
  for (int k = 0; k < 3000 && !(f.piece(0) && f.piece(0)->step == 5 && f.piece(3)->step == 5); ++k) {
    const bool down = f.g.castle_flags().has(UpperFlag::Hippogryph);
    if (k % 50 == 0 && !down) f.g.beat_everything();
    if (down) f.g.place_player(hip_fight::PRIZE_X, 180);
    f.step(1);
  }
  CHECK(f.piece(0) && f.piece(0)->step == 5, "view %d: the gates open", view);
  f.check("after the fight", false);
}

int main() {
  const fs::path dir = fs::temp_directory_path() / "requiem_hippogryph_gate_tests";
  fs::create_directories(dir);
  CHECK(write_index_set((dir / "speck.isprites").string(), {{}, {{0, 0, 1, 1, 0, {1}}}}), "a pack has pictures");
  for (int view : {256, 342}) test_gates(dir, view);
  if (!g_failures) std::printf("hippogryph gates: all passed\n");
  return g_failures != 0;
}
