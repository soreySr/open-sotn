// The Ectoplasm circles its own spot in the room, whatever Alucard and the
// camera do (it used to go along with him, out of reach), with made-up rooms.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "requiem/enemy.h"
#include "requiem/game.h"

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

// A long hall, its floor at 192, with one Ectoplasm placed at (x, y); he
// comes in at its left end.
struct Hall {
  Game g;
  Hall(int x, int y, int params, uint32_t more_flags = 0) {
    std::string text = "name t\n---\n", err;
    for (int row_no = 0; row_no < 16; ++row_no) {
      std::string row(80, row_no < 1 || row_no >= 12 ? '#' : '.');
      row.front() = row.back() = '#';
      if (row_no == 11) row[3] = 'P';
      text += row + "\n";
    }
    Room r;
    CHECK(parse_room_text(text, r, err), "%s", err.c_str());
    r.objects.push_back({"ectoplasm", x, y, params});
    r.objects.back().slot = 0;
    EnemyDefs defs = builtin_enemy_defs();
    defs["ectoplasm"].flags |= more_flags;
    defs["ectoplasm"].attack = 0;
    g.set_enemy_defs(defs);
    g.set_view_width(256);
    g.set_room(r);
  }
  void step(uint16_t b = 0) { g.step(InputFrame{b}); }
  const Enemy* blob() const {
    for (const Enemy& e : g.enemies())
      if (!e.gone && e.kind == EnemyKind::Ectoplasm) return &e;
    return nullptr;
  }
};

// It is at the same place on every frame, whether he walks or stands still,
// and never further from its spot than its circle and its bob.
static void test_moves_by_itself() {
  for (const int params : {0, 1}) {
    constexpr int X = 240, Y = 100;
    const int across = params ? 64 : 56, up = (params ? 24 : 32) + 2;
    Hall walks(X, Y, params), stands(X, Y, params);
    const int camera = walks.g.camera_x();
    int left = X, right = X, together = 0;
    for (int f = 0; f < 600; ++f) {
      walks.step(f < 260 ? BTN_RIGHT : f < 420 ? BTN_LEFT : 0);
      stands.step();
      const Enemy *a = walks.blob(), *b = stands.blob();
      CHECK(a && b, "params %d, frame %d: it is there", params, f);
      if (!a || !b) return;
      const int x = fx_floor(a->x), y = fx_floor(a->y);
      together += a->x == b->x && a->y == b->y;
      CHECK(std::abs(x - X) <= across + 1 && std::abs(y - Y) <= up + 1, "params %d, frame %d: at %d, %d", params, f, x, y);
      if (g_failures > 5) return;
      left = std::min(left, x);
      right = std::max(right, x);
      if (f == 259) CHECK(walks.g.camera_x() > camera + 100, "the camera went along: %d", walks.g.camera_x());
    }
    CHECK(together == 600, "params %d: his walking changes nothing (%d of 600 frames)", params, together);
    CHECK(left < X - across + 4 && right > X + across - 4, "params %d: all round its circle, %d to %d", params, left, right);
  }
}

// He walks up to one placed well ahead of him, and his sword reaches it.
static void test_can_be_struck() {
  Hall h(420, 170, 0);
  int hp = -1;
  for (int f = 0; f < 900; ++f) {
    const Enemy* e = h.blob();
    if (e && hp < 0) hp = e->hp;
    if (hp >= 0 && (!e || e->hp < hp)) return;
    const int dx = e ? fx_floor(e->x) - fx_floor(h.g.player().x) : 420 - fx_floor(h.g.player().x);
    uint16_t b = std::abs(dx) > 24 ? (dx > 0 ? BTN_RIGHT : BTN_LEFT) : 0;
    if (std::abs(dx) < 36 && f % 24 == 0) b |= BTN_ATTACK;
    h.step(b);
  }
  CHECK(false, "he never got to strike it");
}

// One whose spot is just inside the window it comes alive in stays, though its
// circle goes out of it; gone past, it is let go, and it comes back with its spot.
static void test_stays_with_its_spot() {
  for (const uint32_t flags : {0u, eflag::DESTROY_BARELY_OFF}) {
    Hall h(318, 100, 0, flags);
    for (int f = 0; f < 700; ++f) {
      h.step(f % 50 == 0 ? BTN_ATTACK : 0);  // (each swing widens its circle)
      CHECK(h.blob(), "flags %x, frame %d: it stays", flags, f);
      if (!h.blob()) return;
    }
    for (int f = 0; f < 700 && h.blob(); ++f) h.step(BTN_RIGHT);
    CHECK(!h.blob(), "flags %x: let go once he is far past it", flags);
    for (int f = 0; f < 700 && !h.blob(); ++f) h.step(BTN_LEFT);
    const Enemy* e = h.blob();
    CHECK(e && std::abs(fx_floor(e->x) - 318) <= 57, "flags %x: back at its spot", flags);
  }
}

int main() {
  test_moves_by_itself();
  test_can_be_struck();
  test_stays_with_its_spot();
  if (g_failures) { std::printf("%d failures\n", g_failures); return 1; }
  std::printf("ectoplasm tests passed\n");
  return 0;
}
