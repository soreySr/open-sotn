// The lift hidden behind the Outer Wall's cracked wall takes Alucard through
// the floor and back: he is behind the floor's tiles on the way, in both of its
// rooms, and in front of the tiles everywhere else. Made-up rooms and pictures.
#include <cstdio>
#include <vector>

#include "requiem/castle_mechanisms.h"
#include "requiem/framebuffer.h"
#include "requiem/game.h"
#include "requiem/input.h"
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

constexpr uint32_t kBlue = 0xFF0000FF;  // him
constexpr int kWide = 24, kTall = 48;
enum Picture { NONE, FLOOR, WALL };     // the wall's is drawn where there is only air
enum { UPPER, LOWER };
constexpr int kFloorTop = 192, kCeilingFoot = 64;  // px, in the upper room and in the lower

static PlayerAnimData him() {
  PlayerAnimData d;
  d.anims.resize(0x100, {{4, 1}, {0, 0}});
  d.frames = {{0, 0, 0, 0}, {-12, -24, kWide, kTall}};
  d.pictures.resize(2);
  d.pictures[1] = {kWide, kTall, std::vector<uint32_t>(size_t(kWide * kTall), kBlue), {}};
  return d;
}

static const Tileset& tiles() {
  static Tileset t;
  if (t.pixels.empty())
    for (uint32_t c : {0xFF604020u, 0xFF305030u}) t.pixels.insert(t.pixels.end(), 256, c);
  return t;
}

static Room box(const char* id, int map_y) {
  Room r;
  r.id = r.name = id;
  r.stage = "no1";
  r.width = r.height = 16;
  r.codes.assign(256, col::BLOCK);
  r.fg.assign(256, FLOOR);
  r.tiles = &tiles();
  r.fg_z = 0x60;
  r.has_map = true;
  r.map_y = map_y;
  r.spawn_tx = 8;
  r.spawn_ty = 10;
  return r;
}
static void air(Room& r, int x0, int y0, int x1, int y1, bool shown) {
  for (int y = y0; y < y1; ++y)
    for (int x = x0; x < x1; ++x) {
      r.codes[size_t(y * 16 + x)] = 0;
      if (shown) r.fg[size_t(y * 16 + x)] = WALL;
    }
}

// Rooms 6 and 5 as they lie: the way through, two tiles wide, looks like the
// floor but for its mouths, which the lift opens (`mouth`: what shows there).
static std::vector<Room> outer_wall(uint16_t mouth) {
  Room upper = box("no1_06", 0), lower = box("no1_05", 1);
  air(upper, 1, 4, 15, 12, true);
  air(upper, 1, 12, 3, 16, false);
  air(lower, 1, 0, 3, 4, false);
  air(lower, 1, 4, 15, 12, true);
  for (int x : {1, 2}) {
    upper.swaps.push_back({"ow_lift_shut", x, 12, col::BLOCK, FLOOR});
    upper.swaps.push_back({"ow_lift_open", x, 12, 0, mouth});
    lower.swaps.push_back({"ow_lift_hole_shut", x, 3, col::BLOCK, FLOOR});
    lower.swaps.push_back({"ow_lift_hole_open", x, 3, 0, mouth});
  }
  upper.objects.push_back({"ow_secret_lift", 32, 0xC7, 0});
  lower.objects.push_back({"ow_secret_lift", 32, 0x30, 1});
  return {upper, lower};
}

struct Ride {
  PlayerAnimData data = him();
  Game g;
  Framebuffer fb;
  uint16_t mouth;
  int over_floor = 0, hidden = 0, in_floor = 0, in_mouth = 0;
  Ride(uint16_t shows_there, int view) : fb(view, SCREEN_H), mouth(shows_there) {
    g.set_view_width(view);
    g.set_debug_overlay(false);
    CastleFlags f;
    f.no1_wall = true;
    g.set_castle_flags(f);
    g.set_world(outer_wall(mouth), UPPER);
    g.set_castle_flags(f);
    g.mutable_player().anim.data = &data;
  }
  int x() const { return fx_floor(g.player().x); }
  int y() const { return fx_floor(g.player().y); }
  const Mechanism* lift() const {
    for (const Mechanism& m : g.mechanisms().list)
      if (m.kind == Mechanism::Kind::OwSecretLift) return &m;
    return nullptr;
  }
  // Every dot of him that is on the screen: seen or not, as it should be.
  void look() {
    g.render(fb);
    const bool upper = g.room_index() == UPPER;
    const Mechanism* m = lift();
    const int lift_top = m ? fx_floor(m->y) - m->solid_h : 0x7FFF;
    for (int v = 0; v < kTall; ++v) {
      const int ry = y() - 24 + v, sy = ry - g.camera_y();
      if (sy < 0 || sy >= fb.height() || ry < 0 || ry >= 256) continue;
      const bool floor = upper ? ry >= kFloorTop : ry < kCeilingFoot;
      const bool open = upper ? ry < kFloorTop + 16 : ry >= kCeilingFoot - 16;
      for (int u = 1; u < kWide - 1; ++u) {
        const bool blue = fb.get(x() - 12 + u - g.view_x(), sy) == kBlue;
        if (!floor) hidden += !blue;
        else if (open && mouth == NONE) in_mouth += blue && ry < lift_top;
        else over_floor += blue, ++in_floor;
      }
    }
  }
  void step(uint16_t held, bool watch = true) {
    g.step(InputFrame{held});
    if (watch && !g.in_room_transition()) look();
  }
  void walk_to(int to) {
    for (int k = 0; k < 400 && std::abs(x() - to) > 1; ++k) step(x() < to ? BTN_RIGHT : BTN_LEFT);
    for (int k = 0; k < 20; ++k) step(0);
  }
  bool arrive(int room) {
    for (int k = 0; k < 600 && g.room_index() != room; ++k) step(0);
    for (int k = 0; k < 400 && (g.in_room_transition() || !lift() || lift()->step == 3 || lift()->step == 6); ++k) step(0);
    return g.room_index() == room;
  }
};

static void test_there_and_back(uint16_t mouth, int view) {
  Ride r(mouth, view);
  for (int k = 0; k < 60; ++k) r.step(0);
  r.step(BTN_JUMP);
  for (int k = 0; k < 80; ++k) r.step(k < 10 ? BTN_JUMP : 0);
  CHECK(r.hidden == 0, "view %d: in front of the wall in the rest of the room (%d)", view, r.hidden);
  r.walk_to(32);
  CHECK(r.lift() && r.lift()->step == 1 && std::abs(r.x() - 32) < 6, "view %d: on the lift, at %d,%d", view, r.x(), r.y());
  r.step(BTN_JUMP);
  for (int k = 0; k < 80; ++k) r.step(k < 10 ? BTN_JUMP : 0);
  CHECK(r.hidden == 0, "view %d: and over the lift while it rests (%d)", view, r.hidden);
  for (int k = 0; k < 1200 && r.lift()->step == 1; ++k) r.step(0, false);

  CHECK(r.lift()->step == 2, "view %d: off it goes", view);
  r.in_floor = r.over_floor = r.in_mouth = 0;
  CHECK(r.arrive(LOWER), "view %d: down", view);
  CHECK(r.in_floor > 20000, "view %d: seen going through both halves of the floor (%d)", view, r.in_floor);
  CHECK(r.over_floor == 0, "view %d: down: %d dots over the floor", view, r.over_floor);
  CHECK(mouth || r.in_mouth > 0, "view %d: he shows through its open mouths", view);
  CHECK(r.hidden == 0, "view %d: down: %d dots of him missing in the air", view, r.hidden);
  for (int k = 0; k < 10; ++k) r.step(0);
  CHECK(r.y() > 128 && r.lift()->step == 4, "view %d: at the bottom, at %d,%d", view, r.x(), r.y());

  r.walk_to(120);
  CHECK(r.hidden == 0, "view %d: in front of the wall below", view);
  r.in_floor = r.over_floor = r.in_mouth = 0;
  r.walk_to(32);
  for (int k = 0; k < 10; ++k) r.step(BTN_JUMP);  // up onto it
  CHECK(r.arrive(UPPER), "view %d: up again", view);
  CHECK(r.in_floor > 20000, "view %d: seen on the way (%d)", view, r.in_floor);
  CHECK(r.over_floor == 0, "view %d: up: %d dots over the floor", view, r.over_floor);
  CHECK(r.hidden == 0, "view %d: up: %d dots of him missing in the air", view, r.hidden);
  for (int k = 0; k < 10; ++k) r.step(0);
  CHECK(r.lift()->step == 1 && r.y() < kFloorTop, "view %d: back where he was, at %d,%d", view, r.x(), r.y());
  r.walk_to(120);
  CHECK(r.hidden == 0, "view %d: and off it", view);
}

int main() {
  for (int view : {256, 400})
    for (uint16_t mouth : {uint16_t(FLOOR), uint16_t(NONE)}) test_there_and_back(mouth, view);
  if (!g_failures) std::printf("hidden lift: all passed\n");
  return g_failures != 0;
}
