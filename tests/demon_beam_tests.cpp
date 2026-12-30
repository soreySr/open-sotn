// The light in which the Lesser Demon calls up his minions stands in the room,
// where he hangs: walking or jumping about, which moves the view, never moves
// it, whichever way he faces and however wide the picture is. The room and
// every table are made up.
#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

#include "requiem/enemy.h"
#include "requiem/framebuffer.h"
#include "requiem/game.h"
#include "requiem/game_tables.h"
#include "requiem/input.h"
#include "requiem/lesser_demon.h"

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

static void set_table(const std::string& id, std::vector<long long> v) {
  for (GameTableBase* t : game_tables())
    if (t->id() == id) {
      v.resize(t->ints(), 0);
      CHECK(t->set(v), "%s", id.c_str());
      return;
    }
  CHECK(false, "no table %s", id.c_str());
}

constexpr int kTiles = 48, kFloor = 44;  // three screens across and down; the floor's row
constexpr int kDisplay = 48;             // his health's display, at the picture's top, may hide some of the light

static Room arena() {
  std::string text = "name t\n---\n";
  for (int y = 0; y < kTiles; ++y) {
    std::string row(kTiles, y < 1 || y >= kFloor ? '#' : '.');
    row.front() = row.back() = '#';
    if (y == kFloor - 1) row[24] = 'P';
    text += row + "\n";
  }
  Room r;
  std::string err;
  CHECK(parse_room_text(text, r, err), "%s", err.c_str());
  r.stage = "lib";
  r.id = "lib_90";
  return r;
}

static std::vector<Enemy>& all(Game& g) { return const_cast<std::vector<Enemy>&>(g.enemies()); }
static Enemy* demon(Game& g) {
  for (Enemy& e : all(g))
    if (e.kind == EnemyKind::LesserDemon) return &e;
  return nullptr;
}

// What the light changes in the picture: its columns, in room px, and whether
// it is whole from its top to the picture's foot.
struct Light {
  int left = 1 << 20, right = -1, top = 1 << 20;
  bool whole = true;
  bool any() const { return right >= 0; }
};

static Light light_of(Game& g) {
  Light l;
  Framebuffer with, without;
  g.render(with);
  std::vector<int> kept;
  kept.swap(demon(g)->path);
  g.render(without);
  kept.swap(demon(g)->path);
  for (int y = 0; y < with.height(); ++y) {
    bool lit = false;
    for (int x = 0; x < with.width(); ++x) {
      if (with.get(x, y) == without.get(x, y)) continue;
      lit = true;
      l.left = std::min(l.left, x + g.view_x());
      l.right = std::max(l.right, x + g.view_x());
    }
    if (lit) l.top = std::min(l.top, y);
    else if (y >= kDisplay && l.top < with.height()) l.whole = false;
  }
  return l;
}

// He calls one up at `demon_x` while Alucard, first at `from`, walks to and
// fro and jumps.
static void test_beam(int view, int demon_x, int from) {
  Game g;
  g.set_view_width(view);
  g.set_room(arena());
  g.place_player(from, kFloor * 16 - 40);
  for (int f = 0; f < 60; ++f) g.step(InputFrame{0});
  g.spawn_enemy(EnemyKind::LesserDemon, demon_x, 0x260);
  for (int f = 0; f < 2; ++f) g.step(InputFrame{0});
  Enemy* e = demon(g);
  CHECK(e != nullptr, "no demon");
  if (!e) return;
  e->step = lib_fight::SUMMON;
  e->step_s = e->pose = e->pose_timer = 0;
  const bool right = demon_x <= from;
  int frames = 0, off = 0, worst = 0, broken = 0, view_low = 1 << 20, view_high = 0, up_low = 1 << 20, up_high = 0, came_at = -1;
  for (int f = 0; f < 400; ++f) {
    uint16_t held = uint16_t((f / 30) % 2 == (right ? 1 : 0) ? BTN_LEFT : BTN_RIGHT);
    if (f % 60 < 20) held |= BTN_JUMP;
    g.mutable_player().invincible_timer = 60;  // nothing stops his walk
    const size_t before = all(g).size();
    g.step(InputFrame{held});
    e = demon(g);
    if (!e || e->step != lib_fight::SUMMON) break;
    for (size_t k = before; came_at < 0 && k < all(g).size(); ++k)
      if (all(g)[k].params == 0x10) came_at = fx_floor(all(g)[k].x);
    const Light l = light_of(g);
    if (!l.any()) continue;
    ++frames;
    view_low = std::min(view_low, g.view_x());
    view_high = std::max(view_high, g.view_x());
    up_low = std::min(up_low, g.camera_y());
    up_high = std::max(up_high, g.camera_y());
    const int middle = (l.left + l.right + 1) / 2, want = fx_floor(e->x) + (right ? -8 : 8);
    off += std::abs(middle - want) > 1;
    worst = std::max(worst, std::abs(middle - want));
    broken += !l.whole && (e->sub == 2 || e->sub == 3);
  }
  std::printf("picture %d, he looks %s: light in %d frames, view over %d..%d by %d..%d, at most %d px off\n", view,
              right ? "right" : "left", frames, view_low, view_high, up_low, up_high, worst);
  CHECK(frames > 100, "light in %d frames", frames);
  CHECK(view > 700 || view_high - view_low > 20, "the view stood still");
  CHECK(up_high - up_low > 20, "the view didn't rise with him");
  CHECK(off == 0, "picture %d: off its place in %d of %d frames, by %d px at most", view, off, frames, worst);
  CHECK(broken == 0, "a hole in it in %d frames", broken);
  CHECK(came_at == demon_x + (right ? -8 : 8), "the minion came at %d, he is at %d", came_at, demon_x);
}

int main() {
  set_table("demon.feet", {0, 0x20, 0, -8, 8, -8});
  set_table("demon.summon", {4, 1, 4, 2, 48, 3, 4, 4, 4, 5, 255, 0});
  set_table("demon.beam_colours", std::vector<long long>(21, 0x60));
  for (const int view : {256, 520, 760}) {  // the original's, a phone's, one that shows the whole room
    test_beam(view, 0x190, 0x1A8);
    test_beam(view, 0x1C0, 0x1A8);
  }
  if (g_failures == 0) std::printf("all demon beam tests passed\n");
  return g_failures ? 1 : 0;
}
