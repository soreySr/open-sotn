// Checks of the owner's own rule (Dec 30 2026): a tall vase, in any area, and
// the Long Library's busts are struck by him standing (standing_reach in
// scenery.h). In the original they are not. Rooms, blades and pictures are
// made up for the tests.
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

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

constexpr int kFloor = 13 * 16, kAt = 320;  // the hall's floor, and where the thing stands, room px
constexpr int BLADE = 97;                   // (which weapon it is doesn't matter here)
enum Kind { Candelabrum = 2, Urn = 7, Jug = 8, Bust = 9 };
constexpr const char* kNames[10] = {"", "", "tall candelabrum", "", "", "", "", "urn", "jug", "bust"};

// A pose for each frame of any of his animations, all alike.
static PlayerAnimData poses() {
  PlayerAnimData d;
  d.anims.resize(0x100, {{4, 1}, {4, 1}, {0xFFFF, 0}});
  for (int k = 0; k < 7; ++k) {
    d.anims[size_t(0x24 + k)].assign(8, {3, 1});
    d.anims[size_t(0x24 + k)].push_back({0xFFFF, 0});
  }
  d.frames = {{0, 0, 0, 0}, {-12, -24, 24, 48}};
  return d;
}

struct Thing { int kind = Urn, above = 16; const char* stage = "lib"; };

// Alone in a hall with one thing, its spot so far above the floor.
struct Play {
  Game g;
  explicit Play(const Thing& t) {
    std::string text = "name t\n---\n", err;
    for (int y = 0; y < 16; ++y) {
      std::string row(40, y < 13 ? '.' : '#');
      row.front() = row.back() = '#';
      if (y == 12) row[4] = 'P';
      text += row + "\n";
    }
    Room r;
    CHECK(parse_room_text(text, r, err), "%s", err.c_str());
    r.stage = t.stage;
    Room::Object o;
    o.name = "breakable";
    o.x = kAt;
    o.y = kFloor - t.above;
    o.params = t.kind << 12 | 2;
    r.objects = {o};
    Game::StageData d;
    d.breakables.resize(10);
    for (size_t k = 0; k < 10; ++k) {
      d.breakables[k].anim = {{4, int(k) + 1}};
      d.breakables[k].set = 0x8005;
      d.breakables[k].name = kNames[k];
      if (k == Candelabrum) d.breakables[k].hitbox_h = 40, d.breakables[k].hitbox_y = -24;
      if (k == Urn || k == Jug) d.breakables[k].drop = -1;
    }
    d.prize_drops = {0x81, 0x82, 0x83};
    g.set_stage_data(t.stage, d);
    g.set_world({r}, 0);
    g.set_debug_overlay(false);
    run(10);
  }
  void run(int n, int held = 0) { for (int k = 0; k < n; ++k) g.step(InputFrame{uint16_t(held)}); }
  // Beside it, facing it.
  void stand(int from) {
    g.place_player(kAt + from, kFloor - 25);
    run(12);
    run(1, from < 0 ? BTN_RIGHT : BTN_LEFT);
    run(12);
  }
  // A blade held level, its low edge so far over his middle.
  void arm(const PlayerAnimData& data, int over) {
    const std::string file = (fs::temp_directory_path() / "requiem_standing_reach.txt").string();
    std::string err;
    {
      std::ofstream f(file);
      f << "equip 0 5 0 32 3 -1 0 36 5 8 4 0 Empty hand\nequip " << BLADE << " 5 0 32 0 16 0 36 5 8 4 0 A blade\n"
        << "weapon 16 24 0 2\nwbox 16 0 0 0 0\nwbox 16 26 " << -over - 4 << " 20 4\n";
      for (int v = 0; v < 7; ++v) f << "wposes 16 " << v << " 0 1 1 1 1 0 0 0\n";
    }
    CHECK(g.load_weapons(file, err), "%s", err.c_str());
    const_cast<Player&>(g.player()).anim.data = &data;
    g.status_mut().equipment[slot::HAND_1] = BLADE;
    run(10);
  }
  const Prop& prop() const { return g.props()[0]; }
  bool broken() const { return prop().broken; }
  bool attack(int held = 0) {
    run(1, BTN_ATTACK | held);
    for (int k = 0; k < 40 && !broken(); ++k) run(1, held & ~BTN_UP);
    return broken();
  }
  int gives() const {
    int n = 0;
    for (const Enemy& e : g.enemies()) n += e.is_drop() && !e.gone;
    return n;
  }
};

// Where its spot is on its picture isn't known without the disc, so each is
// tried with the spot at several heights.
static const std::vector<Thing> kReached = {{Urn, 16, "lib"}, {Urn, 8, "no2"}, {Urn, 16, "dai"}, {Urn, 20, "cat"}, {Urn, 16, "no4"},
                                            {Urn, 16, "no1"}, {Jug, 16, "top"}, {Jug, 24, "no1"}, {Jug, 24, "dai"}, {Bust, 16, "lib"},
                                            {Bust, 23, "lib"}};

static void test_standing() {
  const PlayerAnimData data = poses();
  for (const Thing& t : kReached)
    for (const int from : {-40, -20, 20, 40}) {
      {
        Play p(t);
        p.stand(from);
        CHECK(p.g.player().state == PlayerState::Stand, "he stands");
        CHECK(p.attack(), "a %s of %s, %d px up, from %d: the stand-in sword passes", kNames[t.kind], t.stage, t.above, from);
        p.run(2);
        CHECK(p.gives() == (t.kind == Bust ? 0 : 1), "a %s gives %d things", kNames[t.kind], p.gives());
      }
      // The fist's low edge is some 3 px over his middle, the long swords' 9,
      // the short ones' 10: and a little to spare.
      for (const int over : {3, 9, 10, 13}) {
        Play p(t);
        p.arm(data, over);
        p.stand(from);
        CHECK(p.attack(), "a %s of %s, %d px up, from %d: a blade %d px over his middle passes", kNames[t.kind], t.stage, t.above, from, over);
      }
    }
}

// A dagger flies at the height of his chest.
static void test_dagger() {
  for (const Thing& t : kReached) {
    Play p(t);
    SubweaponTable table;
    table.defs[1] = {5, 1, 0x1040, 3, 4, 4, 93, 3, 132, 0};
    table.loaded = true;
    p.g.set_subweapon_table(table);
    p.g.status_mut().hearts = 10;
    p.g.status_mut().subweapon = subweapon::DAGGER;
    p.stand(-60);
    CHECK(p.attack(BTN_UP) && p.g.status().hearts == 9, "a dagger passes over a %s", kNames[t.kind]);
  }
}

// What struck them before still does: all of the original's box is in the new
// one, and it is no wider and goes no lower.
static void test_the_rest_as_it_was() {
  for (const Thing& t : kReached) {
    Play p(t);
    const Rect now = p.prop().hitbox(), was{kAt - 4, kFloor - t.above - 8, 8, 16};
    CHECK(now.x == was.x && now.w == was.w && now.y <= was.y && now.y + now.h == was.y + was.h, "a %s: %d,%d %dx%d", kNames[t.kind], now.x, now.y, now.w, now.h);
    const int tall = kFloor - now.y, picture = t.kind == Urn ? 40 : t.kind == Jug ? 48 : 46;
    CHECK(tall == picture, "a %s is struck up to %d px over the floor", kNames[t.kind], tall);
    CHECK(p.prop().x == kAt && p.prop().y == kFloor - t.above, "it stands where it stood");
    p.stand(-24);
    p.run(12, BTN_DOWN);
    CHECK(p.attack(BTN_DOWN), "a %s, crouching", kNames[t.kind]);
  }
  // Not these: a candelabrum, a bust elsewhere, a vase on a table or hung up.
  for (const Thing& t : {Thing{Candelabrum, 16, "no1"}, Thing{Bust, 16, "top"}, Thing{Bust, 16, "no1"}, Thing{Urn, 46, "top"}, Thing{Jug, 90, "no1"}}) {
    Play p(t);
    const bool stand = t.kind == Candelabrum;
    const Rect now = p.prop().hitbox();
    CHECK(now.y == kFloor - t.above - (stand ? 64 : 8) && now.h == (stand ? 80 : 16), "a %s of %s, %d px up: %d %d", kNames[t.kind], t.stage, t.above, now.y - kFloor, now.h);
  }
}

// The rule goes by the names that the importer gives: they are there, in
// every stage with such a thing.
static void test_names() {
  std::ifstream f(fs::path(REQUIEM_CONTENT_DIR) / "importer" / "stage_data.json", std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  Json j;
  std::string err;
  CHECK(parse_json(ss.str(), j, err), "%s", err.c_str());
  for (const char* stage : {"no1", "lib", "nz1", "no4", "bo3", "dai", "top", "cat", "no2", "are"})
    for (const int kind : {Urn, Jug, Bust})
      CHECK(j["breakable_extras"][stage][std::to_string(kind)]["name"].as_string() == kNames[kind], "%s %s", stage, kNames[kind]);
}

int main() {
  test_standing();
  test_dagger();
  test_the_rest_as_it_was();
  test_names();
  if (g_failures) std::printf("%d failures\n", g_failures);
  else std::printf("standing reach: all passed\n");
  return g_failures ? 1 : 0;
}
