// The names areas show as he first comes in: every stage whose rooms place
// the name's object shows it, once, and has its letters taken from the disc.
// Rooms, letters and colours are made up; the importer's lists are the
// repository's own.
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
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

constexpr const char* kObject = "stage_name_popup";
constexpr int kLong = 1200;  // frames: more than the whole banner takes

static Json importer_list(const char* file) {
  std::ifstream f(fs::path(REQUIEM_CONTENT_DIR) / "importer" / file, std::ios::binary);
  std::stringstream text;
  text << f.rdbuf();
  Json j;
  std::string error;
  CHECK(f && parse_json(text.str(), j, error), "%s: %s", file, error.c_str());
  return j;
}

struct NamedStage { std::string stage, type; };
static std::vector<NamedStage> named_stages() {
  std::vector<NamedStage> found;
  const Json types = importer_list("object_types.json");
  for (const auto& [stage, list] : types["stages"].o)
    for (const auto& [type, name] : list.o)
      if (name.as_string() == kObject) found.push_back({stage, type});
  return found;
}

// A walled hall of the stage, two screens long, with or without the name's
// object (at its right end if `far`).
static Room hall(const std::string& stage, const std::string& number, bool name, bool far = false) {
  std::string text = "name hall\n---\n";
  for (int row = 0; row < 16; ++row) {
    std::string line(32, row < 2 || row > 12 ? '#' : '.');
    line.front() = line.back() = '#';
    if (row == 12) line[4] = 'P';
    text += line + "\n";
  }
  Room r;
  std::string error;
  CHECK(parse_room_text(text, r, error), "%s", error.c_str());
  r.id = stage + "_" + number;
  r.stage = stage;
  if (name) r.objects.push_back({kObject, far ? 480 : 128, 128, 0, 1, 0});
  return r;
}

// Plays a while; whether the name's banner was up at any time.
static bool shows(Game& g, int frames) {
  bool seen = false;
  for (int k = 0; k < frames; ++k) {
    g.step(InputFrame{0});
    seen |= g.stage_name().active();
  }
  return seen;
}

// Each stage: shown on the first way in, not on the next, nor after a save;
// cut short, it is shown again.
static void test_every_stage(const std::vector<NamedStage>& stages) {
  for (const NamedStage& s : stages) {
    const char* stage = s.stage.c_str();
    Game g;
    g.set_world({hall(s.stage, "90", true), hall(s.stage, "91", false), hall(s.stage, "92", true)}, 1);
    CHECK(!shows(g, 60), "%s: no name where no room asks for it", stage);
    g.jump_to_room(0);
    CHECK(shows(g, 60), "%s: its name on the first way in", stage);
    g.jump_to_room(1);
    CHECK(!g.stage_name().active(), "%s: it goes with its room", stage);
    g.jump_to_room(2);  // another way in
    CHECK(shows(g, kLong), "%s: left too soon, so shown again", stage);
    CHECK(!g.stage_name().active(), "%s: and over", stage);
    g.jump_to_room(0);
    CHECK(!shows(g, kLong), "%s: once only", stage);

    SaveData kept;
    std::string error;
    CHECK(save_from_text(save_to_text(g.make_save()), kept, error), "%s: %s", stage, error.c_str());
    Game later;
    later.set_world({hall(s.stage, "91", false), hall(s.stage, "90", true)}, 0);
    later.set_castle_flags(kept.castle);
    later.jump_to_room(1);
    CHECK(!shows(later, 60), "%s: nor in a saved game that has had it", stage);
  }
}

// One area's name leaves the others' to come.
static void test_apart(const std::vector<NamedStage>& stages) {
  std::vector<Room> rooms;
  for (const NamedStage& s : stages) rooms.push_back(hall(s.stage, "90", true));
  Game g;
  g.set_world(rooms, 0);
  for (size_t k = 0; k < stages.size(); ++k) {
    g.jump_to_room(int(k));
    CHECK(shows(g, kLong), "%s: its own, after the others'", stages[k].stage.c_str());
  }
}

// He walks up to it: the name waits until its object comes near.
static void test_far_end() {
  Game g;
  Room r = hall("lib", "90", true, true);
  g.set_view_width(ORIGINAL_SCREEN_W);
  g.set_world({r}, 0);
  CHECK(!shows(g, 60), "not yet");
  bool seen = false;
  for (int k = 0; k < 600 && !seen; ++k) g.step(InputFrame{BTN_RIGHT}), seen = g.stage_name().active();
  CHECK(seen, "shown as he comes near");
}

// The importer takes the letters of every one of them, from the graphics of
// a room its object stands in.
static void test_letters_imported(const std::vector<NamedStage>& stages) {
  const Json sprites = importer_list("sprites.json");
  for (const NamedStage& s : stages) {
    const Json& cfg = sprites["stages"][s.stage];
    const Json& halves = cfg["rects"]["stage_name"];
    CHECK(halves.a.size() == 2, "%s: its name's two halves (%zu)", s.stage.c_str(), halves.a.size());
    const Json& bank = cfg["rect_banks"]["stage_name"];
    CHECK(bank.is_number() || bank.as_string() == "object " + s.type, "%s: their bank (%s)", s.stage.c_str(), bank.as_string().c_str());
  }
}

struct Bytes {
  std::ofstream f;
  Bytes(const fs::path& p, const char* tag) : f(p, std::ios::binary) { f.write(tag, 4); }
  void u16(int v) { f.put(char(v)).put(char(v >> 8)); }
  void u32(uint32_t v) { u16(int(v & 0xFFFF)), u16(int(v >> 16)); }
};

// The library's letters are drawn: a made-up name, all red, over the box.
static void test_letters_drawn(const fs::path& dir) {
  fs::remove_all(dir);
  for (const char* d : {"rooms", "art", "sprites"}) fs::create_directories(dir / "pack" / d);
  std::ofstream(dir / "pack" / "pack.json")
      << R"({"format": 1, "id": "t", "start": "lib_00", "sprite_sets": "sprites", "stages": {"lib": {"tiles": "art/t.tiles"}}})";
  {
    Bytes t(dir / "pack" / "art" / "t.tiles", "RQTS");
    t.u32(1);
    for (int k = 0; k < 256; ++k) t.u32(0xFF000000);
  }
  {
    Bytes p(dir / "pack" / "sprites" / "lib.palettes", "RQPL");
    p.u16(2), p.u16(0);
    for (int n : {0x19D, 0x19F}) {
      p.u16(n);
      for (int c = 0; c < 16; ++c) p.u16(c ? 31 : 0);
    }
  }
  {
    Bytes b(dir / "pack" / "sprites" / "lib_stage_name.isprites", "RQIX");
    b.u16(3), b.u16(0), b.u16(0);
    for (int half = 0; half < 2; ++half) {
      b.u16(1), b.u16(0), b.u16(0), b.u16(116), b.u16(40), b.u16(0);
      for (int i = 0; i < 116 * 40; ++i) b.f.put(char(i % 116 % 16 < 8));
    }
  }
  {
    std::ofstream r(dir / "pack" / "rooms" / "lib_00.json");
    r << R"({"id": "lib_00", "stage": "lib", "name": "r", "size": [16, 16], "spawn": [4, 12], "map": [10, 10], "objects": [)"
      << R"({"name": "stage_name_popup", "x": 128, "y": 128, "params": 0, "slot": 1, "mode": 0}], "codes": [)";
    for (int y = 0; y < 16; ++y) {
      r << (y ? ", \"" : "\"");
      for (int x = 0; x < 16; ++x) r << (y > 12 ? "01" : "00");
      r << "\"";
    }
    r << "], \"fg\": {\"flags\": 0, \"rows\": [";
    for (int y = 0; y < 16; ++y) {
      r << (y ? ", \"" : "\"");
      for (int x = 0; x < 16; ++x) r << "0001";
      r << "\"";
    }
    r << "]}}";
  }
  Game g;
  Framebuffer fb{ORIGINAL_SCREEN_W, SCREEN_H};
  std::string error;
  g.set_view_width(ORIGINAL_SCREEN_W);
  CHECK(g.load_packs({dir.string()}, error) > 0, "%s", error.c_str());
  g.jump_to_room(0);
  int k = 0;
  while (k < kLong && g.stage_name().step != StageNameBanner::Hold) g.step(InputFrame{0}), ++k;
  CHECK(k < kLong, "the name comes up");
  if (k >= kLong) return;
  g.render(fb);
  const int y = StageNameBanner::kTextY + 20;
  int lit = 0, dark = 0;
  for (int half : {StageNameBanner::kLeft, StageNameBanner::kMiddle})
    for (int u = 0; u < 112; ++u) (red(fb.get(half + u, y)) > 200 ? (u % 16 < 8 ? lit : dark) : dark) += 1;
  CHECK(lit == 112 && dark == 112, "both halves' letters, and nothing between them (%d, %d)", lit, dark);
}

int main() {
  const std::vector<NamedStage> stages = named_stages();
  CHECK(stages.size() >= 13, "the stages with a name (%zu)", stages.size());
  test_every_stage(stages);
  test_apart(stages);
  test_far_end();
  test_letters_imported(stages);
  const fs::path dir = fs::temp_directory_path() / "requiem_area_name_tests";
  test_letters_drawn(dir);
  fs::remove_all(dir);
  if (!g_failures) std::printf("area names: all passed\n");
  return g_failures != 0;
}
