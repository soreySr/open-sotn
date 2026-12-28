// Checks of the lines spoken in the librarian's shop (librarian.h) and of the
// cries of the Alchemy Laboratory's twin bosses and the Venus Weed, with
// made-up tables, rooms and a made-up script.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

#include "requiem/cutscene.h"
#include "requiem/enemy.h"
#include "requiem/game.h"
#include "requiem/game_tables.h"
#include "requiem/input.h"
#include "requiem/librarian.h"
#include "requiem/room.h"
#include "requiem/sfx_ids.h"
#include "requiem/status.h"
#include "requiem/twin_boss.h"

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

static GameTableBase* table(const char* id) {
  for (GameTableBase* t : game_tables())
    if (std::string(t->id()) == id) return t;
  std::printf("no table %s\n", id);
  std::exit(1);
}
// `rows` of "....#", '.' air and '#' stone.
static Room room_of(const std::vector<std::string>& rows) {
  std::string text = "name t\n---\n";
  for (const std::string& row : rows) text += row + "\n";
  Room r;
  std::string err;
  CHECK(parse_room_text(text, r, err), "%s", err.c_str());
  return r;
}

// ---- the librarian's shop ----

using namespace librarian;
constexpr int kInterested = 90, kThanks = 50, kFarewell = 70;  // made-up lengths
constexpr int kTail = ShopVoice::kTail, kGap = ShopVoice::kGap;

static void lines_on(bool on) {
  if (!on) { table("librarian.lines")->set({}); return; }
  std::vector<long long> v(table("librarian.lines")->ints(), 0);
  v[1] = kInterested;
  v[size_t(VO_THANKS - VO_INTERESTED) * 4 + 1] = kThanks;
  v[size_t(VO_FAREWELL - VO_INTERESTED) * 4 + 1] = kFarewell;
  CHECK(table("librarian.lines")->set(v), "the lines' table");
}
// The three menus, and three things to buy at 10 gold.
static void shop_on() {
  std::vector<long long> menus(24, 0);
  const int lists[3][7] = {{4, BUY, SELL_GEM, TACTICS, EXIT},
                           {5, BUY, SELL_GEM, TACTICS, ENEMY_LIST, EXIT},
                           {6, BUY, SELL_GEM, TACTICS, ENEMY_LIST, SOUND_TEST, EXIT}};
  for (size_t m = 0; m < 3; ++m)
    for (size_t k = 0; k < 7; ++k) menus[m * 8 + k] = lists[m][k];
  CHECK(table("librarian.menus")->set(menus), "the menus");
  std::vector<long long> stock(table("librarian.shop_items")->ints(), 0);
  for (size_t k = 0; k < stock.size(); k += 8) {
    stock[k] = shop::HAND;
    stock[k + 1] = k < 24 ? 0 : 200;  // the rest not for sale yet
    stock[k + 2] = (long long)(k / 8 + 1);
    stock[k + 4] = 10;
  }
  CHECK(table("librarian.shop_items")->set(stock), "the stock");
}

struct Shop {
  LibrarianScene s;
  Status st;
  uint32_t flags = F_MENU;
  uint8_t prizes = 0;
  int gold = 1000, deals = 0;
  Shop() {
    s.here = s.menu = s.tune = true;
    s.lists_status = &st;
    s.holdings.status = &st;
    frames(80);
  }
  void frames(int n, uint16_t press = 0) {
    LibrarianScene::View at;
    at.x = 0x74;
    at.gold = gold;
    for (int i = 0; i < n; ++i) {
      const uint16_t b = i == 0 ? press : 0;
      const LibrarianScene::Asks a = s.update(at, flags, prizes, false, false, false, b, b);
      for (const ShopDeal& d : a.deals) { ++deals; gold -= d.count * d.line.price; }
    }
  }
};

static void test_shop_lines() {
  Shop v;
  CHECK(!v.s.voice.active(), "nobody speaks as the menu opens");
  v.frames(1, BTN_JUMP);
  CHECK(v.s.voice.heard() == VO_INTERESTED, "a screen chosen: he is interested (%x)", v.s.voice.heard());
  int said = 1;
  for (; said < 1000 && v.s.voice.active(); ++said) v.frames(1);
  CHECK(said - 1 == kInterested + kTail, "said once, whole (%d)", said);
  CHECK(v.s.shop.step() == LibrarianShop::S_CHOOSE, "the list is up");
  v.frames(1, BTN_DOWN);
  CHECK(!v.s.voice.active(), "moving about is no matter for words");
  v.frames(1, BTN_JUMP);
  CHECK(v.deals == 1, "bought");
  v.frames(1);
  CHECK(v.s.voice.heard() == VO_THANKS && (v.flags & F_NOD), "thanks, and the nod with it");
  v.frames(10);
  v.frames(2, BTN_JUMP);
  CHECK(v.deals == 2 && v.s.voice.line == VO_THANKS && !v.s.voice.heard(), "bought again: the first thanks cut short");
  int quiet = 1;
  for (; quiet < 100 && !v.s.voice.heard(); ++quiet) v.frames(1);
  CHECK(quiet - 1 == kGap && v.s.voice.heard() == VO_THANKS, "a moment's quiet (%d), then over again", quiet);
  v.gold = 0;
  v.frames(200);
  v.frames(2, BTN_JUMP);
  CHECK(v.deals == 2 && !v.s.voice.active(), "no gold, no thanks");
  v.frames(200, BTN_BACKDASH);
  CHECK(!v.s.shop.active() && !v.s.voice.active(), "nothing said as the list shuts");
  v.frames(2, BTN_BACKDASH);
  CHECK(v.s.voice.heard() == VO_FAREWELL, "farewell (%x)", v.s.voice.heard());
  v.frames(40);
  CHECK((v.flags & F_CLOSED) && v.s.voice.heard() == VO_FAREWELL, "the shop shuts while he still speaks");
  v.frames(kFarewell + kTail);
  CHECK(!v.s.voice.active(), "and that is all");
}

static void test_exit_row_and_lists() {
  Shop v;
  for (int k = 0; k < 3; ++k) v.frames(2, BTN_DOWN);
  v.frames(2, BTN_JUMP);
  CHECK(v.s.voice.heard() == VO_FAREWELL, "Exit: the farewell only");
  Shop e;
  for (int k = 0; k < 2; ++k) e.frames(2, BTN_DOWN);
  e.frames(2, BTN_JUMP);
  CHECK(e.s.lists.screen() == LibrarianLists::ENEMIES && e.s.voice.heard() == VO_INTERESTED, "the enemy list: interested");
  Shop t;
  t.s.entries = {SOUND_TEST};
  t.frames(30, BTN_JUMP);
  CHECK(t.s.lists.screen() == LibrarianLists::SOUNDS && !t.s.voice.active(), "the sound test opens in quiet");
}

// The voice is only heard: the shop goes frame by frame as it did without it.
static void test_same_without() {
  lines_on(false);
  Shop mute;
  lines_on(true);
  Shop v;
  const std::map<int, uint16_t> presses = {{3, BTN_JUMP}, {60, BTN_JUMP}, {64, BTN_JUMP}, {70, BTN_DOWN}, {75, BTN_JUMP},
                                           {130, BTN_BACKDASH}, {200, BTN_JUMP}, {260, BTN_BACKDASH}, {330, BTN_BACKDASH}};
  bool spoke = false;
  for (int f = 0; f < 500; ++f) {
    const auto p = presses.find(f);
    const uint16_t b = p == presses.end() ? uint16_t(0) : p->second;
    lines_on(false);
    mute.frames(1, b);
    lines_on(true);
    v.frames(1, b);
    CHECK(mute.s.hash() == v.s.hash() && mute.flags == v.flags && mute.gold == v.gold, "the same at %d", f);
    CHECK(!mute.s.voice.active(), "no table, no voice");
    spoke |= v.s.voice.active();
  }
  CHECK(spoke && v.deals >= 3 && (v.flags & F_CLOSED), "and all of it was gone through (%d deals)", v.deals);
}

// ---- in the room: over his tune, under the talk's script ----

constexpr int kGreeting = 0x3A0, kGreetingFrames = 100;
static CutsceneData made_up_talk() {
  CutsceneData d;
  const uint32_t script = 0x80181D5C, events = 0x80182000;
  d.segments.push_back({script, {12, 0x82, 0, 0, 0,       // the guide and the menu
                                 16, 0,                   // he is at the door
                                 9, 0x3A, 0x00,           // a spoken line
                                 17, 6,                   // step in
                                 3, 200,
                                 17, 9,                   // the menu
                                 16, 13, 18, 0}});
  d.segments.push_back({events, {0, 1, 0, 1, GUIDE_ID, 0, 0, 0, 0, 0, 1, 0, 2, MENU_ID, 0, 0, 0, 0, 0xFF, 0xFF}});
  d.scripts.push_back(script);
  d.speakers.push_back({0x258, 0x1A1, {}});
  d.sweep.assign(72, 40);
  d.lines[kGreeting] = {kGreetingFrames, 127};
  return d;
}

struct Visit {
  Game g;
  std::map<int, int> heard;       // frames of each music id
  std::vector<uint64_t> hashes;
  int over_tune = 0;
  Visit() {
    std::vector<std::string> rows(16, "#..................#");
    rows[8][18] = 'P';
    for (size_t y = 9; y < 16; ++y) rows[y] = "####################";
    Room r = room_of(rows);
    r.id = "lib_04";
    r.stage = "lib";
    r.objects.push_back({"librarian_chair", 40, 120, 0});
    g.set_view_width(ORIGINAL_SCREEN_W);
    g.set_cutscene("lib", made_up_talk());
    g.set_world({r}, 0);
    g.mutable_status().gold = 500;
    for (int f = 0; f < 1500; ++f) {
      const LibrarianScene& l = g.librarian();
      // Every ten frames a press: buy a little, leave the list, leave the shop.
      uint16_t b = 0;
      if (f % 10 == 0 && l.m_step == 4) b = bought ? BTN_BACKDASH : BTN_JUMP;
      if (f % 10 == 0 && l.shop.step() == LibrarianShop::S_CHOOSE) b = ++bought < 4 ? BTN_JUMP : BTN_BACKDASH;
      g.step(InputFrame{b});
      ++heard[g.music_id()];
      over_tune += g.music_id() != 0 && g.tune_id() == Game::MU_LIBRARIAN;
      hashes.push_back(g.state_hash());
    }
  }
  int bought = 0;
};

static void test_in_the_room() {
  lines_on(false);
  Visit mute;
  lines_on(true);
  Visit v;
  CHECK(v.g.librarian().menu && v.g.castle_flags().met_librarian, "he is met and the shop has opened");
  CHECK(v.g.status().gold == 470 && v.bought == 4, "three things bought (%d)", v.g.status().gold);
  // The talk's own line, over the tune, whether or not the shop has a voice.
  for (const Visit* w : {&mute, &v})
    CHECK(std::abs(w->heard.count(kGreeting) ? w->heard.at(kGreeting) - kGreetingFrames : -999) <= 1, "the talk's line is heard");
  CHECK(v.heard[VO_FAREWELL] == kFarewell + kTail, "the farewell, whole (%d)", v.heard[VO_FAREWELL]);
  CHECK(v.heard[VO_THANKS] > 20 && v.heard[VO_INTERESTED] > 10, "thanks and interest (%d, %d)", v.heard[VO_THANKS], v.heard[VO_INTERESTED]);
  CHECK(!mute.heard.count(VO_FAREWELL) && !mute.heard.count(VO_THANKS), "none without the table");
  CHECK(v.over_tune >= v.heard[VO_THANKS] + v.heard[VO_FAREWELL] + v.heard[kGreeting] - 1, "his tune goes on under them");
  CHECK(v.hashes == mute.hashes, "nothing in play knows of the voice");
}

// ---- the twin bosses and the Venus Weed ----

struct Fight {
  Room room;
  TwinLink link;
  std::vector<Enemy> live;
  int px = 400, py = 420, cam_x = 0;
  uint32_t frame = 0, seed = 7;
  std::map<int, int> heard;  // how often each effect was started
  Fight() {
    std::vector<std::string> rows(32, "#" + std::string(62, '.') + "#");
    rows[27][4] = 'P';
    for (size_t y = 28; y < 32; ++y) rows[y] = std::string(64, '#');
    room = room_of(rows);
  }
  void bosses() {
    const EnemyDefs defs = builtin_enemy_defs();
    live.push_back(make_enemy(defs.at("twin_ground"), link.arena.ground_start_x, link.arena.ground_start_y));
    live.push_back(make_enemy(defs.at("twin_flyer"), link.arena.flyer_start_x, link.arena.flyer_start_y));
  }
  Enemy* find(EnemyKind k) {
    for (Enemy& e : live)
      if (!e.gone && e.kind == k) return &e;
    return nullptr;
  }
  void step(int n = 1) {
    for (; n > 0; --n) {
      std::vector<Enemy> out;
      std::vector<int> sounds;
      for (Enemy& e : live) {
        if (e.gone) continue;
        EnemyContext c;
        c.room = &room;
        c.player_x = px;
        c.player_y = py;
        c.cam_x = fx_floor(e.x) - 128;  // each heard from the middle of the screen
        c.cam_y = fx_floor(e.y) - 120;
        if (link.meeting) c.cam_x = cam_x, c.cam_y = 256;
        c.timer = frame;
        c.random = [this] { seed = seed * 1103515245u + 12345u; return int(seed >> 16) & 0xFF; };
        c.spawned = &out;
        c.twin = &link;
        c.sounds = &sounds;
        e.update(c);
      }
      for (int s : sounds) ++heard[s & 0xFFFF];
      for (Enemy& n2 : out) live.push_back(n2);
      if (link.carrying)
        if (Enemy* g = find(EnemyKind::TwinGround)) { g->x = link.carry_x; g->y = link.carry_y; }
      ++frame;
    }
  }
};

static void test_spear_roar() {
  Fight s;
  s.bosses();
  s.link.flags |= twin::FIGHT_BEGIN;
  int pokes = 0, last = 0;
  for (int f = 0; f < 3000; ++f) {
    const int was = s.heard[sfx::SLOGRA_ROAR];
    s.step();
    const Enemy* g = s.find(EnemyKind::TwinGround);
    const bool poke = g->frame == twin_pose::P_WINDUP && s.heard[sfx::SLOGRA_ROAR] > was;
    CHECK(poke || s.heard[sfx::SLOGRA_ROAR] == was, "it roars only as it draws the spear back");
    pokes += poke && f - last > 60;
    if (poke) last = f;
  }
  CHECK(pokes >= 2 && s.heard[sfx::SLOGRA_ROAR] == pokes, "a roar with each poke (%d of %d)", s.heard[sfx::SLOGRA_ROAR], pokes);
  CHECK(s.heard[sfx::BOSS_WING_FLAP] == pokes, "and the thrust's swish after it (%d)", s.heard[sfx::BOSS_WING_FLAP]);
  s.find(EnemyKind::TwinGround)->hit_flags = 1;
  s.step(3);
  CHECK(s.heard[sfx::SLOGRA_PAIN_B] == 1, "struck, it cries out (%d)", s.heard[sfx::SLOGRA_PAIN_B]);
}

static void test_gaibon_cries() {
  for (const bool dead : {false, true}) {
    Fight s;
    s.bosses();
    s.link.flags |= twin::FIGHT_BEGIN;
    s.step(30);
    Enemy* f = s.find(EnemyKind::TwinFlyer);
    f->hp = dead ? 0 : f->max_hp / 2 - 1;
    f->defeated = dead;
    int first = -1, second = -1, sweep = -1;
    for (int k = 0; k < 300; ++k) {
      s.step();
      const int cries = s.heard[sfx::SLOGRA_PAIN_A];
      if (cries == 1 && first < 0) first = k;
      if (cries == 2 && second < 0) second = k;
      if (s.heard[sfx::NOISE_SWEEP_DOWN_A] && sweep < 0) sweep = k;
    }
    CHECK(first > 0, "a cry as it hits the floor");
    if (dead) CHECK(second < 0 && sweep - first == 60, "beaten, it only fades (%d, %d)", second, sweep);
    else CHECK(second - first == 60 && sweep < 0, "another as it gets up (%d after)", second - first);
    CHECK(s.heard[sfx::SLOGRA_PAIN_A] == (dead ? 1 : 2), "and no more (%d)", s.heard[sfx::SLOGRA_PAIN_A]);
  }
}

// At the first meeting its landing is silent, as the original's is.
static void test_meeting_silent() {
  Fight s;
  s.bosses();
  s.link.meeting = true;
  s.px = 600;
  s.step(30);
  Enemy* f = s.find(EnemyKind::TwinFlyer);
  f->x = fx_from_int(150);
  f->hp = f->max_hp / 2 - 1;
  s.heard.clear();
  bool down = false;
  for (int i = 0; i < 600 && !(s.link.flags & twin::RETREAT); ++i) {
    s.step();
    down |= s.find(EnemyKind::TwinFlyer)->frame == twin_pose::F_DOWN;
  }
  CHECK(down && !s.heard[sfx::SLOGRA_PAIN_A] && !s.heard[sfx::FM_EXPLODE_B] && !s.heard[sfx::MAGIC_NOISE_SWEEP], "down without a sound");
}

static void test_venus_disguised() {
  constexpr int kDisguised = 2, kWilts = 8;
  for (const bool near : {false, true}) {  // just as she would have grown, too
    Fight s;
    Enemy e = make_enemy(EnemyKind::VenusWeed, 500, 440);
    e.step = kDisguised;
    e.defeated = true;
    s.live.push_back(e);
    s.px = near ? 480 : 100;
    s.step();
    CHECK(s.live[0].gone && s.heard[sfx::STUTTER_EXPLODE_LOW] == 1, "cut down in her disguise: a low burst, and gone");
    CHECK(s.live.size() == 2 && s.heard.size() == 1, "one explosion (%zu, %zu)", s.live.size(), s.heard.size());
  }
  Fight s;
  Enemy e = make_enemy(EnemyKind::VenusWeed, 500, 440);
  e.step = 4;  // grown
  e.defeated = true;
  s.live.push_back(e);
  s.step();
  CHECK(!s.live[0].gone && s.live[0].step == kWilts && !s.heard.count(sfx::STUTTER_EXPLODE_LOW), "grown, she still wilts first");
}

int main() {
  lines_on(true);
  shop_on();
  test_shop_lines();
  test_exit_row_and_lists();
  test_same_without();
  test_in_the_room();
  test_spear_roar();
  test_gaibon_cries();
  test_meeting_silent();
  test_venus_disguised();
  if (g_failures) std::printf("%d failures\n", g_failures);
  else std::printf("all voice tests passed\n");
  return g_failures != 0;
}
