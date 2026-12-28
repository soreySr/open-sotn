// Checks of the living scenery, with made-up rooms, colours and numbers: the
// colour programs a stage brings and what they do to tiles and pictures, the
// Outer Wall's rain, its sky and the hum of its lift, the Castle Keep's
// programs, and the long sounds held while the game is paused.
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <tuple>
#include <vector>

#include "requiem/framebuffer.h"
#include "requiem/game.h"
#include "requiem/game_tables.h"
#include "requiem/import_stage_colours.h"
#include "requiem/sfx_ids.h"
#include "requiem/sound.h"
#include "requiem/stage_colours.h"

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

constexpr uint16_t kRed = 0x001F, kGreen = 0x03E0, kBlue = 0x7C00, kGrey = 0x4210;

// A made-up stage program: written word by word where a stage's would load.
struct Overlay {
  std::vector<uint8_t> bytes = std::vector<uint8_t>(0x400, 0);
  void u16(uint32_t at, int v) { bytes[at] = uint8_t(v), bytes[at + 1] = uint8_t(v >> 8); }
  void u32(uint32_t at, uint32_t v) { u16(at, int(v & 0xFFFF)), u16(at + 2, int(v >> 16)); }
  void words(uint32_t at, std::initializer_list<uint32_t> list) { for (uint32_t v : list) u32(at, v), at += 4; }
  Memory memory() const { return {&bytes, kStageBase}; }
};

// Five programs: 0 the stage's own colours (palette 5's second, as it is
// already, and object palette 0x200's), 1 the second colour of palette 5 red
// then green, two frames each, for a room; 2 nothing; 3 palette 5's third
// colour, one step nearer blue a frame; 4 palette 0x47 once.
static Overlay overlay() {
  Overlay o;
  const auto at = [](uint32_t offset) { return kStageBase + offset; };
  o.u32(24, at(0x40));
  o.words(0x40, {at(0x60), at(0x90), at(0xB0), at(0xC0), at(0xE0), at(0x100)});  // the sixth isn't one
  o.words(0x60, {5, 0x51, 1, at(0x200), 0x2001, 1, at(0x204), 0xFFFFFFFF});
  o.words(0x90, {2u << 16 | 0xC003, 0x51, 1, at(0x202), at(0x204), 0xFFFFFFFF});
  o.words(0xB0, {0});
  o.words(0xC0, {1u << 16 | 4, 0x52, 1, at(0x206), at(0x20C), 0xFFFFFFFF});
  o.words(0xE0, {1, 0x471, 2, at(0x204)});
  o.words(0x100, {0x80181234, 7, 7, 7});
  o.u16(0x200, kGrey), o.u16(0x202, kRed), o.u16(0x204, kGreen), o.u16(0x206, kBlue), o.u16(0x20C, 0);
  return o;
}

static PaletteTable table() {
  PaletteTable t;
  t.palettes[5] = {0, kGrey, 0x7800, kGrey};
  t.palettes[0x47] = {0, kGrey, kGrey};
  t.palettes[0x200] = {0, kGrey};
  return t;
}

static void test_reading() {
  const Overlay o = overlay();
  const auto p = read_stage_programs(o.memory());
  CHECK(p.size() == 4 && p.count(0) && p.count(1) && p.count(3) && p.count(4), "%zu programs", p.size());
  CHECK(p.at(1).kind == PaletteEffects::CYCLE && p.at(1).groups == 0xC000 && p.at(1).freq == 2 && p.at(1).frames.size() == 2,
        "its kind, groups and steps");
  CHECK(p.at(0).frames.size() == 2 && p.at(0).frames[1].offset == 0x2001, "runs");
  CHECK(p.at(4).frames.size() == 1 && p.at(4).frames[0].colours == (std::vector<uint16_t>{kGreen, kBlue}), "a copy has no end mark");
  CHECK(moving_palettes(p) == (std::set<int>{5, 0x47}), "the tiles' that move");
  Overlay none;
  CHECK(read_stage_programs(none.memory()).empty(), "a stage without a list");
  Overlay broken = overlay();
  broken.u32(0x60 + 8, 0x7FFFFFFF);
  CHECK(read_stage_programs(broken.memory()).empty(), "a count past the end");
}

static StageColourSet colour_set(const fs::path& dir, bool tiles = true) {
  const auto programs = read_stage_programs(overlay().memory());
  MovingTile t;
  t.id = 2, t.palette = 5;
  for (size_t k = 0; k < 256; ++k) t.index[k] = uint8_t(k % 3);
  fs::create_directories(dir);
  CHECK(write_stage_programs((dir / "p.colours.txt").string(), programs), "written");
  CHECK(write_moving_tiles((dir / "p.moving.tiles").string(), {t}), "written");
  StageColourSet s;
  std::string error;
  CHECK(load_stage_colours((dir / "p.colours.txt").string(), tiles ? (dir / "p.moving.tiles").string() : "", s, error), "%s", error.c_str());
  CHECK(s.programs.size() == programs.size() && s.programs[1].groups == 0xC000 && s.programs[1].kind == 3, "read back as they were");
  CHECK(!tiles || (s.tiles.size() == 1 && s.tiles[0].index == t.index && s.slot[2] == 0), "and the tile");
  return s;
}

static void test_running(const fs::path& dir) {
  const StageColourSet set = colour_set(dir);
  const PaletteTable base = table();
  StageColours c;
  c.enter_stage(&set);
  c.enter_room(-1);
  c.step(base);
  CHECK(!c.running() && !c.tile(2) && c.moves(2) && !c.moves(1), "still");
  c.enter_room(0);
  c.step(base);
  CHECK(!c.tile(2), "the stage's own colours change nothing in place");
  PaletteTable shown = base;
  c.apply(shown);
  CHECK(shown.palettes[0x200][1] == kGreen, "but do where they differ");
  c.enter_room(1);
  std::string seen;
  for (int k = 0; k < 8; ++k) {
    c.step(base);
    const uint32_t* px = c.tile(2);
    CHECK(px && px[0] == 0 && px[2] == console_argb(0x7800), "the other colours stay");
    if (px) seen += px[1] == console_argb(kRed) ? 'r' : px[1] == console_argb(kGreen) ? 'g' : '?';
  }
  CHECK(seen == "rrggrrgg", "%s", seen.c_str());
  c.enter_room(-1);
  const uint32_t version = c.version();
  for (int k = 0; k < 8; ++k) c.step(base);
  CHECK(!c.running() && c.version() == version && c.tile(2)[1] == console_argb(kGreen), "left as they last were");
  c.enter_room(0);
  c.step(base);
  CHECK(c.tile(2)[1] == console_argb(kGrey), "until the stage's own come back");
  // A glow: a step a frame, there and back.
  CHECK(c.start(3, false) && !c.start(9, false), "one it has, one it hasn't");
  c.step(base);
  CHECK(c.tile(2)[2] == console_argb(0x7C00), "one step");
  for (int k = 0; k < 5; ++k) c.step(base);
  CHECK(blue(c.tile(2)[2]) < 255, "and back");
  c.enter_room(1);
  CHECK(c.running(), "one of no room goes on");
  c.enter_stage(&set);
  c.step(base);
  CHECK(!c.running() && !c.tile(2), "another stage: as imported");
  const StageColourSet bare = colour_set(dir, false);
  c.enter_stage(&bare);
  c.enter_room(1);
  c.step(base);
  CHECK(!c.tile(2) && !c.moves(2), "no tiles kept");
  c.enter_stage(nullptr);
  c.enter_room(1);
  c.step(base);
  CHECK(!c.running(), "a stage without any");
}

// ---- in the game ----

static GameTableBase* game_table(const char* id) {
  for (GameTableBase* t : game_tables())
    if (std::string(t->id()) == id) return t;
  std::printf("no table %s\n", id);
  std::exit(1);
}

struct Placed { std::string name; int x, y, params; };

// A pack of one stage's rooms side by side, two screens each: a floor, and
// picture 2 (the moving one) all over the first room's wall.
static void write_pack(const fs::path& dir, const std::string& stage, const std::vector<std::vector<Placed>>& rooms, bool programs) {
  fs::remove_all(dir);
  fs::create_directories(dir / "pack" / "rooms");
  fs::create_directories(dir / "pack" / "art");
  fs::create_directories(dir / "pack" / "sprites");
  colour_set(dir / "pack" / "art");
  std::ofstream p(dir / "pack" / "pack.json");
  p << "{\"format\": 1, \"id\": \"t\", \"start\": \"" << stage << "_00\", \"sprite_sets\": \"sprites\", \"stages\": {\"" << stage
    << "\": {\"tiles\": \"art/t.tiles\"" << (programs ? ", \"colours\": \"art/p.colours.txt\", \"moving_tiles\": \"art/p.moving.tiles\"" : "")
    << "}}}";
  std::ofstream t(dir / "pack" / "art" / "t.tiles", std::ios::binary);
  const auto u32 = [&](uint32_t v) { for (int k = 0; k < 4; ++k) t.put(char(v >> (8 * k))); };
  t.write("RQTS", 4);
  u32(2);
  for (int k = 0; k < 256; ++k) u32(0xFF204060);
  for (int k = 0; k < 256; ++k) u32(k % 3 ? 0xFF848484 : 0);
  std::ofstream s(dir / "pack" / "sprites" / (stage + ".palettes"), std::ios::binary);
  const auto u16 = [&](int v) { s.put(char(v)).put(char(v >> 8)); };
  const PaletteTable colours = table();
  s.write("RQPL", 4);
  u16(int(colours.palettes.size())), u16(0);
  for (const auto& [n, c] : colours.palettes) {
    u16(n);
    for (uint16_t v : c) u16(v);
  }
  // A set of the stage's own makes its colours the stage's.
  std::ofstream i(dir / "pack" / "sprites" / (stage + "_ovl1.isprites"), std::ios::binary);
  i.write("RQIX\0\0\0\0", 8);
  for (size_t k = 0; k < rooms.size(); ++k) {
    std::ofstream r(dir / "pack" / "rooms" / (stage + "_0" + std::to_string(k) + ".json"));
    r << "{\"id\": \"" << stage << "_0" << k << "\", \"stage\": \"" << stage << "\", \"name\": \"r\", \"size\": [32, 16], \"spawn\": [4, 12], \"map\": ["
      << 10 + 2 * k << ", 10]" << (k == 0 ? ", \"colour_program\": 1" : "") << ", \"objects\": [";
    for (size_t n = 0; n < rooms[k].size(); ++n) {
      const Placed& o = rooms[k][n];
      r << (n ? ", " : "") << "{\"name\": \"" << o.name << "\", \"x\": " << o.x << ", \"y\": " << o.y << ", \"params\": " << o.params << ", \"slot\": " << n + 1
        << ", \"mode\": 0}";
    }
    r << "], \"codes\": [";
    for (int y = 0; y < 16; ++y) {
      r << (y ? ", \"" : "\"");
      for (int x = 0; x < 32; ++x) r << (y >= 13 ? "01" : "00");
      r << "\"";
    }
    r << "], \"fg\": {\"flags\": 0, \"rows\": [";
    for (int y = 0; y < 16; ++y) {
      r << (y ? ", \"" : "\"");
      for (int x = 0; x < 32; ++x) r << (y >= 13 ? "0001" : k == 0 ? "0002" : "0000");
      r << "\"";
    }
    r << "]}}";
  }
}

struct Play {
  Game g;
  Framebuffer fb{ORIGINAL_SCREEN_W, SCREEN_H};
  std::vector<int> heard;  // with their levels
  explicit Play(const fs::path& dir, CastleFlags flags = {}) {
    std::string error;
    g.set_view_width(ORIGINAL_SCREEN_W);
    CHECK(g.load_packs({dir.string()}, error) > 0, "%s", error.c_str());
    g.set_castle_flags(flags);
    enter(0);
  }
  void enter(int room) {
    const CastleFlags keep = g.castle_flags();
    g.enter_room(room);
    g.set_castle_flags(keep);
  }
  void run(int frames) {
    for (int k = 0; k < frames; ++k) {
      g.step(InputFrame{0});
      for (int s : g.take_sound_events_with_levels()) heard.push_back(s);
    }
  }
  // Walks right until he has come through into the next room.
  void walk_on() {
    const std::string from = g.room().id;
    for (int k = 0; k < 900 && (g.room().id == from || g.in_room_transition()); ++k) {
      g.step(InputFrame{BTN_RIGHT});
      for (int s : g.take_sound_events_with_levels()) heard.push_back(s);
    }
    CHECK(g.room().id != from, "he got nowhere from %s", from.c_str());
    run(20);
  }
  int count(int id) const { return int(std::count_if(heard.begin(), heard.end(), [id](int s) { return (s & 0xFFFF) == id; })); }
  uint32_t at(int x, int y) { g.render(fb); return fb.get(x, y); }
};

static void test_room_colours(const fs::path& dir) {
  write_pack(dir, "nz1", {{}, {}}, true);
  Play p(dir);
  CHECK(p.g.room().colour_program == 1, "the room says which (%d)", p.g.room().colour_program);
  std::map<uint32_t, int> seen;
  std::vector<uint64_t> states;
  for (int k = 0; k < 12; ++k) {
    p.run(1);
    ++seen[p.at(97, 40)];  // a tile's second pixel
    states.push_back(p.g.state_hash());
  }
  CHECK(seen.size() == 2 && seen.count(rgb(255, 0, 0)) && seen.count(rgb(0, 255, 0)), "red and green in turn (%zu)", seen.size());
  write_pack(dir, "nz1", {{}, {}}, false);
  Play still(dir);
  for (size_t k = 0; k < states.size(); ++k) {
    still.run(1);
    CHECK(still.at(97, 40) == rgb(0x84, 0x84, 0x84), "without them, as imported");
    CHECK(still.g.state_hash() == states[k], "and the same game, frame %zu", k);
  }
}

static void test_keep_programs(const fs::path& dir) {
  write_pack(dir, "top", {{}, {{"castle_warp_trigger", 100, 100, 0}, {"castle_warp_trigger", 140, 100, 0}}}, true);
  Play p(dir);
  CHECK(p.g.stage_colours().running(), "the first room's own");
  p.enter(1);
  p.run(2);
  PaletteTable t;
  p.g.stage_colours().apply(t);
  CHECK(t.palettes.count(0x47) && t.palettes[0x47][1] == kGreen && t.palettes[0x47][2] == kBlue, "the fourth has run");
  CHECK(p.g.stage_colours().running(), "and the first goes round");
}

static void test_rain(const fs::path& dir) {
  const std::vector<std::vector<Placed>> rooms = {{{"ow_sky", 60, 100, 0}, {"ow_weather", 80, 100, 0}, {"ow_weather", 120, 100, 0}, {"ow_sky", 90, 100, 0}},
                                                  {},
                                                  {{"ow_rain_ends", 300, 100, 0}, {"ow_rain_ends", 100, 100, 0}}};
  game_table("no1.sky_spans")->set({0, 0x7000, 0, 0x7000, 0, 0x7000, 0, 0x7000, 0, 0x7000, 0, 0x7000});
  std::vector<long long> looks(48, 0);
  for (int k = 0; k < 3; ++k) looks[size_t(k * 16)] = k == 0 ? 1 : 4, looks[size_t(k * 16 + 12)] = 10 + k, looks[size_t(k * 16 + 14)] = 200;
  game_table("no1.sky_looks")->set(looks);
  for (int weather = 0; weather < 3; ++weather) {
    write_pack(dir, "no1", rooms, true);
    CastleFlags f;
    f.no1_weather = weather;
    Play p(dir, f);
    p.g.set_castle_flags(f);
    p.g.jump_to_room(0);
    p.g.take_sound_events_with_levels();
    p.g.jump_to_room(0);
    p.run(30);
    CHECK(p.count(sfx::RAIN_LOOP) == (weather == 0), "weather %d: %d", weather, p.count(sfx::RAIN_LOOP));
    PaletteTable t;
    p.g.stage_colours().apply(t);
    CHECK(t.palettes.count(0x47) == size_t(weather != 0), "the weather's colours");
    CHECK(Mechanisms::sky_look(weather).r == 10 + weather, "what lies behind");
    p.heard.erase(std::remove(p.heard.begin(), p.heard.end(), int(Mixer::RELEASE_RAIN)), p.heard.end());
    p.walk_on();
    CHECK(p.count(Mixer::RELEASE_RAIN) == 0, "it goes on next door");
    p.walk_on();
    CHECK(p.count(Mixer::RELEASE_RAIN) == (weather == 0), "and stops here, once");
    p.g.jump_to_room(0);
    p.run(2);
    CHECK(p.count(sfx::RAIN_LOOP) == 2 * (weather == 0), "and is back");
    p.g.reset();
    p.run(1);
    CHECK(p.count(Mixer::RELEASE_RAIN) == 2 * (weather == 0), "a fresh start is quiet first");
  }
}

// The sky's colours: what lies behind it by the weather, and a picture of it
// whose palette the weather's program turns about.
static void test_sky(const fs::path& dir) {
  write_pack(dir, "no1", {{}, {{"ow_sky", 100, 100, 0}}}, true);
  std::ofstream(dir / "pack" / "art" / "p.colours.txt") << "anim 1 49155 2\nset 461 001f\nset 461 03e0\n";
  for (const auto& [name, w, h] : {std::tuple{"sky_glow", 4, 38}, {"sky_sea", 128, 48}}) {
    std::ofstream f(dir / "pack" / "sprites" / (std::string("no1_") + name + ".isprites"), std::ios::binary);
    const auto u16 = [&](int v) { f.put(char(v)).put(char(v >> 8)); };
    f.write("RQIX", 4);
    u16(2), u16(0), u16(0), u16(1), u16(0), u16(0), u16(w), u16(h), u16(0);
    for (int k = 0; k < w * h; ++k) f.put(1);
  }
  Play p(dir);
  p.g.jump_to_room(1);
  p.run(1);
  std::string seen;
  for (int k = 0; k < 8; ++k) {
    p.run(1);
    const uint32_t c = p.at(100, 0x90);
    seen += c == rgb(255, 0, 0) ? 'r' : c == rgb(0, 255, 0) ? 'g' : '?';
    CHECK(p.at(180, 60) == rgb(10, 0, 200), "behind it (%08x)", p.at(180, 60));
  }
  CHECK(seen.find('?') == std::string::npos && seen.find("rr") != std::string::npos && seen.find("gg") != std::string::npos, "%s", seen.c_str());
}

static void test_hum(const fs::path& dir) {
  write_pack(dir, "no1", {{{"ow_lift_lever", 300, 100, 0}}, {}}, true);
  for (int on = 0; on < 2; ++on) {
    CastleFlags f;
    f.no1_lift = on;
    Play p(dir, f);
    p.g.jump_to_room(1);
    p.g.set_castle_flags(f);
    p.run(2);
    p.heard.clear();
    p.g.jump_to_room(0);
    p.run(5);
    CHECK(p.count(sfx::ELEVATOR_GEARS_LOOP) == on, "%d", p.count(sfx::ELEVATOR_GEARS_LOOP));
    if (!on) continue;
    const auto level = [&] {
      int v = 0;
      for (int s : p.heard)
        if ((s & 0xFFFF) == Mixer::LOOP_LEVEL || (s & 0xFFFF) == sfx::ELEVATOR_GEARS_LOOP) v = s >> 16 & 0xFF;
      return v;
    };
    const auto wanted = [&] {
      const int across = std::abs(300 - fx_floor(p.g.player().x)) / 2, down = std::abs(116 - fx_floor(p.g.player().y));
      int far = 0;
      while ((far + 1) * (far + 1) <= across * across + down * down) ++far;
      return std::clamp(0xA0 - far, 0, 127);
    };
    const int first = level();
    CHECK(first == wanted() && first > 0, "%d, not %d", first, wanted());
    for (int k = 0; k < 40; ++k) {
      p.g.step(InputFrame{BTN_RIGHT});
      for (int s : p.g.take_sound_events_with_levels()) p.heard.push_back(s);
    }
    CHECK(level() == wanted() && level() >= first, "nearer, louder (%d, %d)", first, level());
    CHECK(p.count(sfx::ELEVATOR_GEARS_LOOP) == 1, "without starting over");
    p.walk_on();
    CHECK(p.count(Mixer::RELEASE_LOOP) == 0, "it stays as he goes through a door beside it");
    p.g.reset();
    p.run(1);
    CHECK(p.count(Mixer::RELEASE_LOOP) == 1, "a fresh start is quiet");
  }
}

// The two long sounds, held for the pause menu and started again.
static void test_pause() {
  SoundLibrary lib;
  SoundBank bank;
  SoundBank::Tone t;
  t.sample = 1, t.adsr1 = t.adsr2 = 0;
  bank.tones = {t};
  bank.program_volume[0] = 127;
  bank.samples = {std::vector<int16_t>(2000, 8000)};
  bank.loop_start = {0};
  lib.banks["SD_COMMON"] = bank;
  lib.effects[1] = {0, 0, 60, 100, 3, 0, 0};
  lib.effects[2] = {0, 0, 60, 64, 1, 0, 0};
  const auto loud = [](Mixer& m) {
    std::array<int16_t, 2 * 735> out{};
    m.mix(out.data(), 735);
    return std::pair{int(out[1468]), int(out[1469])};
  };
  Mixer m;
  CHECK(m.play(lib, 1, "no1"), "the rain");
  loud(m);
  const auto rain = loud(m);
  CHECK(rain.first > 0, "heard");
  m.play(lib, Mixer::HOLD_LOOPS, "no1");
  for (int k = 0; k < 600; ++k) loud(m);
  CHECK(loud(m).first == 0, "silent while paused (%d)", loud(m).first);
  m.play(lib, Mixer::RESUME_LOOPS, "no1");
  loud(m);
  CHECK(loud(m) == rain, "as before (%d, %d)", loud(m).first, rain.first);
  m.play(lib, Mixer::RELEASE_RAIN, "no1");
  for (int k = 0; k < 600; ++k) loud(m);
  m.play(lib, Mixer::HOLD_LOOPS, "no1");
  m.play(lib, Mixer::RESUME_LOOPS, "no1");
  loud(m);
  CHECK(loud(m).first == 0, "one that has ended stays so");
  // A level counts on top of the sound's own volume, and is kept.
  m.play(lib, 2, "no1", 127, 0);
  loud(m);
  const int full = loud(m).first;
  m.play(lib, Mixer::LOOP_LEVEL, "no1", 127, 0);
  CHECK(std::abs(loud(m).first - full) <= full / 32, "full is its own volume (%d, %d)", loud(m).first, full);
  m.play(lib, Mixer::LOOP_LEVEL, "no1", 64, -8);
  const auto side = loud(m);
  CHECK(side.first > full / 3 && side.first < full * 2 / 3 && side.second < side.first, "half, from the left (%d, %d)", side.first, side.second);
  m.play(lib, Mixer::HOLD_LOOPS, "no1");
  for (int k = 0; k < 600; ++k) loud(m);
  m.play(lib, Mixer::RESUME_LOOPS, "no1");
  loud(m);
  CHECK(loud(m) == side, "and so after a pause (%d, %d)", loud(m).first, loud(m).second);
}

int main() {
  const fs::path dir = fs::temp_directory_path() / "requiem_scenery_test";
  test_reading();
  test_running(dir / "set");
  test_room_colours(dir);
  test_keep_programs(dir);
  test_rain(dir);
  test_sky(dir);
  test_hum(dir);
  test_pause();
  fs::remove_all(dir);
  if (g_failures) { std::printf("%d check(s) failed\n", g_failures); return 1; }
  std::printf("all scenery tests passed\n");
  return 0;
}
