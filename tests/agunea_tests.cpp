// The Agunea, the lightning sub-weapon (Dec 30 2026): its shot is a thin
// thread of purple light, black where it left him, and what strikes a foe is
// solid. With a hall and numbers of our own.
#include <algorithm>
#include <cstdio>
#include <string>

#include "../core/src/render.h"
#include "requiem/hand_shots.h"
#include "requiem/hero_lights.h"
#include "requiem/room.h"
#include "requiem/sfx_ids.h"
#include "requiem/subweapons.h"

using namespace rq;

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

struct Bench {
  Room room;
  Player p;
  HandShots shots;
  HandContext c;
  uint32_t seed = 1;
  explicit Bench(bool left) {
    std::string text = "name t\n---\n", err;
    for (int y = 0; y < 16; ++y) {
      std::string row(32, y == 0 || y > 11 ? '#' : '.');
      if (y == 11) row[2] = 'P';
      text += row + "\n";
    }
    CHECK(parse_room_text(text, room, err), "%s", err.c_str());
    p.x = fx_from_int(left ? 220 : 36);
    p.y = fx_from_int(150);
    p.facing_left = left;
    fresh();
  }
  void fresh() {
    c = HandContext{};
    c.room = &room;
    c.player = &p;
    c.random = [this] { return int((seed = seed * 1103515245u + 12345u) >> 16 & 0xFF); };
    c.item_stats = [](int, int) { return HitStats{}; };
    c.sub_stats = c.spell_stats = [](int) { return HitStats{}; };
    c.pay_hearts = [](int) { return true; };
  }
};

// In flight: every dot on the screen is on its way, purple, and the brighter
// the nearer its tip.
static void test_shot() {
  for (const bool left : {false, true}) {
    Bench b(left);
    CHECK(b.shots.throw_sub(subweapon::AGUNEA, b.c), "thrown");
    const int from = fx_floor(b.p.x), way = left ? -1 : 1;
    int seen = 0;
    for (int f = 1; f <= 36; ++f) {
      b.fresh();
      b.shots.update(b.c);
      Framebuffer fb(256, 240);
      fb.fill_rect(0, 0, 256, 240, rgb(0, 0, 0));
      draw_fx(fb, b.shots.fx, nullptr, -1, 2, 0, 0, 0);
      int rows = 0, off = 0, brightest = 0;
      const int tip = from + way * 6 * f;
      for (int y = 0; y < 240; ++y) {
        int last = 0;
        bool any = false;
        for (int k = 0; k < 256; ++k) {
          const int x = left ? 255 - k : k;
          const uint32_t c = fb.get(x, y);
          if (!red(c) && !green(c) && !blue(c)) continue;
          any = true;
          off += green(c) != 0 || red(c) > blue(c) || blue(c) < last || (x - from) * way <= 0 || (tip - x) * way < 0;
          last = blue(c);
          brightest = std::max(brightest, last);
        }
        rows += any;
      }
      CHECK(off == 0, "facing %s, frame %d: %d dots aren't a purple thread's", left ? "left" : "right", f, off);
      const int want = f <= 30 ? 0x80 - 4 * f : 0;
      CHECK(brightest == want && rows == (want > 0), "frame %d: blue %d on %d rows, not %d", f, brightest, rows, want);
      seen += rows;
    }
    CHECK(seen == 30, "seen for %d frames", seen);
  }
}

// On a foe: three strokes with each blow, solid, and the screen isn't lit.
static void test_strike() {
  Bench b(false);
  CHECK(b.shots.throw_sub(subweapon::AGUNEA, b.c), "thrown");
  int blows = 0, pieces = 0, clear = 0, lit = 0;
  size_t most = 0;
  for (int f = 0; f < 60; ++f) {
    b.fresh();
    b.c.held = BTN_UP | BTN_ATTACK;
    b.c.targets.push_back({3, 150, 140});
    size_t strokes = 0;
    for (HandShot& s : b.shots.shots) {
      if (s.kind == ShotKind::Agunea && f == 10) { s.hit = 1; s.target = 3; }
      strokes += s.kind == ShotKind::Bolt;
    }
    most = std::max(most, strokes);
    b.shots.update(b.c);
    for (const HandSound& s : b.c.sounds) blows += s.id == sfx::THUNDER_B;
    lit += b.c.flash;
    for (const FxPrim& p : b.shots.fx.prims)
      if (p.kind == FxPrim::Kind::Quad) { ++pieces; clear += p.blend != blend_mode::NONE; }
  }
  CHECK(blows == 4 || blows == 5, "%d blows", blows);
  CHECK(most >= 3 && pieces > 100, "%zu strokes, %d pieces", most, pieces);
  CHECK(clear == 0, "%d of %d pieces are see-through", clear, pieces);
  CHECK(lit == 0, "the whole screen lights up");
}

// The Rebound Stone's sparks had the same grey end.
static void test_sparks() {
  Bench b(false);
  CHECK(b.shots.throw_sub(subweapon::REBOUND_STONE, b.c), "thrown");
  int sparks = 0, grey_ends = 0;
  for (int f = 0; f < 60; ++f) {
    b.fresh();
    b.shots.update(b.c);
    for (const FxPrim& p : b.shots.fx.prims) {
      if (p.kind != FxPrim::Kind::Line || p.c[0].r == p.c[0].g) continue;  // (its own trail is grey)
      ++sparks;
      grey_ends += p.c[1].r || p.c[1].g || p.c[1].b;
    }
  }
  CHECK(sparks > 0 && grey_ends == 0, "%d of %d sparks end in grey", grey_ends, sparks);
}

int main() {
  test_shot();
  test_strike();
  test_sparks();
  if (g_failures) std::printf("%d failures\n", g_failures);
  else std::printf("agunea: all passed\n");
  return g_failures != 0;
}
