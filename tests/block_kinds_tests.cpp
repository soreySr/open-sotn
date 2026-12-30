// Background blocks are numbered by each stage's own table. The engine's is
// the Castle Entrance's, so its trees may stand there and in no other stage
// of the game. Room, pictures and colours are made up; which stages place
// blocks is the importer's own list.
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "requiem/framebuffer.h"
#include "requiem/game.h"
#include "requiem/json.h"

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

// The stages whose rooms place the object "background_block".
static std::vector<std::string> stages_with_blocks() {
  std::ifstream f(fs::path(REQUIEM_CONTENT_DIR) / "importer" / "object_types.json", std::ios::binary);
  std::stringstream text;
  text << f.rdbuf();
  Json types;
  std::string error;
  CHECK(f && parse_json(text.str(), types, error), "%s", error.c_str());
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

// How many green dots the stage's hall shows with a block of `kind` in it.
// The pictures are the game's fallback, as the first room's stage's are for a
// stage with none of its own.
static int green_dots(const std::string& stage, int kind) {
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
  Tileset clear;  // rooms with pictures of their own draw their blocks
  clear.pixels.assign(256, 0);
  r.tiles = &clear;
  r.fg.assign(size_t(r.width) * r.height, 0);
  Game g;
  g.set_room(r);
  g.set_stage_sprites(entrance_pictures());
  g.set_debug_overlay(false);
  for (int k = 0; k < 3; ++k) g.step(InputFrame{});
  Framebuffer fb;
  g.render(fb);
  int n = 0;
  for (int y = 0; y < fb.height(); ++y)
    for (int x = 0; x < fb.width(); ++x) n += (fb.get(x, y) & 0xFFFFFF) == (rgb(0, 255, 0) & 0xFFFFFF);
  return n;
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
  std::printf(g_failures ? "%d failures\n" : "block kinds: all passed\n", g_failures);
  return g_failures ? 1 : 0;
}
