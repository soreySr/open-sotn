// Checks of what keeps the game's pace and what tells of it: the ticks shared
// out over the screen's pictures (frame_pacer.h), where a picture's time goes
// (frame_times.h), the touch controls' pictures made ahead of time, the pause
// menu's "Debug Info", and the music in the warp rooms. Made-up rooms and
// times; no game data.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

#include "requiem/frame_pacer.h"
#include "requiem/frame_times.h"
#include "requiem/framebuffer.h"
#include "requiem/front_end.h"
#include "requiem/game.h"
#include "requiem/game_tables.h"
#include "requiem/save.h"
#include "requiem/sound.h"
#include "requiem/touch_controls.h"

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

// ---------------------------------------------------------------- the pace
struct Screen {
  double hz;
  double uneven_ms;      // each picture is seen up to this much late
  int miss_every = 0;    // every so many pictures one is missed
};
struct Pace {
  int pictures = 0, ticks = 0, jerks = 0;  // jerks: pictures without their even share
  double seconds = 0;
};
// The plain clock, as the front end counted until now.
struct Clock {
  uint64_t last = 0, owed = 0;
  bool started = false;
  int ticks(uint64_t now) {
    constexpr uint64_t tick = 1000000000ull / 60;
    if (!started) { started = true; last = now; return 0; }
    owed = std::min(owed + now - last, tick * 5);
    last = now;
    const int run = int(owed / tick);
    owed -= uint64_t(run) * tick;
    return run;
  }
};
template <typename Counter>
static Pace watch(Counter counter, const Screen& s, double seconds) {
  uint32_t seed = 12345;
  const auto roll = [&seed] { seed = seed * 1664525u + 1013904223u; return double(seed >> 8) / double(1u << 24); };
  Pace p;
  double at = 1e9;
  const int share = std::max(1, int(60 / s.hz + 0.5)), spread = std::max(1, int(s.hz / 60 + 0.5));
  int since = 0;
  counter.ticks(uint64_t(at + 0.5 * s.uneven_ms * 1e6));
  for (int k = 1; (at - 1e9) / 1e9 < seconds; ++k) {
    at += 1e9 / s.hz;
    const bool missed = s.miss_every && k % s.miss_every == 0;
    if (missed) at += 1e9 / s.hz;
    const int run = counter.ticks(uint64_t(at + roll() * s.uneven_ms * 1e6));
    ++p.pictures;
    p.ticks += run;
    if (k < 120) { since = run ? 1 : since + 1; continue; }  // (settling in)
    // One share every `spread` pictures.
    if (run) { p.jerks += (run != share || since != spread) && !missed; since = 1; }
    else p.jerks += ++since > spread;
  }
  p.seconds = (at - 1e9) / 1e9;
  return p;
}

static void test_even_pace() {
  // Sixty pictures a second, seen a little unevenly: a minute without a jerk.
  const Pace before = watch(Clock{}, {60.0, 2.0}, 60), now = watch(FramePacer{}, {60.0, 2.0}, 60);
  std::printf("60 Hz, 2 ms uneven, a minute: %d jerks by the clock, %d now\n", before.jerks, now.jerks);
  CHECK(before.jerks > 100 && now.jerks == 0, "%d and %d", before.jerks, now.jerks);
  for (const double hz : {59.94, 60.2, 119.88, 120.0, 30.0, 240.0}) {
    const Pace p = watch(FramePacer{}, {hz, 1.0}, 60);
    CHECK(p.jerks == 0, "%.2f Hz: %d jerks", hz, p.jerks);
    CHECK(std::abs(p.ticks / p.seconds / 60 - 1) < 0.02, "%.2f Hz: as fast as it should be (%.2f)", hz, p.ticks / p.seconds);
  }
  // At a rate that doesn't go with it the clock decides, and the speed holds.
  for (const double hz : {50.0, 75.0, 90.0, 144.0}) {
    const Pace p = watch(FramePacer{}, {hz, 1.0}, 60);
    CHECK(std::abs(p.ticks / p.seconds / 60 - 1) < 0.005, "%.0f Hz: %.3f ticks a second", hz, p.ticks / p.seconds);
  }
  // A picture missed now and then is made up for at once, and nothing else is
  // disturbed by it.
  const Pace missing = watch(FramePacer{}, {60.0, 1.0, 100}, 60);
  CHECK(missing.jerks == 0 && std::abs(missing.ticks / missing.seconds / 60 - 1) < 0.005, "missed ones: %d jerks, %.2f a second",
        missing.jerks, missing.ticks / missing.seconds);
  FramePacer after;
  uint64_t t = 1000;
  for (int k = 0; k < 100; ++k) after.ticks(t += 16666667);
  CHECK(after.even() && after.ticks(t += 9000000000ull) <= FramePacer::kMostTicks, "a long stall is let go");
}

// ------------------------------------------------------------- the report
static bool has(const std::string& line, const char* what) { return line.find(what) != std::string::npos; }
static void test_frame_times() {
  FrameTimes f;
  uint64_t t = 5000000;
  const auto ms = [](double v) { return uint64_t(v * 1e6); };
  const auto turn = [&](int ticks, double game, double draw, double wait, const char* room, bool entered = false) {
    f.begin(t, ticks);
    f.at(room, entered);
    f.mark(FrameTimes::GAME, t += ms(game));
    draw_times() = {draw * 0.75, draw * 0.25};
    f.mark(FrameTimes::DRAW, t += ms(draw));
    f.mark(FrameTimes::WAIT, t += ms(wait));
  };
  for (int k = 0; k < 70; ++k) turn(1, 1, 3, 12.7, "nz0_01");
  CHECK(f.late() == 0 && f.lines().size() == 1 && has(f.lines()[0], "60 FPS") && has(f.lines()[0], "GAME 1.0") &&
        has(f.lines()[0], "DRAW 3.0"), "%s", f.lines()[0].c_str());
  turn(1, 1, 40, 1, "nz0_05");
  turn(2, 1, 3, 12.7, "nz0_05");
  CHECK(f.late() == 1 && f.lines().size() == 2 && has(f.lines()[1], "42 MS IN NZ0-05: DRAW 40.0 (ROOM 30.0 FIGURES 10.0)"),
        "the drawing: %s", f.lines().back().c_str());
  turn(1, 30, 3, 1, "nz0_06", true);
  turn(2, 1, 3, 12.7, "nz0_06");
  CHECK(f.late() == 2 && has(f.lines()[1], "ENTERING NZ0-06: GAME 30.0"), "the room change: %s", f.lines().back().c_str());
  turn(1, 1, 3, 40, "nz0_06");
  turn(2, 1, 3, 12.7, "nz0_06");
  CHECK(f.late() == 3 && has(f.lines()[1], "SCREEN OR SYSTEM"), "not ours: %s", f.lines().back().c_str());
  turn(1, 1, 3, 60000, "nz0_06");
  turn(5, 1, 3, 12.7, "nz0_06");
  CHECK(f.late() == 3, "coming back to the app isn't slow");
  for (int k = 0; k < 10; ++k) turn(1, 1, 3, 12.7, "nz0_06");
  CHECK(f.lines().size() == 2, "the last one stays to be read");
}

// ------------------------------------------------- the controls' pictures
static void test_touch_pictures() {
  TouchControls t;
  t.layout(900, 414, 1, {40, 0, 820, 400}, {}, 16.0 / 9);
  TouchControls copy = t;
  const TouchControls::Pictures made = copy.pictures();
  Framebuffer released(1, 1);
  t.draw_released(released);
  CHECK(made.generation == t.generation() && std::equal(released.data(), released.data() + 900 * 414, made.released.data()), "the released ones");
  // Wherever a finger or two lie, the picture is among them, and the right one.
  int presses = 0;
  const auto look = [&] {
    for (const TouchControls::Press& p : t.pressed()) {
      ++presses;
      const auto it = std::find_if(made.pressed.begin(), made.pressed.end(),
                                   [&](const TouchControls::Picture& q) { return q.control == p.control && q.state == p.state; });
      CHECK(it != made.pressed.end(), "control %d pressed %x", p.control, p.state);
      if (it == made.pressed.end() || presses % 40) continue;
      Framebuffer own(1, 1);
      const TouchRect at = t.sprite(p.control, p.state, own);
      CHECK(at.x == it->at.x && at.w == it->at.w && own.width() == it->pixels.width() &&
            std::equal(own.data(), own.data() + own.width() * own.height(), it->pixels.data()), "its picture");
    }
  };
  for (int y = 0; y < 414; y += 9)
    for (int x = 0; x < 900; x += 9) {
      t.touch(1, float(x), float(y));
      look();
    }
  const TouchControls::Control& cross = t.controls().front();
  t.touch(1, cross.x - cross.r * 0.8f, cross.y);  // two thumbs on the cross
  t.touch(2, cross.x + cross.r * 0.8f, cross.y);
  look();
  CHECK(presses > 500, "%d", presses);
}

// ------------------------------------------------------------- Debug Info
static Room room_of(const char* id, const char* stage, int map_x, int map_y) {
  Room r;
  std::string err, text = "---\n";
  for (int y = 0; y < 16; ++y) {
    std::string row(16, y == 0 || y >= 12 ? '#' : '.');
    if (y == 11) row[3] = 'P';
    text += row + "\n";
  }
  CHECK(parse_room_text(text, r, err), "%s", err.c_str());
  r.id = id;
  r.stage = stage;
  r.name = "ROOM";
  r.has_map = true;
  r.map_x = map_x;
  r.map_y = map_y;
  return r;
}
static void idle(Game& g, int frames) { for (int k = 0; k < frames; ++k) g.step(InputFrame{0}); }
static void tap(Game& g, uint16_t b) { g.step(InputFrame{b}); g.step(InputFrame{0}); }
static uint32_t picture(const Game& g) {
  Framebuffer fb(1, 1);
  g.render(fb);
  uint32_t h = 2166136261u;
  for (int k = 0; k < fb.width() * fb.height(); ++k) h = (h ^ fb.data()[k]) * 16777619u;
  return h;
}

static void test_debug_info() {
  const fs::path dir = fs::temp_directory_path() / "requiem_test_debug_info";
  fs::remove_all(dir);
  const auto front = [&](Game& g, int row) {
    g.open_front_end(dir.string(), 3);
    idle(g, 20);
    tap(g, BTN_START);
    idle(g, 40);
    while (g.front_end()->cursor() != row) tap(g, BTN_DOWN);
    tap(g, BTN_JUMP);
    tap(g, BTN_JUMP);
    if (row == FrontEnd::NEW_FILE) tap(g, BTN_START);
    idle(g, 60);
  };
  {
    Game g;
    g.set_room(room_of("a", "", 0, 0));
    CHECK(!g.debug_overlay() && !g.show_collision(), "off unless asked for");
    front(g, FrontEnd::NEW_FILE);
    CHECK(!g.debug_overlay(), "and in a new game");
    const uint32_t plain = picture(g);
    g.set_debug_overlay(true);
    const uint32_t marked = picture(g);
    CHECK(plain != marked, "it shows");
    g.set_frame_report({"60 FPS"});
    CHECK(picture(g) != marked, "with the report of its frames");
    g.set_debug_overlay(false);
    CHECK(picture(g) == plain, "and nothing of it stays, the report included");
    // In the menu: the last row of System, its box beside it.
    tap(g, BTN_START);
    idle(g, 20);
    while (g.menu().cursor_main != 3) tap(g, BTN_DOWN);
    tap(g, BTN_JUMP);
    idle(g, 20);
    tap(g, BTN_UP);
    CHECK(g.menu().step() == PauseMenu::SYSTEM && g.menu().cursor_settings == 6, "the last row (%d)", g.menu().cursor_settings);
    const uint32_t page = picture(g);
    tap(g, BTN_JUMP);
    CHECK(g.menu().step() == PauseMenu::SYSTEM_DEBUG, "its box (%d)", int(g.menu().step()));
    idle(g, 20);
    CHECK(picture(g) != page, "which can be seen");
    tap(g, BTN_UP);
    CHECK(g.debug_overlay(), "on");
    tap(g, BTN_DOWN);
    CHECK(!g.debug_overlay(), "off");
    tap(g, BTN_DOWN);
    tap(g, BTN_JUMP);
    CHECK(g.debug_overlay() && g.menu().step() == PauseMenu::SYSTEM, "on, and back to the page");
    g.set_debug_overlay(false);  // the key goes by the same setting
    CHECK(!g.menu().settings.debug_info, "the key and the menu agree");
    g.set_debug_overlay(true);
    tap(g, BTN_START);
    idle(g, 60);
    std::string err;
    CHECK(!g.menu().active() && g.debug_overlay() && g.save_game(err), "%s", err.c_str());
  }
  Game g;
  g.set_room(room_of("a", "", 0, 0));
  front(g, FrontEnd::LOAD_FILE);
  CHECK(g.debug_overlay(), "the file keeps it");
  SaveData plain, back;
  std::string err;
  CHECK(save_to_text(plain).find("debug_info") == std::string::npos && save_from_text(save_to_text(plain), back, err) && !back.debug_info,
        "nothing is written while it is off, and files without it have it off");
  fs::remove_all(dir);
}

// ------------------------------------------------- music in the warp rooms
static void test_warp_music() {
  // The Outer Wall, the corridor and warp room 2; elsewhere the Mine's, warp room 1.
  std::vector<Room> rooms{room_of("no1_00", "no1", 10, 5), room_of("wrp_00", "wrp", 11, 5), room_of("wrp_01", "wrp", 12, 5),
                          room_of("wrp_02", "wrp", 30, 20), room_of("wrp_03", "wrp", 31, 20), room_of("chi_00", "chi", 32, 20),
                          room_of("no1_01", "no1", 9, 5), room_of("wrp_04", "wrp", 50, 40)};
  rooms[1].loading_room = rooms[4].loading_room = rooms[7].loading_room = true;
  rooms[2].objects.push_back({"warp", 128, 144, 2});
  rooms[3].objects.push_back({"warp", 128, 144, 1});
  rooms[6].loading_room = true;  // the way to another area: as ever
  Game g;
  Game::StageData wall, mine, warps;
  wall.music = 0x311;
  mine.music = 0x322;
  g.set_stage_data("no1", wall);
  g.set_stage_data("chi", mine);
  g.set_stage_data("wrp", warps);
  g.set_world(rooms, 0);
  const auto now = [&] { return std::pair{g.music_id(), g.music_volume()}; };
  const auto fades = [&g] {
    int n = 0;
    for (int e : g.take_sound_events()) n += (e & 0xFFFF) == Mixer::FADE_OUT;
    return n;
  };
  idle(g, 5);
  CHECK(now() == std::pair(0x311, 128), "the area's song");
  g.jump_to_room(1);
  idle(g, 40);
  CHECK(now() == std::pair(0x311, 128) && !fades(), "goes on in the corridor (%x, %d)", g.music_id(), g.music_volume());
  g.jump_to_room(2);
  CHECK(now() == std::pair(0x311, 64), "and at half volume in the warp room (%x, %d)", g.music_id(), g.music_volume());
  idle(g, 40);
  CHECK(now() == std::pair(0x311, 64), "all the while");
  g.jump_to_room(3);
  CHECK(now() == std::pair(0x322, 64), "the next area's at once, still at half (%x, %d)", g.music_id(), g.music_volume());
  idle(g, 40);
  g.jump_to_room(4);
  CHECK(now() == std::pair(0x322, 128), "in full on the way out (%x, %d)", g.music_id(), g.music_volume());
  idle(g, 40);
  g.jump_to_room(5);
  idle(g, 5);
  CHECK(now() == std::pair(0x322, 128) && !fades(), "and it is the area's own (%x, %d)", g.music_id(), g.music_volume());
  g.jump_to_room(6);
  idle(g, 40);
  CHECK(g.music_id() == 0 && fades() == 1, "between two areas it still stops (%x)", g.music_id());
  g.jump_to_room(7);
  idle(g, 40);
  CHECK(g.music_id() == 0, "as in a corridor that leads to no warp room");
  // The Entrance's is the castle's song, whichever Entrance he came from.
  rooms[2].objects.front().params = 0;
  Game e;
  e.set_world(rooms, 2);
  CHECK(e.music_id() == Game::MU_DRACULAS_CASTLE && e.music_volume() == 64, "%x", e.music_id());
}

// He stands on the dais, presses up and is carried to the next warp room.
static void test_warp_ride() {
  for (GameTableBase* t : game_tables())
    if (std::string(t->id()) == "wrp.places") t->set({30, 20, 30, 20, 12, 5, 0, 0, 0, 0});  // (the next open one is the Entrance's: put there too)
  std::vector<Room> rooms{room_of("wrp_00", "wrp", 12, 5), room_of("wrp_01", "wrp", 30, 20)};
  rooms[0].objects.push_back({"warp", 128, 144, 2});
  rooms[1].objects.push_back({"warp", 128, 144, 1});
  Game g;
  Game::StageData wall, mine;
  wall.music = 0x311;
  mine.music = 0x322;
  g.set_stage_data("no1", wall);
  g.set_stage_data("chi", mine);
  g.set_world(rooms, 1);  // (coming in opens it)
  g.jump_to_room(0);
  g.place_player(128, 160);
  idle(g, 90);
  g.step(InputFrame{BTN_UP});
  int there = 0;
  for (int f = 0; f < 700; ++f) {
    g.step(InputFrame{0});
    CHECK(g.music_volume() == 64, "half throughout (%d, frame %d)", g.music_volume(), f);
    CHECK(g.music_id() == (g.room_index() == 1 ? 0x322 : 0x311), "never silence (%x, frame %d)", g.music_id(), f);
    there += g.room_index() == 1;
  }
  CHECK(there > 300, "carried to the other (%d)", there);
}

int main() {
  test_even_pace();
  test_frame_times();
  test_touch_pictures();
  test_debug_info();
  test_warp_music();
  test_warp_ride();
  if (g_failures) { std::printf("%d failures\n", g_failures); return 1; }
  std::puts("all pace tests passed");
  return 0;
}
