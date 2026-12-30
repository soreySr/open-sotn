// The librarian's talk starts at his own door and nowhere else. His room goes on
// a floor below him, with a door of its own, and a jump down there used to set
// the talk off. And the box in the corner that hides there doesn't come back
// outside. With made-up rooms and a made-up script.
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "requiem/cutscene.h"
#include "requiem/game.h"
#include "requiem/input.h"
#include "requiem/librarian.h"
#include "requiem/room.h"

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

static void fill(Room& r, int x0, int y0, int x1, int y1, uint8_t code) {
  for (int y = y0; y < y1; ++y)
    for (int x = x0; x < x1; ++x) r.codes[size_t(y * r.width + x)] = code;
}

static Room box(const char* id, int w, int h, int map_x, int map_y) {
  Room r;
  r.id = r.name = id;
  r.stage = "lib";
  r.width = w * 16;
  r.height = h * 16;
  r.codes.assign(size_t(r.width * r.height), col::BLOCK);
  r.has_map = true;
  r.map_x = map_x;
  r.map_y = map_y;
  r.spawn_tx = r.width / 2;
  r.spawn_ty = 9;
  return r;
}

constexpr int kBelow = 256;  // where the floor below him begins
enum { HIS_ROOM, UPPER_HALL, LOWER_HALL };

// His room, two floors high and shut off from one another, and a hall outside
// each of its doors, which are four blocks high.
static std::vector<Room> library() {
  Room his = box("lib_90", 1, 2, 0, 0), upper = box("lib_91", 2, 1, 1, 0), lower = box("lib_92", 2, 1, 1, 1);
  for (int floor : {0, 16}) fill(his, 1, floor + 3, 15, floor + 10, 0), fill(his, 15, floor + 6, 16, floor + 10, 0);
  fill(his, 1, 13, 15, 19, 0);  // room to jump, below
  for (Room* hall : {&upper, &lower}) fill(*hall, 0, 6, 1, 10, 0), fill(*hall, 1, 3, 31, 10, 0);
  his.objects.push_back({"librarian_chair", 40, 172, 0, -1, 0});
  return {his, upper, lower};
}

// The guide and the menu come in, he steps up to the desk, the menu opens, and
// it is waited for that he is let go.
static CutsceneData talk() {
  CutsceneData d;
  const uint32_t script = 0x80180000, events = 0x80180020;
  d.segments.push_back({script, {12, 0x80, 0, 2, 0, 17, 6, 17, 9, 16, 13, 0}});
  d.segments.push_back({events, {0, 1, 0, 0, librarian::GUIDE_ID, 0, 0, 0, 0, 0,
                                 1, 0, 0, librarian::MENU_ID, 0, 0, 0, 0, 0xFF, 0xFF}});
  for (auto& [at, bytes] : d.segments) bytes.resize(0x20, 0);
  d.scripts.push_back(script);
  return d;
}

struct Visit {
  Game g;
  bool chair_seen = false;
  Visit(int start, int view) {
    g.set_view_width(view);
    g.set_cutscene("lib", talk());
    g.set_world(library(), start);
    for (int f = 0; f < 30; ++f) step(0);
  }
  void step(uint16_t b) {
    g.step(InputFrame{b});
    chair_seen |= g.librarian().here;
  }
  int x() { return fx_floor(g.mutable_player().x); }
  int y() { return fx_floor(g.mutable_player().y); }
  bool quiet() const {
    const LibrarianScene& l = g.librarian();
    return !g.dialogue().active && l.trigger_step == 0 && !l.guide && !l.menu && !l.locked;
  }
  // Through the hall's door on its left; how it went.
  bool go_in(uint16_t with = 0) {
    for (int f = 0; f < 600 && (g.room_index() != HIS_ROOM || g.in_room_transition()); ++f)
      step(uint16_t(BTN_LEFT | (f % 40 < 20 ? with : 0)));
    return g.room_index() == HIS_ROOM;
  }
};

constexpr int kViews[] = {256, 320, 400, 480};

// In below, and all about there: by the door, under his chair, and out and in again.
static void test_nothing_from_below() {
  for (const int view : kViews) {
    for (const uint16_t with : {uint16_t(0), uint16_t(BTN_JUMP)}) {
      Visit v(LOWER_HALL, view);
      CHECK(v.go_in(with) && v.y() > kBelow, "view %d: in by the door below, at %d,%d", view, v.x(), v.y());
      int loud = 0, by_door = 0;
      const auto go = [&](int frames, uint16_t held) {
        for (int f = 0; f < frames && v.g.room_index() == HIS_ROOM; ++f) {
          v.step(uint16_t(held | (f % 60 < 30 ? BTN_JUMP : 0)));
          loud += !v.quiet();
          by_door += v.g.librarian().here && v.x() > 0xE0;
        }
      };
      go(180, 0);           // jumps where he came in
      go(240, BTN_LEFT);    // to the far wall and jumps under the chair
      go(180, 0);
      for (int f = 0; f < 300 && v.x() < 0xE8; ++f) v.step(BTN_RIGHT), loud += !v.quiet();
      go(180, 0);           // and by the door again, still inside
      CHECK(v.chair_seen, "view %d: a jump brings his chair near", view);
      CHECK(by_door > 60, "view %d: he was by the door with it near (%d frames)", view, by_door);
      CHECK(loud == 0, "view %d: nothing starts below him (%d frames)", view, loud);
      CHECK(!v.g.castle_flags().met_librarian, "view %d: and they haven't met", view);
      go(400, BTN_RIGHT);
      CHECK(v.g.room_index() == LOWER_HALL, "view %d: and out again", view);
    }
  }
}

// In by his own door, on foot or jumping: he is met and the menu opens, the
// first time and every time after. The money still being named as he goes in is
// named no more: not in there, nor once he is out.
static void test_his_own_door() {
  for (const int view : kViews) {
    for (const uint16_t with : {uint16_t(0), uint16_t(BTN_JUMP)}) {
      Visit v(UPPER_HALL, view);
      for (int visit = 1; visit <= 3; ++visit) {
        const_cast<Game::Notice&>(v.g.notice()) = {"$100", 0x130};
        CHECK(v.go_in(with) && v.y() < kBelow, "view %d, visit %d: in by his door, at %d,%d", view, visit, v.x(), v.y());
        CHECK(!v.g.notice().timer, "view %d, visit %d: the money's name came in with him", view, visit);
        // (Once met, he walks up to the desk by himself.)
        int f = 0;
        for (; f < 900 && v.g.librarian().m_step != 4; ++f) v.step(v.g.librarian().locked ? 0 : BTN_LEFT);
        CHECK(v.g.librarian().m_step == 4, "view %d, visit %d: the menu is open (step %d)", view, visit, v.g.librarian().m_step);
        v.step(0);
        v.step(BTN_BACKDASH);  // goodbye
        for (f = 0; f < 900 && v.g.room_index() == HIS_ROOM; ++f) v.step(v.g.librarian().locked ? 0 : BTN_RIGHT);
        CHECK(v.g.castle_flags().met_librarian, "view %d, visit %d: they have met", view, visit);
        CHECK(v.g.room_index() == UPPER_HALL, "view %d, visit %d: and out again, he is at %d,%d", view, visit, v.x(), v.y());
        CHECK(!v.g.notice().timer, "view %d, visit %d: its name came back", view, visit);
        for (f = 0; f < 60; ++f) v.step(BTN_RIGHT);
      }
    }
  }
}

// His tune is asked for as long as he is stayed with, and not once outside.
static void test_his_tune() {
  Visit v(UPPER_HALL, 256);
  CHECK(v.g.tune_id() == 0 && v.go_in(), "no tune in the hall, then in");
  for (int f = 0; f < 900 && v.g.librarian().m_step != 4; ++f) v.step(v.g.librarian().locked ? 0 : BTN_LEFT);
  int without = 0;
  for (int f = 0; f < 5 * 60 * 60; ++f) v.step(0), without += v.g.tune_id() != Game::MU_LIBRARIAN;
  CHECK(without == 0, "five minutes at the desk: %d frames without it", without);
  v.step(BTN_BACKDASH);
  for (int f = 0; f < 900 && v.g.room_index() == HIS_ROOM; ++f) v.step(v.g.librarian().locked ? 0 : BTN_RIGHT);
  CHECK(v.g.room_index() == UPPER_HALL && v.g.tune_id() == 0, "it ends as he leaves");
}

// The very edges of where it starts: room y 0x60 up to 0xA0, past screen x 0xE0.
static void test_where_it_starts() {
  for (int y = 0; y < 512; ++y)
    for (const int x : {0xE0, 0xE1}) {
      LibrarianScene s;
      s.place_chair(40, 172, true);
      Status st;
      s.lists_status = &st;
      LibrarianScene::View at;
      at.x = x;
      at.room_y = y;
      uint32_t flags = 0;
      uint8_t prizes = 0;
      const bool starts = s.update(at, flags, prizes, false, false, false, 0, 0).start_script;
      CHECK(starts == (x > 0xE0 && y >= 0x60 && y < 0xA0), "at %d,%d", x, y);
    }
}

int main() {
  test_nothing_from_below();
  test_his_own_door();
  test_his_tune();
  test_where_it_starts();
  if (g_failures) std::printf("%d failures\n", g_failures);
  else std::printf("librarian door tests ok\n");
  return g_failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
