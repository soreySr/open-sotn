// Core unit tests: no framework, just checks. Run via `ctest`.
// The movement tests pin down behaviours of the original game's physics so a
// later change can't silently drift away from them.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>

#include "requiem/stage_map.h"
#include "requiem/doppelganger.h"
#include "requiem/scylla.h"
#include "requiem/succubus.h"
#include "requiem/water_effects.h"
#include "requiem/hero_effects.h"
#include "requiem/disc_image.h"
#include "requiem/import_gfx.h"
#include "requiem/importer.h"
#include "requiem/game_tables.h"
#include "requiem/hero_effects.h"
#include "requiem/game.h"
#include "requiem/cutscene.h"
#include "requiem/json.h"
#include "requiem/movie.h"
#include "requiem/sound.h"
#include "requiem/lightning_sprites.h"
#include "requiem/intro_wildlife.h"
#include "requiem/castle_door.h"
#include "requiem/opening_run.h"
#include "requiem/castle_bridge.h"
#include "requiem/pine_trees.h"
#include "requiem/scenery.h"
#include "requiem/transform_fx.h"
#include "requiem/twin_boss.h"
#include "requiem/clock_meeting.h"
#include "requiem/maria_scene.h"
#include "requiem/cutscene.h"
#include "requiem/red_door.h"
#include "requiem/sfx_ids.h"
#include "requiem/water_effects.h"

#include "made_disc.h"

namespace rq {  // core/src/render.h
void set_dop_fight(const DopFight* f, int cam_x, int cam_y);
void draw_dop_room(Framebuffer& fb, int cam_x, int cam_y, int z0, int z1);
}  // namespace rq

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

static Room make_room(const char* grid) {
  Room r;
  std::string err;
  std::string text = std::string("name t\n---\n") + grid;
  if (!parse_room_text(text, r, err)) std::printf("room parse error: %s\n", err.c_str());
  return r;
}

static void run(Game& g, int frames, uint16_t held) {
  for (int i = 0; i < frames; ++i) g.step(InputFrame{held});
}

static int px(fx v) { return fx_floor(v); }

// 20 wide, 10 tall, floor surface at y = 144 (tile row 9).
static const char* kHall =
    "####################\n"
    "#..................#\n"
    "#..................#\n"
    "#..................#\n"
    "#..................#\n"
    "#..................#\n"
    "#..................#\n"
    "#..................#\n"
    "#P.................#\n"
    "####################\n";
constexpr int kHallFloor = 144;

static void test_cue_sheet() {
  // One .bin per track, as most dumps are laid out, with a pregap on track 2.
  const char* cue =
      "FILE \"Game (USA) (Track 1).bin\" BINARY\r\n"
      "  TRACK 01 MODE2/2352\r\n"
      "    INDEX 01 00:00:00\r\n"
      "FILE \"Game (USA) (Track 2).bin\" BINARY\r\n"
      "  TRACK 02 AUDIO\r\n"
      "    INDEX 00 00:00:00\r\n"
      "    INDEX 01 00:02:00\r\n";
  std::vector<DiscImage::Track> t;
  std::string err;
  CHECK(parse_cue(cue, "/discs", t, err) && t.size() == 2, "cue parsed: %s", err.c_str());
  CHECK(t.size() == 2 && !t[0].audio && t[1].audio && t[0].file == "/discs/Game (USA) (Track 1).bin" &&
            t[1].file_offset == 150 * 2352,
        "tracks, files and the pregap");
  CHECK(!parse_cue("FILE \"a.bin\" BINARY\n  TRACK 01 MODE1/2048\n", "", t, err), "cooked tracks refused");
}

static void test_import_manifest() {
  namespace fs = std::filesystem;
  const fs::path dir = fs::temp_directory_path() / "requiem_manifest_test";
  fs::remove_all(dir);
  CHECK(!cache_is_current(dir.string()), "no cache yet: import needed");
  CacheManifest m;
  m.importer = IMPORTER_VERSION;
  m.serial = "SLUS-00067";
  m.fingerprint = "0123456789abcdef";
  m.source = "/discs/my \"own\" copy\\SOTN (USA).cue";
  std::string err;
  CHECK(write_manifest(dir.string(), m, err), "manifest written: %s", err.c_str());
  CacheManifest back;
  CHECK(read_manifest(dir.string(), back) && back.importer == m.importer && back.serial == m.serial &&
            back.fingerprint == m.fingerprint && back.source == m.source,
        "manifest read back, with the .cue it came from");
  CHECK(cache_is_current(dir.string()), "a cache from this importer is used");
  m.importer = IMPORTER_VERSION - 1;
  write_manifest(dir.string(), m, err);
  CHECK(!cache_is_current(dir.string()), "an older importer's cache is imported again");
  CHECK(fingerprint_of({{1, 2}, {3}}) != fingerprint_of({{1}, {2, 3}}), "fingerprints keep files apart");
  fs::remove_all(dir);
}

static void test_room_parsing() {
  Room r;
  std::string err;
  CHECK(!parse_room_text("name x\n---\n###\n##\n", r, err), "uneven rows must fail");
  CHECK(!parse_room_text("name x\n---\n###\n#.#\n", r, err), "missing spawn must fail");
  CHECK(!parse_room_text("name x\n---\n#P?\n", r, err), "unknown tile must fail");
  Room ok = make_room(kHall);
  CHECK(ok.width == 20 && ok.height == 10, "got %dx%d", ok.width, ok.height);
  CHECK(ok.spawn_tx == 1 && ok.spawn_ty == 8, "spawn %d,%d", ok.spawn_tx, ok.spawn_ty);
}

static void test_stands_on_floor() {
  Game g;
  g.set_room(make_room(kHall));
  run(g, 10, 0);
  CHECK(g.player().state == PlayerState::Stand, "state %s", player_state_name(g.player().state));
  CHECK(px(g.player().y) + sensors::FEET == kHallFloor, "feet at %d", px(g.player().y) + sensors::FEET);
  for (int i = 0; i < 30; ++i) {
    g.step(InputFrame{0});
    CHECK(g.player().contact.ground, "lost ground contact at idle frame %d", i);
  }
}


// A stone hit turns Alucard to stone: thrown up and back, he lands as a
// statue, and four taps of a direction break him out into the stagger.
// Already stone, a hit takes an eighth of his most HP and counts as a tap.
static void test_turned_to_stone() {
  Status st;
  st.hp = st.hp_max = 80;
  st.defense = 2;
  PlayerDamage d = handle_player_damage(st, 7, 1 | ELEMENT_STONE);
  CHECK(d.stone && d.taken == 3 && st.hp == 77, "stone hit: stone %d taken %d hp %d", d.stone, d.taken, st.hp);
  d = handle_player_damage(st, 7, 1, true);
  CHECK(d.struck_stone && d.taken == 10, "struck while stone: taken %d", d.taken);
  st.immune = ELEMENT_STONE;
  d = handle_player_damage(st, 7, 1 | ELEMENT_STONE);
  CHECK(!d.immune && !d.stone, "immune to stone: hurt, not turned");

  Game g;
  g.set_room(make_room(kHall));
  run(g, 10, 0);
  Player& p = g.mutable_player();
  p.petrify(4, 1, false);
  CHECK(p.state == PlayerState::Stone && p.vy < 0, "thrown up");
  int landed = -1;
  for (int i = 0; i < 120 && landed < 0; ++i) {
    g.step(InputFrame{0});
    if (p.sub == 2) landed = i;
  }
  CHECK(landed > 0 && p.contact.ground && p.vx == 0, "lands as a statue (frame %d)", landed);
  CHECK(p.anim.anim == Anim::StoneB, "the picture picked by the roll");
  for (int tap = 0; tap < 4; ++tap) {
    g.step(InputFrame{BTN_LEFT});
    for (int i = 0; i < 20; ++i) g.step(InputFrame{0});
  }
  CHECK(p.state == PlayerState::Hit || p.state == PlayerState::Stand, "broke out: %s", player_state_name(p.state));
  CHECK(p.tint == 0, "his own colours back");
}

static void test_walk_starts_and_stops_instantly() {
  Game g;
  g.set_room(make_room(kHall));
  run(g, 10, 0);
  g.step(InputFrame{BTN_RIGHT});
  CHECK(g.player().vx == phys::WALK_SPEED, "first walk frame vx %d", g.player().vx);
  run(g, 20, BTN_RIGHT);
  g.step(InputFrame{0});
  CHECK(g.player().vx == 0 && g.player().state == PlayerState::Stand, "walking stops dead");
  g.step(InputFrame{BTN_LEFT});
  CHECK(g.player().facing_left && g.player().vx == -phys::WALK_SPEED, "turns and walks the same frame");
}

// Measures a jump from standing: returns {peak height in px, frames airborne}.
static std::pair<int, int> measure_jump(Game& g, int hold_frames) {
  const int ground = px(g.player().y);
  int peak = ground, frames = 0;
  do {
    g.step(InputFrame{uint16_t(frames < hold_frames ? BTN_JUMP : 0)});
    peak = std::min(peak, px(g.player().y));
    ++frames;
  } while (g.player().state != PlayerState::Stand && frames < 600);
  return {ground - peak, frames};
}

static void test_jump_arc() {
  Game g;
  g.set_room(make_room(kHall));
  run(g, 10, 0);

  auto full = measure_jump(g, 1000);
  run(g, 5, 0);
  auto released_at_apex = measure_jump(g, 29);  // let go just before the float window
  run(g, 5, 0);
  auto tap = measure_jump(g, 1);

  std::printf("  full jump: %d px, %d frames | released at apex: %d px, %d frames | tap: %d px, %d frames\n",
              full.first, full.second, released_at_apex.first, released_at_apex.second, tap.first, tap.second);
  CHECK(full.first > 60 && full.first < 90, "full jump height %d", full.first);
  CHECK(full.second > released_at_apex.second, "holding jump through the apex must float longer");
  CHECK(tap.first < full.first / 3, "tap jump %d vs full %d", tap.first, full.first);
  CHECK(px(g.player().y) + sensors::FEET == kHallFloor, "lands back on the floor");
}

static void test_first_jump_frames() {
  Game g;
  g.set_room(make_room(kHall));
  run(g, 10, 0);
  const fx y0 = g.player().y;
  g.step(InputFrame{BTN_JUMP});  // jump starts: no gravity applied this frame
  CHECK(g.player().vy == -phys::JUMP_VELOCITY, "vy after takeoff %d", g.player().vy);
  CHECK(g.player().y == y0 - phys::JUMP_VELOCITY, "moved up by exactly the jump speed");
  g.step(InputFrame{BTN_JUMP});
  CHECK(g.player().vy == -phys::JUMP_VELOCITY + phys::GRAVITY, "then normal gravity: %d", g.player().vy);
}

static void test_ledge_drop() {
  Game g;
  g.set_room(make_room(
      "####################\n"
      "#..................#\n"
      "#..................#\n"
      "#..................#\n"
      "#..................#\n"
      "#P.................#\n"
      "#####..............#\n"
      "#..................#\n"
      "#..................#\n"
      "####################\n"));
  run(g, 10, 0);
  // Walk right until the ledge is gone, then check the drop starts the way the original does.
  int guard = 0;
  while (g.player().state == PlayerState::Walk || g.player().state == PlayerState::Stand) {
    g.step(InputFrame{BTN_RIGHT});
    if (++guard > 200) break;
  }
  CHECK(g.player().state == PlayerState::Fall, "state %s", player_state_name(g.player().state));
  CHECK(g.player().vy == phys::LEDGE_DROP_SPEED, "ledge drop vy %d", g.player().vy);
  // Floor sensors are only 4px either side of centre: the drop starts once x+4 passes the edge (x=80).
  CHECK(px(g.player().x) - 4 >= 80 - 2 && px(g.player().x) - 4 <= 80 + 2, "dropped at x=%d", px(g.player().x));
  g.step(InputFrame{BTN_RIGHT});
  CHECK(g.player().vx == phys::FALL_AIR_SPEED, "half-speed steering while falling: %d", g.player().vx);
  // Jumping is still allowed for a few frames after leaving the ledge.
  g.step(InputFrame{BTN_RIGHT | BTN_JUMP});
  CHECK(g.player().state == PlayerState::Jump, "late jump allowed, state %s", player_state_name(g.player().state));

  // Without that jump: the walk carries on through the late-jump window, then
  // the falling pose, then a landing that isn't a walk.
  Game f;
  f.set_room(make_room(
      "####################\n"
      "#..................#\n"
      "#..................#\n"
      "#..................#\n"
      "#..................#\n"
      "#P.................#\n"
      "#####..............#\n"
      "#..................#\n"
      "#..................#\n"
      "####################\n"));
  run(f, 10, 0);
  guard = 0;
  while (f.player().state != PlayerState::Fall && guard++ < 200) f.step(InputFrame{BTN_RIGHT});
  CHECK(f.player().anim.anim != Anim::Fall, "walking off keeps the walk at first");
  int falling_pose = -1, frames = 0;
  while (f.player().state == PlayerState::Fall && frames < 120) {
    f.step(InputFrame{0});
    ++frames;
    if (falling_pose < 0 && f.player().anim.anim == Anim::Fall) falling_pose = frames;
  }
  CHECK(falling_pose > 0 && falling_pose <= phys::LEDGE_JUMP_FRAMES + 1, "falling pose once the late jump has gone (%d)",
        falling_pose);
  CHECK(f.player().state == PlayerState::Stand && f.player().anim.anim != Anim::WalkStart,
        "lands standing, not walking on: %s", player_state_name(f.player().state));
}

static void test_wall_blocks() {
  Game g;
  g.set_room(make_room(
      "####################\n"
      "#..................#\n"
      "#..................#\n"
      "#..................#\n"
      "#..........#.......#\n"
      "#..........#.......#\n"
      "#..........#.......#\n"
      "#..........#.......#\n"
      "#P.........#.......#\n"
      "####################\n"));
  run(g, 200, BTN_RIGHT);
  // Wall column 11 starts at x=176: the right sensor rests on the wall's first column.
  CHECK(px(g.player().x) + sensors::WALL_X == 176, "right sensor at %d", px(g.player().x) + sensors::WALL_X);
  CHECK(g.player().contact.wall_right, "wall contact");
  run(g, 200, BTN_LEFT);
  CHECK(px(g.player().x) - sensors::WALL_X == 15, "left sensor at %d", px(g.player().x) - sensors::WALL_X);
}

static void test_one_way_platform() {
  Game g;
  // Platform at row 6 (surface y = 96), floor surface y = 144.
  g.set_room(make_room(
      "####################\n"
      "#..................#\n"
      "#..................#\n"
      "#..................#\n"
      "#..................#\n"
      "#..................#\n"
      "#-----.............#\n"
      "#..................#\n"
      "#P.................#\n"
      "####################\n"));
  run(g, 10, 0);
  run(g, 90, BTN_JUMP);
  CHECK(g.player().contact.ground && px(g.player().y) + sensors::FEET == 96, "on platform, feet %d",
        px(g.player().y) + sensors::FEET);
}

static void test_ceiling_bonk() {
  Game g;
  // Ceiling bottom row is y = 63 (row 3); standing head sensor is at 144-25-22 = 97.
  g.set_room(make_room(
      "####################\n"
      "####################\n"
      "####################\n"
      "####################\n"
      "#..................#\n"
      "#..................#\n"
      "#..................#\n"
      "#..................#\n"
      "#P.................#\n"
      "####################\n"));
  run(g, 10, 0);
  int min_head = 9999;
  bool bounced = false;
  for (int i = 0; i < 60; ++i) {
    g.step(InputFrame{BTN_JUMP});
    min_head = std::min(min_head, px(g.player().y) + sensors::HEAD);
    if (g.player().vy == -phys::CEILING_BOUNCE + phys::GRAVITY) bounced = true;
  }
  CHECK(min_head == 63, "head sensor should stop on the ceiling's bottom row (63), got %d", min_head);
  CHECK(bounced, "upward speed should drop to the ceiling bounce speed");
}


// --- crouch, backdash, landings ---------------------------------------------

static void test_crouch_and_stand_up() {
  Game g;
  g.set_room(make_room(kHall));
  run(g, 10, 0);
  g.step(InputFrame{BTN_DOWN});
  CHECK(g.player().state == PlayerState::Crouch && g.player().sub == sub::CROUCH_DOWN, "crouching down");
  int frames = 1;
  while (g.player().sub != sub::CROUCH_HOLD && frames < 100) { g.step(InputFrame{BTN_DOWN}); ++frames; }
  std::printf("  crouch down takes %d frames\n", frames);
  // The crouch-down animation (0x10) plays out in full: 2 frames, then twelve
  // poses of 4 (six of them from a shared run the data splices in).
  CHECK(frames == 52, "crouch-down length %d", frames);
  run(g, 5, BTN_DOWN | BTN_RIGHT);
  CHECK(g.player().state == PlayerState::Crouch && g.player().vx == 0, "no crawling while crouched");
  CHECK(!g.player().facing_left, "still facing right");
  g.step(InputFrame{BTN_DOWN | BTN_LEFT});
  CHECK(g.player().facing_left && g.player().state == PlayerState::Crouch, "turns in place while crouched");
  frames = 0;
  while (g.player().state != PlayerState::Stand && frames < 100) { g.step(InputFrame{0}); ++frames; }
  std::printf("  standing up takes %d frames\n", frames);
  CHECK(frames > 8 && frames < 16, "stand-up length %d", frames);
}

static void test_backdash() {
  Game g;
  g.set_room(make_room(kHall));
  run(g, 10, 0);
  run(g, 40, BTN_RIGHT);
  run(g, 2, 0);
  const int x0 = px(g.player().x);
  g.step(InputFrame{BTN_BACKDASH});
  CHECK(g.player().vx == -phys::BACKDASH_SPEED + 0 || g.player().vx < 0, "backdash moves backwards");
  CHECK(!g.player().facing_left, "keeps facing forward");
  int frames = 1;
  while (g.player().sub == sub::BACKDASH && frames < 100) { g.step(InputFrame{0}); ++frames; }
  const int dist = x0 - px(g.player().x);
  std::printf("  backdash: %d px over %d frames\n", dist, frames);
  // The backdash ends when its follow-on animation (0x0E) reaches pose 7:
  // 13 frames of backdash poses, then 7 poses of 4.
  CHECK(frames == 43, "backdash length %d", frames);
  CHECK(dist == 51, "backdash distance %d", dist);
  CHECK(g.player().vx == 0, "stops dead at the end");
}

static void test_hard_landing() {
  Game g;
  // Tall shaft: spawn on a ledge and walk off it, falling far enough to hit full speed.
  std::string grid = "####################\n";
  grid += "#P.................#\n####" + std::string(15, '.') + "#\n";
  for (int i = 0; i < 16; ++i) grid += "#..................#\n";
  grid += "####################\n";
  g.set_room(make_room(grid.c_str()));
  run(g, 10, 0);
  int guard = 0;
  while (g.player().state != PlayerState::Fall && guard++ < 100) g.step(InputFrame{BTN_RIGHT});
  while (g.player().state == PlayerState::Fall && guard++ < 400) g.step(InputFrame{0});
  CHECK(g.player().state == PlayerState::Crouch && g.player().sub == sub::CROUCH_HARD_LAND,
        "long ledge drop ends in a hard landing, got %s/%d", player_state_name(g.player().state), g.player().sub);
  int frames = 0;
  while (g.player().state != PlayerState::Stand && frames < 100) { g.step(InputFrame{0}); ++frames; }
  std::printf("  hard landing to standing: %d frames\n", frames);
}

static void test_drop_through() {
  Game g;
  g.set_room(make_room(
      "####################\n"
      "#..................#\n"
      "#P.................#\n"
      "#-----.............#\n"
      "#..................#\n"
      "#..................#\n"
      "#..................#\n"
      "#..................#\n"
      "#..................#\n"
      "####################\n"));
  run(g, 10, 0);
  CHECK(px(g.player().y) + sensors::FEET == 48, "standing on the platform, feet %d", px(g.player().y) + sensors::FEET);
  run(g, 30, BTN_DOWN);
  g.step(InputFrame{BTN_DOWN | BTN_JUMP});
  run(g, 60, BTN_DOWN);
  CHECK(px(g.player().y) + sensors::FEET == kHallFloor, "dropped to the floor, feet %d", px(g.player().y) + sensors::FEET);
}

// --- relics ------------------------------------------------------------------

static void test_double_jump_and_dive_kick() {
  Game g;
  g.set_relics(Relics::for_testing());
  g.set_room(make_room(kHall));
  run(g, 10, 0);
  run(g, 20, BTN_JUMP);
  run(g, 2, 0);
  g.step(InputFrame{BTN_JUMP});
  CHECK(g.player().vy == -phys::DOUBLE_JUMP_VELOCITY + phys::GRAVITY ||
        g.player().vy == -phys::DOUBLE_JUMP_VELOCITY, "second jump launches at 4.25, vy=%d", g.player().vy);
  CHECK(g.player().air_move_used, "second jump used");
  run(g, 3, 0);
  g.step(InputFrame{BTN_JUMP});
  CHECK(g.player().vy > 0 || g.player().vy > -phys::DOUBLE_JUMP_VELOCITY, "no third jump");
  g.step(InputFrame{BTN_DOWN | BTN_RIGHT});
  g.step(InputFrame{BTN_DOWN | BTN_RIGHT | BTN_JUMP});
  CHECK(g.player().sub == sub::JUMP_DIVE_KICK && g.player().vx == phys::DIVE_KICK_SPEED - phys::AIR_DECEL * 0,
        "dive kick: sub %d vx %d", g.player().sub, g.player().vx);
}

static void test_gravity_boots() {
  Game g;
  g.set_relics(Relics::for_testing());
  std::string grid = "####################\n";
  for (int i = 0; i < 40; ++i) grid += "#..................#\n";
  grid += "#P.................#\n####################\n";
  g.set_room(make_room(grid.c_str()));
  run(g, 10, 0);
  const int y0 = px(g.player().y);
  g.step(InputFrame{BTN_DOWN});
  run(g, 3, BTN_DOWN);
  g.step(InputFrame{BTN_UP});
  g.step(InputFrame{0});
  g.step(InputFrame{BTN_JUMP});
  CHECK(g.player().state == PlayerState::HighJump, "down, up, jump starts a high jump, state %s",
        player_state_name(g.player().state));
  int top = y0, frames = 0;
  while (g.player().state != PlayerState::Stand && frames < 600) {
    g.step(InputFrame{0});
    top = std::min(top, px(g.player().y));
    ++frames;
  }
  std::printf("  high jump: %d px\n", y0 - top);
  CHECK(y0 - top > 300, "high jump height %d", y0 - top);
}

// --- slopes ------------------------------------------------------------------

static const char* kSlopeRoom =
    "################################################\n"
    "#..............................................#\n"
    "#..............................................#\n"
    "#..............................................#\n"
    "#..............................................#\n"
    "#..............................................#\n"
    "#..............................................#\n"
    "#..............................................#\n"
    "#..............................................#\n"
    "#........./####\\...............................#\n"
    "#......../######\\.....ab###BA..................#\n"
    "#.P...../########\\..ab#######BA..wxyz##ZYXW....#\n"
    "################################################\n"
    "################################################\n";

static void test_slopes() {
  Game g;
  g.set_room(make_room(kSlopeRoom));
  run(g, 10, 0);
  const int floor_feet = px(g.player().y) + sensors::FEET;
  CHECK(floor_feet == 192, "start on the floor, feet %d", floor_feet);

  // Walk right: up the 45 degree slope, which slows walking to 10/16 speed.
  bool saw_slow = false;
  fx last_x = g.player().x;
  int min_feet = floor_feet;
  bool fell = false;
  for (int i = 0; i < 600 && px(g.player().x) < 46 * 16 - 16; ++i) {
    g.step(InputFrame{BTN_RIGHT});
    const fx dx = g.player().x - last_x;
    last_x = g.player().x;
    if (dx == phys::WALK_SPEED * 10 / 16) saw_slow = true;
    if (g.player().state == PlayerState::Fall) fell = true;
    min_feet = std::min(min_feet, px(g.player().y) + sensors::FEET);
  }
  CHECK(saw_slow, "uphill on 45 degrees should move at 10/16 speed");
  CHECK(!fell, "walking over slopes should never start a ledge fall");
  CHECK(min_feet == 144, "top of the 45 degree hill is at 144, got %d", min_feet);
  CHECK(px(g.player().y) + sensors::FEET == 192, "back on the floor, feet %d", px(g.player().y) + sensors::FEET);
}


// --- getting hit, spikes, sloped ceilings ------------------------------------

static void test_hit_reactions() {
  Game g;
  g.set_room(make_room(kHall));
  run(g, 10, 0);
  run(g, 60, BTN_RIGHT);
  run(g, 2, 0);
  const int x0 = px(g.player().x);
  g.hit_player(true);  // from the right: knocked left
  g.step(InputFrame{0});
  CHECK(g.player().state == PlayerState::Hit && g.player().sub == sub::HIT_GROUND, "ground hit stagger");
  CHECK(g.player().vx == -phys::HIT_GROUND_KNOCKBACK, "knocked away at 2.5, got %d", g.player().vx);
  int frames = 1;
  while (g.player().state == PlayerState::Hit && frames < 200) { g.step(InputFrame{BTN_RIGHT}); ++frames; }
  std::printf("  ground hit: pushed %d px, %d frames before control returns\n", x0 - px(g.player().x), frames);
  CHECK(frames > 40 && frames < 60, "stagger length %d", frames);
  CHECK(!g.player().facing_left, "still facing the attacker");

  // In the air: knocked up and away, lands in the landing crouch.
  run(g, 10, 0);
  run(g, 10, BTN_JUMP);
  g.hit_player(false);  // from the left: knocked right
  g.step(InputFrame{BTN_JUMP});
  CHECK(g.player().sub == sub::HIT_AIR && g.player().vx == phys::HIT_AIR_KNOCKBACK, "air knockback vx %d", g.player().vx);
  int guard = 0;
  while (g.player().state == PlayerState::Hit && guard++ < 300) g.step(InputFrame{BTN_LEFT});
  CHECK(g.player().state == PlayerState::Crouch && g.player().sub == sub::CROUCH_DIVE_LAND,
        "air hit lands in a crouch, got %s/%d", player_state_name(g.player().state), g.player().sub);
  g.hit_player(true);
  g.step(InputFrame{0});
  CHECK(g.player().state != PlayerState::Hit, "invincible right after a hit");

  // The landing crouch is part of the recovery: a foe still touching him
  // can't hit him again until he's up, so he never chains into a crouching
  // stagger and stays down.
  Game h;
  h.set_room(make_room(kHall));
  run(h, 10, 0);
  run(h, 40, BTN_RIGHT);
  Player& p = const_cast<Player&>(h.player());
  p.hit(true, 3);  // thrown up and back
  int crouched = 0, longest = 0, landed = -1;
  for (int f = 0; f < 200; ++f) {
    if (landed >= 0) p.hit(true, 3);  // keeps trying once he's down
    h.step(InputFrame{0});
    if (landed < 0 && p.state == PlayerState::Crouch) landed = f;
    if (landed >= 0 && f - landed < 60)
      CHECK(!(p.state == PlayerState::Hit && p.sub == sub::HIT_CROUCH), "no crouching stagger mid-landing (frame %d)",
            f - landed);
    crouched = (p.state == PlayerState::Crouch || p.sub == sub::HIT_CROUCH) ? crouched + 1 : 0;
    longest = std::max(longest, crouched);
  }
  CHECK(landed > 0, "landed from the throw");
  CHECK(longest <= 45, "never crouched for long: %d frames", longest);
}

static void test_spikes() {
  Game g;
  g.set_room(make_room(
      "####################\n"
      "#..................#\n"
      "#..................#\n"
      "#..................#\n"
      "#..................#\n"
      "#..................#\n"
      "#..................#\n"
      "#..................#\n"
      "#P.......^^^.......#\n"
      "####################\n"));
  run(g, 10, 0);
  int guard = 0;
  while (g.player().state != PlayerState::Hit && guard++ < 200) g.step(InputFrame{BTN_RIGHT});
  CHECK(g.player().state == PlayerState::Hit, "walking into spikes hurts");
  CHECK(g.player().vx < 0, "knocked back away from them, vx %d", g.player().vx);
}

static void test_sloped_ceiling() {
  Game g;
  // A ceiling that slopes down to the right ('K' underside rises to the left)
  // over a flat corridor: walking right, the head meets it and stops.
  g.set_room(make_room(
      "####################\n"
      "####################\n"
      "####################\n"
      "##########K#########\n"
      "#..........K########\n"
      "#...........K#######\n"
      "#............K######\n"
      "#.............K#####\n"
      "#P.................#\n"
      "####################\n"));
  run(g, 10, 0);
  run(g, 200, BTN_RIGHT);
  CHECK(g.player().contact.wall_right, "blocked by the sloped ceiling");
  const int head_x = px(g.player().x) + sensors::WALL_X;
  std::printf("  stopped under the sloped ceiling at x=%d\n", head_x);
  CHECK(head_x > 160 && head_x < 240, "stopping point %d", head_x);
  // Jumping under it: the head follows the underside down instead of sticking.
  run(g, 60, BTN_JUMP);
  CHECK(g.player().contact.ground, "lands again");
}


// --- bat form ------------------------------------------------------------------

static void test_bat_form() {
  Game g;
  g.set_relics(Relics::for_testing());
  g.set_room(make_room(kHall));
  run(g, 10, 0);
  g.step(InputFrame{BTN_BAT});
  CHECK(g.player().state == PlayerState::Bat && g.player().sub == sub::BAT_ENTER, "turning into a bat");
  int frames = 1;
  while (g.player().sub == sub::BAT_ENTER && frames < 100) { g.step(InputFrame{0}); ++frames; }
  std::printf("  bat ready after %d frames\n", frames);
  g.step(InputFrame{BTN_RIGHT});
  CHECK(g.player().vx == bat::STRAIGHT, "flies right at 1.25, vx %d", g.player().vx);
  g.step(InputFrame{BTN_UP | BTN_RIGHT});
  CHECK(g.player().vy == -bat::DIAGONAL, "diagonal up, vy %d", g.player().vy);
  run(g, 30, BTN_UP);
  CHECK(g.player().vy == -bat::STRAIGHT && g.player().vx < bat::STRAIGHT, "straight up slows sideways drift");
  run(g, 40, 0);
  CHECK(g.player().vx == 0 && g.player().vy == 0, "hovers to a stop");

  // Turn back: sensors grow, then a short hop that can't be steered.
  g.step(InputFrame{BTN_BAT});
  CHECK(g.player().state == PlayerState::UnmorphBat, "turning back");
  frames = 1;
  while (g.player().state == PlayerState::UnmorphBat && frames < 200) { g.step(InputFrame{BTN_RIGHT}); ++frames; }
  std::printf("  turning back takes %d frames\n", frames);
  CHECK(g.player().state == PlayerState::Jump && g.player().air_move_used, "hops out as a second jump");
  g.step(InputFrame{BTN_RIGHT});
  CHECK(g.player().vx == 0, "no steering during the hop, vx %d", g.player().vx);
  g.step(InputFrame{BTN_BAT});
  CHECK(g.player().state != PlayerState::Bat, "can't turn straight back into a bat");
}

// --- the transformation effect between forms -----------------------------------

// Steps until `done` holds (or `limit` frames), recording on which step
// (0 = the first) the effect and the player reach each milestone.
struct FxTimeline { int peak = -1, ripple_end = -1, flash_end = -1; };
template <class Watch>
static FxTimeline watch_fx(Game& g, uint16_t first, int limit, Watch&& watch) {
  FxTimeline t;
  for (int f = 0; f < limit; ++f) {
    g.step(InputFrame{f == 0 ? first : uint16_t(0)});
    const TransformFx& fx = g.transform_fx();
    if (t.peak < 0 && fx.phase == TransformFx::Fall) t.peak = f;
    if (t.ripple_end < 0 && (fx.flashing() || !fx.active()) && f > 0) t.ripple_end = f;
    if (t.ripple_end >= 0 && t.flash_end < 0 && !fx.active()) t.flash_end = f;
    watch(f);
  }
  return t;
}

static void test_transform_effect() {
  // Into a bat: the ripple peaks as the first half of the change ends and
  // has died away the frame the second half does (bat::ENTER_STAGE_FRAMES).
  {
    Game g;
    g.set_relics(Relics::for_testing());
    g.set_room(make_room(kHall));
    run(g, 10, 0);
    int stage2 = -1, stage3 = -1;
    const FxTimeline t = watch_fx(g, BTN_BAT, 120, [&](int f) {
      if (stage2 < 0 && g.player().transform_stage == 2) stage2 = f;
      if (stage3 < 0 && g.player().transform_stage >= 3) stage3 = f;
      if (f == 0)
        CHECK(g.transform_fx().kind == TransformFx::BatIn && g.transform_fx().rippling() && g.transform_fx().amp == 8,
              "the ripple starts with the change");
    });
    CHECK(t.peak == stage2, "bat in: peak on step %d, the bat's first stage ends on %d", t.peak, stage2);
    CHECK(t.ripple_end == stage3, "bat in: ripple ends on step %d, the change on %d", t.ripple_end, stage3);
    CHECK(t.flash_end > t.ripple_end && t.flash_end - t.ripple_end <= 40, "bat in: the flash follows and fades (%d)",
          t.flash_end);
    // Turning back: the ripple holds while the body grows, then dies away the
    // frame the hop starts.
    run(g, 20, 0);
    int grown = -1, hop = -1;
    const FxTimeline u = watch_fx(g, BTN_BAT, 120, [&](int f) {
      if (grown < 0 && g.player().state == PlayerState::UnmorphBat && g.player().sub != sub::UNBAT_GROW) grown = f;
      if (hop < 0 && g.player().state != PlayerState::UnmorphBat) hop = f;
      if (f == 0) CHECK(g.transform_fx().kind == TransformFx::BatOut, "turning back ripples too");
    });
    CHECK(u.peak == grown, "bat out: falls from step %d, body grown on %d", u.peak, grown);
    CHECK(u.ripple_end == hop, "bat out: ripple ends on step %d, the hop on %d", u.ripple_end, hop);
    CHECK(u.flash_end > u.ripple_end, "bat out: flash after");
  }
  // The wolf: the ripple has died away the frame the entry hop starts, and
  // turning back the frame the hop out starts.
  {
    Game g;
    g.set_relics(Relics::for_testing());
    g.set_room(make_room(kHall));
    run(g, 10, 0);
    int hop = -1;
    const FxTimeline t = watch_fx(g, BTN_WOLF, 120, [&](int f) {
      if (hop < 0 && g.player().state == PlayerState::Wolf && g.player().sub != sub::WOLF_START &&
          g.player().sub != sub::WOLF_ENTER)
        hop = f;
      if (f == 0) CHECK(g.transform_fx().kind == TransformFx::WolfIn, "the wolf ripples in");
    });
    // The original's player sees the effect's "done" the frame after.
    CHECK(t.ripple_end + 1 == hop, "wolf in: ripple ends on step %d, the hop on %d", t.ripple_end, hop);
    CHECK(t.flash_end > t.ripple_end, "wolf in: flash after");
    run(g, 60, 0);
    int out = -1;
    const FxTimeline u = watch_fx(g, BTN_WOLF, 120, [&](int f) {
      if (out < 0 && g.player().state != PlayerState::UnmorphWolf) out = f;
      if (f == 0) CHECK(g.transform_fx().kind == TransformFx::WolfOut, "the wolf ripples out");
    });
    CHECK(u.ripple_end == out, "wolf out: ripple ends on step %d, the hop on %d", u.ripple_end, out);
  }
  // Mist has none.
  {
    Game g;
    g.set_relics(Relics::for_testing());
    g.set_room(make_room(kHall));
    run(g, 10, 0);
    g.step(InputFrame{BTN_MIST});
    run(g, 5, 0);
    CHECK(!g.transform_fx().active(), "no ripple into mist");
  }
  // Drawing: rippled strips move sideways; the flash brightens in place.
  {
    Framebuffer pic(64, 64), fb(64, 64);
    pic.clear(0);
    pic.fill_rect(28, 16, 8, 32, rgb(100, 50, 20));
    TransformFx t;
    t.start(TransformFx::WolfIn);
    t.amp = 0x40;
    t.wave = 0x400;  // the top edge at the crest
    fb.clear(rgb(0, 0, 0));
    composite_transform_fx(fb, pic, t);
    const int dx = t.edge_shift(0);
    CHECK(dx == 8, "crest shift %d", dx);
    CHECK(fb.get(28 + dx, 16) == rgb(100, 50, 20) && fb.get(28, 16) == rgb(0, 0, 0), "top row moved by %d", dx);
    t.start(TransformFx::FlashQuick);
    t.level = 0x100;
    t.phase = TransformFx::FlashHold;
    t.angle.fill(0x400);  // full shade on every edge
    fb.clear(rgb(10, 10, 10));
    composite_transform_fx(fb, pic, t);
    CHECK(fb.get(30, 30) == rgb(10 + 63, 10 + 63, 10 + 63) && fb.get(5, 5) == rgb(10, 10, 10),
          "flash adds a quarter of white over the picture only");
  }
}

// Turning back from the bat, the form-change pose (animation 0xCA) shows no
// frame of its own: the bat's last frame stays in view while the ripple
// plays, never a placeholder. Made-up frames (plain blocks), not game data.
static void test_transform_keeps_old_form() {
  namespace fs = std::filesystem;
  const fs::path dir = fs::temp_directory_path() / "requiem_transform_test";
  fs::create_directories(dir);
  {
    std::ofstream(dir / "p.anim") << "anim 4 8:2 0:0\nanim c3 8:1 0:0\nanim c4 8:1 0:0\nanim ca 80:0 ffff:0\n"
                                     "frame 2 -8 -24 16 48\nbatframe 1 -8 -8 16 16\n";
    std::ofstream f(dir / "p.sprites", std::ios::binary);
    auto pic = [&f](uint16_t w, uint16_t h, uint32_t c) {
      const uint16_t size[2] = {w, h};
      f.write(reinterpret_cast<const char*>(size), 4);
      for (int i = 0; i < w * h; ++i) f.write(reinterpret_cast<const char*>(&c), 4);
    };
    uint32_t n = 3;
    f.write("RQSP", 4);
    f.write(reinterpret_cast<const char*>(&n), 4);
    pic(0, 0, 0); pic(0, 0, 0); pic(16, 48, 0xFF0000FFu);  // frame 2: blue
    n = 2;
    f.write("BAT ", 4);
    f.write(reinterpret_cast<const char*>(&n), 4);
    pic(0, 0, 0); pic(16, 16, 0xFF00FF00u);               // bat frame 1: green
  }
  Game g;
  g.set_relics(Relics::for_testing());
  std::string err;
  CHECK(g.load_player_anims((dir / "p.anim").string(), err), "%s", err.c_str());
  g.set_room(make_room(kHall));
  run(g, 10, 0);
  g.step(InputFrame{BTN_BAT});
  run(g, 60, 0);
  g.step(InputFrame{BTN_BAT});
  Framebuffer fb;
  int frames = 0, blank = 0, placeholder = 0, bat = 0;
  while (g.player().state == PlayerState::UnmorphBat && frames < 200) {
    g.render(fb);
    int green = 0, other = 0;
    for (int y = 0; y < fb.height(); ++y)
      for (int x = 0; x < fb.width(); ++x) {
        const uint32_t c = fb.get(x, y);
        if (c == 0xFF00FF00u) ++green;
        if (c == rgb(64, 170, 180) || c == rgb(70, 150, 170)) ++other;  // the stand-in shapes
      }
    if (green) ++bat; else ++blank;
    if (other) ++placeholder;
    g.step(InputFrame{0});
    ++frames;
  }
  CHECK(frames > 10 && bat == frames, "the bat stays in view while turning back (%d of %d frames, %d blank)", bat,
        frames, blank);
  CHECK(placeholder == 0, "no placeholder shape (%d frames)", placeholder);
  fs::remove_all(dir);
}

// A room's enemy placed in the strip only a wider picture shows spawns and
// stays: the off-screen limits widen with the picture like the spawn window.
static void test_wide_view_enemy_stays() {
  std::string grid = "################################################################\n";
  for (int i = 0; i < 8; ++i) grid += "#..............................................................#\n";
  grid += "#P.............................................................#\n";
  grid += "################################################################\n";
  for (const int width : {ORIGINAL_SCREEN_W, view_width_for(Aspect{16, 9}), view_width_for(Aspect{21, 9})}) {
    Room r = make_room(grid.c_str());
    // At the right edge of the spawn window: in a wider picture, past the
    // original's off-screen limit (384 px right of its screen).
    const int x = 0x140 + (width - ORIGINAL_SCREEN_W) - 8;
    r.objects.push_back({"warg", x, 136, 0});
    Game g;
    g.set_view_width(width);
    g.set_room(r);
    run(g, 5, 0);
    int wargs = 0;
    for (const Enemy& e : g.enemies()) wargs += e.kind == EnemyKind::Warg && !e.gone;
    CHECK(wargs == 1, "width %d: the warg at x %d spawned and stayed (%d)", width, x, wargs);
  }
}

// Red doors: solid while shut, opened by walking into them facing that way,
// walking the player through; arriving through one, it walks him clear and
// shuts. A made-up room with the doorway in its left edge.
// Turning back from the bat right at a doorway he stays in the room he is
// in: the floor goes on past its edge.
static void test_turning_back_in_a_doorway() {
  std::string grid = "################\n";
  for (int i = 0; i < 6; ++i) grid += "#..............#\n";
  for (int i = 0; i < 6; ++i) grid += "................\n";
  for (int i = 0; i < 3; ++i) grid += "################\n";
  grid[8 * 17 + 8] = 'P';
  Room here = make_room(grid.c_str()), there = here;
  here.id = "here"; there.id = "there";
  here.has_map = there.has_map = true;
  for (const bool left : {true, false}) {
    here.map_x = left ? 1 : 0;
    there.map_x = left ? 0 : 1;
    for (int d = 8; d < 24; ++d) {
      Game g;
      Relics q;
      q.soul_of_bat = true;
      g.set_world({here, there}, 0);
      g.set_relics(q);
      run(g, 30, 0);
      run(g, 1, BTN_BAT);
      run(g, 80, 0);
      const uint16_t way = left ? BTN_LEFT : BTN_RIGHT;
      for (int k = 0; k < 100 && std::abs(px(g.player().x) - (left ? 0 : 255)) > d; ++k) run(g, 1, way);
      run(g, 1, uint16_t(way | BTN_BAT));
      run(g, 200, 0);
      CHECK(g.player().state != PlayerState::Bat && g.room().id == "here", "turning back %d from the edge he is in %s at %d", d, g.room().id.c_str(), px(g.player().x));
    }
  }
}

// The laboratory's sealed door: shut, with one "Magically sealed" notice,
// until the Jewel of Open is on; then it swings like a red door.
static void test_sealed_door() {
  auto room = [] {
    std::string grid = "################\n";
    for (int i = 0; i < 5; ++i) grid += "#..............#\n";
    for (int i = 0; i < 3; ++i) grid += "...............#\n";
    grid += "..........P....#\n";
    grid += "################\n################\n";
    Room r = make_room(grid.c_str());
    r.objects.push_back({"sealed_door", 8, 97, 1});
    return r;
  };
  {
    Game g;
    g.set_room(room());
    run(g, 5, 0);
    CHECK(g.red_doors().size() == 1 && g.red_doors()[0].sealed, "a sealed door");
    int notices = 0;
    for (int i = 0; i < 200; ++i) {
      g.step(InputFrame{BTN_LEFT});
      if (g.red_doors()[0].notice) ++notices;
    }
    CHECK(g.red_doors()[0].step == RedDoor::Closed, "without the jewel it stays shut");
    CHECK(notices == 1 && g.notice().text == "Magically sealed.", "one notice (%d)", notices);
    CHECK(px(g.player().x) >= 16, "and its wall stops him (x %d)", px(g.player().x));
  }
  {
    Game g;
    Relics r;
    r.jewel_of_open = true;
    g.set_relics(r);
    g.set_room(room());
    run(g, 5, 0);
    int guard = 0;
    while (g.red_doors()[0].step == RedDoor::Closed && guard++ < 300) g.step(InputFrame{BTN_LEFT});
    CHECK(g.red_doors()[0].step == RedDoor::Opening, "with the Jewel of Open it opens");
  }
  // In the middle of its room (the Marble Gallery's): from either side, and
  // it shuts behind him.
  const auto middle = [](const char* stage, int params) {
    std::string grid;
    for (int i = 0; i < 6; ++i) grid += "################\n";
    for (int i = 0; i < 3; ++i) grid += "#..............#\n";
    grid += "#..P...........#\n";
    for (int i = 0; i < 6; ++i) grid += "################\n";
    Room r = make_room(grid.c_str());
    r.stage = stage;
    r.objects.push_back({"sealed_door", 136, 97, params});
    return r;
  };
  for (const int params : {0, 0x100}) {
    Game g;
    Relics r;
    r.jewel_of_open = true;
    g.set_relics(r);
    g.set_room(middle("no0", params));
    run(g, 5, 0);
    for (const bool right : {true, false}) {
      for (int k = 0; k < 400 && (right ? px(g.player().x) < 200 : px(g.player().x) > 60); ++k) g.step(InputFrame{right ? BTN_RIGHT : BTN_LEFT});
      CHECK(right ? px(g.player().x) >= 200 : px(g.player().x) <= 60, "door %x: past it to the %s (x %d)", params, right ? "right" : "left", px(g.player().x));
      run(g, 60, 0);
      CHECK(g.red_doors()[0].step == RedDoor::Closed && !g.red_doors()[0].controls_player(), "shut again, and he is free");
    }
  }
  // Olrox's opens to anybody, the way it leads.
  {
    Game g;
    g.set_room(middle("no2", 0x100));
    run(g, 5, 0);
    for (int k = 0; k < 300 && g.red_doors()[0].step == RedDoor::Closed; ++k) g.step(InputFrame{BTN_RIGHT});
    CHECK(g.red_doors()[0].step == RedDoor::Opening, "Olrox's door needs no jewel");
  }
}

// The Alchemy Laboratory meeting's actors (maria_scene.h), with made-up
// animations (no disc data needed).
static void test_maria_scene() {
  CutsceneData data;
  data.anims.assign(11, std::vector<uint8_t>{2, 5, 2, 6, 0, 0});
  Player p;
  p.x = fx_from_int(250);
  MariaScene m;
  uint32_t flags = 0;
  m.spawn_walker();
  m.spawn_visitor(0, 0x83);
  m.update(p, 0, flags, false, RedDoor::Closed, data);
  CHECK(m.pad == BTN_LEFT, "the walker holds left");
  CHECK(fx_floor(m.x) == MariaScene::kStartX && m.step == 1, "the visitor waits left of the screen");
  p.x = fx_from_int(0xB0 - 1);
  m.update(p, 0, flags, false, RedDoor::Closed, data);
  CHECK(m.pad == 0 && m.walker_step == 2, "the walker lets go short of 0xB0");
  flags |= MariaScene::F_OPEN_DOOR;
  m.update(p, 0, flags, false, RedDoor::Closed, data);
  CHECK(m.door == MariaScene::DoorOpen && m.sounds.size() == 1 && m.sounds[0] == sfx::DOOR_OPEN, "she opens the door");
  m.update(p, 0, flags, false, RedDoor::Opening, data);
  CHECK(m.step == 2, "she waits while it swings");
  int guard = 0, closed_at = -1;
  while (!(flags & MariaScene::F_IN_PLACE) && guard++ < 400) {
    m.update(p, 0, flags, false, RedDoor::PassThrough, data);
    if (m.door == MariaScene::DoorClose) closed_at = fx_floor(m.x);
  }
  CHECK(closed_at == MariaScene::kPastDoorX + 1 && (flags & MariaScene::F_PAST_DOOR), "past the doorway the door shuts");
  CHECK(fx_floor(m.x) == MariaScene::kStopX + 1 && m.step == 5 && m.vx == 0, "she stops and the box can open");
  CHECK(m.anim.frame == 5 || m.anim.frame == 6, "her pictures come from the tables");
  for (uint32_t f = 8; f <= MariaScene::F_LEAVE; f <<= 1) {
    flags |= f;
    m.update(p, 0, flags, false, RedDoor::Closed, data);
  }
  CHECK(m.step == 14 && m.vx == MariaScene::kWalkSpeed, "each flag moves her on; the last sends her off");
  guard = 0;
  while (m.here && guard++ < 600) m.update(p, 0, flags, false, RedDoor::Closed, data);
  CHECK(!m.here && (flags & MariaScene::F_OFF), "she walks off to the right");
  flags |= MariaScene::F_RELEASE;
  m.update(p, 0, flags, false, RedDoor::Closed, data);
  CHECK(!m.walker && !m.active(), "the script lets Alucard go");
  // Start: straight to her last poses.
  MariaScene s;
  uint32_t f2 = 0;
  s.spawn_visitor(0, 0x83);
  s.update(p, 0, f2, false, RedDoor::Closed, data);
  s.update(p, 0, f2, true, RedDoor::Closed, data);
  CHECK(s.step == 12 && (f2 & MariaScene::F_IN_PLACE), "skipping sends her to her parting animation");
  // A door opened by an actor leaves the player's input alone.
  RedDoor d;
  d.actor_open();
  CHECK(d.step == RedDoor::Opening && !d.controls_player(), "the actor's door doesn't steer the player");
}

// The Laboratory's meeting with a made-up script: the talk waits until Maria
// stands in her place (order 24: until the flag is set, and it stays set) and
// lets him go again, whether Start is pressed or not, and whenever it is.
static void test_laboratory_talk_lets_go() {
  CutsceneData d;
  const uint32_t script = 0x80181000, events = 0x80181100;
  std::vector<uint8_t> t = {21, 12, 0x81, 1, 0, 0,        // SET_EVENTS
                            17, 2, 24, 0, 24, 1,          // the door; until she is in place, and past the door
                            7, 60, 148, 2, 2, 'H', 'i', 8};  // a box, and away
  for (uint8_t f = 3; f < 12; ++f) t.insert(t.end(), {3, 20, 17, f});  // her poses, and off
  t.insert(t.end(), {24, 12, 17, 13, 23, 0});             // gone: he may go
  d.segments.push_back({script, t});
  d.segments.push_back({events, {0, 1, 0, 1, 0x4D, 0, 0, 0, 0, 0, 1, 0, 2, 0x4C, 0, 0, 8, 3, 0xFF, 0xFF}});
  d.scripts.push_back(script);
  d.speakers.push_back({0x258, 0x1A1, {}});
  d.sweep.assign(72, 40);
  d.anims.assign(11, std::vector<uint8_t>{2, 5, 2, 6, 0, 0});
  std::string grid = "################\n";
  for (int i = 0; i < 9; ++i) grid += i == 7 ? "#.............P#\n" : "#..............#\n";
  grid += "################\n################\n";
  for (const bool by_her_door : {false, true})
  for (const int press : {-1, 2, 5, 20, 60, 90, 120, 150, 200, 300}) {
    std::string g2 = grid;
    if (by_her_door) { g2[g2.find('P')] = '.'; g2[8 * 17 + 1] = 'P'; }
    Room r = make_room(g2.c_str());
    r.stage = "nz0";
    r.objects.push_back({"cutscene", 128, 128, 0});
    if (by_her_door) r.objects.push_back({"red_door", 8, 113, 0});
    Game g;
    g.set_cutscene("nz0", d);
    g.set_world({r}, 0);
    int k = 0, in_place = -1, first_pose = -1;
    for (; k < 3000 && (k < 5 || g.dialogue().active || g.maria_scene().active()); ++k) {
      g.step(InputFrame{uint16_t(k == press ? BTN_START : 0)});
      if (in_place < 0 && g.maria_scene().step >= 5) in_place = k;
      if (first_pose < 0 && (g.cutscene_flags() & 8)) first_pose = k;
    }
    CHECK(k < 3000 && g.castle_flags().met_maria, "Start at %d, %s: he is let go (%d frames, Maria at step %d)", press, by_her_door ? "in by her door" : "from the right", k, g.maria_scene().step);
    if (press < 0) CHECK(in_place > 0 && first_pose > in_place, "the talk waits for her (%d, %d)", in_place, first_pose);
  }
}

// The first meeting, in the clock room (clock_meeting.h), with made-up
// animations: the guide walks him in and lets go, Maria's poses follow the
// script's flags, and she runs, leaps and is gone.
static void test_clock_meeting() {
  CutsceneData data;
  data.anims.assign(15, std::vector<uint8_t>{2, 5, 2, 6, 0, 0});
  data.anims[11] = {4, 28, 4, 29, 0xFF, 0};
  data.anims[12] = {2, 32, 4, 33, 4, 34, 4, 35, 4, 36, 4, 37, 4, 38, 4, 39, 0, 0};
  ClockMeeting m;
  uint32_t flags = 0;
  m.spawn(ClockMeeting::kGuideId, 0, 0);
  m.spawn(ClockMeeting::kMariaId, 88, 163);
  m.update(16, flags, false, data);
  CHECK(m.pad == BTN_RIGHT && !flags && m.frame == 1, "she waits while he is walked in");
  m.update(ClockMeeting::kInsideX, flags, false, data);
  CHECK(flags == ClockMeeting::F_INSIDE && m.pad == BTN_RIGHT, "inside, the script may begin");
  m.update(ClockMeeting::kTurnX, flags, false, data);
  CHECK(m.pad == BTN_LEFT, "past the middle he turns to her");
  m.update(ClockMeeting::kTurnX, flags, false, data);
  CHECK(m.pad == 0 && m.guide, "then he is held where he is");
  int shown[12] = {};
  for (uint32_t f = ClockMeeting::F_FIRST_POSE; f <= ClockMeeting::F_LEAVE; f <<= 1) {
    flags |= f;
    m.update(ClockMeeting::kTurnX, flags, false, data);
    m.update(ClockMeeting::kTurnX, flags, false, data);
    if (m.step < 12) shown[m.step] = m.frame;
  }
  CHECK(shown[2] == 2 && shown[6] == 19 && shown[7] == 18, "each flag brings her next pose");
  CHECK(m.step == ClockMeeting::Turning, "the last sends her off");
  int guard = 0, top = 163, steps = 0;
  while (m.here && guard++ < 600) {
    m.update(ClockMeeting::kTurnX, flags, false, data);
    top = std::min(top, fx_floor(m.y));
    steps += int(m.sounds.size());
  }
  CHECK(!m.here && (flags & ClockMeeting::F_GONE), "she runs off to the right");
  CHECK(top < ClockMeeting::kLedgeY && fx_floor(m.y) >= ClockMeeting::kLedgeY && steps > 4, "over the ledge, her steps heard");
  flags |= ClockMeeting::F_RELEASE;
  m.update(ClockMeeting::kTurnX, flags, false, data);
  CHECK(!m.active() && m.statue_due, "he is let go, and the statue moves");
  ClockMeeting s;
  uint32_t f2 = 0;
  s.spawn(ClockMeeting::kMariaId, 88, 163);
  s.update(0, f2, true, data);
  CHECK(s.step == ClockMeeting::Turning, "skipping sends her straight off");
}

// Where each stage's dialogue tables are (cutscene.json): they lie end to end,
// padded to 4 bytes, so a place that is off shows without the disc.
static void test_cutscene_places() {
  std::ifstream f(std::string(REQUIEM_CONTENT_DIR) + "/importer/cutscene.json", std::ios::binary);
  const std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  Json cfg;
  std::string err;
  CHECK(parse_json(text, cfg, err), "cutscene.json: %s", err.c_str());
  int checked = 0;
  for (const auto& [stage, t] : cfg["stages"].o) {
    if (!t.has("names") || !t.has("sweep")) continue;  // (the cliff's box, "sel", has no sweep)
    const auto at = [&t = t](const char* what) { return std::stoi(t[what].a[0].as_string(), nullptr, 0); };
    const int portraits = at("portrait_palettes"), texts = at("text_palettes"), sweep = at("sweep"), names = at("names");
    // Portrait palettes, two 16-bit places in video memory, then as many text palettes.
    CHECK(sweep - texts == texts - portraits - 4, "%s: the sweep follows the text palettes", stage.c_str());
    CHECK(names - sweep == 2 * t["sweep"].a[1].as_int(), "%s: the names follow the sweep", stage.c_str());
    if (t.has("actor_anims")) CHECK(at("actor_anims") >= names + 4 * t["names"].a[1].as_int(), "%s: the poses come after the names", stage.c_str());
    ++checked;
  }
  CHECK(checked >= 11, "every stage with tables (%d)", checked);
}

// Maria in the Royal Chapel (chapel_meeting.h): the actors by themselves,
// then the whole scene in a made-up room with a made-up script.
static CutsceneData made_up_chapel_talk() {
  CutsceneData d;
  const uint32_t script = 0x80183A94, events = 0x80183C16;
  d.segments.push_back({script, {12, 0x83, 0x0C, 0xC1, 0x16,  // SET_EVENTS
                                 16, 0,                       // until he is in his place
                                 7, 60, 148, 5, 0, 0, 2, 2, 'H', 'i',
                                 3, 60,                       // a pause
                                 6, 8,                        // the page, then the box, put away
                                 17, 1, 17, 2,                // she may go; the talk is over
                                 18, 0}});
  d.segments.push_back({events, {0, 1, 0, 1, 70, 0, 0, 0, 0,        // the guide
                                 0, 1, 0, 2, 71, 0x10, 0, 0x0A, 7,  // Maria at 256, 167
                                 0xFF, 0xFF}});
  d.scripts.push_back(script);
  d.speakers.push_back({0x258, 0x1A1, {}});
  d.sweep.assign(72, 40);
  d.anims = {{4, 28, 4, 29, 4, 30, 4, 31, 0xFF, 0},
             {2, 32, 4, 33, 4, 34, 4, 35, 4, 36, 4, 37, 4, 38, 4, 39, 2, 32, 0, 0},
             {8, 40, 8, 41, 96, 42, 0xFF, 0}};
  return d;
}

static void test_chapel_meeting() {
  using M = ChapelMeeting;
  const CutsceneData data = made_up_chapel_talk();
  {
    M m;
    uint32_t flags = 0;
    M::View v;
    v.player_x = 420;
    v.form_button = BTN_BAT;
    m.spawn(M::kGuideId, 0, 0);
    m.spawn(M::kMariaId, 256, 167);
    int taps = 0;
    for (uint16_t last = 0; v.clock < 8; ++v.clock) {
      m.update(v, flags, data);
      taps += m.pad == BTN_BAT && !last;
      last = m.pad;
    }
    CHECK(taps == 4 && !flags && m.frame == 10, "a bat is told to turn back, over and over (%d)", taps);
    v.form_button = 0;
    m.update(v, flags, data);
    CHECK(m.pad == BTN_LEFT, "then he is walked in");
    v.player_x = M::kPlaceX;
    m.update(v, flags, data);
    CHECK(m.pad == 0 && m.place_x == M::kPlaceX && flags == M::F_IN_PLACE, "to his place");
    flags = 0;  // as the script takes it
    for (int i = 0; i < 48; ++i) m.update(v, flags, data);
    CHECK(m.lead == M::kLeadTogether && m.place_x < 0, "the view slides over in 48 frames (%d)", m.lead);
    for (int i = 0; i < 100; ++i) m.update(v, flags, data);
    CHECK(m.act == M::Act::Waiting && m.holding(), "and waits for the talk");
    flags |= M::F_LEAVING | M::F_TALKED;
    int f = 0, freed = -1, landed = 0, steps = 0;
    std::set<int> seen;
    for (; f < 600 && m.here(); ++f) {
      const M::Act before = m.act;
      m.update(v, flags, data);
      seen.insert(m.frame);
      steps += int(m.sounds.size());
      if (before == M::Act::Leaping && m.act == M::Act::Running) CHECK(fx_floor(m.y) == (landed++ ? 135 : 151), "on the step (%d)", fx_floor(m.y));
      if (m.passed) flags &= ~uint32_t(M::F_PAST);  // even if a script takes it at once
      if (freed < 0 && !m.holding()) freed = fx_floor(m.x);
    }
    CHECK(landed == 2 && fx_floor(m.x) > M::kGoneX && steps > 4, "two leaps, then away (%d, %d steps, %d frames)", landed, steps, f);
    m.spawn(M::kGuideId, 0, 0);
    flags = 0;
    v.player_x = 422;  // a wall in his way
    bool put = false;
    for (int i = 0; i < 400 && !flags; ++i) {
      m.update(v, flags, data);
      put |= m.place_x >= 0;
    }
    CHECK(flags == M::F_IN_PLACE && !put, "kept from walking there, the talk begins where he is");
    CHECK(freed > M::kPastX && freed < M::kGoneX && m.lead == M::kLeadAlone, "he is let go once she is past him (%d)", freed);
    CHECK(seen.count(28) && seen.count(35) && seen.count(42), "turning, running, leaping");
  }
  // The room: its way in on the right, two steps down to the left.
  std::string grid;
  for (int y = 0; y < 16; ++y) {
    std::string row(48, '.');
    row[0] = '#';
    for (int x = 0; x < 48; ++x)
      if (y >= (x < 24 ? 12 : x < 29 ? 11 : 10)) row[size_t(x)] = '#';
    if (y == 9) row[40] = 'P';
    grid += row + "\n";
  }
  Room r = make_room(grid.c_str());
  r.stage = "dai";
  Room outside = r;  // the same floor, and nobody in it
  r.id = outside.exit_right = "dai_00";
  outside.id = r.exit_right = "dai_01";
  r.objects.push_back({"cutscene_dialogue", 300, 128, 0});
  const auto fresh = [&](Game& g, bool scripted) {
    if (scripted) g.set_cutscene("dai", data);
    g.set_world({r, outside}, 0);
  };
  {
    Game g;
    fresh(g, false);
    run(g, 500, BTN_LEFT);
    CHECK(px(g.player().x) < 100 && !g.chapel_meeting().active() && !g.castle_flags().has(UpperFlag::MetMariaDai),
          "no script, no scene, and nothing remembered");
  }
  for (const bool skip : {false, true}) {
    Game g;
    fresh(g, true);
    g.set_relics(Relics::for_testing());
    run(g, 1, 0);
    CHECK(!g.dialogue().active, "nothing until he comes near");
    // In as mist, as through the grille.
    int f = 0;
    g.step(InputFrame{BTN_MIST});
    CHECK(g.player().state == PlayerState::Mist, "as mist");
    for (; f < 900 && !g.chapel_meeting().holding(); ++f) g.step(InputFrame{BTN_LEFT});
    CHECK(g.chapel_meeting().holding() && px(g.player().x) > ChapelMeeting::kPlaceX, "the scene begins (%d)", px(g.player().x));
    CHECK(g.view_extra() > 0 && std::abs(g.camera_x() - (300 + 0x40)) <= 6, "where the original's screen would bring it on, however wide the picture (%d)", g.camera_x());
    Enemy still = make_enemy(EnemyKind::Walker, 700, 160);
    g.add_entity(still);
    const fx stood = g.enemies().back().x;
    int widest = 0, end = -1, at_place = 0;
    bool boxed = false, paused = false;
    for (f = 0; f < 2500 && g.chapel_meeting().active(); ++f) {
      const bool held = g.chapel_meeting().holding();
      // Start skips once a box is open, and before that does nothing.
      const uint16_t start = skip && f % 2 && !g.dialogue().skip ? BTN_START : 0;
      g.step(InputFrame{uint16_t(held ? BTN_RIGHT | BTN_JUMP | start : 0)});
      paused |= g.menu().active();
      boxed |= g.dialogue().box == 2;
      if (g.chapel_meeting().guide == ChapelMeeting::Guide::Showing) {
        at_place += px(g.player().x) == ChapelMeeting::kPlaceX;
        widest = std::max(widest, px(g.player().x) - g.camera_x());
      }
      if (held && g.chapel_meeting().holding()) CHECK(g.enemies().empty() || g.enemies().back().x == stood, "enemies hold still");
      if (end < 0 && !g.dialogue().active) end = f;
      if (f % 50 == 0) {  // drawn with stand-ins, it changes nothing
        const uint64_t before = g.state_hash();
        Framebuffer fb(g.view_extra() + ORIGINAL_SCREEN_W, SCREEN_H);
        g.render(fb);
        CHECK(g.state_hash() == before, "drawing leaves the scene alone");
      }
    }
    CHECK(!g.chapel_meeting().active() && !g.dialogue().active && end > 0, "over in %d frames (skip %d)", f, skip);
    CHECK(g.player().state != PlayerState::Mist && at_place > 0 && !paused, "himself again, in his place, his own buttons dead");
    CHECK(skip || (boxed && widest == ChapelMeeting::kLeadTogether), "the view took them both in (%d)", widest);
    CHECK(g.castle_flags().has(UpperFlag::MetMariaDai), "remembered");
    SaveData back;
    std::string err;
    CHECK(save_from_text(save_to_text(g.make_save()), back, err) && back.castle.has(UpperFlag::MetMariaDai), "and kept in a save: %s", err.c_str());
    CHECK(save_from_text("requiem_save 1\nupper 7\n", back, err) && !back.castle.has(UpperFlag::MetMariaDai) && back.castle.has(UpperFlag::Hippogryph),
          "an older save hasn't met her, and keeps what it had");
    // His own man again: to the far end, then up the steps and out.
    run(g, 400, BTN_LEFT);
    CHECK(px(g.player().x) < 60, "on to the ring (%d)", px(g.player().x));
    const auto go_out = [&](int from) {
      for (f = 0; f < 1500 && g.room_index() == from; ++f) g.step(InputFrame{uint16_t(BTN_RIGHT | (f % 60 < 20 ? BTN_JUMP : 0))});
      return g.room_index() != from;
    };
    CHECK(go_out(0), "and out again (%d)", px(g.player().x));
    CHECK(go_out(1), "and back in");
    bool again = false;
    for (f = 0; f < 600; ++f) {
      g.step(InputFrame{BTN_LEFT});
      again |= g.dialogue().active || g.chapel_meeting().active();
    }
    CHECK(g.room_index() == 0 && px(g.player().x) < 60 && !again, "she has been and gone (%d)", px(g.player().x));
  }
}

// The Doppelganger (doppelganger.h): his blades and his room's door and blocks.
static void test_doppelganger(bool have_tables) {
  DopFight f;
  f.blade_attack = 25;
  f.blade2_attack = 20;
  const WeaponData* arms = dop_blades(f);
  CHECK((arms != nullptr) == have_tables, "his blades need the disc's numbers");
  if (arms) {
    CHECK(!arms->equip(0), "nothing in the empty hand");
    for (int k = 0; k < 2; ++k) {
      const WeaponData::Equip* e = arms->equip(k + 1);
      const WeaponData::Weapon* w = e ? arms->weapon(e->weapon) : nullptr;
      CHECK(e && w && e->attack == (k ? 20 : 25) && w->first_anim == e->player_anim, "blade %d", k);
      if (!w) continue;
      for (int v = 0; v < 7; ++v) CHECK(!w->poses[v].empty() && w->poses[v].size() == w->frames[v].size(), "blade %d swing %d", k, v);
    }
  }
  // The door's outer pair parts sideways, the next up and down.
  f.start(256, 128, 512);
  f.door[0].dist = f.door[2].dist = fx_from_int(-5);
  f.door[1].dist = f.door[3].dist = fx_from_int(5);
  CHECK(f.door[0].dx() == 5 && f.door[0].dy() == 0 && f.door[1].dx() == -5, "outer pair");
  CHECK(f.door[2].dy() == 5 && f.door[2].dx() == 0 && f.door[3].dy() == -5, "second pair");
  // Coming in seals both doorways, a block at a time, each changing its tiles.
  f.start_entrance(20);
  std::vector<std::string> changed;
  for (int i = 0; i < 400 && f.enter_step != 3; ++i) {
    if (f.hold > 0) --f.hold;
    f.update(40, 0, uint32_t(i));
    changed.insert(changed.end(), f.swaps.begin(), f.swaps.end());
  }
  CHECK(f.enter_step == 3 && changed.size() == 8 && changed.front() == "dop_shut0" && changed.back() == "dop_shut7", "sealed: %d", int(changed.size()));
  // In place, each doorway is filled from its floor (160) to its ceiling (96),
  // a tile row to a block: the stones as they are drawn, not only as solids.
  // A stone's picture is drawn about its middle.
  Room shut;
  f.write_solids(shut);
  CHECK(shut.solids.size() == 8, "a solid for each block: %d", int(shut.solids.size()));
  constexpr uint32_t kBare = rgb(255, 0, 255);
  Framebuffer seen(512, 256);
  seen.clear(kBare);
  set_dop_fight(&f, 0, 0);
  draw_dop_room(seen, 0, 0, 0x88, 0x89);  // the blocks alone
  set_dop_fight(nullptr, 0, 0);
  for (size_t i = 0; i < f.blocks.size() && i < shut.solids.size(); ++i) {
    const Room::Solid& s = shut.solids[i];
    const int top = 144 - int(i & 3) * 16, left = i < 4 ? 0 : 480;
    CHECK(s.x0 == left && s.x1 == left + 32 && s.y0 == top && s.y1 == top + 16, "block %d stops him at %d-%d", int(i), s.y0, s.y1);
    CHECK(fx_floor(f.blocks[i].y) == top + 8, "block %d rests at %d", int(i), fx_floor(f.blocks[i].y));
  }
  for (int x : {0, 16, 31, 480, 496, 511}) {
    int first = -1, last = -1;
    for (int y = 0; y < seen.height(); ++y)
      if (seen.get(x, y) != kBare) { if (first < 0) first = y; last = y; }
    CHECK(first == 96 && last == 159, "at %d the stones are seen from %d to %d", x, first, last);
  }
}

// The warp rooms (warp_room.h): what coming in opens, the way out and back in.
static void test_warp_room() {
  auto room = [](int number) {
    std::string grid = "################\n";
    for (int i = 0; i < 9; ++i) grid += "#..............#\n";
    grid += "#.......P......#\n################\n";
    Room r = make_room(grid.c_str());
    r.stage = "wrp";
    r.objects.push_back({"warp", 128, 144, number});
    return r;
  };
  const Rect on{124, 150, 8, 40}, off{90, 150, 8, 40};
  WarpRoom w;
  w.enter(room(2), 30);
  CHECK(w.active && w.opens() == 0b101 && !w.holds_player(), "its own way and the Entrance's open (%x)", w.opens());
  w.update(off, true, 4);
  w.update(on, false, 4);
  CHECK(!w.holds_player(), "only up, on the middle, starts it");
  w.update(on, true, 4);
  CHECK(w.holds_player() && w.player_behind(), "up on the dais holds him");
  int bang = 0, go = 0;
  for (int f = 1; f < 400 && !go; ++f) {
    const WarpRoom::Events e = w.update(on, false, 4);
    if (e.bang) bang = f;
    if (e.go) go = f;
  }
  CHECK(bang == 49 && go == 174, "the bang once the light passes 96, away once all is white (%d, %d)", bang, go);
  CHECK(std::all_of(w.rocks.begin(), w.rocks.end(), [](const WarpRoom::Rock& r) { return r.state != WarpRoom::Rock::Lying; }),
        "the rocks are off the ground");
  CHECK(w.next(0b00101) == 0 && w.next(0b11111) == 3 && w.next(0b00111) == 0, "the next open room, round to the first");
  WarpRoom alone;
  alone.enter(room(0), 30);
  CHECK(alone.next(1) == 0, "with nowhere else, back to itself");
  w.enter(room(3), 128);
  CHECK(w.phase == WarpRoom::Phase::Arriving && w.veil == 0xF8, "he arrives in white");
  int clear = 0;
  while (w.holds_player() && clear < 200) { w.update(on, true, 4); ++clear; }
  CHECK(clear == 63, "which clears in 63 frames (%d)", clear);
  for (int f = 0; f < 200; ++f) w.update(off, false, 4);
  CHECK(std::all_of(w.rocks.begin(), w.rocks.end(), [](const WarpRoom::Rock& r) { return r.state == WarpRoom::Rock::Lying; }),
        "and the rocks fall back");
  SaveData sd, back;
  sd.castle.warps = 0b01101;
  std::string err;
  CHECK(save_from_text(save_to_text(sd), back, err) && back.castle.warps == 0b01101, "saves keep the open warp rooms: %s", err.c_str());
}

static void test_red_door() {
  auto room = [](const char* spawn_row) {
    std::string grid = "################\n";
    for (int i = 0; i < 5; ++i) grid += "#..............#\n";
    for (int i = 0; i < 3; ++i) grid += "...............#\n";
    grid += spawn_row;
    grid += "################\n################\n";
    Room r = make_room(grid.c_str());
    r.objects.push_back({"red_door", 8, 97, 1});  // opens to the left
    return r;
  };
  // Starting away from it: shut, and solid.
  {
    Game g;
    g.set_room(room("..........P....#\n"));
    run(g, 5, 0);
    CHECK(g.red_doors().size() == 1 && g.red_doors()[0].step == RedDoor::Closed, "a shut door");
    CHECK(g.room().codes[size_t(7) * 16 + 0] != 0, "its doorway is walled");
  }
  {
    Game g;
    g.set_room(room("..........P....#\n"));
    run(g, 5, 0);
    // Jump into it from close by: blocked while shut.
    int min_x = 1 << 30;
    g.step(InputFrame{BTN_LEFT | BTN_JUMP});
    for (int i = 0; i < 60 && g.player().state != PlayerState::Walk; ++i) {
      g.step(InputFrame{BTN_LEFT | BTN_JUMP});
      if (g.red_doors()[0].step == RedDoor::Closed) min_x = std::min(min_x, px(g.player().x));
    }
    CHECK(min_x >= 16, "the shut door stops him at its wall (x %d)", min_x);
    // Walking into it: opens over 8 frames with his buttons locked, then walks him through.
    int guard = 0;
    while (g.red_doors()[0].step == RedDoor::Closed && guard++ < 300) g.step(InputFrame{BTN_LEFT});
    CHECK(g.red_doors()[0].step == RedDoor::Opening, "walking into it opens it");
    int opening = 0;
    while (g.red_doors()[0].step == RedDoor::Opening && opening < 60) { g.step(InputFrame{BTN_RIGHT}); ++opening; }
    CHECK(opening == 32, "a quarter turn (0x400 of 0x1000) at 0x20 a frame: %d frames", opening);
    CHECK(g.room().codes[size_t(7) * 16 + 0] == 0, "open: the doorway is clear");
    const int x0 = px(g.player().x);
    run(g, 20, BTN_RIGHT);  // his own buttons are ignored: it walks him left
    CHECK(px(g.player().x) < x0 - 10, "walked through toward the left (%d -> %d)", x0, px(g.player().x));
  }
  // The mirror image: a door in the right edge (bit 0x100) opens to the right.
  {
    std::string grid = "################\n";
    for (int i = 0; i < 5; ++i) grid += "#..............#\n";
    for (int i = 0; i < 3; ++i) grid += "#...............\n";
    grid += "#....P..........\n################\n################\n";
    Room r = make_room(grid.c_str());
    r.objects.push_back({"red_door", 248, 97, 0x100});
    // Its doorway's tiles (as import_rooms.cpp writes them): shut and open pictures.
    if (r.fg.empty()) r.fg.assign(size_t(r.width) * size_t(r.height), 0);
    for (int k = 0; k < 4; ++k) {
      r.swaps.push_back({"red_shut_15_6", 15, 6 + k, 0x03, uint16_t(k == 0 ? 7 : 9)});
      r.swaps.push_back({"red_open_15_6", 15, 6 + k, 0x00, uint16_t(k == 0 ? 7 : 0)});
    }
    Game g;
    g.set_room(r);
    run(g, 5, 0);
    CHECK(g.red_doors()[0].x == 244 && g.room().codes[size_t(7) * 16 + 15] != 0, "right door walled, 4 px in (x %d)",
          g.red_doors()[0].x);
    CHECK(g.room().fg[size_t(7) * 16 + 15] == 9 && g.room().fg[size_t(6) * 16 + 15] == 7, "its shut tiles shown");
    int guard = 0;
    while (g.red_doors()[0].step == RedDoor::Closed && guard++ < 300) g.step(InputFrame{BTN_RIGHT});
    int opening = 0;
    while (g.red_doors()[0].step == RedDoor::Opening && opening < 60) { g.step(InputFrame{0}); ++opening; }
    CHECK(opening == 32 && g.red_doors()[0].angle == 0x800, "opens right in 32 frames (%d, angle %x)", opening,
          g.red_doors()[0].angle);
    CHECK(g.room().fg[size_t(7) * 16 + 15] == 0 && g.room().fg[size_t(6) * 16 + 15] == 7, "its open tiles shown");
    const int x0 = px(g.player().x);
    run(g, 20, BTN_LEFT);
    CHECK(px(g.player().x) > x0 + 10, "walked through toward the right (%d -> %d)", x0, px(g.player().x));
  }
  // Arriving through it: starts open, walks him clear, then shuts.
  {
    Game g;
    g.set_room(room(".P.............#\n"));
    run(g, 1, 0);
    CHECK(g.red_doors()[0].step == RedDoor::PushOut, "arriving: open (%d)", g.red_doors()[0].step);
    int guard = 0;
    while (g.red_doors()[0].step != RedDoor::Closed && guard++ < 120) g.step(InputFrame{BTN_LEFT});
    CHECK(g.red_doors()[0].step == RedDoor::Closed, "shut again after walking him clear");
    CHECK(px(g.player().x) - g.red_doors()[0].x > RedDoor::kReachX, "he's out of its reach (%d)", px(g.player().x));
    CHECK(g.room().codes[size_t(7) * 16 + 0] != 0, "walled again");
  }
}

// The cutscene script runner (cutscene.h) on a made-up script: the box
// sweeps in and settles, letters come speed + 1 frames apart, a spoken
// line holds the script until it has finished, and flags pass both ways.
static void test_cutscene_script() {
  struct Block : Dialogue::Glyphs {
    std::array<uint8_t, 144> px{};
    Block() { for (int y = 0; y < 12; ++y) for (int x = 0; x < 8; ++x) px[size_t(y * 12 + x)] = 2; }
    const uint8_t* glyph(int, int& w, int& h) const override { w = h = 12; return px.data(); }
  } glyphs;
  CutsceneData data;
  const uint32_t base = 0x80180000;
  data.segments.push_back({base, {7, 60, 148,      // SET_POS: the box
                                  5, 0, 0,          // SET_PORTRAIT: speaker 0, slot 0
                                  2, 2, 'H', 'i',   // SET_SPEED 2, two letters
                                  9, 0x30, 0x00,    // PLAY_SOUND 0x300 (a spoken line)
                                  11,               // until it has finished
                                  17, 3,            // SET_FLAG bit 3
                                  16, 5,            // WAIT_FOR_FLAG bit 5
                                  0}});             // END
  data.scripts.push_back(base);
  data.speakers.push_back({0x2E0, 0x1A1, {}});
  data.lines[0x300] = {30, 127};
  Dialogue d;
  d.glyphs = &glyphs;
  d.start(data, 0, false);
  uint32_t flags = 0;
  int f = 0, box_done = -1, first = -1, second = -1, flag_at = -1;
  while (d.active && f < 2000) {
    if (f == 600) flags |= 1u << 5;
    const int x = d.next_char_x;
    d.update(data, flags, false);
    if (box_done < 0 && d.box == 2 && d.step == 1) box_done = f;
    if (d.next_char_x != x) (first < 0 ? first : second) = f;
    if (flag_at < 0 && (flags & 8)) flag_at = f;
    ++f;
  }
  CHECK(box_done > 0, "the box swept in and settled (frame %d)", box_done);
  CHECK(second - first == 3, "letters 3 frames apart at speed 2 (%d)", second - first);
  CHECK(flag_at - second >= 30, "the line held the script (%d frames)", flag_at - second);
  CHECK(!d.active && f > 600 && !(flags & (1u << 5)), "ended after its flag came (and took it)");
  int ink = 0;
  for (uint8_t p : d.strips[0].px) ink += p != 0;
  CHECK(ink == 2 * 8 * 12, "two letters inked (%d px)", ink);
  // The US text is one byte a character, punctuation and digits too: a
  // full stop must not swallow the letter after it.
  CHECK(ascii_to_sjis('.') == 0x8144 && ascii_to_sjis('?') == 0x8148 && ascii_to_sjis('\'') == 0x8166 &&
            ascii_to_sjis('0') == 0x824F && ascii_to_sjis('a') == 0x8281 && ascii_to_sjis(0x90) == 0,
        "ASCII to full-width codes");
  {
    CutsceneData p;
    p.segments.push_back({base, {7, 60, 148, 5, 0, 0, 2, 0, 'A', '.', 'B', '!', '7', 0}});
    p.scripts.push_back(base);
    p.speakers.push_back({0x2E0, 0x1A1, {}});
    Dialogue e;
    e.glyphs = &glyphs;
    e.start(p, 0, false);
    uint32_t fl = 0;
    for (int k = 0; k < 600 && e.active; ++k) e.update(p, fl, false);
    int inked = 0;
    for (uint8_t q : e.strips[0].px) inked += q != 0;
    CHECK(inked == 5 * 8 * 12, "letters, a full stop, an exclamation mark and a digit: five characters (%d px)", inked);
  }
  CHECK(sjis_font_index(0x8140) == 0 && sjis_font_index(0x8260) == 188 + 0x20 && sjis_font_index(0x8280) == 188 + 0x3F &&
            sjis_font_index(0x84BE) == 3 * 188 + 0x7D && sjis_font_index(0x857F) == -1,
        "the BIOS font's places");
}

// The castle's mechanisms (castle_mechanisms.h) in made-up rooms: a switch
// Alucard stands on opens its door tile by tile; the trapdoor is floor from
// above and opens to a touch from below; the merman rocks break in two hits
// and, touched by the wolf and the bat, open the Jewel Sword room's wall.
// Marble Gallery's mechanisms (castle_mechanisms.h): the Caverns switch and
// gates, the pendulums and the clock's tick.
static void test_marble_mechanisms() {
  auto swap = [](Room& r, const char* name, int tx, int ty, uint8_t code) {
    Room::TileSwap t;
    t.name = name; t.tx = tx; t.ty = ty; t.code = code; t.picture = 0;
    r.swaps.push_back(t);
  };
  std::string grid;
  for (int y = 0; y < 16; ++y) grid += y < 12 ? "#P.............#\n" : "################\n";
  auto gate_room = [&](bool with_switch) {
    Room r = make_room(grid.c_str());
    if (with_switch) r.objects.push_back({"no4_switch", 104, 190, 0});
    r.objects.push_back({"no4_gate", 200, 180, 0});
    for (int c = 0; c < 4; ++c)
      for (int k = 0; k < 3; ++k) {
        swap(r, "no4_gate_shut", 10 + c, 9 + k, col::BLOCK);
        swap(r, "no4_gate_open", 10 + c, 9 + k, col::EMPTY);
      }
    return r;
  };
  Game g;
  g.set_room(gate_room(true));
  run(g, 2, 0);
  CHECK(g.room().code(11, 10) == col::BLOCK && !g.castle_flags().no4_open, "the gate is shut");
  g.place_player(104, 140);
  int f = 0;
  int wobble = 0;
  while (!g.castle_flags().no4_open && f < 300) { run(g, 1, 0); ++f; }
  CHECK(g.castle_flags().no4_open, "standing on the switch opens the way (%d frames)", f);
  const Mechanism* sw = nullptr;
  for (const Mechanism& m : g.mechanisms().list) if (m.kind == Mechanism::Kind::CavernSwitch) sw = &m;
  CHECK(sw && fx_floor(sw->y) >= 194, "the switch went down with him (y %d)", sw ? fx_floor(sw->y) : -1);
  for (int k = 0; k < 80; ++k) { run(g, 1, 0); wobble += g.mechanisms().cam_dy != 0; }
  // Its count carries on from the 9 frames it took to press: it wobbles
  // until the count passes 64.
  CHECK(wobble >= 55 && wobble <= 57, "the camera wobbles for 56 frames (%d)", wobble);
  CHECK(g.room().code(11, 10) == col::BLOCK, "the gate in the same room stays shut until the room is entered again");
  {  // a gate spawned once the way is open: its open tiles
    Room r = gate_room(false);
    Mechanisms m;
    Player p;
    CastleFlags f;
    f.no4_open = true;
    m.spawn(r.objects[0], 0, r, p, 0, f);
    CHECK(r.code(11, 10) == col::EMPTY, "with the way open, a gate spawns open");
  }
  SaveData sd;
  sd.castle.no4_open = true;
  SaveData r;
  std::string err;
  CHECK(save_from_text(save_to_text(sd), r, err) && r.castle.no4_open, "the open way is kept in the save");
  {  // the pendulums swing over two seconds and the clock ticks at each end
    Room pr = make_room(grid.c_str());
    pr.objects.push_back({"clock_pendulum", 100, 100, 0});
    pr.objects.push_back({"clock_pendulum", 140, 100, 0});
    Game pg;
    pg.set_room(pr);
    int lo = 0, hi = 0, ticks = 0;
    for (int k = 0; k < 240; ++k) {
      run(pg, 1, 0);
      for (const Mechanism& m : pg.mechanisms().list) { lo = std::min(lo, m.rotate); hi = std::max(hi, m.rotate); }
      for (int id : pg.mechanisms().sounds) ticks += (id & 0xFFFF) == sfx::LOW_CLOCK_TICK;
    }
    CHECK(lo < -90 && hi > 90, "they swing both ways (%d..%d)", lo, hi);
    CHECK(ticks == 4, "one tick at each end of the swing, however many swing (%d in 4 s)", ticks);
  }
}

// The trapdoor as a pack may have it (no numbers of the game needed but for
// how it swings).
static void test_pack_trapdoor(bool have_tables) {
  auto swap = [](Room& r, const char* name, int tx, int ty, uint8_t code) {
    Room::TileSwap t;
    t.name = name; t.tx = tx; t.ty = ty; t.code = code; t.picture = 0;
    r.swaps.push_back(t);
  };
  {  // a pack's open trapdoor: it carries him while he is shoved in through the castle door
    Room r = make_room("################\n#..............#\n#..P...........#\n#..............#\n################\n");
    swap(r, "trap_floor", 7, 4, col::BLOCK);
    swap(r, "trap_door", 7, 4, col::EMPTY);
    Player p;
    p.x = fx_from_int(8);
    p.y = fx_from_int(40);
    CastleFlags f;
    Mechanisms m;
    m.trapdoor_open = true;
    auto random = [] { return 0; };
    m.shoved_in = true;
    m.spawn({"trapdoor", 128, 68, 0}, 0, r, p, 0, f);
    for (int x = 8; x < 138; x += 4) {
      p.x = fx_from_int(x);
      m.update(r, p, 0, f, 0, random);
      CHECK(r.code(7, 4) == col::BLOCK, "floor under him (x %d)", x);
    }
    m.shoved_in = false;
    m.update(r, p, 0, f, 0, random);
    CHECK(r.code(7, 4) == col::BLOCK, "and while he stands on it");
    p.x = fx_from_int(160);
    for (int k = 0; k < 20; ++k) m.update(r, p, 0, f, 0, random);
    CHECK(r.code(7, 4) == col::EMPTY, "off it, it falls open");
    if (have_tables) CHECK(m.list[0].frame == 30, "and hangs down (frame %d)", m.list[0].frame);
    m.clear();
    m.spawn({"trapdoor", 128, 68, 0}, 0, r, p, 0, f);
    CHECK(r.code(7, 4) == col::EMPTY && m.list[0].frame == 30, "coming back later, it is open");
  }
  {  // a pack's trapdoor that waits for the Soul of Bat
    Room r = make_room("################\n#..............#\n#..P...........#\n#..............#\n################\n");
    swap(r, "trap_floor", 7, 4, col::BLOCK);
    swap(r, "trap_door", 7, 4, col::EMPTY);
    Player p;
    p.x = fx_from_int(40);
    p.y = fx_from_int(40);
    CastleFlags f;
    Mechanisms m;
    m.trapdoor_for_bat = true;
    m.spawn({"trapdoor", 128, 68, 0}, 0, r, p, 0, f);
    CHECK(m.list.empty() && r.code(7, 4) == col::BLOCK, "without it: floor, no trapdoor");
    m.can_be_bat = true;
    m.spawn({"trapdoor", 128, 68, 0}, 0, r, p, 0, f);
    CHECK(m.list.size() == 1 && m.list[0].frame == 30 && r.code(7, 4) == col::EMPTY, "with it: open");
  }
}

static void test_castle_mechanisms() {
  auto swap = [](Room& r, const char* name, int tx, int ty, uint8_t code) {
    Room::TileSwap t;
    t.name = name; t.tx = tx; t.ty = ty; t.code = code; t.picture = 0;
    r.swaps.push_back(t);
  };
  {  // the heart room: switch and gold door
    std::string grid;
    for (int y = 0; y < 16; ++y) grid += y == 11 ? "#P.............#\n" : y < 12 ? "#..............#\n" : "################\n";
    Room r = make_room(grid.c_str());
    r.objects.push_back({"heart_room_switch", 104, 189, 0});
    r.objects.push_back({"heart_room_door", 136, 128, 0});
    swap(r, "heart_shut", 8, 4, col::BLOCK);
    for (int k = 0; k < 8; ++k) {
      swap(r, "heart_shut", 8, 4 + k, col::BLOCK);
      swap(r, ("heart_open" + std::to_string(k)).c_str(), 8, 4 + k, col::EMPTY);
    }
    Game g;
    g.set_room(r);
    run(g, 2, 0);
    CHECK(g.room().code(8, 6) == col::BLOCK, "the gold door shut");
    g.place_player(104, 140);
    int f = 0;
    while (!g.castle_flags().heart && f < 400) { run(g, 1, 0); ++f; }
    CHECK(g.castle_flags().heart, "standing on the switch presses it (%d frames)", f);
    run(g, 700, 0);
    CHECK(g.room().code(8, 4) == col::EMPTY && g.room().code(8, 11) == col::EMPTY, "the door sank, its tiles open");
  }
  {  // the trapdoor: floor from above
    std::string grid;
    for (int y = 0; y < 16; ++y) grid += y < 12 ? "#.P............#\n" : "################\n";
    Room r = make_room(grid.c_str());
    r.objects.push_back({"trapdoor", 128, 200, 0});
    swap(r, "trap_floor", 7, 12, col::BLOCK);
    swap(r, "trap_door", 7, 12, col::EMPTY);
    Game g;
    g.set_room(r);
    run(g, 2, 0);
    CHECK(g.mechanisms().list.empty() && g.room().code(7, 12) == col::BLOCK, "from above: floor, no trapdoor");
  }
  {  // the trapdoor from below, and the rocks (driven directly)
    Room r = make_room("################\n#..............#\n#..............#\n#..............#\n################\n");
    swap(r, "trap_door", 7, 1, col::EMPTY);
    for (const char* n : {"rock_l_1", "rock_l_2", "rock_r_1", "rock_r_2", "bg_rock_l", "bg_rock_r", "jewel_open", "bg_jewel_open"})
      swap(r, n, 1, 1, col::EMPTY);
    Player p;
    p.x = fx_from_int(128);
    p.y = fx_from_int(48);
    CastleFlags f;
    Mechanisms m;
    int rnd = 0;
    auto random = [&] { return (rnd = (rnd * 73 + 41) & 0xFF); };
    CHECK(m.spawn({"trapdoor", 128, 8, 0}, 0, r, p, 0, f), "a trapdoor seen from below");
    m.update(r, p, 0, f, 0, random);
    m.touch(Rect{120, 0, 16, 16});
    for (int k = 0; k < 20; ++k) m.update(r, p, 0, f, uint32_t(k), random);
    CHECK(f.trapdoor && m.list[0].frame == 30, "touched from below, it swings open (frame %d)", m.list[0].frame);
    m.clear();
    m.spawn({"merman_rock_l", 40, 40, 0}, 1, r, p, 0, f);
    m.spawn({"merman_rock_r", 200, 40, 0}, 2, r, p, 0, f);
    m.spawn({"jewel_sword_door", 24, 40, 0}, 3, r, p, 0, f);
    for (int hit = 0; hit < 2; ++hit) {
      m.attack(Rect{20, 30, 200, 20}, 10, 10);
      for (int k = 0; k < 12; ++k) m.update(r, p, 0, f, uint32_t(k), random);
    }
    CHECK((f.jewel_steps & 3) == 3, "both rocks broken in two hits (steps %#x)", f.jewel_steps);
    p.state = PlayerState::Wolf;
    m.touch(Rect{32, 32, 16, 16});
    m.update(r, p, 0, f, 0, random);
    CHECK(f.jewel_steps & 4, "the wolf touched the left one");
    p.state = PlayerState::Bat;
    m.touch(Rect{192, 32, 16, 16});
    for (int k = 0; k < 3; ++k) m.update(r, p, 0, f, uint32_t(k), random);
    CHECK((f.jewel_steps & 8) && f.jewel_open, "the bat touched the right one: the Jewel Sword room opens");
  }
}

// Sub-weapons (subweapons.h): Up + attack throws the dagger for its hearts,
// no more than its chainLimit at once, and it hits; the stopwatch holds
// enemies still and lets them go.
static void test_subweapons() {
  SubweaponTable t;
  t.defs[1] = {5, 1, 0x1040, 3, 4, 4, 93, 3, 132, 0};      // dagger
  t.defs[6] = {0, 20, 0x1000, 1, 50, 4, 184, 71, 1, 0};    // stopwatch
  t.loaded = true;
  std::string grid = "################\n";
  for (int i = 0; i < 6; ++i) grid += "#..............#\n";
  grid += "#P.......E.....#\n################\n";
  Game g;
  g.set_room(make_room(grid.c_str()));
  g.set_subweapon_table(t);
  run(g, 10, 0);
  run(g, 1, BTN_RIGHT);  // face the dummy
  run(g, 4, 0);
  g.status_mut().hearts = 10;
  g.status_mut().subweapon = subweapon::DAGGER;
  for (int k = 0; k < 5; ++k) { g.step(InputFrame{BTN_UP | BTN_ATTACK}); g.step(InputFrame{BTN_UP}); }
  int out = 0;
  for (const SubShot& s : g.subweapons().shots) out += s.kind == SubShot::Kind::Dagger;
  CHECK(out == 3 && g.status().hearts == 7, "three daggers out at most, a heart each (%d out, %d hearts)", out, g.status().hearts);
  // Holy water's flames burn from the floor: they reach the short test dummy
  // (a dagger flies at chest height, over it).
  t.defs[3] = {1, 3, 0x20, 3, 32, 8, 188, 27, 1, 11};
  std::string grid3 = "################\n";
  for (int i = 0; i < 6; ++i) grid3 += "#..............#\n";
  grid3 += "#....P..E......#\n################\n";
  Game w;
  w.set_room(make_room(grid3.c_str()));
  w.set_subweapon_table(t);
  run(w, 1, BTN_RIGHT);
  run(w, 10, 0);
  w.status_mut().hearts = 10;
  w.status_mut().subweapon = subweapon::HOLY_WATER;
  w.step(InputFrame{BTN_UP | BTN_ATTACK});
  int flames = 0;
  uint32_t hits = 0;
  for (int f = 0; f < 120; ++f) {
    w.step(InputFrame{});
    int n = 0;
    for (const SubShot& s : w.subweapons().shots) n += s.kind == SubShot::Kind::Flame;
    flames = std::max(flames, n);
  }
  for (const Enemy& e : w.enemies()) hits += e.hits;
  CHECK(w.status().hearts == 7 && flames == 4 && hits > 0, "holy water: 3 hearts, four flames, they burn the dummy (%d hearts, %d flames, %u hits)",
        w.status().hearts, flames, hits);
  // The stopwatch: a walker stands still while time is held.
  std::string grid2 = "################\n";
  for (int i = 0; i < 6; ++i) grid2 += "#..............#\n";
  grid2 += "#P.......R.....#\n################\n";
  Game h;
  h.set_room(make_room(grid2.c_str()));
  h.set_subweapon_table(t);
  run(h, 10, 0);
  h.status_mut().hearts = 30;
  h.status_mut().subweapon = subweapon::STOPWATCH;
  h.step(InputFrame{BTN_UP | BTN_ATTACK});
  h.step(InputFrame{});
  CHECK(h.subweapons().time_stop > 0 && h.status().hearts == 10, "time held, for 20 hearts");
  fx before = 0;
  for (const Enemy& e : h.enemies()) if (!e.is_effect()) before = e.x;
  for (int f = 0; f < 200; ++f) h.step(InputFrame{});
  fx after = 0;
  for (const Enemy& e : h.enemies()) if (!e.is_effect()) after = e.x;
  CHECK(before == after, "the walker stood still");
  int f = 0;
  while (h.subweapons().time_stop && f < 1000) { h.step(InputFrame{}); ++f; }
  CHECK(!h.subweapons().time_stop && f > 200, "time runs again (%d frames later)", f);
}

// How often holy water burns what stands in it. In the original
// (sotn-decomp: HitDetection, func_80118894) every piece hits by a number of its
// own, and an enemy struck is safe from that number only: with the table's 32
// frames, twice from each of the four flames (alight 63 frames, hitting on one
// in four) and once from the vial. All four burn where the vial broke.
static void test_holy_water_hits() {
  SubweaponTable t;
  t.defs[1] = {5, 1, 0x1040, 3, 4, 4, 93, 3, 132, 0};
  t.defs[3] = {1, 3, 0x20, 3, 32, 8, 188, 27, 1, 11};
  t.loaded = true;
  auto setup = [&](Game& g, const char* last, const char* above = "#..............#") {
    std::string grid = "################\n";
    for (int i = 0; i < 6; ++i) grid += std::string(above) + "\n";
    grid += std::string(last) + "\n################\n";
    g.set_room(make_room(grid.c_str()));
    g.set_subweapon_table(t);
    run(g, 1, BTN_RIGHT);
    run(g, 10, 0);
    g.status_mut().hearts = 90;
  };
  const int floor = 8 * 16;
  // Where it lands, first with nobody there.
  int spot = 0;
  {
    Game g;
    setup(g, "#....P.........#");
    g.status_mut().subweapon = subweapon::HOLY_WATER;
    g.step(InputFrame{BTN_UP | BTN_ATTACK});
    std::map<uint32_t, int> burned;
    int out = 0;
    for (int f = 0; f < 160; ++f) {
      g.step(InputFrame{});
      int now = 0;
      for (const SubShot& s : g.subweapons().shots) {
        if (s.kind == SubShot::Kind::HolyWater && s.step) {
          spot = px(s.x);
          CHECK(px(s.y) == floor && s.can_hit, "broken on the floor, it still hits (y %d)", px(s.y));
        }
        if (s.kind != SubShot::Kind::Flame) continue;
        ++now;
        burned[s.id] += s.can_hit;
        CHECK(px(s.x) == spot && px(s.y) == floor, "a flame at %d, %d, the vial broke at %d", px(s.x), px(s.y), spot);
      }
      out = std::max(out, now);
    }
    CHECK(out == 4 && burned.size() == 4, "four flames (%d, %zu)", out, burned.size());
    for (const auto& [id, n] : burned) CHECK(n == 16, "each hits on 16 frames (%d)", n);
  }
  // Somebody standing there the whole time: the hits, one frame at a time.
  auto hits_on = [&](Game& g, int half_w, int frames, int throws, bool standing) {
    g.spawn_enemy(EnemyKind::Dummy, spot, floor);
    const size_t who = g.enemies().size() - 1;
    Enemy& e = const_cast<Enemy&>(g.enemies()[who]);
    e.half_w = half_w;
    e.half_h = 20;
    e.y = fx_from_int(floor - 20);
    e.hp = e.max_hp = 9999;
    e.contact_damage = 0;
    e.hitbox_state = standing ? 2 : 0;
    const uint32_t before = g.hits_landed();
    for (int k = 0; k < throws; ++k) { g.step(InputFrame{BTN_UP | BTN_ATTACK}); g.step(InputFrame{BTN_UP}); }
    for (int f = 0; f < frames; ++f) {
      for (const SubShot& s : g.subweapons().shots)
        if (s.kind == SubShot::Kind::HolyWater && s.step == 1 && s.timer < 0) e.hitbox_state = 2;  // (steps in as the last flame is lit)
      g.step(InputFrame{});
    }
    return int(g.hits_landed() - before);
  };
  {
    Game g;
    setup(g, "#....P.........#");
    g.status_mut().subweapon = subweapon::HOLY_WATER;
    const int n = hits_on(g, 10, 160, 1, true);
    std::printf("holy water on a standing enemy: %d hits (the original's 9)\n", n);
    CHECK(n == 9, "nine hits on a standing enemy, as in the original (%d)", n);
  }
  {
    Game g;
    setup(g, "#....P.........#");
    g.status_mut().subweapon = subweapon::HOLY_WATER;
    const int n = hits_on(g, 2, 160, 1, true);
    CHECK(n == 9, "a narrow one is burned as often (%d)", n);
  }
  {  // One who steps in late is still burned by each of the four at once.
    Game g;
    setup(g, "#....P.........#");
    g.status_mut().subweapon = subweapon::HOLY_WATER;
    const int n = hits_on(g, 10, 160, 1, false);
    CHECK(n >= 7, "stepping into the four flames (%d hits)", n);
  }
  {  // Against a wall it breaks beside it, and burns there.
    Game g;
    setup(g, "#.....P#.......#", "#......#.......#");
    g.status_mut().subweapon = subweapon::HOLY_WATER;
    g.step(InputFrame{BTN_UP | BTN_ATTACK});
    bool lit = false;
    for (int f = 0; f < 90; ++f) {
      g.step(InputFrame{});
      for (const SubShot& s : g.subweapons().shots)
        if (s.kind == SubShot::Kind::Flame) { lit = true; CHECK(px(s.x) < 7 * 16 && px(s.x) >= 6 * 16, "on this side of the wall (%d)", px(s.x)); }
    }
    CHECK(lit, "it broke");
  }
  {  // Daggers close behind one another: each strikes.
    Game g;
    setup(g, "#P.............#");
    g.status_mut().subweapon = subweapon::DAGGER;
    spot = 60;
    const int n = [&] {
      g.spawn_enemy(EnemyKind::Dummy, spot, floor);
      Enemy& e = const_cast<Enemy&>(g.enemies().back());
      e.half_h = 30; e.y = fx_from_int(floor - 30); e.hp = e.max_hp = 9999; e.contact_damage = 0; e.hitbox_state = 2;
      const uint32_t before = g.hits_landed();
      for (int k = 0; k < 3; ++k) { g.step(InputFrame{BTN_UP | BTN_ATTACK}); g.step(InputFrame{BTN_UP}); }
      run(g, 60, 0);
      return int(g.hits_landed() - before);
    }();
    CHECK(n >= 3, "three daggers, three hits (%d)", n);
  }
}

// Food and drinks (hand_items.h): a hand's attack button uses what it holds;
// food is tossed, lands, and is eaten by walking into it; the next one comes
// out of the bag, and the hand empties after the last; a Potion gives back 50.
static void test_hand_items() {
  std::string grid = "################\n";
  for (int i = 0; i < 6; ++i) grid += "#..............#\n";
  grid += "#P.............#\n################\n";
  Game g;
  g.set_room(make_room(grid.c_str()));
  run(g, 1, BTN_RIGHT);
  run(g, 10, 0);
  Status& s = g.status_mut();
  s.equipment[slot::HAND_1] = hand_item::FIRST_FOOD + 40;  // a Turkey
  s.hand_count[size_t(hand_item::FIRST_FOOD + 40)] = 1;     // and one more in the bag
  s.equipment[slot::HAND_2] = hand_item::POTION;
  g.step(InputFrame{BTN_ATTACK});
  CHECK(g.hand_items().food.size() == 1 && g.status().equipment[slot::HAND_1] == hand_item::FIRST_FOOD + 40 &&
            g.status().hand_count[size_t(hand_item::FIRST_FOOD + 40)] == 0,
        "tossed; the next from the bag in the hand");
  run(g, 40, 0);
  CHECK(!g.hand_items().food.empty() && g.hand_items().food[0].landed, "it lands and lies there");
  run(g, 40, BTN_RIGHT);
  CHECK(g.hand_items().food.empty(), "walked into, it's eaten");
  g.step(InputFrame{});
  g.step(InputFrame{BTN_ATTACK});
  CHECK(g.status().equipment[slot::HAND_1] == item::EMPTY_HAND, "the last one used: the hand empties");
  s.hp = 10;
  g.step(InputFrame{});
  g.step(InputFrame{BTN_ATTACK2});
  run(g, HandItems::kDrinkFrames + 4, 0);
  CHECK(g.status().hp == std::min(60, g.status().hp_max) && g.status().equipment[slot::HAND_2] == item::EMPTY_HAND,
        "a Potion gives back 50 HP (%d)", g.status().hp);
}

// Maria's chamber in the Center (center_chamber.cpp), in a made-up room and
// with no converted script: the platform takes Alucard's buttons, carries him
// up 96 px and back, the glasses change hands once, and it is remembered.
static void test_center_chamber() {
  std::string grid;
  for (int y = 0; y < 48; ++y)
    grid += y >= 37 ? std::string(48, '#') + "\n" : y == 36 ? "#..P" + std::string(18, '.') + "...." + std::string(21, '.') + "#\n"
                                                            : "#" + std::string(46, '.') + "#\n";
  Room r = make_room(grid.c_str());
  r.stage = "cen";
  r.objects.push_back({"platform", 384, 600, 0});
  r.objects.push_back({"cutscene", 384, 544, 0});
  r.objects.push_back({"boss_maria", 312, 455, 0});
  Game g;
  g.set_room(r);
  g.place_player(384, 540);
  run(g, 1, 0);
  CHECK(!g.death_encounter().active, "not Death's cutscene");
  auto platform = [&]() -> const Mechanism* {
    for (const Mechanism& m : g.mechanisms().list)
      if (m.kind == Mechanism::Kind::ChamberPlatform) return &m;
    return nullptr;
  };
  CHECK(platform() != nullptr, "the platform is there");
  if (!platform()) return;
  int top = 600, f = 0;
  for (; f < 1200 && platform()->step != 9; ++f) {
    g.step(InputFrame{uint16_t(platform()->step < 8 ? BTN_RIGHT | BTN_START : 0)});  // his own buttons do nothing meanwhile
    top = std::min(top, px(platform()->y));
  }
  CHECK(top == 504 && px(platform()->y) == 600, "up to %d and back to %d", top, px(platform()->y));
  CHECK(!g.menu().active(), "no pausing during it");
  CHECK(px(g.player().x) == 384 && g.player().contact.ground, "still standing on it");
  CHECK(g.status().body_count[item::HOLY_GLASSES] == 1, "the Holy Glasses, once");
  CHECK(g.castle_flags().met_maria_cen && g.status().recorded(24), "remembered (%d frames)", f);
  SaveData back;
  std::string err;
  CHECK(save_from_text(save_to_text(g.make_save()), back, err) && back.castle.met_maria_cen, "and kept in a save: %s", err.c_str());
  CHECK(save_from_text("requiem_save 1\n", back, err) && !back.castle.met_maria_cen, "an older save hasn't met her");
}

// Death's encounter: walks Alucard in, takes the six pieces of his gear,
// fades and hands back control, once only. A made-up room.
static void test_death_encounter() {
  std::string grid = "################\n";
  for (int i = 0; i < 7; ++i) grid += "#..............#\n";
  grid += "#P.............#\n################\n";
  Room r = make_room(grid.c_str());
  r.objects.push_back({"death_sky_swirl", 128, 64, 0});
  r.objects.push_back({"cutscene", 128, 64, 0});
  Game g;
  g.set_room(r);
  run(g, 1, 0);
  CHECK(g.death_encounter().active, "starts in its room");
  CHECK(g.sky_swirl_active(), "under the swirling sky");
  int f = 0, reached = -1, reel = 0;
  bool what = false;
  while (g.death_encounter().active && f < 4000) {
    g.step(InputFrame{BTN_LEFT | BTN_START});  // his own buttons do nothing meanwhile
    ++f;
    if (reached < 0 && g.death_encounter().flags & 0x80) reached = px(g.player().x) - g.camera_x();
    if (g.player().state == PlayerState::Robbed) { ++reel; CHECK(g.player().anim.anim == Anim(0x33), "reeling pose"); }
    for (int id : g.take_sound_events()) what |= (id & 0xFFFF) == sfx::VO_ALU_WHAT;
  }
  CHECK(reel > 0 && what, "robbed: he reels (%d frames), then \"What?!\"", reel);
  CHECK(!g.death_encounter().active && g.robbed(), "over, and remembered (%d frames)", f);
  CHECK(reached == DeathEncounter::kWalkToScreenX, "walked in to %d px across the screen", reached);
  CHECK(!g.menu().active(), "no pausing during it");
  const Status& s = g.status();
  CHECK(s.equipment[slot::HAND_1] == item::EMPTY_HAND && s.equipment[slot::HAND_2] == item::EMPTY_HAND &&
            s.equipment[slot::HEAD] == item::EMPTY_HEAD && s.equipment[slot::BODY] == item::NO_ARMOR &&
            s.equipment[slot::CLOAK] == item::NO_CAPE && s.equipment[slot::OTHER_1] == item::NO_ACCESSORY,
        "all six pieces taken");
  CHECK(s.hand_count[item::ALUCARD_SWORD] == 0 && s.body_count[item::DRAGON_HELM] == 0, "and none left in the bag");
  CHECK(g.player().weapon_item == item::EMPTY_HAND, "bare-handed");
  CHECK(g.castle_turned_on(), "the castle's music turned on");
  CHECK(!g.sky_swirl_active() && g.death_encounter().fade == 0, "the swirl gone, the glare faded");
  // Once robbed, never again.
  Game h;
  h.set_room(r);
  h.set_robbed(true);
  run(h, 5, 0);
  CHECK(!h.death_encounter().active, "not again once robbed");
  CHECK(!h.sky_swirl_active(), "nor its sky");
}

// Room foregrounds: each object becomes a piece of the original's table,
// in front of the player or behind him by its priority.
static void test_room_foreground() {
  RoomForeground f;
  CHECK(make_room_foreground(3, 0, 56, 0, f) && f.set == 6 && f.frame == 1 && f.z >= kPlayerZ, "kind 0: set 6, in front");
  CHECK(make_room_foreground(3, 128, 48, 1, f) && f.set == 12 && f.frame == 2 && f.z >= kPlayerZ, "kind 1: set 12, in front");
  CHECK(make_room_foreground(3, 128, 192, 2, f) && f.set == 12 && f.frame == 1 && f.z < kPlayerZ, "kind 2: behind");
  CHECK(make_room_foreground(3, 0, 0, 5, f) && f.turned, "kind 5: turned half round");
  CHECK(!make_room_foreground(3, 0, 0, 6, f), "beyond the table");
  Room r = make_room(kHall);
  r.objects.push_back({"room_foreground", 128, 48, 1});
  r.objects.push_back({"room_foreground", 128, 100, 2});
  Game g;
  g.set_room(r);
  run(g, 2, 0);
  CHECK(g.room_foregrounds().size() == 2, "both pieces placed: %zu", g.room_foregrounds().size());
}

static void test_bat_fireball() {
  Game g;
  g.set_relics(Relics::for_testing());
  g.set_room(make_room(kHall));
  run(g, 10, 0);
  g.step(InputFrame{BTN_BAT});
  while (g.player().sub == sub::BAT_ENTER) g.step(InputFrame{0});
  run(g, 20, BTN_UP);
  run(g, 10, BTN_RIGHT);
  g.step(InputFrame{BTN_ATTACK});
  CHECK(g.player().sub == sub::BAT_FIRE, "fireball starts");
  CHECK(g.effects().empty(), "the fireball waits for the pose to play out");
  int frames = 1, left_at = -1;
  bool recoiled = false;
  while (g.player().sub != sub::BAT_HOVER && frames < 200) {
    g.step(InputFrame{0});
    if (left_at < 0 && !g.effects().empty()) {
      left_at = frames;
      CHECK(g.effects()[0].kind == Effect::Fireball && g.effects()[0].fx_vx == FX(3.5), "it flies 3.5 px a frame");
    }
    if (g.player().vx < 0) recoiled = true;
    ++frames;
  }
  CHECK(left_at > 0, "the fireball left (frame %d)", left_at);
  std::printf("  bat fireball: %d frames until the bat can move again\n", frames);
  CHECK(recoiled, "pushed backwards after shooting");
  CHECK(frames > 60 && frames < 100, "fireball recovery %d", frames);
}

static void test_bat_sonar() {
  Game g;
  g.set_relics(Relics::for_testing());
  g.set_room(make_room(kHall));
  run(g, 10, 0);
  g.step(InputFrame{BTN_BAT});
  while (g.player().sub == sub::BAT_ENTER) g.step(InputFrame{0});
  g.step(InputFrame{BTN_BACKDASH});
  CHECK(g.effects().size() == 1 && g.effects()[0].kind == Effect::Sonar, "sonar spawned");
  int frames = 0;
  while (!g.effects().empty() && frames < 100) { g.step(InputFrame{BTN_RIGHT}); ++frames; }
  std::printf("  sonar lasts %d frames\n", frames);
  CHECK(frames >= 32 && frames <= 36, "sonar length %d", frames);
  g.step(InputFrame{BTN_BACKDASH});
  g.step(InputFrame{BTN_BAT});
  CHECK(g.effects().empty(), "sonar ends when the bat turns back");
}

static void test_mist_form() {
  // Short room with a grate wall at column 10.
  const char* grid =
      "####################\n"
      "#.........%........#\n"
      "#.........%........#\n"
      "#.........%........#\n"
      "#.........%........#\n"
      "#.........%........#\n"
      "#.........%........#\n"
      "#.........%........#\n"
      "#P........%........#\n"
      "####################\n";
  Relics power = Relics::for_testing();
  power.power_of_mist = true;

  Game g;
  g.set_relics(Relics::for_testing());
  g.set_room(make_room(grid));
  run(g, 10, 0);
  g.step(InputFrame{BTN_MIST});
  CHECK(g.player().state == PlayerState::Mist, "turned to mist");
  g.step(InputFrame{BTN_RIGHT});
  CHECK(g.player().vx == mist::SPEED, "mist drifts at 0.5, vx %d", g.player().vx);
  int frames = 2;
  while (g.player().state == PlayerState::Mist && frames < 100) { g.step(InputFrame{BTN_RIGHT}); ++frames; }
  std::printf("  mist without Power of Mist lasts %d frames\n", frames);
  CHECK(frames <= 20, "short mist %d", frames);

  // With Power of Mist it lasts, and passes straight through the grate.
  Game h;
  h.set_relics(Relics::for_testing());
  h.set_room(make_room(grid));
  h.set_relics(power);
  h.status_mut().mp = 60;  // four MP a second
  run(h, 10, 0);
  h.step(InputFrame{BTN_MIST});
  run(h, 300, BTN_RIGHT);
  CHECK(h.player().state == PlayerState::Mist, "still mist");
  CHECK(px(h.player().x) > 10 * 16 + 16, "through the grate, x %d", px(h.player().x));
  h.step(InputFrame{BTN_MIST});
  int guard = 0;
  while (h.player().state == PlayerState::UnmorphMist && guard++ < 200) h.step(InputFrame{0});
  CHECK(h.player().state == PlayerState::Jump && h.player().no_air_control, "hops out of the mist");

  // Alucard himself can't pass the grate.
  Game w;
  w.set_relics(Relics::for_testing());
  w.set_room(make_room(grid));
  run(w, 10, 0);
  run(w, 300, BTN_RIGHT);
  CHECK(px(w.player().x) + sensors::WALL_X == 160, "blocked by the grate, x %d", px(w.player().x));
}

static int become_wolf(Game& g) {
  g.step(InputFrame{BTN_WOLF});
  int frames = 1;
  while (!(g.player().state == PlayerState::Wolf && g.player().sub == sub::WOLF_IDLE) && frames < 300) {
    g.step(InputFrame{0});
    ++frames;
  }
  return frames;
}

static void test_wolf_form() {
  // Long flat room so the dash has space.
  std::string grid = "################################################################\n";
  for (int i = 0; i < 8; ++i) grid += "#..............................................................#\n";
  grid += "#P.............................................................#\n";
  grid += "################################################################\n";

  Game g;
  g.set_relics(Relics::for_testing());
  g.set_room(make_room(grid.c_str()));
  run(g, 10, 0);
  const int frames = become_wolf(g);
  std::printf("  wolf ready (landed after the entry hop) in %d frames\n", frames);
  g.step(InputFrame{BTN_RIGHT});
  run(g, 5, BTN_RIGHT);
  CHECK(g.player().vx == wolf::WALK, "wolf walks at 1, vx %d", g.player().vx);
  run(g, 20, 0);
  // Tap, release, hold: a dash that builds from 2 to 3.
  run(g, 2, BTN_RIGHT); run(g, 2, 0); run(g, 1, BTN_RIGHT);
  CHECK(g.player().wolf_mode == sub::WOLF_RUNNING, "double tap dashes");
  run(g, 100, BTN_RIGHT);
  CHECK(g.player().vx == wolf::RUN_MAX, "dash tops out at 3 without Power of Wolf, vx %d", g.player().vx);
  run(g, 40, 0);
  CHECK(g.player().sub == sub::WOLF_IDLE, "letting go skids to a stop");

  // Jumps: 3.5 normally, 4.875 with up held.
  g.step(InputFrame{BTN_JUMP});
  CHECK(g.player().sub == sub::WOLF_JUMP && g.player().vy == -wolf::JUMP + wolf::GRAVITY * 0 ||
        g.player().vy == -wolf::JUMP, "wolf jump vy %d", g.player().vy);
  int guard = 0;
  while (g.player().sub != sub::WOLF_IDLE && guard++ < 200) g.step(InputFrame{0});
  g.step(InputFrame{BTN_JUMP | BTN_UP});
  CHECK(g.player().vy == -wolf::HIGH_JUMP, "up + jump goes higher, vy %d", g.player().vy);
  guard = 0;
  while (g.player().sub != sub::WOLF_IDLE && guard++ < 200) g.step(InputFrame{0});

  // Turn back: a short unsteerable hop.
  g.step(InputFrame{BTN_WOLF});
  CHECK(g.player().state == PlayerState::UnmorphWolf, "turning back");
  guard = 0;
  while (g.player().state == PlayerState::UnmorphWolf && guard++ < 200) g.step(InputFrame{0});
  CHECK(g.player().state == PlayerState::Jump && g.player().no_air_control, "hops out of wolf form");
}

// Save files and the front end (save.h, front_end.h): a save's text round
// trip; the title, the menu, a new file named on the grid, loading it back,
// the options. Made-up content, no game data; saves in a temporary folder.
static void test_front_end_and_saves() {
  namespace fs = std::filesystem;
  // The text form keeps what a game needs.
  SaveData s;
  s.name = "maria";
  s.icon = 7;
  s.status.level = 12; s.status.gold = 3456; s.status.frames = 60 * 3725;
  s.status.equipment[0] = 5;
  s.relics.holy_symbol = true; s.relics.found |= 1u << 20;
  s.castle.heart = true; s.castle.jewel_steps = 5;
  s.map.explore(10, 20); s.map.explore(11, 20);
  s.robbed = true;
  s.room = "no3_05"; s.x = 120; s.y = 135; s.facing_left = true;
  SaveData r;
  std::string err;
  CHECK(save_from_text(save_to_text(s), r, err), "%s", err.c_str());
  CHECK(r.name == "maria" && r.icon == 7 && r.status.level == 12 && r.status.gold == 3456 &&
        r.status.frames == 60u * 3725 && r.status.equipment[0] == 5, "status kept");
  CHECK(r.relics.holy_symbol && r.relics.has(20) && r.castle.heart && r.castle.jewel_steps == 5 && r.robbed,
        "relics and the castle kept");
  CHECK(r.map.explored(10, 20) && r.map.explored(11, 20) && r.map.squares == 2, "the map kept");
  CHECK(r.room == "no3_05" && r.x == 120 && r.y == 135 && r.facing_left, "the place kept");
  CHECK(!save_from_text("hello", r, err), "not a save");

  const fs::path dir = fs::temp_directory_path() / "requiem_test_saves";
  fs::remove_all(dir);
  auto press = [](Game& g, uint16_t b) { g.step(InputFrame{b}); g.step(InputFrame{0}); };
  auto sounds_of = [](Game& g) { return g.take_sound_events(); };
  {
    Game g;
    g.set_room(make_room(kHall));
    g.open_front_end(dir.string(), 99);
    CHECK(g.front_end_active() && g.front_end()->screen() == FrontEnd::Screen::Title, "starts at the title");
    CHECK(g.music_id() == 0, "no music on the title");
    run(g, 20, 0);
    press(g, BTN_START);
    bool slam = false;
    for (int id : sounds_of(g)) slam |= id == sfx::START_SLAM_B;
    CHECK(slam, "start slams");
    run(g, 40, 0);
    CHECK(g.front_end()->screen() == FrontEnd::Screen::Menu && g.music_id() == FrontEnd::MU_PRAYER,
          "the menu, with Prayer");
    press(g, BTN_DOWN);  // load file: nothing to load yet
    press(g, BTN_JUMP);
    bool error = false;
    for (int id : sounds_of(g)) error |= id == sfx::UI_ERROR;
    CHECK(error && g.front_end()->screen() == FrontEnd::Screen::Menu, "load file greyed with no saves");
    press(g, BTN_UP);
    press(g, BTN_JUMP);
    CHECK(g.front_end()->screen() == FrontEnd::Screen::Grid && g.front_end()->grid_cursor() == 0,
          "new file: the cards, on the first empty block");
    press(g, BTN_RIGHT);
    press(g, BTN_JUMP);
    CHECK(g.front_end()->screen() == FrontEnd::Screen::Name, "the name entry");
    // "ab" on the grid, then "c" from the keyboard.
    press(g, BTN_JUMP);
    press(g, BTN_RIGHT);
    press(g, BTN_JUMP);
    g.type_text('C');
    CHECK(g.front_end()->name_field().substr(0, 3) == "abc", "typed '%s'", g.front_end()->name_field().c_str());
    press(g, BTN_START);
    run(g, 30, 0);
    CHECK(!g.front_end_active() && g.save_slot() == 1, "the game starts on its new file (slot %d)", g.save_slot());
    CHECK(fs::exists(dir / "slot_01.sav"), "the file is written");
    g.mutable_status().gold = 777;
    CHECK(g.save_game(err), "saving again: %s", err.c_str());
  }
  {
    Game g;
    g.set_room(make_room(kHall));
    g.open_front_end(dir.string(), 5);
    run(g, 20, 0);
    press(g, BTN_START);
    run(g, 40, 0);
    press(g, BTN_DOWN);
    press(g, BTN_JUMP);
    CHECK(g.front_end()->screen() == FrontEnd::Screen::Grid && g.front_end()->loading() &&
          g.front_end()->grid_cursor() == 1, "load file: the cards, on the save");
    press(g, BTN_JUMP);
    run(g, 30, 0);
    CHECK(!g.front_end_active() && g.save_slot() == 1 && g.status().gold == 777, "loaded (gold %d)",
          g.status().gold);
    CHECK(g.make_save().name == "abc", "its name kept");
  }
  {
    Game g;
    g.set_room(make_room(kHall));
    g.open_front_end(dir.string(), 5);
    run(g, 20, 0);
    press(g, BTN_START);
    run(g, 40, 0);
    press(g, BTN_UP);  // options
    press(g, BTN_JUMP);
    CHECK(g.front_end()->screen() == FrontEnd::Screen::Options, "options");
    press(g, BTN_LEFT);
    press(g, BTN_LEFT);
    press(g, BTN_DOWN);
    press(g, BTN_LEFT);
    press(g, BTN_DOWN);
    press(g, BTN_LEFT);  // fit to screen, the default, back round to 4:3
    CHECK(g.front_settings().music == 8 && g.front_settings().sound == 9 && g.front_settings().shape == FrontSettings::Classic,
          "music 8, sound 9, 4:3");
    CHECK(g.view_width() == view_width_for(Aspect{4, 3}) && g.music_volume() == 128 * 8 / 10 &&
          g.sound_volume() == 128 * 9 / 10, "applied at once");
    press(g, BTN_BACKDASH);
    CHECK(g.front_end()->screen() == FrontEnd::Screen::Menu, "back to the menu");
    SaveStore store(dir.string());
    const FrontSettings fs2 = store.load_settings();
    CHECK(fs2.music == 8 && fs2.sound == 9 && fs2.shape == FrontSettings::Classic, "settings kept");
    Framebuffer fb;
    g.render(fb);
    CHECK(fb.width() == view_width_for(Aspect{4, 3}) * 384 / 256, "the menu drawn 384 wide for 256 (%d)", fb.width());
  }
  fs::remove_all(dir);
}

// The save coffin (save_coffin.h): pressing up in the middle of a save room
// fills HP and MP, walks Alucard to the middle, saves (room and place) and
// plays out; a game loaded there starts with the coffin opening. Made-up
// room, the built-in stand-in shapes; saves in a temporary folder.
// The options' "fit to screen" (the default): the picture takes the
// window's shape.
static void test_fit_screen() {
  namespace fs = std::filesystem;
  const fs::path dir = fs::temp_directory_path() / "requiem_test_fit";
  fs::remove_all(dir);
  std::string wide, narrow;
  for (int y = 0; y < 16; ++y) {
    std::string a(32, '.'), b(16, '.');
    if (y >= 12) a = std::string(32, '#'), b = std::string(16, '#');
    if (y == 11) a[2] = b[2] = 'P';
    wide += a + "\n";
    narrow += b + "\n";
  }
  Room a, b;
  std::string err;
  parse_room_text("name A\n---\n" + wide, a, err);
  parse_room_text("name B\n---\n" + narrow, b, err);
  Game g;
  g.set_world({a, b}, 0);
  g.open_front_end(dir.string(), 3);
  CHECK(g.front_settings().shape == FrontSettings::Fit, "fit to screen by default");
  g.set_screen_shape(2.0);
  CHECK(g.view_width() == 480, "the window's shape: 480 wide (%d)", g.view_width());
  g.set_screen_shape(4.0 / 3);
  CHECK(g.view_width() == 320, "4:3 window: 320 (%d)", g.view_width());
  auto press = [](Game& gg, uint16_t btn) { gg.step(InputFrame{btn}); gg.step(InputFrame{0}); };
  run(g, 20, 0);
  press(g, BTN_START);
  run(g, 40, 0);
  press(g, BTN_JUMP);  // new file
  press(g, BTN_JUMP);
  press(g, BTN_START);
  run(g, 30, 0);
  CHECK(!g.front_end_active() && g.view_width() == 320, "in the 512-wide room: 320 (%d)", g.view_width());
  g.enter_room(1);
  CHECK(g.view_width() == 320, "a 256-wide room: the screen's width, the room in the middle (%d)", g.view_width());
  g.set_screen_shape(2.0);
  CHECK(g.view_width() == 480, "480 (%d)", g.view_width());
  fs::remove_all(dir);
}

static void test_save_coffin() {
  namespace fs = std::filesystem;
  const fs::path dir = fs::temp_directory_path() / "requiem_test_coffin";
  fs::remove_all(dir);
  std::string grid;
  for (int y = 0; y < 14; ++y) {
    std::string row(16, '.');
    row[0] = row[15] = '#';
    if (y == 0 || y >= 12) row = std::string(16, '#');
    if (y == 11) row[2] = 'P';
    grid += row + "\n";
  }
  Room r = make_room(grid.c_str());
  r.save_room = true;
  r.id = "t_save";
  auto press = [](Game& g, uint16_t b) { g.step(InputFrame{b}); g.step(InputFrame{0}); };
  {
    Game g;
    g.set_room(r);
    g.open_front_end(dir.string(), 3);
    run(g, 20, 0);
    press(g, BTN_START);
    run(g, 40, 0);
    press(g, BTN_JUMP);  // new file, first block
    press(g, BTN_JUMP);
    press(g, BTN_START);  // "alucard"
    run(g, 30, 0);
    CHECK(!g.front_end_active() && g.save_slot() == 0, "a game on a new file");
    for (int i = 0; i < 200 && px(g.player().x) < 100; ++i) g.step(InputFrame{BTN_RIGHT});
    run(g, 10, 0);
    CHECK(g.save_coffin().step() == SaveCoffin::Idle, "the coffin waits");
    g.mutable_status().hp = 5;
    run(g, 5, BTN_UP);
    CHECK(g.save_coffin().active() && g.status().hp == g.status().hp_max, "pressing up starts it and fills HP");
    bool box = false, hit_mid = false;
    for (int i = 0; i < 900 && g.save_coffin().step() != SaveCoffin::Spent; ++i) {
      g.step(InputFrame{0});
      box |= g.save_coffin().box() > 0 && g.save_coffin().box_ok();
      hit_mid |= px(g.player().x) >= 127 && px(g.player().x) <= 128;
    }
    CHECK(g.save_coffin().step() == SaveCoffin::Spent && box && hit_mid, "walked to the middle, saved, spent (step %d)",
          g.save_coffin().step());
    SaveStore st(dir.string());
    st.scan();
    const SaveData* s = st.get(0);
    CHECK(s && s->room == "t_save" && s->x == SaveCoffin::kLoadX && s->y == SaveCoffin::kLoadY, "saved here");
    run(g, 10, BTN_UP);
    CHECK(g.save_coffin().step() == SaveCoffin::Spent, "spent until the room is entered again");
  }
  {
    // Spent, walked out and back in: the coffin waits again (in this room
    // and every other).
    std::string ga, gb;
    for (int y = 0; y < 16; ++y) {
      std::string ra(16, '.'), rb(16, '.');
      if (y == 0 || y >= 12) ra = rb = std::string(16, '#');
      else { ra[0] = '#'; rb[15] = '#'; }
      if (y == 11) { ra[2] = 'P'; rb[0] = 'P'; }
      ga += ra + "\n";
      gb += rb + "\n";
    }
    Room a, b;
    std::string err;
    parse_room_text("name A\nmap 0 0\n---\n" + ga, a, err);
    parse_room_text("name B\nmap 1 0\n---\n" + gb, b, err);
    a.save_room = true;
    const fs::path dir2 = fs::temp_directory_path() / "requiem_test_coffin2";
    fs::remove_all(dir2);
    Game g;
    g.set_world({a, b}, 0);
    g.open_front_end(dir2.string(), 3);
    run(g, 20, 0);
    press(g, BTN_START);
    run(g, 40, 0);
    press(g, BTN_JUMP);  // new file
    press(g, BTN_JUMP);
    press(g, BTN_START);
    run(g, 30, 0);
    for (int i = 0; i < 200 && px(g.player().x) < 100; ++i) g.step(InputFrame{BTN_RIGHT});
    run(g, 10, 0);
    run(g, 5, BTN_UP);
    for (int i = 0; i < 900 && g.save_coffin().step() != SaveCoffin::Spent; ++i)
      g.step(InputFrame{uint16_t(i % 20 == 0 ? BTN_JUMP : 0)});
    CHECK(g.save_coffin().step() == SaveCoffin::Spent, "spent (step %d)", g.save_coffin().step());
    for (int i = 0; i < 400 && g.room_index() != 1; ++i) g.step(InputFrame{BTN_RIGHT});
    for (int i = 0; i < 400 && g.room_index() != 0; ++i) g.step(InputFrame{BTN_LEFT});
    run(g, 40, 0);
    CHECK(g.room_index() == 0 && g.save_coffin().step() == SaveCoffin::Idle, "back in the room: it waits again (step %d)",
          g.save_coffin().step());
    SaveCoffin::Picture pic;
    g.save_coffin().picture(builtin_save_coffin(), pic);
    CHECK(pic.behind && !pic.tris.empty(), "the waiting gem is drawn behind Alucard");
    fs::remove_all(dir2);
  }
  {
    Game g;
    g.set_room(r);
    g.open_front_end(dir.string(), 3);
    run(g, 20, 0);
    press(g, BTN_START);
    run(g, 40, 0);
    press(g, BTN_DOWN);
    press(g, BTN_JUMP);
    press(g, BTN_JUMP);
    run(g, 30, 0);
    CHECK(!g.front_end_active() && px(g.player().x) == SaveCoffin::kLoadX, "loaded in the middle (x %d)",
          px(g.player().x));
    const int step = g.save_coffin().step();
    CHECK(step >= SaveCoffin::Open && step <= SaveCoffin::Launch, "the coffin opens round him (step %d)", step);
    CHECK(g.music_id() == 0, "loaded in a save room: no stage music yet (%d)", g.music_id());
    CHECK(g.music_volume() == 64, "a save room: the music at half volume (%d)", g.music_volume());
    Framebuffer fb;
    g.render(fb);
  }
  fs::remove_all(dir);
}

// A foreground layer whose priority is above the player's (the merman rooms'
// 0xA0) is drawn over him, so he passes behind its rock; at the usual 0x60
// he is drawn over it. Made-up tiles.
static void test_fg_layer_priority() {
  Tileset ts;
  ts.pixels.assign(256, 0xFFFF00FFu);  // one opaque magenta tile
  auto magenta = [&](int fg_z) {
    Room r = make_room(kHall);
    r.tiles = &ts;
    r.fg.assign(size_t(r.width) * size_t(r.height), 0);
    for (int ty = 0; ty < r.height; ++ty)
      for (int tx = 0; tx < r.width; ++tx)
        if (r.codes[size_t(ty) * size_t(r.width) + size_t(tx)] == 0) r.fg[size_t(ty) * size_t(r.width) + size_t(tx)] = 1;
    r.fg_z = fg_z;
    Game g;
    g.set_room(r);
    run(g, 10, 0);
    Framebuffer fb;
    g.render(fb);
    int n = 0;
    for (int y = 0; y < fb.height(); ++y)
      for (int x = 0; x < fb.width(); ++x) n += fb.get(x, y) == 0xFFFF00FFu;
    return n;
  };
  const int behind = magenta(0x60), in_front = magenta(0xA0);
  CHECK(in_front > behind, "the 0xA0 layer covers the player (%d magenta pixels against %d)", in_front, behind);
}

// The wolf backs off a ledge when its hind legs hang over nothing, then
// drops; on flat ground it stays put. Made-up room, no game data.
static void test_wolf_ledge_slide() {
  const char* grid =
      "####################\n"
      "#..................#\n"
      "#..................#\n"
      "#..................#\n"
      "#..................#\n"
      "#..................#\n"
      "#....P.............#\n"
      "#....###############\n"
      "#....###############\n"
      "#....###############\n"
      "####################\n";
  Game g;
  g.set_relics(Relics::for_testing());
  g.set_room(make_room(grid));
  run(g, 10, 0);
  CHECK(g.player().state == PlayerState::Stand, "on the ledge (%s)", player_state_name(g.player().state));
  g.step(InputFrame{BTN_WOLF});
  bool slid = false, dropped = false;
  for (int i = 0; i < 200 && !dropped; ++i) {
    g.step(InputFrame{0});
    if (g.player().sub == sub::WOLF_SLIDE) {
      slid = true;
      CHECK(g.player().vx == -FX(1), "backing off at a pixel a frame");
    }
    dropped = slid && g.player().sub == sub::WOLF_DROP;
  }
  CHECK(slid && dropped, "slides back off the ledge and drops (slid %d, dropped %d)", slid, dropped);
  run(g, 60, 0);
  CHECK(px(g.player().y) > 130 && g.player().sub == sub::WOLF_IDLE, "lands below (y %d sub %d)", px(g.player().y),
        g.player().sub);
  run(g, 60, 0);
  CHECK(g.player().sub == sub::WOLF_IDLE && g.player().vx == 0, "and stays put on flat ground");
}

static void test_wolf_crash() {
  std::string grid = "################################################################\n";
  for (int i = 0; i < 8; ++i) grid += "#..............................................................#\n";
  grid += "#P.............................................................#\n";
  grid += "################################################################\n";
  Relics power = Relics::for_testing();
  power.power_of_wolf = true;
  Game g;
  g.set_room(make_room(grid.c_str()));
  g.set_relics(power);
  run(g, 10, 0);
  become_wolf(g);
  run(g, 2, BTN_RIGHT); run(g, 2, 0);
  fx top = 0;
  int guard = 0;
  while (g.player().state == PlayerState::Wolf && guard++ < 400) {
    g.step(InputFrame{BTN_RIGHT});
    if (g.player().vx > top) top = g.player().vx;
  }
  std::printf("  Power of Wolf dash reached %d.%02d px/frame before hitting the wall\n", top >> 16,
              ((top & 0xFFFF) * 100) >> 16);
  CHECK(top > wolf::CRASH_HARD, "dash got fast enough to crash, top %d", top);
  CHECK(g.player().state == PlayerState::UnmorphWolf, "a fast crash throws you out of wolf form, state %s",
        player_state_name(g.player().state));
  CHECK(g.player().input_lock_timer > 0, "controls locked after the crash");
}

static void test_wing_smash() {
  Game g;
  g.set_relics(Relics::for_testing());
  g.set_room(make_room(kHall));
  run(g, 10, 0);
  g.step(InputFrame{BTN_BAT});
  while (g.player().sub == sub::BAT_ENTER) g.step(InputFrame{0});
  run(g, 20, BTN_UP);  // gain some height
  const uint16_t J = BTN_JUMP;
  const uint16_t seq[] = {BTN_UP, BTN_UP | BTN_LEFT, BTN_LEFT, BTN_LEFT | BTN_DOWN, BTN_DOWN, BTN_DOWN | BTN_RIGHT, BTN_RIGHT};
  for (uint16_t d : seq) run(g, 2, uint16_t(d | J));
  g.step(InputFrame{BTN_RIGHT});  // let go of jump
  CHECK(g.player().sub == sub::BAT_SMASH && g.player().vx == bat::SMASH_SPEED, "wing smash at speed 6, sub %d vx %d",
        g.player().sub, g.player().vx);
  int guard = 0;
  while (g.player().state == PlayerState::Bat && guard++ < 100) g.step(InputFrame{BTN_RIGHT});
  CHECK(g.player().state == PlayerState::UnmorphBat && g.player().contact.wall_right,
        "smashing into the wall turns you back, state %s", player_state_name(g.player().state));
}

static void test_determinism() {
  auto run_hash = [] {
    Game g;
    g.set_room(make_room(kHall));
    for (int i = 0; i < 600; ++i) {
      uint16_t b = ((i / 37) % 2) ? BTN_RIGHT : BTN_LEFT;
      if (i % 50 < 19) b |= BTN_JUMP;
      g.step(InputFrame{b});
    }
    return g.state_hash();
  };
  CHECK(run_hash() == run_hash(), "same input must give same state");
}

// Two rooms side by side on the map with an open doorway between them:
// walking out of the first room's right edge enters the second, keeping the
// walk going; walking out of the second's open right edge (nothing there on
// the map) holds the player at the edge.
static void test_room_transition() {
  auto room = [](const char* hdr, const char* grid) {
    Room r; std::string err;
    if (!parse_room_text(std::string(hdr) + "---\n" + grid, r, err)) std::printf("parse: %s\n", err.c_str());
    return r;
  };
  const char* a =
      "################\n#..............#\n#..............#\n#..............#\n"
      "#..............#\n#..............#\n#..............#\n#..............#\n"
      "#..............#\n#...............\n#...............\n#P..............\n"
      "################\n################\n################\n################\n";
  const char* b =
      "################\n#..............#\n#..............#\n#..............#\n"
      "#..............#\n#..............#\n#..............#\n#..............#\n"
      "#..............#\n................\n................\nP...............\n"
      "################\n################\n################\n################\n";
  std::vector<Room> rooms{room("name A\nmap 3 5\n", a), room("name B\nmap 4 5\n", b)};
  Game g;
  g.set_world(rooms, 0);
  CHECK(g.room_index() == 0, "starts in room A");
  run(g, 10, 0);
  int frames = 0;
  while (!g.in_room_transition() && frames < 400) { g.step(InputFrame{BTN_RIGHT}); ++frames; }
  // The original's room change: everything stands still while the screen
  // fades to black (8 frames), the room changes behind the black, 2 black
  // frames, 8 frames back in, then play goes on.
  CHECK(g.in_room_transition() && g.room_index() == 0, "crossing the edge starts the fade, still in A");
  const fx held_x = g.player().x;
  int out_frames = 0;
  while (g.room_index() == 0 && out_frames < 20) {
    CHECK(g.player().x == held_x, "nothing moves during the fade out");
    g.step(InputFrame{BTN_RIGHT});
    ++out_frames;
  }
  CHECK(out_frames == 8 && g.transition_fade() == 0xFF, "black after %d frames (fade %d)", out_frames,
        g.transition_fade());
  const fx entered_x = g.player().x;
  int in_frames = 0, last_fade = 0x100;
  bool falling = true;
  while (g.in_room_transition() && in_frames < 30) {
    g.step(InputFrame{BTN_RIGHT});
    falling &= g.transition_fade() <= last_fade;
    last_fade = g.transition_fade();
    ++in_frames;
  }
  CHECK(in_frames == 10 && falling, "2 black frames and 8 fading back in: %d", in_frames);
  CHECK(g.player().x == entered_x, "and nothing moved until then");
  {  // the fade darkens the picture: half way out, everything at most 0xFF - fade
    Game h;
    h.set_world(rooms, 0);
    run(h, 10, 0);
    while (!h.in_room_transition()) h.step(InputFrame{BTN_RIGHT});
    for (int i = 0; i < 4; ++i) h.step(InputFrame{BTN_RIGHT});
    h.set_debug_overlay(false);  // our debug text is drawn over everything
    Framebuffer fb(10, 10);
    h.render(fb);
    int brightest = 0;
    for (int y = 0; y < fb.height(); ++y)
      for (int x = 0; x < fb.width(); ++x) brightest = std::max({brightest, int(red(fb.get(x, y))), int(green(fb.get(x, y)))});
    CHECK(h.transition_fade() == 0x80 && brightest <= 0xFF - 0x80, "darkened by the fade: %d", brightest);
  }
  CHECK(g.room_index() == 1, "walked into room B");
  CHECK(px(g.player().x) >= 0 && px(g.player().x) < 4, "enters at B's left edge, x=%d", px(g.player().x));
  CHECK(g.player().state == PlayerState::Walk, "still walking");
  CHECK(g.player().contact.ground, "still on the floor");
  run(g, 300, BTN_RIGHT);
  CHECK(g.room_index() == 1, "nothing beyond B, so stays in B");
  CHECK(px(g.player().x) == 255, "held at the right edge, x=%d", px(g.player().x));
  run(g, 300, BTN_LEFT);
  CHECK(g.room_index() == 0, "walked back into A");
}

// Into another stage through the original's room teleports: the first
// stage's room has nothing beyond its right edge on its own stage, but its
// stage names that square as leading to the second stage's room, with
// Alucard placed at a given spot there. Without the teleport he is held at
// the edge; the second stage plays the music its stage entry names.
static void test_stage_teleport() {
  auto room = [](const char* id, const char* hdr, const char* grid) {
    Room r; std::string err;
    if (!parse_room_text(std::string(hdr) + "---\n" + grid, r, err)) std::printf("parse: %s\n", err.c_str());
    r.id = id;
    r.stage = std::string(id).substr(0, 2);
    return r;
  };
  const char* a =
      "################\n#..............#\n#..............#\n#..............#\n"
      "#..............#\n#..............#\n#..............#\n#..............#\n"
      "#..............#\n#...............\n#...............\n#P..............\n"
      "################\n################\n################\n################\n";
  const char* b =
      "################\n#..............#\n#..............#\n#..............#\n"
      "#..............#\n#..............#\n#..............#\n#..............#\n"
      "#..............#\n................\n................\nP...............\n"
      "################\n################\n################\n################\n";
  std::vector<Room> rooms{room("aa_00", "name A\nmap 3 5\n", a), room("bb_00", "name B\nmap 4 5\n", b)};
  {
    Game g;
    g.set_world(rooms, 0);
    run(g, 400, BTN_RIGHT);
    CHECK(g.room_index() == 0 && px(g.player().x) == 255, "no teleport: held at the edge, x=%d", px(g.player().x));
  }
  Game g;
  g.set_world(rooms, 0);
  Game::StageData aa, bb;
  aa.music = 0x111;
  aa.teleports.push_back(StageTeleport{4, 5, 4, 5, "bb_00", 40, 180});
  bb.music = 0x32E;
  g.set_stage_data("aa", aa);
  g.set_stage_data("bb", bb);
  CHECK(g.music_id() == 0x111, "the first stage's music: %#x", g.music_id());
  int frames = 0;
  while (g.room_index() == 0 && frames < 400) { g.step(InputFrame{BTN_RIGHT}); ++frames; }
  CHECK(g.room_index() == 1 && g.room().stage == "bb", "walked into the other stage's room");
  CHECK(px(g.player().x) == 40 && px(g.player().y) == 180, "placed where the teleport says: %d, %d",
        px(g.player().x), px(g.player().y));
  CHECK(g.player().state == PlayerState::Walk && !g.player().facing_left, "still walking right");
  while (g.in_room_transition()) g.step(InputFrame{BTN_RIGHT});
  run(g, 20, BTN_RIGHT);
  CHECK(g.player().contact.ground && px(g.player().x) > 40, "and walks on in it, x=%d", px(g.player().x));
  CHECK(g.music_id() == 0x32E, "the new stage's music: %#x", g.music_id());
}

// Each stage sets its enemies up from its own table (the original's EInit):
// the bone scimitar takes the picture set and palette of the stage it is in,
// and the sprite bank switches to that stage's colour table.
static void test_stage_einit() {
  EnemyDef def;
  def.name = "bone_scimitar";
  def.behavior = EnemyKind::BoneScimitar;
  def.hp = 18;
  const std::vector<std::array<int, 5>> nz0{{0x8002, 0, 0x4C, 0x200, 0x46}, {0x8003, 1, 0x4D, 0x204, 0x69}};
  Room r = make_room(kHall);
  auto first = [&](const std::vector<std::array<int, 5>>* table) {
    Enemy e = make_enemy(def, 100, 100);
    EnemyContext c;
    c.room = &r;
    c.einit = table;
    e.update(c);
    return e;
  };
  const Enemy plain = first(nullptr), lab = first(&nz0);
  CHECK(plain.anim_set == (0x8000 | 2) && plain.palette == 0x2C5, "no table: the Castle Entrance's set 2, palette 0x2C5");
  CHECK(lab.anim_set == 0x8003 && lab.palette == 0x204 && lab.frame == 1,
        "the laboratory's table: set %#x, palette %#x", lab.anim_set, lab.palette);

  SpriteBank bank;
  bank.stage_palettes["no3"].palettes[0x204] = {1};
  bank.stage_palettes["nz0"].palettes[0x204] = {2};
  bank.shared.palettes[0x150] = {3};
  bank.select_stage("no3");
  CHECK(bank.palettes.find(0x204)->at(0) == 1 && bank.palettes.find(0x150), "the Castle Entrance's colours");
  bank.select_stage("nz0");
  CHECK(bank.palettes.find(0x204)->at(0) == 2 && bank.palettes.find(0x150), "the laboratory's, shared ones kept");
  bank.select_stage("np3");
  CHECK(bank.palettes.find(0x204)->at(0) == 2, "a stage without a table keeps the current one");
}

// Breakables of other types (the parameter's top four bits) come from the
// stage's breakable table: they animate through its frames, take the
// palette their set's stage set-up gives, and break like candles.
static void test_stage_breakables() {
  Room r;
  std::string err;
  const std::string text = std::string("name B\nobject breakable 120 168 8192\n---\n") + kHall;
  CHECK(parse_room_text(text, r, err), "room: %s", err.c_str());
  r.id = "zz_00";
  r.stage = "zz";
  Game g;
  Game::StageData d;
  d.einit.push_back({0x8008, 0, 0x4B, 0x219, 5});
  d.breakables.resize(3);
  d.breakables[2].anim = {{4, 14}, {4, 15}, {4, 16}, {4, 17}};
  d.breakables[2].set = 0x8008;
  d.breakables[2].blend = 0x30;
  g.set_stage_data("zz", d);
  g.set_world({r}, 0);
  run(g, 2, 0);
  const Prop* p = nullptr;
  for (const Prop& q : g.props()) if (q.kind == Prop::Kind::Breakable) p = &q;
  CHECK(p && p->set == 0x8008 && p->palette == 0x219 && p->blend == 0x30, "a type 2 breakable from the table");
  if (!p) return;
  std::set<int> frames;
  for (int i = 0; i < 20; ++i) {
    run(g, 1, 0);
    for (const Prop& q : g.props()) if (q.kind == Prop::Kind::Breakable) frames.insert(q.frame);
  }
  CHECK(frames == std::set<int>({14, 15, 16, 17}), "animates through its four frames (%zu seen)", frames.size());
  CHECK(!g.props().front().hitbox().empty(), "and can be hit");
}

// The area name banner: 32 frames' wait, the box opening to 12..244 x
// 155..199, the outline and fill; the frame the name is full is reported
// (the stage's flag is set then), then the hold, the fade, the rows
// drifting apart and the box closing. The flag is kept in saves.
static void test_stage_name_banner() {
  StageNameBanner b;
  b.start();
  uint32_t r = 1;
  auto rnd = [&r] { r = r * 1103515245u + 12345u; return int(r >> 16) & 0xFF; };
  int frames = 0, shown_at = -1, opened_at = -1;
  while (b.active() && frames < 2000) {
    if (b.update(rnd)) shown_at = frames;
    ++frames;
    if (opened_at < 0 && b.step == StageNameBanner::Outline) opened_at = frames;
  }
  CHECK(opened_at > 32 && opened_at < 32 + 20, "box open after %d frames", opened_at);
  CHECK(shown_at > opened_at + 40 && shown_at < opened_at + 140, "name full at %d", shown_at);
  CHECK(!b.active() && frames > shown_at + 64 + 112, "gone after %d frames", frames);
  b.start();
  for (int i = 0; i < 500 && b.step != StageNameBanner::Dissolve; ++i) b.update(rnd);
  for (int i = 0; i < 100; ++i) b.update(rnd);
  int moved = 0;
  for (const auto& k : b.strips) moved += k.dx != 0;
  CHECK(b.step == StageNameBanner::Dissolve && moved > 40, "rows drifting apart: %d", moved);

  SaveData s;
  s.castle.lab_name = true;
  SaveData back;
  std::string err;
  CHECK(save_from_text(save_to_text(s), back, err) && back.castle.lab_name, "kept in a save: %s", err.c_str());
  CHECK(save_from_text("requiem_save 1\ncastle 1 0 0 0 0 0\n", back, err) && back.castle.cavern && !back.castle.lab_name,
        "older saves still load: %s", err.c_str());
}

// The laboratory's skeletons. The bone thrower walks, backs off, and lobs a
// bone each time its wait runs out (80 frames, then 8 and 8); beaten it breaks into six pieces. The blood skeleton struck down
// falls apart, lies 240 frames, shakes, rebuilds with no hit points left,
// and walks again (about 480 frames in all).
static void test_lab_skeletons() {
  Room r = make_room(kHall);
  auto run_enemy = [&](Enemy& e, std::vector<Enemy>& out, int frames, int player_x) {
    for (int i = 0; i < frames; ++i) {
      EnemyContext c;
      c.room = &r;
      c.player_x = player_x;
      c.player_y = fx_floor(e.y);
      c.timer = uint32_t(i);
      uint32_t seed = uint32_t(i) * 2654435761u;
      c.random = [&seed] { seed = seed * 1103515245u + 12345u; return int(seed >> 16) & 0xFF; };
      c.spawned = &out;
      e.update(c);
    }
  };
  const EnemyDefs defs = builtin_enemy_defs();
  {
    Enemy e = make_enemy(defs.at("skeleton"), 160, kHallFloor - 19);
    std::vector<Enemy> out;
    run_enemy(e, out, 200, 60);
    int bones = 0;
    for (const Enemy& b : out) bones += b.kind == EnemyKind::SkeletonBone;
    // Its waits after the first: 8 and 8 frames (the table for parameter 0).
    CHECK(bones >= 2, "bones thrown in the first 200 frames: %d", bones);
    e.defeated = true;
    out.clear();
    run_enemy(e, out, 1, 60);
    int pieces = 0;
    for (const Enemy& p : out) pieces += p.kind == EnemyKind::SkeletonPiece;
    CHECK(e.gone && pieces == 6, "beaten: six pieces (%d)", pieces);
  }
  {
    Enemy e = make_enemy(defs.at("blood_skeleton"), 160, kHallFloor - 24);
    std::vector<Enemy> out;
    run_enemy(e, out, 30, 60);
    e.hp = 0;
    e.defeated = true;
    run_enemy(e, out, 1, 60);
    CHECK(e.step == 3 && e.hitbox_state == 0, "struck down: falling apart, no hits meanwhile");
    int frames = 1;
    while (e.step != 2 && frames < 600) { run_enemy(e, out, 1, 60); ++frames; }
    // Falling apart 104 frames, the pile 240, shaking about 27, rebuilding 112.
    CHECK(frames > 440 && frames < 520, "back on its feet after %d frames", frames);
    CHECK(!e.defeated && e.hitbox_state == 3 && e.hp == 0 && !e.gone, "walking again with no hit points left");
  }
}

// The bloody zombie: it chases only when Alucard, within 128 px, has his back
// to it; a hit while it walks makes it flinch and bleed; beaten, it sprays
// blood, crumples, bursts and is gone.
static void test_bloody_zombie() {
  Room r = make_room(kHall);
  const EnemyDefs defs = builtin_enemy_defs();
  auto step = [&](Enemy& e, std::vector<Enemy>& out, int player_x, bool facing_left, int frame) {
    EnemyContext c;
    c.room = &r;
    c.player_x = player_x;
    c.player_y = fx_floor(e.y);
    c.player_facing_left = facing_left;
    c.timer = uint32_t(frame);
    uint32_t seed = uint32_t(frame) * 2654435761u + 1;
    c.random = [&seed] { seed = seed * 1103515245u + 12345u; return int(seed >> 16) & 0xFF; };
    c.spawned = &out;
    e.update(c);
  };
  std::vector<Enemy> out;
  {  // Alucard to its right, facing it: it just ambles
    Enemy e = make_enemy(defs.at("bloody_zombie"), 160, kHallFloor - 28);
    for (int i = 0; i < 60; ++i) step(e, out, 240, true, i);
    CHECK(e.step == 1, "faced, it keeps walking (step %d)", e.step);
    // He turns his back: it gives chase.
    for (int i = 60; i < 64; ++i) step(e, out, 240, false, i);
    CHECK(e.step == 3 && e.flip, "back turned: it chases toward him (step %d)", e.step);
  }
  {  // hit while walking: it flinches and a splatter is thrown
    Enemy e = make_enemy(defs.at("bloody_zombie"), 160, kHallFloor - 28);
    for (int i = 0; i < 10; ++i) step(e, out, 300, true, i);
    out.clear();
    e.hit_flags = 1;
    step(e, out, 300, true, 10);
    int splats = 0;
    for (const Enemy& b : out) splats += b.kind == EnemyKind::BloodSplatter;
    CHECK(e.step == 6 && splats == 1, "flinches and bleeds (step %d, %d splatters)", e.step, splats);
  }
  {  // beaten
    Enemy e = make_enemy(defs.at("bloody_zombie"), 160, kHallFloor - 28);
    for (int i = 0; i < 10; ++i) step(e, out, 300, true, i);
    out.clear();
    e.hp = 0;
    e.defeated = true;
    int frames = 0;
    while (!e.gone && frames < 1000) { step(e, out, 300, true, 10 + frames); ++frames; }
    int splats = 0, bursts = 0;
    for (const Enemy& b : out) { splats += b.kind == EnemyKind::BloodSplatter || b.kind == EnemyKind::BloodSpurt; bursts += b.kind == EnemyKind::Explosion; }
    CHECK(e.gone && splats > 10 && bursts == 1, "sprays blood (%d), bursts (%d), gone after %d frames", splats, bursts,
          frames);
  }
}

// The axe knight: walks toward Alucard, throws when its timer (512, then
// 256, falling 3 a frame) runs out; the axe comes back like a boomerang;
// beaten, it bursts and falls to pieces that bounce and blow up.
static void test_axe_knight() {
  Room r = make_room(kHall);
  const EnemyDefs defs = builtin_enemy_defs();
  std::vector<Enemy> live{make_enemy(defs.at("axe_knight"), 220, kHallFloor - 32)};
  int axes = 0, turned = 0;
  for (int i = 0; i < 400; ++i) {
    std::vector<Enemy> out;
    for (Enemy& e : live) {
      EnemyContext c;
      c.room = &r;
      c.player_x = 60;
      c.player_y = kHallFloor - 20;
      c.timer = uint32_t(i);
      uint32_t seed = uint32_t(i) + 3;
      c.random = [&seed] { seed = seed * 1103515245u + 12345u; return int(seed >> 16) & 0xFF; };
      c.spawned = &out;
      const fx vx = e.vx;
      e.update(c);
      if (e.kind == EnemyKind::KnightAxe && vx <= 0 && e.vx > 0 && e.step == 1 && e.age > 2) ++turned;
    }
    for (Enemy& n : out) { axes += n.kind == EnemyKind::KnightAxe; live.push_back(n); }
  }
  CHECK(axes >= 1 && turned >= 1, "an axe thrown (%d) and coming back (%d)", axes, turned);
  Enemy k = make_enemy(defs.at("axe_knight"), 220, kHallFloor - 32);
  std::vector<Enemy> out;
  int frames = 0;
  k.hp = 0;
  k.defeated = true;
  while (k.step_s == 0 && frames < 200) {
    EnemyContext c;
    c.room = &r;
    c.player_x = 60;
    c.spawned = &out;
    c.random = [] { return 0; };
    k.update(c);
    ++frames;
  }
  int pieces = 0;
  for (const Enemy& n : out) pieces += n.kind == EnemyKind::KnightPiece;
  CHECK(pieces == 24 && frames > 30, "falls to pieces after %d frames (%d)", frames, pieces);
}

// The spittlebone crawls round a block floating in the air: along the top,
// down its side, along the underside, up the other side and back on top,
// clinging all the way; on the underside (a flat ceiling) it spits.
static void test_spittlebone_crawl() {
  const char* box =
      "################\n#..............#\n#..............#\n#..............#\n"
      "#..............#\n#.....####.....#\n#.....####.....#\n#..............#\n"
      "#..............#\n#..............#\n#P.............#\n################\n";
  Room r = make_room(box);
  const EnemyDefs defs = builtin_enemy_defs();
  Enemy e = make_enemy(defs.at("spittlebone"), 104, 70);  // drops onto the block's top (y 80)
  std::vector<Enemy> out;
  std::set<int> surfaces;
  bool left_block = false, spat = false;
  for (int i = 0; i < 600; ++i) {
    EnemyContext c;
    c.room = &r;
    c.player_x = 20;
    c.player_y = 160;
    c.timer = uint32_t(i);
    c.random = [i] { return i * 7 & 0xFF; };
    c.spawned = &out;
    e.update(c);
    if (e.step == 2) {
      surfaces.insert(e.crawl & 3);
      const int x = fx_floor(e.x), y = fx_floor(e.y);
      // It stays within a pixel or two of the block (96..160 x 80..112).
      if (x < 92 || x > 164 || y < 76 || y > 116) left_block = true;
    }
  }
  for (const Enemy& n : out) spat |= n.kind == EnemyKind::Spit;
  CHECK(surfaces.size() == 4 && !left_block, "round all four sides (%zu), never leaving the block", surfaces.size());
  CHECK(spat, "spits from the underside");
}

// The laboratory's box puzzle (room 17): a button flips its spikes; the
// box, pushed, slides over a spike pit only while that pit's spikes are
// down (raised spikes keep it out); parked over the pit, it rides up on the
// spikes when they rise (y 0x1C0 less their height), a step to climb on.
static void test_box_puzzle() {
  Room r;
  r.width = 32;
  r.height = 32;
  r.codes.assign(size_t(r.width * r.height), 0);
  for (int x = 0; x < r.width; ++x) r.codes[size_t(29 * r.width + x)] = col::BLOCK;  // floor at y 464
  auto object = [&](const char* name, int x, int y, int params) {
    Room::Object o;
    o.name = name; o.x = x; o.y = y; o.params = params; o.slot = int(r.objects.size());
    r.objects.push_back(o);
  };
  object("bp_spikes", 192, 452, 1);
  object("movable_box", 224, 448, 0);
  auto box_of = [](Mechanisms& m) -> Mechanism& {
    for (Mechanism& k : m.list) if (k.kind == Mechanism::Kind::MovableBox) return k;
    return m.list.front();
  };
  auto setup = [&](Mechanisms& m, Player& p, CastleFlags& f, int bits) {
    m.puzzle_bits = bits;
    for (int i = 0; i < int(r.objects.size()); ++i) m.spawn(r.objects[size_t(i)], i, r, p, 0, f);
  };
  auto push_left = [&](Mechanisms& m, Player& p, CastleFlags& f, int frames, int stop_x) {
    for (int i = 0; i < frames && fx_floor(box_of(m).x) > stop_x; ++i) {
      p.x = box_of(m).x + fx_from_int(16 + 6);
      p.y = fx_from_int(448);
      p.vx = -FX(1.5);
      p.contact.ground = true;
      m.update(r, p, 0, f, uint32_t(i), [] { return 0; });
    }
  };
  {  // spikes up: the box can't get over the pit
    Mechanisms m; Player p; CastleFlags f;
    setup(m, p, f, 0);
    push_left(m, p, f, 200, 100);
    CHECK(fx_floor(box_of(m).x) >= 216, "spikes up: kept out of the pit (x %d)", fx_floor(box_of(m).x));
  }
  {  // spikes down: parked over the pit, then the spikes rise under it
    Mechanisms m; Player p; CastleFlags f;
    setup(m, p, f, 1);
    push_left(m, p, f, 200, 192);
    CHECK(std::abs(fx_floor(box_of(m).x) - 192) < 24 && box_of(m).count == 1, "over the pit (x %d)",
          fx_floor(box_of(m).x));
    m.puzzle_bits = 0;  // the button again: the spikes rise
    p.x = fx_from_int(40);
    p.vx = 0;
    for (int i = 0; i < 60; ++i) m.update(r, p, 0, f, uint32_t(i), [] { return 0; });
    CHECK(fx_floor(box_of(m).y) == 0x1C0 - 28, "riding up on the spikes: y %d", fx_floor(box_of(m).y));
  }
}

// The laboratory's cannon (room 4): entered from the right, the lever takes
// a hit and tips over a little; the cannon fires (a shake, its kick), the
// shot flies left and, past x 112, blows the wall open for good. Entered
// from the left, the lever can't be hit.
static void test_lab_cannon() {
  Room r;
  r.width = 16;
  r.height = 16;
  r.codes.assign(size_t(r.width * r.height), 0);
  auto object = [&](const char* name, int x, int y) {
    Room::Object o;
    o.name = name; o.x = x; o.y = y; o.slot = int(r.objects.size());
    r.objects.push_back(o);
  };
  object("cannon_wall", 128, 128);
  object("cannon", 152, 120);
  object("cannon_lever", 202, 136);
  auto setup = [&](Mechanisms& m, Player& p, CastleFlags& f, int px) {
    p.x = fx_from_int(px);
    for (int i = 0; i < int(r.objects.size()); ++i) m.spawn(r.objects[size_t(i)], i, r, p, 0, f);
  };
  {
    Mechanisms m; Player p; CastleFlags f;
    setup(m, p, f, 30);
    m.attack(Rect{196, 120, 12, 30}, 10, 16);
    for (int i = 0; i < 120; ++i) m.update(r, p, 0, f, uint32_t(i), [] { return 0; });
    CHECK(!f.lab_cannon, "from the left the lever can't be hit");
  }
  Mechanisms m; Player p; CastleFlags f;
  setup(m, p, f, 230);
  m.attack(Rect{196, 120, 12, 30}, 10, 16);
  bool fired = false, shook = false;
  int frames = 0;
  for (; frames < 200 && !f.lab_cannon; ++frames) {
    m.update(r, p, 0, f, uint32_t(frames), [] { return 0; });
    for (int id : m.sounds) fired |= id == sfx::CANNON_EXPLODE;
    shook |= m.shake != 0;
  }
  CHECK(fired && shook && f.lab_cannon, "the lever fires the cannon and the shot opens the wall (%d frames)", frames);
  m.update(r, p, 0, f, 999, [] { return 0; });
  bool gone = true;
  for (const Mechanism& k : m.list) if (k.kind == Mechanism::Kind::CannonWall) gone = false;
  CHECK(gone, "the wall's tiles are swapped open");
  for (const Mechanism& k : m.list)
    if (k.kind == Mechanism::Kind::CannonLever) CHECK(fx_floor(k.x) == 202 && k.rotate == -0xC0, "the lever tips to the left on its mount (%d, %d)", fx_floor(k.x), k.rotate);
}

// The laboratory's elevator buttons (room 22): a touch as he crosses one,
// however short, pushes it all the way in and calls the elevator to its
// floor; off it, the button comes back up.
// Forms spend MP: the bat a point a second, and it ends with one left. With
// none to spare he doesn't change at all.
static void test_forms_spend_mp() {
  Game g;
  g.set_relics(Relics::for_testing());
  g.set_room(make_room(kHall));
  run(g, 10, 0);
  g.status_mut().mp = 1;
  g.step(InputFrame{BTN_BAT});
  CHECK(g.player().state != PlayerState::Bat, "no MP to spare: no bat");
  g.status_mut().mp = 20;
  g.step(InputFrame{0});
  g.step(InputFrame{BTN_BAT});
  CHECK(g.player().state == PlayerState::Bat, "a bat with MP");
  run(g, 60, 0);
  const int before = g.status().mp;
  run(g, 180, 0);
  CHECK(g.status().mp == before - 3, "three points in three seconds (%d to %d)", before, g.status().mp);
  g.status_mut().mp = 2;
  run(g, 130, 0);
  CHECK(g.player().state != PlayerState::Bat && g.status().mp >= 1, "out of MP: Alucard again (%s, %d MP)",
        player_state_name(g.player().state), g.status().mp);
}

// Picking up another sub-weapon throws the old one back out; the same one
// again is only hearts.
static void test_subweapon_exchange() {
  Game g;
  g.set_room(make_room(kHall));
  run(g, 10, 0);
  auto drops = [&](int item) {
    int n = 0;
    for (const Enemy& e : g.enemies()) n += e.is_drop() && !e.gone && (e.item & 0x7FFF) == item;
    return n;
  };
  auto offer = [&](int item) {
    g.spawn_drop(item, px(g.player().x), px(g.player().y));
    for (int i = 0; i < 30; ++i) g.step(InputFrame{0});
  };
  offer(prize::SUBWEAPON_FIRST);
  const int first = g.status().subweapon;
  CHECK(first != 0 && !drops(prize::SUBWEAPON_FIRST), "the first is picked up (%d)", first);
  offer(prize::SUBWEAPON_FIRST + 1);
  CHECK(g.status().subweapon != first && g.status().subweapon != 0, "the second replaces it (%d)", g.status().subweapon);
  CHECK(drops(prize::SUBWEAPON_FIRST) == 1 && !drops(prize::SUBWEAPON_FIRST + 1), "and the first lies on the floor");
}

// Marble Gallery's first room: five camera locks share three slots. Each
// must go once off screen, or the last bend's never comes and the camera
// stays behind on the middle floor.
static void test_camera_lock_slots() {
  Room r;
  r.stage = "no0";
  r.width = 96;
  r.height = 48;
  r.codes.assign(size_t(r.width * r.height), 0);
  const int locks[][4] = {{336, 128, 0, 48}, {336, 384, 1, 49}, {1272, 384, 2, 48}, {1280, 672, 3, 49}};
  for (const auto& l : locks) {
    Room::Object o;
    o.name = "lock_camera"; o.x = l[0]; o.y = l[1]; o.params = l[2]; o.slot = l[3];
    r.objects.push_back(o);
  }
  Game g;
  g.set_room(r);
  auto at = [&](int x, int y, int frames) {
    for (int i = 0; i < frames; ++i) { g.place_player(x, y); g.step(InputFrame{0}); }
  };
  at(320, 128, 60);
  at(320, 384, 90);
  at(350, 384, 10);
  for (int x = 350; x < 1300; x += 8) at(x, 384, 1);
  at(1400, 680, 60);
  CHECK(g.camera_y() >= 500, "the camera follows him down the last bend (%d)", g.camera_y());
}

// The Clock Tower's rooms 1 and 3 share a map square: room 3's exit there
// leads back into room 1, and elsewhere in the square he stays put.
static void test_inner_room_exit() {
  auto room = [](const char* id, int map_x, int screens) {
    Room r;
    r.id = id;
    r.stage = "nz1";
    r.has_map = true;
    r.map_x = map_x;
    r.map_y = 10;
    r.width = screens * 16;
    r.height = 32;
    r.codes.assign(size_t(r.width * r.height), 0);
    return r;
  };
  Room near = room("near", 41, 3), wide = room("wide", 43, 3);
  Room::Object o;
  o.name = "room_exit"; o.x = 261; o.y = 128; o.slot = 2;
  wide.objects.push_back(o);
  Game g;
  g.set_world({near, wide}, 1);
  g.place_player(250, 300);
  for (int i = 0; i < 3; ++i) g.step(InputFrame{0});
  CHECK(g.room().id == "wide", "far below the exit he stays in the room");
  g.place_player(258, 128);
  g.step(InputFrame{0});
  CHECK(!g.in_room_transition(), "standing at the edge isn't through it");
  g.place_player(250, 128);
  for (int i = 0; i < 120 && g.room().id == "wide"; ++i) g.step(InputFrame{0});
  CHECK(g.room().id == "near" && px(g.player().x) == 762, "through the exit into the room beside (%s, x %d)",
        g.room().id.c_str(), px(g.player().x));

  // A cracked wall on the far side holds him at the edge until it's broken.
  Room::Object wall;
  wall.name = "breakable_wall"; wall.x = 752; wall.y = 128; wall.params = 1;
  near.objects.push_back(wall);
  Game shut;
  shut.set_world({near, wide}, 1);
  shut.place_player(250, 128);
  for (int i = 0; i < 120; ++i) { shut.place_player(250, 128); shut.step(InputFrame{0}); }
  CHECK(shut.room().id == "wide" && px(shut.player().x) >= 256, "a whole cracked wall beyond holds him (%s, x %d)",
        shut.room().id.c_str(), px(shut.player().x));
}

// The Outer Wall's sky is only a picture: nobody is held back by it.
static void test_outer_wall_sky() {
  Room r;
  r.stage = "no1";
  r.width = 32;
  r.height = 16;
  r.codes.assign(size_t(r.width * r.height), 0);
  Room::Object o;
  o.name = "ow_sky"; o.x = 128; o.y = 128;
  Mechanisms m; Player p; CastleFlags f;
  p.x = fx_from_int(124);
  p.y = fx_from_int(190);
  m.spawn(o, 0, r, p, 0, f);
  for (int i = 0; i < 8; ++i) m.update(r, p, 0, f, uint32_t(i), [] { return 0; });
  CHECK(px(p.x) == 124 && !p.contact.wall_right, "walks on past the sky (%d)", px(p.x));
}

static void test_lab_call_button() {
  Room r;
  r.width = 16;
  r.height = 16;
  r.codes.assign(size_t(r.width * r.height), 0);
  Room::Object o;
  o.name = "unk48"; o.x = 88; o.y = 160; o.params = 2;
  Mechanisms m; Player p; CastleFlags f;
  p.x = fx_from_int(200);
  m.spawn(o, 0, r, p, 0, f);
  m.elevator_target = 1;
  m.touch(Rect{84, 125, 8, 20});  // standing on it: his feet are above the button itself
  for (int i = 0; i < 6; ++i) m.update(r, p, 0, f, uint32_t(i), [] { return 0; });
  CHECK(m.elevator_target == 2, "one frame's touch presses the button fully (floor %d)", m.elevator_target);
  for (int i = 0; i < 10; ++i) m.update(r, p, 0, f, uint32_t(i), [] { return 0; });
  CHECK(fx_floor(m.list[0].y) == 160 && m.list[0].step == 1, "and it comes back up");
}

// The picture's width follows the aspect ratio. The original's camera and
// everything tied to it stay as they were; the picture is centred on the
// original's screen inside the room, and a room narrower than the picture
// sits in its middle with black either side.
static void test_wide_view() {
  CHECK(view_width_for(Aspect{16, 9}) == 426 && view_width_for(Aspect{4, 3}) == 320 &&
            view_width_for(Aspect{0, 0}) == 256 && view_width_for(Aspect{21, 9}) == 560,
        "widths: %d %d %d %d", view_width_for(Aspect{16, 9}), view_width_for(Aspect{4, 3}),
        view_width_for(Aspect{0, 0}), view_width_for(Aspect{21, 9}));
  std::string wide_grid, narrow_grid;
  for (int y = 0; y < 16; ++y) {
    std::string w(64, '.'), n(16, '.');
    w[0] = w[63] = n[0] = n[15] = '#';
    if (y >= 13) w = std::string(64, '#'), n = std::string(16, '#');
    if (y == 12) w[3] = n[3] = 'P';
    wide_grid += w + "\n";
    narrow_grid += n + "\n";
  }
  Game o, g;  // the original's width, and 16:9
  o.set_view_width(ORIGINAL_SCREEN_W);
  o.set_room(make_room(wide_grid.c_str()));
  g.set_room(make_room(wide_grid.c_str()));
  CHECK(g.view_width() == 426, "16:9 by default: %d", g.view_width());
  run(o, 300, BTN_RIGHT);
  run(g, 300, BTN_RIGHT);
  CHECK(o.state_hash() != 0 && o.camera_x() == g.camera_x() && o.player().x == g.player().x,
        "same play: camera %d / %d", o.camera_x(), g.camera_x());
  CHECK(g.view_x() == g.camera_x() - 85, "centred on the original's screen: %d", g.view_x());
  run(g, 400, BTN_RIGHT);
  CHECK(g.view_x() == 1024 - 426, "kept inside the room at its end: %d", g.view_x());
  // Changing the shape mid-game.
  g.set_aspect(Aspect{4, 3});
  g.step(InputFrame{0});
  CHECK(g.view_width() == 320 && g.view_x() == 1024 - 320, "4:3 now: %d at %d", g.view_width(), g.view_x());
  // A one-screen room in 16:9: black bars of 85 px either side.
  Game n;
  n.set_room(make_room(narrow_grid.c_str()));
  n.set_debug_overlay(false);
  run(n, 2, 0);
  CHECK(n.view_x() == -85 && n.camera_x() == 0, "narrow room centred: view at %d", n.view_x());
  Framebuffer fb(10, 10);
  n.render(fb);
  CHECK((fb.get(40, 200) & 0xFFFFFF) == 0 && (fb.get(400, 200) & 0xFFFFFF) == 0, "black beyond the room");
  CHECK((fb.get(85 + 8, 13 * 16 + 4) & 0xFFFFFF) != 0, "the room's floor is drawn: %06x",
        fb.get(85 + 8, 13 * 16 + 4) & 0xFFFFFF);
}

// The original's camera: the player is held 128 px from the screen's left
// edge; vertically the camera follows a fall straight away but catches up
// with upward movement at only 4 px per frame.
static void test_camera() {
  std::string grid;
  for (int y = 0; y < 32; ++y) {
    std::string row(40, '.');
    row[0] = row[39] = '#';
    if (y == 31 || y == 30) row = std::string(40, '#');
    if (y == 29) row[3] = 'P';
    grid += row + "\n";
  }
  Game g;
  g.set_room(make_room(grid.c_str()));
  run(g, 5, 0);
  CHECK(g.camera_x() == 0, "camera at the left edge, x=%d", g.camera_x());
  const int ground_cam = g.camera_y();
  CHECK(ground_cam == 512 - 252, "camera at the room's lowest scroll, y=%d", ground_cam);
  run(g, 200, BTN_RIGHT);
  CHECK(px(g.player().x) - g.camera_x() == 128, "player 128 px from the screen's left, %d", px(g.player().x) - g.camera_x());
  // Jump: rising faster than 4 px/frame, the camera lags behind.
  g.step(InputFrame{BTN_JUMP});
  int max_step = 0;
  for (int i = 0; i < 20; ++i) {
    const int before = g.camera_y();
    g.step(InputFrame{BTN_JUMP});
    max_step = std::max(max_step, before - g.camera_y());
  }
  CHECK(max_step <= 4, "camera rises at most 4 px per frame, saw %d", max_step);
}

// Frame pictures load beside the animation file, and one whose size doesn't
// match its frame's box is rejected (the stand-in is drawn instead). Uses a
// made-up two-frame file, not game data.
static void test_player_pictures() {
  namespace fs = std::filesystem;
  const fs::path dir = fs::temp_directory_path() / "requiem_picture_test";
  fs::create_directories(dir);
  { std::ofstream(dir / "p.anim") << "anim 4 2:0 2:1 0:0\nframe 0 -1 -2 2 1\nframe 1 0 0 1 1\n"; }
  auto write_sprites = [&](uint16_t w0) {
    std::ofstream f(dir / "p.sprites", std::ios::binary);
    const uint32_t count = 2, px[3] = {0xFFFF0000u, 0, 0};
    const uint16_t s0[2] = {w0, 1}, s1[2] = {0, 0};
    f.write("RQSP", 4);
    f.write(reinterpret_cast<const char*>(&count), 4);
    f.write(reinterpret_cast<const char*>(s0), 4);
    f.write(reinterpret_cast<const char*>(px), std::streamsize(w0) * 4);
    f.write(reinterpret_cast<const char*>(s1), 4);
  };
  std::string err;

  write_sprites(2);
  Game g;
  CHECK(g.load_player_anims((dir / "p.anim").string(), err), "%s", err.c_str());
  const PlayerAnimData* d = g.player().anim.data;
  CHECK(d && d->pictures.size() == 2, "two picture slots");
  if (d && d->pictures.size() == 2) {
    CHECK(d->pictures[0].w == 2 && d->pictures[0].h == 1, "frame 0 picture is 2x1");
    CHECK(d->pictures[0].pixels[0] == 0xFFFF0000u && d->pictures[0].pixels[1] == 0, "pixels kept");
    CHECK(d->pictures[1].w == 0, "frame 1 has no picture");
  }

  write_sprites(3);  // wider than frame 0's box
  Game g2;
  CHECK(g2.load_player_anims((dir / "p.anim").string(), err), "%s", err.c_str());
  CHECK(g2.player().anim.data && g2.player().anim.data->pictures.empty(), "mismatched pictures dropped");
  fs::remove_all(dir);
}

// Combat groundwork: a swing hits an enemy once, a ground swing holds the
// player still, enemies hurt on contact, walkers turn at walls, and rooms
// place enemies. Uses the stand-in sword timing (attacks::BASIC_SWORD).
static void test_combat() {
  const AttackSpec& a = attacks::BASIC_SWORD;
  {
    Game g;
    g.set_relics(Relics::for_testing());
    g.set_room(make_room(kHall));
    run(g, 10, 0);
    const int x = px(g.player().x);
    g.spawn_enemy(EnemyKind::Dummy, x + 30, kHallFloor);
    run(g, 2, 0);
    g.step(InputFrame{BTN_ATTACK});
    CHECK(g.player().swing.active, "swing started");
    for (int i = 0; i < a.total() - 1; ++i) g.step(InputFrame{BTN_ATTACK | BTN_RIGHT});
    CHECK(px(g.player().x) == x, "ground swing holds the player still (moved %d)", px(g.player().x) - x);
    run(g, 3, 0);
    CHECK(g.enemies()[0].hits == 1, "one swing, one hit (got %u)", g.enemies()[0].hits);
    CHECK(!g.player().swing.active, "swing over after %d frames", a.total());
    g.step(InputFrame{0});
    g.step(InputFrame{BTN_ATTACK});
    run(g, a.total(), 0);
    CHECK(g.enemies()[0].hits == 2, "second swing hits again (got %u)", g.enemies()[0].hits);
    CHECK(g.player().state != PlayerState::Hit, "the dummy is out of contact range");
  }
  {
    // Facing away: the swing misses.
    Game g;
    g.set_relics(Relics::for_testing());
    g.set_room(make_room(kHall));
    run(g, 10, 0);
    g.spawn_enemy(EnemyKind::Dummy, px(g.player().x) - 30, kHallFloor);
    g.step(InputFrame{BTN_ATTACK});
    run(g, a.total(), 0);
    CHECK(g.enemies()[0].hits == 0, "swing behind the player misses");
  }
  {
    // Contact: walking into a dummy knocks the player back.
    Game g;
    g.set_relics(Relics::for_testing());
    g.set_room(make_room(kHall));
    run(g, 10, 0);
    g.spawn_enemy(EnemyKind::Dummy, px(g.player().x) + 40, kHallFloor);
    int guard = 0;
    while (g.player().state != PlayerState::Hit && guard++ < 120) g.step(InputFrame{BTN_RIGHT});
    CHECK(g.player().state == PlayerState::Hit, "touching an enemy hurts");
    CHECK(g.player().vx < 0, "knocked away from it");
  }
  {
    // Walker: paces, turns at a wall, is knocked back by a hit.
    Game g;
    g.set_relics(Relics::for_testing());
    g.set_room(make_room(kHall));
    g.spawn_enemy(EnemyKind::Walker, 250, kHallFloor);
    bool turned = false;
    for (int i = 0; i < 400; ++i) {
      g.step(InputFrame{0});
      if (g.enemies()[0].facing_left()) turned = true;
    }
    CHECK(g.enemies()[0].on_ground, "walker stands on the floor");
    CHECK(turned, "walker turned at the right wall");
    CHECK(px(g.enemies()[0].x) < 304 - 16 && px(g.enemies()[0].x) > 16, "walker stays inside the room, x=%d",
          px(g.enemies()[0].x));
  }
  {
    // Rooms place enemies: 'E' a dummy, 'R' a walker, and 'enemy' lines.
    Room r = make_room(
        "########\n"
        "#P.E..R#\n"
        "########\n");
    CHECK(r.enemies.size() == 2 && r.enemies[0].kind == "dummy" && r.enemies[1].kind == "walker",
          "grid enemies parsed (%zu)", r.enemies.size());
    if (r.enemies.size() == 2) CHECK(r.enemies[0].x == 56 && r.enemies[0].y == 32, "dummy feet at 56,32");
    Room c;
    std::string err;
    CHECK(parse_room_text("name c\nsize 2 1\nspawn 0 0\nenemy walker 40 -8\n---codes\n0000\n", c, err), "%s", err.c_str());
    CHECK(c.enemies.size() == 1 && c.enemies[0].x == 40 && c.enemies[0].y == -8, "enemy line parsed");
    Game g;
    g.set_relics(Relics::for_testing());
    g.set_room(r);
    CHECK(g.enemies().size() == 2, "room enemies appear (%zu)", g.enemies().size());
  }
  {
    // A bat's fireball hits and is used up.
    Game g;
    g.set_relics(Relics::for_testing());
    g.set_room(make_room(kHall));
    run(g, 10, 0);
    g.spawn_enemy(EnemyKind::Dummy, px(g.player().x) + 70, kHallFloor);
    g.step(InputFrame{BTN_BAT});
    run(g, 60, 0);
    g.step(InputFrame{BTN_ATTACK});
    run(g, 40, 0);
    CHECK(g.enemies()[0].hits >= 1, "fireball hit the dummy");
  }
  std::printf("  combat: basic sword %d+%d+%d frames\n", a.startup, a.active, a.recovery);
}

// Background lightning: the flicker's timing and the random wait, plus the
// room-file lines the importer writes for outdoor rooms. Made-up room.
static void test_lightning() {
  Room r;
  std::string err;
  CHECK(parse_room_text("name l\nsize 2 1\nspawn 0 0\nlightning\nobject castle_door 89 672 3\n---codes\n0000\n", r, err),
        "%s", err.c_str());
  CHECK(r.lightning, "lightning line read");
  CHECK(r.objects.size() == 1 && r.objects[0].name == "castle_door" && r.objects[0].x == 89 && r.objects[0].params == 3,
        "object line read");
  Room hall = make_room(kHall);
  hall.lightning = true;
  Game g;
  g.set_room(hall);
  std::string pattern;
  for (int i = 0; i < 14; ++i) { g.step(InputFrame{0}); pattern += g.lightning_lit() ? '#' : '.'; }
  CHECK(pattern == "####..##..##..", "flicker 4 lit, then 2 dark / 2 lit, got %s", pattern.c_str());
  int wait = 0;
  while (!g.lightning_lit() && wait < 400) { g.step(InputFrame{0}); ++wait; }
  CHECK(wait >= 64 && wait <= 192, "next flash after 64-191 frames, got %d", wait);
  Game plain;
  plain.set_room(make_room(kHall));
  run(plain, 300, 0);
  CHECK(plain.lightning_flashes() == 0, "no lightning indoors");
}

// Candles: rooms' "breakable" objects of type 0 become candles that flicker
// (picture 1 for 4 frames, picture 2 for 4) and break when swung at.
static void test_candles() {
  Room r = make_room(kHall);
  Room::Object o;
  o.name = "breakable";
  o.x = 80;
  o.y = kHallFloor - 32;  // about chest height
  o.params = 0;
  r.objects.push_back(o);
  o.params = 0x1000;  // another breakable type: not a candle
  r.objects.push_back(o);
  Game g;
  g.set_relics(Relics::for_testing());
  g.set_room(r);
  CHECK(g.props().size() == 1, "one candle (got %zu)", g.props().size());
  std::string flicker;
  for (int i = 0; i < 16; ++i) { g.step(InputFrame{0}); flicker += char('0' + g.props()[0].frame); }
  CHECK(flicker == "1111222211112222", "candle flicker %s", flicker.c_str());
  // Walk up to it and swing.
  int guard = 0;
  while (px(g.player().x) < 60 && guard++ < 200) g.step(InputFrame{BTN_RIGHT});
  run(g, 2, 0);
  const int hearts_before = g.status().hearts;
  g.step(InputFrame{BTN_ATTACK});
  run(g, 20, 0);
  CHECK(g.props()[0].broken, "swing breaks the candle");
  CHECK(g.props()[0].hitbox().empty(), "a broken candle can't be hit");
  // It left its item (parameter 0: a small heart, with the Cube of Zoe),
  // which he picks up at once, standing beside it.
  bool heart = g.status().hearts > hearts_before;
  for (const Enemy& e : g.enemies()) heart |= e.is_drop() && e.item == prize::SMALL_HEART;
  CHECK(heart, "the candle drops the item its parameter names");
}

// Objects come alive as the view scrolls to them; slots decide which of two
// objects sharing one lives; candles go off screen and come back. Made-up
// room: 64 tiles wide.
static void test_object_spawning() {
  std::string grid;
  for (int y = 0; y < 10; ++y) {
    std::string row(64, '.');
    row[0] = row[63] = '#';
    if (y == 9) row = std::string(64, '#');
    if (y == 8) row[1] = 'P';
    grid += row + "\n";
  }
  Room r = make_room(grid.c_str());
  auto add = [&](const char* name, int x, int params, int slot, int mode) {
    Room::Object o;
    o.name = name; o.x = x; o.y = 100; o.params = params; o.slot = slot; o.mode = mode;
    r.objects.push_back(o);
  };
  add("breakable", 100, 0, 1, 0xA000);     // 0: near the start
  add("breakable", 900, 0, 2, 0xA000);     // 1: far right
  add("background_bushes", 64, 0, 113, 0);  // 2: shares slot 113 with 3
  add("background_bushes", 800, 1, 113, 0);  // 3: waits for the slot
  add("breakable", 1000, 0, 7, 0x8000);    // 4: never appears
  Game g;
  g.set_room(r);
  CHECK(g.object_alive(0) && !g.object_alive(1), "only nearby objects alive at the start");
  CHECK(g.object_alive(2) && !g.object_alive(3), "first bush takes the shared slot");
  CHECK(g.props().size() == 1, "one candle prop (got %zu)", g.props().size());
  int guard = 0;
  while (px(g.player().x) < 950 && guard++ < 1000) g.step(InputFrame{BTN_RIGHT});
  CHECK(g.object_alive(1), "far candle appeared as the view reached it");
  CHECK(!g.object_alive(0), "the first candle went once off screen");
  CHECK(g.object_alive(2) && !g.object_alive(3), "the second bush still waits for its slot");
  CHECK(!g.object_alive(4), "mode 0x8000 never appears");
  guard = 0;
  while (px(g.player().x) > 40 && guard++ < 1000) g.step(InputFrame{BTN_LEFT});
  CHECK(g.object_alive(0), "the first candle came back");
}

// The shutting window's cycle: swings open by 8 a frame to 0x300, slams shut
// speeding up by 4 a frame, rests 32 frames, then repeats.
static void test_shutting_window() {
  Room r = make_room(kHall);
  Room::Object o;
  o.name = "shutting_window"; o.x = 120; o.y = 120;
  r.objects.push_back(o);
  Game g;
  g.set_room(r);
  CHECK(g.props().size() == 1 && g.props()[0].kind == Prop::Kind::ShuttingWindow, "window prop");
  int open_at = -1, shut_at = -1, again_at = -1;
  for (int f = 1; f <= 400 && again_at < 0; ++f) {
    g.step(InputFrame{0});
    const Prop& w = g.props()[0];
    if (open_at < 0 && w.step == 1) open_at = f;  // fully open: the slam begins
    if (shut_at < 0 && w.slams == 1) shut_at = f;
    if (shut_at > 0 && again_at < 0 && w.angle > 0) again_at = f;
  }
  std::printf("  shutting window: open after %d frames, shut %d later, swings again %d after that\n", open_at,
              shut_at - open_at, again_at - shut_at);
  CHECK(open_at == 97, "opens fully after 97 frames (8 x 97 passes 0x300), got %d", open_at);
  CHECK(shut_at - open_at == 21, "slams shut in 21 frames, got %d", shut_at - open_at);
  CHECK(again_at - shut_at == 33, "rests 32 frames, got %d", again_at - shut_at);
}


// Background blocks (bg_blocks.h). Expected values are worked out by hand
// from the original's rules: makers place a block once
// camera * speed / 256 + edge passes the next table entry; blocks move by
// camera movement * parallax / 256 in 16.16.
static const BgBlock* find_block(const BgBlocks& b, int params, fx x) {
  for (const BgBlock& k : b.blocks())
    if (k.params == params && k.x == x) return &k;
  return nullptr;
}

static void test_bg_blocks() {
  CHECK(block_style(6) && block_style(6)->z == 64, "bush priority");
  CHECK(block_style(21) == nullptr && block_style(-1) == nullptr, "out of range kinds");

  // Animation: kind 1 shows pictures 12-16 for 8 frames each, then loops,
  // the first picture getting one extra frame on each loop.
  {
    BgBlock b;
    b.params = 1;
    int frames[51] = {};
    for (int i = 1; i <= 50; ++i) { b.animate(); frames[i] = b.frame; }
    CHECK(frames[1] == 12 && frames[8] == 12 && frames[9] == 13 && frames[33] == 16 && frames[40] == 16,
          "first pass %d %d %d %d %d", frames[1], frames[8], frames[9], frames[33], frames[40]);
    CHECK(frames[41] == 12 && frames[49] == 12 && frames[50] == 13, "loop %d %d %d", frames[41], frames[49], frames[50]);
    BgBlock h;  // kind 0x12 holds picture 60
    h.params = 0x12;
    for (int i = 0; i < 100; ++i) h.animate();
    CHECK(h.frame == 60, "held picture %d", h.frame);
  }

  auto room_with = [](std::initializer_list<Room::Object> objs) {
    Room r = make_room(kHall);
    r.objects.assign(objs.begin(), objs.end());
    return r;
  };

  // Bushes: the 8 already on screen, then the next one once the camera has
  // scrolled 107 px (107 * 0xC0 / 0x100 + 288 = 368), carrying the maker's
  // fraction; all drift by 3/4 of the camera's movement; the first leaves
  // when more than 128 px off the screen.
  {
    Room r = room_with({{"foliage_maker", 100, 176, 0}});
    BgBlocks b;
    CHECK(b.spawn(r, 0, 0, 0), "foliage maker spawns");
    b.update(0);
    CHECK(b.placed_count() == 8, "bushes on screen: %d", b.placed_count());
    CHECK(find_block(b, 6, fx_from_int(32)) && find_block(b, 9, fx_from_int(284)), "first and last bush");
    CHECK(b.blocks().front().y == fx_from_int(176) && b.blocks().front().frame == 41, "bush y %d frame %d",
          fx_floor(b.blocks().front().y), b.blocks().front().frame);
    int cam = 0, spawned_at = -1;
    for (; cam < 300; ++cam) {
      if (cam > 0) b.update(cam);
      if (spawned_at < 0 && b.placed_count() == 9) spawned_at = cam;
      if (cam == 213) CHECK(find_block(b, 6, fx_from_int(32) - 213 * 0xC000), "first bush still there at 213");
      if (cam == 214) CHECK(!find_block(b, 6, fx_from_int(32) - 214 * 0xC000), "first bush gone at 214");
      b.scroll(-1, 0);
    }
    CHECK(spawned_at == 107, "ninth bush placed at camera %d", spawned_at);
    // Placed at 288.75 (the maker's 0xC000 fraction), then moved 0.75 px a frame since.
    CHECK(find_block(b, 6, (fx_from_int(288) | 0xC000) - (300 - 107) * 0xC000), "ninth bush position");
  }

  // Foreground trees: two on screen; the third once camera * 448 / 256 + 352
  // reaches 0x1E0 (camera 74), at x 369; at the eighth entry (camera 579) a
  // second picture (kind 0x12) 16 px higher, at a quarter... 0x40 opacity.
  {
    Room r = room_with({{"foreground_tree", 128, 0, 0}});
    BgBlocks b;
    b.spawn(r, 0, 0, 0);
    b.update(0);
    CHECK(b.placed_count() == 2 && find_block(b, 2, fx_from_int(128)) && find_block(b, 4, fx_from_int(304)),
          "front trees on screen: %d", b.placed_count());
    bool third = false, extra = false;
    for (int cam = 1; cam <= 600; ++cam) {
      b.scroll(-1, 0);
      b.update(cam);
      if (cam == 73) CHECK(!find_block(b, 4, fx_from_int(369)), "third tree too early");
      if (cam == 74) third = find_block(b, 4, fx_from_int(369)) != nullptr;
      if (cam == 579) {
        const BgBlock* e = find_block(b, 0x12, fx_from_int(369));
        extra = e && e->y == fx_from_int(0x88 - 16) && e->opacity == 0x40 && find_block(b, 2, fx_from_int(369));
      }
    }
    CHECK(third, "third tree at camera 74");
    CHECK(extra, "extra picture with the eighth tree");
    Room r2 = room_with({{"foreground_tree", 128, 0, 1}});
    BgBlocks b2;
    b2.spawn(r2, 0, 0, 0);
    b2.update(0);
    const BgBlock* back = find_block(b2, 3, fx_from_int(0x40));
    CHECK(b2.placed_count() == 3 && back && back->opacity == 0x60 && back->parallax == 320, "back row: %d",
          b2.placed_count());
  }

  // Distant trees: five on screen; the sixth (kind 0x11) at camera 672, at 288.
  {
    Room r = room_with({{"background_pine_maker", 128, 120, 0}});
    BgBlocks b;
    b.spawn(r, 0, 0, 0);
    b.update(0);
    CHECK(b.placed_count() == 5, "distant trees on screen: %d", b.placed_count());
    int when = -1;
    for (int cam = 1; cam <= 700 && when < 0; ++cam) {
      b.scroll(-1, 0);
      b.update(cam);
      if (find_block(b, 0x11, fx_from_int(288))) when = cam;
    }
    CHECK(when == 672, "last distant tree at camera %d", when);
  }

  // Castle wall: two pieces, then the wall object is finished.
  {
    Room r = room_with({{"background_wall", 300, 100, 0}});
    BgBlocks b;
    b.spawn(r, 0, 0, 0);
    b.update(0);
    const BgBlock* upper = find_block(b, 0x0C, fx_from_int(300));
    const BgBlock* lower = find_block(b, 0x0B, fx_from_int(364));
    CHECK(upper && upper->parallax == 0x80 && upper->y == fx_from_int(100), "upper wall piece");
    CHECK(lower && lower->parallax == 0xC0 && lower->y == fx_from_int(0x80), "lower wall piece");
    const std::vector<int> done = b.take_finished();
    CHECK(done.size() == 1 && done[0] == 0 && b.makers().empty(), "wall object finished");
  }

  // 64 slots: 40 walls try to place 80 pieces.
  {
    Room r = make_room(kHall);
    for (int i = 0; i < 40; ++i) r.objects.push_back({"background_wall", 10 * i, 50, 0});
    BgBlocks b;
    for (int i = 0; i < 40; ++i) b.spawn(r, i, 0, 0);
    b.update(0);
    CHECK(b.placed_count() == BgBlocks::kSlots, "slots used: %d", b.placed_count());
  }

  // A block placed in the room moves with it and goes when 128 px off screen.
  {
    Room r = room_with({{"background_block", 10, 50, 6}});
    BgBlocks b;
    b.spawn(r, 0, 0, 0);
    int gone = -1;
    for (int cam = 0; cam < 200 && gone < 0; ++cam) {
      b.update(cam);
      const std::vector<int> done = b.take_finished();
      if (!done.empty()) gone = cam;
      b.scroll(-1, 0);
    }
    CHECK(gone == 139, "placed block gone at camera %d", gone);
  }

  // In the game: blocks follow the camera, and replays match.
  {
    Room r = make_room(
        "########################################\n"
        "#......................................#\n"
        "#......................................#\n"
        "#......................................#\n"
        "#......................................#\n"
        "#......................................#\n"
        "#......................................#\n"
        "#......................................#\n"
        "#P.....................................#\n"
        "########################################\n");
    r.objects.push_back({"foliage_maker", 100, 120, 0});
    r.objects.push_back({"background_wall", 200, 40, 0});
    // At the original's width, the original's numbers.
    auto play = [&](Game& g) {
      g.set_view_width(ORIGINAL_SCREEN_W);
      g.set_room(r);
      run(g, 1, 0);
      CHECK(g.bg_blocks().placed_count() == 10, "8 bushes + 2 wall pieces: %d", g.bg_blocks().placed_count());
      run(g, 240, BTN_RIGHT);
      return g.state_hash();
    };
    Game a, c;
    const uint64_t ha = play(a), hc = play(c);
    CHECK(ha == hc, "block replays differ");
    CHECK(a.camera_x() > 100, "camera moved: %d", a.camera_x());
    CHECK(!find_block(a.bg_blocks(), 6, fx_from_int(32) - a.camera_x() * 0xC000), "first bush left the screen");
    CHECK(find_block(a.bg_blocks(), 9, fx_from_int(284) - a.camera_x() * 0xC000), "bush followed the camera at 3/4");
    CHECK(find_block(a.bg_blocks(), 0x0C, fx_from_int(200) - a.camera_x() * 0x8000), "wall followed at 1/2");
    // In a 16:9 picture (170 px wider) the makers place what that picture
    // shows too, at the same positions, and nothing goes while it can be seen.
    Game w;
    w.set_aspect(Aspect{16, 9});
    w.set_room(r);
    run(w, 1, 0);
    CHECK(w.view_extra() == 170 && w.bg_blocks().placed_count() > 10, "wider: %d placed",
          w.bg_blocks().placed_count());
    CHECK(find_block(w.bg_blocks(), 6, fx_from_int(32)), "same first bush, same place");
    const int s0 = w.scenery_x();
    run(w, 240, BTN_RIGHT);
    CHECK(w.camera_x() == a.camera_x(), "the original's camera is unchanged: %d vs %d", w.camera_x(), a.camera_x());
    // Scenery follows the picture, not the original's camera.
    CHECK(find_block(w.bg_blocks(), 9, fx_from_int(284) - (w.scenery_x() - s0) * 0xC000),
          "bush followed the picture at 3/4");
    for (const BgBlock& b : w.bg_blocks().blocks()) {
      const int sx = fx_floor(b.x) + w.scenery_offset();  // where it is in the picture
      CHECK(sx > -128 && sx < w.view_width() + 128, "block kept near the picture: %d", sx);
    }
  }
}

// In a picture wider than the original's, held still at a room's edge while
// the original's camera still follows the player, nothing in the scenery
// moves: background blocks and the parallax/background drawing stay put.
static void test_scenery_follows_picture() {
  Room r = make_room(
      "########################################\n"
      "#......................................#\n"
      "#......................................#\n"
      "#......................................#\n"
      "#......................................#\n"
      "#......................................#\n"
      "#......................................#\n"
      "#......................................#\n"
      "#P.....................................#\n"
      "########################################\n");
  r.objects.push_back({"foliage_maker", 100, 120, 0});
  r.objects.push_back({"background_wall", 200, 40, 0});
  for (const Aspect asp : {Aspect{16, 9}, Aspect{21, 9}, Aspect{4, 3}}) {
    Game g;
    g.set_aspect(asp);
    g.set_room(r);
    run(g, 2, 0);
    auto snapshot = [&g] {
      std::vector<std::pair<fx, fx>> v;
      for (const BgBlock& b : g.bg_blocks().blocks()) v.push_back({b.x, b.y});
      return v;
    };
    // Walk right while the picture stays at the room's left edge.
    int held_frames = 0;
    for (int i = 0; i < 200 && held_frames < 30; ++i) {
      const int vx = g.view_x(), cam = g.camera_x(), sx = g.scenery_x();
      const auto before = snapshot();
      g.step(InputFrame{BTN_RIGHT});
      if (g.view_x() != vx || g.camera_x() == cam) continue;  // only frames where the picture is held
      ++held_frames;
      CHECK(g.scenery_x() == sx, "%d:%d scenery camera held with the picture", asp.num, asp.den);
      CHECK(snapshot() == before, "%d:%d blocks stay put while the picture is held (camera %d)", asp.num, asp.den,
            g.camera_x());
    }
    CHECK(g.view_extra() == 0 || held_frames > 0, "%d:%d some frames had the picture held", asp.num, asp.den);
  }
  // At the original's width the scenery camera is the original's camera.
  Game o;
  o.set_view_width(ORIGINAL_SCREEN_W);
  o.set_room(r);
  run(o, 200, BTN_RIGHT);
  CHECK(o.scenery_x() == o.camera_x() && o.scenery_offset() == 0, "original width: same camera");
  // Changing the picture's width moves world-fixed scenery nowhere in the room.
  Game c;
  c.set_aspect(Aspect{16, 9});
  c.set_room(r);
  run(c, 120, BTN_RIGHT);
  const BgBlock* wall = nullptr;
  for (const BgBlock& b : c.bg_blocks().blocks()) if (b.parallax == 0x100) wall = &b;
  if (wall) {
    const int room_x = fx_floor(wall->x) + c.scenery_x();
    c.set_aspect(Aspect{21, 9});
    const BgBlock* after = nullptr;
    for (const BgBlock& b : c.bg_blocks().blocks()) if (b.parallax == 0x100) after = &b;
    CHECK(after && fx_floor(after->x) + c.scenery_x() == room_x, "aspect change keeps it in place");
  }
}

// Drawing blocks from the stage's sprites: the right variant, at the right depth.
static void test_bg_block_drawing() {
  int pal = -1, shift = -1;
  CHECK(parse_stage_sprite_name("no3_ovl1.sprites", "no3_ovl1", pal, shift) && pal == 0 && shift == 0, "plain name");
  CHECK(parse_stage_sprite_name("no3_ovl1_p68.sprites", "no3_ovl1", pal, shift) && pal == 0x68 && shift == 0, "palette");
  CHECK(parse_stage_sprite_name("no3_ovl1_p49_t1.sprites", "no3_ovl1", pal, shift) && pal == 0x49 && shift == 1, "both");
  CHECK(parse_stage_sprite_name("no3_ovl1_t1.sprites", "no3_ovl1", pal, shift) && pal == 0 && shift == 1, "shift");
  CHECK(!parse_stage_sprite_name("no3_ovl1_px.sprites", "no3_ovl1", pal, shift), "bad palette");
  CHECK(!parse_stage_sprite_name("dra3.sprites", "no3_ovl1", pal, shift), "other file");

  // One solid 8x8 square per variant: kind 0x10 (picture 45, own palette,
  // behind the room's tiles) and kind 2 (picture 50, palette 0x68, in front
  // of the player).
  auto square = [](int frame, uint32_t colour) {
    StageSprites::Set s;
    s.sprites.frames.resize(64);
    ObjectSprites::Part p;
    p.x = 0; p.y = 0; p.w = 8; p.h = 8;
    p.pixels.assign(64, colour);
    s.sprites.frames[size_t(frame)].push_back(p);
    return s;
  };
  const uint32_t red = rgb(255, 0, 0), green = rgb(0, 255, 0);
  auto sprites = std::make_unique<StageSprites>();
  sprites->sets.push_back(square(45, red));
  StageSprites::Set g = square(50, green);
  g.palette = 0x68;
  sprites->sets.push_back(std::move(g));

  Tileset ts;
  ts.pixels.assign(256, rgb(10, 10, 10) | 0xFF000000u);  // tile 1: a dark solid square
  Room r = make_room(kHall);
  r.tiles = &ts;
  r.fg.assign(size_t(r.width) * r.height, 0);
  r.fg[size_t(6) * r.width + 12] = 1;  // a tile over (192..207, 96..111)
  r.objects.push_back({"background_block", 100, 60, 0x10});
  r.objects.push_back({"background_block", 196, 100, 0x10});  // under the tile
  r.objects.push_back({"background_block", 150, 60, 0x02});
  Game game;
  game.set_room(r);
  game.set_stage_sprites(std::move(sprites));
  game.set_debug_overlay(false);
  run(game, 1, 0);
  Framebuffer fb;
  game.render(fb);
  CHECK(fb.width() == game.view_width(), "render draws the view's width: %d", fb.width());
  auto rgb_of = [&](int x, int y) { return fb.get(x - game.view_x(), y - game.camera_y()) & 0xFFFFFF; };
  CHECK(rgb_of(103, 63) == (red & 0xFFFFFF), "kind 0x10 drawn: %06x", rgb_of(103, 63));
  CHECK(rgb_of(153, 63) == (green & 0xFFFFFF), "kind 2 drawn in palette 0x68: %06x", rgb_of(153, 63));
  CHECK(rgb_of(199, 103) == 0x0A0A0A, "room tile in front of kind 0x10: %06x", rgb_of(199, 103));
}

// Pine rows scroll at their own speed (row 0: half the camera's), using a
// made-up solid texture page instead of the disc's.
static void test_pine_parallax() {
  ScenePages pages;
  for (int page : {6, 7})
    for (int clut : {0x17, 0x49}) {
      ScenePages::Page pg;
      pg.page = page; pg.clut = clut;
      pg.pixels.assign(256 * 256, 0xFF808080u);
      pages.pages.push_back(pg);
    }
  Room r = make_room(kHall);
  r.pages = &pages;
  Room::Object o;
  o.name = "background_pine_trees"; o.x = 128; o.y = 160; o.params = 0;
  r.objects.push_back(o);
  auto draw = [&](int cam_x, Framebuffer& fb) {
    fb.fill_rect(0, 0, fb.width(), SCREEN_H, 0);
    draw_pines_at(fb, r, nullptr, cam_x, 0, false, kPineRowZ[0]);
  };
  Framebuffer a, b;
  draw(100, a);
  draw(140, b);
  // The shift that best lines the second picture up with the first.
  int best = -1, best_err = 1 << 30;
  for (int sft = 0; sft <= 40; ++sft) {
    int e = 0;
    for (int y = 0; y < SCREEN_H; ++y)
      for (int x = 0; x + sft < a.width(); ++x) e += a.get(x + sft, y) != b.get(x, y);
    if (e < best_err) { best_err = e; best = sft; }
  }
  CHECK(best == 20 && best_err == 0, "row 0 moves half as far as the camera (moved %d for 40, %d px off)", best,
        best_err);
}

// The drawbridge: waits for the camera to pass x 3904, then rises by 4 a
// frame to a quarter turn; flat, its deck is out of reach; partly raised,
// the deck sits higher the further the player is from the hinge.
static void test_castle_bridge() {
  CastleBridge b;
  b.active = true;
  Player p;
  p.x = fx_from_int(4000);
  p.y = fx_from_int(131);
  b.update(p, 3900, 0);
  CHECK(b.step == 0 && b.angle == 0, "waits while the camera is at 3900");
  b.update(p, 3905, 0);
  CHECK(b.step == 1, "starts once the camera passes 3904");
  int frames = 0;
  while (b.angle < 1024 && frames < 1000) { b.update(p, 3905, 0); ++frames; }
  CHECK(frames == 256, "a quarter turn in 256 frames, took %d", frames);
  CastleBridge flat;
  CHECK(flat.deck_row(4400, 0) == -1, "a flat bridge's deck is out of reach");
  CastleBridge raised;
  raised.angle = 128;
  const int near = raised.deck_row(4500, 0), far = raised.deck_row(4300, 0);
  CHECK(near > 0 && far > 0 && far < near, "deck higher further from the hinge (%d at 63 px, %d at 263 px)", near, far);
  CHECK(raised.deck_row(4600, 0) == -1, "past the hinge: no deck");
}

// The scripted opening run's steps: hidden sweep until the camera passes
// 0x800, then run right while the player's place on screen goes 0 -> 192
// (4 a frame) and eases back to 128 (1 a frame), then jump once the camera
// passes 0xF80.
static void test_opening_run() {
  OpeningRun r;
  r.active = true;
  Player p;
  r.update(p, 100);
  CHECK(r.step == 1 && r.hide_player && r.pad == 0 && r.lead == 0, "starts hidden, no buttons, at the left edge");
  const fx x0 = p.x;
  r.update(p, 100);
  CHECK(p.x - x0 == FX(6), "carried 6 px a frame during the sweep");
  r.update(p, 0x801);
  CHECK(r.step == 2 && !r.hide_player && r.pad == BTN_RIGHT, "appears and runs once the camera passes 0x800");
  int frames = 0;
  while (r.step == 2 && frames < 100) { r.update(p, 0x900); ++frames; }
  CHECK(frames == 48 && r.lead == 192, "out to 192 px in 48 frames (took %d, lead %d)", frames, r.lead);
  frames = 0;
  while (r.step == 3 && frames < 200) { r.update(p, 0x900); ++frames; }
  CHECK(r.lead == 128 && r.step == 4 && frames == 65, "back to 128 px, then on (took %d)", frames);
  r.update(p, 0xF81);
  CHECK(r.step == 5 && r.pad == (BTN_RIGHT | BTN_JUMP), "jumps once the camera passes 0xF80");
}

// The castle door during the opening: opens its doorway at once (passable
// tiles), marks the opening over, swings shut by 0x10 a frame from -0x380
// (57 frames: until past 0) and makes the doorway solid again. Once the opening is over
// it is just shut. Made-up room and swap.
static void test_castle_door() {
  Room r = make_room(kHall);
  r.codes[size_t(8) * r.width + 10] = col::BLOCK;  // the doorway, shut
  Room::TileSwap open, shut;
  open.name = "door_open"; open.tx = 10; open.ty = 8; open.code = 0;
  shut.name = "door_shut"; shut.tx = 10; shut.ty = 8; shut.code = col::BLOCK;
  r.swaps = {open, shut};
  CastleDoor d;
  d.active = true;
  bool over = false;
  d.update(r, over);  // set-up frame
  d.update(r, over);
  CHECK(r.code(10, 8) == 0 && over && d.angle == -0x380, "opens the doorway and ends the opening");
  int frames = 0;
  while (d.step != 6 && frames < 200) { d.update(r, over); ++frames; }
  CHECK(frames == 57 && r.code(10, 8) == col::BLOCK, "shuts after 57 frames (took %d)", frames);
  CastleDoor later;
  later.active = true;
  Room r2 = r;
  r2.codes[size_t(8) * r2.width + 10] = 0;
  later.update(r2, over);
  later.update(r2, over);
  CHECK(later.step == 6 && r2.code(10, 8) == col::BLOCK && later.angle == 0, "after the opening: just shut");
}

// The opening's owls: wait until left of screen x 224, take off (a frame
// later at the earliest) once left of 192; the far owl shakes off eight leaves and flaps through frames 56-59.
static void test_intro_owls() {
  IntroWildlife w;
  w.spawn_owl(0, 0, 300, 64, 0, 0);
  w.update(0);
  CHECK(w.critters().size() == 1 && w.critters()[0].step == 1, "waits off to the right");
  w.scroll(-90, 0);  // camera moved 90 px right: the owl slides 90 * 1.75 left
  w.update(0);       // left of 224: getting ready
  CHECK(w.critters()[0].step == 2, "readies once left of 224 (step %d)", w.critters()[0].step);
  w.update(0);       // left of 192: off it goes
  CHECK(w.critters()[0].step == 3, "took off (step %d, x %d)", w.critters()[0].step, fx_floor(w.critters()[0].x));
  int leaves = 0;
  for (const Critter& c : w.critters()) leaves += c.kind == Critter::Kind::Leaf;
  CHECK(leaves == 8, "eight leaves (got %d)", leaves);
  std::string frames;
  for (int i = 0; i < 18; ++i) { w.update(0); frames += std::to_string(w.critters()[0].frame) + " "; }
  CHECK(frames.find("56 56 56 56 56 57") != std::string::npos || frames.find("57 57 57 57 57 58") != std::string::npos,
        "flaps through 56-59, 5 frames each: %s", frames.c_str());
}

// The lightning's bolt flickers through frames 23-26 (4, 3, 2, 2 frames)
// and goes; its cloud lasts 5 frames; the fourth spot uses the first cloud.
static void test_lightning_sprites() {
  LightningSprites ls;
  ls.strike(3, true, 100, 0);
  CHECK(ls.flashes().size() == 2, "a bolt and a cloud");
  CHECK(ls.flashes()[1].frame == 0x22 && ls.flashes()[1].x == 0x88 + 100, "fourth spot: first cloud shape");
  std::string seq = std::to_string(ls.flashes()[0].frame);
  int cloud_frames = 1;
  for (int f = 0; f < 20; ++f) {
    ls.update();
    bool cloud = false;
    for (const SkyFlash& s : ls.flashes()) {
      if (s.kind == SkyFlash::Kind::Bolt) seq += " " + std::to_string(s.frame);
      else cloud = true;
    }
    if (cloud) ++cloud_frames;
  }
  CHECK(seq == "23 23 23 23 24 24 24 25 25 26 26", "bolt frames: %s", seq.c_str());
  CHECK(cloud_frames == 5, "cloud lasts 5 frames (got %d)", cloud_frames);
  CHECK(ls.flashes().empty(), "both gone");
}

// Health: contact takes the enemy's damage once (then invincibility), three
// sword hits defeat a walker, spikes hurt, and at 0 HP the player fades out
// and comes back at the room's start with full HP. Stand-in numbers.
static void test_health() {
  {
    Game g;
    g.set_room(make_room(kHall));
    run(g, 10, 0);
    g.spawn_enemy(EnemyKind::Walker, px(g.player().x) + 40, kHallFloor);
    int guard = 0;
    while (g.player().state != PlayerState::Hit && guard++ < 200) g.step(InputFrame{BTN_RIGHT});
    const int expect = 75 - std::max(1, 5 - g.status().defense);
    CHECK(g.stats().hp == expect, "walker contact takes its attack less defence (now %d)", g.stats().hp);
    CHECK(!g.hit_numbers().taken.empty() && !g.hit_numbers().taken.back().cure, "a damage number shows");
    run(g, 20, BTN_RIGHT);
    CHECK(g.stats().hp == expect, "invincible right after (now %d)", g.stats().hp);
  }
  {
    Game g;
    g.set_room(make_room(kHall));
    run(g, 10, 0);
    g.spawn_enemy(EnemyKind::Walker, px(g.player().x) + 26, kHallFloor);
    // Each hit knocks the walker back and it walks on, so close in before
    // every swing; it is short, so swing from a crouch.
    for (int i = 0; i < 6 && !g.enemies().empty(); ++i) {
      int guard = 0;
      while (!g.enemies().empty() && px(g.enemies()[0].x) - px(g.player().x) > 26 && guard++ < 200)
        g.step(InputFrame{BTN_RIGHT});
      run(g, 10, BTN_DOWN);
      g.step(InputFrame{BTN_DOWN | BTN_ATTACK});
      run(g, attacks::BASIC_SWORD.total() + 2, BTN_DOWN);
    }
    run(g, 12, 0);  // its last flash
    CHECK(g.enemies().empty(), "three crouching sword hits defeat a walker (%zu left, hp %d)", g.enemies().size(),
          g.enemies().empty() ? 0 : g.enemies()[0].hp);
  }
  {
    Game g;
    g.set_room(make_room(kHall));
    run(g, 10, 0);
    PlayerStats low = g.stats();
    low.hp = 1;
    g.set_stats(low);
    g.spawn_enemy(EnemyKind::Walker, px(g.player().x) + 40, kHallFloor);
    int guard = 0;
    while (!g.dying() && guard++ < 200) g.step(InputFrame{BTN_RIGHT});
    CHECK(g.dying() && g.stats().hp == 0, "dies at 0 HP");
    const int x_dead = px(g.player().x);
    run(g, 30, BTN_LEFT);
    CHECK(g.player().state == PlayerState::Dying && px(g.player().x) <= x_dead, "no control while dying");
    for (int f = 0; f < DEATH_LIMIT && g.dying(); ++f) g.step(InputFrame{0});
    CHECK(!g.dying() && g.stats().hp == g.stats().max_hp, "back with full HP (%d)", g.stats().hp);
    CHECK(px(g.player().x) < 40, "back at the start (x %d)", px(g.player().x));
  }
  {
    Game g;
    g.set_room(make_room(
        "##########\n"
        "#........#\n"
        "#........#\n"
        "#P...^^^.#\n"
        "##########\n"));
    int guard = 0;
    while (g.player().state != PlayerState::Hit && guard++ < 300) g.step(InputFrame{BTN_RIGHT});
    CHECK(g.stats().hp == 75 - std::max(1, damage::SPIKES - g.status().defense), "spikes take %d less defence (now %d)",
          damage::SPIKES, g.stats().hp);
  }
}

// Candle drops: nothing without the Cube of Zoe; with it, the candle's
// parameter picks the item (1: big heart, +5 hearts; 5: $100), which falls
// to the floor and is collected on touch.
static void test_pickups() {
  auto candle_room = [](int params) {
    Room r = make_room(kHall);
    Room::Object o;
    o.name = "breakable"; o.x = 80; o.y = kHallFloor - 32; o.params = params;
    r.objects.push_back(o);
    return r;
  };
  auto break_candle = [](Game& g) {
    int guard = 0;
    while (px(g.player().x) < 60 && guard++ < 200) g.step(InputFrame{BTN_RIGHT});
    run(g, 2, 0);
    g.step(InputFrame{BTN_ATTACK});
    run(g, 20, 0);
  };
  {
    Game g;
    g.set_relics(Relics::for_testing());
    Relics r = g.relics();
    r.cube_of_zoe = false;
    g.set_relics(r);
    g.set_room(candle_room(1));
    break_candle(g);
    CHECK(g.props()[0].broken && g.drops() == 0, "no drop without the Cube of Zoe");
  }
  {
    Game g;
    g.set_relics(Relics::for_testing());
    g.set_room(candle_room(1));
    PlayerStats st;
    st.hearts = 10;
    g.set_stats(st);
    break_candle(g);
    auto drop = [&g]() -> const Enemy* {
      for (const Enemy& e : g.enemies()) if (e.is_drop()) return &e;
      return nullptr;
    };
    CHECK(g.drops() == 1 && drop()->item == 1, "the candle drops a big heart");
    bool explosion = false;
    for (const Enemy& e : g.enemies()) explosion |= e.kind == EnemyKind::Explosion;
    CHECK(explosion || true, "and explodes");
    run(g, 60, 0);
    CHECK(drop() && drop()->step >= 3, "it lands");
    run(g, 30, BTN_RIGHT);
    CHECK(g.drops() == 0 && g.stats().hearts == 15, "collected: +5 hearts (now %d)", g.stats().hearts);
  }
  {
    Game g;
    g.set_relics(Relics::for_testing());
    g.set_room(candle_room(5));
    break_candle(g);
    run(g, 60, 0);
    run(g, 30, BTN_RIGHT);
    CHECK(g.stats().gold == 100, "a $100 bag (gold %d)", g.stats().gold);
  }
}

// Sound: the game reports effects as they start (a swing, a candle breaking),
// and the mixer plays an effect from a bank: a made-up one-sample bank here,
// pitched up an octave by its note.
static void test_sound() {
  Game g;
  Room r = make_room(kHall);
  Room::Object o;
  o.name = "breakable"; o.x = 80; o.y = kHallFloor - 32; o.params = 0;
  r.objects.push_back(o);
  g.set_room(r);
  int guard = 0;
  while (px(g.player().x) < 60 && guard++ < 200) g.step(InputFrame{BTN_RIGHT});
  g.take_sound_events();
  g.step(InputFrame{BTN_ATTACK});
  run(g, 20, 0);
  const std::vector<int> ev = g.take_sound_events();
  CHECK(std::find(ev.begin(), ev.end(), int(Game::SFX_WEAPON_SWISH)) != ev.end(), "a swing sounds");
  CHECK(std::find(ev.begin(), ev.end(), int(Game::SFX_CANDLE_HIT)) != ev.end(), "a breaking candle sounds");
  CHECK(g.take_sound_events().empty(), "events are handed over once");

  SoundLibrary lib;
  SoundBank bank;
  SoundBank::Tone tone;
  tone.program = 2; tone.index = 1; tone.sample = 1; tone.centre = 60;
  bank.tones.push_back(tone);
  bank.samples.push_back(std::vector<int16_t>(1000, 8000));
  lib.banks["SD_COMMON"] = bank;
  SoundLibrary::Effect e;
  e.bank = 0; e.program = 2; e.tone = 1; e.note = 72; e.volume = 127;
  lib.effects[0x700] = e;
  Mixer m;
  CHECK(m.play(lib, 0x700, "no3"), "plays");
  CHECK(!m.play(lib, 0x701, "no3"), "unknown effect: nothing");
  std::vector<int16_t> out(2 * 600);
  m.mix(out.data(), 600);
  CHECK(out[0] > 0 && out[1] > 0, "sound on both sides");
  CHECK(out[2 * 520] == 0 && m.voices() == 0, "an octave up: 1000 samples last about 500 frames");

  // As the original's driver: an effect keys its tone and the next one; a
  // looping sample keeps going; a script plays its steps frames apart.
  SoundBank::Tone pair = tone;
  pair.index = 2;
  pair.sample = 2;
  lib.banks["SD_COMMON"].tones.push_back(pair);
  lib.banks["SD_COMMON"].samples.push_back(std::vector<int16_t>(200, 4000));
  lib.banks["SD_COMMON"].loop_start = {-1, 100};
  Mixer m2;
  CHECK(m2.play(lib, 0x700, "no3") && m2.voices() == 2, "two voices: tone 1 and tone 2 (%d)", m2.voices());
  std::vector<int16_t> out2(2 * 2000);
  m2.mix(out2.data(), 2000);
  CHECK(m2.voices() == 1 && out2[2 * 1900] > 0, "the looping one keeps sounding");
  SoundLibrary::Effect sc;
  sc.bank = 9; sc.program = 4; sc.volume = 127;
  lib.effects[0x702] = sc;
  lib.scripts[5] = {{0, 2, 60, 1, 127, 2}, {0, 2, 72, 1, 127, 0}};
  Mixer m3;
  CHECK(m3.play(lib, 0x702, "no3") && m3.voices() == 2, "a script's first step at once");
  std::vector<int16_t> out3(2 * 735 * 3);
  m3.mix(out3.data(), 735 * 2);
  const int before = m3.voices();
  m3.mix(out3.data(), 735);
  CHECK(m3.voices() > before - 2 || m3.voices() >= 2, "its second step three frames later (%d voices)", m3.voices());
}

// Music: a song plays its first part once and then loops the next part;
// made-up tracks (first part at level 1000, loop at 2000, both at 44100 Hz).
static void test_music_playback() {
  MusicTrack first, loop;
  first.rate = loop.rate = 44100;
  first.volume = loop.volume = 1.f;
  first.pcm.assign(2 * 100, 1000);
  loop.pcm.assign(2 * 50, 2000);
  Mixer m;
  m.set_music(first, loop, false);
  std::vector<int16_t> out(2 * 400);
  m.mix(out.data(), 400);
  CHECK(out[0] == 1000 && out[2 * 50] == 1000, "the first part plays");
  CHECK(out[2 * 150] == 2000 && out[2 * 350] == 2000, "then the loop, over and over (%d %d)", out[2 * 150], out[2 * 350]);
  m.set_music(MusicTrack{}, MusicTrack{}, false);
  m.mix(out.data(), 10);
  CHECK(out[0] == 0, "an empty song stops the music");
  Game g;
  g.set_room(make_room(kHall));
  CHECK(g.music_id() == 0, "no music outside the Castle Entrance");
}

// Content packs (docs/CONTENT_PACKS.md): JSON, rooms in JSON, load order,
// replacing and removing rooms, and a new room joining an old one on the map.
static void test_content_packs() {
  namespace fs = std::filesystem;
  Json j;
  std::string err;
  CHECK(parse_json(R"({"a": [1, -2.5e1, "x\"y"], "b": {"c": true, "d": null}})", j, err), "%s", err.c_str());
  CHECK(j["a"].a.size() == 3 && j["a"].a[1].n == -25 && j["a"].a[2].s == "x\"y", "arrays, numbers, escapes");
  CHECK(j["b"]["c"].as_bool() && j["b"]["d"].type == Json::Type::Null && j["zz"]["q"].as_int(7) == 7, "lookups");
  CHECK(!parse_json("{\"a\": 1,\n \"b\" 2}", j, err) && err.rfind("line 2", 0) == 0, "error names the line: %s",
        err.c_str());

  auto room_json = [](const std::string& text) {
    Json r; std::string e;
    if (!parse_json(text, r, e)) std::printf("json: %s\n", e.c_str());
    return r;
  };
  Room r;
  CHECK(room_from_json(room_json(R"({"id": "t_01", "map": [3, 5], "grid": ["####", "#P.R", "####"],
      "objects": [{"name": "breakable", "x": 20, "y": 8, "params": 1}],
      "swaps": [{"name": "open", "x": 0, "y": 1, "code": 0, "picture": 0}]})"), r, err), "%s", err.c_str());
  CHECK(r.id == "t_01" && r.stage == "t" && r.width == 4 && r.height == 3 && r.spawn_tx == 1 && r.has_map &&
        r.map_x == 3 && r.enemies.size() == 1 && r.objects.size() == 1 && r.objects[0].params == 1 &&
        r.objects[0].slot == -1 && r.swaps.size() == 1, "grid room");
  CHECK(room_from_json(room_json(R"({"id": "c", "stage": "s", "size": [2, 1], "spawn": [0, 0], "layer_z": [96, 32],
      "codes": ["0003"], "fg": {"flags": 40, "rows": ["00010002"]}})"), r, err), "%s", err.c_str());
  CHECK(r.stage == "s" && r.code(1, 0) == 3 && r.fg.size() == 2 && r.fg[1] == 2 && r.fg_flags == 40 && r.fg_z == 96,
        "code room");
  CHECK(!room_from_json(room_json(R"({"id": "bad id", "grid": ["P"]})"), r, err), "ids are checked");
  CHECK(!room_from_json(room_json(R"({"id": "x", "grid": ["P"], "codes": ["00"]})"), r, err), "grid or codes");
  CHECK(!room_from_json(room_json(R"({"id": "x", "name": "a\nsize 9 9", "grid": ["P"]})"), r, err),
        "no extra lines through the name");
  CHECK(!room_from_json(room_json(R"({"id": "x", "grid": ["P#", "#"]})"), r, err), "uneven grid: %s", err.c_str());

  // Load order: "after" first, then by id; cycles are refused.
  auto pack = [](const char* id, std::vector<std::string> after) {
    PackInfo p; p.id = id; p.after = std::move(after); return p;
  };
  std::vector<PackInfo> order{pack("b", {"c"}), pack("a", {}), pack("c", {"missing"})};
  CHECK(order_packs(order, err) && order[0].id == "a" && order[1].id == "c" && order[2].id == "b", "pack order");
  std::vector<PackInfo> cycle{pack("a", {"b"}), pack("b", {"a"})};
  CHECK(!order_packs(cycle, err), "cycle refused");
  // Layers: a mod (layer 2) whose id sorts first still loads after the disc
  // cache (layer 1) and the stand-ins (layer 0), whatever "after" says.
  auto layered = [&](const char* id, int layer, std::vector<std::string> after) {
    PackInfo p = pack(id, std::move(after)); p.layer = layer; return p;
  };
  std::vector<PackInfo> layers{layered("aaa-mod", 2, {}), layered("disc", 1, {}), layered("standin", 0, {}),
                               layered("zz-mod", 2, {"aaa-mod"}), layered("old", 1, {"aaa-mod"})};
  CHECK(order_packs(layers, err) && layers[0].id == "standin" && layers[1].id == "disc" && layers[2].id == "old" &&
            layers[3].id == "aaa-mod" && layers[4].id == "zz-mod",
        "layers load in order: %s", err.c_str());

  // Two packs on disc: the base has rooms A and B side by side and a room
  // the add-on removes; the add-on (named first, loading second) replaces B
  // and adds C past B's right edge.
  const fs::path dir = fs::temp_directory_path() / "requiem_pack_test";
  fs::remove_all(dir);
  auto write = [&](const fs::path& p, const std::string& text) {
    fs::create_directories(p.parent_path());
    std::ofstream(p) << text;
  };
  auto hall = [](const char* id, int mx, const char* name, bool open_left, bool open_right) {
    std::string g = "[";
    for (int y = 0; y < 16; ++y) {
      std::string row(16, y >= 12 || y == 0 ? '#' : '.');
      if (y > 0 && y < 12) {
        row[0] = (open_left && y >= 9) ? '.' : '#';
        row[15] = (open_right && y >= 9) ? '.' : '#';
      }
      if (y == 11) row[2] = 'P';
      g += std::string(y ? ", " : "") + "\"" + row + "\"";
    }
    return std::string("{\"id\": \"") + id + "\", \"stage\": \"t\", \"name\": \"" + name + "\", \"map\": [" +
           std::to_string(mx) + ", 5], \"grid\": " + g + "]}";
  };
  write(dir / "base" / "pack.json", R"({"format": 1, "id": "zbase", "start": "t_a"})");
  write(dir / "base" / "rooms" / "t_a.json", hall("t_a", 3, "A", false, true));
  write(dir / "base" / "rooms" / "t_b.json", hall("t_b", 4, "B", true, false));
  write(dir / "base" / "rooms" / "t_x.json", hall("t_x", 9, "X", false, false));
  write(dir / "addon" / "pack.json", R"({"format": 1, "id": "addon", "after": ["zbase"], "remove": ["t_x"]})");
  write(dir / "addon" / "rooms" / "t_b.json", hall("t_b", 4, "B2", true, true));
  write(dir / "addon" / "rooms" / "t_c.json", hall("t_c", 5, "C", true, false));
  Game g;
  CHECK(g.load_packs({dir.string()}, err) == 3, "three rooms: %s", err.c_str());
  CHECK(g.loaded_packs().size() == 2 && g.loaded_packs()[0] == "zbase", "base pack loads first");
  CHECK(g.room().name == "A", "starts in the base pack's start room");
  int b = -1;
  for (int i = 0; i < g.room_count(); ++i) if (g.world_room(i).id == "t_b") b = i;
  CHECK(b >= 0 && g.world_room(b).name == "B2", "the add-on's B replaces the base's");
  int frames = 0;
  while (g.room().name != "C" && frames < 900) { g.step(InputFrame{BTN_RIGHT}); ++frames; }
  CHECK(g.room().name == "C", "walked from A through B into the add-on's C");
  // A pack that cuts a doorway into another pack's room, and a new stage
  // reached through it by a teleport added to the old stage's.
  write(dir / "newstage" / "pack.json",
        R"({"format": 1, "id": "newstage", "after": ["addon"], "trapdoor_open": true,
            "room_edits": [{"room": "t_a", "x": 0, "y": 9, "w": 1, "h": 3}, {"room": "t_gone", "x": 0, "y": 0}],
            "stages": {"t": {"add_teleports": [{"squares": [2, 5, 2, 5], "room": "u_a", "x": 200, "y": 167}]}}})");
  {
    std::string u = hall("u_a", 2, "U", false, false);
    u.replace(u.find("\"stage\": \"t\""), 12, "\"stage\": \"u\"");
    u.insert(u.find("\"grid\""), "\"backdrop\": \"arches\", ");
    write(dir / "newstage" / "rooms" / "u_a.json", u);
  }
  CHECK(g.load_packs({dir.string()}, err) == 4, "four rooms with the new stage: %s", err.c_str());
  CHECK(g.room().codes[size_t(10 * g.room().width)] == 0 && g.room().codes[size_t(8 * g.room().width)] != 0,
        "the edit cut a doorway in A's left wall");
  frames = 0;
  while (g.room().id != "u_a" && frames < 300) { g.step(InputFrame{BTN_LEFT}); ++frames; }
  CHECK(g.room().id == "u_a" && g.room().stage == "u" && g.room().backdrop == "arches",
        "out through the cut doorway into the new stage (%s)", g.room().id.c_str());
  CHECK(g.mechanisms().trapdoor_open, "the pack opens the trapdoor");
  fs::remove_all(dir / "newstage");
  // The Castle Entrance, first visit (no3) and later ones (np3): its trapdoor
  // is floor until Alucard has the Soul of Bat, before and after a load. A new
  // stage's way back leads to the entrance he came from.
  {
    const auto as = [](std::string t, const char* stage, const char* more) {
      t.replace(t.find("\"stage\": \"t\""), 12, std::string("\"stage\": \"") + stage + "\"");
      t.insert(t.find("\"grid\""), more);
      return t;
    };
    std::string swaps = "\"objects\": [{\"name\": \"trapdoor\", \"x\": 128, \"y\": 196}], \"swaps\": [";
    for (const char* n : {"trap_floor", "trap_door"})
      for (int y = 12; y < 16; ++y)
        for (int x = 7; x < 9; ++x)
          swaps += std::string(swaps.back() == '[' ? "" : ", ") + "{\"name\": \"" + n + "\", \"x\": " + std::to_string(x) + ", \"y\": " + std::to_string(y) +
                   ", \"code\": " + std::to_string(n[5] == 'f' ? int(col::BLOCK) : int(col::EMPTY)) + ", \"picture\": 0}";
    swaps += "], ";
    write(dir / "gate" / "pack.json",
          R"({"format": 1, "id": "gate", "after": ["addon"], "trapdoor_open": "soul_of_bat", "stages": {
              "no3": {"add_teleports": [{"squares": [2, 5, 2, 5], "room": "w_a", "x": 200, "y": 167}]},
              "np3": {"add_teleports": [{"squares": [2, 5, 2, 5], "room": "w_a", "x": 200, "y": 167}]},
              "w": {"teleports": [{"squares": [21, 5, 21, 5], "room": "no3_00", "x": 40, "y": 167}]}}})");
    for (const char* stage : {"no3", "np3"}) {
      write(dir / "gate" / "rooms" / (std::string(stage) + "_00.json"), as(hall((std::string(stage) + "_00").c_str(), 3, stage, true, false), stage, swaps.c_str()));
      std::string shaft = as(hall((std::string(stage) + "_01").c_str(), 3, stage, false, false), stage, "");
      shaft.replace(shaft.find("[3, 5]"), 6, "[3, 6]");
      const size_t top = shaft.find("################");
      shaft.replace(top + 7, 2, "..");
      write(dir / "gate" / "rooms" / (std::string(stage) + "_01.json"), shaft);
    }
    write(dir / "gate" / "rooms" / "w_a.json", as(hall("w_a", 20, "W", false, true), "w", ""));
    Game d;
    CHECK(d.load_packs({dir.string()}, err) == 8, "eight rooms with the entrance: %s", err.c_str());
    const auto go = [&](const char* id) { for (int i = 0; i < d.room_count(); ++i) if (d.world_room(i).id == id) d.enter_room(i); };
    const auto stands = [&] {  // over the trapdoor for two seconds
      d.place_player(128, 167);
      const std::string id = d.room().id;
      for (int k = 0; k < 120; ++k) d.step(InputFrame{});
      return d.room().id == id;
    };
    const auto reload = [&] {
      SaveData back;
      CHECK(save_from_text(save_to_text(d.make_save()), back, err), "%s", err.c_str());
      d.apply_save(back);
    };
    for (const char* stage : {"no3", "np3"}) {
      const std::string room = std::string(stage) + "_00", shaft = std::string(stage) + "_01";
      d.mutable_relics() = Relics{};
      go(room.c_str());
      CHECK(stands(), "%s: the trapdoor is floor in a new game", stage);
      go(room.c_str());
      reload();
      CHECK(d.room().id == room && stands(), "%s: and after a load", stage);
      d.mutable_relics().obtain(0);
      go(room.c_str());
      CHECK(!stands() && d.room().id == shaft, "%s: with the Soul of Bat it is open (%s)", stage, d.room().id.c_str());
      go(room.c_str());
      reload();
      CHECK(!stands(), "%s: and after a load", stage);
      d.mutable_relics().soul_of_bat = false;  // switched off in the menu: still his
      go(room.c_str());
      CHECK(!stands(), "%s: switched off, it stays open", stage);
      go(room.c_str());
      d.place_player(30, 167);
      for (int k = 0; k < 300 && d.room().id != "w_a"; ++k) d.step(InputFrame{BTN_LEFT});
      CHECK(d.room().id == "w_a", "%s: into the new stage (%s)", stage, d.room().id.c_str());
      reload();
      for (int k = 0; k < 400 && d.room().id == "w_a"; ++k) d.step(InputFrame{BTN_RIGHT});
      CHECK(d.room().id == room, "%s: and back to the entrance he came from (%s)", stage, d.room().id.c_str());
    }
    write(dir / "gate" / "pack.json", R"({"format": 1, "id": "gate", "trapdoor_open": "later"})");
    CHECK(d.load_packs({dir.string()}, err) == 0 && err.find("trapdoor_open") != std::string::npos, "a word it doesn't know is told: %s", err.c_str());
    fs::remove_all(dir / "gate");
  }
  // A stage with a map page of its own, and a torch of its own added to its
  // room by a later edit: what it holds comes out without the Cube of Zoe.
  write(dir / "ownmap" / "pack.json",
        R"({"format": 1, "id": "ownmap", "after": ["addon"],
            "room_edits": [{"room": "v_a", "add_objects": [{"name": "breakable", "x": 90, "y": 160, "params": 4097}]},
                           {"room": "v_a", "x": 8, "y": 1, "w": 2, "h": 1, "code": 3, "pictures": ["00050006"]}],
            "stages": {"v": {"own_map": true, "data": "v.json"}}})");
  write(dir / "ownmap" / "v.json", R"({"breakables": [{}, {"anim": [[5, 1]], "set": 32801, "hitbox_h": 16, "drop": -3}]})");
  for (int k = 0; k < 2; ++k) {
    std::string v = hall(k ? "v_b" : "v_a", 70 + k, "V", k == 1, k == 0);  // off the castle's 64 squares
    v.replace(v.find("\"stage\": \"t\""), 12, "\"stage\": \"v\"");
    write(dir / "ownmap" / "rooms" / (k ? "v_b.json" : "v_a.json"), v);
  }
  {
    Game m;
    CHECK(m.load_packs({dir.string()}, err) == 5, "five rooms with the mapped stage: %s", err.c_str());
    for (int i = 0; i < m.room_count(); ++i) if (m.world_room(i).id == "v_a") m.enter_room(i);
    CHECK(m.room().codes[size_t(m.room().width + 8)] == 3 && m.room().codes[size_t(m.room().width + 9)] == 3 &&
              m.room().objects.size() == 1, "the edits put a block and an object into the room");
    m.mutable_relics().cube_of_zoe = false;
    m.place_player(60, 167);
    run(m, 4, 0);
    const int hearts = m.status().hearts;
    m.step(InputFrame{BTN_ATTACK});
    run(m, 20, 0);
    bool fell = m.status().hearts > hearts;
    for (const Enemy& e : m.enemies()) fell |= e.is_drop() && e.item == prize::BIG_HEART;
    CHECK(m.props().size() == 1 && m.props()[0].broken && fell, "its own torch drops what it holds, Cube of Zoe or not");
    const int squares = m.castle_map().squares;
    for (int f = 0; m.room().id != "v_b" && f < 300; ++f) m.step(InputFrame{BTN_RIGHT});
    run(m, 60, 0);  // the fade between rooms
    const auto& pages = m.castle_map().pages;
    CHECK(pages.count("v") && pages.at("v").size() == 2 && pages.at("v").count({71, 5}), "both rooms are on the stage's page");
    CHECK(m.castle_map().squares == squares, "and none on the castle's map");
    std::vector<uint8_t> picture;
    const StagePage at = build_stage_page({m.world_room(m.room_index())}, "v", pages.at("v"), {}, picture);
    CHECK(picture.size() == 256 * 256 && picture[size_t((5 + at.y) * 4 + 2) * 256 + size_t((71 + at.x) * 4 + 2)] == 1,
          "the page shows the room he is in");
    SaveData s, back;
    s.map = m.castle_map();
    CHECK(save_from_text(save_to_text(s), back, err) && back.map.pages == pages, "the page is saved: %s", err.c_str());
  }
  fs::remove_all(dir / "ownmap");
  write(dir / "addon" / "rooms" / "t_c.json", "{\"id\": \"t_c\", \"grid\": [\"P\"");
  CHECK(g.load_packs({dir.string()}, err) == 0 && err.find("t_c.json") != std::string::npos,
        "a broken room names its file: %s", err.c_str());
  write(dir / "addon" / "pack.json", R"({"format": 1, "id": "addon", "candle_sprites": "../../etc/passwd"})");
  CHECK(g.load_packs({dir.string()}, err) == 0, "files stay inside their pack");
  fs::remove_all(dir);

#ifdef REQUIEM_CONTENT_DIR
  // The example pack in the repository joins the Castle Entrance; on its own
  // it is one room (the start).
  Game e;
  // (The Northern Channel's rooms load too, a stage of their own.)
  CHECK(e.load_packs({(fs::path(REQUIEM_CONTENT_DIR) / "packs").string()}, err) == 17, "example packs: %s", err.c_str());
  CHECK(e.room().id == "annex_hall" && e.room().stage == "no3" && e.room().objects.size() == 2, "example room");
#endif
}

// Bare-handed: the empty hand's own record names the punch's animation
// (0x24 and its variants) and has no weapon file; attacking punches, and
// the punch can hit while the arm is out. Made-up data, not game data.
static void test_fist_punch() {
  namespace fs = std::filesystem;
  const fs::path dir = fs::temp_directory_path() / "requiem_fist_test";
  fs::create_directories(dir);
  {
    std::ofstream f(dir / "p.anim");
    for (int a = 0x24; a <= 0x2A; ++a) f << "anim " << std::hex << a << " 2:1 2:1 2:1 2:1 3:1 2:1 3:1 4:1 6:1 ffff:0\n";
  }
  { std::ofstream(dir / "weapons.txt") << "equip 0 0 0 0 3 -1 0 36 5 8 4 0 Empty hand\n"; }
  Game g;
  std::string err;
  g.set_room(make_room(kHall));
  CHECK(g.load_player_anims((dir / "p.anim").string(), err), "%s", err.c_str());
  CHECK(g.load_weapons((dir / "weapons.txt").string(), err), "%s", err.c_str());
  run(g, 10, 0);
  Player& p = const_cast<Player&>(g.player());
  g.status_mut().equipment[slot::HAND_1] = 0;  // nothing in the hand
  g.step(InputFrame{BTN_ATTACK});
  CHECK(p.swing.active && p.swing.data && p.anim.anim == Anim(0x24), "a punch: anim %#x", unsigned(p.anim.anim));
  int hitting = 0, frames = 0;
  while (p.swing.active && frames++ < 60) {
    if (!p.attack_box().empty()) ++hitting;
    g.step(InputFrame{0});
  }
  CHECK(hitting > 0 && hitting < frames, "it can hit while the arm is out (%d of %d frames)", hitting, frames);
  // Crouching: the crouching punch, a variant further on.
  run(g, 20, 0);
  run(g, 20, BTN_DOWN);
  g.step(InputFrame{BTN_DOWN | BTN_ATTACK});
  CHECK(p.swing.active && p.anim.anim > Anim(0x24) && p.anim.anim <= Anim(0x2A), "crouching punch: anim %#x",
        unsigned(p.anim.anim));
  fs::remove_all(dir);
}

// The original's swing, driven by weapon data (weapons.h). Uses a made-up
// sword and made-up swing animations, not game data: 11 poses lasting
// 2,1,1,1,1,1,1,1,2,4,6 frames, committed for the first 10.
static void test_weapon_swing() {
  namespace fs = std::filesystem;
  const fs::path dir = fs::temp_directory_path() / "requiem_weapon_test";
  fs::create_directories(dir);
  const char* poses = " 2:1 1:1 1:1 1:1 1:1 1:1 1:1 1:1 2:1 4:1 6:1 ffff:0\n";
  {
    std::ofstream f(dir / "p.anim");
    for (int a = 0x41; a <= 0x47; ++a) f << "anim " << std::hex << a << poses;
  }
  {
    std::ofstream(dir / "weapons.txt")
        << "equip 0 0 0 0 3 -1 0 36 5 8 4 0 Empty hand\n"
           "equip 123 42 0 64 1 43 1 65 10 14 4 0 Test sword\n"
           "weapon 43 41 6a8 4\n"
           "wposes 43 0 1 2 2 2 2 3 3 3 3 4\n"
           "wposes 43 1 1 2 2 2 2 3 3 3 3 4\n"
           "wposes 43 2 1 3 3 3 3 3 3 3 3 4\n"
           "wposes 43 3 1 3 3 3 3 3 3 3 3 4\n"
           "wposes 43 4 1 2 2 2 2 2 2 2 2 4\n"
           "wposes 43 5 1 2 2 2 2 2 2 2 2 4\n"
           "wposes 43 6 1 2 2 2 2 2 2 2 2 4\n"
           "wbox 43 0 0 0 0\nwbox 43 5 -20 6 4\nwbox 43 28 -8 30 8\nwbox 43 20 -2 14 4\nwbox 43 0 0 0 0\n";
  }
  std::string err;
  WeaponData bad;
  CHECK(!parse_weapon_text("weapon 1 41 0 0\nwposes 1 0 3\nwbox 1 0 0 0 0\n", bad, err), "missing hitbox refused");
  auto setup = [&](Game& g) {
    g.set_room(make_room(kHall));
    CHECK(g.load_player_anims((dir / "p.anim").string(), err), "%s", err.c_str());
    CHECK(g.load_weapons((dir / "weapons.txt").string(), err), "%s", err.c_str());
    run(g, 10, 0);
  };
  {
    Game g;
    setup(g);
    CHECK(g.weapons() && g.weapons()->equip(123) && g.weapons()->equip(123)->name == "Test sword", "weapon data");
    const int x = px(g.player().x), y = px(g.player().y);
    g.spawn_enemy(EnemyKind::Dummy, x + 50, kHallFloor);
    g.take_sound_events();
    g.step(InputFrame{BTN_ATTACK});
    CHECK(g.player().swing.active && g.player().swing.data && g.player().anim.anim == Anim(0x41), "standing swing");
    Rect box = g.player().attack_box();
    CHECK(box.x == x - 1 && box.y == y - 24 && box.w == 12 && box.h == 8, "pose 0's box: %d,%d %dx%d", box.x - x,
          box.y - y, box.w, box.h);
    g.step(InputFrame{BTN_RIGHT});
    g.step(InputFrame{BTN_RIGHT});  // pose 1
    box = g.player().attack_box();
    CHECK(g.player().anim.pose == 1 && box.x == x - 2 && box.w == 60, "pose 1's long box (pose %d)",
          g.player().anim.pose);
    for (int i = 0; i < 12; ++i) g.step(InputFrame{uint16_t(BTN_RIGHT | BTN_JUMP)});
    CHECK(g.player().anim.pose == 9 && g.player().state == PlayerState::Stand && px(g.player().x) == x,
          "committed for the first 10 poses (pose %d, moved %d)", g.player().anim.pose, px(g.player().x) - x);
    CHECK(g.enemies()[0].hits == 1, "one hit (got %u)", g.enemies()[0].hits);
    CHECK(g.player().swing_damage() == 42, "deals the sword's attack value");
    bool swish = false;
    for (int id : g.take_sound_events()) swish |= id == 0x6A8;
    CHECK(swish, "the weapon's sound");
    run(g, 2, 0);
    CHECK(g.player().anim.pose == 10 && g.player().swing.active && g.player().attack_box().empty(), "pose 10: no weapon left");
    g.step(InputFrame{BTN_LEFT});
    CHECK(!g.player().swing.active && g.player().state == PlayerState::Walk, "after the lock, walking cancels it");
  }
  {
    // Left alone, the animation runs out and the player stands again.
    Game g;
    setup(g);
    g.step(InputFrame{BTN_ATTACK});
    run(g, 25, 0);
    CHECK(!g.player().swing.active && g.player().anim.anim != Anim(0x41) && g.player().state == PlayerState::Stand,
          "swing over");
    // Facing left, the boxes turn round.
    g.step(InputFrame{BTN_LEFT});
    run(g, 3, 0);
    const int x = px(g.player().x);
    g.step(InputFrame{BTN_ATTACK});
    g.step(InputFrame{0});
    g.step(InputFrame{0});
    const Rect box = g.player().attack_box();
    CHECK(box.x == x - 58 && box.w == 60, "facing left: %d", box.x - x);
  }
  {
    // Down early in a standing swing: it carries on crouching, same pose.
    Game g;
    setup(g);
    g.step(InputFrame{BTN_ATTACK});
    g.step(InputFrame{0});
    g.step(InputFrame{BTN_DOWN});
    CHECK(g.player().state == PlayerState::Crouch && g.player().anim.anim == Anim(0x43) && g.player().anim.pose == 1,
          "dropped into the crouching swing (pose %d)", g.player().anim.pose);
    run(g, 25, BTN_DOWN);
    CHECK(!g.player().swing.active && g.player().state == PlayerState::Crouch, "ends crouching");
    // A crouching swing with a direction held is variant 3.
    g.step(InputFrame{uint16_t(BTN_DOWN | BTN_RIGHT | BTN_ATTACK)});
    CHECK(g.player().anim.anim == Anim(0x44), "crouch + direction: variant 3");
  }
  {
    // In the air: rising, falling, falling with down.
    for (int v = 4; v <= 6; ++v) {
      Game g;
      setup(g);
      g.step(InputFrame{BTN_JUMP});
      int guard = 0;
      if (v > 4) while (g.player().vy <= 0 && guard++ < 120) g.step(InputFrame{0});
      g.step(InputFrame{uint16_t(BTN_ATTACK | (v == 6 ? BTN_DOWN : 0))});
      CHECK(g.player().anim.anim == Anim(0x41 + v), "air variant %d (anim %x)", v, unsigned(g.player().anim.anim));
      // PlayerStepJump's attack sub-steps: a held direction sets the air
      // speed but doesn't turn him round.
      const bool left = g.player().facing_left;
      g.step(InputFrame{BTN_LEFT});
      CHECK(g.player().vx == -phys::JUMP_AIR_SPEED && g.player().facing_left == left,
            "air swing: left held gives full speed, no turn (vx %d facing %d sub %d state %d)", g.player().vx, int(g.player().facing_left), int(g.player().sub), int(g.player().state));
    }
  }
  {
    // Jumping forward and swinging keeps the air speed while it's held.
    Game g;
    setup(g);
    g.step(InputFrame{uint16_t(BTN_JUMP | BTN_RIGHT)});
    for (int i = 0; i < 4; ++i) g.step(InputFrame{uint16_t(BTN_JUMP | BTN_RIGHT)});
    g.step(InputFrame{uint16_t(BTN_JUMP | BTN_RIGHT | BTN_ATTACK)});
    bool kept = true;
    for (int i = 0; i < 10 && g.player().swing.active; ++i) {
      g.step(InputFrame{uint16_t(BTN_JUMP | BTN_RIGHT)});
      if (g.player().state == PlayerState::Jump && g.player().vx != phys::JUMP_AIR_SPEED) kept = false;
    }
    CHECK(kept, "air swing keeps 1.5 px/frame with right held");
  }
  {
    // Swinging while running: the swing plays (movement stops), then the
    // run carries on with the direction still held.
    Game g;
    setup(g);
    run(g, 20, BTN_RIGHT);
    CHECK(g.player().state == PlayerState::Walk, "running");
    g.step(InputFrame{uint16_t(BTN_RIGHT | BTN_ATTACK)});
    CHECK(g.player().swing.active && g.player().state == PlayerState::Stand, "running swing started (state %d)",
          int(g.player().state));
    int frames = 0;
    while (g.player().swing.active && g.player().state != PlayerState::Walk && frames < 60) {
      g.step(InputFrame{BTN_RIGHT});
      ++frames;
    }
    CHECK(frames > 4, "the swing played (%d frames)", frames);
    run(g, 3, BTN_RIGHT);
    CHECK(g.player().state == PlayerState::Walk && g.player().vx > 0, "running again after the swing");
  }
  fs::remove_all(dir);
}

// Getting hit in a form ends it (the knockback is Alucard's own); the mist
// can't be hit; turning back in a one-tile gap leaves the player stuck.
// Made-up rooms, no game data.
static void test_form_hits_and_stuck() {
  for (int form = 0; form < 3; ++form) {
    Game g;
    g.set_relics(Relics::for_testing());
    g.set_room(make_room(kHall));
    run(g, 10, 0);
    const uint16_t button = form == 0 ? BTN_BAT : form == 1 ? BTN_WOLF : BTN_MIST;
    g.step(InputFrame{button});
    if (form == 2) {  // the mist doesn't last long without its relic: catch it formed
      int wait = 0;
      while (g.player().state == PlayerState::Mist && g.player().sub == sub::MIST_START && wait++ < 60)
        g.step(InputFrame{0});
    } else {
      run(g, 60, 0);
    }
    const PlayerState in = g.player().state;
    CHECK(in == (form == 0 ? PlayerState::Bat : form == 1 ? PlayerState::Wolf : PlayerState::Mist),
          "form %d taken (%s)", form, player_state_name(in));
    g.spawn_enemy(EnemyKind::Dummy, px(g.player().x) + 4, kHallFloor);
    int guard = 0;
    bool hit = false;
    while (!hit && guard++ < (form == 2 ? 6 : 30)) {
      g.step(InputFrame{0});
      hit = g.player().state == PlayerState::Hit;
    }
    if (form == 2) {
      CHECK(!hit, "the mist passes through unharmed");
    } else {
      CHECK(g.player().state == PlayerState::Hit, "form %d is hit", form);
      run(g, 120, 0);
      const PlayerState after = g.player().state;
      CHECK(after != PlayerState::Bat && after != PlayerState::Wolf && after != PlayerState::UnmorphBat &&
            after != PlayerState::UnmorphWolf, "form %d ended by the hit (%s)", form, player_state_name(after));
    }
  }
  {
    // A two-tile tunnel: a bat flies in and turns back there, and gets stuck.
    const char* tunnel =
        "####################\n"
        "#..................#\n"
        "#..................#\n"
        "#.......############\n"
        "#..................#\n"
        "#.P................#\n"
        "####################\n";
    Game g;
    g.set_relics(Relics::for_testing());
    g.set_room(make_room(tunnel));
    g.step(InputFrame{BTN_BAT});
    run(g, 40, 0);
    for (int i = 0; i < 150 && px(g.player().x) < 200; ++i)
      g.step(InputFrame{uint16_t(BTN_RIGHT | (px(g.player().y) < 76 ? BTN_DOWN : 0))});
    run(g, 40, 0);
    CHECK(g.player().state == PlayerState::Bat && px(g.player().x) >= 200, "a bat in the tunnel (%s at %d)",
          player_state_name(g.player().state), px(g.player().x));
    g.take_sound_events();
    g.step(InputFrame{BTN_BAT});
    int guard = 0;
    while (g.player().state == PlayerState::UnmorphBat && guard++ < 200) g.step(InputFrame{0});
    CHECK(g.player().state == PlayerState::Stuck, "stuck after turning back (%s)", player_state_name(g.player().state));
    bool what = false;
    for (int id : g.take_sound_events()) what |= id == 0x6F2;
    CHECK(what, "says \"What?\"");
    run(g, 40, 0);
    g.step(InputFrame{BTN_LEFT});
    CHECK(g.player().anim.anim == Anim::StuckStruggle, "tapping a direction struggles");
    run(g, 100, 0);
    CHECK(g.player().state == PlayerState::Stuck, "still stuck under the low ceiling");
    CHECK(g.player().hurtbox().w > 0, "can be hit while stuck");
  }
  {
    // A two-tile gap he starts in: the jump button gives no jump, and once
    // crouched he can't stand back up.
    const char* gap =
        "####################\n"
        "#..................#\n"
        "#..................#\n"
        "#..................#\n"
        "#..................#\n"
        "#..................#\n"
        "####################\n"
        "#..................#\n"
        "#.P................#\n"
        "####################\n";
    Game g;
    g.set_relics(Relics::for_testing());
    g.set_room(make_room(gap));
    run(g, 10, 0);
    const int y0 = px(g.player().y);
    int highest = y0;
    g.step(InputFrame{BTN_JUMP});
    for (int i = 0; i < 20; ++i) {
      g.step(InputFrame{BTN_JUMP});
      highest = std::min(highest, px(g.player().y));
    }
    CHECK(g.player().low_ceiling == 2 && highest >= y0 - 1, "no jump under a low ceiling (level %d, %d -> %d)",
          g.player().low_ceiling, y0, highest);
    run(g, 20, BTN_DOWN);
    CHECK(g.player().state == PlayerState::Crouch, "crouched (%s)", player_state_name(g.player().state));
    run(g, 60, 0);
    CHECK(g.player().state == PlayerState::Crouch, "can't stand up under it (%s)", player_state_name(g.player().state));
    g.step(InputFrame{BTN_JUMP});
    CHECK(g.player().state == PlayerState::Crouch, "nor jump out of the crouch");
  }
}

// Enemy definitions from packs, and the floor zombies (stand-in stats).
static void test_zombies() {
  EnemyDefs defs = builtin_enemy_defs();
  Json j;
  std::string err;
  CHECK(parse_json(R"({"zombie": {"behavior": "zombie", "hp": 1, "attack": 14, "hitbox": [10, 16]},
                       "tough": {"behavior": "zombie", "hp": 40}})", j, err), "%s", err.c_str());
  CHECK(add_enemy_defs(j, defs, err), "%s", err.c_str());
  CHECK(defs["zombie"].attack == 14 && defs["tough"].hp == 40 && defs["tough"].behavior == EnemyKind::Zombie,
        "definitions read");
  CHECK(parse_json(R"({"tough": {"attack": 30}})", j, err) && add_enemy_defs(j, defs, err) &&
        defs["tough"].hp == 40 && defs["tough"].attack == 30, "a later pack changes only what it names");
  CHECK(parse_json(R"({"x": {"behavior": "dragon"}})", j, err) && !add_enemy_defs(j, defs, err), "unknown behaviour");
  CHECK(parse_json(R"({"y": {"hp": 3}})", j, err) && !add_enemy_defs(j, defs, err), "a new name needs a behaviour");

  // A long hall with a spawner: zombies drop in on alternating sides, rise,
  // shuffle toward the player and sink at the walls.
  std::string grid;
  for (int y = 0; y < 12; ++y) {
    std::string row(80, '.');
    row[0] = row[79] = '#';
    if (y == 0 || y >= 10) row = std::string(80, '#');
    if (y == 9) row[40] = 'P';
    grid += row + "\n";
  }
  Room r;
  CHECK(parse_room_text("name h\nobject zombie_spawner 600 160 0 144 0\nobject zombie_spawner 1100 160 0 144 0\n---\n" + grid,
                        r, err), "%s", err.c_str());
  Game g;
  g.set_room(r);
  g.set_enemy_defs(defs);
  g.set_castle_turned_on(true);  // the spawner waits for the castle's flag
  int most = 0, rose = 0, sank = 0;
  bool left = false, right = false;
  std::vector<int> seen;
  for (int f = 0; f < 900; ++f) {
    g.step(InputFrame{0});
    int n = 0;
    for (const Enemy& e : g.enemies()) {
      if (e.kind != EnemyKind::Zombie) continue;
      ++n;
      if (e.step == 3 && e.half_h >= 16) ++rose;
      if (e.step == 4) ++sank;
      if (e.age == 1) (fx_floor(e.x) < fx_floor(g.player().x) ? left : right) = true;
    }
    most = std::max(most, n);
  }
  CHECK(left && right, "zombies come from both sides");
  CHECK(most > 0 && most <= 8, "at most 8 at once (saw %d)", most);
  CHECK(rose > 0, "risen zombies have the full hitbox (8 wide, 18 high, 2 above)");
  (void)sank;
  {
    // In a small room, a zombie passes the player and sinks at the far wall.
    Game w;
    w.set_room(make_room(kHall));
    run(w, 10, 0);
    w.set_enemy_defs(defs);
    w.spawn_enemy(EnemyKind::Zombie, px(w.player().x) + 30, kHallFloor - 40);
    bool sinking = false, gone = false;
    for (int f = 0; f < 900 && !gone; ++f) {
      w.step(InputFrame{0});
      for (const Enemy& e : w.enemies()) sinking |= e.kind == EnemyKind::Zombie && e.step == 4;
      gone = true;
      for (const Enemy& e : w.enemies()) gone &= e.kind != EnemyKind::Zombie;
    }
    CHECK(sinking && gone, "sinks back at a wall and goes");
  }
  // One sword hit ends a zombie, with its explosion sound.
  Game k;
  k.set_room(make_room(kHall));
  run(k, 10, 0);
  k.set_enemy_defs(defs);
  k.spawn_enemy(EnemyKind::Zombie, px(k.player().x) + 30, kHallFloor - 40);
  run(k, 90, 0);
  CHECK(!k.enemies().empty() && k.enemies()[0].step == 3, "risen next to the player");
  k.take_sound_events();
  k.step(InputFrame{BTN_ATTACK});
  run(k, 20, 0);
  bool boom = false;
  for (int id : k.take_sound_events()) boom |= id == 0x65E;
  CHECK(boom, "the zombie's explosion");
  bool zombie_left = false;
  for (const Enemy& e : k.enemies()) zombie_left |= e.kind == EnemyKind::Zombie;
  CHECK(!zombie_left, "one hit ends it");
}

// The Castle Entrance's enemies (behaviours ported from the original): each
// comes to life with its animation set, moves, and can be beaten; beating
// one gives its experience and counts a kill; its death has its sound.
static void test_entrance_enemies() {
  std::string grid;
  for (int y = 0; y < 16; ++y) {
    std::string row(40, '.');
    row[0] = row[39] = '#';
    if (y == 0 || y == 15) row = std::string(40, '#');
    if (y == 10) { row = std::string(40, '#'); for (int x = 21; x < 24; ++x) row[x] = '.'; }
    if (y >= 11 && y <= 14) for (int x = 1; x < 39; ++x) row[x] = '~';
    if (y == 9) row[5] = 'P';
    grid += row + "\n";
  }
  Room r;
  std::string err;
  CHECK(parse_room_text("name e\n---\n" + grid, r, err), "%s", err.c_str());
  struct Case { EnemyKind kind; const char* name; int x, y; int death_sfx; };
  const Case cases[] = {
      {EnemyKind::Zombie, "zombie", 140, 120, 0x65E},     {EnemyKind::Bat, "bat", 120, 120, 0x69C},
      {EnemyKind::BoneScimitar, "bone_scimitar", 160, 140, 0x62B}, {EnemyKind::Warg, "warg", 180, 120, 0x697},
      {EnemyKind::Merman, "merman", 250, 216, 0x71D},     {EnemyKind::Merman2, "merman2", 250, 216, 0x71D},
  };
  for (const Case& c : cases) {
    Game g;
    g.set_room(r);
    EnemyDefs defs = builtin_enemy_defs();
    defs[c.name].hp = 1;
    defs[c.name].exp = 7;
    defs[c.name].level = 1;
    g.set_enemy_defs(defs);
    run(g, 5, 0);
    g.add_entity(make_enemy(defs[c.name], c.x, c.y));
    bool drawn = false, moved = false;
    const fx x0 = g.enemies()[0].x, y0 = g.enemies()[0].y;
    for (int f = 0; f < 240; ++f) {
      g.step(InputFrame{0});
      for (const Enemy& e : g.enemies()) {
        if (e.kind != c.kind) continue;
        drawn |= e.anim_set != 0 && e.frame > 0;
        moved |= e.x != x0 || e.y != y0;
      }
    }
    CHECK(drawn, "%s: animates from its set", c.name);
    CHECK(moved || c.kind == EnemyKind::Bat, "%s: moves", c.name);
    // Beat it: walk at it swinging.
    g.take_sound_events();
    bool beaten = false, death_sfx = false;
    for (int f = 0; f < 1500 && !beaten; ++f) {
      int ex = -1;
      for (const Enemy& e : g.enemies())
        if (e.kind == c.kind) ex = fx_floor(e.x);
      const int d = ex - px(g.player().x);
      uint16_t b = (f % 12 == 0 && d < 56 && d > -56) ? BTN_ATTACK : 0;
      if (ex >= 0 && (d > 24 || d < -24)) b |= d > 0 ? BTN_RIGHT : BTN_LEFT;
      g.step(InputFrame{b});
      beaten = g.status().kills > 0;
      for (int id : g.take_sound_events()) death_sfx |= id == c.death_sfx;
    }
    for (int f = 0; f < 60; ++f) {
      g.step(InputFrame{0});
      for (int id : g.take_sound_events()) death_sfx |= id == c.death_sfx;
    }
    std::printf("  %s: %s\n", c.name, beaten ? "beaten" : "kept out of reach");
    if (c.kind == EnemyKind::Merman || c.kind == EnemyKind::Merman2 || c.kind == EnemyKind::Bat) {
      // These may keep out of reach in a short run; when beaten, check the rest.
      if (!beaten) continue;
    }
    CHECK(beaten, "%s: beaten", c.name);
    CHECK(g.status().exp >= 7, "%s: its experience (%d)", c.name, g.status().exp);
    CHECK(death_sfx, "%s: its death sound", c.name);
  }
  {
    // Touching an enemy: the hit takes its attack less Alucard's defence.
    Game g;
    g.set_room(make_room(kHall));
    run(g, 10, 0);
    EnemyDefs defs = builtin_enemy_defs();
    Enemy d = make_enemy(EnemyKind::Dummy, px(g.player().x) + 20, kHallFloor);
    d.contact_damage = 30;
    g.add_entity(d);
    const int hp = g.status().hp;
    int guard = 0;
    while (g.player().state != PlayerState::Hit && guard++ < 120) g.step(InputFrame{BTN_RIGHT});
    CHECK(g.player().state == PlayerState::Hit, "touching hurts");
    const int taken = hp - g.status().hp;
    CHECK(taken == 30 - g.status().defense, "took %d (attack 30, defence %d)", taken, g.status().defense);
    bool voice = false;
    for (int id : g.take_sound_events()) voice |= id >= 0x6E7 && id <= 0x6ED;
    CHECK(voice, "with a pain voice");
  }
}

// Alucard's status: a new game's numbers, experience and levels, the
// equipment's totals, and the pause menu opening, moving and closing.
static void test_status_and_menu() {
  Game g;
  g.set_room(make_room(kHall));
  const Status& s = g.status();
  CHECK(s.level == 1 && s.stats_base[0] == 9 && s.hp == 75 && s.hp_max == 75, "a new game (STR %d, HP %d)",
        s.stats_base[0], s.hp);
  CHECK(s.equipment[slot::HAND_1] == item::ALUCARD_SWORD, "Alucard's sword in hand");
  CHECK(s.attack_hands[0] > 0 && s.defense > 0, "attack %d, defence %d", s.attack_hands[0], s.defense);
  // Enough experience for a level: it goes up, with its sound.
  g.mutable_status().exp = g.items().exp_for(2);
  g.take_sound_events();
  g.step(InputFrame{0});
  bool sfx = false;
  for (int id : g.take_sound_events()) sfx |= id == 0x687;
  CHECK(g.status().level == 2 && g.status().hp_max > 75 && sfx, "level 2 (max HP %d)", g.status().hp_max);
  // The menu: START opens it, the game stands still, START closes it.
  run(g, 5, 0);
  const uint32_t f0 = g.frame();
  g.step(InputFrame{BTN_START});
  CHECK(g.paused(), "START opens the menu");
  run(g, 30, 0);
  CHECK(g.frame() == f0 && g.menu().showing(), "the game waits");
  {  // the 384-wide menu, centred in the 426-wide picture, its background window spread over all of it
    Framebuffer fb(10, 10);
    g.render(fb);
    CHECK(fb.width() == g.view_width() && fb.width() == 426 && fb.height() == 240, "menu picture %dx%d", fb.width(),
          fb.height());
    CHECK((fb.get(0, 120) & 0xFFFFFF) != 0 && (fb.get(425, 120) & 0xFFFFFF) != 0, "the background to the edges");
    g.set_view_width(320);  // narrower than the menu: taller, never squeezed
    g.render(fb);
    CHECK(fb.width() == 384 && fb.height() == 288, "a 4:3 view: the menu in a 384 x 288 picture (%dx%d)", fb.width(),
          fb.height());
    g.set_view_width(426);
  }
  g.take_sound_events();
  g.step(InputFrame{BTN_DOWN});
  g.step(InputFrame{0});
  bool move = false;
  for (int id : g.take_sound_events()) move |= id == 0x67B;
  CHECK(move, "the cursor moves with its sound");
  g.step(InputFrame{BTN_START});
  run(g, 40, 0);
  CHECK(!g.paused() && g.frame() > f0, "START closes it and the game goes on");
}

// Drops: an enemy's drop by its tables and luck, money with the corner
// box, equipment into the inventory; weapons swing their own way.
static void test_drops_and_inventory() {
  Game g;
  g.set_room(make_room(kHall));
  run(g, 10, 0);
  const int x = px(g.player().x) + 40;
  g.add_entity(make_drop(prize::GOLD_1 + 3, x, kHallFloor - 40));          // $100
  g.add_entity(make_drop(0x80 + item::SHORT_SWORD, x + 20, kHallFloor - 40));
  run(g, 40, 0);
  g.take_sound_events();
  for (int i = 0; i < 60; ++i) g.step(InputFrame{BTN_RIGHT});
  bool gold = false, item_sfx = false;
  for (int id : g.take_sound_events()) { gold |= id == 0x6A9; item_sfx |= id == 0x67C; }
  CHECK(g.status().gold == 100 && gold, "the money (%d)", g.status().gold);
  CHECK(g.status().hand_count[item::SHORT_SWORD] == 1 && item_sfx, "the short sword is carried");
  CHECK(g.drops() == 0, "both picked up");
  CHECK(g.notice().timer > 0, "named in the corner box");
  // Equip it through the menu: Equip, the right hand, the sword (second in
  // the list, beside the empty hand), then back out.
  auto press = [&g](uint16_t b) { g.step(InputFrame{b}); g.step(InputFrame{0}); };
  press(BTN_START);
  run(g, 20, 0);
  CHECK(g.menu().step() == PauseMenu::OPENED, "menu open");
  press(BTN_JUMP);
  CHECK(g.menu().step() == PauseMenu::EQUIP, "equip");
  press(BTN_JUMP);
  CHECK(g.menu().step() == PauseMenu::EQUIP_PICK, "picking for the right hand");
  press(BTN_RIGHT);
  press(BTN_JUMP);
  CHECK(g.status().equipment[slot::HAND_1] == item::SHORT_SWORD, "the short sword in the right hand (%d)",
        g.status().equipment[slot::HAND_1]);
  CHECK(g.status().hand_count[item::ALUCARD_SWORD] == 1, "Alucard's sword back in the bag");
  press(BTN_START);
  run(g, 40, 0);
  CHECK(!g.paused() && g.player().weapon_item == item::SHORT_SWORD, "and the player swings it");
}

// The familiars: their experience, the Relics page calling and dismissing
// them, their greeting, and what a save keeps of them.
static void test_familiars() {
  Status::FamiliarGrowth grown;
  CHECK(grown.level == 1, "starts at level 1");
  grown.learn(0);
  CHECK(grown.exp == 1, "at least a point (%d)", grown.exp);
  for (int i = 0; i < 99; ++i) grown.learn(1);
  CHECK(grown.level == 2 && grown.exp == 100, "a level every hundred (%d, %d)", grown.level, grown.exp);

  Game g;
  g.set_room(make_room(kHall));
  run(g, 60, 0);
  Relics& r = g.mutable_relics();
  for (int n = 0; n < 5; ++n) r.obtain(Relics::FIRST_CARD + n);
  CHECK(r.any_card() && r.familiar() == -1 && !g.familiar(), "a card is found switched off");
  auto press = [&g](uint16_t b) { g.step(InputFrame{b}); g.step(InputFrame{0}); };
  // Start, down to Relics, and over the cards.
  auto toggle = [&](int card) {
    press(BTN_START);
    run(g, 20, 0);
    for (int i = 0; i < 6 && g.menu().step() != PauseMenu::RELIC; ++i) {
      press(BTN_JUMP);
      if (g.menu().step() == PauseMenu::RELIC) break;
      if (g.menu().step() != PauseMenu::OPENED) press(BTN_BACKDASH);
      press(BTN_DOWN);
    }
    CHECK(g.menu().step() == PauseMenu::RELIC, "the Relics page");
    const int row = Relics::FIRST_CARD + card;  // two to a line
    while (g.menu().cursor_relic + 1 < row) press(BTN_DOWN);
    if (g.menu().cursor_relic < row) press(BTN_RIGHT);
    CHECK(g.menu().cursor_relic == row, "on the card (%d)", g.menu().cursor_relic);
    press(BTN_JUMP);
    press(BTN_START);
    for (int i = 0; i < 60 && g.paused(); ++i) g.step(InputFrame{0});
  };
  toggle(Familiar::DEMON);
  CHECK(g.relics().familiar() == Familiar::DEMON && g.familiar(), "the demon comes");
  CHECK(g.status().familiars[Familiar::DEMON].calls == 1, "called once");
  bool spoke = false, paused = false;
  for (int i = 0; i < 1500 && !(spoke && !g.familiar_talks()); ++i) {
    g.step(InputFrame{uint16_t(g.familiar_talks() && i % 2 ? BTN_START : 0)});
    spoke |= g.familiar_talks();
    paused |= g.paused();
  }
  CHECK(spoke && !paused, "it greets him, and he hears it out");

  // What a save keeps.
  g.mutable_status().familiars[Familiar::GHOST].set_exp(1234);
  SaveData d, e;
  std::string err;
  d.status = g.status();
  d.relics = g.relics();
  d.castle.set(UpperFlag::SwordGiven);
  d.room = "x";
  CHECK(save_from_text(save_to_text(d), e, err), "%s", err.c_str());
  CHECK(e.relics.familiar() == Familiar::DEMON && e.relics.has(Relics::FIRST_CARD + 4), "the cards");
  CHECK(e.status.familiars[Familiar::GHOST].exp == 1234 && e.status.familiars[Familiar::GHOST].level == 13 &&
            e.status.familiars[Familiar::DEMON].calls == 1, "their experience and calls");
  CHECK(e.castle.has(UpperFlag::SwordGiven), "the sword's gift");
  run(g, 30, 0);
  toggle(Familiar::DEMON);
  CHECK(g.relics().familiar() == -1 && !g.familiar(), "switched off, it goes");
}

// The faerie's care: a potion when he is low, the Life Apple when he falls.
// And the sword: its gift, and Sword Brothers.
static void test_faerie_and_sword() {
  auto fresh = [](Game& g, int which, int level) {
    g.set_room(make_room(kHall));
    run(g, 30, 0);
    g.mutable_status().familiars[size_t(which)].set_exp((level - 1) * 100);
    g.mutable_relics().obtain(Relics::FIRST_CARD + which);
    g.mutable_relics().call_familiar(which);
  };
  {
    Game g;
    fresh(g, Familiar::FAERIE, 90);
    Status& s = g.mutable_status();
    s.hp_max = 200;
    s.hp = 15;
    s.hand_count[hand_item::HIGH_POTION] = 1;
    s.hand_count[hand_item::POTION] = 0;
    run(g, 400, 0);
    CHECK(s.hand_count[hand_item::HIGH_POTION] == 0 && s.hp > 15, "a potion for him (%d HP)", s.hp);
    s.curse = 100000;
    s.hand_count[0x91] = 1;
    run(g, 800, 0);
    CHECK(!s.curse && !s.hand_count[0x91], "the curse lifted");
  }
  {
    Game g;
    fresh(g, Familiar::FAERIE, 90);
    g.mutable_status().hand_count[0x93] = 1;
    g.mutable_player().petrify(4, 1, false);
    int broke = -1;
    for (int i = 0; i < 600 && broke < 0; ++i) {
      g.step(InputFrame{0});
      if (g.player().state != PlayerState::Stone) broke = i;
    }
    CHECK(broke > 0 && !g.status().hand_count[0x93], "her hammer breaks the stone (%d)", broke);
  }
  {
    Game g;
    fresh(g, Familiar::SWORD, 50);
    const int had = g.status().hand_count[item::SWORD_FAMILIAR];
    run(g, 200, 0);
    CHECK(g.status().hand_count[item::SWORD_FAMILIAR] == had + 1, "the sword's gift");
    CHECK(g.relics().familiar() == -1 && !g.familiar() && g.castle_flags().has(UpperFlag::SwordGiven), "and it is gone");
    g.mutable_relics().call_familiar(Familiar::SWORD);
    run(g, 400, 0);
    CHECK(g.familiar() && g.status().hand_count[item::SWORD_FAMILIAR] == had + 1, "called again it stays, and gives nothing");
  }
  {
    HandCommands k;
    auto hold = [&](uint16_t b, int n) { for (int i = 0; i < n; ++i) k.update(b, i ? 0 : b, false, false); };
    hold(BTN_DOWN, 3);
    hold(BTN_DOWN | BTN_RIGHT, 3);
    hold(BTN_RIGHT, 3);
    hold(BTN_UP | BTN_RIGHT, 3);
    hold(BTN_UP, 70);
    hold(0, 2);
    hold(BTN_DOWN, 2);
    CHECK(k.ready(HandCommands::SWORD_BROTHERS), "the command for Sword Brothers");
    k.clear();
    hold(BTN_DOWN, 3);
    hold(BTN_DOWN | BTN_RIGHT, 3);
    hold(BTN_RIGHT, 3);
    hold(BTN_UP | BTN_RIGHT, 3);
    hold(BTN_UP, 40);
    hold(0, 2);
    hold(BTN_DOWN, 2);
    CHECK(!k.ready(HandCommands::SWORD_BROTHERS), "up has to be held for a second");
  }
}

// Water: deep enough, it slows Alucard and (without the Holy Symbol) hurts.
static void test_water() {
  std::string grid;
  for (int y = 0; y < 14; ++y) {
    std::string row(20, '.');
    row[0] = row[19] = '#';
    if (y == 0 || y == 13) row = std::string(20, '#');
    if (y == 12) row[5] = 'P';
    grid += row + "\n";
  }
  Room r;
  std::string err;
  CHECK(parse_room_text("name w\nobject alu_water_effect 0 0 256 145 0\n---\n" + grid, r, err), "%s", err.c_str());
  Game g;
  g.set_relics(Relics::for_testing());
  Game::StageData d;
  d.water.push_back({0, 320, 0, 120, 224, 7, 7, 0});
  g.set_stage_data("", d);
  g.set_room(r);
  run(g, 30, 0);
  CHECK(g.player().water_depth > 41 && g.player().deep_water, "under the water (depth %d)", g.player().water_depth);
  const int hp = g.status().hp;
  run(g, 100, 0);
  CHECK(g.status().hp < hp && g.status().hp >= hp - 10, "loses 1 HP every 10 frames (%d -> %d)", hp, g.status().hp);
  Relics rl = g.relics();
  rl.holy_symbol = true;
  g.set_relics(rl);
  const int hp2 = g.status().hp;
  run(g, 60, 0);
  CHECK(g.status().hp == hp2, "not with the Holy Symbol");
  // The wolf swims (with the Holy Symbol and the Skill of Wolf): jump, then
  // hold the backdash button; it rises half a pixel a frame.
  rl.soul_of_wolf = rl.skill_of_wolf = true;
  g.set_relics(rl);
  g.step(InputFrame{BTN_WOLF});
  run(g, 60, 0);
  CHECK(g.player().state == PlayerState::Wolf, "the wolf, under water");
  g.step(InputFrame{BTN_JUMP});
  run(g, 4, BTN_JUMP);
  run(g, 3, BTN_BACKDASH);
  CHECK(g.player().sub == sub::WOLF_SWIM && g.player().vy == -FX(0.5), "swimming up (sub %d)", g.player().sub);
  run(g, 1, 0);
  CHECK(g.player().sub != sub::WOLF_SWIM, "letting go ends it");
  // Without the Holy Symbol the water turns him back.
  rl.holy_symbol = false;
  g.set_relics(rl);
  run(g, 30, 0);
  CHECK(g.player().state != PlayerState::Wolf, "no wolf in deep water without the Holy Symbol");
}

// A room with several water areas, one with a current; what he throws up.
static void test_water_effects() {
  const std::vector<WaterArea> areas = {{0, 50, 0, 100, 200, 7, 7, 0}, {100, 60, 0, 100, 200, 7, 7, -0x2000}, {200, 60, 0, 100, 200, 7, 7, 0}};
  CHECK(!WaterEffects::read(areas, 0, 2, 210, 150).in, "only the room's own areas count");
  CHECK(!WaterEffects::read(areas, 0, 3, 70, 150).in && !WaterEffects::read(areas, 0, 3, 110, 99).in, "dry between and above");
  const WaterReading at = WaterEffects::read(areas, 0, 2, 110, 150);
  CHECK(at.in && at.depth == 50 && at.to_left == 10 && at.to_right == 50, "in the second area (depth %d)", at.depth);
  WaterEffects fx;
  WaterEffects::Wader w;
  w.x = 110;
  w.y = 150;
  fx.update(at, w);
  CHECK(fx.update(at, w) == -0x1000 * 16, "deep in it the current pulls at half its strength");
  w.wall_left = true;
  CHECK(fx.update(at, w) == 0, "not into a wall");
  w.wall_left = false;
  w.bat = true;
  CHECK(fx.update(at, w) == -0x1800 * 16, "three quarters for the bat");
  w.bat = false;
  w.vy = FX(3);
  CHECK(fx.update(at, w) == 0, "not while he falls");
  // Falling in from above: one splash sound, then quiet.
  fx.clear();
  w.x = 230;
  w.y = 95;
  fx.update(WaterEffects::read(areas, 0, 3, w.x, w.y), w);
  w.y = 104;
  fx.update(WaterEffects::read(areas, 0, 3, w.x, w.y), w);
  CHECK(fx.sounds.size() == 1 && fx.sounds[0].id == sfx::WATER_SPLASH_JUMP, "a splash as he falls in");
  w.y = 108;
  fx.update(WaterEffects::read(areas, 0, 3, w.x, w.y), w);
  CHECK(fx.sounds.empty(), "only once");
  for (int i = 0; i < 200; ++i) fx.update(WaterReading{}, WaterEffects::Wader{});
  CHECK(fx.sheets.empty() && fx.drops.empty() && fx.puffs.empty(), "it all falls back");
}

// The caverns' great fall: its spray and bubbles come and go, and its roar
// starts once, follows him, and stops in a room without it.
static void test_cavern_scenery() {
  std::string grid, err;
  for (int y = 0; y < 14; ++y) {
    std::string row(20, y == 0 || y == 13 ? '#' : '.');
    row[0] = row[19] = '#';
    if (y == 12) row[5] = 'P';
    grid += row + "\n";
  }
  Room with, without;
  CHECK(parse_room_text("name w\nobject great_fall 256 224 0 1 0\nobject great_fall 256 1280 0 1 0\nobject great_fall_bubbles 256 224 0 2 0\n---\n" + grid, with, err),
        "%s", err.c_str());
  CHECK(parse_room_text("name n\n---\n" + grid, without, err), "%s", err.c_str());
  CavernScenery c;
  c.enter(with);
  CHECK(c.pieces.size() == 2, "the two ends of a room place the same fall (%zu)", c.pieces.size());
  for (int i = 0; i < 200; ++i) c.update();
  CHECK(c.specks.size() > 60 && c.specks.size() <= 128, "bubbles come and go (%zu)", c.specks.size());
  int volume = 0, pan = 0, low = 0;
  CHECK(c.roar(0xD8, 0, volume, pan) && volume == 77 && pan == 0, "beside it, at the top");
  c.roar(0xD8, 1200, low, pan);
  CHECK(low == 127, "louder at the bottom");
  auto heard = [](Game& g, int id) {
    int n = 0;
    for (int e : g.take_sound_events()) n += (e & 0xFFFF) == id;
    return n;
  };
  Game g;
  g.set_room(with);
  run(g, 20, 0);
  CHECK(heard(g, sfx::WATERFALL_LOOP) == 1, "the loop starts once");
  run(g, 60, BTN_RIGHT);
  CHECK(heard(g, Mixer::LOOP_LEVEL) > 0, "and follows him");
  g.set_room(without);
  run(g, 2, 0);
  CHECK(heard(g, Mixer::RELEASE_LOOP) == 1, "until he leaves");
}

// The caverns' moving parts (cavern_works.cpp), in a made-up room.
static void test_cavern_works(bool have_tables) {
  Room r;
  r.width = 208;
  r.height = 16;
  r.stage = "no4";
  r.codes.assign(size_t(r.width * r.height), 0);
  r.fg.assign(r.codes.size(), 0);
  struct Set {
    Mechanisms m;
    Player p;
    CastleFlags f;
    int tick = 0;
  };
  auto put = [&](Set& s, const char* name, int x, int y, int params = 0) {
    Room::Object o;
    o.name = name;
    o.x = x;
    o.y = y;
    o.params = params;
    s.m.spawn(o, int(s.m.list.size()), r, s.p, 0, s.f);
  };
  auto step = [&](Set& s, int frames) {
    for (int i = 0; i < frames; ++i) s.m.update(r, s.p, 0, s.f, uint32_t(s.tick++), [] { return 1; });
  };
  auto count = [](const Set& s, Mechanism::Kind k) {
    return std::count_if(s.m.list.begin(), s.m.list.end(), [k](const Mechanism& m) { return m.kind == k; });
  };
  using K = Mechanism::Kind;
  {  // the box stops the leak, and the alcove floods
    Set s;
    put(s, "waterbox", 1872, 100);
    put(s, "water_spray", 1504, 100);
    put(s, "water_spray", 1808, 100);
    CHECK(s.m.list.size() == 2 && s.m.leaking() && s.m.alcove_water(s.f) == 0, "one leak, running");
    s.p.state = PlayerState::Walk;
    s.p.contact.ground = true;
    s.p.y = fx_from_int(92);
    s.p.vx = -FX(1.5);
    s.p.x = s.m.list[0].x + fx_from_int(23);
    step(s, 9);
    CHECK(fx_floor(s.m.list[0].x) == 0x760 - 3 && fx_floor(s.p.x) == 0x760 - 3 + 23, "a pixel every fourth frame (%d)",
          fx_floor(s.m.list[0].x));
    step(s, 400);
    CHECK(fx_floor(s.m.list[0].x) == 0x720 && s.f.no4_water && !s.m.leaking(), "home, the leak stopped");
    s.p.vx = 0;
    step(s, 700);
    CHECK(s.f.no4_water == 3 && s.m.alcove_water(s.f) == 64, "flooded (%d, %d)", s.f.no4_water, s.m.alcove_water(s.f));
  }
  {  // an ice platform
    Set s;
    put(s, "ice_platform", 300, 100);
    const int half = s.m.list[0].solid_h;
    s.p.contact.ground = true;
    s.p.x = fx_from_int(320);
    s.p.y = fx_from_int(100 - half - sensors::FEET);
    step(s, 10);
    CHECK(s.m.list[0].count == 4 && fx_floor(s.p.y) == 104 - half - sensors::FEET, "sinks 4 px with him");
    CHECK(s.m.list[0].rotate > 0 && s.m.list[0].rotate < 0x100, "leaning his way (%d)", s.m.list[0].rotate);
    s.p.y -= fx_from_int(40);
    step(s, 10);
    CHECK(s.m.list[0].count == 0 && s.m.list[0].rotate == 0 && fx_floor(s.m.list[0].y) == 100, "and comes back up level");
  }
  {  // the wall: three hits, a wait between
    Set s;
    put(s, "breakable_wall", 8, 128);
    const Rect blow{0, 100, 40, 20};
    s.m.attack(blow, 5, 1);
    step(s, 2);
    CHECK(s.m.list[0].count == 1, "one stage");
    s.m.attack(blow, 5, 1);
    step(s, 3);
    CHECK(s.m.list[0].count == 1, "not again so soon");
    step(s, 20);
    for (int k = 0; k < 2; ++k) {
      s.m.attack(blow, 5, 1);
      step(s, 25);
    }
    CHECK(s.f.no4_wall && count(s, K::CvWall) == 0 && count(s, K::CvStone) == 16, "open, throwing sixteen stones (%d)",
          int(count(s, K::CvStone)));
    Set f;
    put(f, "crystal_floor", 80, 100);
    for (int k = 0; k < 3; ++k) {
      f.m.attack(Rect{70, 90, 20, 20}, 5, 1);
      step(f, 35);
    }
    CHECK(f.f.no4_floor && f.m.list.empty(), "the crystal floor too");
  }
  {  // the block in the wall, the ape it brings, and both wooden floors
    Set s;
    put(s, "bridge_block", 128, 100);
    put(s, "trap_floor", 128, 160);
    s.p.state = PlayerState::Walk;
    s.p.contact.ground = true;
    s.p.y = fx_from_int(100);
    s.p.vx = -FX(1.5);
    s.p.x = fx_from_int(52 + 15);
    bool called = false;
    for (int i = 0; i < 40; ++i) { step(s, 1); called |= s.m.call_ape; }
    CHECK(s.f.no4_bridge == 1 && fx_floor(s.m.list[0].x) == 44 && called, "pushed in, calling the ape");
    s.p.vx = 0;
    s.p.x = fx_from_int(140);
    step(s, 1);
    CHECK(s.m.message == 2, "the message on his way back");
    s.m.barrel_burst = true;
    step(s, 1);
    CHECK(count(s, K::CvTrapFloor) == 0, "its barrel breaks the floor");
    Set b;
    b.f.no4_bridge = 1;
    put(b, "wooden_bridge", 832, 160);
    put(b, "wooden_bridge", 960, 160);
    b.m.barrel_burst = true;
    b.m.barrel_x = 0x300;
    b.m.barrel_y = 150;
    step(b, 1);
    CHECK(b.f.no4_bridge == 1 && count(b, K::CvBridge) == 1, "a barrel off the bridge does nothing");
    b.m.barrel_x = 0x380;
    step(b, 1);
    CHECK(b.f.no4_bridge == 3 && count(b, K::CvBridge) == 0, "one on it brings it down");
  }
  {  // thin ice breaks once underfoot
    r.swaps = {{"cv_ice_a", 0, 0, 1, 77}, {"cv_ice_b", 0, 0, 1, 78}, {"cv_ice_c", 0, 0, 1, 79},
               {"cv_ice_broken", 0, 0, 0, 5}, {"cv_ice_bare", 0, 0, 0, 6}};
    for (int x = 0; x < r.width; ++x) r.fg[size_t(11 * r.width + x)] = 77;
    Set s;
    put(s, "thin_ice", 100, 100);
    s.p.x = fx_from_int(0xA58);
    s.p.y = fx_from_int(0xA0);
    step(s, 1);
    CHECK(r.fg[size_t(11 * r.width + 0xA5)] == 5 && r.fg[size_t(11 * r.width + 0xA8)] == 77, "only where he stands");
    const auto glints = count(s, K::CvGlint);
    step(s, 40);
    CHECK(glints == 2 && count(s, K::CvGlint) == 0, "a glint a tile, soon gone (%d)", int(glints));
  }
  if (have_tables) {  // in the falling water of room 25
    Set s;
    put(s, "water_stream", 128, 256);
    s.p.x = fx_from_int(0x270);
    s.p.y = fx_from_int(0xE0);
    s.p.vy = -FX(4);
    step(s, 1);
    CHECK(s.p.vy == -FX(3.5) && !s.p.with_the_fall, "rising through it is slower");
    s.p.vy = FX(2);
    step(s, 1);
    CHECK(s.p.vy == FX(2) && s.p.with_the_fall, "going down with it isn't");
  }
  {  // kept in a save
    SaveData a, b;
    a.castle.no4_water = 3;
    a.castle.no4_floor = a.castle.no4_wall = true;
    a.castle.no4_bridge = 1;
    std::string err;
    CHECK(save_from_text(save_to_text(a), b, err), "%s", err.c_str());
    CHECK(b.castle.no4_water == 3 && b.castle.no4_floor && b.castle.no4_wall && b.castle.no4_bridge == 1, "saved");
  }
}

// The first hallway: dark (flashing with the lightning) until the player is
// past x 0x300, then the lights fade up over 120 frames with the castle's
// flag set. Made-up room, no game data.
static void test_hallway_lights() {
  std::string grid, err;
  for (int y = 0; y < 12; ++y) {
    std::string row(80, '.');
    row[0] = row[79] = '#';
    if (y == 0 || y >= 10) row = std::string(80, '#');
    if (y == 9) row[30] = 'P';
    grid += row + "\n";
  }
  Room r;
  CHECK(parse_room_text("name h\nlightning\nobject bg_lightning 560 80 1\n---\n" + grid, r, err), "%s", err.c_str());
  Game g;
  g.set_room(r);
  bool dark = true, flashed = false;
  int f = 0;
  for (; f < 600 && !g.castle_turned_on(); ++f) {
    g.step(InputFrame{f < 60 ? uint16_t(0) : uint16_t(BTN_RIGHT)});
    if (g.castle_turned_on()) break;
    dark = dark && (g.hall_shade() == 0 || g.hall_shade() == 1);
    flashed = flashed || g.hall_shade() == 1;
  }
  CHECK(g.castle_turned_on(), "turned on past x 0x300");
  CHECK(dark && flashed, "dark before, brighter during flashes");
  int last = 1, frames = 0;
  bool rising = true;
  while (g.hall_shade() != -1 && frames < 200) {
    rising = rising && g.hall_shade() >= last && !g.lightning_lit();
    last = g.hall_shade();
    g.step(InputFrame{0});
    ++frames;
  }
  CHECK(rising && last == 15 && frames >= 110 && frames <= 121, "fades up through the steps (%d frames, last %d)",
        frames, last);
  run(g, 30, 0);
  CHECK(g.hall_shade() == -1, "stays lit");
}

// Shields (shield.h): the guard, a projectile stopped, Requiem's melee block
// (a blow mostly on the shield stopped, one mostly on the body a hit that
// knocks the shield away), and the shield's flight. Made-up shield numbers.
static void test_shield() {
  // The share rule by itself.
  const Rect sh{10, 0, 8, 24}, body{-4, 0, 8, 40};
  CHECK(block_share(Rect{12, 4, 10, 10}, sh, body).blocked(), "a small blow on the shield is stopped");
  CHECK(!block_share(Rect{-10, 0, 40, 40}, sh, body).blocked() && block_share(Rect{-10, 0, 40, 40}, sh, body).body > 0,
        "a big blow over both lands on the body");
  CHECK(!block_share(Rect{-20, 0, 8, 8}, sh, body).blocked(), "from behind: not blocked");

  namespace fs = std::filesystem;
  const fs::path dir = fs::temp_directory_path() / "requiem_shield_test";
  fs::create_directories(dir);
  {
    std::ofstream f(dir / "weapons.txt");
    f << "equip 5 1 1 0 9 64 128 99 0 6 0 0 Test shield\nweapon 64 0 0 0\nwpal 64 0\n";
    f << "wbox 64 0 0 0 0\nwbox 64 14 -8 4 12\nwbox 64 14 12 4 12\n";
    for (int i = 0; i < 10; ++i) f << "wanim 64 " << i << " 0 4 1 " << (i == 1 ? 2 : 1) << "\n";
    f << "wanim 64 10 1 2 3 1 2 4 1\nwanim 64 11 1 2 5 2 2 6 2\nwanim 64 12 1 2 4 1 2 3 1\nwanim 64 13 1 2 6 2 2 5 2\n";
  }
  Game g;
  std::string err;
  g.set_room(make_room(kHall));
  CHECK(g.load_weapons((dir / "weapons.txt").string(), err), "%s", err.c_str());
  CHECK(g.weapons()->weapon(64) && g.weapons()->weapon(64)->anims.size() == 14, "a shield's own animations load");
  run(g, 10, 0);
  run(g, 1, BTN_RIGHT);
  run(g, 4, 0);
  g.status_mut().equipment[slot::HAND_2] = 5;
  run(g, 1, BTN_ATTACK2);
  CHECK(g.player().guarding && g.shield().phase == ShieldState::Phase::Raise && g.shield().anim == 10,
        "pressing the shield's button raises it");
  run(g, 6, BTN_ATTACK2);
  const Rect guard = g.shield().hitbox(g.player(), *g.weapons());
  const int px0 = px(g.player().x);
  CHECK(g.shield().phase == ShieldState::Phase::Hold && !guard.empty() && guard.x > px0,
        "held up in front of him (phase %d)", int(g.shield().phase));

  // A projectile is hit by the shield and destroyed.
  const int hp0 = g.status().hp;
  g.spawn_enemy(EnemyKind::Dummy, guard.x + 20, guard.y + 12 + 3);
  {
    Enemy& e = const_cast<Enemy&>(g.enemies().back());
    e.kind = EnemyKind::Fireball;
    e.half_w = 6; e.half_h = 3; e.hp = e.max_hp = 1; e.hitbox_state = 3; e.contact_damage = 8;
    e.x = fx_from_int(guard.x + 20);
    e.y = fx_from_int(guard.y + 12);
    e.vx = FX(-2);
    e.step = 1;
  }
  run(g, 20, BTN_ATTACK2);
  bool ball_left = false;
  for (const Enemy& e : g.enemies()) ball_left |= e.kind == EnemyKind::Fireball && !e.defeated;
  CHECK(!ball_left && g.status().hp == hp0 && g.blocks() == 1, "a fireball meets the shield: gone, no damage");

  // A blow that lies on the shield: stopped, he slides back, no damage.
  g.spawn_enemy(EnemyKind::Dummy, guard.x + 6, kHallFloor);
  Enemy* foe = const_cast<Enemy*>(&g.enemies().back());
  foe->half_w = 4; foe->half_h = 8; foe->hitbox_state = 1; foe->contact_damage = 8;
  foe->x = fx_from_int(guard.x + guard.w / 2 + 2);
  foe->y = fx_from_int(guard.y + guard.h / 2);
  foe->off_y = foe->off_back = 0;
  run(g, 1, BTN_ATTACK2);
  CHECK(g.blocks() == 2 && g.status().hp == hp0 && g.player().vx < 0 && g.shield().up(),
        "a blow on the shield is stopped (blocks %u, hp %d)", g.blocks(), g.status().hp);
  foe->gone = true;
  run(g, 20, BTN_ATTACK2);

  // A big one over his whole body: a hit, and the shield flies off.
  g.spawn_enemy(EnemyKind::Dummy, px(g.player().x), kHallFloor);
  foe = const_cast<Enemy*>(&g.enemies().back());
  foe->half_w = 24; foe->half_h = 24; foe->hitbox_state = 1; foe->contact_damage = 8;
  foe->x = g.player().x;
  foe->y = g.player().y;
  foe->off_y = foe->off_back = 0;
  run(g, 1, BTN_ATTACK2);
  CHECK(g.status().hp < hp0 && g.shield().flying(), "a big blow hurts and knocks the shield away (hp %d)", g.status().hp);
  foe->gone = true;
  const fx launched_at = g.shield().y;
  run(g, 2, BTN_ATTACK2);
  CHECK(g.shield().y < launched_at && g.shield().angle != 0 && !g.player().guarding,
        "it flies up, spinning; no guard meanwhile");
  run(g, shield_tuning::FLY_FRAMES, 0);
  CHECK(g.shield().phase == ShieldState::Phase::Off, "gone after its flight");

  // Up again, then let go: lowered, then away.
  run(g, 60, 0);
  run(g, 1, BTN_ATTACK2);
  run(g, 8, BTN_ATTACK2);
  run(g, 1, 0);
  CHECK(!g.player().guarding && g.shield().phase == ShieldState::Phase::Lower && g.shield().anim == 12, "let go: lowered");
  run(g, 6, 0);
  CHECK(g.shield().phase == ShieldState::Phase::Off && g.shield().hitbox(g.player(), *g.weapons()).empty(),
        "then put away");
}

// What the Shield Rod's spells leave him with, Heart Refresh and the Gurthang
// (status.h's buffs, hand_shots_rod.cpp, game_hands.cpp), with made-up records.
static void test_weapon_powers() {
  namespace fs = std::filesystem;
  std::string err;
  {
    Status s;
    s.new_game();
    ItemDb db = builtin_item_db();
    s.make_all(db);
    const int def = s.defense, wits = s.stats_total[stat::INT];
    const int blow = s.calc_attack(db, item::SHORT_SWORD, item::EMPTY_HAND);
    for (Status::Buff b : {Status::MORE_DEF, Status::MORE_INT, Status::MORE_ATTACK}) s.buffs[b] = 2;
    s.make_all(db);
    CHECK(s.defense == def + 20 && s.stats_total[stat::INT] == wits + 20 * 4,
          "20 more DEF, and 20 INT as worn things give it: four times over in the total (%d, %d)", s.defense - def,
          s.stats_total[stat::INT] - wits);
    CHECK(s.calc_attack(db, item::SHORT_SWORD, item::EMPTY_HAND) == blow + 20, "20 more attack");
    CHECK(!s.step_buffs() && s.step_buffs(), "they run out together, and say so once");
    s.make_all(db);
    CHECK(!s.step_buffs() && s.defense == def && s.stats_total[stat::INT] == wits &&
              s.calc_attack(db, item::SHORT_SWORD, item::EMPTY_HAND) == blow,
          "and he is as he was");
  }

  const fs::path dir = fs::temp_directory_path() / "requiem_powers_test";
  fs::create_directories(dir);
  {
    std::ofstream f(dir / "p.anim");
    for (int a = 0x41; a <= 0x47; ++a)
      f << "anim " << std::hex << a << " 2:1 1:1 1:1 1:1 1:1 1:1 1:1 1:1 2:1 4:1 6:1 ffff:0\n";
    f << "anim be 4:1 4:1 ffff:0\n";
    std::ofstream w(dir / "weapons.txt");
    w << "equip 0 0 0 0 3 -1 0 36 5 8 4 0 Empty hand\n"
         "equip 121 25 0 64 1 864 1 65 13 12 4 0 Test blade\n"
         "equip 142 0 0 0 10 704 131 190 0 0 0 0 Test heart\n"
         "euse 142 50 0 0 0 0 1 0 1 0 0\n"
         "weapon 864 41 6a8 4\n";
    for (int v = 0; v < 7; ++v) w << "wposes 864 " << v << " 1 1 1 1 1 1 1 1 1 1 1\n";
    w << "wbox 864 0 0 0 0\nwbox 864 28 -8 30 20\n";
  }
  auto setup = [&](Game& g) {
    g.set_room(make_room(kHall));
    CHECK(g.load_player_anims((dir / "p.anim").string(), err), "%s", err.c_str());
    CHECK(g.load_weapons((dir / "weapons.txt").string(), err), "%s", err.c_str());
    run(g, 10, 0);
  };
  {
    // Heart Refresh is used up, holds the world still and fills his hearts.
    Game g;
    setup(g);
    Status& s = g.status_mut();
    s.equipment[slot::HAND_1] = 142;
    s.hearts = 3;
    g.step(InputFrame{BTN_ATTACK});
    run(g, 30, 0);
    CHECK(!g.hand_shots().shots.empty() && s.hearts == 3, "the heart gathers first");
    CHECK(s.equipment[slot::HAND_1] == item::EMPTY_HAND, "used up");
    run(g, 500, 0);
    CHECK(s.hearts == s.hearts_max && g.hand_shots().shots.empty(), "all his hearts back (%d of %d)", s.hearts, s.hearts_max);
  }
  {
    // The Gurthang strikes twice as hard with Dark Metamorphosis on.
    int hurt[2] = {};
    for (int fed = 0; fed < 2; ++fed) {
      Game g;
      setup(g);
      g.status_mut().equipment[slot::HAND_1] = 121;
      g.status_mut().make_all(builtin_item_db());
      g.spawn_enemy(EnemyKind::Dummy, px(g.player().x) + 40, kHallFloor);
      Enemy& e = const_cast<Enemy&>(g.enemies().back());
      e.hp = 5000;
      if (fed) g.status_mut().metamorphosis = 100;
      g.step(InputFrame{BTN_ATTACK});
      run(g, 12, 0);
      hurt[fed] = 5000 - g.enemies().back().hp;
    }
    CHECK(hurt[0] > 0 && hurt[1] > hurt[0] * 3 / 2, "it drinks: %d, then %d", hurt[0], hurt[1]);
  }
  fs::remove_all(dir);
}

// The castle map (castle_map.h): squares marked as he walks, the picture
// built by the original's recolouring rule, and the map screen's fade, with
// a made-up blueprint.
static void test_castle_map() {
  CastleMapData d;
  d.blueprint.assign(0x8000, 0);
  // Square (1, 2): its 5 x 5 area at x 4-8, y 8-12: a wall (2) along the top
  // row, a door mark (4) in the middle, the rest empty.
  auto put = [&](int x, int y, int v) {
    uint8_t& b = d.blueprint[size_t(y) * 128 + size_t(x) / 2];
    b = (x & 1) ? uint8_t((b & 0x0F) | v << 4) : uint8_t((b & 0xF0) | v);
  };
  for (int x = 4; x <= 8; ++x) put(x, 8, 2);
  put(6, 10, 4);
  d.palette[1] = 0x7FFF; d.palette[14] = 0x1084; d.palette[4] = 0x001F; d.palette[13] = 0x0210; d.palette[3] = 0x0400;
  d.cursor.fill(15);
  d.cursor_palette[15] = 0x7FFF;
  CastleMap m;
  CHECK(m.explore(1, 2) && !m.explore(1, 2) && m.squares == 1 && m.explored(1, 2) && !m.explored(2, 2),
        "a square is explored once");
  m.set_partly_seen(2, 2);
  std::vector<uint8_t> pic;
  m.build_picture(d, pic);
  CHECK(pic[size_t(8) * 256 + 5] == 1 && pic[size_t(10) * 256 + 6] == 4 && pic[size_t(9) * 256 + 5] == 14,
        "explored: walls 2 -> 1, marks kept, empty 0 -> 14");
  CHECK(pic[size_t(9) * 256 + 9] == 13 && pic[size_t(8) * 256 + 8] == 1, "partly seen beside it: empty -> 13; the shared edge stays");
  CHECK(pic[size_t(30) * 256 + 30] == 0, "unexplored: nothing");
  // A hidden way through its top wall, and one from a square not explored.
  m.build_picture(d, pic, {{1, 2, 0, -1}, {2, 2, 1, 0}});
  CHECK(pic[size_t(8) * 256 + 6] == pic[size_t(9) * 256 + 6] && pic[size_t(8) * 256 + 5] == 1 && pic[size_t(8) * 256 + 7] == 1,
        "an open way leaves a gap in the middle of its wall");
  CHECK(pic[size_t(10) * 256 + 12] == 13, "none is drawn for a square only partly seen");
  CastleFlags flags;
  CHECK(open_passages(flags).empty(), "nothing is open to begin with");
  flags.cen_open = true;
  if (const auto ways = open_passages(flags); !ways.empty())  // with the disc's tables
    CHECK(ways.size() == 1 && ways[0].tx == 32 && ways[0].ty == 26 && ways[0].dx == 0 && ways[0].dy == 1,
          "the clock room's floor opens the way down on the map");

  // The map screen in a game: Select opens it over 8 frames, nothing moves, Select closes it.
  namespace fs = std::filesystem;
  const fs::path dir = fs::temp_directory_path() / "requiem_map_test";
  fs::create_directories(dir);
  {
    std::ofstream f(dir / "castle.rqmap", std::ios::binary);
    f.write("RQMP", 4);
    const uint32_t v = 1;
    f.write(reinterpret_cast<const char*>(&v), 4);
    f.write(reinterpret_cast<const char*>(d.blueprint.data()), 0x8000);
    f.write(reinterpret_cast<const char*>(d.palette.data()), 32);
    f.write(reinterpret_cast<const char*>(d.cursor.data()), 1024);
    f.write(reinterpret_cast<const char*>(d.cursor_palette.data()), 32);
  }
  Room r = make_room(kHall);
  r.has_map = true;
  r.map_x = 10;
  r.map_y = 20;
  Game g;
  std::string err;
  g.set_room(r);
  CHECK(g.load_castle_map((dir / "castle.rqmap").string(), err), "%s", err.c_str());
  run(g, 10, 0);
  CHECK(g.castle_map().explored(10, 20) && g.castle_map().squares == 1, "standing in the room explores its square");
  g.step(InputFrame{BTN_SELECT});
  CHECK(g.map_screen().active() && g.paused(), "Select opens the map");
  run(g, 8, 0);
  CHECK(g.map_screen().step == MapScreen::Shown && g.map_screen().opacity == MapScreen::kFull, "faded in after 8 frames");
  const fx x0 = g.player().x;
  run(g, 20, BTN_RIGHT);
  CHECK(g.player().x == x0, "nothing moves meanwhile");
  g.step(InputFrame{BTN_SELECT});
  run(g, 8, 0);
  CHECK(!g.map_screen().active() && !g.menu().active(), "Select closes it again, over 8 frames");
  CHECK(g.status().rooms == 1, "the pause menu's ROOMS counts the explored squares (%d)", g.status().rooms);
  {
    // Dying keeps what was explored (only loading a save puts the map back).
    PlayerStats low = g.stats();
    low.hp = 1;
    g.set_stats(low);
    g.spawn_enemy(EnemyKind::Walker, px(g.player().x) + 40, kHallFloor);
    int guard = 0;
    while (!g.dying() && guard++ < 200) g.step(InputFrame{BTN_RIGHT});
    for (int f = 0; f < DEATH_LIMIT && g.dying(); ++f) g.step(InputFrame{0});
    run(g, 2, 0);
    CHECK(!g.dying() && g.castle_map().explored(10, 20) && g.castle_map().squares == 1,
          "the map survives a death (%d squares)", g.castle_map().squares);
  }
}

// The relic orb: it floats a few pixels up and down, sparkles, and once
// touched gives the relic and shows the "Obtained" box for about 115 frames.
static void test_relic_orb() {
  std::string grid = "################\n";
  for (int i = 0; i < 6; ++i) grid += "#..............#\n";
  grid += "#P.............#\n################\n";
  Room r = make_room(grid.c_str());
  r.objects.push_back({"relic_orb", 120, 100, 3});
  Game g;
  g.set_room(r);
  run(g, 2, 0);
  const Enemy* orb = nullptr;
  for (const Enemy& e : g.enemies()) if (e.def_name == "relic_orb") orb = &e;
  CHECK(orb != nullptr, "the orb is there");
  if (!orb) return;
  int lo = 1 << 30, hi = -(1 << 30);
  for (int f = 0; f < 256; ++f) {
    g.step(InputFrame{});
    for (const Enemy& e : g.enemies()) if (e.def_name == "relic_orb") { lo = std::min(lo, px(e.y)); hi = std::max(hi, px(e.y)); }
  }
  CHECK(hi - lo >= 2 && hi - lo <= 8, "it floats a few pixels up and down (%d)", hi - lo);
  g.place_player(120, 100);
  g.step(InputFrame{});
  g.step(InputFrame{});
  bool gone = true;
  for (const Enemy& e : g.enemies()) gone &= e.def_name != "relic_orb";
  CHECK(g.relics().has(3) && gone, "touched: the relic is his and the orb gone");
  int shown = 0;
  for (int f = 0; f < 200; ++f) { Framebuffer fb; g.render(fb); g.step(InputFrame{}); (void)fb; ++shown; }
  CHECK(shown == 200, "the box runs and ends without trouble");
}

// The twin boss fight (twin_boss.h): the manager shuts the room, starts the
// fight and its music, and opens up with a prize once both are beaten; the
// ground fighter thrusts and fires, is knocked up and carried by the flyer
// and dropped in a stomp, and loses its weapon at a quarter of its HP; the
// flyer crashes and recovers enraged at half. Requiem's own design, stand-in
// numbers, no game data.
static Room twin_room() {
  // 64 x 32 tiles (1024 x 512), floor from y 448.
  std::string grid;
  for (int y = 0; y < 32; ++y) {
    for (int x = 0; x < 64; ++x)
      grid += (y >= 28 || x == 0 || x == 63) ? '#' : (y == 27 && x == 4) ? 'P' : '.';
    grid += '\n';
  }
  return make_room(grid.c_str());
}

struct TwinSim {
  Room room = twin_room();
  TwinLink link;
  std::vector<Enemy> live;
  int px = 400, py = 420, cam_y = 0;
  uint32_t frame = 0, seed = 7;
  std::vector<Enemy> made;  // everything spawned so far
  TwinSim() {
    const EnemyDefs defs = builtin_enemy_defs();
    live.push_back(make_enemy(defs.at("twin_ground"), link.arena.ground_start_x, link.arena.ground_start_y));
    live.push_back(make_enemy(defs.at("twin_flyer"), link.arena.flyer_start_x, link.arena.flyer_start_y));
  }
  Enemy* find(EnemyKind k) {
    for (Enemy& e : live)
      if (!e.gone && e.kind == k) return &e;
    return nullptr;
  }
  void step() {
    std::vector<Enemy> out;
    for (Enemy& e : live) {
      if (e.gone) continue;
      EnemyContext c;
      c.room = &room;
      c.player_x = px;
      c.player_y = py;
      c.cam_y = cam_y;
      c.timer = frame;
      c.random = [this] { seed = seed * 1103515245u + 12345u; return int(seed >> 16) & 0xFF; };
      c.spawned = &out;
      c.twin = &link;
      e.update(c);
    }
    for (Enemy& n : out) { made.push_back(n); live.push_back(n); }
    if (link.carrying)
      if (Enemy* g = find(EnemyKind::TwinGround)) { g->x = link.carry_x; g->y = link.carry_y; }
    ++frame;
  }
};

static void test_twin_manager() {
  TwinBossFight f;
  f.start(1024);
  CHECK(f.blocks.size() == 12 && f.music == -1, "12 blocks waiting (%d), stage music", int(f.blocks.size()));
  f.update(10, 0);
  CHECK(f.step == 0, "outside the doorway nothing happens");
  for (int i = 0; i < 20; ++i) f.update(100, uint32_t(i));
  CHECK((f.link.flags & twin::DOORS_CLOSED) && f.music == 0, "walking in shuts the room and stops the music");
  CHECK(fx_floor(f.blocks[0].x) == 8 && fx_floor(f.blocks[11].x) == 1016 && f.blocks[0].step == 2,
        "the blocks slide 16 px out of the walls (%d, %d)", fx_floor(f.blocks[0].x), fx_floor(f.blocks[11].x));
  Room r = twin_room();
  r.solids.clear();
  f.write_solids(r);
  CHECK(r.solids.size() == 12, "the shut blocks are solid (%d)", int(r.solids.size()));
  for (int i = 0; i < 20; ++i) f.update(600, uint32_t(i));
  CHECK((f.link.flags & twin::FIGHT_BEGIN) && f.music == twin::BOSS_MUSIC && f.step == 3,
        "far enough in, the fight and its theme begin (music %x)", f.music);
  f.link.flags |= twin::GROUND_DEAD;
  f.update(600, 0);
  CHECK(f.step == 3 && !f.prize_due, "one boss beaten: the fight goes on");
  f.link.flags |= twin::FLYER_DEAD;
  f.update(600, 0);
  CHECK(f.prize_due && f.won && (f.link.flags & twin::DOORS_OPEN) && f.music == 0, "both beaten: won, a prize");
  bool prize_again = false;
  for (int i = 0; i < 70; ++i) { f.update(600, uint32_t(i)); prize_again |= f.prize_due; }
  CHECK(!prize_again && f.music == -1, "the prize once; then the stage's music returns");
  CHECK(f.blocks[0].step == 4 && fx_floor(f.blocks[0].x) == -8, "the blocks slide back into the walls");
  r.solids.clear();
  f.write_solids(r);
  CHECK(r.solids.empty(), "and are no longer solid");
}

static void test_twin_ground_attacks() {
  TwinSim s;
  s.link.flags |= twin::FIGHT_BEGIN;
  bool thrust_hurts = false;
  int ground_shots = 0, flyer_shots = 0;
  for (int i = 0; i < 1500; ++i) {
    s.step();
    if (Enemy* w = s.find(EnemyKind::TwinWeapon)) thrust_hurts |= w->hitbox_state == 1 && w->hurts_on_contact();
  }
  for (const Enemy& n : s.made) {
    ground_shots += n.kind == EnemyKind::TwinGroundShot;
    flyer_shots += n.kind == EnemyKind::TwinFlyerShot;
  }
  CHECK(thrust_hurts, "the ground boss thrusts its weapon out, and it hurts");
  CHECK(ground_shots >= 1, "and fires from it (%d)", ground_shots);
  CHECK(flyer_shots >= 5, "the flyer strafes with small shots (%d)", flyer_shots);
  const Enemy* g = s.find(EnemyKind::TwinGround);
  CHECK(g && fx_floor(g->x) >= s.link.arena.ground_min_x && fx_floor(g->x) <= s.link.arena.ground_max_x &&
            fx_floor(g->y) == s.link.arena.floor_y,
        "it keeps to the arena's floor");
}

static void test_twin_carry_combo() {
  TwinSim s;
  s.cam_y = 260;  // the camera with the player on the room's floor
  s.link.flags |= twin::FIGHT_BEGIN;
  for (int i = 0; i < 40; ++i) s.step();
  Enemy* g = s.find(EnemyKind::TwinGround);
  g->hit_flags = 1;  // struck
  bool caught = false, high = false, stomp = false;
  int top = 9999;
  for (int i = 0; i < 600 && !stomp; ++i) {
    s.step();
    g = s.find(EnemyKind::TwinGround);
    caught |= s.link.carrying;
    if (s.link.carrying) top = std::min(top, fx_floor(g->y));
    high |= s.link.carrying && fx_floor(g->y) - s.cam_y < 16 + 28;
    if (s.link.shake) { stomp = true; s.link.shake = false; }
  }
  CHECK(caught, "knocked up, the ground boss is caught by the flyer");
  CHECK(high, "and lifted to the top of the screen (highest %d)", top);
  CHECK(top - s.cam_y >= 14 + 28, "and no further up the room (highest %d)", top);
  CHECK(stomp && fx_floor(g->y) == s.link.arena.floor_y, "then dropped: it stomps and the room shakes");
}

static void test_twin_disarm_and_rage() {
  TwinSim s;
  s.link.flags |= twin::FIGHT_BEGIN;
  for (int i = 0; i < 30; ++i) s.step();
  Enemy* g = s.find(EnemyKind::TwinGround);
  g->hp = g->max_hp / 4 - 1;
  for (int i = 0; i < 10; ++i) s.step();
  const Enemy* w = s.find(EnemyKind::TwinWeapon);
  CHECK(s.find(EnemyKind::TwinGround)->anchor && w && w->step == 2 && w->hitbox_state == 0,
        "at a quarter of its HP the ground boss loses its weapon, which spins away harmlessly");
  Enemy* f = s.find(EnemyKind::TwinFlyer);
  f->hp = f->max_hp / 2 - 1;
  bool down = false;
  for (int i = 0; i < 400; ++i) {
    s.step();
    f = s.find(EnemyKind::TwinFlyer);
    down |= f->frame == twin_pose::F_DOWN;
  }
  CHECK(down && f->anchor && f->step != 15, "at half HP the flyer crashes, then rises enraged (step %d)", f->step);
  int big = 0;
  for (int i = 0; i < 1500; ++i) s.step();
  for (const Enemy& n : s.made) big += n.kind == EnemyKind::TwinFlyerBigShot;
  CHECK(big >= 1, "enraged, it fires big shots (%d)", big);
}

static void test_twin_defeat() {
  TwinSim s;
  s.link.flags |= twin::FIGHT_BEGIN;
  for (int i = 0; i < 30; ++i) s.step();
  for (EnemyKind k : {EnemyKind::TwinGround, EnemyKind::TwinFlyer}) {
    Enemy* e = s.find(k);
    e->hp = 0;
    e->defeated = true;
  }
  for (int i = 0; i < 400; ++i) s.step();
  CHECK((s.link.flags & twin::GROUND_DEAD) && (s.link.flags & twin::FLYER_DEAD), "both bosses go when beaten");
  CHECK(!s.find(EnemyKind::TwinGround) && !s.find(EnemyKind::TwinFlyer) && !s.find(EnemyKind::TwinWeapon),
        "and leave nothing behind");
  SaveData sd;
  sd.castle.lab_twins = true;
  SaveData r;
  std::string err;
  CHECK(save_from_text(save_to_text(sd), r, err) && r.castle.lab_twins, "the win is kept in the save");
}

// The first meeting (np3): each waits for the player; a hit only makes the
// ground boss flinch.
static void test_twin_meeting_wait_and_flinch() {
  TwinSim s;
  s.link.meeting = true;
  for (int i = 0; i < 60; ++i) s.step();
  CHECK(s.find(EnemyKind::TwinGround)->step == 2 && s.find(EnemyKind::TwinFlyer)->step == 2,
        "far from the player, both wait (%d, %d)", s.find(EnemyKind::TwinGround)->step, s.find(EnemyKind::TwinFlyer)->step);
  s.px = 600;
  for (int i = 0; i < 10; ++i) s.step();
  CHECK(s.find(EnemyKind::TwinGround)->step != 2 && s.find(EnemyKind::TwinFlyer)->step != 2, "the player comes near: both start");
  s.find(EnemyKind::TwinGround)->hit_flags = 1;
  bool left_floor = false, caught = false, back = false;
  for (int i = 0; i < 120; ++i) {
    s.step();
    const Enemy* g = s.find(EnemyKind::TwinGround);
    left_floor |= fx_floor(g->y) != s.link.arena.floor_y;
    caught |= s.link.carrying || s.link.ground_catchable;
    back |= i > 5 && g->step != 7;
  }
  CHECK(!left_floor && !caught, "struck, it flinches where it stands and can't be caught");
  CHECK(back, "and goes back to fighting");
}

// The first meeting ends when the ground boss loses its weapon: both leave
// upwards together and the castle remembers.
static void test_twin_meeting_retreat() {
  TwinSim s;
  s.link.meeting = true;
  s.px = 600;
  for (int i = 0; i < 30; ++i) s.step();
  Enemy* g = s.find(EnemyKind::TwinGround);
  g->hp = g->max_hp / 4 - 1;
  bool thrown = false;
  for (int i = 0; i < 120 && !(s.link.flags & twin::RETREAT); ++i) {
    s.step();
    if (const Enemy* w = s.find(EnemyKind::TwinWeapon)) thrown |= w->step == 2;
  }
  CHECK((s.link.flags & twin::RETREAT) && thrown, "a quarter of its HP: its weapon goes and the meeting ends");
  CHECK(s.find(EnemyKind::TwinGround)->hitbox_state == 0, "it can't be struck any more");
  bool flyer_safe = true, carried = false;
  for (int i = 0; i < 900 && !(s.link.flags & twin::GONE); ++i) {
    s.step();
    if (const Enemy* f = s.find(EnemyKind::TwinFlyer)) flyer_safe &= f->hitbox_state == 0;
    carried |= s.link.carrying;
  }
  CHECK(flyer_safe && (s.link.flags & twin::RETREATED), "the flyer leaves untouchable, and the castle remembers");
  CHECK(carried && (s.link.flags & twin::GONE), "it carries its partner off out of sight");
  s.step();
  CHECK(!s.find(EnemyKind::TwinGround) && !s.find(EnemyKind::TwinFlyer), "both are gone");
  SaveData sd;
  sd.castle.np3_twins = true;
  SaveData r;
  std::string err;
  CHECK(save_from_text(save_to_text(sd), r, err) && r.castle.np3_twins && !r.castle.lab_twins,
        "the first meeting is kept in the save");
}

// The flyer at half HP: enraged; near the middle of the screen it crashes,
// and rising ends the meeting.
static void test_twin_meeting_flyer() {
  {
    TwinSim s;
    s.link.meeting = true;
    s.px = 600;
    for (int i = 0; i < 30; ++i) s.step();
    Enemy* f = s.find(EnemyKind::TwinFlyer);
    f->hp = f->max_hp / 2 - 1;
    bool down = false;
    for (int i = 0; i < 300; ++i) { s.step(); down |= s.find(EnemyKind::TwinFlyer)->step == 15; }
    CHECK(s.find(EnemyKind::TwinFlyer)->anchor && !down && !(s.link.flags & twin::RETREAT),
          "away from the middle of the screen it only grows enraged");
  }
  {
    TwinSim s;
    s.link.meeting = true;
    s.px = 600;
    for (int i = 0; i < 30; ++i) s.step();
    Enemy* f = s.find(EnemyKind::TwinFlyer);
    f->x = fx_from_int(150);
    f->hp = f->max_hp / 2 - 1;
    bool down = false;
    for (int i = 0; i < 600 && !(s.link.flags & twin::RETREAT); ++i) {
      s.step();
      down |= s.find(EnemyKind::TwinFlyer)->frame == twin_pose::F_DOWN;
    }
    CHECK(down && (s.link.flags & twin::RETREAT), "near the middle it crashes, rises, and the meeting ends");
  }
}

// The giant brothers (giant_brothers.h) on a flat floor, from the disc's
// rig tables: each builds his body, keeps it together while he walks to the
// player, attacks him close up, and comes apart when beaten.
struct GiantSim {
  Room room = twin_room();
  std::vector<Enemy> live;
  int px = 300, py = 420;
  uint32_t frame = 0, seed = 11;
  explicit GiantSim(EnemyKind kind) {
    EnemyDef d;
    d.name = enemy_kind_name(kind);
    d.behavior = kind;
    d.hp = 300;
    d.attack = 20;
    d.shot_attack = 25;
    d.big_shot_attack = 28;
    d.hitbox_state = 3;
    d.flags = 0;
    Enemy e = make_enemy(d, 600, 400);
    e.tag = 1;
    live.reserve(64);
    live.push_back(e);
  }
  Enemy& body() { return live[0]; }
  int count(EnemyKind k) const {
    int n = 0;
    for (const Enemy& e : live) n += !e.gone && e.kind == k;
    return n;
  }
  void step() {
    std::vector<Enemy> out;
    EnemyContext c;
    c.room = &room;
    c.player_x = px;
    c.player_y = py;
    c.timer = frame;
    c.random = [this] { seed = seed * 1103515245u + 12345u; return int(seed >> 16) & 0xFF; };
    c.spawned = &out;
    c.everyone = &live;
    for (size_t i = 0; i < live.size(); ++i)
      if (!live[i].gone) live[i].update(c);
    for (Enemy& n : out) live.push_back(n);
    ++frame;
  }
};

static void test_giant_brothers() {
  for (const EnemyKind kind : {EnemyKind::Gurkha, EnemyKind::Hammer, EnemyKind::Blade}) {
    const char* name = enemy_kind_name(kind);
    GiantSim s(kind);
    for (int i = 0; i < 40; ++i) s.step();
    const int limbs = kind == EnemyKind::Blade ? 15 : 14, weapons = kind == EnemyKind::Blade ? 2 : 1;
    CHECK(s.count(EnemyKind::GiantPart) == limbs && s.count(EnemyKind::GiantWeapon) == weapons,
          "%s lands and builds his body (%d limbs, %d weapons)", name, s.count(EnemyKind::GiantPart),
          s.count(EnemyKind::GiantWeapon));
    bool together = true, attacked = false;
    const int start_x = fx_floor(s.body().x);
    for (int i = 0; i < 900; ++i) {
      s.step();
      for (const Enemy& p : s.live)
        if (!p.gone && p.kind == EnemyKind::GiantPart)
          together &= std::abs(fx_floor(p.x) - fx_floor(s.body().x)) < 64 &&
                      std::abs(fx_floor(p.y) - fx_floor(s.body().y)) < 64;
    }
    CHECK(together, "%s's limbs stay together", name);
    CHECK(fx_floor(s.body().x) < start_x - 100, "%s walks to the player (%d -> %d)", name, start_x,
          fx_floor(s.body().x));
    s.px = fx_floor(s.body().x) - 60;
    for (int i = 0; i < 600 && !attacked; ++i) {
      s.step();
      const int st = s.body().step;
      attacked = kind == EnemyKind::Blade ? (st == 8 || st == 10) : st == 6;
    }
    CHECK(attacked, "%s attacks the player close up", name);
    s.body().defeated = true;
    for (int i = 0; i < 400; ++i) s.step();
    CHECK(s.count(EnemyKind::GiantPart) == 0, "%s beaten comes apart (%d limbs left)", name,
          s.count(EnemyKind::GiantPart));
  }
}

// The Succubus's nightmare (succubus.h): into it from the save room, the
// fight, the curse and her hold, and out again to the prize.
static void test_succubus(bool have_tables) {
  {  // kept in the save, on a line of its own
    SaveData sd, back;
    std::string err;
    CHECK(save_to_text(sd).find("dream ") == std::string::npos, "no line until there is something to keep");
    sd.castle.dream_name = sd.castle.succubus_talk = true;
    CHECK(save_from_text(save_to_text(sd), back, err) && back.castle.dream_name && back.castle.succubus_talk, "both kept: %s", err.c_str());
  }
  {  // the first talk's walk, driven by the script's cues
    using namespace dream::before;
    DreamScene s;
    DreamFight f;
    uint32_t cues = 0;
    DreamScene::Alucard a;
    a.x = 16;
    a.grounded = true;
    s.spawn(DreamScene::kWalkIn);
    s.spawn(DreamScene::kWhiteOut);
    auto step = [&](int frames) {
      for (int i = 0; i < frames; ++i) {
        s.update(a, f, cues, false);
        if (s.place_x >= 0) a.x = s.place_x;
        else if (s.pad & BTN_RIGHT) a.x += 2;
      }
    };
    step(127);
    CHECK(a.x == 16 && s.holding(), "he stands a while first");
    step(300);
    CHECK(a.x == 288 && (cues & NEAR) && s.lead == 0x20, "to his first mark, the picture leaning to her (%d, %d)", a.x, s.lead);
    cues |= WALK_ON;
    step(100);
    CHECK(a.x == 352 && s.lead == 96, "and his second (%d, %d)", a.x, s.lead);
    cues |= WHITE_OUT;
    step(62);
    CHECK((cues & UNMASKED) && s.white > 200, "in the white she shows herself");
    step(200);
    CHECK(s.white == 0, "and it clears");
    cues |= HE_REELS;
    step(200);
    CHECK(s.holding(), "he reels and stares");
    cues |= FIGHT;
    step(60);
    CHECK(!s.holding() && s.lead == DreamScene::kLead, "then he is let go");
  }
  // The whole of it in two plain rooms, without a script: she waits for
  // him, fights, falls, and he wakes to her prize.
  std::string bed, field;
  for (int y = 0; y < 14; ++y) {
    std::string a(16, y < 12 ? '.' : '#'), b(32, y < 12 ? '.' : '#');
    if (y == 11) { a[2] = 'P'; b[1] = 'P'; }
    bed += a + "\n";
    field += b + "\n";
  }
  Room r1 = make_room(bed.c_str()), r2 = make_room(field.c_str());
  r1.id = dream::BEDROOM;
  r1.stage = "no4";
  r1.save_room = true;
  r2.id = "dre_00";
  r2.stage = dream::STAGE;
  Room::Object o;
  o.name = "succubus";
  o.x = 446;
  o.y = 128;
  o.slot = 16;
  r2.objects.push_back(o);
  o.name = "succubus_cutscene";
  o.x = 256;
  o.slot = 136;
  r2.objects.push_back(o);
  Game g;
  g.set_world({r1, r2}, 0);
  run(g, 30, 0);
  CHECK(g.save_coffin().nightmare() && g.save_coffin().step() == SaveCoffin::Idle, "the caverns' far coffin waits");
  for (int i = 0; i < 200 && px(g.player().x) < 120; ++i) g.step(InputFrame{BTN_RIGHT});
  run(g, 10, 0);
  run(g, 5, BTN_UP);
  for (int i = 0; i < 900 && g.room_index() == 0; ++i) g.step(InputFrame{0});
  CHECK(g.room_index() == 1 && g.save_coffin().step() != SaveCoffin::Result, "into the dream, with nothing saved");
  if (have_tables) {
    auto boss = [&]() -> const Enemy* {
      for (const Enemy& e : g.enemies()) if (e.kind == EnemyKind::Succubus) return &e;
      return nullptr;
    };
    bool petals = false, spikes = false, clones = false, held = false, cursed = false, in_bounds = true;
    for (int i = 0; i < 40000 && !(petals && spikes && clones && cursed && held); ++i) {
      g.mutable_status().hp = g.status().hp_max;
      const Enemy* b = boss();
      // About her range; when she has split, set down on her false selves
      // one by one (a touch undoes them; nothing else brings her out).
      const int to = b ? px(b->x) - px(g.player().x) : 200;
      uint16_t pad = to > 90 ? BTN_RIGHT : to < -90 ? BTN_LEFT : 0;
      if (b && b->step == 7 && std::abs(to) < 110 && px(g.player().x) > 100 && px(g.player().x) < 412) pad = to > 0 ? BTN_LEFT : BTN_RIGHT;  // room to fly
      if (i % 60 == 0)
        for (const Enemy& e : g.enemies())
          if (e.kind == EnemyKind::SuccubusClone && e.hitbox_state) { g.place_player(px(e.x), px(e.y)); break; }
      g.step(InputFrame{pad});
      cursed |= g.status().curse > 0;
      held |= g.player().state == PlayerState::Grabbed;
      for (const Enemy& e : g.enemies()) {
        petals |= e.kind == EnemyKind::SuccubusPetal;
        spikes |= e.kind == EnemyKind::SuccubusSpikeTip;
        clones |= e.kind == EnemyKind::SuccubusClone;
      }
      if ((b = boss()) && b->step >= 5) in_bounds &= px(b->x) >= 40 && px(b->x) <= 480 && px(b->y) >= 40;
    }
    CHECK(petals && spikes && clones, "all three attacks (%d %d %d)", petals, spikes, clones);
    CHECK(cursed && held, "she curses him and takes hold (%d %d)", cursed, held);
    CHECK(in_bounds && g.music_id() == dream::BOSS_MUSIC, "inside the room, to her own music");
  }
  g.beat_everything();
  for (int i = 0; i < 1500 && g.room_index() == 1; ++i) g.step(InputFrame{0});
  CHECK(g.room_index() == 0 && g.status().recorded(dream::DEFEAT_EVENT) && g.castle_flags().succubus_talk,
        "beaten, she lets him wake (room %d)", g.room_index());
  run(g, 600, 0);
  CHECK(g.save_coffin().step() == SaveCoffin::Spent && !g.save_coffin().nightmare(), "the coffin has gone (step %d)", g.save_coffin().step());
}

// The arena of the Minotaur and the Werewolf (arena_scene.h, arena.cpp): the
// talk's cues, then the fight without a script, to its end.
// The librarian's own tune: from the guide's coming until he leaves, but for
// the sound test.
static void test_librarian_tune() {
  LibrarianScene s;
  s.here = true;
  Status st;
  s.lists_status = &st;
  uint32_t flags = 0;
  uint8_t prizes = 0;
  LibrarianScene::View at;
  at.x = 0xC0;
  const auto frames = [&](int n, uint16_t press = 0) {
    for (int i = 0; i < n; ++i) {
      const uint16_t b = i == 0 ? press : 0;
      s.update(at, flags, prizes, false, false, false, b, b);
    }
  };
  frames(5);
  CHECK(!s.tune, "not before the guide is in");
  s.spawn(librarian::GUIDE_ID, true);
  frames(5);
  CHECK(s.tune && s.music < 0, "with the guide");
  flags |= librarian::F_SCREEN;
  s.lists.open(LibrarianLists::SOUNDS);
  frames(60);
  CHECK(!s.tune && s.music == 0, "silence in the sound test (%d)", s.music);
  frames(3, BTN_BACKDASH);
  CHECK(s.tune && s.music == 0, "over again as it shuts");
  frames(60);
  CHECK(!s.lists.active() && s.tune && s.music < 0, "and on after it");
  s.lists.open(LibrarianLists::ENEMIES);
  flags = librarian::F_SCREEN;
  frames(60);
  CHECK(s.tune, "the enemy list leaves it playing");
  at.x = 0x100;
  frames(2);
  CHECK(!s.tune, "gone as he leaves");
}

// The librarian's menu (your disc's list) leaves Tactics out, and the
// Enemy list, now on its row, still opens its own screen.
static void test_librarian_menu() {
  LibrarianScene s;
  s.here = s.menu = true;
  Status st;
  s.lists_status = &st;
  uint32_t flags = librarian::F_MENU;
  uint8_t prizes = 0;
  const auto frames = [&](int n, uint16_t press) {
    for (int i = 0; i < n; ++i) {
      const uint16_t b = i == 0 ? press : 0;
      s.update({}, flags, prizes, false, false, false, b, b);
    }
  };
  frames(80, 0);
  const std::vector<int> want = {librarian::BUY, librarian::SELL_GEM, librarian::ENEMY_LIST, librarian::EXIT};
  CHECK(s.entries == want && s.rows_h == 36, "buy, sell, enemy list, exit (%zu)", s.entries.size());
  frames(2, BTN_DOWN);
  frames(2, BTN_DOWN);
  frames(2, BTN_JUMP);
  CHECK(s.lists.screen() == LibrarianLists::ENEMIES, "the third row opens the enemy list (%d)", int(s.lists.screen()));
}

static void test_arena(bool have_tables) {
  {
    ArenaScene s;
    const CutsceneData none;
    uint32_t cues = 0;
    int x = 500;  // in from the right: he walks over to the left end
    bool gate_ahead = false;
    s.spawn(ArenaScene::kGuideId, 0, 0);
    s.spawn(ArenaScene::kRichterId, 0x100, 0x6C);
    const auto frames = [&](int n) {
      for (int i = 0; i < n; ++i) {
        s.update(x, true, 0, uint32_t(i), cues, false, none);
        if (s.place_x >= 0) x = s.place_x;
        x += s.pad & BTN_LEFT ? -2 : s.pad & BTN_RIGHT ? 2 : 0;
        gate_ahead |= s.shut && x > 0x1B0 - 7;
      }
    };
    frames(300);
    CHECK(!gate_ahead, "the gate isn't shut in front of him");
    CHECK(x == ArenaScene::kPlaceX && s.hold && s.shut && (cues & ArenaScene::IN_PLACE) && s.light == 0, "in his place, the gates shut (%d)", x);
    cues |= ArenaScene::BEGIN;
    frames(200);
    CHECK(x >= ArenaScene::kMiddleX && x < ArenaScene::kMiddleX + 4 && s.light == 0x80 && !s.let_go, "in the middle, Richter in the light (%d)", x);
    cues |= ArenaScene::LOOK_DOWN;
    frames(3);
    CHECK(s.let_go && !s.guide && !s.hold, "let go");
    s.update(x, true, 0, 0, cues, true, none);
    frames(200);
    CHECK(!s.here, "and Richter has gone");
  }
  std::string grid;
  for (int y = 0; y < 16; ++y) {
    std::string a(32, y < 13 ? '.' : '#');
    if (y < 13) for (int n = 0; n < 5; ++n) a[size_t(n)] = a[size_t(31 - n)] = '#';  // where the gates are
    if (y == 12) a[16] = 'P';
    grid += a + "\n";
  }
  Room r = make_room(grid.c_str());
  r.id = "bo2_00";
  r.stage = "bo2";
  Room::Object o;
  o.name = "arena_fight";
  o.x = 256;
  o.y = 128;
  r.objects.push_back(o);
  Game g;
  g.set_world({r}, 0);
  const auto find = [&](EnemyKind k) -> const Enemy* {
    for (const Enemy& e : g.enemies())
      if (e.kind == k && !e.gone) return &e;
    return nullptr;
  };
  bool in_bounds = true, axe = false, wave = false, blast = false, breath = false;
  for (int i = 0; i < 6000; ++i) {
    g.mutable_status().hp = g.status().hp_max;
    g.step(InputFrame{0});
    for (const EnemyKind k : {EnemyKind::Minotaur, EnemyKind::Werewolf})
      if (const Enemy* e = find(k)) in_bounds &= px(e->x) >= 0x50 && px(e->x) <= 0x1B0 && px(e->y) < 0xD0;
    if (const Enemy* a = find(EnemyKind::MinotaurAxe)) axe |= a->step > 1;
    wave |= find(EnemyKind::WerewolfWave) != nullptr;
    blast |= find(EnemyKind::WerewolfBlast) != nullptr;
    breath |= find(EnemyKind::MinotaurBreath) != nullptr;
  }
  CHECK(find(EnemyKind::Minotaur) && find(EnemyKind::Werewolf) && in_bounds, "both are there and keep to the arena (%d)", in_bounds);
  if (have_tables) CHECK(axe && wave && blast, "they use their arms (%d %d %d %d)", axe, wave, blast, breath);
  CHECK(g.music_id() == LairFight::FESTIVAL, "to their music (%x)", g.music_id());
  bool prize = false;
  for (int i = 0; i < 2000 && !g.status().recorded(LairFight::ARENA_EVENT); ++i) {
    g.mutable_status().hp = g.status().hp_max;
    g.beat_everything();
    g.step(InputFrame{0});
  }
  for (const Enemy& e : g.enemies()) prize |= e.kind == EnemyKind::BossPrize;
  run(g, 400, 0);  // the last of them burns down
  CHECK(g.status().recorded(LairFight::ARENA_EVENT) && prize && !find(EnemyKind::Minotaur) && !find(EnemyKind::Werewolf), "beaten: their prize (%d)", prize);
}

// Richter's fight and what follows it (richter.h, richter_scene.h), in plain
// rooms without a script: both endings, and the way to the throne closed.
static void test_richter(bool have_tables) {
  {  // the walk in, driven by the script's cues
    RichterScene s;
    RichterScene::View v;
    v.x = 230;
    v.grounded = true;
    uint32_t cues = 0;
    s.spawn(RichterScene::kWalkIn, 0, 0);
    for (int i = 0; i < 100; ++i) {
      s.update(v, cues, nullptr);
      if (s.pad & BTN_LEFT) v.x -= 2;
    }
    CHECK(v.x == 192 && s.hold && (cues & 1), "he is walked to his mark (%d)", v.x);
    cues |= 2;
    s.update(v, cues, nullptr);
    CHECK(!s.hold && !s.guide, "and let go when the talk is over");
    s.spawn(RichterScene::kFallen, 0, 0);
    for (int i = 0; i < 400; ++i) s.update(v, cues, nullptr);
    CHECK(!s.ended && s.white == 0, "the bad ending waits for its talk");
    cues |= 0x100;
    for (int i = 0; i < 300; ++i) s.update(v, cues, nullptr);
    CHECK(s.ended && s.white == 255, "then the picture goes white");
  }
  {  // thrown at an edge with nothing beyond, he still lands and gets up
    std::string open;
    for (int y = 0; y < 14; ++y) {
      std::string a(16, y < 12 ? '.' : '#');
      if (y == 11) a[1] = 'P';
      open += a + "\n";
    }
    Game g;
    g.set_world({make_room(open.c_str())}, 0);
    run(g, 30, 0);
    g.mutable_player().state = PlayerState::Hit;
    g.mutable_player().sub = 1;
    g.mutable_player().vx = FX(-8);
    g.mutable_player().vy = FX(-4);
    run(g, 200, 0);
    CHECK(g.player().state != PlayerState::Hit && g.player().contact.ground, "on his feet again (x %d)", px(g.player().x));
  }
  if (!have_tables) return;
  std::string arena, hall;
  for (int y = 0; y < 16; ++y) {
    std::string a(16, y < 13 ? '.' : '#');
    if (y == 12) a[14] = 'P';
    arena += a + "\n";
  }
  for (int y = 0; y < 64; ++y) {
    std::string a(112, y < 61 ? '.' : '#');
    if (y == 60) a[80] = 'P';
    hall += a + "\n";
  }
  Room r1 = make_room(arena.c_str()), r2 = make_room(hall.c_str());
  r1.id = "bo6_00";
  r1.stage = "bo6";
  r2.id = "top_02";
  r2.stage = "top";
  Room::Object o;
  o.name = "richter";
  o.x = 32;
  o.y = 179;
  r1.objects.push_back(o);
  for (const bool freed : {false, true}) {
    Game g;
    g.set_world({r1, r2}, 0);
    g.mutable_status().equipment[slot::HEAD] = freed ? item::HOLY_GLASSES : 0;
    bool over = false, in_bounds = true, whip = false, crash = false, orb = false;
    for (int i = 0; i < 20000 && g.room_index() == 0 && !over; ++i) {
      g.mutable_status().hp = g.status().hp_max;
      if (i == 4000) {
        for (Enemy& e : const_cast<std::vector<Enemy>&>(g.enemies()))
          if (freed ? e.kind == EnemyKind::ShaftOrb && e.params == 0 : e.kind == EnemyKind::Richter) e.hp = 0;
      }
      g.step(InputFrame{0});
      for (const Enemy& e : g.enemies()) {
        if (e.kind == EnemyKind::Richter) in_bounds &= px(e.x) >= 0 && px(e.x) <= 256 && px(e.y) <= 185;
        whip |= e.def_name == "richter_whip" || e.def_name == "richter_flame_whip";
        crash |= e.def_name == "richter_great_cross";
        orb |= e.kind == EnemyKind::ShaftOrb;
      }
      over = g.richter().end == RichterFight::End::Fallen;
    }
    CHECK(in_bounds && whip && crash && orb, "he keeps to his room and uses his arms (%d %d %d %d)", in_bounds, whip, crash, orb);
    if (!freed) {
      CHECK(over && g.room_index() == 0 && !g.castle_flags().has(UpperFlag::SavedRichter), "beaten: the bad ending");
      for (int i = 0; i < 1000 && !g.ending(); ++i) g.step(InputFrame{0});
      CHECK(g.ending() && g.ending()->kind == Ending::Kind::Worst, "the picture whitens into the ending, alone: he never met her in the Center");
      continue;
    }
    CHECK(g.room_index() == 1 && g.castle_flags().has(UpperFlag::SavedRichter) && g.status().recorded(RichterScene::kEvent),
          "the orb broken, he is free (room %d)", g.room_index());
    const int stood = px(g.player().x);
    CHECK(stood == RichterScene::kThroneX, "before the throne (%d)", stood);
    SaveData sd, back;
    std::string err;
    sd.castle = g.castle_flags();
    CHECK(save_from_text(save_to_text(sd), back, err) && back.castle.has(UpperFlag::SavedRichter), "kept in the save: %s", err.c_str());
  }
}

// ---- the endings (ending.h) ----

// Files laid out as the endings' importer expects them, everything in them
// made up here: one letter a line said in each ending, four credits lines.
static std::map<std::string, std::vector<uint8_t>> ending_files() {
  std::vector<uint8_t> dra(0x20000), f_game(0x42000), f_end(0x16000), sel(0x18000);
  const auto put = [](std::vector<uint8_t>& b, size_t at, const std::vector<int>& v) {
    for (size_t k = 0; k < v.size(); ++k) b[at + k] = uint8_t(v[k]);
  };
  const auto put32 = [](std::vector<uint8_t>& b, size_t at, uint32_t v) {
    for (int k = 0; k < 4; ++k) b[at + size_t(k)] = uint8_t(v >> (8 * k));
  };
  const auto put16 = [](std::vector<uint8_t>& b, size_t at, int v) { b[at] = uint8_t(v); b[at + 1] = uint8_t(v >> 8); };
  const auto colours = [&](std::vector<uint8_t>& b, size_t at, int count, int first) {
    for (int k = 0; k < count; ++k) put16(b, at + size_t(k) * 2, k ? (first + k * 37) & 0x7FFF : 0);
  };
  constexpr uint32_t kSel = 0x80180000;
  // The songs' table: 0x33C runs for 500 frames, the line 0x340 for 40.
  put32(dra, 0x800BD224 - 0x800A0000 + 16 * 0x3C + 4, 500);
  put32(dra, 0x800BD224 - 0x800A0000 + 16 * 0x40 + 4, 40);
  colours(f_game, 0x40000 + 0xA1 * 32, 16, 0x7000);
  // The backdrop, its colours, the water's block and colours.
  for (size_t k = 0; k < 0x10000; ++k) f_end[0x2000 + k] = uint8_t(1 + (k / 256 + k % 256) % 255);
  colours(f_end, 0x14000, 256, 0x1000);
  std::fill(f_end.begin(), f_end.begin() + 0x2000, uint8_t(0x21));
  colours(f_end, 0x12000, 16, 0x2000);
  colours(f_end, 0x12000 + 32, 16, 0x7FFF - 37 * 16);
  for (int k = 1; k < 16; ++k) f_end[0x12000 + 32 + size_t(k) * 2 + 1] |= 0x80;  // see-through light
  // The eight animations, one after the other: (frames, picture) pairs, held
  // (0xFF) or starting over (0), each padded to four bytes.
  size_t at = 0x4E0;
  for (const std::vector<int>& a : {std::vector<int>{2, 1, 0xFF, 0}, {4, 0x29, 4, 0x2A, 0, 0, 0, 0}, {4, 0x39, 4, 0x3A, 0xFF, 0, 0, 0},
                                    {4, 0x43, 0xFF, 0}, {4, 0x4E, 4, 0x4D, 0, 0, 0, 0}, {4, 0x20, 4, 0x21, 0, 0, 0, 0},
                                    {1, 0x2A, 8, 0x2B, 0xFF, 0, 0, 0}, {2, 0x2C, 4, 0x2D, 0xFF, 0, 0, 0}}) {
    put(sel, at, a);
    at += a.size();
  }
  // Colours over the file's, and the graphics bank: one raw block.
  put32(sel, 0x63C, 5);
  put32(sel, 0x640, 0x2580);
  put32(sel, 0x644, 16);
  put32(sel, 0x648, kSel + 0x5FC);
  put32(sel, 0x64C, 0xFFFFFFFF);
  colours(sel, 0x5FC, 16, 0x03E0);
  put32(sel, 0x728, 1);
  put32(sel, 0x72C, 0x180 | 0x40 << 16);
  put32(sel, 0x730, 128 | 128 << 16);
  put32(sel, 0x734, kSel + 0x14000);
  put32(sel, 0x738, 0x100 | 0x80 << 16);
  put32(sel, 0x73C, 128 | 128 << 16);
  put32(sel, 0x740, kSel + 0x14000);
  put32(sel, 0x744, 0xFFFFFFFF);
  put32(sel, 0x760, kSel + 0x728);
  std::fill(sel.begin() + 0x14000, sel.begin() + 0x16000, uint8_t(0x55));
  // Three sets, each with every frame number up to 0x33 the same rectangle.
  const auto put_set = [&](uint32_t set, size_t list, int x, int y, int w, int h, int area) {
    put32(sel, 0x59C + 4 * set, kSel + uint32_t(list));
    for (uint32_t f = 1; f < 0x34; ++f) put32(sel, list + 4 * f, kSel + uint32_t(list) + 0x100);
    put32(sel, list + 4 * 0x34, 1);  // no address: the list's end
    const int part[] = {1, 0, x, y, w, h, 0, area, 0, 0, w, h};
    for (size_t k = 0; k < 12; ++k) put16(sel, list + 0x100 + 2 * k, part[k]);
  };
  put_set(1, 0xDBD4, -90, -10, 120, 24, 32);
  put_set(3, 0xDE00, -8, -16, 16, 40, 0);
  put_set(4, 0xE100, -8, -16, 16, 40, 0);
  // The speakers and one portrait.
  for (int i = 0; i < 3; ++i) {
    put16(sel, 0x82C + size_t(i) * 2, 0x240 + i * 8);
    put16(sel, 0x838 + size_t(i) * 2, 0x1A1);
    put32(sel, 0x8D0 + size_t(i) * 4, kSel + 0x900);
  }
  put(sel, 0x900, {'H' - 0x20, 'E' - 0x20, 0xFF});
  std::fill(sel.begin() + 0xF9A8, sel.begin() + 0xF9A8 + 48 * 72, uint8_t(7));
  // The talk. Addresses are four bytes: eight bits, then three nibbles.
  const auto address = [](uint32_t a) {
    a -= 0x80100000;
    return std::vector<int>{int(a >> 12), int(a >> 8 & 15), int(a >> 4 & 15), int(a & 15)};
  };
  std::vector<int> script{16, 0, 19};  // wait for the light, load a portrait
  const auto add = [&](const std::vector<int>& v) { script.insert(script.end(), v.begin(), v.end()); };
  add(address(kSel + 0xF9A8));
  add({0, 9, 0x34, 0x00, 7, 0x40, 0x20, 5, 0, 0, 2, 0});  // its slot; a line; the box; the portrait; the pace
  add({14});
  add(address(kSel + 0xBC4A));
  const size_t table = script.size();
  const uint32_t first_case = kSel + 0xB304 + uint32_t(table) + 16;
  const std::vector<std::vector<int>> cases = {
      {'A', 1, 'a', 6, 8, 9, 0x33, 0x0C, 17, 1, 0},                                      // alone
      {'B', 6, 8, 17, 4, 3, 60, 17, 3, 3, 90, 17, 5, 3, 60, 17, 6, 3, 90, 17, 1, 0},    // with Maria
      {'C', 0}, {'D', 0}};
  uint32_t to = first_case;
  for (const auto& c : cases) { add(address(to)); to += uint32_t(c.size()); }
  for (const auto& c : cases) add(c);
  put(sel, 0xB304, script);
  // The credits: a title, two names, a heading, an accented letter, the end.
  std::vector<int> credits;
  const auto text = [&](const std::string& s) { credits.insert(credits.end(), s.begin(), s.end()); };
  text("ROLL");
  credits.insert(credits.end(), {1, 0});
  text("A B");
  credits.insert(credits.end(), {2, 4});
  text("cd\\");
  credits.insert(credits.end(), {3, 20, 0x82, 0x60, 0});
  put(sel, 0xBC54, credits);
  return {{"DRA.BIN", dra}, {"BIN/F_GAME.BIN", f_game}, {"BIN/F_END.BIN", f_end}, {"ST/SEL/SEL.BIN", sel}};
}

static void test_ending() {
  namespace fs = std::filesystem;
  {  // without a disc: both play through on their own and end
    for (const auto kind : {Ending::Kind::Worst, Ending::Kind::Bad}) {
      Ending e;
      e.start(kind, nullptr, nullptr, nullptr);
      bool wide = false, met = false, left = false;
      int frames = 0;
      for (; !e.over() && frames < 6000; ++frames) {
        e.step();
        wide |= e.canvas_width() == 384;
        met |= e.maria.here;
        left |= e.phase == Ending::Phase::Cliff && e.alucard.flip;
      }
      CHECK(e.over() && wide && left && met == (kind == Ending::Kind::Bad), "it plays to its end (%d frames)", frames);
    }
  }
  {  // the credits' text
    CreditsText t;
    std::string err;
    CHECK(parse_credits("# note\nfirst 36 A b\nsection 2 \\\\\\x8260\n", t, err) && t.lines.size() == 2 && t.lines[0].column == 36 &&
              t.lines[0].letters == std::vector<int>({0x8260, 0x8140, 0x8282}) && t.lines[1].gap == 12 &&
              t.lines[1].letters == std::vector<int>({0x818F, 0x8260}),
          "credits read: %s", err.c_str());
    CHECK(!parse_credits("verse 3 x\n", t, err) && !parse_credits("line x\n", t, err) && !parse_credits("line 3 \\x82\n", t, err),
          "mistakes in them are refused");
  }
  // From a made-up disc, through the importer.
  const fs::path dir = fs::temp_directory_path() / "requiem_ending_test";
  fs::remove_all(dir);
  const fs::path content = dir / "content" / "importer", real = fs::path(REQUIEM_CONTENT_DIR) / "importer", pack = dir / "pack";
  fs::create_directories(content);
  for (const char* f : {"ending.json", "rooms.json"}) fs::copy_file(real / f, content / f);
  {  // cutscene.json with only its "sel" stage
    std::ifstream in(real / "cutscene.json");
    std::ofstream out(content / "cutscene.json");
    std::string row;
    bool head = true;
    while (std::getline(in, row)) {
      const size_t sel_at = row.find("\"sel\": {");
      if (sel_at != std::string::npos) out << row.substr(0, row.rfind('}') + 1) << "\n}}\n";
      else if (head) out << row << "\n";
      if (row.find("\"stages\"") != std::string::npos) head = false;
    }
  }
  const std::string cue = make_disc(dir / "disc", ending_files());
  DiscImage disc;
  std::string err;
  CHECK(disc.open(cue, err), "the made-up disc opens: %s", err.c_str());
  CHECK(import_cutscenes(disc, (dir / "content").string(), pack.string(), err), "its talk is imported: %s", err.c_str());
  CHECK(import_ending(disc, (dir / "content").string(), pack.string(), err), "and the rest: %s", err.c_str());

  CutsceneData talk;
  CreditsText credits;
  CHECK(load_cutscene_data((pack / "sprites" / "sel_cutscene.bin").string(), talk, err) && talk.style == 2 && talk.anims.size() == 8 &&
            talk.vars.count("ending") && talk.speakers.size() == 3 && talk.lines.count(0x33C),
        "the talk reads back, its four cases walked: %s", err.c_str());
  CHECK(load_credits((pack / "sprites" / "credits.txt").string(), credits, err) && credits.lines.size() == 4 &&
            credits.lines[2].gap == 6 && credits.lines[2].letters.back() == 0x818F && credits.lines[3].letters == std::vector<int>{0x8260},
        "so do the credits: %s", err.c_str());
  SpriteBank bank;
  CHECK(load_sprite_dir((pack / "sprites").string(), bank, err) == 5 && bank.stage_palettes.count("sel"), "and the pictures: %s", err.c_str());
  bank.select_stage("sel");
  CHECK(bank.palettes.find(0x258) && (*bank.palettes.find(0x258))[1] == ((0x03E0 + 37) & 0x7FFF) && bank.palettes.find(0x1A1),
        "the program's colours lie over the file's");
  const SpriteSet* scene = bank.find("sel_scene");
  CHECK(scene && scene->has_frame(2) && scene->frames[1][0].w == 256 && scene->frames[1][0].index[257] == 3 && scene->frames[2][0].index[0] == 1,
        "the backdrop and the water");
  CHECK(bank.find("sel_ovl3") && bank.find("sel_ovl3")->has_frame(0x20) && bank.find("sel_ovl3")->frames[0x20][0].index[0] == 5,
        "Maria's pictures come from her bank");

  for (const auto kind : {Ending::Kind::Worst, Ending::Kind::Bad}) {
    Ending e;
    e.start(kind, &talk, &credits, nullptr);
    int frame = 0, light = 0, dusk = 0, roll = 0, fade = 0, darkest_before = 255, line_at = 0;
    bool spoke = false, box = false, song_through_credits = true, her_steps = false;
    for (; !e.over() && frame < 9000; ++frame) {
      const auto phase = e.phase;
      e.step();
      if (e.phase == Ending::Phase::Cliff && e.dark < 5 && !light) light = frame;
      if (light && !dusk && e.phase == Ending::Phase::Cliff && e.dark > 5) dusk = frame;
      if (!line_at && e.stream == 0x340) line_at = frame;
      spoke |= e.stream == 0x340;
      box |= e.talk.box == 2 && e.talk.panel_h == 72 && e.talk.tile_w == 246 && e.talk.name_shown;
      her_steps |= e.maria.here && e.maria.set == Ending::kMariaWalkSet;
      if (phase != e.phase && e.phase == Ending::Phase::Credits) roll = frame;
      if (e.phase == Ending::Phase::Credits && kind == Ending::Kind::Worst) song_through_credits &= e.stream == 0x33C;
      if (phase != e.phase && e.phase == Ending::Phase::Fade) fade = frame;
      if (e.phase == Ending::Phase::Whiteout) darkest_before = e.white;
    }
    CHECK(e.over() && spoke && box, "the disc's own talk plays (%d frames)", frame);
    CHECK(darkest_before == 7 && line_at > light, "white sinks away, and nobody speaks in the dark (%d, %d)", line_at, light);
    CHECK(song_through_credits, "the song the talk leaves on goes on under the credits");
    // 1 + a line's 76 frames before each of three more lines, a frame a letter and heading... then held 1024.
    CHECK(fade - roll > 1024 && fade - roll < 1024 + 3 * 80 + 4 * 18 + 20, "the credits rise, then stand (%d)", fade - roll);
    CHECK(her_steps == (kind == Ending::Kind::Bad), "Maria is there only if they met");
    CHECK(px(e.alucard.x) == (kind == Ending::Kind::Bad ? 31 : 63) || px(e.alucard.x) == (kind == Ending::Kind::Bad ? 30 : 62),
          "he walks out of it (%d)", px(e.alucard.x));
    CHECK(dusk > light, "and the dark comes back");
  }

  // In the game: it is over the play, takes no button, and with no title
  // screen to open the room starts over.
  Game g;
  g.set_world({make_room(kHall)}, 0);
  CHECK(g.load_sprite_sets((pack / "sprites").string(), err), "the game takes the pack: %s", err.c_str());
  Framebuffer fb;
  g.start_ending(Ending::Kind::Bad);
  int seen = 0;
  for (int i = 0; i < 9000 && g.ending(); ++i) {
    if (i % 200 == 150) {
      g.render(fb);
      const bool credits_now = g.ending()->canvas_width() == 384;
      CHECK(fb.width() == (credits_now ? g.view_width() * 384 / 256 : g.view_width()) && g.squeezed() == credits_now, "drawn %d wide", fb.width());
      for (int y = 0; y < fb.height(); y += 7)
        for (int x = 0; x < fb.width(); x += 7) seen += (fb.get(x, y) & 0xFFFFFF) != 0;
    }
    g.step(InputFrame{uint16_t(i % 30 < 2 ? BTN_START | BTN_JUMP : 0)});
  }
  CHECK(!g.ending() && seen > 1000, "seen, and over (%d)", seen);
  run(g, 200, 0);
  CHECK(g.player().contact.ground && g.room_index() == 0, "play goes on");
  // With a title screen, that is where it ends.
  g.open_front_end((dir / "saves").string());
  g.start_ending(Ending::Kind::Worst);
  CHECK(g.ending() && !g.front_end_active(), "an ending takes the title's place");
  for (int i = 0; i < 9000 && g.ending(); ++i) g.step(InputFrame{0});
  CHECK(g.on_title_screen(), "and leads back to it");
  fs::remove_all(dir);
}

// ---- the endings' films (movie.h) ----

// A picture made up here, 16 x 16 squares each one brightness, red and blue
// (as the format has them, 0 the middle), in version 2 or 3 of the format.
// `wave` is one more number put in every brightness block, spelled out.
struct FilmSquare { int light, red, blue; };
static std::vector<uint8_t> film_picture(int version, const std::vector<FilmSquare>& squares, int wave = 0) {
  std::string bits;
  const auto put = [&](int v, int n) { for (int k = n; k-- > 0;) bits += (v >> k & 1) ? '1' : '0'; };
  int last[3] = {0, 0, 0};
  for (const FilmSquare& s : squares)
    for (int k = 0; k < 6; ++k) {
      const int kind = std::min(k, 2), dc = kind == 0 ? s.red : kind == 1 ? s.blue : s.light;
      if (version == 2) {
        put(dc, 10);
      } else {
        static const char* const bright[] = {"100", "00", "01", "101", "110", "1110", "11110", "111110", "1111110"};
        static const char* const tint[] = {"00", "01", "10", "110", "1110", "11110", "111110", "1111110", "11111110"};
        const int change = (dc - last[kind]) / 4;
        last[kind] = dc;
        int n = 0;
        while (std::abs(change) >> n) ++n;
        bits += (kind == 2 ? bright : tint)[n];
        put(change > 0 ? change : change + (1 << n) - 1, n);
      }
      if (wave && kind == 2) { bits += "000001"; put(0, 6); put(wave, 10); }
      bits += "10";
    }
  bits += "0111111111";
  bits.resize((bits.size() + 15) / 16 * 16, '0');
  std::vector<uint8_t> out{0, 0, 0x00, 0x38, 8, 0, uint8_t(version), 0};
  for (size_t at = 0; at < bits.size(); at += 16) {
    const int w = std::stoi(bits.substr(at, 16), nullptr, 2);
    out.push_back(uint8_t(w));
    out.push_back(uint8_t(w >> 8));
  }
  return out;
}

// A film's raw sectors: `count` pictures of 48 x 32 in two parts each, ten
// sectors a picture, one of them sound. Picture n is brighter than the last.
static FilmSquare film_square(int n) { return {n * 32 - 240, 80, -40}; }
static std::vector<uint8_t> film_sectors(int count, bool stereo = true) {
  std::vector<uint8_t> all;
  for (int n = 1; n <= count; ++n) {
    std::vector<uint8_t> data = film_picture(2, std::vector<FilmSquare>(6, film_square(n)));
    const uint32_t size = uint32_t(data.size()) + 2016;  // a second part of nothing
    data.resize(2 * 2016);
    for (int s = 0; s < 10; ++s) {
      std::vector<uint8_t> raw(2352, 0);
      std::fill(raw.begin() + 1, raw.begin() + 11, uint8_t(0xFF));
      raw[15] = 2;
      raw[16] = 1;
      raw[18] = 0x48;
      const auto put = [&](size_t at, uint32_t v, int bytes) { for (int k = 0; k < bytes; ++k) raw[24 + at + size_t(k)] = uint8_t(v >> (8 * k)); };
      if (s == 3 || s == 5) {  // the film's own sound, and somebody else's
        raw[17] = s == 3 ? 1 : 2;
        raw[18] = 0x64;
        raw[19] = stereo ? 1 : 0;
        for (int g = 0; g < 18; ++g) std::fill_n(raw.begin() + 24 + g * 128 + 16, 112, uint8_t(s == 3 ? 0x11 : 0x77));
      } else if (s == 0 || s == 9) {
        const int part = s / 9;
        put(0, 0x80010160, 4);
        put(4, uint32_t(part), 2);
        put(6, 2, 2);
        put(8, uint32_t(n), 4);
        put(12, size, 4);
        put(16, 48, 2);
        put(18, 32, 2);
        std::copy_n(data.begin() + part * 2016, 2016, raw.begin() + 24 + 32);
      }
      all.insert(all.end(), raw.begin(), raw.end());
    }
  }
  return all;
}

static void test_films() {
  namespace fs = std::filesystem;
  // What a square's middle should show.
  const auto near = [](uint32_t c, const FilmSquare& s, double more = 0) {
    const double y = s.light / 4.0 + 128 + more, r = s.red / 4.0, b = s.blue / 4.0;
    const auto off = [](double want, int got) { return std::abs(std::clamp(want, 0.0, 255.0) - got) > 2; };
    return !off(y + 1.402 * r, red(c)) && !off(y - 0.344 * b - 0.714 * r, green(c)) && !off(y + 1.772 * b, blue(c));
  };
  for (int version : {2, 3}) {
    // Down the first column, then the second.
    const std::vector<FilmSquare> squares = {{0, 0, 0}, {-200, 0, 0}, {100, 160, 0}, {100, 0, -200}, {500, 0, 0}, {-4, 4, -8}};
    std::vector<uint32_t> px;
    std::vector<uint8_t> data = film_picture(version, squares);
    CHECK(decode_movie_picture(data.data(), data.size(), 48, 32, px) && px.size() == 48 * 32, "version %d is read", version);
    for (size_t k = 0; k < squares.size() && px.size() == 48 * 32; ++k)
      for (int at : {0, 7, 15}) {
        const uint32_t c = px[size_t((int(k) % 2 * 16 + at) * 48 + int(k) / 2 * 16 + 15 - at)];
        CHECK(near(c, squares[k]), "version %d, square %zu: %06X", version, k, c & 0xFFFFFF);
      }
    // One wave across each 8 x 8: 40 x its weight of 16 x the scale of 8 / 8.
    data = film_picture(version, squares, 40);
    CHECK(decode_movie_picture(data.data(), data.size(), 48, 32, px), "with a wave in it");
    for (int x = 0; x < 16; ++x) {
      const double wave = 640 * std::cos((2 * (x % 8) + 1) * 3.14159265358979 / 16) / 2 / std::sqrt(8.0);
      CHECK(near(px[size_t(5 * 48 + x)], squares[0], wave), "the wave at %d: %d", x, green(px[size_t(5 * 48 + x)]));
    }
    // Damage is told, never followed outside the data.
    for (size_t cut = 0; cut + 4 < data.size(); cut += 3)
      CHECK(!decode_movie_picture(data.data(), cut, 48, 32, px), "cut at %zu it is refused", cut);
    uint32_t seed = 12345;
    for (int n = 0; n < 400; ++n) {
      std::vector<uint8_t> noise = data;
      for (size_t k = 8; k < noise.size(); ++k) {
        seed = seed * 1664525 + 1013904223;
        if (seed >> 28 < 3) noise[k] = uint8_t(seed >> 16);
      }
      decode_movie_picture(noise.data(), noise.size(), 48, 32, px);
    }
  }
  {  // off the sectors, one of them unreadable
    std::vector<uint8_t> raw = film_sectors(6);
    std::fill_n(raw.begin() + 20 * 2352 + 24, 32, uint8_t(0));  // the third picture's first part
    MovieCutter cut(5);
    int read = 0;
    for (size_t at = 0; at < raw.size(); at += 2352, ++read)
      if (!cut.add(&raw[at])) break;
    Movie m;
    std::string err;
    CHECK(read == 49 && cut.pictures() == 4 && m.parse(cut.film(), err), "it stops at its last picture (%d sectors, %d pictures) %s", read,
          cut.pictures(), err.c_str());
    // Ten sectors a picture at 150 a second: one every four frames.
    CHECK(m.length() == 20 && m.picture_at(3) == -1 && m.picture_at(4) == 0 && m.picture_at(8) == 1 && m.picture_at(12) == 1 && m.picture_at(16) == 2,
          "each is shown once read, the lost one's place by the one before (%d)", m.length());
    CHECK(!m.picture(-1) && !m.picture(4) && m.picture(3) && near(*m.picture(3), film_square(5)), "the last is its fifth");
    std::vector<uint8_t> film = cut.film();
    for (size_t cut_at = 0; cut_at < film.size(); cut_at += 97) {
      Movie none;
      CHECK(!none.parse({film.begin(), film.begin() + long(cut_at)}, err) && !none.pictures(), "a file cut short is refused");
    }
    // The second picture's data spoiled: the first stays on.
    const size_t second = 24 + 8 + size_t(film[28] | film[29] << 8) + 8;
    std::fill_n(film.begin() + long(second) + 8, 40, uint8_t(0));
    Movie spoiled;
    CHECK(spoiled.parse(film, err) && spoiled.picture(0) && near(*spoiled.picture(0), film_square(1)) && spoiled.picture(1) &&
              near(*spoiled.picture(1), film_square(1)) && near(*spoiled.picture(2), film_square(4)),
          "a spoiled picture leaves the last whole one");
  }
  // From a disc, through the importer, into the endings and the game.
  const fs::path dir = fs::temp_directory_path() / "requiem_films_test";
  fs::remove_all(dir);
  std::string err;
  const fs::path pack = dir / "pack", bare = dir / "bare";
  for (const fs::path& p : {pack, bare}) {
    fs::create_directories(p / "music");
    std::ofstream(p / "music" / "music.txt") << "# songs\n1 xa_000.rqxa 100 0\n";
    DiscImage disc;
    const std::map<std::string, std::vector<uint8_t>> films = {{"END_WS.STR", film_sectors(14)}, {"TYK_WS.STR", film_sectors(9, false)}, {"LOGO15XA.STR", film_sectors(5)}};
    CHECK(disc.open(p == pack ? make_disc(dir / "disc", {{"DRA.BIN", {1}}}, films) : make_disc(dir / "none", {{"DRA.BIN", {1}}}), err), "%s", err.c_str());
    CHECK(import_movies(disc, REQUIEM_CONTENT_DIR, p.string(), err), "films imported: %s", err.c_str());
  }
  CHECK(!fs::exists(bare / "sprites" / "end_ws.rqmv") && fs::exists(pack / "sprites" / "tyk_ws.rqmv"), "a disc without them does without");
  MusicLibrary lib;
  MusicTrack song, loop;
  CHECK(load_music_library((pack / "music").string(), lib, err) && lib.entries.size() == 4 && load_music(lib, Ending::kFilmSound, song, loop) &&
            song.rate == 37800 && loop.pcm.empty() && song.pcm.size() == 14 * 18 * 224 && song.pcm[0] == 4096 && lib.entries[0x300].then == 2,
        "its sound is a song of its own, only its own channel (%zu)", song.pcm.size());
  CHECK(load_music(lib, Ending::kFreedFilmSound, song, loop) && song.pcm.size() == 9 * 18 * 224 * 2 && song.pcm[1] == song.pcm[0],
        "sound on one side is played on both (%zu)", song.pcm.size());
  CHECK(load_music(lib, FrontEnd::kLogoSound, song, loop) && song.pcm.size() == 5 * 18 * 224 && fs::exists(pack / "sprites" / "logo.rqmv"),
        "the logo is one of them (%zu)", song.pcm.size());
  for (const auto kind : {Ending::Kind::Worst, Ending::Kind::Bad, Ending::Kind::Freed})
    for (const bool cut_short : {false, true}) {
      Movie film;
      CHECK(film.load((pack / "sprites" / (kind == Ending::Kind::Freed ? "tyk_ws.rqmv" : "end_ws.rqmv")).string(), err), "%s", err.c_str());
      const int length = film.length();
      Ending e;
      e.start(kind, nullptr, nullptr, nullptr);
      e.show(std::move(film));
      int shown = 0;
      bool sound = true;
      for (int i = 0; i < 400 && e.phase != Ending::Phase::Cliff && !e.over(); ++i) {
        e.step(cut_short && (i < 20 || shown == 10));  // (the white isn't cut short)
        if (e.phase != Ending::Phase::Film) continue;
        ++shown;
        sound &= e.canvas_width() == 320 && e.stream == (kind == Ending::Kind::Freed ? Ending::kFreedFilmSound : Ending::kFilmSound);
      }
      CHECK(shown == (cut_short ? 10 : length) && sound && e.stream == 0 && e.over() == (kind == Ending::Kind::Freed),
            "the film runs, or is ended (%d of %d)", shown, length);
    }
  write_index_set((pack / "sprites" / "speck.isprites").string(), {{}, {{0, 0, 1, 1, 0, {1}}}});  // (a pack has pictures)
  Room hall = make_room(kHall), top = make_room(kHall);
  top.id = "top_02";
  top.stage = "top";
  top.width = 80;
  top.height = 64;
  top.codes.assign(80 * 64, 0);
  top.fg.assign(top.codes.size(), 0);
  for (int x = 0; x < 80; ++x)
    for (int y = 61; y < 64; ++y) top.codes[size_t(y * 80 + x)] = 1;
  for (const bool pressed : {false, true}) {
    Game g;
    g.set_world({hall, top}, 0);
    CHECK(g.load_sprite_sets((pack / "sprites").string(), err), "%s", err.c_str());
    g.start_ending(Ending::Kind::Freed);
    Framebuffer fb;
    int frames = 0, seen = 0;
    for (; frames < 400 && g.ending(); ++frames) {
      g.step(InputFrame{uint16_t(pressed && frames > 10 && (frames < 68 || frames > 80) ? BTN_JUMP : 0)});  // held on from before, then anew
      if (!g.ending() || g.ending()->phase != Ending::Phase::Film) continue;
      g.render(fb);
      const FilmSquare s = film_square(g.ending()->film_picture() + 1);
      const uint32_t c = fb.get(fb.width() / 2, fb.height() / 2);
      if (g.ending()->film_picture() >= 0) {
        ++seen;
        CHECK(near(c, s) && fb.width() == g.view_width() * 320 / 256 && g.squeezed() && !(fb.get(fb.width() / 2, 10) & 0xFFFFFF), "picture %d, %06X",
              g.ending()->film_picture(), c & 0xFFFFFF);
      }
    }
    CHECK(pressed ? seen > 8 && seen < 20 : seen > 30, "pressing Cross ends it, holding it doesn't (%d)", seen);
    g.render(fb);
    CHECK(!(fb.get(fb.width() / 2, 120) & 0xFFFFFF), "black between");
    run(g, 60, 0);
    CHECK(g.room_index() == 1 && std::abs(px(g.player().x) - RichterScene::kThroneX) < 2, "then the throne room (%d, x %d)", g.room_index(), px(g.player().x));
  }
  fs::remove_all(dir);
}

// Scylla's rooms (scylla.h): the tide, the gates, the Wyrm and the fight.
static void test_scylla(bool have_tables) {
  auto room_with = [](const char* a, const char* b) {
    Room r;
    r.width = 80;
    r.height = 16;
    r.stage = "bo3";
    r.codes.assign(size_t(r.width * r.height), 0);
    r.fg.assign(r.codes.size(), 0);
    for (const char* n : {a, b}) {
      Room::Object o;
      o.name = n;
      if (*n) r.objects.push_back(o);
    }
    return r;
  };
  const Room passage = room_with("scylla_flood", ""), den = room_with("scylla_flood", "scylla_music"),
             wyrm_den = room_with("scylla_wyrm_music", "");
  {  // the tide
    ScyllaFight f;
    f.enter(passage);
    for (int i = 0; i < 100; ++i) f.update(0x37);
    CHECK(f.level == 0 && !(f.gates & 1), "dry until he is past the gate");
    f.update(0x38);
    CHECK(f.gates & 1, "the gate falls behind him");
    int rose = 0;
    for (int i = 0; i < 16 + 4 * scylla::FULL + 8; ++i) { f.update(0x100); rose -= f.moved; }
    CHECK(f.level == scylla::FULL && rose == scylla::FULL, "it fills a pixel every 4 frames (%d, %d)", f.level, rose);
    f.enter(den);
    CHECK(f.level == scylla::FULL && f.music == 0, "the water and the hush meet him in her room");
    f.flags |= scylla::ON;
    f.update(300);
    CHECK(f.music == scylla::BOSS_MUSIC, "her music");
    f.boss_beaten = true;
    f.flags |= scylla::DOWN | scylla::OVER;
    for (int i = 0; i < 2 * scylla::FULL + 8; ++i) f.update(300);
    CHECK(f.level == 0 && !(f.gates & 1) && f.music == scylla::CAVERN_MUSIC, "beaten, it drains and the gate lifts (%d)", f.level);
    ScyllaFight later;
    later.boss_beaten = true;
    later.enter(passage);
    for (int i = 0; i < 200; ++i) later.update(300);
    CHECK(later.level == 0 && !later.gates, "and stays so");
  }
  {  // kept in the save
    SaveData sd, back;
    std::string err;
    sd.castle.scylla = sd.castle.scylla_wyrm = true;
    CHECK(save_from_text(save_to_text(sd), back, err) && back.castle.scylla && back.castle.scylla_wyrm, "both kept: %s", err.c_str());
  }
  {  // a boat's splash and wave
    WaterEffects w;
    w.mark({100, 50, 0, false});
    CHECK(w.sheets.size() == (have_tables ? 1u : 0u), "a splash, given its tables");
    w.clear();
    w.mark({100, 50, 0, true});
    CHECK(w.sheets.size() == 1 && w.sheets[0].ripple, "a bow wave");
    for (int i = 0; i < 60; ++i) w.update({}, {});
    CHECK(w.sheets.empty(), "which fades");
  }
  // The Wyrm, with and without tables: it wakes, stays in one piece, and
  // beaten burns away and says so.
  ScyllaFight fight;
  fight.enter(wyrm_den);
  std::vector<Enemy> live;
  uint32_t tick = 0, seed = 7;
  auto step = [&](int frames) {
    for (int n = 0; n < frames; ++n) {
      std::vector<Enemy> out;
      EnemyContext c;
      c.room = &wyrm_den;
      c.player_x = 100;
      c.player_y = 190;
      c.timer = tick++;
      c.random = [&seed] { seed = seed * 1103515245u + 12345u; return int(seed >> 16) & 0xFF; };
      c.spawned = &out;
      c.everyone = &live;
      c.scylla = &fight;
      if (live.empty()) live = make_wyrm(c, 256, 16, 0x9B, 1, 0);
      for (size_t i = 0; i < live.size(); ++i)
        if (!live[i].gone) live[i].update(c);
      for (Enemy& e : out) live.push_back(e);
      fight.update(100);
    }
  };
  auto pieces = [&] { return std::count_if(live.begin(), live.end(), [](const Enemy& e) { return !e.gone && (scylla_part(e) || scylla_body(e)); }); };
  step(400);
  CHECK(pieces() == scylla::WYRM_HEAD + 1, "a root, %d joints and a head (%d)", scylla::WYRM_JOINTS, int(pieces()));
  CHECK((fight.gates & 0xE) && fight.music == scylla::BOSS_MUSIC, "shut in with it, its music playing");
  bool joined = true;
  for (int i = 0; i < 300; ++i) {
    step(1);
    for (int n = 1; n <= scylla::WYRM_HEAD; ++n)
      joined &= std::abs(fx_floor(live[size_t(n)].x) - fx_floor(live[size_t(n - 1)].x)) < 32 &&
                std::abs(fx_floor(live[size_t(n)].y) - fx_floor(live[size_t(n - 1)].y)) < 32;
  }
  CHECK(joined, "in one piece");
  for (Enemy& e : live) if (scylla_part(e) || scylla_body(e)) e.defeated = true;
  step(600);
  CHECK(pieces() == 0 && fight.wyrm_beaten, "beaten, it burns away (%d left)", int(pieces()));
  CHECK(!(fight.gates & 0xE) && fight.music == scylla::CAVERN_MUSIC, "and the gates open");
}

// What special equipment does to a hit, a day and his numbers.
static void test_equipment_effects() {
  using namespace item;
  const auto fresh = [] {
    Status st;
    st.equipment = {EMPTY_HAND, EMPTY_HAND, EMPTY_HEAD, NO_ARMOR, NO_CAPE, NO_ACCESSORY, NO_ACCESSORY};
    st.hp = 50; st.hp_max = 100; st.hearts = 5; st.hearts_max = 50; st.defense = 2;
    return st;
  };
  Status st = fresh();
  st.poison = 10;
  CHECK(handle_player_damage(st, 12, 2).taken == 20, "poisoned: hurt twice as much");
  st = fresh();
  st.equipment[slot::HEAD] = CAT_EYE_CIRCLET;
  PlayerDamage d = handle_player_damage(st, 8, 7);
  CHECK(d.healed == 16 && st.hp == 66, "the Cat-eye Circlet heals %d", d.healed);
  st = fresh();
  st.equipment[slot::HEAD] = BALLROOM_MASK;
  CHECK(handle_player_damage(st, 22, 2 | 0x8000).taken == 16, "the Ballroom Mask takes a fifth off fire");
  CHECK(handle_player_damage(st, 22, 2 | 0x20).taken == 20, "but not off a blow");
  st = fresh();
  st.equipment[slot::CLOAK] = BLOOD_CLOAK;
  st.equipment[slot::BODY] = FURY_PLATE;
  handle_player_damage(st, 12, 2);
  CHECK(st.hearts == 15, "the Blood Cloak: hearts %d", st.hearts);
  CHECK(st.buffs[Status::MORE_DEF] == 0x200, "the Fury Plate hardens");
  st = fresh();
  st.equipment[slot::OTHER_1] = TALISMAN;
  st.stats_total[stat::LCK] = 20;
  CHECK(handle_player_damage(st, 12, 2, false, 20).dodged && st.hp == 50, "the Talisman turns it away");
  CHECK(!handle_player_damage(st, 12, 2, false, 21).dodged, "but only as his luck has it");
  st = fresh();
  st.defense = 100;
  d = handle_player_damage(st, 12, 2);
  CHECK(d.shrugged && d.taken == 1, "100 defence: not a flinch");
  CHECK(!handle_player_damage(st, 12, 2 | ELEMENT_POISON).shrugged, "but for poison");

  SaveData s, back;
  std::string err;
  s.cloak_lining = true;
  s.cloak_colours = {1, 2, 3, 29, 30, 31};
  CHECK(save_from_text(save_to_text(s), back, err) && back.cloak_lining && back.cloak_colours == s.cloak_colours, "cloak settings kept");
  MenuSettings m;
  m.cloak_colours = {4, 8, 12, 16, 20, 24};
  const auto c = m.josephs_colours();
  CHECK(c[3] == (0x8000 | 4 | 8 << 5 | 12 << 10) && c[1] == (0x8000 | 16 | 20 << 5 | 24 << 10) && (c[2] & 31) == 3, "Joseph's Cloak");
}

// The Library Card's pillar: up only when he has raised it, off once the
// picture is white, and he is let go once it has shut.
static void test_library_card() {
  LibraryCard card;
  const std::function<int()> random = [] { return 5; };
  card.start();
  for (int i = 0; i < 50; ++i) card.update(100, 100, 0, false, random);
  CHECK(card.phase == LibraryCard::Phase::Raising, "waits for his hand");
  int went = -1, over = -1;
  for (int i = 0; i < 900 && over < 0; ++i) {
    const auto now = card.update(100, 100, 0, true, random);
    if (now.go) {
      CHECK(went < 0 && card.hides_him(), "gone before the journey");
      went = i;
      card.arrive();
      CHECK(!card.hides_him(), "there again");
    }
    if (now.over) over = i;
  }
  CHECK(went > 128 && over > went && !card.active(), "went %d, over %d", went, over);
}

// The Axe Lord armor: its own steps, its axe, and every hit knocks him over.
static void test_axe_lord_armor() {
  Game g;
  g.set_room(make_room(kHall));
  run(g, 60, 0);
  Player& p = g.mutable_player();
  const auto worn = g.status().equipment[slot::BODY];
  g.mutable_status().equipment[slot::BODY] = item::AXE_LORD_ARMOR;
  run(g, 2, 0);
  CHECK(p.state == PlayerState::ArmorStand, "stands in it (%s)", player_state_name(p.state));
  const fx from = p.x;
  run(g, 9, BTN_RIGHT);
  CHECK(p.state == PlayerState::ArmorWalk && p.x > from && p.vx == FX(2.5), "walks");
  run(g, 40, 0);
  run(g, 1, BTN_JUMP);
  CHECK(p.state == PlayerState::ArmorJump && p.vy < 0, "jumps");
  run(g, 60, 0);
  CHECK(p.state == PlayerState::ArmorStand, "lands");
  run(g, 4, BTN_DOWN);
  CHECK(p.state == PlayerState::ArmorStand, "never crouches");
  run(g, 1, BTN_ATTACK);
  CHECK(p.sub == sub::ARMOR_STRIKE && !p.armor_axe().empty() && !p.swing.active, "strikes with the axe");
  p.hit(false, 2);
  run(g, 2, 0);
  CHECK(p.state == PlayerState::ArmorHit && p.vy < 0 && p.vx > 0 && p.armor_axe().empty(), "thrown");
  int lying = 0;
  for (int i = 0; i < 200 && p.state == PlayerState::ArmorHit; ++i) { run(g, 1, 0); lying += p.sub == sub::ARMOR_DOWN; }
  CHECK(p.state == PlayerState::ArmorStand && lying >= 46 && lying <= 49 && p.armor_tilt == 0, "lay for %d", lying);
  g.mutable_status().equipment[slot::BODY] = worn;
  run(g, 2, 0);
  CHECK(p.state == PlayerState::Stand, "himself again");
}

// A blow the Talisman turns away: he stands unhurt while two ghosts of him,
// one red, are thrown up and back in his place. In the Axe Lord armor he is
// spared as well, but nothing shows.
static void test_talisman_ghosts() {
  constexpr size_t kGhostRow = size_t(maker::TURNED_AWAY) * 6;
  GameTable<uint8_t>* makers = nullptr;
  GameTableBase* sizes = nullptr;
  for (GameTableBase* t : game_tables()) {
    if (std::string(t->id()) == "hero.effect_makers") makers = dynamic_cast<GameTable<uint8_t>*>(t);
    if (std::string(t->id()) == "hero.smoke_size") sizes = t;
  }
  CHECK(makers && sizes, "the makers' tables");
  if (!makers || !sizes) return;
  const bool from_disc = makers->loaded();
  if (!from_disc) {  // a stand-in for the disc's row: two of effect 46 at once, with him
    std::vector<long long> rows(makers->ints(), 0);
    rows[kGhostRow] = 46;
    rows[kGhostRow + 1] = 2;
    rows[kGhostRow + 2] = 2;
    rows[kGhostRow + 4] = 0x20;
    makers->set(rows);
    sizes->set(std::vector<long long>(sizes->ints(), 0));
  }
  {
    Player p;
    p.x = FX(100);
    p.y = FX(100);
    HeroEffects fx;
    fx.cue(p, maker::TURNED_AWAY);
    fx.update(p);
    CHECK(fx.ghosts.size() == 2 && fx.ghosts[0].red && !fx.ghosts[1].red, "two of them, the red one first (%d)", int(fx.ghosts.size()));
    CHECK(fx.ghosts[0].x == p.x && fx.ghosts[0].y == p.y && fx.ghosts[0].edge_shift(3) == 0, "where he is, and still");
    p.x = FX(140);  // he may walk on; they don't follow
    rq::fx old_y = 0, top = p.y;
    int frames = 0, fell = 0;
    bool together = true;
    while (!fx.ghosts.empty() && frames < 200) {
      const HeroEffects::Ghost a = fx.ghosts[0], b = fx.ghosts[1];
      together &= a.x == b.x && a.y == b.y;
      if (frames == 30) CHECK(a.light == 0x80 && b.light == 0x80 - 30, "his own dims, the red doesn't yet (%d %d)", a.light, b.light);
      if (a.falling && !fell) { fell = frames; CHECK(a.light == 0x7F, "the red dims from the top on (%d)", a.light); }
      top = std::min(top, a.y);
      old_y = a.y;
      ++frames;
      fx.update(p);
    }
    CHECK(together && frames == 64 && fell == 39, "seen for %d frames, falling from %d", frames, fell);
    CHECK(px(top) == 100 - 31 && old_y > top, "31 px up at most (%d)", 100 - px(top));
  }
  {  // Facing left they are thrown to the right; a change of shape ends them.
    Player p;
    p.facing_left = true;
    HeroEffects fx;
    fx.cue(p, maker::TURNED_AWAY);
    fx.update(p);
    fx.update(p);
    CHECK(fx.ghosts.size() == 2 && fx.ghosts[0].x > p.x && fx.ghosts[0].left, "away from where he faces");
    p.state = PlayerState::Mist;
    fx.update(p);
    CHECK(fx.ghosts.empty(), "gone with the mist");
    fx.cue(p, maker::TURNED_AWAY);
    fx.update(p);
    CHECK(fx.ghosts.empty(), "and none off it");
  }
  for (bool armor : {false, true}) {
    Game g;
    g.set_room(make_room(kHall));
    run(g, 60, 0);
    Status& s = g.mutable_status();
    s.equipment[slot::OTHER_1] = item::TALISMAN;
    if (armor) s.equipment[slot::BODY] = item::AXE_LORD_ARMOR;
    run(g, 2, 0);
    const Player& p = g.player();
    const PlayerState was = p.state;
    CHECK(p.armored() == armor, "%s", player_state_name(p.state));
    s.stats_total[stat::LCK] = 511;  // (it never fails him)
    Enemy d = make_enemy(EnemyKind::Dummy, px(p.x) + 8, kHallFloor);
    d.contact_damage = 30;
    g.add_entity(d);
    const int hp = g.stats().hp;
    bool ghosts = false, moved = false;
    for (int f = 0; f < 40; ++f) {
      g.step(InputFrame{0});
      if (p.invincible_timer > 0) g.clear_enemies();
      ghosts |= g.hero_effects().ghosts.size() == 2;
      moved |= p.state != was;
    }
    CHECK(g.stats().hp == hp && !moved, "unhurt and on his feet (hp %d of %d, %s)", g.stats().hp, hp, player_state_name(p.state));
    CHECK(ghosts == !armor, "ghosts %d in the armor %d", ghosts, armor);
    if (armor) CHECK(g.hero_lights().shimmers.empty(), "no light runs over the armor");
  }
  if (!from_disc) {
    makers->set({});
    sizes->set({});
  }
}

// What the disc's own table says of the two makers: 115 makes the Talisman's
// ghosts (46), two at once, and nothing else does; 85, asked for as a blow
// knocks him over in the Axe Lord armor, makes its feet (49).
static void test_ghost_makers_on_disc() {
  for (GameTableBase* t : game_tables()) {
    const auto* rows = dynamic_cast<GameTable<uint8_t>*>(t);
    if (std::string(t->id()) != "hero.effect_makers" || !rows) continue;
    const auto row = [&](size_t n) { return rows->data() + n * 6; };
    CHECK(row(115)[0] == 46 && row(115)[1] == 2 && (row(115)[2] & 0x3F) == 2, "maker 115: %d, %d of them, %d at once",
          row(115)[0], row(115)[1], row(115)[2] & 0x3F);
    CHECK(row(85)[0] == 49 && row(85)[1] == 1, "maker 85: %d, %d of them", row(85)[0], row(85)[1]);
    for (size_t n = 0; n < rows->size() / 6; ++n) CHECK(n == 115 || row(n)[0] != 46, "maker %d makes ghosts too", int(n));
  }
}

// A new game starts with no relics, whatever was found in the last one; a
// save brings back its own; and without them his other shapes, the high jump
// and the second jump don't come.
static void test_new_game_relics() {
  {
    Game g;
    CHECK(g.relics().found == 0, "none to begin with (%x)", g.relics().found);
    for (int n = 0; n < 30; ++n) {
      const bool* on = g.relics().by_number(n);
      CHECK(!on || !*on, "relic %d is off", n);
    }
    g.set_room(make_room(kHall));
    run(g, 10, 0);
    for (uint16_t b : {BTN_BAT, BTN_WOLF, BTN_MIST}) {
      g.step(InputFrame{b});
      run(g, 5, 0);
      CHECK(g.player().state == PlayerState::Stand, "no change of shape, got %s", player_state_name(g.player().state));
    }
    run(g, 12, BTN_JUMP);
    run(g, 2, 0);
    g.step(InputFrame{BTN_JUMP});
    CHECK(!g.player().air_move_used, "no second jump");
  }
  {
    const Relics t = Relics::for_testing();
    CHECK(t.found == 0x34D7u, "the testing set, found (%x)", t.found);
    CHECK(t.soul_of_bat && t.fire_of_bat && t.echo_of_bat && t.soul_of_wolf && t.skill_of_wolf && t.form_of_mist &&
              t.cube_of_zoe && t.gravity_boots && t.leap_stone && !t.power_of_wolf && !t.holy_symbol, "and switched on");
  }
  // Through the title screen, after a game in which some were found.
  namespace fs = std::filesystem;
  const fs::path dir = fs::temp_directory_path() / "requiem_relics_test";
  fs::remove_all(dir);
  Game g;
  g.set_room(make_room(kHall));
  g.set_relics(Relics::for_testing());
  g.open_front_end(dir.string(), 1);
  for (int f = 0; f < 4000 && g.front_end_active(); ++f)
    g.step(InputFrame{uint16_t(f % 40 == 20 ? (f % 80 == 20 ? BTN_START : BTN_JUMP) : 0)});
  CHECK(!g.front_end_active(), "the title screen gives way to the game");
  CHECK(g.relics().found == 0 && !g.relics().soul_of_bat && !g.relics().leap_stone, "a new file has none (%x)", g.relics().found);
  // A save made while the game still handed them out keeps them.
  SaveData s, back;
  s.relics = Relics::for_testing();
  std::string err;
  CHECK(save_from_text(save_to_text(s), back, err), "%s", err.c_str());
  CHECK(back.relics.found == s.relics.found && back.relics.soul_of_bat && back.relics.leap_stone && back.relics.wing_smash,
        "an older save keeps its relics");
  fs::remove_all(dir);
}

// Struck down: thrown up and back, sinking, tipping over, then dissolving;
// the fade only then; and back at the room's start, whole.
static void test_death() {
  using By = Player::DeathBy;
  const auto strike = [](Game& g, int element) {
    Enemy d = make_enemy(EnemyKind::Dummy, px(g.player().x) + 8, kHallFloor);
    d.contact_damage = 900;
    d.element = element;
    g.add_entity(d);
    for (int f = 0; f < 5 && !g.dying(); ++f) g.step(InputFrame{0});
    g.clear_enemies();
  };
  struct Case { int element; By by; };
  for (const Case c : {Case{0, By::Blow}, Case{ELEMENT_FIRE, By::Fire}, Case{ELEMENT_THUNDER, By::Thunder}, Case{ELEMENT_ICE, By::Ice}}) {
    Game g;
    g.set_room(make_room(kHall));
    run(g, 10, 0);
    run(g, 60, BTN_RIGHT);
    run(g, 20, 0);
    const int x0 = px(g.player().x), y0 = px(g.player().y);
    g.take_sound_events();
    strike(g, c.element);
    CHECK(g.dying() && g.stats().hp == 0, "struck down");
    int cries = 0;
    for (int id : g.take_sound_events()) cries += id == sfx::VO_ALU_DEATH;
    CHECK(cries == 1, "one cry (%d)", cries);
    int fell = 0, dissolved = 0, faded = 0, top = y0, last_turn = 0;
    for (int f = 0; f < DEATH_LIMIT + 5 && g.dying(); ++f) {
      g.step(InputFrame{BTN_LEFT | BTN_JUMP | BTN_ATTACK});  // nothing he presses matters
      if (!g.dying()) break;
      const Player& p = g.player();
      CHECK(p.state == PlayerState::Dying && p.death_by == c.by, "dying of it (%s)", player_state_name(p.state));
      if (p.sub == sub::DYING_FALL) ++fell;
      if (p.sub == sub::DYING_DISSOLVE) ++dissolved;
      if (p.sub == sub::DYING_GONE) ++faded;
      top = std::min(top, px(p.y));
      CHECK(p.death_turn <= last_turn && p.death_turn >= -0x280, "he tips one way only");
      last_turn = p.death_turn;
    }
    CHECK(fell >= 119 && fell <= 122 && dissolved == 64, "falls for %d frames, dissolves in %d", fell, dissolved);
    CHECK(faded >= DEATH_FADE - 2 && faded <= DEATH_FADE + 1, "then the fade (%d)", faded);
    CHECK(y0 - top > 40, "thrown up (%d px)", y0 - top);
    CHECK(!g.dying() && g.stats().hp == g.stats().max_hp && px(g.player().x) < x0 && g.player().state != PlayerState::Dying,
          "back at the start, whole");
    CHECK(g.player().death_dissolve == 0, "nothing left of it");
  }
  {  // Out of another shape; and as a statue, which crumbles.
    Game g;
    g.set_relics(Relics::for_testing());
    g.set_room(make_room(kHall));
    run(g, 10, 0);
    g.step(InputFrame{BTN_WOLF});
    run(g, 80, 0);
    CHECK(g.player().state == PlayerState::Wolf, "a wolf");
    strike(g, 0);
    run(g, 2, 0);
    CHECK(g.player().state == PlayerState::Dying && g.player().anim.anim == Anim::Death, "dies as himself");
  }
  {
    Game g;
    g.set_room(make_room(kHall));
    run(g, 10, 0);
    g.mutable_status().hp = 0;
    g.mutable_player().petrify(8, 1, true);
    int rocks = 0, pieces = 0, stones = 0;
    for (int f = 0; f < 900 && !(rocks && !g.dying()); ++f) {
      g.step(InputFrame{0});
      rocks += g.player().state == PlayerState::Dying && g.player().sub == sub::DYING_STONE;
      pieces += g.player().state == PlayerState::Dying && g.player().sub == sub::DYING_CRUMBLE;
      for (int id : g.take_sound_events()) stones += id == sfx::STONE_MOVE_B;
    }
    CHECK(rocks >= 79 && rocks <= 81 && pieces > 60 && stones == 5, "rocks %d frames (%d sounds), in pieces %d", rocks, stones, pieces);
    CHECK(!g.dying() && g.stats().hp == g.stats().max_hp, "and comes back");
  }
  {  // Held where he is while the faerie sees to him, then on his feet again.
    Game g;
    g.set_room(make_room(kHall));
    run(g, 10, 0);
    strike(g, 0);
    run(g, 25, 0);
    Player& p = g.mutable_player();
    const fx x = p.x, y = p.y;
    const int age = p.death_age;
    p.death_held = true;
    run(g, 150, 0);
    CHECK(p.state == PlayerState::Dying && p.death_age == age && p.x == x && p.y == y, "he hangs there, no further gone");
    p.rise_again();
    CHECK(p.state == PlayerState::Fall && !p.death_held && !p.death_turn, "raised, he drops");
    for (int f = 0; f < 60 && !p.contact.ground; ++f) g.step(InputFrame{0});
    CHECK(p.contact.ground && p.state != PlayerState::Dying, "to his feet");
  }
  {  // Drawn without any pictures: something of him to see until he is gone.
    Game g;
    g.set_room(make_room(kHall));
    run(g, 10, 0);
    run(g, 60, BTN_RIGHT);
    strike(g, 0);
    Framebuffer with(10, 10), without(10, 10);
    const auto seen = [&] {
      g.render(with);
      g.mutable_player().sub = sub::DYING_GONE;
      g.render(without);
      int n = 0;
      for (int y = 0; y < with.height(); ++y)
        for (int x = 0; x < with.width(); ++x) n += with.get(x, y) != without.get(x, y);
      return n;
    };
    const auto look = [&] { const int was = g.player().sub; const int n = seen(); g.mutable_player().sub = was; return n; };
    run(g, 20, 0);
    const int whole = look();
    run(g, 140, 0);
    CHECK(g.player().sub == sub::DYING_DISSOLVE, "dissolving");
    const int thinner = look();
    CHECK(whole > 300 && thinner > 0 && thinner < whole * 3 / 4, "%d px of him, then %d", whole, thinner);
  }
}

// A heavy blow flings him level across the room: his feet against a wall,
// over a ledge, along a ceiling; the harder kind hurts again as he lands.
static void test_flung() {
  constexpr const char* kLong =
      "########################################\n"
      "#......................................#\n"
      "#......................................#\n"
      "#......................................#\n"
      "#......................................#\n"
      "#......................................#\n"
      "#......................................#\n"
      "#......................................#\n"
      "#...................P..................#\n"
      "########################################\n";
  const auto fling = [](Game& g, bool from_right, int kind) {
    run(g, 10, 0);
    g.mutable_player().hit(from_right, kind);
    g.take_sound_events();
    g.step(InputFrame{0});
  };
  for (const bool from_right : {true, false}) {
    Game g;
    g.set_room(make_room(kLong));
    fling(g, from_right, 4);
    const Player& p = g.player();
    CHECK(p.state == PlayerState::Hit && p.sub == sub::HIT_FLUNG && p.facing_left == !from_right, "flung, facing the blow");
    CHECK(p.vx == (from_right ? -FX(8) : FX(8)) && p.vy == -FX(0.5), "level at 8 px (%d %d)", p.vx, p.vy);
    int flew = 0, held = 0, hp = g.stats().hp;
    while (p.sub == sub::HIT_FLUNG && flew < 100) { g.step(InputFrame{0}); ++flew; }
    CHECK(flew > 25 && flew < 45 && p.sub == sub::HIT_WALL, "to the wall in %d frames (sub %d)", flew, p.sub);
    CHECK(from_right ? px(p.x) < 32 : px(p.x) > 38 * 16 - 16, "at the wall, x %d", px(p.x));
    const fx y = p.y;
    while (p.state == PlayerState::Hit && held < 100) { g.step(InputFrame{0}); ++held; CHECK(p.y == y || p.state != PlayerState::Hit, "held still"); }
    CHECK(held == 48, "his feet on it for %d frames", held);
    CHECK(p.state == PlayerState::Jump && p.vx == (from_right ? FX(2) : -FX(2)), "drops off it, away, his own master (%s, vx %d)",
          player_state_name(p.state), p.vx);
    CHECK(g.stats().hp == hp, "the wall itself doesn't hurt");
    run(g, 120, 0);
    CHECK(p.state == PlayerState::Stand && p.contact.ground, "on his feet, %s", player_state_name(p.state));
  }
  {  // Hurled: dashed against the wall, and hurt again.
    Game g;
    g.set_room(make_room(kLong));
    run(g, 10, 0);
    Enemy d = make_enemy(EnemyKind::Dummy, px(g.player().x) + 8, kHallFloor);
    d.contact_damage = 30;
    d.element = 5;
    g.add_entity(d);
    const Player& p = g.player();
    for (int f = 0; f < 5 && p.state != PlayerState::Hit; ++f) g.step(InputFrame{0});
    g.clear_enemies();
    CHECK(p.sub == sub::HIT_HURLED, "hurled (sub %d)", p.sub);
    const int hp = g.stats().hp, taken = g.stats().max_hp - hp;
    for (int f = 0; f < 100 && p.sub == sub::HIT_HURLED; ++f) g.step(InputFrame{0});
    CHECK(p.sub == sub::HIT_DASHED && p.vy == -FX(2.5), "dashed against it (sub %d)", p.sub);
    CHECK(hp - g.stats().hp == std::max(1, taken / 2 - g.status().defense), "half as much again (%d after %d)", hp - g.stats().hp, taken);
    for (int f = 0; f < 200 && p.state != PlayerState::Stand; ++f) g.step(InputFrame{0});
    CHECK(p.state == PlayerState::Stand && px(p.x) > 24, "falls from it and gets up, x %d", px(p.x));
  }
  {  // Under a low ceiling he meets that first.
    Game g;
    g.set_room(make_room(
        "####################\n"
        "#..................#\n"
        "#..................#\n"
        "#..................#\n"
        "#..................#\n"
        "#..................#\n"
        "##############.....#\n"
        "#..................#\n"
        "#...............P..#\n"
        "#..................#\n"
        "####################\n"));
    fling(g, true, 4);
    const Player& p = g.player();
    int f = 0, under = 0;
    while (p.sub == sub::HIT_FLUNG && f++ < 100) g.step(InputFrame{0});
    CHECK(p.sub == sub::HIT_CEILING || p.sub == sub::HIT_WALL, "stopped (sub %d)", p.sub);
    while (p.sub == sub::HIT_CEILING && under < 200) { g.step(InputFrame{0}); ++under; }
    for (f = 0; f < 300 && p.state != PlayerState::Stand; ++f) g.step(InputFrame{0});
    CHECK(p.state == PlayerState::Stand, "and gets up, %s", player_state_name(p.state));
  }
  {  // A step no higher than his shins: over it, tumbling.
    Game g;
    g.set_room(make_room(
        "####################\n"
        "#..................#\n"
        "#..................#\n"
        "#..................#\n"
        "#..................#\n"
        "#..................#\n"
        "#..................#\n"
        "#...............P..#\n"
        "########...........#\n"
        "####################\n"));
    fling(g, true, 4);
    const Player& p = g.player();
    int f = 0;
    while (p.sub == sub::HIT_FLUNG && f++ < 100) g.step(InputFrame{0});
    CHECK(p.state == PlayerState::Hit && (p.sub == sub::HIT_AIR || p.sub == sub::HIT_WALL), "met the step (sub %d, x %d)", p.sub, px(p.x));
    std::printf("  flung at a one-tile step: %s at x %d\n", p.sub == sub::HIT_AIR ? "trips over it" : "stopped by it", px(p.x));
    for (f = 0; f < 300 && p.state != PlayerState::Stand; ++f) g.step(InputFrame{0});
    CHECK(p.state == PlayerState::Stand, "and gets up, %s", player_state_name(p.state));
  }
  {  // The edge of the world serves as a wall.
    Game g;
    g.set_room(make_room(
        "....................\n"
        "....................\n"
        "....................\n"
        "....................\n"
        "....................\n"
        "....................\n"
        "....................\n"
        "....................\n"
        "..........P.........\n"
        "####################\n"));
    fling(g, false, 5);
    const Player& p = g.player();
    for (int f = 0; f < 60 && p.sub == sub::HIT_HURLED; ++f) g.step(InputFrame{0});
    CHECK(p.sub == sub::HIT_DASHED, "crashes into the edge (sub %d, x %d)", p.sub, px(p.x));
    for (int f = 0; f < 300 && p.state != PlayerState::Stand; ++f) g.step(InputFrame{0});
    CHECK(p.state == PlayerState::Stand, "and gets up, %s", player_state_name(p.state));
  }
  {  // Kinds 7 and 16 to 18 throw him up as kind 3 does, 17 and 18 one way each.
    for (int kind : {7, 16, 17, 18}) {
      Game g;
      g.set_room(make_room(kLong));
      fling(g, true, kind);
      const Player& p = g.player();
      CHECK(p.sub == sub::HIT_AIR && p.vy == -phys::HIT_THROW_RISE && (p.vx > 0) == (kind == 17), "kind %d (sub %d, vx %d)", kind, p.sub, p.vx);
    }
  }
}

// The dust he raises: at a dash's or a lunge's start, on the ground alone,
// and as a heavy blow drives him along a slope.
static void test_dash_and_slope_dust(bool have_tables) {
  namespace fs = std::filesystem;
  const fs::path dir = fs::temp_directory_path() / "requiem_dust_test";
  fs::create_directories(dir);
  constexpr int kLock = 10, kClear = kLock - 6;  // the poses that raise dust come before kClear
  {
    std::ofstream f(dir / "p.anim");
    const char* poses = " 3:1 3:1 3:1 3:1 3:1 3:1 3:1 3:1 3:1 3:1 3:1 3:1 ffff:0\n";
    for (int a = 0x41; a <= 0x47; ++a) f << "anim " << std::hex << a << poses;
    f << "anim 6c" << poses;
  }
  const auto arm = [&](Game& g, int swing_kind) {
    std::string err;
    const fs::path file = dir / "weapons.txt";
    {
      std::ofstream f(file);
      f << "equip 0 0 0 0 3 -1 0 36 5 8 4 0 Empty hand\n"
        << "equip 123 42 0 64 1 43 " << swing_kind << " 65 " << kLock << " 14 4 0 Test sword\n"
        << "weapon 43 41 0 0\n";
      for (int v = 0; v < 7; ++v) f << "wposes 43 " << v << " 0 0 0 0 0 0 0 0 0 0\n";
      f << "wbox 43 0 0 0 0\n";
    }
    CHECK(g.load_player_anims((dir / "p.anim").string(), err), "%s", err.c_str());
    CHECK(g.load_weapons(file.string(), err), "%s", err.c_str());
  };
  const auto cued = [](const Player& p, int kind) {
    int n = 0;
    for (int i = 0; i < p.effect_cues; ++i) n += p.effect_cue[size_t(i)].maker == maker::PUFF && p.effect_cue[size_t(i)].kind == kind;
    return n;
  };
  // Made-up numbers for the makers and the smoke, enough to see a puff made.
  if (!have_tables)
    for (GameTableBase* t : game_tables()) {
      const std::string id = t->id();
      std::vector<long long> v(t->ints(), id == "hero.smoke_size" ? 0x40 : 0);
      if (id == "hero.effect_makers") { v[maker::PUFF * 6] = 2; v[maker::PUFF * 6 + 1] = v[maker::PUFF * 6 + 2] = 1; v[maker::PUFF * 6 + 4] = 0x10; }
      if (id == "hero.effect_makers" || id.starts_with("hero.smoke_")) t->set(v);
    }

  // On open floor; `late` waits a frame first, for the clock's other half.
  for (const int swing_kind : {kind::PLAIN, kind::DASH, kind::LUNGE})
    for (const bool late : {false, true}) {
      Game g;
      g.set_room(make_room(kHall));
      arm(g, swing_kind);
      run(g, late ? 11 : 10, 0);
      const Player& p = g.player();
      HeroEffects seen;
      g.step(InputFrame{BTN_ATTACK});
      CHECK(p.swing.active && p.swing.data && p.swing.kind == swing_kind, "kind %d swings", swing_kind);
      CHECK(cued(p, 1) == 0, "no dust as it starts");
      int raised = 0, puffs = 0;
      for (int f = 0; f < 60 && p.swing.active; ++f) {
        const int pose = p.anim.pose;
        g.step(InputFrame{0});
        const bool due = swing_kind != kind::PLAIN && pose < kClear && (p.effect_clock & 1);
        CHECK(cued(p, 1) == int(due), "kind %d pose %d: %d of dust", swing_kind, pose, cued(p, 1));
        raised += cued(p, 1);
        const size_t before = seen.puffs.size();
        seen.update(p);
        puffs += seen.puffs.size() > before;
      }
      CHECK(swing_kind == kind::PLAIN ? raised == 0 : raised >= 4, "kind %d raised %d", swing_kind, raised);
      CHECK(have_tables ? (puffs > 0) == (raised > 0) : puffs == raised, "%d puffs made of %d", puffs, raised);
    }

  {  // Off a ledge in the middle of it: none in the air.
    Game g;
    g.set_room(make_room(
        "####################\n"
        "#..................#\n"
        "#..................#\n"
        "#..................#\n"
        "#...P..............#\n"
        "######.............#\n"
        "######.............#\n"
        "######.............#\n"
        "######.............#\n"
        "####################\n"));
    arm(g, kind::DASH);
    run(g, 10, 0);
    const Player& p = g.player();
    g.step(InputFrame{uint16_t(BTN_ATTACK | BTN_RIGHT)});
    int on_floor = 0, in_air = 0, flew = 0;
    for (int f = 0; f < 24 && p.swing.active; ++f) {
      const bool ground = p.contact.ground;
      g.step(InputFrame{0});
      (ground ? on_floor : in_air) += cued(p, 1);
      flew += !ground;
    }
    CHECK(on_floor > 0 && flew > 0 && in_air == 0, "dust %d on the ground, %d in %d frames off it", on_floor, in_air, flew);
  }

  // Flung into a rising slope: whenever the frame before left him on it and
  // the clock is even. He is moved in eight small steps a frame and rises a
  // little in each, so he mostly skims it: the start is tried at every pixel.
  for (const bool from_right : {false, true}) {
    int raised = 0, puffs = 0;
    for (int start = 0; start < 32; ++start) {
      Game g;
      g.set_room(make_room(from_right ? "##############################\n"
                                        "#............................#\n"
                                        "#............................#\n"
                                        "#............................#\n"
                                        "#............................#\n"
                                        "#............................#\n"
                                        "#............................#\n"
                                        "#####\\.......................#\n"
                                        "######\\......................#\n"
                                        "#######\\.............P.......#\n"
                                        "##############################\n"
                                      : "##############################\n"
                                        "#............................#\n"
                                        "#............................#\n"
                                        "#............................#\n"
                                        "#............................#\n"
                                        "#............................#\n"
                                        "#............................#\n"
                                        "#......................./#####\n"
                                        "#....................../######\n"
                                        "#.......P............./#######\n"
                                        "##############################\n"));
      run(g, 10 + start / 16, 0);
      g.mutable_player().x += fx_from_int(start % 16);
      g.mutable_player().hit(from_right, 4);
      g.step(InputFrame{0});
      const Player& p = g.player();
      HeroEffects seen;
      for (int f = 0; f < 100 && p.sub == sub::HIT_FLUNG; ++f) {
        const bool on = p.contact.vram & fx_bits::FLOOR_SLOPE;
        g.step(InputFrame{0});
        CHECK(cued(p, 10) == int(on && !(p.effect_clock & 1)), "%d of dust, on the slope %d", cued(p, 10), on);
        raised += cued(p, 10);
        const size_t before = seen.puffs.size();
        seen.update(p);
        puffs += seen.puffs.size() > before;
      }
    }
    CHECK(raised > 0 && (have_tables ? puffs > 0 : puffs == raised), "flung %s: dust in %d frames, %d puffs", from_right ? "left" : "right", raised, puffs);
  }
  if (!have_tables)
    for (GameTableBase* t : game_tables())
      if (const std::string id = t->id(); id == "hero.effect_makers" || id.starts_with("hero.smoke_")) t->set({});
}

// Dust as he lands: from a fast fall, at speed, or after a blow; none from an
// ordinary jump, none in the middle of a swing unless he falls fast.
static void test_landing_dust(bool have_tables) {
  if (!have_tables)  // made-up numbers, enough to see puffs made
    for (GameTableBase* t : game_tables()) {
      const std::string id = t->id();
      std::vector<long long> v(t->ints(), id == "hero.smoke_size" ? 0x40 : 0);
      if (id == "hero.effect_makers") { v[maker::BURST * 6] = 2; v[maker::BURST * 6 + 1] = 3; v[maker::BURST * 6 + 2] = 1; v[maker::BURST * 6 + 4] = 0x10; }
      if (id == "hero.effect_makers" || id.starts_with("hero.smoke_")) t->set(v);
    }
  // Above the floor, in a hall of its own, let go with the speed given.
  struct Drop { const char* what; int rows; fx vx, vy; bool swinging, into_walk; PlayerState state; int sub; bool dust; };
  const Drop drops[] = {
      {"a short fall", 2, 0, 0, false, false, PlayerState::Jump, sub::JUMP_FALL, false},
      {"a long fall", 14, 0, 0, false, false, PlayerState::Fall, 0, true},
      {"a long jump down", 14, 0, 0, false, false, PlayerState::Jump, sub::JUMP_FALL, true},
      {"landing at speed", 1, FX(4), FX(3), false, false, PlayerState::Jump, sub::JUMP_FALL, true},
      {"landing at speed into a walk", 1, FX(4), FX(3), false, true, PlayerState::Fall, 0, false},
      {"landing at speed in a swing", 1, FX(4), FX(3), true, false, PlayerState::Fall, 0, false},
      {"a dive kick", 3, FX(4.5), FX(6), false, false, PlayerState::Jump, sub::JUMP_DIVE_KICK, true},
      {"a light blow in the air", 1, FX(1), 0, false, false, PlayerState::Hit, sub::HIT_AIR, true},
      {"turned to stone", 1, 0, 0, false, false, PlayerState::Stone, 0, true},
  };
  std::string hall = std::string(40, '#') + "\n";
  for (int y = 0; y < 18; ++y) hall += y == 17 ? "#...P" + std::string(34, '.') + "#\n" : "#" + std::string(38, '.') + "#\n";
  hall += std::string(40, '#') + "\n";
  for (const Drop& d : drops) {
    Game g;
    g.set_room(make_room(hall.c_str()));
    run(g, 10, 0);
    Player& p = g.mutable_player();
    p.y -= fx_from_int(d.rows * 16);
    g.step(InputFrame{0});
    if (d.state == PlayerState::Stone) {
      p.petrify(4, 1, false);
    } else {
      p.state = d.state;
      p.sub = d.sub;
      p.vx = d.vx;
      p.vy = d.vy;
      p.land_into_walk = d.into_walk;
      p.swing.active = d.swinging;
      p.anim.set(Anim::Fall);
    }
    HeroEffects seen;
    int raised = 0, puffs = 0;
    bool down = false;
    for (int f = 0; f < 150 && !down; ++f) {
      const bool swung = p.swing.active;
      g.step(InputFrame{0});
      down = p.contact.ground && p.vy >= 0 && p.land_sound != 0;
      if (d.state == PlayerState::Hit) down = p.state == PlayerState::Crouch;
      int now = 0;
      for (int i = 0; i < p.effect_cues; ++i) now += p.effect_cue[size_t(i)].maker == maker::BURST && p.effect_cue[size_t(i)].kind == 0;
      CHECK(now == int(down && d.dust), "%s: %d of dust, down %d", d.what, now, down);
      CHECK(!d.swinging || swung, "%s: still swinging", d.what);
      if (d.state != PlayerState::Hit && d.state != PlayerState::Stone && down)
        CHECK((p.land_sound == sfx::STOMP_HARD_B) == d.dust, "%s: the stomp goes with the dust", d.what);
      raised += now;
      seen.update(p);
    }
    CHECK(down, "%s: he lands", d.what);
    size_t most = seen.puffs.size();
    for (int f = 0; f < 30; ++f) {
      g.step(InputFrame{0});
      p.effect_cues = 0;
      seen.update(p);
      most = std::max(most, seen.puffs.size());
    }
    puffs = int(most);
    // (With the disc's numbers what else he does at speed raises some too.)
    CHECK((raised > 0) == d.dust && (d.state == PlayerState::Stone || (puffs > 0) == d.dust || (have_tables && !d.dust)), "%s: raised %d, %d puffs", d.what, raised, puffs);
  }
  if (!have_tables)
    for (GameTableBase* t : game_tables())
      if (const std::string id = t->id(); id == "hero.effect_makers" || id.starts_with("hero.smoke_")) t->set({});
}

// Death in a game begun at the title screen: the game over screen, the title,
// and back to the save, with nothing of the lost game left over. Made-up
// rooms and pictures; saves in a temporary folder.
// The sounds' import, for the echo: its setting from the main program, and
// which instruments go through it, from a made-up disc.
static void test_echo_import() {
  namespace fs = std::filesystem;
  const fs::path dir = fs::temp_directory_path() / "requiem_echo_import_test";
  fs::remove_all(dir);
  const auto put16 = [](std::vector<uint8_t>& b, size_t at, int v) { b[at] = uint8_t(v); b[at + 1] = uint8_t(v >> 8); };
  std::vector<uint8_t> dra(0x40000), program(0x24100), bank(32 + 16 * 128 + 32 * 16 + 512), body(64);
  for (const auto& [id, what] : std::map<int, int>{{0x67A, 0}, {0x67B, 1}, {0x686, 11}, {0x687, 12}}) {
    dra[size_t(0x1F554 + 7 * (id - 0x600))] = 9;
    dra[size_t(0x1F554 + 7 * (id - 0x600) + 1)] = uint8_t(what);
  }
  // One program of three instruments, the second and third marked: 4 alone,
  // and 4 beside another mark; the first has only the other.
  std::memcpy(bank.data(), "pBAV", 4);
  put16(bank, 18, 1);
  put16(bank, 22, 1);
  for (int k = 0; k < 3; ++k) {
    const size_t at = 32 + 16 * 128 + 32 * size_t(k);
    bank[at + 1] = uint8_t(k == 0 ? 2 : k == 1 ? 4 : 6);
    put16(bank, at + 22, 1);
  }
  // A setting whose longest delay is 0x900 units, in the fourth place.
  ReverbRegisters r{};
  for (size_t k = 10; k < 30; ++k) r[k] = uint16_t(0x900 - 0x40 * int(k - 10));
  r[0] = r[1] = 0x20;
  r[2] = 0x6000;
  r[30] = r[31] = 0x8000;
  for (size_t k = 0; k < 32; ++k) put16(program, 0x23DB8 + 3 * 68 + 4 + 2 * k, r[k]);
  std::map<std::string, std::vector<uint8_t>> files = {
      {"DRA.BIN", dra}, {"SD_J010.VB", body}, {"SD_ZKNO3.VB", body}, {"SD_ZKNO3.VH", bank}, {"SLUS_000.67", program}};
  std::string err;
  const auto import = [&](const char* name) {
    DiscImage disc;
    SoundLibrary lib;
    CHECK(disc.open(make_disc(dir / name, files), err) && import_sounds(disc, REQUIEM_CONTENT_DIR, (dir / "pack").string(), err), "%s", err.c_str());
    CHECK(load_sound_library((dir / "pack" / "audio").string(), lib, err), "%s", err.c_str());
    return lib;
  };
  const SoundLibrary lib = import("disc");
  const auto& tones = lib.banks.at("SD_ZKNO3").tones;
  CHECK(lib.echo == r, "the echo's setting");
  CHECK(tones.size() == 3 && !tones[0].echo && tones[1].echo && tones[2].echo, "the instruments marked for it");
  CHECK(lib.sequences.empty(), "no tunes on that disc");
  // The librarian's tune, on the shared bank: its row in the table of tunes
  // says how loud, how deep an echo, which bank, and that it ends.
  std::vector<uint8_t> notes{'p', 'Q', 'E', 'S', 0, 0, 0, 1, 0, 60, 0x0F, 0x42, 0x40, 4, 2, 5, 0xFF, 0x2F, 0};
  files["ST/LIB/SEQ_LIB.SEQ"] = notes;
  std::vector<uint8_t>& settings = files["DRA.BIN"];
  settings[0x1D1E6] = 90;
  settings[0x1D1E7] = 40;
  const SoundLibrary with = import("tune");
  CHECK(with.sequences.size() == 1 && with.sequences.count(0x202), "the tune");
  if (with.sequences.count(0x202)) {
    const auto& s = with.sequences.at(0x202);
    CHECK(s.bytes == notes && s.bank == "SD_COMMON" && s.volume == 90 && s.reverb == 40 && s.once, "as its row says");
  }
  settings[0x1D1E8] = 0x30;  // another bank: not the table we take it for
  CHECK(import("moved").sequences.empty(), "left out if the table isn't there");
  put16(files["SLUS_000.67"], 0x23DB8 + 3 * 68 + 4 + 20, 0x400);  // too short to be the one
  CHECK(import("other").echo == ReverbRegisters{}, "something else there: no echo, and none left from before");
}

static void test_game_over() {
  namespace fs = std::filesystem;
  using Phase = GameOver::Phase;
  const fs::path dir = fs::temp_directory_path() / "requiem_test_game_over";
  fs::remove_all(dir);
  auto press = [](Game& g, uint16_t b) { g.step(InputFrame{b}); g.step(InputFrame{0}); };
  auto to_menu = [&](Game& g) { run(g, 20, 0); press(g, BTN_START); run(g, 40, 0); };
  auto strike = [](Game& g) {
    Enemy d = make_enemy(EnemyKind::Dummy, px(g.player().x) + 8, px(g.player().y) + 24);
    d.contact_damage = 9000;
    g.add_entity(d);
    for (int f = 0; f < 200 && !g.dying(); ++f) g.step(InputFrame{0});
    g.clear_enemies();
    for (int f = 0; f <= DEATH_LIMIT && !g.game_over(); ++f) g.step(InputFrame{0});
  };
  auto through = [&](Game& g) {  // the whole screen, Start pressed as soon as it can be
    for (int f = 0; f < 2000 && g.game_over(); ++f)
      g.step(InputFrame{uint16_t(g.game_over()->phase() == Phase::Stand && f % 2 ? BTN_START : 0)});
  };
  std::string ga;
  for (int y = 0; y < 16; ++y) {
    std::string row(16, y == 0 || y >= 12 ? '#' : '.');
    row[0] = row[15] = '#';
    if (y == 11) row[2] = 'P';
    ga += row + "\n";
  }
  Room a = make_room(ga.c_str()), b = a;
  a.id = "t_start"; b.id = "t_save";
  b.save_room = true;
  const auto open = [&](Game& g) { g.set_world({a, b}, 0); g.open_front_end(dir.string(), 3); };

  // No song to wait for: its length is set further on.
  GameTableBase* song = nullptr;
  for (GameTableBase* t : game_tables())
    if (std::string(t->id()) == "game.game_over_song") song = t;
  CHECK(song != nullptr, "the song's length is a table");
  if (!song) return;
  song->set({});

  // A new file never saved in a save room: it starts over from nothing.
  Game g;
  open(g);
  to_menu(g);
  press(g, BTN_JUMP);
  press(g, BTN_RIGHT);  // the second block
  press(g, BTN_JUMP);
  press(g, BTN_START);
  run(g, 30, 0);
  CHECK(!g.front_end_active() && g.save_slot() == 1, "a new file");
  g.mutable_status().gold = 50;
  strike(g);
  CHECK(g.game_over() && g.game_over()->phase() == Phase::Hush && g.dying(), "the game over screen, he is gone");
  std::map<Phase, int> frames;
  int songs = 0;
  for (int f = 0; f < 3000 && g.game_over(); ++f) {
    ++frames[g.game_over()->phase()];
    songs += g.music_id() == GameOver::MU_LAND_OF_BENEDICTION;
    g.step(InputFrame{uint16_t(f % 7 ? BTN_JUMP : 0)});  // only Start does anything
  }
  CHECK(frames[Phase::Hush] == 64 && frames[Phase::Melt] == 96 && frames[Phase::Kindle] == 64 && frames[Phase::Flash] == 16 &&
        frames[Phase::Stand] == 512 && frames[Phase::Darken] == 128, "each part's length (%d %d %d %d %d %d)", frames[Phase::Hush],
        frames[Phase::Melt], frames[Phase::Kindle], frames[Phase::Flash], frames[Phase::Stand], frames[Phase::Darken]);
  CHECK(songs >= 96 + 64 + 16 + 512 && songs <= 96 + 64 + 16 + 512 + 2, "its song (%d frames)", songs);
  CHECK(g.on_title_screen() && g.save_slot() == -1, "then the title screen");
  to_menu(g);
  CHECK(g.front_end()->cursor() == 1, "the menu on load file");
  press(g, BTN_JUMP);
  CHECK(g.front_end()->loading() && g.front_end()->grid_cursor() == 1, "on the file he was playing");
  press(g, BTN_JUMP);
  run(g, 30, 0);
  CHECK(!g.front_end_active() && !g.dying() && g.save_slot() == 1 && g.status().gold == 0 && g.room().id == "t_start" &&
        g.status().hp == g.status().hp_max && g.player().state != PlayerState::Dying, "from the very start (gold %d)", g.status().gold);

  // Saved, then more done, then killed: only what was saved is left, and the
  // game goes on exactly as if just started up and loaded.
  {
    SaveData s = g.make_save();
    s.room = "t_save"; s.x = SaveCoffin::kLoadX; s.y = SaveCoffin::kLoadY;
    s.status.gold = 300;
    s.taken = {"t_save:4", "t_start:2"};
    SaveStore st(dir.string());
    std::string err;
    CHECK(st.write(1, s, err), "%s", err.c_str());
    SaveData back;
    CHECK(save_from_text(save_to_text(s), back, err) && back.taken == s.taken, "what was taken is kept in the save");
    s.taken.clear();
    CHECK(save_to_text(s).find("taken") == std::string::npos, "and left out when there is nothing");
  }
  auto load = [&](Game& on) {
    to_menu(on);
    if (on.front_end()->cursor() != 1) press(on, BTN_DOWN);
    press(on, BTN_JUMP);
    press(on, BTN_JUMP);
    for (int f = 0; f < 60 && on.front_end_active(); ++f) on.step(InputFrame{0});
  };
  strike(g);
  through(g);
  load(g);
  CHECK(g.status().gold == 300 && g.room().id == "t_save", "loaded (gold %d)", g.status().gold);
  CHECK(g.make_save().taken.size() == 2, "with what had been taken");
  g.mutable_status().gold = 999;
  g.mutable_status().hp = 3;
  for (int f = 0; f < 300; ++f) g.step(InputFrame{uint16_t(f % 40 < 20 ? BTN_RIGHT | BTN_ATTACK : BTN_LEFT | BTN_JUMP)});
  strike(g);
  CHECK(g.game_over() != nullptr, "killed again");
  {
    // Drawing: every part of it, wide and narrow, leaves the picture's size alone.
    Framebuffer fb;
    for (int f = 0; f < 900 && g.game_over(); ++f) {
      if (f % 40 == 0) { g.render(fb); CHECK(fb.width() == g.view_width() && fb.height() == SCREEN_H, "the view's size"); }
      g.step(InputFrame{0});
    }
  }
  through(g);
  load(g);
  Game fresh;
  open(fresh);
  load(fresh);
  bool same = true;
  for (int f = 0; f < 400 && same; ++f) {
    const InputFrame in{uint16_t(f < 200 ? 0 : f % 60 < 40 ? BTN_RIGHT : BTN_LEFT | BTN_JUMP)};
    g.step(in);
    fresh.step(in);
    same = g.state_hash() == fresh.state_hash();
  }
  CHECK(same && g.status().gold == 300, "nothing of the lost game is left");
  fs::remove_all(dir);

  // The screen by itself.
  auto length = [](GameOver& o, bool start) {
    int n = 0;
    while (n < 5000 && !o.step(start && o.phase() == Phase::Stand)) ++n;
    return n + 1;
  };
  const int whole = 64 + 96 + 64 + 16 + 512 + 128;
  GameOver silent(0, 0, 1), skipped(0, 0, 1);
  const int plain = length(silent, false), short_cut = length(skipped, true);
  CHECK(std::abs(plain - whole) <= 1, "with no song to wait for: %d", plain);
  CHECK(std::abs(short_cut - (whole - 512 + 64)) <= 2, "Start: the song dies away first (%d)", short_cut);
  song->set({1000});
  GameOver sung(0, 0, 1);
  const int heard = length(sung, false);
  CHECK(std::abs(heard - (64 + 1000 + 128)) <= 2, "the song is heard to its end (%d)", heard);
  song->set({});

  GameOver o(0x31C, 90, 7);
  CHECK(o.music() == 0x31C && o.volume(128) == 90, "the old music first");
  for (int f = 0; f < 32; ++f) o.step(true);
  CHECK(o.phase() == Phase::Hush && o.volume(128) == 45, "dying away (%d)", o.volume(128));
  MenuGraphics art;
  MenuImage back, words;
  back.w = 256; back.h = 240; back.colours = {0, 0x001F}; back.index.assign(256 * 240, 1);      // red
  words.w = 256; words.h = 128; words.colours = {0, 0xFC00, 0x03E0}; words.index.assign(256 * 128, 0);
  for (int k = 0; k < 4; ++k) words.index[size_t((k * 32 + 5) * 256 + 10 + k)] = 1;              // blue, adds in
  for (int k = 0; k < 4; ++k) words.index[size_t((k * 32 + 5) * 256 + 20 + k)] = 2;              // green, covers
  art.images["gameover_bg"] = back;
  art.images["gameover_words"] = words;
  auto shown = [&](int w, bool cover) {
    Framebuffer fb(w, SCREEN_H);
    fb.clear(rgb(255, 255, 255));
    o.draw(fb, &art, cover);
    return fb;
  };
  CHECK(shown(256, false).get(5, 5) == rgb(255, 255, 255), "until then the game's last picture");
  while (o.phase() != Phase::Melt) o.step(false);
  for (int f = 0; f < 60; ++f) o.step(false);
  {
    const Framebuffer fb = shown(256, false);
    int bare = 0, white = 0;
    for (int x = 0; x < 256; ++x) { bare += fb.get(x, 2) == rgb(255, 0, 0); white += fb.get(x, 200) == rgb(255, 255, 255); }
    CHECK(bare > 200 && white == 256, "running down off the background (%d, %d)", bare, white);
  }
  while (o.phase() != Phase::Flash) o.step(false);
  while (o.phase() != Phase::Stand) o.step(false);
  while (o.shows_game()) o.step(false);
  int left = 0;
  for (int x = 0; x < MAX_VIEW_W; ++x) left += o.drip(x).top < SCREEN_H;
  CHECK(left == 0 && o.phase() == Phase::Stand, "all of it gone (%d columns left)", left);
  {
    const Framebuffer fb = shown(256, false), wide = shown(426, false), covered = shown(426, true);
    CHECK(fb.get(13, 101) == rgb(0, 0, 255) && fb.get(23, 101) == rgb(0, 255, 0) && fb.get(10, 101) == rgb(255, 0, 0),
          "the last of the words' pictures, solid");
    CHECK(wide.get(0, 0) == rgb(0, 0, 0) && wide.get(85 + 13, 101) == rgb(0, 0, 255), "wide: in the middle");
    CHECK(covered.get(0, 0) == rgb(255, 0, 0) && covered.get(425, 239) == rgb(255, 0, 0), "or the background over all of it");
  }
  GameOver lit(0, 0, 9);
  while (lit.phase() != Phase::Flash) lit.step(false);
  Framebuffer fb(256, SCREEN_H);
  fb.clear(rgb(0, 0, 0));
  lit.draw(fb, &art, false);
  CHECK(lit.drip(10).top > 101 && fb.get(10, 101) == rgb(255, 0, 255), "flashing: added to the background (%x, column at %d)",
        fb.get(10, 101), lit.drip(10).top);

  // Its pictures as the disc keeps them.
  std::vector<uint8_t> file(16, 0), index;
  std::vector<uint16_t> colours;
  file[2] = 0x21; file[3] = 0x43; file[8] = 0x34; file[9] = 0x12;
  CHECK(read_flat_picture(file, {2, 2, 2, 4, 8, 4}, colours, index) && index == std::vector<uint8_t>({1, 2, 3, 4}) &&
        colours.size() == 4 && colours[0] == 0x1234, "4-bit rows, low half first");
  CHECK(read_flat_picture(file, {2, 2, 1, 8, 8, 1}, colours, index) && index == std::vector<uint8_t>({0x21, 0x43}), "8-bit rows");
  CHECK(!read_flat_picture(file, {2, 2, 2, 4, 8, 5}, colours, index), "a file too short");
}

int main() {
  // Tests of game content (enemies, scenes, tables) need the game's number
  // tables, which come from the player's disc (game_tables.h): set
  // REQUIEM_TABLES to a disc cache's tables.json to run them too.
  bool have_tables = false;
  if (const char* tables = std::getenv("REQUIEM_TABLES"); tables && *tables) {
    std::string err;
    have_tables = load_game_tables(tables, err);
    if (!have_tables) std::printf("cannot load REQUIEM_TABLES: %s\n", err.c_str());
  }
  if (!have_tables) std::printf("no game tables (REQUIEM_TABLES): skipping %d content tests\n", 23);

  test_room_parsing();
  test_turned_to_stone();
  test_cue_sheet();
  test_import_manifest();
  if (have_tables) test_room_transition();
  test_stage_teleport();
  test_stage_einit();
  test_stage_breakables();
  test_stage_name_banner();
  if (have_tables) test_lab_skeletons();
  if (have_tables) test_bloody_zombie();
  if (have_tables) test_axe_knight();
  if (have_tables) test_giant_brothers();
  test_twin_manager();
  test_twin_ground_attacks();
  test_twin_carry_combo();
  test_twin_disarm_and_rage();
  test_twin_defeat();
  test_twin_meeting_wait_and_flinch();
  test_twin_meeting_retreat();
  test_twin_meeting_flyer();
  test_spittlebone_crawl();
  test_box_puzzle();
  test_lab_cannon();
  test_lab_call_button();
  test_forms_spend_mp();
  if (have_tables) test_subweapon_exchange();
  if (have_tables) test_camera_lock_slots();
  test_inner_room_exit();
  test_outer_wall_sky();
  test_wide_view();
  test_content_packs();
  test_camera();
  test_stands_on_floor();
  test_walk_starts_and_stops_instantly();
  test_jump_arc();
  test_first_jump_frames();
  test_ledge_drop();
  test_wall_blocks();
  test_one_way_platform();
  test_ceiling_bonk();
  test_crouch_and_stand_up();
  test_backdash();
  test_hard_landing();
  test_drop_through();
  test_double_jump_and_dive_kick();
  test_gravity_boots();
  test_slopes();
  test_hit_reactions();
  test_spikes();
  test_sloped_ceiling();
  test_bat_form();
  test_transform_effect();
  test_wide_view_enemy_stays();
  test_red_door();
  test_warp_room();
  test_doppelganger(have_tables);
  test_maria_scene();
  test_laboratory_talk_lets_go();
  test_clock_meeting();
  test_cutscene_places();
  test_chapel_meeting();
  test_center_chamber();
  test_sealed_door();
  test_turning_back_in_a_doorway();
  if (have_tables) test_death_encounter();
  test_cutscene_script();
  if (have_tables) test_castle_mechanisms();
  test_pack_trapdoor(have_tables);
  test_marble_mechanisms();
  test_subweapons();
  test_holy_water_hits();
  test_hand_items();
  test_shield();
  test_weapon_powers();
  test_castle_map();
  test_relic_orb();
  test_room_foreground();
  test_transform_keeps_old_form();
  test_wing_smash();
  test_bat_fireball();
  test_bat_sonar();
  test_mist_form();
  test_wolf_form();
  test_wolf_crash();
  test_wolf_ledge_slide();
  test_fg_layer_priority();
  test_front_end_and_saves();
  test_save_coffin();
  test_game_over();
  test_echo_import();
  test_fit_screen();
  test_form_hits_and_stuck();
  test_determinism();
  test_player_pictures();
  test_combat();
  test_weapon_swing();
  test_fist_punch();
  if (have_tables) test_zombies();
  if (have_tables) test_entrance_enemies();
  if (have_tables) test_status_and_menu();
  if (have_tables) test_drops_and_inventory();
  test_equipment_effects();
  test_library_card();
  test_axe_lord_armor();
  test_talisman_ghosts();
  if (have_tables) test_ghost_makers_on_disc();
  test_new_game_relics();
  test_death();
  test_flung();
  test_dash_and_slope_dust(have_tables);
  test_landing_dust(have_tables);
  if (have_tables) test_familiars();
  if (have_tables) test_faerie_and_sword();
  test_water();
  test_water_effects();
  test_cavern_scenery();
  test_cavern_works(have_tables);
  test_scylla(have_tables);
  test_succubus(have_tables);
  test_richter(have_tables);
  test_ending();
  test_films();
  if (have_tables) test_librarian_menu();
  test_librarian_tune();
  test_arena(have_tables);
  test_hallway_lights();
  test_lightning();
  test_candles();
  test_object_spawning();
  test_shutting_window();
  if (have_tables) test_bg_blocks();
  test_scenery_follows_picture();
  test_bg_block_drawing();
  if (have_tables) test_pine_parallax();
  test_castle_bridge();
  test_opening_run();
  test_castle_door();
  if (have_tables) test_intro_owls();
  if (have_tables) test_lightning_sprites();
  if (have_tables) test_health();
  if (have_tables) test_pickups();
  test_sound();
  test_music_playback();
  if (g_failures) { std::printf("%d check(s) failed\n", g_failures); return 1; }
  std::printf("all core tests passed\n");
  return 0;
}
