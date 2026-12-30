// Pieces of a beaten foe fall out of the picture and are gone, and their noise
// with them: the Valhalla Knight's went on falling below the room, the first
// bursting eight times a second until Alucard left.
#include <cstdio>
#include <string>

#include "requiem/game.h"
#include "requiem/sfx_ids.h"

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

static Room hall() {
  std::string text = "name t\n---\n", err;
  for (int y = 0; y < 16; ++y) {
    std::string row(32, y < 13 ? '.' : '#');
    row.front() = row.back() = '#';
    if (y == 12) row[8] = 'P';
    text += row + "\n";
  }
  Room r;
  CHECK(parse_room_text(text, r, err), "%s", err.c_str());
  return r;
}

static int alive(const Game& g, EnemyKind kind) {
  int n = 0;
  for (const Enemy& e : g.enemies()) n += !e.gone && e.kind == kind;
  return n;
}

int main() {
  for (const EnemyKind kind : {EnemyKind::ValhallaPiece, EnemyKind::WereskeletonPiece}) {
    Game g;
    g.set_room(hall());
    for (int k = 0; k < 20; ++k) g.step(InputFrame{0});
    g.spawn_enemy(kind, 160, 120);
    const_cast<Enemy&>(g.enemies().back()).flags = eflag::DESTROY_OFF | eflag::DESTROY_BARELY_OFF;  // (as they are made)
    g.take_sound_events();
    int heard = 0, late = 0;
    for (int k = 0; k < 600; ++k) {
      g.step(InputFrame{0});
      for (const int id : g.take_sound_events()) (k < 200 ? heard : late) += id == sfx::EXPLODE_FAST_B;
      if (k == 3) CHECK(alive(g, kind) == 1, "still in the picture (kind %d)", int(kind));
    }
    CHECK(alive(g, kind) == 0, "gone once it has left the picture (kind %d)", int(kind));
    if (kind == EnemyKind::ValhallaPiece) CHECK(heard > 0 && late == 0, "heard as it falls, then silent (%d, %d)", heard, late);
  }
  if (g_failures) { std::printf("%d checks of fallen pieces failed\n", g_failures); return 1; }
  std::puts("fallen pieces checks passed");
  return 0;
}
