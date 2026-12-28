// Checks of the castle map as a whole: what is marked where, and that none of
// it is lost between sessions. The rooms and tables are made up for the test,
// but for the Northern Channel's, which are the repository's own.
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "requiem/framebuffer.h"
#include "requiem/game.h"
#include "requiem/game_tables.h"
#include "requiem/map_check.h"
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

static void run(Game& g, int frames, uint16_t held = 0) {
  for (int i = 0; i < frames; ++i) g.step(InputFrame{held});
}
static void press(Game& g, uint16_t button) { run(g, 1, button); run(g, 1); }

// A hall `wide` squares across, its ends walled or open.
static Room hall(const std::string& id, const std::string& stage, int x, int y, int wide, bool left_open, bool right_open) {
  std::string text = "name " + id + "\n---\n";
  for (int row = 0; row < 16; ++row) {
    std::string line(size_t(wide) * 16, row < 2 || row > 12 ? '#' : '.');
    if (row > 1 && row < 13) {
      if (!left_open) line.front() = '#';
      if (!right_open) line.back() = '#';
    }
    if (row == 12) line[6] = 'P';
    text += line + "\n";
  }
  Room r;
  std::string err;
  CHECK(parse_room_text(text, r, err), "%s", err.c_str());
  r.id = id;
  r.stage = stage;
  r.has_map = true;
  r.map_x = x;
  r.map_y = y;
  return r;
}

static fs::path scratch(const char* name) {
  const fs::path d = fs::temp_directory_path() / (std::string("requiem_map_tests_") + name);
  fs::remove_all(d);
  fs::create_directories(d);
  return d;
}

// Every stage the importer knows, two rooms each, and one hidden from the map.
static std::vector<Room> castle() {
  static const char* kStages[] = {"no3", "np3", "nz0", "no0", "cen", "no1", "lib", "nz1", "no4", "bo4", "bo3", "mar", "dre",
                                  "dai", "top", "bo5", "bo6", "chi", "cat", "bo7", "bo1", "wrp", "no2", "are", "bo0", "bo2"};
  std::vector<Room> rooms;
  int row = 2;
  for (const char* s : kStages) {
    rooms.push_back(hall(std::string(s) + "_90", s, 10, row, 3, false, true));
    rooms.push_back(hall(std::string(s) + "_91", s, 13, row, 2, true, false));
    rooms.back().save_room = true;
    row += 2;
  }
  Room trees = hall("no3_92", "no3", 2, 60, 2, false, false);
  trees.hide_on_map = true;
  rooms.push_back(trees);
  return rooms;
}

static void every_stage() {
  const fs::path dir = scratch("stages");
  Game g;
  g.set_world(castle(), 0);
  const MapCheck c = check_map(g, dir.string());
  for (const std::string& f : c.faults) CHECK(false, "%s", f.c_str());
  CHECK(c.rooms == 53 && c.hidden == 3 && c.squares == 25 * 5 && c.loads == 53,
        "all stages but the nightmare, and not the hidden room: %d rooms, %d hidden, %d squares, %d loads", c.rooms, c.hidden,
        c.squares, c.loads);
  fs::remove_all(dir);
}

static void northern_channel() {
  const fs::path dir = scratch("channel");
  Game g;
  std::string err;
  CHECK(g.load_packs({(fs::path(REQUIEM_CONTENT_DIR) / "packs").string()}, err) > 0, "%s", err.c_str());
  const MapCheck c = check_map(g, dir.string());
  for (const std::string& f : c.faults) CHECK(false, "%s", f.c_str());
  int squares = 0;
  std::set<std::pair<int, int>> all;
  for (int i = 0; i < g.room_count(); ++i) {
    const Room& r = g.world_room(i);
    if (r.stage != "nch") continue;
    for (int k = 0; k < r.width / 16 * (r.height / 16); ++k)
      all.insert({r.map_x + k % (r.width / 16), r.map_y + k / (r.width / 16)});
  }
  squares = int(all.size());
  CHECK(squares >= 60 && c.page_squares == squares, "every square of the channel: %d of %d", c.page_squares, squares);
  // And each of them shows on its page.
  std::vector<Room> world;
  for (int i = 0; i < g.room_count(); ++i) world.push_back(g.world_room(i));
  std::vector<uint8_t> pic;
  const StagePage at = build_stage_page(world, "nch", all, {}, pic);
  for (const auto& [x, y] : all)
    CHECK(pic[size_t((y + at.y) * 4 + 2) * 256 + size_t((x + at.x) * 4 + 2)] != 0, "square %d,%d is drawn", x, y);
  fs::remove_all(dir);
}

// Title screen to playing: a new file in the first block, or the save there.
static void start(Game& g, const fs::path& saves, bool load) {
  g.open_front_end(saves.string(), 7);
  run(g, 20);
  press(g, BTN_START);
  run(g, 40);
  if (load) press(g, BTN_DOWN);
  press(g, BTN_JUMP);
  press(g, BTN_JUMP);
  if (!load) press(g, BTN_START);
  run(g, 40);
  CHECK(!g.front_end_active() && g.save_slot() == 0, "in the game");
}

static void two_sessions() {
  const fs::path dir = scratch("sessions");
  std::string err;
  // The castle, and a stage with a page of its own reached from it.
  const auto open = [&](Game& g) {
    std::vector<Room> w{hall("no3_90", "no3", 10, 5, 3, false, true), hall("no3_91", "no3", 13, 5, 2, true, false)};
    w[1].save_room = true;
    g.set_world(w, 0);
  };
  int squares = 0;
  {
    Game g;
    open(g);
    start(g, dir, false);
    for (int f = 0; f < 900 && !g.castle_map().explored(14, 5); ++f) run(g, 1, BTN_RIGHT);
    squares = g.castle_map().squares;
    CHECK(squares == 5 && g.room().id == "no3_91", "walked through both rooms (%d squares, %s)", squares, g.room().id.c_str());
    // Saved at the coffin: pressing up in the middle of the save room.
    g.place_player(SaveCoffin::kLoadX, 167);
    bool saved = false;
    for (int f = 0; f < 900 && !saved; ++f) {
      run(g, 1, f % 40 == 20 ? BTN_UP : 0);
      SaveStore s(dir.string());
      s.scan();
      saved = s.get(0) && s.get(0)->map.squares == squares && s.get(0)->room == "no3_91";
    }
    CHECK(saved, "the coffin saves the map");
  }
  Game g;
  open(g);
  start(g, dir, true);
  CHECK(g.castle_map().squares == squares && g.status().rooms == squares, "a second session has it all (%d)", g.castle_map().squares);
  // The room browser and the restart key used to begin a fresh game without
  // saying so, and the next save then kept the empty map.
  g.jump_to_room(0);
  run(g, 5);
  CHECK(g.room().id == "no3_90" && g.castle_map().squares == squares, "jumping to a room keeps it (%d)", g.castle_map().squares);
  g.restart_room();
  run(g, 5);
  CHECK(g.castle_map().squares == squares && g.status().rooms == squares, "restarting the room too (%d)", g.castle_map().squares);
  CHECK(g.save_game(err), "%s", err.c_str());
  SaveStore after(dir.string());
  after.scan();
  CHECK(after.get(0) && after.get(0)->map.squares == squares, "and so does the save after");
  CHECK(after.get(0) && after.get(0)->name == "alucard", "under its name");
  fs::remove_all(dir);
}

// Up against an open edge with nothing beyond, only his own room is marked.
static void edges() {
  Game g;
  g.set_room(hall("no3_90", "no3", 10, 5, 1, true, true));
  run(g, 200, BTN_RIGHT);
  run(g, 300, BTN_LEFT);
  CHECK(g.castle_map().squares == 1 && g.castle_map().explored(10, 5), "%d squares", g.castle_map().squares);
}

static GameTableBase* table(const std::string& id) {
  for (GameTableBase* t : game_tables())
    if (id == t->id()) return t;
  return nullptr;
}

// Each of the 15 hidden ways, listed here under made-up squares: shown as
// soon as it is open, from either side, and again after saving and loading.
static void hidden_ways() {
  static constexpr int kWays[15] = {0x00, 0x20, 0x21, 0x3A, 0x50, 0x51, 0x81, 0x82, 0x94, 0xA1, 0xA2, 0xB2, 0xB3, 0xC4, 0xC6};
  const auto open = [](CastleFlags& f, int n) {
    switch (n) {
      case 0x00: f.cen_open = true; break;
      case 0x20: f.set(UpperFlag::OlroxWall); break;
      case 0x21: f.set(UpperFlag::OlroxCeiling); break;
      case 0x3A: f.jewel_open = true; break;
      case 0x50: f.set(UpperFlag::MineSwitch); break;
      case 0x51: f.set(UpperFlag::MineWall); break;
      case 0x81: f.lab_wall = true; break;
      case 0x82: f.lab_floor = true; break;
      case 0x94: f.set(UpperFlag::KeepStairs); break;
      case 0xA1: f.nz1_lower_wall = true; break;
      case 0xA2: f.nz1_upper_wall = true; break;
      case 0xB2: f.set(UpperFlag::ColosseumLift); break;
      case 0xB3: f.set(UpperFlag::ColosseumCeiling); break;
      case 0xC4: f.no4_floor = true; break;
      case 0xC6: f.no4_wall = true; break;
    }
  };
  GameTableBase* t = table("map.passages");
  CHECK(t, "the table is there");
  if (!t) return;
  std::vector<long long> rows;
  for (int k = 0; k < 15; ++k)
    for (int v : {3 * k + 2, 7, k % 4 + 1, kWays[k], 0xFF}) rows.push_back(v);
  CHECK(t->set(rows), "filled");
  CastleMapData d;
  d.blueprint.assign(0x8000, 0x22);  // all wall: only a gap can differ
  static constexpr int kOut[5][2] = {{0, 0}, {0, -1}, {-1, 0}, {0, 1}, {1, 0}};
  for (int y = 0; y < 256; ++y)
    for (int x = 0; x < 256; ++x)
      if (x % 4 && y % 4) d.set_pixel(x, y, 5);
  for (int k = 0; k < 15; ++k) {
    const int tx = 3 * k + 2, dx = kOut[k % 4 + 1][0], dy = kOut[k % 4 + 1][1];
    const size_t gap = size_t(7 * 4 + 2 + dy * 2) * 256 + size_t(tx * 4 + 2 + dx * 2);
    for (const bool beyond : {false, true}) {
      SaveData s, back;
      std::string err;
      s.map.explore(beyond ? tx + dx : tx, beyond ? 7 + dy : 7);
      std::vector<uint8_t> pic;
      s.map.build_picture(d, pic, open_passages(s.castle));
      CHECK(pic[gap] == 1, "way %02x: a wall while shut", unsigned(kWays[k]));
      open(s.castle, kWays[k]);
      s.map.build_picture(d, pic, open_passages(s.castle));
      CHECK(open_passages(s.castle).size() == 1 && pic[gap] == 5, "way %02x: a gap once open%s", unsigned(kWays[k]),
            beyond ? ", from beyond" : "");
      CHECK(save_from_text(save_to_text(s), back, err), "%s", err.c_str());
      std::vector<uint8_t> again;
      back.map.build_picture(d, again, open_passages(back.castle));
      CHECK(again == pic, "way %02x: the same after a load", unsigned(kWays[k]));
    }
  }
  t->set({});
}

// The Northern Channel on the castle's own map: its squares join the entrance's
// shaft (square 2, 42, its left wall), at every width of the screen, whether
// he is in the channel or back in the castle, and from a save made when the
// channel still had a page to itself (the file is the same).
static void joined_map() {
  const fs::path dir = scratch("joined");
  fs::create_directories(dir / "packs");
  {
    std::vector<char> file(4 + 4 + 0x8000 + 32 + 1024 + 32, 0x55);  // every square floor
    const char head[8] = {'R', 'Q', 'M', 'P', 1, 0, 0, 0};
    std::copy(head, head + 8, file.begin());
    std::ofstream(dir / "castle.rqmap", std::ios::binary).write(file.data(), std::streamsize(file.size()));
  }
  std::string err;
  for (const int view : {256, 320, 384, 426, 560}) {
    Game g;
    CHECK(g.load_packs({(fs::path(REQUIEM_CONTENT_DIR) / "packs").string()}, err) > 0, "%s", err.c_str());
    CHECK(g.load_castle_map((dir / "castle.rqmap").string(), err), "%s", err.c_str());
    g.set_view_width(view);
    SaveData s = g.make_save();
    s.opening_done = true;
    s.map.explore(2, 42);
    s.map.explore(3, 42);
    s.map.explore(60, 10);
    const auto open = [&](const char* room, int px) {
      for (int i = 0; i < g.room_count(); ++i)
        if (g.world_room(i).id == room) {
          s.room = room;
          s.x = px;
          s.y = 167;
        }
      CHECK(s.room == room, "%s is there", room);
      g.apply_save(s);
      run(g, 2);
      for (int f = 0; f < 200 && !g.map_screen().active(); ++f) press(g, BTN_SELECT);
      run(g, 10);
      CHECK(g.map_screen().step == MapScreen::Shown, "the map opens in %s at %d", room, view);
    };
    const auto pixel = [&](int x, int y, int dx = 2, int dy = 2) {
      return int(g.map_picture()[size_t(y * 4 + dy) * size_t(g.map_span().width()) +
                                 size_t((x - g.map_span().left) * 4 + dx)]);
    };
    // Before he has been there, the map is the original's.
    open("annex_hall", 60);
    CHECK(!g.map_span().wide() && g.map_picture().size() == 256 * 256 && g.map_at() == (view - 256) / 2, "the castle alone");
    // Everywhere in the channel.
    int squares = 0;
    for (int i = 0; i < g.room_count(); ++i) {
      const Room& r = g.world_room(i);
      if (r.stage != "nch") continue;
      for (int k = 0; k < r.width / 16 * (r.height / 16); ++k)
        squares += s.map.pages["nch"].insert({r.map_x + k % (r.width / 16), r.map_y + k / (r.width / 16)}).second;
    }
    for (const char* room : {"annex_hall", "nch_12", "nch_11", "nch_13"}) {
      open(room, 60);
      const MapSpan span = g.map_span();
      CHECK(span.left == -27 && span.right == 64, "27 squares wider: %d to %d", span.left, span.right);
      for (const auto& [x, y] : s.map.pages["nch"]) CHECK(pixel(x - 1, y) != 0, "%d,%d is drawn", x, y);
      CHECK(pixel(60, 10) == 5 && pixel(2, 42) == 5 && pixel(3, 42) == 5, "and the castle's squares with them");
      CHECK(pixel(1, 42, 4) == 1 && pixel(1, 42, 4, 1) == 14, "a gap in the wall where the red door leads in");
      CHECK(pixel(-27, 46) != 0 && pixel(-27, 46, 0) == 14, "the far end closed");
      CHECK(g.status().rooms == 3 + (g.room().id == std::string("annex_hall")), "the channel isn't counted: %d", g.status().rooms);
      // His own square is on the screen, the whole of it if that fits.
      const int his = g.map_at() + (g.room().map_x + (g.own_map() ? -1 : 0) - span.left) * 4;
      CHECK(his >= 0 && his + 4 < view, "%s: his square is on a screen %d wide (%d)", room, view, his);
      if (span.width() <= view) {
        CHECK(g.map_at() == (view - span.width()) / 2, "all of it, in the middle");
      } else {
        run(g, 200, BTN_LEFT);
        CHECK(g.map_at() == 0, "left slides to the channel's end (%d)", g.map_at());
        run(g, 200, BTN_RIGHT);
        CHECK(g.map_at() == view - span.width(), "right to the castle's (%d)", g.map_at());
      }
      Framebuffer fb(view, SCREEN_H);
      g.render(fb);
      press(g, BTN_SELECT);
      run(g, 10);
      CHECK(!g.map_screen().active(), "and shuts");
    }
    CHECK(squares == 60, "%d", squares);
    std::string text = save_to_text(g.make_save());
    SaveData back;
    CHECK(save_from_text(text, back, err) && back.map.pages["nch"].size() == 60, "kept in the save");
    // With the pack switched off its squares don't show but stay in the save,
    // so they are back when it is switched on again.
    Game off;
    fs::copy(fs::path(REQUIEM_CONTENT_DIR) / "packs" / "example-annex", dir / "packs" / "example-annex",
             fs::copy_options::recursive | fs::copy_options::overwrite_existing);
    CHECK(off.load_packs({(dir / "packs").string()}, err) == 1, "%s", err.c_str());
    CHECK(off.load_castle_map((dir / "castle.rqmap").string(), err), "%s", err.c_str());
    back.room = "annex_hall";
    off.apply_save(back);
    run(off, 2);
    for (int f = 0; f < 200 && !off.map_screen().active(); ++f) press(off, BTN_SELECT);
    CHECK(off.map_screen().active() && !off.map_span().wide(), "without the pack: the castle alone");
    CHECK(off.make_save().map.pages["nch"].size() == 60, "and nothing forgotten");
  }
  fs::remove_all(dir);
}

// The librarian's map: what it lists is partly seen, counts for nothing, is
// saved, and a save that only remembers the purchase gets it on loading.
static void bought_map() {
  GameTableBase* t = table("map.bought");
  CHECK(t, "the table is there");
  if (!t) return;
  std::vector<long long> list{4, 9, 2, 2, 0x81, 0x01, 0x00, 0x80, 30, 40, 1, 1, 0x02, 0xFF};
  list.resize(t->ints(), 0);
  CHECK(t->set(list), "filled");
  Game g;
  g.set_room(hall("lib_90", "lib", 4, 9, 1, false, false));
  run(g, 2);
  ShopDeal d;
  d.line.category = shop::DOCUMENT;
  d.line.id = 0;
  d.count = 1;
  g.take_shop_deal(d);
  const auto right = [](const CastleMap& m) {
    int n = 0;
    for (int y = 0; y < 64; ++y)
      for (int x = 0; x < 64; ++x) n += m.partly_seen(x, y);
    return n == 5 && m.partly_seen(4, 9) && m.partly_seen(11, 9) && m.partly_seen(12, 9) && m.partly_seen(19, 10) &&
           m.partly_seen(31, 40) && m.squares == 1;
  };
  CHECK(right(g.castle_map()), "bought: five squares partly seen, one explored");
  SaveData s = g.make_save(), back;
  std::string err;
  CHECK(save_from_text(save_to_text(s), back, err) && right(back.map), "kept in the save: %s", err.c_str());
  back.map = CastleMap{};
  back.map.explore(4, 9);
  Game later;
  later.set_room(hall("lib_90", "lib", 4, 9, 1, false, false));
  later.apply_save(back);
  CHECK(right(later.castle_map()), "an older save that has bought it shows it too");
  t->set({});
}

// The file: every pattern of squares comes back, and a wrong count is mended.
static void save_file() {
  SaveData s, back;
  std::string err;
  for (int y = 0; y < 64; ++y)
    for (int x = 0; x < 64; ++x) {
      if ((x * 7 + y * 13) % 5 < 2) s.map.explore(x, y);
      if ((x * 3 + y) % 4 == 0) s.map.set_partly_seen(x, y);
    }
  s.map.pages["nch"] = {{-26, 46}, {0, 42}, {2, 42}};
  CHECK(save_from_text(save_to_text(s), back, err) && back.map.bits == s.map.bits && back.map.squares == s.map.squares &&
            back.map.pages == s.map.pages, "%s", err.c_str());
  std::string text = save_to_text(s);
  const size_t at = text.find("map_squares ");
  text.replace(at, text.find('\n', at) - at, "map_squares 3");
  CHECK(save_from_text(text, back, err) && back.map.squares == s.map.squares, "counted afresh: %d", back.map.squares);
}

int main() {
  every_stage();
  northern_channel();
  joined_map();
  two_sessions();
  edges();
  hidden_ways();
  bought_map();
  save_file();
  if (g_failures) { std::printf("%d failures\n", g_failures); return 1; }
  std::printf("map tests OK\n");
  return 0;
}
