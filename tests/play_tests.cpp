// Checks of the test player itself (platform/headless/play), in made-up
// rooms: that it finds nothing wrong where nothing is, and catches faults
// planted for it, and that it works a small castle's route out by itself.
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <unistd.h>

#include "check.h"
#include "planner.h"
#include "play.h"
#include "requiem/collision.h"
#include "requiem/framebuffer.h"
#include "requiem/game.h"
#include "requiem/game_tables.h"
#include "requiem/lair_fight.h"
#include "requiem/librarian.h"
#include "requiem/librarian_shop.h"
#include "requiem/import_gfx.h"
#include "requiem/richter_scene.h"
#include "route.h"

using namespace rq;
using namespace rq::play;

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

using Kind = Finding::Kind;

// A room of `w` x `h` screens: walls all round, a floor two tiles thick.
static Room box(const std::string& id, int w, int h, int mx, int my) {
  Room r;
  r.id = id;
  r.name = id;
  r.stage = id.substr(0, id.find('_'));
  r.width = w * 16;
  r.height = h * 16;
  r.codes.assign(size_t(r.width * r.height), 0);
  for (int y = 0; y < r.height; ++y)
    for (int x = 0; x < r.width; ++x)
      if (!x || !y || x == r.width - 1 || y >= r.height - 2) r.codes[size_t(y * r.width + x)] = col::BLOCK;
  r.has_map = true;
  r.map_x = mx;
  r.map_y = my;
  r.spawn_tx = 4;
  r.spawn_ty = r.height - 4;
  return r;
}
static void fill(Room& r, int x0, int y0, int x1, int y1, uint8_t code) {
  for (int y = y0; y < y1; ++y)
    for (int x = x0; x < x1; ++x) r.codes[size_t(y * r.width + x)] = code;
}
static Room::Object thing(const char* name, int x, int y, int params = 0) { return {name, x, y, params, -1, 0}; }
static void door_right(Room& r) { fill(r, r.width - 1, r.height - 6, r.width, r.height - 2, 0); }
static void door_left(Room& r) { fill(r, 0, r.height - 6, 1, r.height - 2, 0); }

static std::vector<Finding> found;
static const Tell keep = [](const Finding& f) { found.push_back(f); };
static int count(Kind k, const std::string& text) {
  return int(std::count_if(found.begin(), found.end(), [&](const Finding& f) { return f.kind == k && f.text.find(text) != std::string::npos; }));
}
static int faults() { return int(std::count_if(found.begin(), found.end(), [](const Finding& f) { return f.kind == Finding::Fault; })); }
static std::string all_of_it() {
  std::string s;
  for (const Finding& f : found) if (f.kind != Finding::Done) s += "\n    " + to_line(f);
  return s;
}

static void table(const char* id, const std::vector<long long>& v) {
  for (GameTableBase* t : game_tables())
    if (std::string(t->id()) == id) {
      std::vector<long long> all = v;
      all.resize(t->ints(), 0);
      CHECK(t->set(all), "%s takes %zu numbers", id, t->ints());
      return;
    }
  CHECK(false, "no table %s", id);
}

// Under a ceiling too low to stand up he can shuffle along and out; a pit
// with walls too high for any of it is told of.
static void test_traps_check() {
  for (const bool pit : {false, true}) {
    Room a = box("t_00", 2, 2, 0, 0), b = box("t_01", 1, 2, 2, 0);
    door_right(a);
    door_left(b);
    if (pit) {
      // The way in high up on a shelf, the pit's walls to the roof.
      fill(a, a.width - 1, a.height - 6, a.width, a.height - 2, col::BLOCK);
      fill(a, a.width - 1, 6, a.width, 10, 0);
      fill(a, a.width - 6, 10, a.width, 30, col::BLOCK);
    } else fill(a, 10, 27, 22, 28, col::BLOCK);
    Game g;
    g.set_world({a, b}, 0);
    found.clear();
    check_traps(g, 0, {}, keep);
    if (pit) CHECK(count(Finding::Look, "without a relic") > 0 && faults() == 0, "a pit he needs a relic to leave:%s", all_of_it().c_str());
    else {
      CHECK(faults() == 0 && count(Finding::Look, "") == 0, "nothing to be caught in:%s", all_of_it().c_str());
      // In the gap itself, as a blow can leave him.
      Player p = g.player();
      p.x = fx_from_int(16 * 16);
      p.y = fx_from_int(29 * 16 + 7);
      p.state = PlayerState::Crouch;
      p.sub = 0;
      const Search s(g.room(), Relics{}, p, {}, [](const Player& q) { return fx_floor(q.x) > 24 * 16; });
      CHECK(s.goal() > 0, "he shuffles out of a low gap (%d places)", s.places());
    }
  }
}

static void test_planner() {
  // A step he can jump, one he needs the second jump for, one for wings only.
  struct Case { int tiles; bool plain, twice; };
  for (const Case& c : {Case{3, true, true}, Case{6, false, true}, Case{12, false, false}}) {
    Room r = box("t_00", 2, 2, 0, 0);
    fill(r, 16, 30 - c.tiles, 31, 30, col::BLOCK);
    Game g;
    g.set_world({r}, 0);
    for (int k = 0; k < 40; ++k) g.step(InputFrame{});
    const int top = (30 - c.tiles) * 16 - 25;
    for (int with = 0; with < 3; ++with) {
      Relics rel;
      if (with == 1) rel.obtain(13);
      if (with == 2) rel.obtain(0);
      const Search s(g.room(), rel, g.player(), {});
      const bool there = s.near(24 * 16, top, 60, 12, true) >= 0;
      CHECK(there == (with == 0 ? c.plain : with == 1 ? c.twice : true), "a step of %d tiles with %d (%d)", c.tiles, with, int(there));
      if (!there || with) continue;
      // The buttons do in the game what they did in the plan.
      const int end = s.near(24 * 16, top, 60, 12, true);
      const auto path = s.path(end);
      for (uint16_t b : s.pads(end)) g.step(InputFrame{b});
      CHECK(std::abs(px(g) - path.back().first) < 3 && std::abs(py(g) - path.back().second) < 3, "played out, he is where the plan has him (%d,%d for %d,%d)", px(g), py(g), path.back().first, path.back().second);
    }
  }
}

static void test_camera_check() {
  Speed quick{true};
  {
    Game g;
    g.set_world({box("t_00", 3, 2, 0, 0)}, 0);
    found.clear();
    check_camera(g, 0, Speed{}, keep);
    CHECK(faults() == 0 && !found.empty(), "nothing wrong in a plain room:%s", all_of_it().c_str());
  }
  // A lock between a passage one screen high and a hall two high. Planted: a
  // hall whose area is the passage's, so the view never goes down with him.
  for (const bool planted : {false, true}) {
    table("camera_lock.nz1_heights", {32, 32, 0, 0});
    table("camera_lock.nz1_bounds", {0, 0, 1024, planted ? 256 : 512, 0, 0, 1024, 256});
    Room r = box("nz1_90", 4, 2, 0, 0);
    fill(r, 0, 14, 25, 30, col::BLOCK);
    r.objects.push_back(thing("lock_camera", 400, 200, 0));
    r.spawn_ty = 12;
    Game g;
    g.set_world({r}, 0);
    found.clear();
    check_camera(g, 0, planted ? quick : Speed{}, keep);
    if (planted) CHECK(count(Finding::Fault, "camera doesn't come after him") > 0, "a view that stays behind is caught:%s", all_of_it().c_str());
    else CHECK(faults() == 0, "a proper lock is no fault:%s", all_of_it().c_str());
  }
}

static void test_doors_check() {
  Room a = box("t_00", 2, 1, 0, 0), b = box("t_01", 1, 1, 2, 0);
  door_right(a);
  door_left(b);
  {
    Game g;
    g.set_world({a, b}, 0);
    found.clear();
    check_doors(g, 0, {}, keep);
    check_doors(g, 1, {}, keep);
    CHECK(faults() == 0, "two rooms joined as they should be:%s", all_of_it().c_str());
  }
  {
    Room walled = box("t_01", 1, 1, 2, 0);  // no opening on its side
    Game g;
    g.set_world({a, walled}, 0);
    found.clear();
    check_doors(g, 0, {}, keep);
    CHECK(count(Finding::Fault, "inside a wall") == 1, "a door into a wall is caught:%s", all_of_it().c_str());
  }
  {
    Room hole = box("t_00", 1, 1, 0, 0);
    fill(hole, 6, 14, 9, 16, 0);
    Game g;
    g.set_world({hole}, 0);
    found.clear();
    check_doors(g, 0, {}, keep);
    CHECK(count(Finding::Fault, "falls out") == 1, "so is a hole in the floor over nothing:%s", all_of_it().c_str());
  }
  {
    // A hollow under the floor that no one can get into, open at the bottom:
    // no concern of anyone's. The door beside it still is.
    Room c = box("t_00", 2, 2, 0, 0), walled = box("t_01", 1, 2, 2, 0);
    fill(c, 0, 14, c.width, 16, col::BLOCK);
    fill(c, 1, 18, c.width - 1, c.height, 0);
    fill(c, c.width - 1, 10, c.width, 14, 0);
    c.spawn_ty = 12;
    Game g;
    g.set_world({c, walled}, 0);
    found.clear();
    check_doors(g, 0, {}, keep);
    CHECK(count(Finding::Fault, "falls out") == 0, "he finds no way into the hollow:%s", all_of_it().c_str());
    Game fresh;
    fresh.set_world({c, walled}, 0);
    Reach::known().find(fresh);
    CHECK(Reach::known().here(0, 100, 190) && !Reach::known().here(0, 100, 400), "he can get about above, not below");
    found.clear();
    check_doors(g, 0, {}, keep);
    CHECK(count(Finding::Fault, "falls out") == 0 && count(Finding::Fault, "inside a wall") == 1, "only the door that he can reach:%s", all_of_it().c_str());
    Reach::known() = {};
  }
}

// What was done before a saved game was loaded has no part in it.
static void test_same_twice_check() {
  Room r = box("t_00", 2, 1, 0, 0);
  Game g;
  g.set_world({r}, 0);
  found.clear();
  for (int k = 0; k < 6; ++k) {
    check_same_twice(g, 0, keep);
    for (int n = 0; n < 7 + k * 3; ++n) g.step(InputFrame{uint16_t(n % 3 ? BTN_RIGHT : BTN_LEFT)});
  }
  CHECK(faults() == 0, "the same buttons, the same game:%s", all_of_it().c_str());
  // Nor has what a room's own things were doing: the warp rooms' rocks, the
  // clock room's statues, a relic's sparkles, a fishhead's shots.
  const std::pair<const char*, const char*> rooms[] = {{"wrp_00", "warp"}, {"no0_09", "clock_room_controller"}, {"no3_15", "relic_orb"}, {"no4_22", "fishhead_post"}};
  for (const auto& [id, name] : rooms) {
    Room t = box(id, 2, 2, 0, 0);
    t.objects.push_back(thing(name, 300, 440));
    Game h;
    h.set_world({t}, 0);
    found.clear();
    check_same_twice(h, 0, keep);
    CHECK(faults() == 0, "%s:%s", name, all_of_it().c_str());
  }
}

static void test_things_check() {
  Room r = box("t_00", 2, 1, 0, 0);
  r.objects.push_back(thing("walker", 200, 200));
  r.objects.push_back(thing("breakable", 300, 190, 1));
  r.objects.push_back(thing("relic_orb", 420, 180, 13));
  {
    Game g;
    EnemyDefs defs = builtin_enemy_defs();
    CHECK(defs.count("bat"), "the stand-in numbers have a bat");
    r.objects[0].name = "bat";
    g.set_world({r}, 0);
    found.clear();
    check_things(g, 0, {}, keep);
    CHECK(faults() == 0 && count(Finding::Done, "") >= 3, "an enemy, a candle and a relic, all right:%s", all_of_it().c_str());
  }
  {
    // One that never comes, and one nobody has heard of.
    Room bad = r;
    bad.objects.push_back(thing("persistent_item_drop", 100, 180, 99));
    bad.objects.push_back(thing("type_77", 250, 180));
    Game g;
    g.set_world({bad}, 0);
    found.clear();
    check_things(g, 0, {}, keep);
    check_asked(g, Asked{}, keep);
    CHECK(count(Finding::Fault, "type_77") == 1, "an unknown object is told:%s", all_of_it().c_str());
    CHECK(count(Finding::Fault, "doesn't appear") + count(Finding::Look, "doesn't appear") == 1, "a missing item is told:%s", all_of_it().c_str());
  }
}

// Three rooms: the relic for the second jump behind one door, and past a high
// step, the way on. `relic`: whether it is there.
static std::vector<Room> small_castle(bool relic) {
  Room a = box("t_00", 2, 1, 0, 0), b = box("t_01", 1, 1, 2, 0), c = box("t_02", 1, 1, -1, 0);
  door_right(a);
  door_left(b);
  if (relic) b.objects.push_back(thing("relic_orb", 180, 190, 13));
  // Behind a wall of six tiles on the left.
  fill(a, 8, 8, 9, 14, col::BLOCK);
  door_left(a);
  a.spawn_tx = 20;
  door_right(c);
  return {a, b, c};
}

static void test_route() {
  for (const bool relic : {true, false}) {
    Game g;
    g.set_world(small_castle(relic), 0);
    found.clear();
    const RouteResult r = play_route(g, Speed{true}, "", keep);
    CHECK(r.rooms == 3, "every room is seen (%d):%s", r.rooms, all_of_it().c_str());
    if (relic) CHECK(r.helps == 0 && g.relics().leap_stone, "with the relic he needs no help (%d):%s", r.helps, all_of_it().c_str());
    else CHECK(r.helps == 1 && count(Finding::Look, "no way of its own") == 1, "without it he does, and says so (%d):%s", r.helps, all_of_it().c_str());
  }
}

// A gap no higher than the bat, a little way up the wall: he gets out by it.
static void test_low_gap_for_the_bat() {
  Room a = box("t_00", 2, 1, 0, 0), b = box("t_01", 1, 1, 2, 0);
  fill(a, 13, 1, 20, 14, col::BLOCK);
  fill(a, 13, 11, 20, 12, 0);
  door_right(a);
  door_left(b);
  Game g;
  g.set_world({a, b}, 0);
  found.clear();
  check_traps(g, 0, {}, keep);
  CHECK(faults() == 0 && !found.empty(), "in and out through the gap as the bat:%s", all_of_it().c_str());
}

// The longest jump there is: off the edge, at the last moment. The planner
// finds it at once, and what it plans is what happens.
static void test_longest_jump() {
  Room r = box("t_00", 3, 1, 0, 0);
  fill(r, 1, 10, 9, 13, col::BLOCK);
  fill(r, 17, 10, 46, 13, col::BLOCK);
  Player p;
  p.x = fx_from_int(60);
  p.y = fx_from_int(135);
  const auto over = [](const Player& c) { return c.contact.ground && fx_floor(c.x) > 272 && fx_floor(c.y) < 140; };
  const Relics none;
  Search s(r, none, p, SearchOptions{}, over);
  CHECK(s.goal() >= 0 && s.places() < 5000, "a gap of seven blocks (%d places)", int(s.places()));
  if (s.goal() < 0) return;
  uint16_t prev = 0;
  for (const uint16_t b : s.pads(s.goal())) {
    p.update(b, uint16_t(b & ~prev), r, none);
    prev = b;
  }
  CHECK(over(p), "and the buttons take him over (%d,%d)", fx_floor(p.x), fx_floor(p.y));
}

// A lift that never rests is the only way up: the route rides it out.
static void test_lift_route() {
  Room a = box("top_91", 1, 2, 0, 0), b = box("top_92", 1, 1, 1, 0);
  fill(a, 11, 12, 15, 30, col::BLOCK);  // a wall too high to jump, with the way out over it
  fill(a, 15, 6, 16, 12, 0);
  fill(b, 0, 6, 1, 12, 0);
  fill(b, 0, 12, 16, 16, col::BLOCK);
  a.objects.push_back(thing("triangle_elevator", 128, 400, 1));
  a.spawn_tx = 3;
  a.spawn_ty = 28;
  Game g;
  g.set_world({a, b}, 0);
  found.clear();
  const RouteResult r = play_route(g, Speed{true}, "/tmp/lift_route", keep);
  CHECK(r.rooms == 2 && r.helps == 0, "up by the lift and out (%d rooms, %d helps):%s", r.rooms, r.helps, all_of_it().c_str());
}

// A sealed door in the middle of a room, come to from the side it doesn't
// lead to: past it with the jewel, and on into the next room. A way out only
// a higher jump gets to is told with the relics it takes.
static void test_sealed_door_route() {
  Room a = box("dai_91", 3, 1, 0, 0), b = box("dai_92", 1, 1, 3, 0), c = box("dai_93", 1, 1, 0, -1);
  fill(a, 0, 1, 48, 6, col::BLOCK);
  door_right(a);
  door_left(b);
  a.objects.push_back(thing("sealed_door", 200, a.pixel_height() - 32 - 25 - 31, 0));
  a.spawn_tx = 4;
  Game g;
  Relics q;
  q.jewel_of_open = true;
  g.set_relics(q);
  g.set_world({a, b, c}, 0);
  g.set_relics(q);
  found.clear();
  const RouteResult r = play_route(g, Speed{true}, "", keep);
  CHECK(r.rooms == 2 && r.helps == 0, "past the door and out (%d rooms, %d helps):%s", r.rooms, r.helps, all_of_it().c_str());

  Room d = box("t_00", 1, 2, 0, 0), e = box("t_01", 1, 1, 1, 0);
  fill(d, 15, 4, 16, 9, 0);
  fill(e, 0, 4, 1, 9, 0);
  Game h;
  h.set_world({d, e}, 0);
  found.clear();
  play_route(h, Speed{true}, "", keep);
  CHECK(all_of_it().find("what it takes: with the Leap Stone and the Gravity Boots") != std::string::npos, "a way for the high jump:%s", all_of_it().c_str());
}

// Water slows and carries him: a way planned for a flooded room is planned with it.
static void test_way_through_water() {
  Room r = box("t_00", 2, 1, 0, 0);
  fill(r, 16, 11, 30, 13, col::BLOCK);
  r.objects.push_back(thing("alucard_water_effect", 128, 128, 0x100));
  Game::StageData d;
  d.water.push_back({0, 512, 0, 40, 240, 7, 7, 0x4000});  // a push to the right as well
  Game g;
  g.set_stage_data("t", d);
  g.set_world({r}, 0);
  g.place_player(60, 180);
  for (int k = 0; k < 40; ++k) g.step(InputFrame{});
  CHECK(g.player().water_depth > 0, "he stands in water");
  const auto up = [](const Player& c) { return c.contact.ground && fx_floor(c.x) > 280 && fx_floor(c.y) < 160; };
  SearchOptions o;
  o.in = &g;
  Search s(g.room(), Relics{}, g.player(), o, up);
  CHECK(s.goal() >= 0, "up the ledge under water");
  if (s.goal() < 0) return;
  for (const uint16_t b : s.pads(s.goal())) g.step(InputFrame{b});
  CHECK(up(g.player()), "and the game does what was planned (%d,%d)", fx_floor(g.player().x), fx_floor(g.player().y));
}

// Bosses who wait for him to come to the middle, or take their time to die:
// the route stays until the gates are up again.
static void test_bosses_who_take_their_time() {
  struct Case { const char* id; const char* boss; int event; };
  for (const Case& c : {Case{"bo2_00", "arena_fight", LairFight::ARENA_EVENT}, Case{"bo1_00", "granfaloon", LairFight::GRANFALOON_EVENT}}) {
    // (Granfaloon stirs only with its numbers loaded: any will do.)
    const auto numbers = [&](int v) {
      for (GameTableBase* t : game_tables())
        if (std::string(t->id()).rfind("granfaloon.", 0) == 0) {
          std::vector<long long> made(v ? t->ints() : 0, v);
          for (size_t n = made.size() > 7 ? made.size() - 2 : made.size(); n < made.size(); ++n) made[n] = 0;  // (an animation has an end)
          CHECK(t->set(made), "%s", t->id());
        }
    };
    if (c.event == LairFight::GRANFALOON_EVENT) numbers(1);
    Room a = box(c.id, 2, 2, 0, 0), b = box(std::string(c.id).substr(0, 4) + "1", 1, 2, 2, 0);
    door_right(a);
    door_left(b);
    a.spawn_tx = 6;
    a.objects.push_back(thing(c.boss, 256, 256));
    Game g;
    g.set_world({a, b}, 0);
    found.clear();
    const RouteResult r = play_route(g, Speed{true}, "", keep);
    CHECK(count(Finding::Story, "Meets the boss") == 1 && g.status().recorded(c.event) && r.rooms == 2, "%s: met once and beaten (%d rooms):%s", c.boss, r.rooms, all_of_it().c_str());
    if (c.event == LairFight::GRANFALOON_EVENT) numbers(0);
  }
}

// The Lesser Demon is seen from outside its arena, where its end wouldn't
// count: he goes in to it first.
static void test_boss_in_its_arena() {
  Room a = box("lib_00", 5, 3, 0, 0), b = box("lib_01", 1, 3, 5, 0);
  fill(a, 0, 43, 80, 48, col::BLOCK);
  fill(b, 0, 43, 16, 48, col::BLOCK);
  fill(a, 79, 39, 80, 43, 0);
  fill(b, 0, 39, 1, 43, 0);
  fill(a, 44, 40, 46, 43, col::BLOCK);  // over a step, on the way there
  a.spawn_tx = 50;
  a.spawn_ty = 42;
  a.objects.push_back(thing("lib_id_41", 512, 640));
  Game g;
  g.set_world({a, b}, 0);
  found.clear();
  const RouteResult r = play_route(g, Speed{true}, "", keep);
  CHECK(count(Finding::Story, "Meets the boss") == 1 && g.castle_flags().lib_demon && r.rooms == 2, "the Lesser Demon: met once and beaten (%d rooms):%s", r.rooms, all_of_it().c_str());
}

// The Catacombs' wall goes in two halves, the low one only by low blows.
static void test_wall_in_two_halves() {
  Room a = box("cat_11", 2, 2, 1, 0), b = box("cat_09", 1, 1, 0, 0);
  fill(a, 0, 10, 32, 30, col::BLOCK);
  fill(b, 0, 10, 16, 16, col::BLOCK);
  fill(a, 0, 1, 4, 10, col::BLOCK);
  fill(a, 0, 7, 2, 10, 0);
  fill(b, 15, 7, 16, 10, 0);
  a.spawn_tx = 10;
  a.spawn_ty = 8;
  a.objects.push_back(thing("secret_wall_left", 32, 96));
  Game g;
  g.set_world({a, b}, 0);
  found.clear();
  play_route(g, Speed{true}, "", keep);
  CHECK(g.castle_flags().has(UpperFlag::CryptWall0), "both halves of the wall broken:%s", all_of_it().c_str());
}

// Come in low as the bat, he is set down again where he can stand.
static void test_back_to_a_low_way_in() {
  Room a = box("no0_01", 1, 1, 0, 0), b = box("no0_02", 2, 1, 1, 0), c = box("no0_03", 1, 1, 3, 0);
  fill(a, 13, 1, 16, 12, col::BLOCK);
  fill(a, 13, 12, 16, 14, 0);
  fill(b, 0, 1, 3, 12, col::BLOCK);
  fill(b, 0, 12, 1, 14, 0);
  door_right(b);
  door_left(c);
  a.spawn_tx = 6;
  Game g;
  Relics q;
  for (const int k : {0, 1, 7, 8}) q.obtain(k);  // the bat and the mist
  g.set_world({a, b, c}, 0);
  g.set_relics(q);
  found.clear();
  const RouteResult r = play_route(g, Speed{true}, "", keep);
  CHECK(r.rooms == 3 && r.helps == 0, "in by a low gap and on (%d rooms, %d helps):%s", r.rooms, r.helps, all_of_it().c_str());
}

// Turned back or struck out of his other shapes, low over the floor and on
// either side of a doorway, he always gets up again and can walk on.
static void test_up_from_the_floor_again() {
  int tries = 0, down = 0;
  for (const uint16_t form : {BTN_BAT, BTN_MIST, BTN_WOLF})
    for (int how = 0; how < 3; ++how)  // by himself, struck from the one side, from the other
      for (int side = 0; side < 2; ++side)
        for (int in = 2; in < 60; in += 6)
          for (const uint16_t dir : {uint16_t(0), uint16_t(BTN_LEFT), uint16_t(BTN_RIGHT)}) {
            Room a = box("no0_01", 1, 1, 0, 0), b = box("no0_02", 2, 1, 1, 0);
            door_right(a);
            door_left(b);
            Game g;
            Relics all;
            for (int k = 0; k < 32; ++k) all.obtain(k);
            g.set_world({a, b}, side);
            g.set_relics(all);
            g.place_player(side ? in : 256 - in, 199);
            const auto run = [&](uint16_t held, int frames) {
              for (int k = 0; k < frames; ++k) {
                g.mutable_player().invincible_timer = 0;
                g.mutable_status().mp = g.mutable_status().mp_max = 999;
                g.step(InputFrame{held});
              }
            };
            const auto other = [&] {
              const PlayerState s = g.player().state;
              return s == PlayerState::Bat || s == PlayerState::Mist || s == PlayerState::Wolf;
            };
            run(0, 20);
            run(form, 1);
            run(0, 50);
            if (!other()) continue;
            run(uint16_t(dir | (form == BTN_WOLF ? 0 : BTN_DOWN)), 40 + in % 7 * 3);
            if (how) g.hit_player(how == 1);
            else run(form, 1);
            run(0, 150);
            if (other()) continue;  // (going through the door just then)
            ++tries;
            const int x = px(g), y = py(g);
            run(BTN_LEFT, 20);
            const int left = std::abs(px(g) - x);
            run(BTN_RIGHT, 40);
            if (y > 200 || left + std::abs(px(g) - x) < 4) ++down;
          }
  CHECK(tries > 300 && down == 0, "%d of %d times he stays down", down, tries);
}

// The librarian's talk takes hold of him at the door: the route buys his relic
// all the same, and gets out again to use it.
static void test_library_route() {
  const auto dir = std::filesystem::temp_directory_path() / ("requiem_play_library_" + std::to_string(getpid()));
  std::filesystem::create_directories(dir);
  {
    // A script of our own: the guide and the menu come in, he steps in to the
    // desk, the menu opens, and it waits for the shop to close.
    std::vector<uint8_t> code{12, 0x80, 0, 2, 0, 17, 6, 17, 9, 16, 8, 0};
    code.resize(0x40, 0);
    const std::vector<uint8_t> events{0, 1, 0, 0, librarian::GUIDE_ID, 0, 0, 0, 0, 0, 1, 0, 0, librarian::MENU_ID, 0, 0, 0, 0, 0xFF, 0xFF};
    std::copy(events.begin(), events.end(), code.begin() + 0x20);
    std::ofstream f(dir / "lib_cutscene.bin", std::ios::binary);
    const auto u = [&](uint32_t v, int bytes) { for (int k = 0; k < bytes; ++k) f.put(char(v >> (8 * k))); };
    f << "RQCS";
    u(1, 4); u(1, 4);
    u(0x80180000, 4); u(uint32_t(code.size()), 4);
    f.write(reinterpret_cast<const char*>(code.data()), long(code.size()));
    u(1, 2); u(0x80180000, 4);
    for (int k = 0; k < 4; ++k) u(0, 2);
  }
  std::string error;
  CHECK(write_index_set((dir / "speck.isprites").string(), {{}, {{0, 0, 1, 1, 0, {1}}}}), "a pack has pictures");
  table("librarian.menus", {0, 0, 0, 0, 0, 0, 0, 0, 2, librarian::BUY, librarian::EXIT});
  table("librarian.shop_items", {shop::RELIC, 0, 1, 0, 100, 0, 0, 0});
  table("librarian.shop_relics", {0, 13});
  Room a = box("lib_91", 1, 1, 0, 0), b = box("lib_92", 1, 1, 1, 0), c = box("lib_93", 1, 1, 2, 0);
  for (Room* r : {&a, &b, &c}) fill(*r, 0, 10, 16, 16, col::BLOCK);
  fill(a, 15, 6, 16, 10, 0);
  fill(b, 0, 6, 1, 10, 0);
  fill(b, 15, 1, 16, 5, 0);  // on by the second jump only
  fill(b, 13, 5, 15, 10, col::BLOCK);
  fill(c, 0, 1, 1, 5, 0);
  b.spawn_ty = 8;
  a.objects.push_back(thing("librarian_chair", 40, 140));
  Game g;
  CHECK(g.load_sprite_sets(dir.string(), error), "%s", error.c_str());
  g.set_world({a, b, c}, 1);
  g.mutable_relics() = Relics{};
  found.clear();
  const RouteResult r = play_route(g, Speed{true}, getenv("NOTES") ? getenv("NOTES") : "", keep);
  CHECK(g.relics().leap_stone && r.rooms == 3 && r.helps == 1 && count(Finding::Story, "HELP: bought") == 1, "bought, and out again (%d rooms, %d helps):%s", r.rooms, r.helps, all_of_it().c_str());
  for (const char* id : {"librarian.menus", "librarian.shop_items", "librarian.shop_relics"})
    for (GameTableBase* t : game_tables()) if (std::string(t->id()) == id) t->set({});
  std::filesystem::remove_all(dir);
}

// Up through a hole in the next room's floor he comes still rising, and must
// land beside it.
static void test_up_through_the_floor() {
  Room a = box("t_00", 1, 1, 0, 1), b = box("t_01", 1, 1, 0, 0), c = box("t_02", 1, 1, 1, 0);
  for (int k = 0; k < 5; ++k) fill(a, 6 + k, 12 - 2 * k, 7 + k, 14, col::BLOCK);  // steps
  fill(a, 6, 0, 10, 1, 0);
  fill(b, 6, 14, 10, 16, 0);
  door_right(b);
  door_left(c);
  Game g;
  g.set_world({a, b, c}, 0);
  g.mutable_relics() = Relics{};
  found.clear();
  const RouteResult r = play_route(g, Speed{true}, "", keep);
  CHECK(r.rooms == 3 && r.helps == 0, "up through the floor and on (%d rooms, %d helps):%s", r.rooms, r.helps, all_of_it().c_str());
}

// The same with only the bat to get there, and a low room above: he flies up,
// and turns back beside the hole, not in it.
static void test_up_by_wing() {
  Room a = box("t_00", 1, 2, 0, 1), b = box("t_01", 1, 1, 0, 0), c = box("t_02", 1, 1, 1, 0);
  fill(a, 7, 0, 9, 1, 0);
  fill(b, 7, 14, 9, 16, 0);
  fill(b, 0, 0, 16, 9, col::BLOCK);
  door_right(b);
  door_left(c);
  Game g;
  g.set_world({a, b, c}, 0);
  Relics q;
  q.soul_of_bat = true;
  g.set_relics(q);
  found.clear();
  const RouteResult r = play_route(g, Speed{true}, "", keep);
  CHECK(r.rooms == 3 && r.helps == 0, "up by wing and on (%d rooms, %d helps):%s", r.rooms, r.helps, all_of_it().c_str());
}

// A talk that begins at the door and never ends is a fault; one that ends isn't.
static void test_talk_that_holds_him() {
  for (const bool ends : {true, false}) {
    Room a = box("nz0_90", 1, 1, 0, 0), b = box("nz0_91", 1, 1, 1, 0);
    door_right(a);
    door_left(b);
    b.objects.push_back(thing("cutscene", 128, 128));
    Game g;
    CutsceneData d;
    d.scripts.push_back(0x80181000);
    d.segments.push_back({0x80181000, {21, 3, 60, uint8_t(ends ? 17 : 16), 5, 0}});  // sets a flag, or waits for one no one sets
    d.speakers.push_back({0x258, 0x1A1, {}});
    g.set_cutscene("nz0", d);
    g.set_world({a, b}, 0);
    Reach::known().find(g);
    found.clear();
    check_talks(g, 1, Speed{true}, keep);
    CHECK((all_of_it().find("never lets him go") != std::string::npos) != ends, "a talk that %s:%s", ends ? "ends" : "holds him", all_of_it().c_str());
  }
  Reach::known() = Reach{};
}

// The first mist lasts a quarter of a second: enough for a grate, either way.
static void test_short_mist_through_a_grate() {
  for (const bool left : {true, false})
    for (int thick = 1; thick <= 3; ++thick) {
      Room r = box("a", 2, 1, 0, 0);
      fill(r, 15, 1, 15 + thick, 10, col::BLOCK);
      fill(r, 15, 10, 15 + thick, 14, col::GRATE);
      Game g;
      Relics q;
      q.obtain(7);  // the Form of Mist, and nothing else
      g.set_world({r}, 0);
      g.set_relics(q);
      put_in(g, 0, left ? 400 : 80, 198);
      for (int k = 0; k < 40; ++k) g.step(InputFrame{});
      const Search s(r, q, g.player(), {}, [&](const Player& p) { return left ? fx_floor(p.x) < 230 : fx_floor(p.x) > (15 + thick) * 16 + 10; });
      CHECK(s.goal() >= 0, "through a grate %d thick to the %s", thick, left ? "left" : "right");
    }
}

// Mist gets past a corner too tight for him: turning back there mustn't throw
// him through the floor into what lies beyond, where he'd be lost.
static void test_no_way_through_walls() {
  const char* const grids[] = {
      "################\n#..............#\n#......####....#\n#####.S.########\n#####...########\n#....###########\n#....####/##...#\n#....#######...#\n"
      "#....##......./#\n#....##........#\n#..............#\n#..............#\n#........./....#\n#.../..........#\n#....#.........#\n################\n",
      "################\n#..............#\n#..............#\n#.........######\n#.........######\n#..#####.......#\n#..#####.......#\n#......####/...#\n"
      "#####..##....###\n######/....//###\n######...S...###\n######.........#\n################\n#.....##########\n#.....######...#\n################\n",
      // (Slopes, ceilings and floors that let one through from one side: the mist itself was thrown two tiles down in one frame.)
      "################\n#..............#\n#.....######...#\n#.......#####_##\n"
      "#.......########\n#_........##u###\n#.L....._.\\#L###\n#....S..######.#\n"
      "########=#####.#\n##############.#\n#..............#\n#.......###o####\n"
      "#.......###\\####\n#.......########\n#.........######\n################\n",
      "################\n#..............#\n#...R......#...#\n#............u.#\n"
      "#..............#\n###R#....../...#\n#######........#\n#######........#\n"
      "#.###.#.###....#\n#.._..#####....#\n#....S..###....#\n#....###.......#\n"
      "#....#__=......#\n#....#####.....#\n#.....####.....#\n################\n"};
  for (const char* t : grids)
    for (const int slope : {int(col::SLOPE45_R), int(col::SLOPE45_L), int(col::CEIL45_L), int(col::CEIL45_R), int(col::SLOPE22_R0), int(col::CEIL22_L1), int(col::UNDER_FLOOR_SLOPE), int(col::OVER_CEIL_SLOPE)}) {
      Room r = box("a", 1, 1, 0, 0);
      int sx = 0, sy = 0;
      for (int y = 0; y < 16; ++y)
        for (int x = 0; x < 16; ++x) {
          const char c = t[y * 17 + x];
          const std::string_view shapes = "#_u\\LRo=";
          constexpr uint8_t codes[] = {col::BLOCK, col::FLOOR_ONLY, col::UNDER_FLOOR_SLOPE, col::SLOPE45_L, col::CEIL45_L, col::CEIL45_R, col::OVER_CEIL_SLOPE, col::DROP_THROUGH};
          const size_t n = shapes.find(c);
          r.codes[size_t(y * 16 + x)] = uint8_t(c == '/' ? slope : n != std::string_view::npos ? codes[n] : 0);
          if (c == 'S') { sx = x; sy = y; }
        }
      std::vector<int> open{sy * 16 + sx};
      std::vector<bool> his(256);
      his[size_t(open[0])] = true;
      for (size_t k = 0; k < open.size(); ++k)
        for (int n = 1; n < 9; n += 2) {
          const int c = open[k] + (n % 3 - 1) + (n / 3 - 1) * 16;
          if (c < 0 || c > 255 || his[size_t(c)] || r.codes[size_t(c)] == col::BLOCK) continue;
          his[size_t(c)] = true;
          open.push_back(c);
        }
      Game g;
      Relics all;
      for (int n = 0; n < 30; ++n) all.obtain(n);
      g.set_world({r}, 0);
      g.set_relics(all);
      put_in(g, 0, sx * 16 + 8, sy * 16 - 10);
      for (int k = 0; k < 40; ++k) g.step(InputFrame{});
      SearchOptions so;
      so.most = 4000;
      Search s(r, all, g.player(), so);
      int lost = -1;
      for (int k = 0; k < s.places() && lost < 0; ++k) {
        const int c = std::clamp(fx_floor(s.place(k).y) / 16, 0, 15) * 16 + std::clamp(fx_floor(s.place(k).x) / 16, 0, 15);
        if (!his[size_t(c)] && r.codes[size_t(c)] != col::BLOCK) lost = k;
      }
      CHECK(lost < 0, "slope %d: he gets to %d,%d, walled off from him, %s", slope, lost < 0 ? 0 : fx_floor(s.place(lost).x), lost < 0 ? 0 : fx_floor(s.place(lost).y), s.leaps(std::max(0, lost)).c_str());
    }
}

// A trapdoor that is floor until the Soul of Bat is his: the route comes back
// for it, and nobody puts him through it before.
static void test_trapdoor_route() {
  const auto dir = std::filesystem::temp_directory_path() / ("requiem_play_trapdoor_" + std::to_string(getpid()));
  std::filesystem::create_directories(dir / "gate" / "rooms");
  std::ofstream(dir / "gate" / "pack.json") << R"({"format": 1, "id": "gate", "trapdoor_open": "soul_of_bat"})";
  std::ofstream(dir / "gate" / "rooms" / "t_00.json") << R"({"id": "t_00", "stage": "t", "grid": ["################", "#..............#", "#..P...........#", "################"]})";
  for (const bool bat : {true, false}) {
    Room a = box("no3_80", 2, 1, 0, 0), b = box("no3_81", 1, 1, 2, 0), c = box("no3_82", 1, 1, 1, 1);
    door_right(a);
    door_left(b);
    if (bat) b.objects.push_back(thing("relic_orb", 180, 190, 0));
    a.objects.push_back(thing("trapdoor", 384, 14 * 16 + 4));
    for (int y = 14; y < 16; ++y)
      for (int x = 23; x < 25; ++x) {
        a.swaps.push_back({"trap_floor", x, y, col::BLOCK, 0});
        a.swaps.push_back({"trap_door", x, y, 0, 0});
      }
    fill(a, 23, 14, 25, 16, 0);
    fill(c, 7, 0, 9, 1, 0);
    Game g;
    std::string error;
    CHECK(g.load_packs({dir.string()}, error) == 1, "%s", error.c_str());
    g.set_world({a, b, c}, 0);
    g.mutable_relics() = Relics{};
    found.clear();
    const RouteResult r = play_route(g, Speed{true}, "", keep);
    CHECK(r.rooms == (bat ? 3 : 2) && r.helps == 0, "%s the bat: %d rooms, %d helps:%s", bat ? "with" : "without", r.rooms, r.helps, all_of_it().c_str());
  }
  std::filesystem::remove_all(dir);
}

// A switch to stand on, a shut door behind it, the Holy Glasses, a boss, and
// Richter: from the first room to the way up, by himself but for the blows.
static void test_whole_way() {
  constexpr int FLOOR = 14 * 16;
  Room a = box("np3_80", 2, 1, 0, 0);
  door_right(a);
  a.objects.push_back(thing("cavern_door_lever", 120, FLOOR - 40));
  a.objects.push_back(thing("persistent_item_drop", 220, FLOOR - 20, 0));
  a.objects.push_back(thing("cavern_door", 400, FLOOR - 24));
  fill(a, 24, 1, 26, 11, col::BLOCK);
  for (int y = 11; y < 14; ++y)
    for (int x = 24; x < 26; ++x) {
      a.swaps.push_back({"cavern_shut", x, y, col::BLOCK, 0});
      a.swaps.push_back({"cavern_open" + std::to_string(13 - y), x, y, 0, 0});
    }
  Room b = box("nz1_80", 1, 1, 2, 0);  // Karasuman's
  door_left(b);
  door_right(b);
  b.objects.push_back(thing("boss_door_trigger", 128, 128));
  Room c = box("bo6_00", 1, 1, 60, 60);
  std::fill(c.codes.begin(), c.codes.end(), 0);
  fill(c, 0, 13, 16, 16, 1);
  c.objects.push_back(thing("richter", 32, 179));
  Room d;
  {
    std::string text = "name throne\n---\n", error;
    for (int y = 0; y < 64; ++y) {
      std::string row(112, '.');
      for (int x = 0; x < 112; ++x)
        if (y >= (x < 20 ? 55 : x < 35 ? 54 : x < 41 ? 57 : x < 44 ? 57 + (x - 40) : 61)) row[size_t(x)] = '#';
      if (y == 54) { row[19] = 'a'; row[20] = 'b'; }
      for (int k = 0; k < 4; ++k) if (y == 57 + k) row[size_t(40 + k)] = '\\';
      if (y == 60) row[56] = 'P';
      text += row + "\n";
    }
    CHECK(parse_room_text(text, d, error), "%s", error.c_str());
    d.id = "top_02";
    d.stage = "top";
    d.has_map = true;
    d.map_x = 30;
    d.map_y = 5;
    d.objects.push_back(thing("cutscene", RichterScene::kThroneX, RichterScene::kThroneY));
  }
  Game g;
  Game::StageData first, second;
  first.prize_drops = {0x80 + item::NUM_HAND + item::HOLY_GLASSES};
  first.teleports.push_back({2, 0, 2, 0, "nz1_80", 24, FLOOR - 25});
  second.teleports.push_back({3, 0, 3, 0, "bo6_00", 224, 180});
  second.teleports.push_back({1, 0, 1, 0, "np3_80", 480, FLOOR - 25});
  g.set_stage_data("np3", first);
  g.set_stage_data("nz1", second);
  g.set_world({a, b, c, d}, 0);
  found.clear();
  const RouteResult r = play_route(g, Speed{true}, "", keep);
  CHECK(r.finished && r.helps == 0, "the whole way without help (%d):%s", r.helps, all_of_it().c_str());
  CHECK(g.castle_flags().cavern && g.castle_flags().nz1_karasuman, "by the switch and over the boss");

  // From the far end of the throne's own room: up to it on purpose, last of all.
  d.objects.push_back(thing("richter_fight_trigger", 1024, 900));
  d.spawn_tx = 90;
  Game h;
  Game::StageData top, fight;
  top.teleports.push_back({d.map_x + 3, d.map_y + 3, d.map_x + 3, d.map_y + 3, "bo6_00", 224, 180, true, RichterScene::kEvent});
  fight.teleports = second.teleports;
  h.set_stage_data("top", top);
  h.set_world({c, d}, 1);
  found.clear();
  const RouteResult last = play_route(h, Speed{true}, "", keep, 1);
  CHECK(last.finished && last.helps == 0 && count(Finding::Story, "Up to the throne by himself") == 1, "to the throne and up (%d):%s", last.helps, all_of_it().c_str());
}

// A giant brother whose sword or limbs are gone before him (flown out of the
// picture) goes on, and falls, without them. His body here is made up.
static void test_giant_loses_pieces() {
  const Room room = box("np3_85", 4, 2, 0, 0);
  std::vector<long long> rig(110, 0);
  const int slots[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 18};
  size_t at = 8;
  for (const int s : slots) { rig[at] = s; rig[at + 2] = 8; at += 5; }
  at = 88;
  for (const int s : slots) rig[at++] = s;
  rig[at++] = 15;
  rig[at++] = 16;
  table("enemy.blade_rig", rig);
  for (const int lost : {15, 16, 2, 0}) {  // the swords, his torso, nothing
    std::vector<Enemy> live;
    EnemyDef d;
    d.name = "blade";
    d.behavior = EnemyKind::Blade;
    d.hp = 300;
    d.flags = 0;
    live.push_back(make_enemy(d, 500, 460));
    live[0].tag = 1;
    uint32_t seed = 3;
    int pieces = 0;
    for (int k = 0; k < 900; ++k) {
      std::vector<Enemy> out;
      EnemyContext c;
      c.room = &room;
      c.player_x = 200;
      c.player_y = 460;
      c.timer = uint32_t(k);
      c.random = [&] { seed = seed * 1103515245u + 12345u; return int(seed >> 16) & 0xFF; };
      c.spawned = &out;
      c.everyone = &live;
      for (size_t i = 0; i < live.size(); ++i) if (!live[i].gone) live[i].update(c);
      for (Enemy& n : out) live.push_back(n);
      if (k == 200) for (Enemy& e : live) { pieces += e.joint.slot != 0; if (lost && e.joint.slot == lost) e.gone = true; }
      if (k == 300) live[0].defeated = true;
    }
    CHECK(pieces == 17 && live[0].gone, "piece %d lost: he falls all the same (%d pieces)", lost, pieces);
  }
  table("enemy.blade_rig", {});
}

static void test_report() {
  std::vector<Finding> f{{Finding::Fault, "camera", "no0_12", 100, 200, 1, "Alucard is out of the picture (wide picture)"},
                         {Finding::Fault, "camera", "no0_12", 100, 200, 1, "Alucard is out of the picture (4:3 picture)"},
                         {Finding::Done, "enemies", "no0_12", 0, 0, 7, ""},
                         {Finding::Done, "enemies", "no0_13", 0, 0, 3, ""},
                         {Finding::Story, "route", "", 0, 0, 1, "A new game"}};
  for (const Finding& x : f) {
    Finding back;
    CHECK(from_line(to_line(x), back) && back.text == x.text && back.room == x.room && back.count == x.count && back.kind == x.kind, "a finding as a line and back");
  }
  const std::string t = report(f, "Head");
  CHECK(t.find("1 faults") != std::string::npos && t.find("Marble Gallery (no0)") != std::string::npos &&
            t.find("enemies 10 (in 2 rooms)") != std::string::npos && t.find("[no0_12 at 100,200]") != std::string::npos,
        "the report:\n%s", t.c_str());
}

// Off a ledge and swinging: the swing goes its whole way, whenever in the
// fall it was begun (with a made-up sword: eight poses of three frames).
static void test_swing_off_a_ledge() {
  PlayerAnimData d;
  d.anims.resize(0x100);
  for (auto& a : d.anims) a = {{3, 1}, {3, 1}, {3, 1}, {3, 1}, {3, 1}, {3, 1}, {3, 1}, {0xFFFF, 0}};
  d.frames = {{}, {-12, -24, 24, 48}};
  d.hitboxes = {{0, 0, 4, 20}};
  WeaponData w;
  w.equips.resize(200);
  WeaponData::Equip& e = w.equips[size_t(item::ALUCARD_SWORD)];
  e.name = "a sword";
  e.weapon = 0;
  e.player_anim = 0x40;
  e.lock = 5;
  w.weapons.resize(1);
  w.weapons[0].present = true;
  w.weapons[0].first_anim = 0x40;
  w.weapons[0].boxes = {{0, 0, 0, 0}, {20, 0, 10, 10}};
  for (auto& p : w.weapons[0].poses) p = {1, 1, 1, 1, 1, 1, 1};
  for (auto& p : w.weapons[0].frames) p = {0, 0, 0, 0, 0, 0, 0};
  Room r = box("t_00", 1, 3, 0, 0);
  fill(r, 1, 12, 5, 14, col::BLOCK);
  for (const int wait : {1, 3, 6, 9, 12, 20}) {
    for (const bool walks : {false, true}) {
      Game g;
      g.set_world({r}, 0);
      Player& p = g.mutable_player();
      p.anim.data = &d;
      p.weapons = &w;
      g.place_player(60, 12 * 16 - 25);
      for (int k = 0; k < 40; ++k) g.step(InputFrame{});
      if (walks) {
        for (int k = 0; k < 90 && p.state != PlayerState::Fall; ++k) g.step(InputFrame{BTN_RIGHT});
      } else {
        g.place_player(110, 12 * 16 - 25);
        for (int k = 0; k < 6 && !(p.state == PlayerState::Fall && !p.contact.ground); ++k) g.step(InputFrame{});
      }
      CHECK(!p.contact.ground && p.state == PlayerState::Fall, "off the ledge");
      for (int k = 0; k < wait; ++k) g.step(InputFrame{});
      g.step(InputFrame{BTN_ATTACK});
      int live = p.swing.active;
      for (int k = 0; k < 40 && p.swing.active && !p.contact.ground; ++k) { g.step(InputFrame{}); live += p.swing.active; }
      CHECK(live >= 20, "%s, %d frames on: the swing lasts (%d frames)", walks ? "walking" : "standing", wait, live);
      CHECK(p.contact.ground || p.anim.anim == Anim::Fall, "and he goes on falling as before (animation %d)", int(p.anim.anim));
      p.anim.data = nullptr;
      p.weapons = nullptr;
    }
  }
}

int main() {
  test_planner();
  test_traps_check();
  test_camera_check();
  test_doors_check();
  test_same_twice_check();
  test_swing_off_a_ledge();
  test_things_check();
  test_route();
  test_trapdoor_route();
  test_library_route();
  test_low_gap_for_the_bat();
  test_longest_jump();
  test_way_through_water();
  test_lift_route();
  test_sealed_door_route();
  test_bosses_who_take_their_time();
  test_boss_in_its_arena();
  test_wall_in_two_halves();
  test_back_to_a_low_way_in();
  test_up_from_the_floor_again();
  test_up_through_the_floor();
  test_up_by_wing();
  test_talk_that_holds_him();
  test_short_mist_through_a_grate();
  test_no_way_through_walls();
  test_giant_loses_pieces();
  test_whole_way();
  test_report();
  std::printf(g_failures ? "%d FAILED\n" : "play tests OK\n", g_failures);
  return g_failures ? 1 : 0;
}
