// "A passage opened at the castle entrance.": told once, in the message box,
// when he comes back into the Outer Wall with the Soul of Bat, and only where
// a pack has the Entrance's trapdoor wait for that relic. Rooms are made up.
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <unistd.h>
#include <vector>

#include "requiem/framebuffer.h"
#include "requiem/game.h"
#include "requiem/json.h"
#include "requiem/save.h"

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

constexpr const char* kWords = "A passage opened\nat the castle entrance.";
constexpr int kWhole = 8 + 257;  // frames: it opens, then stays

enum { Library, LibraryDoor, WallDoor, Wall, Tower, Named, WithRelic, Save, Marble, kRooms };

static Room room_of(const char* id, const char* stage, int map_x, bool corridor = false) {
  Room r;
  std::string err, text = "---\n";
  for (int y = 0; y < 16; ++y) {
    std::string row(16, y == 0 || y >= 12 ? '#' : '.');
    if (y == 11) row[8] = 'P';
    text += row + "\n";
  }
  CHECK(parse_room_text(text, r, err), "%s", err.c_str());
  r.id = id;
  r.stage = stage;
  r.has_map = true;
  r.map_x = map_x;
  r.map_y = 5;
  r.loading_room = corridor;
  return r;
}

// The Long Library with the relic in it, the corridor between, the Outer Wall.
static std::vector<Room> rooms() {
  std::vector<Room> w(kRooms);
  w[Library] = room_of("lib_00", "lib", 30);
  w[Library].objects.push_back({"relic_orb", 128, 170, 0});
  w[LibraryDoor] = room_of("lib_01", "lib", 31, true);
  w[WallDoor] = room_of("no1_01", "no1", 40, true);
  w[Wall] = room_of("no1_00", "no1", 41);
  w[Tower] = room_of("no1_02", "no1", 42);
  w[Named] = room_of("no1_03", "no1", 50);
  w[Named].objects.push_back({"stage_name_popup", 128, 128, 0, 1, 0});
  w[WithRelic] = room_of("no1_04", "no1", 52);
  w[WithRelic].objects.push_back({"relic_orb", 200, 170, 3});
  w[Save] = room_of("no1_05", "no1", 54);
  w[Save].save_room = true;
  w[Marble] = room_of("no0_00", "no0", 60);
  return w;
}

static fs::path g_dir;

// A game with a pack's word on the trapdoor ("" for none), then those rooms.
static void start(Game& g, const std::string& rule, int at) {
  fs::create_directories(g_dir / "p" / "rooms");
  std::ofstream(g_dir / "p" / "pack.json") << "{\"format\": 1, \"id\": \"p\"" << (rule.empty() ? "" : ", \"trapdoor_open\": " + rule) << "}";
  std::string grid;
  for (int y = 0; y < 16; ++y) grid += std::string(y ? ", " : "") + (y == 0 || y >= 12 ? "\"################\"" : y == 11 ? "\"#.......P......#\"" : "\"#..............#\"");
  std::ofstream(g_dir / "p" / "rooms" / "p_a.json") << R"({"format": 1, "id": "p_a", "stage": "p", "name": "a", "grid": [)" << grid << "]}";
  std::string err;
  CHECK(g.load_packs({g_dir.string()}, err) == 1, "%s", err.c_str());
  Game::StageData lib, wall;
  lib.teleports.push_back(StageTeleport{32, 5, 32, 5, "no1_01", 40, 160});
  wall.teleports.push_back(StageTeleport{39, 5, 39, 5, "lib_01", 216, 160});
  g.set_stage_data("lib", lib);
  g.set_stage_data("no1", wall);
  g.set_world(rooms(), at);
}
constexpr const char* kForBat = "\"soul_of_bat\"";

// How many of the next frames the words are up; nothing else ever is.
static int told(Game& g, int frames, uint16_t held = 0) {
  int up = 0;
  for (int k = 0; k < frames; ++k) {
    g.step(InputFrame{held});
    CHECK(g.message_text().empty() || g.message_text() == kWords, "\"%s\"", g.message_text().c_str());
    up += !g.message_text().empty();
  }
  return up;
}

// Walks until he is in that room; how long the words were up on the way.
static int walk(Game& g, uint16_t way, int to) {
  int up = 0;
  for (int k = 0; k < 1200 && g.room_index() != to; ++k) up += told(g, 1, way);
  CHECK(g.room_index() == to, "he walks to room %d (is in %d)", to, g.room_index());
  return up;
}

static void with_the_relic(Game& g, int at, const std::string& rule = kForBat) {
  start(g, rule, at);
  g.mutable_relics().obtain(0);
}

// The way he goes: he takes the relic, and walks out through the corridor.
static void test_from_the_library() {
  Game g;
  start(g, kForBat, Wall);
  CHECK(!told(g, 400), "nothing on the way there, without the relic");
  g.jump_to_room(Library);
  CHECK(!told(g, 400) && g.relics().has(0), "nor in the library as he takes it");
  CHECK(!walk(g, BTN_RIGHT, WallDoor), "nor in the corridor between");
  CHECK(!walk(g, BTN_RIGHT, Wall), "nor in the Outer Wall's end of it");
  CHECK(!g.castle_flags().has(UpperFlag::PassageTold), "not told yet");
  const int up = told(g, 400);
  CHECK(up >= kWhole - 1 && up <= kWhole, "in the Outer Wall, for about four seconds (%d)", up);
  CHECK(g.castle_flags().has(UpperFlag::PassageTold), "and it is remembered");
  CHECK(!walk(g, BTN_LEFT, Library) && !walk(g, BTN_RIGHT, Wall) && !told(g, 400), "once a game");

  SaveData kept;
  std::string err;
  CHECK(save_from_text(save_to_text(g.make_save()), kept, err), "%s", err.c_str());
  Game later;
  with_the_relic(later, Marble);
  later.set_castle_flags(kept.castle);
  later.jump_to_room(Wall);
  CHECK(!told(later, 400), "nor after a save and a load");
}

// Another way round, and a save made before there was such a message.
static void test_other_ways() {
  Game g;
  with_the_relic(g, Marble);
  CHECK(!told(g, 400), "not in another area");
  g.jump_to_room(Wall);
  CHECK(told(g, 400) > 200, "the next time he is in the Outer Wall, wherever from");

  SaveData old;
  std::string err;
  Game h;
  with_the_relic(h, Marble);
  std::string text = save_to_text(h.make_save());
  CHECK(text.find("\nupper ") == std::string::npos, "a save with nothing about it");
  CHECK(save_from_text(text, old, err) && old.relics.has(0) && !old.castle.has(UpperFlag::PassageTold), "an older save reads: %s", err.c_str());
  CHECK(save_from_text("requiem_save 1\nupper " + std::to_string((1ull << int(UpperFlag::PassageTold)) - 1) + "\n", old, err) &&
            !old.castle.has(UpperFlag::PassageTold) && old.castle.has(UpperFlag::LibraryName),
        "and one with every flag there was: %s", err.c_str());
}

// Never where it wouldn't be true, or no news.
static void test_only_where_true() {
  for (const char* rule : {"", "false", "true"}) {
    Game g;
    with_the_relic(g, Wall, rule);
    CHECK(!told(g, 400), "trapdoor_open %s: not told", *rule ? rule : "not given");
  }
  Game g;
  start(g, kForBat, Wall);
  for (int relic = 1; relic < 8; ++relic) g.mutable_relics().obtain(relic);
  CHECK(!told(g, 400), "other relics don't open it");
  g.mutable_relics().obtain(0);
  g.mutable_relics().soul_of_bat = false;  // switched off in the menu: still his, and still open
  CHECK(told(g, 400) > 200, "switched off, it is open all the same");

  // The game's own pack is the one that has it so.
  std::ifstream f(fs::path(REQUIEM_CONTENT_DIR) / "packs" / "northern-channel" / "pack.json", std::ios::binary);
  std::stringstream text;
  text << f.rdbuf();
  Json j;
  std::string err;
  CHECK(f && parse_json(text.str(), j, err) && j["trapdoor_open"].as_string() == "soul_of_bat", "the Northern Channel's rule %s", err.c_str());
}

// What shares that part of the picture goes first.
static void test_waits_its_turn() {
  {
    Game g;
    with_the_relic(g, Named);
    int both = 0, name = 0, words = 0;
    for (int k = 0; k < 1500; ++k) {
      g.step(InputFrame{});
      const bool n = g.stage_name().active(), w = !g.message_text().empty();
      both += n && w;
      name += n;
      words += w;
      CHECK(!w || g.castle_flags().no1_name, "frame %d: before the area's name", k);
    }
    CHECK(name > 100 && !both && words > 200, "after the area's name (%d frames), not over it (%d), whole (%d)", name, both, words);
  }
  {
    Game g;
    with_the_relic(g, WithRelic);
    CHECK(told(g, 40) > 30, "it is up");
    g.place_player(200, 170);  // a relic taken now: its words take the place
    told(g, 3);
    CHECK(g.relics().has(3) && told(g, 100) == 0, "it makes way for a relic's");
    const int up = told(g, 400);
    CHECK(up >= kWhole - 1, "and is told whole after them (%d)", up);
  }
  {
    Game g;
    with_the_relic(g, Save);
    CHECK(!told(g, 300), "not over a save room's coffin");
    g.jump_to_room(Wall);
    CHECK(told(g, 400) > 200, "but outside it");
  }
}

// It isn't lost to a room left early, nor to a game broken off.
static void test_cut_short() {
  Game g;
  with_the_relic(g, Wall);
  CHECK(told(g, 100) > 90, "it is up");
  SaveData half;
  std::string err;
  CHECK(save_from_text(save_to_text(g.make_save()), half, err) && !half.castle.has(UpperFlag::PassageTold), "half read is not told");
  const int going = walk(g, BTN_RIGHT, Tower), rest = told(g, 400);
  CHECK(going > 0 && rest > 0 && g.castle_flags().has(UpperFlag::PassageTold), "it goes on in the next room (%d, %d)", going, rest);
  CHECK(!told(g, 300), "and not anew");
  Game h;
  with_the_relic(h, Wall);
  told(h, 100);
  h.set_world(rooms(), Marble);  // a new game
  h.set_relics(Relics{});
  CHECK(!told(h, 60), "gone with its game");
}

// The box: on every width of picture in the middle, black, with both lines in it.
static void test_drawn(const char* out) {
  for (const int w : {ORIGINAL_SCREEN_W, 342, 426, 520}) {
    Game g;
    g.set_view_width(w);
    with_the_relic(g, Wall);
    told(g, 60);
    Framebuffer fb(w, SCREEN_H);
    g.render(fb);
    const int mid = w / 2;
    int light[2] = {0, 0}, edge = 0;
    for (int y = 162; y < 190; ++y)
      for (int x = mid - 90; x < mid + 90; ++x) {
        const uint32_t c = fb.get(x, y);
        const bool dark = !red(c) && !green(c) && !blue(c);
        if (x < mid - 87 || x >= mid + 87 || y < 165 || y >= 187) edge += !dark;
        else if (!dark) ++light[y >= 176];
      }
    CHECK(!edge, "%d wide: the letters keep inside the box (%d px)", w, edge);
    CHECK(light[0] > 100 && light[1] > 100, "%d wide: two lines (%d, %d px)", w, light[0], light[1]);
    if (out && w == 342) {
      std::ofstream f(out, std::ios::binary);
      f << "P6\n" << w << " " << SCREEN_H << "\n255\n";
      for (int y = 0; y < SCREEN_H; ++y)
        for (int x = 0; x < w; ++x) f.put(char(red(fb.get(x, y)))).put(char(green(fb.get(x, y)))).put(char(blue(fb.get(x, y))));
    }
  }
}

int main(int argc, char** argv) {
  g_dir = fs::temp_directory_path() / ("requiem_passage_told_" + std::to_string(getpid()));
  test_from_the_library();
  test_other_ways();
  test_only_where_true();
  test_waits_its_turn();
  test_cut_short();
  test_drawn(argc > 1 ? argv[1] : nullptr);
  fs::remove_all(g_dir);
  if (g_failures) { std::printf("%d passage checks failed\n", g_failures); return 1; }
  std::puts("passage checks passed");
  return 0;
}
