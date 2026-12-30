// Background blocks are numbered by each stage's own table. The engine's is
// the Castle Entrance's, so its trees may stand there and in no other stage
// of the game. Room, pictures and colours are made up; which stages place
// blocks is the importer's own list. The Long Library and the Clock Tower
// draw theirs by their own lists, which here hold made-up rows too.
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "requiem/framebuffer.h"
#include "requiem/game.h"
#include "requiem/game_tables.h"
#include "requiem/disc_image.h"
#include "requiem/import_gfx.h"
#include "requiem/importer.h"
#include "requiem/json.h"
#include "requiem/sprites.h"

#include "made_disc.h"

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

static Json importer_list(const char* file) {
  std::ifstream f(fs::path(REQUIEM_CONTENT_DIR) / "importer" / file, std::ios::binary);
  std::stringstream text;
  text << f.rdbuf();
  Json j;
  std::string error;
  CHECK(f && parse_json(text.str(), j, error), "%s: %s", file, error.c_str());
  return j;
}

// The stages whose rooms place the object "background_block".
static std::vector<std::string> stages_with_blocks() {
  const Json types = importer_list("object_types.json");
  std::vector<std::string> found;
  for (const auto& [stage, list] : types["stages"].o)
    for (const auto& [type, name] : list.o)
      if (name.as_string() == "background_block") found.push_back(stage);
  return found;
}

// The entrance's pictures: every one a green square, in every palette asked for.
static std::unique_ptr<StageSprites> entrance_pictures() {
  auto all = std::make_unique<StageSprites>();
  for (int palette : {0, 0x49, 0x68, 0x69}) {
    StageSprites::Set s;
    s.palette = palette;
    ObjectSprites::Part p;
    p.w = p.h = 32;
    p.pixels.assign(32 * 32, rgb(0, 255, 0));
    s.sprites.frames.assign(64, {p});
    all->sets.push_back(std::move(s));
  }
  return all;
}

// The stage's hall with a block of `kind` in it.
static Room hall(const std::string& stage, int kind) {
  std::string text = "name hall\n---\n";
  for (int row = 0; row < 16; ++row) {
    std::string line(16, row < 1 || row > 12 ? '#' : '.');
    line.front() = line.back() = '#';
    if (row == 12) line[4] = 'P';
    text += line + "\n";
  }
  Room r;
  std::string error;
  CHECK(parse_room_text(text, r, error), "%s", error.c_str());
  r.id = stage + "_00";
  r.stage = stage;
  r.objects.push_back({"background_block", 112, 100, kind});
  static Tileset clear;  // rooms with pictures of their own draw their blocks
  clear.pixels.assign(256, 0);
  r.tiles = &clear;
  r.fg.assign(size_t(r.width) * r.height, 0);
  return r;
}

static int dots(const Game& g, uint32_t colour) {
  Framebuffer fb;
  g.render(fb);
  int n = 0;
  for (int y = 0; y < fb.height(); ++y)
    for (int x = 0; x < fb.width(); ++x) n += (fb.get(x, y) & 0xFFFFFF) == (colour & 0xFFFFFF);
  return n;
}

// How many green dots the stage's hall shows with a block of `kind` in it.
// The pictures are the game's fallback, as the first room's stage's are for a
// stage with none of its own.
static int green_dots(const std::string& stage, int kind) {
  Game g;
  g.set_room(hall(stage, kind));
  g.set_stage_sprites(entrance_pictures());
  g.set_debug_overlay(false);
  for (int k = 0; k < 3; ++k) g.step(InputFrame{});
  return dots(g, rgb(0, 255, 0));
}

static void fill_table(const std::string& id, const std::vector<long long>& ints) {
  for (GameTableBase* t : game_tables())
    if (id == t->id()) {
      CHECK(t->set(ints), "%s takes %d numbers, not %d", id.c_str(), int(t->ints()), int(ints.size()));
      return;
    }
  CHECK(false, "no table %s", id.c_str());
}

// A stage's list with one row that matters: `kind` plays pictures 3 and 4 of
// the stage's set `set`, 4 frames each; every other row holds picture 1.
struct List { std::string stage; int rows, anim_bytes, set, kind, z; };
static void fill_list(const List& l) {
  constexpr uint32_t kAt = 0x80180900;  // where the animations are said to lie
  std::vector<long long> anims(size_t(l.anim_bytes), 0), rows;
  const std::vector<long long> still{0x40, 1, 0xFF, 0}, moving{4, 3, 4, 4, 0, 0};
  std::copy(still.begin(), still.end(), anims.begin());
  std::copy(moving.begin(), moving.end(), anims.begin() + 4);
  for (int r = 0; r < l.rows; ++r) {
    const uint32_t at = kAt + (r == l.kind ? 4u : 0u);
    for (const uint32_t v : {0x8000u | uint32_t(l.set), uint32_t(l.z), 0u, 0u, 0u, 0u, 0u, 0u, at & 0xFFFF, at >> 16}) rows.push_back(v);
  }
  fill_table(l.stage + ".bg_block_anims", anims);
  fill_table(l.stage + ".bg_blocks", rows);
}
static void empty_list(const List& l) {
  fill_table(l.stage + ".bg_block_anims", {});
  fill_table(l.stage + ".bg_blocks", {});
}

// The stage's own blocks: its list's picture, moving, where the room has it.
static void test_own_list(const List& l) {
  const fs::path dir = fs::temp_directory_path() / ("requiem-block-kinds-" + l.stage);
  fs::create_directories(dir);
  CHECK(write_index_set((dir / "speck.isprites").string(), {{}, {{0, 0, 1, 1, 0, {1}}}}), "a pack has pictures");
  const auto play = [&](Game& g, int kind) {
    g.set_room(hall(l.stage, kind));
    g.set_stage_sprites(entrance_pictures());  // never to be seen here
    std::string error;
    CHECK(g.load_sprite_sets(dir.string(), error) && g.sprite_bank(), "%s", error.c_str());
    if (!g.sprite_bank()) return;
    SpriteBank* bank = const_cast<SpriteBank*>(g.sprite_bank());
    // Pictures 1, 3 and 4: squares 8, 12 and 16 px wide, blue.
    auto& blue = bank->palettes.palettes[0x3F0];
    blue.fill(0);
    blue[1] = 0x7C00;
    bank->shared.palettes[0x3F0] = blue;
    SpriteSet set;
    set.frames.resize(8);
    for (const auto& [frame, side] : {std::pair{1, 8}, {3, 12}, {4, 16}}) {
      SpriteSet::Part p;
      p.w = p.h = side;
      p.palette = 0x3F0;
      p.index.assign(size_t(side * side), 1);
      set.frames[size_t(frame)].push_back(p);
    }
    bank->sets[l.stage + "_ovl" + std::to_string(l.set)] = set;
    g.set_debug_overlay(false);
    for (int k = 0; k < 3; ++k) g.step(InputFrame{});
  };
  const uint32_t blue = psx_rgb(0x7C00);
  fill_list(l);
  {
    Game g;
    play(g, l.kind);
    CHECK(g.unknown_objects().empty(), "%s: the block is known", l.stage.c_str());
    bool small = false, large = false, other = false;
    for (int k = 0; k < 16; ++k) {
      g.step(InputFrame{});
      const int n = dots(g, blue);
      small |= n == 12 * 12;
      large |= n == 16 * 16;
      other |= n != 12 * 12 && n != 16 * 16;
      CHECK(dots(g, rgb(0, 255, 0)) == 0, "%s: no entrance picture", l.stage.c_str());
    }
    CHECK(small && large && !other, "%s: pictures 3 and 4 in turn (%d %d %d)", l.stage.c_str(), small, large, other);
  }
  {
    Game g;
    play(g, l.kind + 1);
    CHECK(dots(g, blue) == 8 * 8, "%s: another row, another picture: %d", l.stage.c_str(), dots(g, blue));
  }
  {
    Game g;
    play(g, l.rows);
    CHECK(dots(g, blue) == 0 && g.unknown_objects().size() == 1, "%s: a kind past the list isn't guessed at", l.stage.c_str());
  }
  empty_list(l);
  {
    Game g;
    play(g, l.kind);
    CHECK(dots(g, blue) == 0 && g.unknown_objects().size() == 1, "%s: nothing without its list", l.stage.c_str());
  }
  std::error_code ec;
  fs::remove_all(dir, ec);
}

// The importer's side: each list's animations end where its rows start, as
// both lie on the disc, and the stage's set the rows name is cut.
static void test_importer_lists() {
  const Json tables = importer_list("game_tables.json");
  for (const char* stage : {"no1", "lib", "nz1"}) {
    const std::string id = stage;
    const Json& rows = tables["tables"][id + ".bg_blocks"];
    const Json& anims = tables["tables"][id + ".bg_block_anims"];
    CHECK(rows["file"].as_string() == anims["file"].as_string(), "%s: one file", stage);
    CHECK(rows["count"].as_int() % 10 == 0 && rows["count"].as_int() > 0, "%s: whole rows", stage);
    CHECK(anims["offset"].as_int() + anims["count"].as_int() == rows["offset"].as_int(), "%s: side by side", stage);
  }
  const Json sprites = importer_list("sprites.json");
  CHECK(sprites["stages"]["nz1"]["sets"].has("2"), "the Clock Tower's blocks' set");
  CHECK(sprites["stages"]["lib"]["sets"].has("1") && sprites["stages"]["lib"]["sets"].has("11"), "the library's");
}

// The library's list from a disc to the screen. The disc is made up, with the
// list lying as the real one's does: eight animations from 0x9F8 to 0xA28, then
// eight rows, each naming the address of its own. A list read from one
// animation too far on gives every spot the next one's picture and the last
// spot none, which is how the librarian's ladder came to stand in for his table.
static void test_library_list_from_a_disc() {
  constexpr size_t kAnims = 0x9F8, kRows = 0xA28;
  constexpr int kSet = 11, kPieces = 8;
  std::vector<uint8_t> program(0x1000, 0);
  size_t at = kAnims;
  for (int r = 0; r < kPieces; ++r) {
    // Pieces 3 and 4 move between two pictures, the rest hold one.
    const uint8_t a = uint8_t(2 * r + 1), b = uint8_t(a + 1);
    const bool moves = r == 3 || r == 4;
    const std::vector<uint8_t> anim = moves ? std::vector<uint8_t>{4, a, 4, b, 4, a, 4, b, 0, 0, 0, 0} : std::vector<uint8_t>{0x40, a, 0xFF, 0};
    const uint32_t address = 0x80180000u + uint32_t(at);
    const uint32_t row[10] = {0x8000u | kSet, 0x6C, 0, 0, 0, 0, 0, 0, address & 0xFFFF, address >> 16};
    for (size_t k = 0; k < 10; ++k) {
      program[kRows + size_t(r) * 20 + k * 2] = uint8_t(row[k]);
      program[kRows + size_t(r) * 20 + k * 2 + 1] = uint8_t(row[k] >> 8);
    }
    std::copy(anim.begin(), anim.end(), program.begin() + long(at));
    at += anim.size();
  }
  CHECK(at == kRows, "the animations end where the rows start");

  // Imported by the importer's own map, cut down to this list.
  const fs::path dir = fs::temp_directory_path() / "requiem-block-kinds-disc";
  fs::remove_all(dir);
  fs::create_directories(dir);
  const Json map = importer_list("game_tables.json");
  std::ofstream m(dir / "map.json");
  m << "{\"tables\": {";
  for (const char* id : {"lib.bg_blocks", "lib.bg_block_anims"}) {
    const Json& t = map["tables"][id];
    m << (id == std::string("lib.bg_blocks") ? "" : ", ") << '"' << id << "\": {\"file\": \"" << t["file"].as_string() << "\", \"offset\": "
      << t["offset"].as_int() << ", \"type\": \"" << t["type"].as_string() << "\", \"count\": " << t["count"].as_int() << "}";
  }
  m << "}}\n";
  m.close();
  DiscImage disc;
  std::string error;
  CHECK(disc.open(make_disc(dir / "disc", {{"ST/LIB/LIB.BIN", program}}), error), "%s", error.c_str());
  CHECK(import_tables(disc, (dir / "map.json").string(), (dir / "tables.json").string(), error), "%s", error.c_str());
  CHECK(load_game_tables((dir / "tables.json").string(), error), "%s", error.c_str());

  // Picture n: a blue square n + 3 px wide.
  const fs::path sprites = dir / "sprites";
  fs::create_directories(sprites);
  CHECK(write_index_set((sprites / "speck.isprites").string(), {{}, {{0, 0, 1, 1, 0, {1}}}}), "a pack has pictures");
  const uint32_t blue = psx_rgb(0x7C00);
  for (int r = 0; r < kPieces; ++r) {
    Game g;
    g.set_room(hall("lib", r));
    CHECK(g.load_sprite_sets(sprites.string(), error) && g.sprite_bank(), "%s", error.c_str());
    if (!g.sprite_bank()) return;
    SpriteBank* bank = const_cast<SpriteBank*>(g.sprite_bank());
    auto& colours = bank->palettes.palettes[0x3F0];
    colours.fill(0);
    colours[1] = 0x7C00;
    bank->shared.palettes[0x3F0] = colours;
    SpriteSet set;
    set.frames.resize(2 * kPieces + 1);
    for (int n = 1; n <= 2 * kPieces; ++n) {
      SpriteSet::Part p;
      p.w = p.h = n + 3;
      p.palette = 0x3F0;
      p.index.assign(size_t(p.w * p.h), 1);
      set.frames[size_t(n)].push_back(p);
    }
    bank->sets["lib_ovl" + std::to_string(kSet)] = set;
    g.set_debug_overlay(false);
    for (int k = 0; k < 3; ++k) g.step(InputFrame{});
    const int first = (2 * r + 4) * (2 * r + 4), second = (2 * r + 5) * (2 * r + 5);
    bool one = false, two = false, other = false;
    for (int k = 0; k < 16; ++k) {
      g.step(InputFrame{});
      const int n = dots(g, blue);
      one |= n == first;
      two |= n == second;
      other |= n != first && n != second;
    }
    CHECK(one && !other && two == (r == 3 || r == 4), "piece %d shows its own picture (%d %d %d)", r, one, two, other);
  }
  empty_list({"lib", kPieces, 48, kSet, 0, 0});
  std::error_code ec;
  fs::remove_all(dir, ec);
}

int main() {
  const std::vector<std::string> stages = stages_with_blocks();
  bool library = false, entrance = false;
  for (const std::string& stage : stages) {
    const bool own = stage == "no3" || stage == "np3";
    library |= stage == "lib";
    entrance |= stage == "no3";
    CHECK(has_own_block_kinds(stage) != own, "%s", stage.c_str());
    // The front trees (2 and 4), and a bush.
    for (int kind : {2, 4, 6}) {
      const int n = green_dots(stage, kind);
      if (own) CHECK(n > 500, "%s: the entrance's block %d is gone (%d dots)", stage.c_str(), kind, n);
      else CHECK(n == 0, "%s: the entrance's block %d is drawn here (%d dots)", stage.c_str(), kind, n);
    }
  }
  CHECK(library && entrance, "the list names both stages");
  // A mod's stage may use the entrance's kinds.
  CHECK(green_dots("mymod", 2) > 500, "a mod's stage");
  test_importer_lists();
  test_library_list_from_a_disc();
  test_own_list({"lib", 8, 48, 11, 2, 0x81});   // behind Alucard, in the librarian's set
  test_own_list({"nz1", 6, 24, 2, 3, 0x9F});    // in front of him
  std::printf(g_failures ? "%d failures\n" : "block kinds: all passed\n", g_failures);
  return g_failures ? 1 : 0;
}
