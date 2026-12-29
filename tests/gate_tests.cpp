// Faults the owner met while playing (Dec 29 2026), with made-up rooms and
// pictures: the weights by the Marble Gallery's door, the laboratory's lever
// drawn over its base, and the save rooms' coffin sunk into the floor.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

#include "requiem/framebuffer.h"
#include "requiem/game.h"
#include "requiem/import_gfx.h"
#include "requiem/room.h"
#include "requiem/save.h"
#include "requiem/save_coffin.h"
#include "requiem/sfx_ids.h"
#include "requiem/sprites.h"

using namespace rq;
namespace fs = std::filesystem;
using Kind = Mechanism::Kind;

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

static Room parsed(const std::string& rows, const std::string& stage, const std::string& id) {
  Room r;
  std::string err;
  CHECK(parse_room_text("name " + id + "\n---\n" + rows, r, err), "%s", err.c_str());
  r.stage = stage;
  r.id = id;
  return r;
}

// ---- the weights by the Marble Gallery's door ----

// Two screens wide: on the right the door's ledge (floor at 160) from the wall
// at 368-399 on, a gap in it at 400-431, and he above the switch; on the left the floor at 192. The
// objects stand where `small_x`, `small_y` and `tall_y` say.
static Room weights_room(const char* stage, int small_x, int small_y, int tall_y, bool from_left = false) {
  std::string rows;
  for (int y = 0; y < 16; ++y) {
    std::string row(32, '.');
    if (y < 1 || y >= 12) row.assign(32, '#');
    else if (y >= 10) std::fill(row.begin() + 27, row.end(), '#');
    if (y == (from_left ? 11 : 5)) row[from_left ? 4 : 28] = 'P';
    rows += row + "\n";
  }
  Room r = parsed(rows, stage, std::string(stage) + "_15");
  const auto cells = [&](const std::string& name, int x, std::vector<int> ys, uint8_t code) {
    for (const int y : ys)
      for (int k = 0; k < 2; ++k) r.swaps.push_back({name, x + k, y, code, 0});
  };
  cells("small_weight_step", 25, {11, 10}, 0x03);
  for (int k = 0; k < 8; ++k) {
    cells("tall_open" + std::to_string(k), 23, {10 - k}, 0);
    cells("tall_shut" + std::to_string(k), 23, {10 - k}, 0x03);
  }
  r.objects.push_back({"weights_switch", 456, 156, 0});
  r.objects.push_back({"weight_small", small_x, small_y, 0});
  r.objects.push_back({"weight_tall", 384, tall_y, 0});
  for (int k = 0; k < 3; ++k) r.objects[size_t(k)].slot = k;
  return r;
}

static const Mechanism* part(const Game& g, Kind kind) {
  for (const Mechanism& m : g.mechanisms().list)
    if (m.kind == kind && !m.gone) return &m;
  return nullptr;
}
static int height(const Game& g, Kind kind) { const Mechanism* m = part(g, kind); return m ? fx_floor(m->y) : 9999; }
static int across(const Game& g, Kind kind) { const Mechanism* m = part(g, kind); return m ? fx_floor(m->x) : 9999; }

// As left once the switch has been pressed: the wall up and open, the small
// weight down and its two tiles a floor he can stand on.
static void check_settled(const Game& g, const char* when) {
  CHECK(height(g, Kind::TallWeight) == -16 && height(g, Kind::SmallWeight) == 175 && across(g, Kind::SmallWeight) == 416,
        "%s: the tall one up, the small one down (%d; %d, %d)", when, height(g, Kind::TallWeight), across(g, Kind::SmallWeight),
        height(g, Kind::SmallWeight));
  const Room& r = g.room();
  bool open = true;
  for (int y = 48; y < 176; y += 16) open &= r.code_px(376, y) == 0 && r.code_px(392, y) == 0;
  CHECK(open, "%s: the way under it is open", when);
  CHECK(r.code_px(404, 160) == 3 && r.code_px(428, 160) == 3 && r.code_px(404, 190) == 3 && r.code_px(428, 190) == 3,
        "%s: the platform is solid", when);
}

// The grinding of stone this frame, 0: none.
static int grinds(const Game& g) {
  int n = 0;
  for (const int id : g.mechanisms().sounds) n += (id & 0xFFFF) == sfx::STONE_MOVE_A;
  return n;
}

static void test_weights(const char* stage, int small_x, int small_y) {
  Game g;
  g.set_view_width(256);
  g.set_world({weights_room(stage, small_x, small_y, 112), parsed("################\n......P.........\n################\n", "no0", "no0_90")}, 0);
  g.step(InputFrame{0});
  CHECK(height(g, Kind::TallWeight) == 112 && height(g, Kind::SmallWeight) == 64 && across(g, Kind::SmallWeight) == 416,
        "%s: they hang where the original's do (%d; %d, %d)", stage, height(g, Kind::TallWeight), across(g, Kind::SmallWeight),
        height(g, Kind::SmallWeight));
  CHECK(g.room().code_px(376, 170) == 3 && g.room().code_px(404, 168) == 0, "%s: the wall is shut, no step yet", stage);
  // He comes down on the switch, and then nothing moves faster than half a pixel a frame.
  int frames = 0;
  while (frames < 200 && !g.castle_flags().weights) {
    g.step(InputFrame{0});
    ++frames;
  }
  CHECK(g.castle_flags().weights, "%s: the switch goes down under him (x %d)", stage, fx_floor(g.player().x));
  int tall = height(g, Kind::TallWeight), small = height(g, Kind::SmallWeight), most = 0, moving = 0;
  bool one_way = true, slam = false;
  int ground = 0, first = -1, last = -1, rose = -1, gap = 0;  // the frames it is heard at, and the last it rises at
  for (int k = 0; k < 400; ++k) {
    g.step(InputFrame{0});
    for (const int id : g.mechanisms().sounds) slam |= (id & 0xFFFF) == sfx::START_SLAM_B;
    if (const int n = grinds(g)) {
      CHECK(n == 1, "%s: one sound for the two (%d)", stage, n);
      if (first < 0) first = k;
      else gap = std::max(gap, k - last);
      last = k;
      ++ground;
    }
    const int t = height(g, Kind::TallWeight), s = height(g, Kind::SmallWeight);
    if (t != tall) rose = k;
    one_way &= t <= tall && s >= small;
    most = std::max({most, tall - t, s - small});
    moving += t != tall;
    tall = t, small = s;
  }
  CHECK(one_way && most == 1 && moving == 128, "%s: slowly, the tall one up and the small one down (at most %d px, %d moves)", stage, most, moving);
  CHECK(slam == (std::string(stage) == "np3"), "%s: heard landing in the later Entrance only", stage);
  CHECK(first >= 0 && first <= 2 && ground == 16 && gap == 16 && last < rose && rose - last <= 16,
        "%s: the stone grinds from the first move to the last (%d times, from %d to %d, at most %d apart; still at %d)", stage, ground,
        first, last, gap, rose);
  check_settled(g, "after the switch");
  // He walks over the platform and down through the opening.
  int lowest_on_it = 0;
  for (int k = 0; k < 300 && fx_floor(g.player().x) > 340; ++k) {
    g.step(InputFrame{BTN_LEFT});
    if (const int x = fx_floor(g.player().x); x > 408 && x < 424) lowest_on_it = std::max(lowest_on_it, fx_floor(g.player().y) + 25);
  }
  CHECK(lowest_on_it >= 158 && lowest_on_it <= 161, "%s: it holds him (feet at %d)", stage, lowest_on_it);
  CHECK(fx_floor(g.player().x) <= 340, "%s: and he gets through (x %d)", stage, fx_floor(g.player().x));
  g.jump_to_room(1);
  for (int k = 0; k < 20; ++k) g.step(InputFrame{0});
  g.jump_to_room(0);  // (by way of what a save holds)
  check_settled(g, "back in the room, at once");
  for (int k = 0; k < 60; ++k) {
    g.step(InputFrame{0});
    CHECK(!grinds(g), "%s: nothing moves, nothing is heard", stage);
  }
  check_settled(g, "and a second later");
}

// The rock is heard only while it moves and he is there to hear it: not in the
// pause menu, not from the next room, not coming back to it.
static void test_weight_heard_only_moving() {
  Game g;
  g.set_view_width(256);
  g.set_world({weights_room("no3", 416, 64, 112), parsed("################\n......P.........\n################\n", "no0", "no0_90")}, 0);
  for (int k = 0; k < 200 && !g.castle_flags().weights; ++k) g.step(InputFrame{0});
  for (int k = 0; k < 40; ++k) g.step(InputFrame{0});
  g.take_sound_events();
  const auto heard = [&g] {
    int n = 0;
    for (const int id : g.take_sound_events()) n += (id & 0xFFFF) == sfx::STONE_MOVE_A;
    return n;
  };
  const int before = height(g, Kind::TallWeight);
  g.step(InputFrame{BTN_START});
  for (int k = 0; k < 100; ++k) g.step(InputFrame{0});
  CHECK(g.menu().active() && !heard() && height(g, Kind::TallWeight) >= before - 1, "held in the pause menu (at %d, %d before)",
        height(g, Kind::TallWeight), before);
  g.step(InputFrame{BTN_START});
  for (int k = 0; k < 60; ++k) g.step(InputFrame{0});
  CHECK(!g.menu().active() && heard() >= 2 && height(g, Kind::TallWeight) > -16, "and on again (at %d)", height(g, Kind::TallWeight));
  g.jump_to_room(1);  // before it is all the way up
  g.take_sound_events();
  for (int k = 0; k < 100; ++k) g.step(InputFrame{0});
  CHECK(!heard(), "not from the next room");
  g.jump_to_room(0);
  for (int k = 0; k < 100; ++k) g.step(InputFrame{0});
  CHECK(!heard() && height(g, Kind::TallWeight) == -16, "nor when he comes back: it is up (%d)", height(g, Kind::TallWeight));
}

// The gold door and the caverns' door sink without a sound in the first Entrance, and with
// stone grinding every 16 frames in the later Entrance (e_heartroom.h,
// e_cavern_door.h).
static void test_sinking_doors() {
  for (const bool later : {false, true})
    for (const bool gold : {true, false}) {
      Room r = weights_room(later ? "np3" : "no3", 0, 0, 0);
      r.objects.clear();
      r.objects.push_back({gold ? "heart_room_door" : "cavern_door", 440, gold ? 112 : 136, 0});
      Game g;
      g.set_view_width(256);
      g.set_room(r);
      g.step(InputFrame{0});
      CastleFlags f = g.castle_flags();
      (gold ? f.heart : f.cavern) = true;
      g.set_castle_flags(f);
      const int id = gold ? sfx::STONE_MOVE_A : sfx::STONE_MOVE_C;
      int stones = 0, clicks = 0, moving = 0, was = height(g, gold ? Kind::HeartDoor : Kind::CavernDoor);
      for (int k = 0; k < 600; ++k) {
        g.step(InputFrame{0});
        for (const int s : g.mechanisms().sounds) {
          stones += (s & 0xFFFF) == id;
          clicks += (s & 0xFFFF) == sfx::SWITCH_CLICK;
        }
        const int now = height(g, gold ? Kind::HeartDoor : Kind::CavernDoor);
        if (now != was) moving = k;
        was = now;
      }
      const int grinding = later ? moving / 16 : 0, starts = gold ? 1 : 0;
      CHECK(moving > 100 && std::abs(stones - grinding - starts) <= (later ? 1 : 0) && clicks == (!gold && !later),
            "%s, the %s door: %d stones, %d clicks in %d frames", later ? "np3" : "no3", gold ? "gold" : "caverns'", stones, clicks, moving);
    }
}

// Out of the door along the ledge the switch stands on: he steps up onto it as
// he walks, or lands on it from a hop begun anywhere, and never goes through
// the ledge.
static void test_ledge_with_the_switch() {
  for (const char* stage : {"no3", "np3"})
    for (int hop = 0; hop <= 60; hop += 2) {  // 0: he walks
      Room r = weights_room(stage, 416, 256, 112);
      r.spawn_tx = 30;
      r.spawn_ty = 9;
      Game g;
      g.set_view_width(256);
      g.set_room(r);
      for (int k = 0; k < 5; ++k) g.step(InputFrame{0});
      const int from = fx_floor(g.player().x);
      int lowest = 0, onto = -1;
      for (int k = 0; k < 200 && !g.castle_flags().weights; ++k) {
        const int x = fx_floor(g.player().x);
        const bool there = std::abs(x - 456) <= 4 && g.player().contact.ground;
        g.step(InputFrame{uint16_t((there ? 0 : x > 456 ? BTN_LEFT : BTN_RIGHT) | (hop && k >= hop && k < hop + 6 ? BTN_JUMP : 0))});
        lowest = std::max(lowest, fx_floor(g.player().y) + 25);
        if (onto < 0 && height(g, Kind::WeightsSwitch) > 156) onto = k;
      }
      CHECK(from > 470 && lowest <= 160, "%s, hop %d: the ledge holds him (feet at %d)", stage, hop, lowest);
      CHECK(onto >= 0 && g.castle_flags().weights, "%s, hop %d: and he presses the switch (x %d)", stage, hop, fx_floor(g.player().x));
      // Down, it is a small step on the way: over it and back.
      for (const int dir : {BTN_RIGHT, BTN_LEFT, BTN_RIGHT})
        for (int k = 0; k < 40; ++k) {
          const int x = fx_floor(g.player().x);
          g.step(InputFrame{uint16_t(dir == BTN_LEFT ? (x > 436 ? dir : 0) : (x < 480 ? dir : 0))});
          lowest = std::max(lowest, fx_floor(g.player().y) + 25);
        }
      CHECK(lowest <= 160 && fx_floor(g.player().x) >= 478, "%s, hop %d: nor when it is down (feet at %d, x %d)", stage, hop, lowest, fx_floor(g.player().x));
      for (int k = 0; k < 400; ++k) g.step(InputFrame{0});
      check_settled(g, "pressed on foot");
    }
}

// The room as the disc has it (its shape only): three screens high, open to the
// floor far below, the ledge at 160 from 432 to the door on the right.
static Room whole_room(const char* stage, bool by_the_door) {
  std::string rows;
  for (int y = 0; y < 48; ++y) {
    std::string row(32, y < 3 || y >= 42 ? '#' : '.');
    if (y == 10) std::fill(row.begin() + 27, row.end(), '#');
    if (y == (by_the_door ? 9 : 41)) row[by_the_door ? 30 : 2] = 'P';
    rows += row + "\n";
  }
  const Room parts = weights_room(stage, 416, 256, 112);
  Room r = parsed(rows, stage, std::string(stage) + "_15");
  r.swaps = parts.swaps;
  r.objects = parts.objects;
  return r;
}
static int feet(const Game& g) { return fx_floor(g.player().y) + 25; }
static int place(const Game& g) { return fx_floor(g.player().x); }
static void strong(Game& g) {
  g.set_relics(Relics::for_testing());
  g.status_mut().mp_max = g.status_mut().mp = 900;
}
static void walk_to(Game& g, int x, int most = 300) {
  for (int k = 0; k < most && std::abs(place(g) - x) > 3; ++k) g.step(InputFrame{uint16_t(place(g) > x ? BTN_LEFT : BTN_RIGHT)});
}
// As a bat from wherever he is to (x, y), then himself again.
static void fly_to(Game& g, int x, int y) {
  if (g.player().state != PlayerState::Bat) {
    g.step(InputFrame{BTN_BAT});
    for (int k = 0; k < 60; ++k) g.step(InputFrame{0});
  }
  for (int k = 0; k < 900 && (std::abs(place(g) - x) > 4 || std::abs(fx_floor(g.player().y) - y) > 4); ++k) {
    const int py = fx_floor(g.player().y);
    // Up first, then across.
    const int go = std::abs(py - y) > 4 ? (py > y ? BTN_UP : BTN_DOWN) : place(g) > x ? BTN_LEFT : BTN_RIGHT;
    g.step(InputFrame{uint16_t(go)});
  }
  CHECK(g.player().state == PlayerState::Bat && std::abs(place(g) - x) <= 8, "flown to %d,%d (at %d,%d)", x, y, place(g), fx_floor(g.player().y));
}
static void himself(Game& g, uint16_t button) {
  g.step(InputFrame{0});
  g.step(InputFrame{button});
  for (int k = 0; k < 120; ++k) g.step(InputFrame{0});
}

static void test_in_the_whole_room() {
  for (const char* stage : {"no3", "np3"})
    for (const int width : {256, 400, 480}) {
      // Out of the gallery's door and onto the switch, on foot and as the wolf.
      for (const bool wolf : {false, true}) {
        Game g;
        g.set_view_width(width);
        g.set_world({whole_room(stage, true), parsed("################\n......P.........\n################\n", "no0", "no0_90")}, 0);
        strong(g);
        for (int k = 0; k < 10; ++k) g.step(InputFrame{0});
        if (wolf) {
          g.step(InputFrame{BTN_WOLF});
          for (int k = 0; k < 90; ++k) g.step(InputFrame{0});
          CHECK(g.player().state == PlayerState::Wolf, "the wolf");
        }
        walk_to(g, 456);
        for (int k = 0; k < 30; ++k) g.step(InputFrame{0});
        CHECK(feet(g) <= 160 && g.castle_flags().weights, "%s %d, wolf %d: on the switch (feet %d, x %d)", stage, width, wolf, feet(g), place(g));
        if (wolf) himself(g, BTN_WOLF);
        for (int k = 0; k < 300; ++k) g.step(InputFrame{0});
        check_settled(g, "the whole room");
        walk_to(g, 410);
        CHECK(place(g) <= 414 && feet(g) == 160, "%s %d, wolf %d: out over the rock (%d, %d)", stage, width, wolf, place(g), feet(g));
        // Out and in again, and through what a save file holds, then in by the
        // door and in from the far side, far below.
        g.jump_to_room(1);
        for (int k = 0; k < 20; ++k) g.step(InputFrame{0});
        g.jump_to_room(0);
        check_settled(g, "in again by the door");
        SaveData kept;
        std::string err;
        CHECK(save_from_text(save_to_text(g.make_save()), kept, err) && kept.castle.weights, "saved %s", err.c_str());
        Game later;
        later.set_view_width(width);
        later.set_world({whole_room(stage, false)}, 0);
        kept.room = std::string(stage) + "_15";
        for (const bool below : {false, true}) {
          kept.x = below ? 40 : 490;
          kept.y = below ? 647 : 135;
          later.apply_save(kept);
          for (int k = 0; k < 30; ++k) later.step(InputFrame{0});
          CHECK(feet(later) == (below ? 672 : 160), "loaded, standing (%d)", feet(later));
          if (below) {
            strong(later);
            fly_to(later, 340, 100);
            check_settled(later, "loaded, come up from below");
            fly_to(later, 480, 100);
            himself(later, BTN_BAT);
            CHECK(feet(later) == 160, "through the opening to the ledge (%d,%d)", place(later), feet(later));
          }
          check_settled(later, "loaded");
        }
      }
      // From the far side with the switch not pressed: the wall keeps him out.
      Game g;
      g.set_view_width(width);
      g.set_world({whole_room(stage, false)}, 0);
      strong(g);
      for (int k = 0; k < 10; ++k) g.step(InputFrame{0});
      fly_to(g, 340, 100);
      for (int k = 0; k < 120; ++k) g.step(InputFrame{BTN_RIGHT});
      CHECK(place(g) < 368 && !g.castle_flags().weights, "%s %d: shut from the far side (%d)", stage, width, place(g));
      // As a bat or the mist right on the switch, and himself again there.
      for (const uint16_t form : {BTN_BAT, BTN_MIST}) {
        Game b;
        b.set_view_width(width);
        b.set_world({whole_room(stage, true)}, 0);
        strong(b);
        for (int k = 0; k < 10; ++k) b.step(InputFrame{0});
        b.step(InputFrame{form});
        for (int k = 0; k < 40; ++k) b.step(InputFrame{0});
        int low = 0;
        for (int k = 0; k < 260; ++k) {
          const int x = place(b);
          b.step(InputFrame{uint16_t(x > 459 ? BTN_LEFT : x < 453 ? BTN_RIGHT : BTN_DOWN)});
          low = std::max(low, fx_floor(b.player().y));
        }
        CHECK(low < 160, "%s %d, form %x: it stays above the ledge (%d)", stage, width, form, low);
        const bool still = b.player().state == PlayerState::Bat || b.player().state == PlayerState::Mist;
        if (still) himself(b, form);
        walk_to(b, 456);
        for (int k = 0; k < 40; ++k) b.step(InputFrame{0});
        CHECK(feet(b) <= 160 && b.castle_flags().weights, "%s %d, form %x: himself again, on the switch (%d,%d)", stage, width, form, place(b), feet(b));
      }
    }
}

// Anything else that rests on a floor, whatever its height and kind, with him
// put inside it: the floor holds him still.
static void test_floor_under_any_box() {
  using namespace fx_bits;
  for (const uint32_t kind : {FROM_ABOVE | SOLID, SOLID, BLOCK})
    for (int high = 1; high <= 48; ++high)
      for (int fall = 0; fall < 16; ++fall) {
        Room r = parsed("................\n................\n................\n................\n................\n.......P........\n################\n################\n", "t", "t");
        r.solids.push_back({64, 96 - high, 192, 96, kind});
        Player p;
        p.spawn(r);
        p.y = fx_from_int(96 - 25 - fall);
        for (int k = 0; k < 40; ++k) p.update(0, 0, r, Relics{});
        const int at = fx_floor(p.y) + 25;
        CHECK(at <= 96, "a box %d high (%x), from %d up: the floor holds him (%d)", high, kind, fall, at);
      }
}

// From the other side too, with the switch pressed in an earlier session.
static void test_weights_kept() {
  for (const bool pressed : {false, true}) {
    Mechanisms m;
    Player p;
    CastleFlags f;
    f.weights = pressed;
    Room r = weights_room("np3", 416, 200, 112, true);
    p.x = fx_from_int(40);
    p.y = fx_from_int(167);
    for (int k = 0; k < 3; ++k) m.spawn(r.objects[size_t(k)], k, r, p, 4, f);
    // Before a frame is played, as the view is first shown.
    CHECK(r.code_px(376, 170) == (pressed ? 0 : 3), "the wall (pressed %d)", pressed);
    CHECK(r.code_px(404, 168) == (pressed ? 3 : 0), "the step (pressed %d)", pressed);
    for (const Mechanism& w : m.list)
      if (w.kind == Kind::SmallWeight) CHECK(fx_floor(w.y) == (pressed ? 175 : 64), "the small one at %d (pressed %d)", fx_floor(w.y), pressed);
  }
}

// ---- the laboratory's lever and its base ----

static SpriteSet::Part plain(int w, int h, int palette) { return {0, 0, w, h, palette, std::vector<uint8_t>(size_t(w * h), 1)}; }

static void test_lever_behind_base() {
  const uint32_t stone = 0xFF405060;
  // Tile 1: a base, its lower ten rows; tile 2: whole.
  static Tileset tiles;
  tiles.pixels.assign(512, stone);
  std::fill(tiles.pixels.begin(), tiles.pixels.begin() + 6 * 16, 0u);
  for (const bool walled : {false, true})
    for (const int layer : {0x60, 0x40, 0xA0}) {
      std::string rows;
      for (int y = 0; y < 16; ++y) rows += (y >= 12 ? std::string(16, '#') : y == 11 ? "..............P." : std::string(16, '.')) + "\n";
      Room r = parsed(rows, "nz0", "nz0_90");
      r.fg.assign(256, 0);
      r.tiles = &tiles;
      r.fg_z = layer;
      r.bg_z = 0x20;
      if (walled) std::fill(r.fg.begin(), r.fg.begin() + 9 * 16, uint16_t(2));
      for (int x = 11; x < 14; ++x) r.fg[size_t(9 * 16 + x)] = 1;  // the base: 176-223, 150-159
      r.objects.push_back({"cannon_lever", 200, 136, 0});          // the lever: 196-203, 116-155
      r.objects[0].slot = 0;
      Game g;
      g.set_view_width(256);
      g.set_room(r);
      const fs::path dir = fs::temp_directory_path() / "requiem_gate_test";
      fs::create_directories(dir);
      write_index_set((dir / "speck.isprites").string(), {{}, {{0, 0, 1, 1, 0, {1}}}});
      std::string err;
      CHECK(g.load_sprite_sets(dir.string(), err) && g.sprite_bank(), "%s", err.c_str());
      SpriteBank& b = *const_cast<SpriteBank*>(g.sprite_bank());
      auto& lab = b.sets["nz0_lab"].frames;
      lab.resize(9);
      lab[6] = {plain(8, 40, 0x232)};
      b.palettes.palettes[0x232] = {0, 0x03FF};
      const uint32_t ink = psx_rgb(0x03FF);
      for (int k = 0; k < 5; ++k) g.step(InputFrame{0});
      Framebuffer fb;
      const auto shown = [&](int top, int bottom) {
        int n = 0;
        for (int y = top; y <= bottom; ++y)
          for (int x = 170; x < 230; ++x) n += fb.get(x - g.camera_x(), y - g.camera_y()) == ink;
        return n;
      };
      g.render(fb);
      const bool hidden = walled && layer == 0xA0;  // (a wall in front of everyone hides it, as in the original)
      CHECK(shown(150, 159) == 0, "layer %x, wall %d: the base covers its foot (%d)", layer, walled, shown(150, 159));
      CHECK(shown(116, 143) == (hidden ? 0 : 28 * 8), "layer %x, wall %d: the rest of it shows (%d)", layer, walled, shown(116, 143));
      const_cast<Mechanisms&>(g.mechanisms()).attack(Rect{190, 120, 20, 30}, 10, 16);
      for (int k = 0; k < 12; ++k) g.step(InputFrame{0});
      g.render(fb);
      CHECK(shown(150, 158) == 0, "layer %x, wall %d: tipped over, too (%d)", layer, walled, shown(150, 158));
      CHECK(hidden || shown(110, 143) > 100, "layer %x, wall %d: and shows (%d)", layer, walled, shown(110, 143));
    }
}

// ---- the save rooms' coffin ----

// Facing us, the original's coffin (50 px from its middle to its foot, 10 px
// from its middle to its front) stands on the floor, at 192 in every save room.
static void test_coffin_on_the_floor() {
  static const Tileset kNoTiles;
  std::string rows;
  for (int y = 0; y < 16; ++y) rows += (y < 3 || y >= 12 ? std::string(16, '#') : y == 11 ? ".......P........" : std::string(16, '.')) + "\n";
  Room r = parsed(rows, "no3", "no3_90");
  r.save_room = true;
  r.fg.assign(256, 0);
  r.tiles = &kNoTiles;
  for (const int width : {256, 480}) {
    Game g;
    g.set_view_width(width);
    g.set_room(r);
    for (int k = 0; k < 20; ++k) g.step(InputFrame{0});
    CHECK(fx_floor(g.player().y) + 25 == 192, "he stands on the floor (%d)", fx_floor(g.player().y) + 25);
    Framebuffer before, now;
    for (int k = 0; k < 900 && g.save_coffin().step() != SaveCoffin::Settle; ++k) g.step(InputFrame{BTN_UP});
    int lowest = 0, frames = 0;
    // From when it has closed up to when it bursts open.
    for (int k = 0; k < 900 && g.save_coffin().step() <= SaveCoffin::Result; ++k) {
      g.step(InputFrame{0});
      if (g.save_coffin().step() != SaveCoffin::Result) continue;
      SaveCoffin::Picture pic;
      g.save_coffin().picture(builtin_save_coffin(), pic);
      if (pic.tris.empty()) continue;
      ++frames;
      float foot = 0;
      for (const CoffinTri& t : pic.tris) foot = std::max({foot, t.y[0], t.y[1], t.y[2]});
      lowest = std::max(lowest, int(foot) + SaveCoffin::kRoomY - SaveCoffin::kCentreY);
    }
    CHECK(frames > 20 && lowest == 192, "closed, its foot is level with the floor (%d, %d frames)", lowest, frames);
    // And as it is drawn: nothing of it below the floor, something right above.
    Game shown;
    shown.set_view_width(width);
    shown.set_room(r);
    for (int k = 0; k < 20; ++k) shown.step(InputFrame{0});
    shown.render(before);
    for (int k = 0; k < 900 && shown.save_coffin().step() != SaveCoffin::Result; ++k) shown.step(InputFrame{BTN_UP});
    shown.step(InputFrame{0});
    shown.render(now);
    int last = 0;
    for (int y = 0; y < now.height(); ++y)
      for (int x = now.width() / 2 - 10; x < now.width() / 2 + 10; ++x)  // (the room is in the middle)
        if (now.get(x, y) != before.get(x, y) && y + shown.camera_y() >= 170 && y + shown.camera_y() < 215) last = std::max(last, y + shown.camera_y());
    CHECK(last >= 190 && last <= 192, "drawn down to the floor and no further (%d)", last);
  }
}

int main() {
  // Where the lists put the small one doesn't matter: right, too low, aside.
  test_weights("no3", 416, 64);
  test_weights("np3", 416, 200);
  test_weights("np3", 470, 130);
  test_weight_heard_only_moving();
  test_sinking_doors();
  test_ledge_with_the_switch();
  test_in_the_whole_room();
  test_floor_under_any_box();
  test_weights_kept();
  test_lever_behind_base();
  test_coffin_on_the_floor();
  if (g_failures) std::printf("%d failure(s)\n", g_failures);
  else std::printf("gate tests passed\n");
  return g_failures ? 1 : 0;
}
