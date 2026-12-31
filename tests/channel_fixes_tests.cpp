// The owner's list of Dec 30 2026: enemies' names as they are shown, a sound
// that went on for ever, the spout's jet heard, the shaft's roof, and a room
// given another's objects. Sounds and packs here are made up, but for the
// Northern Channel's own.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "requiem/enemy.h"
#include "requiem/game.h"
#include "requiem/sfx_ids.h"
#include "requiem/sound.h"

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

static const Room* room_called(const Game& g, const std::string& id, int* index = nullptr) {
  for (int i = 0; i < g.room_count(); ++i)
    if (g.world_room(i).id == id) {
      if (index) *index = i;
      return &g.world_room(i);
    }
  return nullptr;
}

static int loudest(Mixer& m, int frames) {
  std::vector<int16_t> out(size_t(frames) * 2);
  m.mix(out.data(), frames);
  int top = 0;
  for (int16_t v : out) top = std::max(top, std::abs(int(v)));
  return top;
}

static void test_names(const Game& g) {
  int seen = 0;
  for (const auto& [id, def] : g.enemy_defs()) {
    if (def.title.empty()) continue;
    ++seen;
    CHECK(def.title.find('_') == std::string::npos && !(def.title[0] >= 'a' && def.title[0] <= 'z'), "%s is shown as \"%s\"", id.c_str(), def.title.c_str());
  }
  CHECK(seen > 50, "(%d names)", seen);
  const auto title = [&](const char* id) { const auto it = g.enemy_defs().find(id); return it == g.enemy_defs().end() ? std::string() : it->second.title; };
  CHECK(title("silt_leech") == "Silt Leech" && title("sluice_wraith") == "Sluice Wraith" && title("gargoyle_spout") == "Gargoyle Spout", "the channel's three");
}

// A script whose first note is a looping sample and whose last is a short
// one: as on the console, each note ends the one before it on its channels.
static void test_script_ends() {
  SoundLibrary lib;
  SoundBank bank;
  for (int k = 0; k < 2; ++k) {
    SoundBank::Tone t;
    t.program = k + 1;
    t.sample = k + 1;
    t.adsr1 = t.adsr2 = 0;
    bank.tones.push_back(t);
  }
  bank.samples = {std::vector<int16_t>(400, 8000), std::vector<int16_t>(400, 8000)};
  bank.loop_start = {0, -1};
  lib.banks["SD_COMMON"] = bank;
  SoundLibrary::Effect scrape;
  scrape.bank = 9;
  scrape.program = 0;
  lib.effects[sfx::RAPID_SCRAPE_3X] = scrape;
  lib.scripts[1] = {{0, 1, 60, 0, 127, 2}, {0, 1, 60, 0, 127, 2}, {0, 2, 60, 0, 127, 2}};
  Mixer m;
  for (int k = 0; k < 12; ++k) {  // under water, then out of it
    CHECK(m.play(lib, sfx::RAPID_SCRAPE_3X, "nch"), "it plays");
    CHECK(loudest(m, 7350) > 0, "and is heard");
  }
  m.play(lib, sfx::RAPID_SCRAPE_3X, "nch");
  loudest(m, 735);
  m.play(lib, Mixer::HUSH_WATER, "nch");
  loudest(m, 2205);
  CHECK(loudest(m, 7350) == 0, "out of the water, the rest of it isn't heard");
  m.play(lib, sfx::RAPID_SCRAPE_3X, "nch");
  loudest(m, 44100);
  CHECK(loudest(m, 44100) == 0 && m.voices() == 0, "nothing goes on once it is over (%d voices)", m.voices());
}

// In the flooded passage, then out of it: told to stop, once.
static void test_water_let_go(Game& g) {
  int in = -1, out = -1;
  CHECK(room_called(g, "nch_06", &in) && room_called(g, "nch_12", &out), "the rooms");
  if (in < 0 || out < 0) return;
  g.enter_room(in);
  g.mutable_player().x = fx_from_int(20 * 16);
  g.mutable_player().y = fx_from_int(100);
  int hurt = 0, hushed = 0;
  const auto run = [&](int n) {
    hurt = hushed = 0;
    for (int k = 0; k < n; ++k) {
      g.step({});
      for (int e : g.take_sound_events()) hurt += e == sfx::RAPID_SCRAPE_3X, hushed += e == Mixer::HUSH_WATER;
    }
  };
  run(30);
  CHECK(hurt > 0 && !hushed, "it hurts (%d, %d)", hurt, hushed);
  g.enter_room(out);
  run(60);
  CHECK(!hurt && hushed == 1, "and its sounds stop as he leaves (%d, %d)", hurt, hushed);
}

// Standing on the bottom counts as much as swimming; a tile of water, or dry stone, doesn't hurt.
static void test_on_the_bottom(Game& g) {
  int in = -1;
  const Room* r = room_called(g, "nch_02", &in);
  CHECK(r != nullptr, "the aqueduct");
  if (!r) return;
  const auto code = [&](int x, int y) { return r->codes[size_t(y * r->width + x)]; };
  constexpr int kWater = 0xED, kStone = 3;
  int wet = 0, dry = 0;
  for (int x = 2; x < r->width - 2 && (wet < 3 || dry < 3); x += 3)
    for (int y = 4; y < r->height - 1; ++y) {
      if (code(x, y + 1) != kStone || code(x, y) == kStone || code(x - 1, y) != code(x, y) || code(x + 1, y) != code(x, y)) continue;
      int deep = 0;
      while (code(x, y - deep) == kWater) ++deep;
      if (deep == 1 || (deep ? wet : dry) >= 3) continue;
      g.enter_room(in);
      g.mutable_player().x = fx_from_int(x * 16 + 8);
      g.mutable_player().y = fx_from_int((y + 1) * 16 - 25);
      g.status_mut().hp = 70;
      int scrapes = 0;
      for (int k = 0; k < 60; ++k) {
        g.step({});
        for (int e : g.take_sound_events()) scrapes += e == sfx::RAPID_SCRAPE_3X;
      }
      ++(deep ? wet : dry);
      if (deep) {
        CHECK(scrapes >= 5 && g.player().water_depth == deep * 16, "%d tiles at (%d, %d): hurt %d times, %d px deep", deep, x, y, scrapes, g.player().water_depth);
      } else {
        CHECK(!scrapes && !g.player().water_depth, "dry at (%d, %d): hurt %d times", x, y, scrapes);
      }
      break;
    }
  CHECK(wet && dry, "places of both kinds (%d, %d)", wet, dry);
}

// A silt leech darts through the water after him without a sound of its own.
static void test_leech_is_silent(Game& g) {
  int in = -1;
  const Room* r = room_called(g, "nch_06", &in);
  CHECK(r != nullptr, "the flooded passage");
  if (!r) return;
  const auto leech = std::find_if(r->enemies.begin(), r->enemies.end(), [](const Room::EnemySpawn& e) { return e.kind == "silt_leech"; });
  CHECK(leech != r->enemies.end(), "a leech");
  if (leech == r->enemies.end()) return;
  g.enter_room(in);
  int bubbles = 0, darts = 0;
  for (int k = 0; k < 400; ++k) {
    g.status_mut().hp = 70;
    g.mutable_player().x = fx_from_int(leech->x + 50);
    g.mutable_player().y = fx_from_int(leech->y);
    g.step({});
    for (int e : g.take_sound_events()) bubbles += e == sfx::WATER_BUBBLE;
    for (const Enemy& e : g.enemies()) darts += e.kind == EnemyKind::SiltLeech && e.vx > FX(1);
  }
  CHECK(darts > 0 && !bubbles, "it darts (%d frames), silent (%d)", darts, bubbles);
}

// The Sluice Wraith takes three times the beating it did, and goes with an explosion.
static void test_wraith(Game& g) {
  int in = -1;
  CHECK(room_called(g, "nch_14", &in), "a room without enemies");
  if (in < 0) return;
  g.enter_room(in);
  g.spawn_enemy(EnemyKind::SluiceWraith, 128, 150);
  const auto wraith = [&]() -> const Enemy* {
    for (const Enemy& e : g.enemies())
      if (e.kind == EnemyKind::SluiceWraith && !e.gone) return &e;
    return nullptr;
  };
  CHECK(wraith() && wraith()->hp == 144, "%d HP", wraith() ? int(wraith()->hp) : -1);
  int blasts = 0, splashes = 0;
  for (int k = 0; k < 60; ++k) {
    if (k == 10) g.beat_everything();
    g.step({});
    for (int e : g.take_sound_events()) blasts += e == sfx::EXPLODE_B, splashes += e == sfx::WATER_SPLASH_JUMP;
  }
  CHECK(!wraith() && blasts == 1 && !splashes, "beaten, it goes with an explosion (%d, %d)", blasts, splashes);
}

// Every lantern on a stand has its foot on the floor, and a blow from the floor beside it breaks it.
static void test_standing_lanterns(Game& g) {
  int seen = 0;
  for (int at = 0; at < g.room_count(); ++at) {
    const Room& r = g.world_room(at);
    if (r.stage != "nch") continue;
    for (size_t k = 0; k < r.objects.size(); ++k) {
      const Room::Object& o = r.objects[k];
      if (o.name != "breakable" || o.params >> 12 != 2) continue;
      ++seen;
      const int foot = o.y + 32, under = r.codes[size_t(foot / 16 * r.width + o.x / 16)];
      CHECK(foot % 16 == 0 && (under == 3 || under == 0xE7), "%s: on the floor at (%d, %d)", r.id.c_str(), o.x, foot);
      bool broke = false;
      for (int side : {-22, 22}) {
        g.enter_room(at);
        const auto here = [&](const Prop& q) { return q.breakable() && std::abs(q.x - o.x) < 2 && std::abs(q.y - o.y) < 2; };
        for (int f = 0; f < 300 && std::none_of(g.props().begin(), g.props().end(), here); ++f) {
          g.place_player(o.x + side, foot - 23);  // held there while the view comes along, and the lantern with it
          g.step({});
        }
        g.beat_everything();  // (no leech to knock him about)
        for (int f = 0; f < 60; ++f) g.step({});
        g.place_player(o.x + side, foot - 23);
        for (int f = 0; f < 3; ++f) g.step({});
        g.step(InputFrame{uint16_t(side < 0 ? BTN_RIGHT : BTN_LEFT)});
        g.step(InputFrame{BTN_ATTACK});
        for (int f = 0; f < 30; ++f) {
          for (const Prop& q : g.props()) broke |= here(q) && q.broken;
          g.step({});
        }
        if (broke) break;
      }
      CHECK(broke, "%s: the one at (%d, %d) breaks", r.id.c_str(), o.x, o.y);
    }
  }
  CHECK(seen == 14, "%d of them", seen);
}

static void test_jet_heard(Game& g) {
  int at = -1;
  const Room* r = room_called(g, "nch_04", &at);
  CHECK(r != nullptr, "the falls gallery");
  if (!r) return;
  g.enter_room(at);
  const auto spout = std::find_if(r->enemies.begin(), r->enemies.end(), [](const Room::EnemySpawn& e) { return e.kind == "gargoyle_spout"; });
  CHECK(spout != r->enemies.end(), "a spout");
  if (spout == r->enemies.end()) return;
  int heard = 0;
  for (int k = 0; k < 600; ++k) {
    g.mutable_player().x = fx_from_int(spout->x + 60);  // near it, out of the jet
    g.step({});
    for (int e : g.take_sound_events()) heard += e == sfx::CHANNEL_JET;
  }
  CHECK(heard >= 2, "its jet is heard each time (%d)", heard);

  SoundLibrary lib;
  CHECK(add_own_sounds(g.pack_media().effects, lib) == 1 && lib.own.count(sfx::CHANNEL_JET), "the pack brings the sound (python3 tools/northern_channel.py makes it)");
  Mixer m;
  CHECK(m.play(lib, sfx::CHANNEL_JET, "nch") && m.play(lib, sfx::CHANNEL_JET, "nch") && m.voices() == 2, "two at once");
  CHECK(loudest(m, 22050) > 3000, "loud enough");
  loudest(m, 44100 * 2);
  CHECK(m.voices() == 0, "played through once");
  m.play(lib, sfx::CHANNEL_JET, "nch");
  loudest(m, 11025);
  m.play(lib, Mixer::HUSH_OWN, "nch");
  loudest(m, 22050);
  CHECK(m.voices() == 0, "broken, it falls silent");
}

// Where the first room is stone underneath, the shaft below it has a roof.
static void test_roof(const Game& g) {
  const Room *top = room_called(g, "nch_00"), *shaft = room_called(g, "nch_01");
  CHECK(top && shaft, "both rooms");
  if (!top || !shaft) return;
  int open = 0;
  for (int x = 0; x < shaft->width; ++x) {
    const bool above = top->codes[size_t((top->height - 1) * top->width + x)] == 0, below = shaft->codes[size_t(x)] == 0;
    CHECK(above == below, "column %d", x);
    open += below;
  }
  CHECK(open == 3, "and the hole is where it was (%d)", open);
}

static void test_objects_from() {
  const fs::path dir = fs::temp_directory_path() / ("requiem_objects_from_" + std::to_string(std::rand()));
  fs::create_directories(dir / "a" / "rooms");
  const auto room = [&](const char* id, const char* object) {
    std::ofstream(dir / "a" / "rooms" / (std::string(id) + ".json"))
        << "{\"id\": \"" << id << "\", \"stage\": \"t\", \"grid\": [\"################\", \"#..P...........#\", \"################\"], \"objects\": [{\"name\": \"" << object
        << "\", \"x\": 20, \"y\": 20, \"params\": 1}]}";
  };
  room("t_00", "good");
  room("t_01", "bad");
  std::ofstream(dir / "a" / "pack.json") << R"({"format": 1, "id": "a", "room_edits": [{"room": "t_01", "objects_from": "t_00"}, {"room": "t_00", "objects_from": "t_77"}]})";
  Game g;
  std::string err;
  CHECK(g.load_packs({dir.string()}, err) == 2, "%s", err.c_str());
  for (const char* id : {"t_00", "t_01"}) {
    const Room* r = room_called(g, id);
    CHECK(r && r->objects.size() == 1 && r->objects[0].name == "good", "%s: the other's, and none lost to a room that isn't there", id);
  }
  fs::remove_all(dir);
}

// A room that looks like one of another stage is drawn with that stage's
// pictures, whatever its own are, and stays what it was otherwise.
static void test_look_from() {
  const fs::path dir = fs::temp_directory_path() / ("requiem_look_from_" + std::to_string(std::rand()));
  fs::create_directories(dir / "a" / "rooms");
  const auto tiles = [&](const char* stage, uint32_t colour) {
    std::ofstream f(dir / "a" / (std::string(stage) + ".tiles"), std::ios::binary);
    const uint32_t count = 1;
    f.write("RQTS", 4).write(reinterpret_cast<const char*>(&count), 4);
    for (int k = 0; k < 256; ++k) f.write(reinterpret_cast<const char*>(&colour), 4);
  };
  tiles("aa", 0xFF112233u);
  tiles("bb", 0xFF445566u);
  const auto room = [&](const char* stage, const char* codes, const char* fg, const char* size) {
    std::ofstream(dir / "a" / "rooms" / (std::string(stage) + "_00.json"))
        << "{\"id\": \"" << stage << "_00\", \"stage\": \"" << stage << "\", \"map\": [3, 4], \"size\": " << size << ", \"spawn\": [0, 0], \"codes\": [\"" << codes
        << "\"], \"fg\": {\"flags\": 0, \"rows\": [\"" << fg << "\"]}}";
  };
  room("aa", "0300", "00010000", "[2, 1]");
  room("bb", "0003", "00000001", "[2, 1]");
  room("cc", "000303", "000000010001", "[3, 1]");
  std::ofstream(dir / "a" / "pack.json") << R"({"format": 1, "id": "a", "stages": {"aa": {"tiles": "aa.tiles"}, "bb": {"tiles": "bb.tiles"}},
    "room_edits": [{"room": "aa_00", "look_from": "bb_00"}, {"room": "bb_00", "look_from": "zz_00"}, {"room": "cc_00", "look_from": "bb_00"}]})";
  Game g;
  std::string err;
  CHECK(g.load_packs({dir.string()}, err) == 3, "%s", err.c_str());
  const Room *a = room_called(g, "aa_00"), *b = room_called(g, "bb_00"), *c = room_called(g, "cc_00");
  CHECK(a && b && c, "loaded");
  if (a && b && c) {
    CHECK(a->codes == b->codes && a->fg == b->fg && a->tiles && a->tiles == b->tiles && a->tiles->tile(1)[0] == 0xFF445566u, "the other's tiles and pictures");
    CHECK(a->stage == "aa" && a->map_x == 3, "still of its own stage");
    CHECK(b->codes[1] == 3 && c->width == 3 && c->codes.size() == 3, "as they were: no such room, another size");
  }
  fs::remove_all(dir);
}

int main() {
  Game g;
  std::string err;
  CHECK(g.load_packs({(fs::path(REQUIEM_CONTENT_DIR) / "packs").string()}, err) > 0, "%s", err.c_str());
  test_names(g);
  test_script_ends();
  test_roof(g);
  test_water_let_go(g);
  test_on_the_bottom(g);
  test_leech_is_silent(g);
  test_wraith(g);
  test_standing_lanterns(g);
  test_jet_heard(g);
  test_objects_from();
  test_look_from();
  if (g_failures) { std::printf("%d failures\n", g_failures); return 1; }
  std::printf("channel fixes tests passed\n");
  return 0;
}
