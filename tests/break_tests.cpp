// Checks of the things that break (break_pieces.h, breakable_list.h and
// Game::break_prop), with made-up rooms, tables and pictures: the importer's
// own list of what each stage's breakables do is read through a made-up disc,
// and every kind of every stage is then broken in a room of that stage.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "made_disc.h"
#include "requiem/break_pieces.h"
#include "requiem/breakable_list.h"
#include "requiem/disc_image.h"
#include "requiem/framebuffer.h"
#include "requiem/game.h"
#include "requiem/game_tables.h"
#include "requiem/import_gfx.h"
#include "requiem/importer.h"
#include "requiem/json.h"
#include "requiem/save.h"
#include "requiem/sfx_ids.h"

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

using Kind = Game::StageData::BreakableType;
constexpr int kFloor = 144;  // the hall's, room px

static void run(Game& g, int frames, uint16_t held = 0) {
  for (int k = 0; k < frames; ++k) g.step(InputFrame{held});
}
static void fill(const char* id, const std::vector<long long>& v) {
  for (GameTableBase* t : game_tables())
    if (std::string(t->id()) == id) { CHECK(t->set(v), "%s", id); return; }
  CHECK(false, "no table %s", id);
}

// A closed hall 20 tiles by 10, Alucard at its left end.
static Room hall(const std::string& stage, const std::string& id, const std::vector<Room::Object>& objects) {
  std::string text = "name t\n---\n####################\n";
  for (int y = 1; y < 9; ++y) text += y == 8 ? "#P.................#\n" : "#..................#\n";
  text += "####################\n";
  Room r;
  std::string err;
  CHECK(parse_room_text(text, r, err), "%s", err.c_str());
  r.id = id;
  r.stage = stage;
  r.objects = objects;
  return r;
}
static Room::Object thing(int x, int y, int params, const char* name = "breakable") {
  Room::Object o;
  o.name = name;
  o.x = x;
  o.y = y;
  o.params = params;
  return o;
}

// Breaks the first breakable standing, by a blow from `from` px beside it.
static bool strike(Game& g, int from = -22) {
  const Prop* p = nullptr;
  for (const Prop& q : g.props()) if (q.breakable() && !q.broken) { p = &q; break; }
  if (!p) return false;
  const int object = p->object;
  g.place_player(p->x + from, kFloor - 23);
  run(g, 3);
  run(g, 1, from < 0 ? BTN_RIGHT : BTN_LEFT);  // (to face it)
  g.take_sound_events();
  g.step(InputFrame{BTN_ATTACK});
  for (int k = 0; k < 30; ++k) {
    for (const Prop& q : g.props()) if (q.object == object && q.broken) return true;
    g.step(InputFrame{0});
  }
  return false;
}
static int count(const std::vector<int>& events, int id) { return int(std::count(events.begin(), events.end(), id)); }
static std::vector<int> drops(const Game& g) {
  std::vector<int> out;
  for (const Enemy& e : g.enemies()) if (e.is_drop() && !e.gone) out.push_back((e.item & 0x7FFF) + (e.kind == EnemyKind::EquipDrop ? 0x80 : 0));
  return out;
}

// ---- what the importer writes ----

static Json config(const char* file) {
  std::ifstream f(fs::path(REQUIEM_CONTENT_DIR) / "importer" / file, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  Json j;
  std::string err;
  CHECK(parse_json(ss.str(), j, err), "%s: %s", file, err.c_str());
  return j;
}
static uint32_t number(const Json& v) { return v.is_number() ? uint32_t(v.n) : uint32_t(std::stoul(v.as_string("0"), nullptr, 0)); }

// How the made-up tables number the pictures: kind k shows k * 2 + 1, then
// k * 2 + 2; kind 1 of most stages shows nothing.
constexpr int kOwnSet = 0x8005;
static bool hidden_kind(const std::string& stage, size_t k) {
  static const std::set<std::string> kFlame{"nz0", "no0", "lib", "nz1", "dai", "chi", "bo7", "cat", "are", "bo1"};
  return k == 1 && !kFlame.count(stage);
}

// Every stage's program, with a breakable table laid out where and how the
// importer's configuration says, and a prize table of 100, 101...
static std::map<std::string, std::vector<uint8_t>> programs() {
  const Json cfg = config("stage_data.json"), rooms = config("rooms.json");
  std::map<std::string, std::vector<uint8_t>> out;
  for (const Json& st : rooms["stages"].a) {
    const std::string stage = st.as_string();
    std::string up = stage;
    for (char& c : up) c = char(std::toupper(static_cast<unsigned char>(c)));
    std::vector<uint8_t> b(0x4000, 0);
    const auto put16 = [&](size_t at, int v) { b[at] = uint8_t(v); b[at + 1] = uint8_t(v >> 8); };
    const auto put32 = [&](size_t at, uint32_t v) { for (int k = 0; k < 4; ++k) b[at + size_t(k)] = uint8_t(v >> (8 * k)); };
    if (cfg["breakable_data"].has(stage)) {
      const uint32_t start = number(cfg["breakable_data"][stage]);
      const size_t o = start - 0x80180000;
      const Json* lay = cfg["breakable_layouts"].has(stage) ? &cfg["breakable_layouts"][stage] : nullptr;
      const auto col = [&](const char* key, int other) { return size_t(lay ? (lay->has(key) ? (*lay)[key].as_int() : 0) : other); };
      const size_t types = lay ? col("types", 0) : stage == "chi" || stage == "bo7" ? 2 : 8, table = o + 8 * types;
      for (size_t k = 0; k < types; ++k) {
        b[o + 8 * k] = b[o + 8 * k + 2] = 4;
        b[o + 8 * k + 1] = hidden_kind(stage, k) ? 0 : uint8_t(k * 2 + 1);
        b[o + 8 * k + 3] = hidden_kind(stage, k) ? 0 : uint8_t(k * 2 + 2);
        put32(table + 4 * k, start + uint32_t(8 * k));
        b[table + col("hitbox_h", 32) + k] = 24;
        put16(table + col("set", 48) + 2 * k, k == 0 && stage != "chi" && stage != "bo7" ? 3 : hidden_kind(stage, k) ? 3 : kOwnSet);
        if (lay && lay->has("palette")) put16(table + col("palette", 0) + 2 * k, 0x200);
      }
    }
    if (cfg["prize_tables"].has(stage)) {
      const Json& t = cfg["prize_tables"][stage];
      for (int k = 0; k < t.a[1].as_int(); ++k) put16(number(t.a[0]) - 0x80180000 + 2 * size_t(k), 0x81 + k);
    }
    for (const char* folder : {"ST/", "BOSS/"}) out[folder + up + "/" + up + ".BIN"] = b;
  }
  return out;
}

static fs::path g_pack;

static void test_import() {
  const fs::path dir = fs::temp_directory_path() / "requiem_break_test";
  fs::remove_all(dir);
  g_pack = dir / "packs" / "made";
  DiscImage disc;
  std::string err;
  CHECK(disc.open(make_disc(dir / "disc", programs()), err) && import_stage_data(disc, REQUIEM_CONTENT_DIR, g_pack.string(), err), "%s", err.c_str());
  std::ofstream p(g_pack / "pack.json");
  p << R"({"format": 1, "id": "made", "stages": {)";
  bool first = true;
  const Json rooms = config("rooms.json");
  for (const Json& st : rooms["stages"].a) {
    p << (first ? "" : ", ") << '"' << st.as_string() << R"(": {"data": "art/)" << st.as_string() << R"(.stage.json"})";
    first = false;
  }
  p << "}}\n";
  p.close();
  fs::create_directories(g_pack / "rooms");
  std::ofstream(g_pack / "rooms" / "no1_99.json") << R"({"format": 1, "id": "no1_99", "stage": "no1", "map": [0, 0], "size": [16, 16], "spawn": [3, 10], "codes": [)"
                                                  << [] { std::string s; for (int y = 0; y < 16; ++y) s += std::string(y ? "," : "") + "\"" + std::string(32, y > 12 ? '3' : '0') + "\""; return s; }() << "]}";
}

// The imported stage data in a game with these rooms.
static void load(Game& g, const std::vector<Room>& rooms) {
  static std::map<std::string, Game::StageData> data;
  static bool tried = false;
  if (!tried) {
    tried = true;
    Game loader;
    std::string err;
    CHECK(loader.load_packs({g_pack.parent_path().string()}, err) == 1, "the made-up pack: %s", err.c_str());
    const Json rooms_cfg = config("rooms.json");
    for (const Json& st : rooms_cfg["stages"].a)
      if (const Game::StageData* d = loader.stage_data(st.as_string())) data[st.as_string()] = *d;
  }
  for (const auto& [stage, d] : data) g.set_stage_data(stage, d);
  g.set_debug_overlay(false);  // (it outlines what can be struck)
  g.set_world(rooms, 0);
}

// ---- every kind of every stage ----

static void test_kinds() {
  using namespace sfx;
  // stage, kind, its sound (0: silent), pieces, its own prize's number when
  // its parameters say 2 (-1: none), a stump, the pieces' sound.
  struct Row { const char* stage; int kind, sound, pieces, prize; bool stump; int burst; };
  constexpr int LIT = CANDLE_HIT, GLASS = GLASS_BREAK_E, STUTTER = QUICK_STUTTER_EXPLODE_B, FLARE = SMALL_FLAME_IGNITE;
  const std::vector<Row> rows = {
      {"no3", 0, LIT, 0, -1, false, 0},          {"no3", 1, LIT, 0, -1, false, 0},
      {"nz0", 1, LIT, 0, -1, false, 0},          {"nz0", 2, LIT, 0, -1, false, 0},
      {"no0", 0, CANDLE_HIT_WHOOSH_A, 0, -1, false, 0}, {"no0", 1, GLASS_BREAK_C, 0, -1, false, 0},
      {"no0", 8, CANDLE_HIT_WHOOSH_A, 0, -1, false, 0}, {"mar", 2, CANDLE_HIT_WHOOSH_A, 0, -1, false, 0},
      {"no1", 0, LIT, 0, -1, false, 0},          {"no1", 1, LIT, 0, -1, false, 0},
      {"no1", 2, LIT, 4, -1, false, STUTTER},    {"no1", 3, LIT, 3, -1, false, STUTTER},
      {"no1", 5, LIT, 0, -1, false, 0},          {"no1", 7, GLASS, 0, 2, false, 0},
      {"no1", 8, GLASS, 0, 3, false, 0},         {"no1", 9, GLASS, 0, -1, true, 0},
      {"no2", 2, CANDLE_HIT_WHOOSH_B, 4, -1, false, FLARE}, {"no2", 3, CANDLE_HIT_WHOOSH_B, 3, -1, false, FLARE},
      {"no2", 4, LIT, 0, -1, false, 0},          {"no2", 8, GLASS, 0, 2, false, 0},
      {"no2", 9, GLASS, 0, -1, true, 0},         {"dai", 1, LIT, 0, -1, false, 0},
      {"dai", 2, LIT, 4, -1, false, STUTTER},    {"dai", 7, GLASS, 0, 2, false, 0},
      {"top", 3, CANDLE_HIT_WHOOSH_B, 3, -1, false, FLARE}, {"top", 9, GLASS, 0, 2, true, 0},
      {"nz1", 1, 0, 0, -1, false, 0},            {"nz1", 2, LIT, 4, -1, false, STUTTER},
      {"nz1", 7, GLASS, 0, -1, false, 0},        {"are", 1, FIRE_SHOT, 0, -1, false, 0},
      {"are", 9, GLASS, 0, -1, true, 0},         {"no4", 2, 0, 0, -1, false, 0},
      {"no4", 3, 0, 0, -1, false, 0},            {"no4", 7, GLASS, 0, 2, false, 0},
      {"bo3", 9, GLASS, 0, -1, true, 0},         {"cat", 0, GLASS_BREAK_B, 0, -1, false, 0},
      {"cat", 3, GLASS_BREAK_B, 0, -1, false, 0}, {"cat", 8, GLASS, 0, 3, false, 0},
      {"cat", 9, GLASS, 0, 2, false, 0},         {"chi", 0, FIRE_SHOT, 4, -1, false, 0},
      {"chi", 1, FIRE_SHOT, 7, -1, false, 0},    {"bo7", 0, FIRE_SHOT, 4, -1, false, 0},
      {"lib", 1, LIT, 0, -1, false, 0},          {"lib", 7, GLASS, 0, 2, false, 0},
      {"lib", 9, GLASS, 0, 2, true, 0},          {"bo5", 0, LIT, 0, -1, false, 0},
  };
  for (const Row& r : rows) {
    Game g;
    load(g, {hall(r.stage, std::string(r.stage) + "_90", {thing(120, kFloor - 24, r.kind << 12 | 2)})});
    run(g, 2);
    const bool broke = strike(g);
    CHECK(broke, "%s kind %d can be broken", r.stage, r.kind);
    if (!broke) continue;
    std::vector<int> heard = g.take_sound_events();
    size_t most = g.break_pieces().pieces.size();
    CHECK(int(most) == r.pieces, "%s kind %d: %zu pieces, not %d", r.stage, r.kind, most, r.pieces);
    for (int id : {LIT, int(GLASS_BREAK_B), int(GLASS_BREAK_C), int(GLASS_BREAK_D), GLASS, int(FIRE_SHOT), int(CANDLE_HIT_WHOOSH_A), int(CANDLE_HIT_WHOOSH_B)})
      CHECK(count(heard, id) == (id == r.sound), "%s kind %d: sound 0x%x %d times", r.stage, r.kind, id, count(heard, id));
    const std::vector<int> fell = drops(g);
    CHECK(r.prize < 0 ? fell.empty() : fell == std::vector<int>{0x81 + r.prize}, "%s kind %d: %zu things fell (0x%x)", r.stage, r.kind, fell.size(),
          fell.empty() ? 0 : fell[0]);
    CHECK((g.props()[0].remains == 21) == r.stump, "%s kind %d: a stump", r.stage, r.kind);
    int bursts = 0;
    for (int k = 0; k < 200; ++k) {
      g.step(InputFrame{0});
      heard = g.take_sound_events();
      if (r.burst) bursts += count(heard, r.burst);
    }
    CHECK(bursts == (r.burst ? r.pieces : 0), "%s kind %d: %d bursts", r.stage, r.kind, bursts);
  }
  // The Long Library's lamps sound from where they hang.
  Game g;
  load(g, {hall("lib", "lib_90", {thing(120, kFloor - 24, 0x2000)})});
  run(g, 2);
  CHECK(strike(g), "a lamp of the library's");
  bool placed = false;
  for (int e : g.take_sound_events_with_levels()) placed |= (e & 0xFFFF) == GLASS && (e >> 16 & 0xFF) != 0;
  CHECK(placed, "heard from its place");
}

// ---- the pieces ----

static void test_candelabrum() {
  const Room r = hall("no1", "no1_90", {});
  for (const bool right : {false, true}) {
    BreakPieces b;
    b.fall(FallsApart::TallCandelabrum, 160, 120, right, 7);
    CHECK(b.pieces.size() == 4 && b.puffs.size() == 4, "four pieces, each in a puff");
    const int parts[4] = {0, 1, 2, 2};
    for (size_t k = 0; k < 4; ++k)
      CHECK(b.pieces[k].part == parts[k] && fx_floor(b.pieces[k].x) == 160 && fx_floor(b.pieces[k].y) == 80 + int(k) * 16, "piece %zu where it stood", k);
    std::vector<fx> before;
    for (const auto& p : b.pieces) {
      CHECK((p.vx > 0) == right && std::abs(p.vx) >= FX(0.5) && std::abs(p.vx) < FX(1), "away from him at %.3f", p.vx / 65536.0);
      CHECK(p.vy >= -FX(0.5) && p.vy <= 0, "with a small hop");
    }
    int bursts = 0, frames = 0;
    std::vector<int> when;
    while (!b.pieces.empty() && frames < 200) {
      ++frames;
      b.step(r, 0, 0, 0);
      for (int id : b.sounds) { CHECK(id == 7, "its own sound"); ++bursts; when.push_back(frames); }
      for (const auto& p : b.pieces) CHECK(fx_floor(p.y) + 8 < kFloor && (p.turn > 0x800) == !right, "above the floor, rolling its way (%x)", p.turn);
    }
    CHECK(bursts == 4 && when.front() < when.back() && frames < 60, "each bursts as it lands, the lowest first (%d, %d frames)", bursts, frames);
    CHECK(!b.puffs.empty(), "in a puff");
    for (int k = 0; k < 60; ++k) b.step(r, 0, 0, 0);
    CHECK(!b.any(), "then nothing is left");
  }
  BreakPieces s;
  s.fall(FallsApart::ShortCandelabrum, 160, 120, true, 7);
  CHECK(s.pieces.size() == 3 && s.pieces[2].part == 2, "a short one: three");
  s.step(r, 2000, 0, 0);
  CHECK(s.pieces.empty() && s.sounds.empty(), "out of view they are dropped without a sound");
}

static void test_brazier() {
  std::vector<long long> parts;
  for (int k = 0; k < 7; ++k) { parts.push_back(k - 3); parts.push_back(k * 2); }
  fill("chi.brazier_parts", parts);
  const Room r = hall("chi", "chi_90", {});
  BreakPieces b;
  b.fall(FallsApart::TallBrazier, 160, 100, false, 0);
  CHECK(b.pieces.size() == 7 && b.puffs.empty() && b.flashes.size() == 1, "seven parts and one light");
  for (int k = 0; k < 7; ++k) {
    const auto& p = b.pieces[size_t(k)];
    CHECK(fx_floor(p.x) == 157 + k && fx_floor(p.y) == 100 + k * 2 - (k < 4 ? 20 : 0), "part %d in its place", k);
    CHECK((p.spin > 0) == (k < 4) && p.stands == (k == 6), "part %d's turn", k);
    CHECK(p.vx >= -FX(1.5) && p.vx <= -FX(0.5) && p.vy == -FX(3) + k / 2 * FX(0.375), "part %d leaps", k);
  }
  const fx was = b.pieces[0].y;
  b.step(r, 0, 0, 0);
  CHECK(b.pieces[0].y == was && b.flashes[0].wait == 1, "a frame in the air first");
  b.step(r, 0, 0, 0);
  CHECK(b.pieces[0].y == was - FX(3) && b.flashes[0].size == 32 && !b.flashes[0].wait, "then up, and the light shows");
  int turns = 0, frames = 2, light = 0;
  fx last = b.pieces[0].vy;
  size_t puffs = 0;
  while (b.pieces.size() > 1 && frames < 600) {
    b.step(r, 0, 0, 0);
    ++frames;
    light += !b.flashes.empty();
    puffs = std::max(puffs, b.puffs.size());
    if (!b.pieces[0].stands) { turns += last > 0 && b.pieces[0].vy < 0; last = b.pieces[0].vy; }
    CHECK(b.sounds.empty(), "without a sound");
  }
  CHECK(frames < 400 && turns >= 2 && puffs > 0, "they bounce (%d times), then burst (%d frames)", turns, frames);
  CHECK(light == 11, "the light grows, then dims away (%d frames)", light);
  CHECK(b.pieces.size() == 1 && b.pieces[0].part == 6 && fx_floor(b.pieces[0].y) == 112, "its foot still stands");
  fill("chi.brazier_parts", {});

  // In the game: gone with the room, and its explosion is dull.
  Game g;
  load(g, {hall("chi", "chi_90", {thing(120, kFloor - 24, 0x1000)}), hall("chi", "chi_91", {})});
  run(g, 2);
  CHECK(strike(g), "a brazier");
  bool dull = false;
  for (const Enemy& e : g.enemies()) dull |= e.kind == EnemyKind::Explosion && e.smoky;
  CHECK(dull && g.break_pieces().any(), "in dull smoke");
  g.enter_room(1);
  CHECK(!g.break_pieces().any(), "gone with the room");
}

// Sound and pieces leave no trace in play: the same blows with the stage's
// kinds stripped of both end in the same state every frame.
static void test_hash() {
  for (const auto& [stage, kind] : std::map<std::string, int>{{"no1", 2}, {"top", 3}, {"chi", 1}, {"cat", 3}, {"no1x", 9}}) {
    const std::string st = stage.substr(0, 3);
    Game a, b;
    const std::vector<Room> rooms{hall(st, st + "_90", {thing(120, kFloor - 24, kind << 12 | 1)})};
    load(a, rooms);
    load(b, rooms);
    Game::StageData bare = *b.stage_data(st);
    for (Kind& k : bare.breakables) { k.sound = -1; k.falls = FallsApart::No; k.smoky = false; k.burst = 0; k.remains = 0; k.sound_placed = false; }
    b.set_stage_data(st, bare);
    b.set_world(rooms, 0);
    a.place_player(98, kFloor - 23);
    b.place_player(98, kFloor - 23);
    bool pieces = false, same = true;
    for (int f = 0; f < 150; ++f) {
      const InputFrame in{uint16_t(f % 40 == 5 ? BTN_ATTACK : f % 40 == 3 ? BTN_RIGHT : 0)};
      a.step(in);
      b.step(in);
      pieces |= a.break_pieces().any();
      same &= a.state_hash() == b.state_hash();
    }
    CHECK(same && a.props()[0].broken, "%s kind %d: the same state", st.c_str(), kind);
    CHECK(pieces == (kind == 2 || (kind == 3 && st == "top") || st == "chi") && !b.break_pieces().any(), "%s kind %d: pieces on one side only", st.c_str(), kind);
  }
}

// ---- what they give ----

static void pick_up(Game& g) {
  for (int k = 0; k < 200 && !drops(g).empty(); ++k) {
    for (const Enemy& e : g.enemies()) if (e.is_drop()) { g.place_player(fx_floor(e.x), fx_floor(e.y)); break; }
    run(g, 1);
  }
}

static void test_prizes() {
  constexpr int kJugs = 0x81 + 3;
  const std::vector<Room> rooms{hall("no1", "no1_90", {thing(120, kFloor - 24, 0x8000)}), hall("no1", "no1_91", {thing(120, kFloor - 24, 0x8005)}),
                                hall("no1", "no1_92", {thing(120, kFloor - 40, 3, "persistent_item_drop"), thing(200, kFloor - 24, 0x7002)})};
  Game g;
  load(g, rooms);
  g.mutable_relics().cube_of_zoe = false;
  g.jump_to_room(0);
  run(g, 2);
  CHECK(strike(g) && drops(g) == std::vector<int>{kJugs}, "a jug gives its prize without the Cube of Zoe");
  // Left lying, it is there again next time, in a jug whole again.
  g.jump_to_room(1);
  run(g, 2);
  g.jump_to_room(0);
  run(g, 2);
  CHECK(g.props().size() == 1 && !g.props()[0].broken, "the jug is whole when he comes back");
  CHECK(strike(g) && drops(g) == std::vector<int>{kJugs}, "and still has what he left");
  pick_up(g);
  CHECK(drops(g).empty(), "picked up");
  CHECK(!g.props().empty() && g.props()[0].broken, "broken while he is there");
  // Now no jug of the stage has it, nor the place where it might lie.
  for (int room : {0, 1}) {
    g.jump_to_room(room);
    run(g, 2);
    CHECK(strike(g) && drops(g).empty(), "a jug in room %d is empty now", room);
  }
  g.jump_to_room(2);
  run(g, 2);
  CHECK(drops(g).empty(), "nor does it lie about");
  CHECK(strike(g) && drops(g) == std::vector<int>{0x81 + 2}, "an urn gives another");
  // Kept in a save.
  SaveData back;
  std::string err;
  CHECK(save_from_text(save_to_text(g.make_save()), back, err), "%s", err.c_str());
  Game again;
  load(again, rooms);
  again.apply_save(back);
  again.jump_to_room(1);
  run(again, 2);
  CHECK(strike(again) && drops(again).empty(), "still given after a save");
  // Saves from before: they wrote down the thing that was broken.
  SaveData old = again.make_save();
  old.taken = {"no1_91:0"};
  again.apply_save(old);
  again.jump_to_room(0);
  run(again, 2);
  CHECK(strike(again) && drops(again).empty(), "an older save's jug counts");
}

static void test_bust() {
  for (const bool cube : {false, true}) {
    Game g;
    load(g, {hall("dai", "dai_90", {thing(120, kFloor - 24, 0x9000 | prize::BIG_HEART)})});
    g.mutable_relics().cube_of_zoe = cube;
    run(g, 2);
    CHECK(strike(g), "a bust");
    CHECK(drops(g) == (cube ? std::vector<int>{prize::BIG_HEART} : std::vector<int>{}), "lets go what it holds only with the Cube of Zoe");
    CHECK(g.props()[0].broken && g.props()[0].remains == 21, "its stump stays");
  }
}

static void test_candle_table() {
  Game g;
  load(g, {hall("lib", "lib_90", {thing(120, kFloor - 14, 0, "candle_table")})});
  run(g, 2);
  CHECK(strike(g), "a candle table");
  const std::vector<int> heard = g.take_sound_events();
  CHECK(count(heard, sfx::CANDLE_HIT) == 0 && drops(g) == std::vector<int>{0x82}, "breaks without a sound and gives its prize");
}

// ---- drawing ----

static void test_drawn() {
  // Pictures all one colour: whole things red, a candelabrum's pieces green.
  const auto pictures_for = [](Game& g) {
    const fs::path dir = fs::temp_directory_path() / "requiem_break_test" / "sprites";
    fs::create_directories(dir);
    write_index_set((dir / "speck.isprites").string(), {{}, {{0, 0, 1, 1, 0, {1}}}});
    std::string err;
    CHECK(g.load_sprite_sets(dir.string(), err) && g.sprite_bank(), "%s", err.c_str());
    SpriteBank* b = const_cast<SpriteBank*>(g.sprite_bank());
    SpriteSet::Part square{-8, -8, 16, 16, 0x201, std::vector<uint8_t>(256, 1)}, piece{0, 0, 15, 15, 0x202, std::vector<uint8_t>(225, 1)};
    for (int k = 0; k < 40; ++k) b->sets["no1_ovl5"].frames.push_back(k ? std::vector<SpriteSet::Part>{square} : std::vector<SpriteSet::Part>{});
    b->sets["no1_candelabrum_pieces"].frames = {{}, {piece}, {piece}, {piece}};
    b->palettes.palettes[0x201] = {0, 0x001F};
    b->palettes.palettes[0x202] = {0, 0x03E0};
  };
  const uint32_t kGreen = psx_rgb(0x03E0);
  const auto greens = [&](const Framebuffer& fb) {
    int n = 0;
    for (int y = 0; y < fb.height(); ++y) for (int x = 0; x < fb.width(); ++x) n += fb.get(x, y) == kGreen;
    return n;
  };
  Game g;
  load(g, {hall("no1", "no1_90", {thing(160, kFloor - 24, 0x3000)})});
  pictures_for(g);
  run(g, 2);
  Framebuffer fb;
  g.render(fb);
  CHECK(greens(fb) == 0, "whole: no pieces");
  CHECK(strike(g), "a short candelabrum");
  run(g, 2);
  g.render(fb);
  CHECK(greens(fb) > 400, "its pieces are drawn (%d px)", greens(fb));
  run(g, 120);
  g.render(fb);
  CHECK(greens(fb) == 0, "and gone (%d px)", greens(fb));

  // A hidden spot: nothing to see, with the pictures or without.
  for (const bool pictures : {false, true}) {
    Game h, none;
    load(h, {hall("no1", "no1_90", {thing(160, kFloor - 24, 0x1001)})});
    load(none, {hall("no1", "no1_90", {})});
    if (pictures) { pictures_for(h); pictures_for(none); }
    run(h, 3);
    run(none, 3);
    Framebuffer a, b;
    h.render(a);
    none.render(b);
    int differ = 0;
    for (int y = 0; y < a.height(); ++y) for (int x = 0; x < a.width(); ++x) differ += a.get(x, y) != b.get(x, y);
    CHECK(h.props().size() == 1 && h.props()[0].unseen() && differ == 0, "unseen (%d px differ)", differ);
  }
}

// ---- the list ----

static void test_list() {
  Game g;
  Room a = hall("no1", "no1_90", {thing(40, 100, 0x0001), thing(60, 100, 0x2001), thing(80, 100, 0x7002), thing(90, 100, 0x1000), thing(95, 100, 0xC000)});
  Room b = hall("nz1", "nz1_90", {thing(50, 90, 0x7000), thing(70, 90, 3)});
  Room c = hall("lib", "lib_90", {thing(50, 90, 0, "candle_table"), thing(50, 90, 0x200, "candle_table")});
  load(g, {a, b, c});
  const BreakableList l = list_breakables(g);
  CHECK(l.spots.size() == 6 && l.plain == std::vector<std::string>({"no1: 1 of kind 0", "nz1: 1 of kind 0"}), "%zu listed, %zu stages of plain ones",
        l.spots.size(), l.plain.size());
  if (l.spots.size() != 6) return;
  CHECK(l.spots[0].room == "no1_90" && l.spots[0].x == 60 && l.spots[0].what == "tall candelabrum, falls into four pieces" &&
            l.spots[0].gives == "a big heart, with the Cube of Zoe", "%s; %s", l.spots[0].what.c_str(), l.spots[0].gives.c_str());
  CHECK(l.spots[1].what == "urn" && l.spots[1].prize == 2 && l.spots[1].gives.ends_with(", once") && l.spots[1].trouble.empty(), "%s", l.spots[1].gives.c_str());
  CHECK(l.spots[2].what == "hidden spot (not seen)", "%s", l.spots[2].what.c_str());
  CHECK(!l.spots[3].trouble.empty(), "a kind the stage hasn't got is pointed out");
  CHECK(l.spots[4].room == "nz1_90" && l.spots[4].trouble == "the stage has no prize 40", "%s", l.spots[4].trouble.c_str());
  CHECK(l.spots[5].what == "candle table" && l.spots[5].prize == 1, "%s", l.spots[5].what.c_str());
  const std::vector<std::string> lines = breakable_lines(l);
  CHECK(lines.size() == 3 + 6 + 3 && lines[0] == "no1_90" && lines[1].starts_with("  at 60,100  kind 2: tall"), "%zu lines", lines.size());
}

int main() {
  clear_game_tables();
  test_import();
  test_kinds();
  test_candelabrum();
  test_brazier();
  test_hash();
  test_prizes();
  test_bust();
  test_candle_table();
  test_drawn();
  test_list();
  fs::remove_all(fs::temp_directory_path() / "requiem_break_test");
  if (g_failures) std::printf("%d failures\n", g_failures);
  else std::printf("all break tests passed\n");
  return g_failures != 0;
}
