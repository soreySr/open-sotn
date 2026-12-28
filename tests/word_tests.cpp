// Checks of the small words that pop up by him (status_words.h), with made-up
// tables and pictures: what brings each one up, how it moves and ends, what is
// drawn of it, and that nothing in play knows of them.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "requiem/familiar.h"
#include "requiem/framebuffer.h"
#include "requiem/game.h"
#include "requiem/game_tables.h"
#include "requiem/hand_items.h"
#include "requiem/hand_shots.h"
#include "requiem/hero_effects.h"
#include "requiem/sfx_ids.h"
#include "requiem/sprites.h"
#include "requiem/status_words.h"

using namespace rq;
namespace fs = std::filesystem;
namespace sw = status_word;
using Phase = StatusWords::Phase;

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
  for (int k = 0; k < frames; ++k) g.step(InputFrame{held});
}
static GameTableBase* table(const char* id) {
  for (GameTableBase* t : game_tables())
    if (std::string(t->id()) == id) return t;
  std::printf("no table %s\n", id);
  std::exit(1);
}
static void fill(const char* id, const std::vector<std::pair<size_t, long long>>& values, long long rest = 0) {
  std::vector<long long> v(table(id)->ints(), rest);
  for (const auto& [at, n] : values) v[at] = n;
  CHECK(table(id)->set(v), "%s", id);
}

// Made-up words: each 20 px wide and 8 high at a place of its own, "up" 10
// wide and "resist" 40, in the layouts the real ones have.
constexpr int kWide = 20, kUpWide = 10, kResistWide = 40;
static int u_of(int which) { return which % 4 * 50; }
static int v_of(int which) { return which / 4 * 10; }
static void words_on(bool on) {
  if (!on) {
    for (const char* id : {"hero.words", "hero.buff_words", "hero.effect_makers", "hero.smoke_size", "weapon.blessing_steps"}) table(id)->set({});
    return;
  }
  std::vector<long long> v;
  for (int k = 0; k < sw::COUNT; ++k) {
    const int w = k == sw::PART_UP ? kUpWide : k == sw::PART_RESIST ? kResistWide : kWide;
    const int layout = k >= sw::DEF && k <= sw::STR ? 2 : k >= sw::FIRE && k <= sw::DARK ? 3 : 1;
    for (int n : {u_of(k), v_of(k), u_of(k) + w, v_of(k) + 8, 0x80 + layout, 1, layout, 0}) v.push_back(n);
  }
  CHECK(table("hero.words")->set(v), "the words' table");
  std::vector<std::pair<size_t, long long>> buffs;
  for (size_t k = 0; k < Status::BUFFS; ++k) buffs.push_back({k, (long long)(sw::DEF + k)});
  fill("hero.buff_words", buffs);
  fill("hero.effect_makers", {{maker::WORD * 6, 37}, {maker::WORD * 6 + 1, 1}, {maker::WORD * 6 + 2, 1}, {maker::WORD * 6 + 4, 0x10}});
  fill("hero.smoke_size", {}, 0x40);
}

static Room hall(int wide = 30, int high = 14, int at = 8) {
  std::string text = "name t\n---\n";
  for (int y = 0; y < high; ++y) {
    std::string row(size_t(wide), y < high - 2 ? '.' : '#');
    row.front() = row.back() = '#';
    if (y == high - 3) row[size_t(at)] = 'P';
    text += row + "\n";
  }
  Room r;
  std::string err;
  CHECK(parse_room_text(text, r, err), "%s", err.c_str());
  return r;
}

// Something of this element touches him for one frame; what it asks for is there the next.
static void strike(Game& g, int element, int damage = 5) {
  const Player& p = g.player();
  g.spawn_enemy(EnemyKind::Dummy, fx_floor(p.x) + 4, fx_floor(p.y) + 20);
  Enemy& e = const_cast<Enemy&>(g.enemies().back());
  e.contact_damage = damage;
  e.element = element;
  e.hitbox_state = 1;
  run(g, 1);
  g.clear_enemies();
  run(g, 1);
}
static std::vector<int> showing(const Game& g) {
  std::vector<int> out;
  for (const StatusWords::Word& w : g.status_words().words) out.push_back(w.which);
  return out;
}

// ---- which blow brings which word ----

static void test_blows() {
  struct Case { const char* what; int element, immune, absorb; bool armor; int word; };
  constexpr int FIRE = 0x8000;
  for (const Case& c : {Case{"what can't hurt him", FIRE, FIRE, 0, false, sw::GUARD},
                        Case{"a curse he is proof against", ELEMENT_CURSE, ELEMENT_CURSE, 0, false, sw::GUARD},
                        Case{"poison", ELEMENT_POISON, 0, 0, false, sw::POISON},
                        Case{"a curse", ELEMENT_CURSE, 0, 0, false, sw::CURSE},
                        Case{"both: the curse", ELEMENT_CURSE | ELEMENT_POISON, 0, 0, false, sw::CURSE},
                        Case{"stone", ELEMENT_STONE, 0, 0, false, sw::STONE},
                        Case{"stone, when proof against it: a plain blow", ELEMENT_STONE, ELEMENT_STONE, 0, false, -1},
                        Case{"fire", FIRE, 0, 0, false, -1},
                        Case{"what heals him", FIRE, 0, FIRE, false, -1},
                        Case{"poison in the Axe Lord armor", ELEMENT_POISON, 0, 0, true, -1}}) {
    uint64_t hashes[2] = {};
    for (const bool on : {true, false}) {
      words_on(on);
      Game g;
      g.set_room(hall());
      run(g, 10);
      Status& s = g.mutable_status();
      s.hp = s.hp_max = 200;
      s.immune = c.immune;
      s.absorb = c.absorb;
      if (c.armor) { s.equipment[slot::BODY] = item::AXE_LORD_ARMOR; run(g, 1); CHECK(g.player().armored(), "in the armor"); }
      strike(g, c.element);
      const std::vector<int> now = showing(g);
      if (on) CHECK(c.word < 0 ? now.empty() : now == std::vector<int>{c.word}, "%s: %d words, %d", c.what, int(now.size()), now.empty() ? -1 : now[0]);
      else CHECK(now.empty(), "%s: none without the disc's tables", c.what);
      // It runs its whole course, and play is the same with and without it.
      hashes[on] = g.state_hash();
      for (int f = 0; f < 400; ++f) {
        run(g, 1, f % 40 < 20 ? BTN_RIGHT : BTN_LEFT);
        hashes[on] = hashes[on] * 1099511628211u + g.state_hash();
      }
      CHECK(showing(g).empty(), "%s: over in the end", c.what);
    }
    CHECK(hashes[0] == hashes[1], "%s: only a picture", c.what);
  }
  words_on(false);
}

// A blow that kills by stone still names it; by poison it doesn't.
static void test_last_blows() {
  words_on(true);
  for (const auto& [element, word] : {std::pair{ELEMENT_STONE, int(sw::STONE)}, std::pair{ELEMENT_POISON, -1}}) {
    Game g;
    g.set_room(hall());
    run(g, 10);
    g.mutable_status().hp = 1;
    strike(g, element, 90);
    CHECK(word < 0 ? showing(g).empty() : showing(g) == std::vector<int>{word}, "element %x: %d words", element, int(showing(g).size()));
  }
  words_on(false);
}

// The Toadstool, eaten: poison.
static void test_toadstool() {
  words_on(true);
  Game g;
  g.set_room(hall(16, 9, 1));
  run(g, 1, BTN_RIGHT);
  run(g, 10);
  g.mutable_status().equipment[slot::HAND_1] = hand_item::TOADSTOOL;
  g.step(InputFrame{BTN_ATTACK});
  run(g, 40);
  int f = 0;
  for (; f < 300 && showing(g).empty(); ++f) run(g, 1, f < 60 ? BTN_RIGHT : 0);
  CHECK(showing(g) == std::vector<int>{sw::POISON} && g.status().poison > 0, "after %d frames", f);
  words_on(false);
}

// ---- drinks, blessings, the faerie ----

constexpr size_t kCueRow = 28;
constexpr int kCueFrames = 12;
// Every cue row: one wait of 12 frames, then what `does` says.
static void cues(const std::vector<int>& does) {
  std::vector<std::pair<size_t, long long>> v;
  for (size_t r = 0; r < does.size(); ++r) {
    v.push_back({r * kCueRow, kCueFrames});
    v.push_back({r * kCueRow + 1, 0xFF});
    v.push_back({r * kCueRow + 24, does[r]});
  }
  fill("weapon.blessing_steps", v);
}

static fs::path weapon_file() {
  const fs::path dir = fs::temp_directory_path() / "requiem_word_test";
  fs::create_directories(dir);
  std::ofstream(dir / "p.anim") << "anim be 2:1 2:1 2:1 ffff:0\n";
  std::ofstream f(dir / "weapons.txt");
  f << "equip 0 0 0 0 3 -1 0 36 5 8 4 0 Empty hand\n";
  for (int i = hand_item::ANTIVENOM; i <= hand_item::MANNA_PRISM; ++i)
    f << "equip " << i << " 0 0 0 " << int(item::MEDICINE) << " -1 131 190 0 0 0 0 Drink\neuse " << i << " 55 " << i - hand_item::ANTIVENOM << " 1 0 0 1 0 0 0 0\n";
  return dir;
}

static void test_drinks() {
  const fs::path dir = weapon_file();
  std::string err;
  for (int item = hand_item::ANTIVENOM; item <= hand_item::MANNA_PRISM; ++item) {
    if (!HandItems::is_drink(item)) continue;
    const int row = item - hand_item::ANTIVENOM;
    // The eleven of the shop's stat and resist drinks, then the twelfth buff; the rest cure or heal.
    for (const int does : {row % Status::BUFFS, (row + 6) % Status::BUFFS, 0x80 + row % 8}) {
      words_on(true);
      std::vector<int> all(20, 0x82);
      all[size_t(row)] = does;
      cues(all);
      Game g;
      g.set_room(hall());
      CHECK(g.load_player_anims((dir / "p.anim").string(), err), "%s", err.c_str());
      CHECK(g.load_weapons((dir / "weapons.txt").string(), err), "%s", err.c_str());
      run(g, 10);
      g.mutable_status().equipment[slot::HAND_1] = item;
      g.step(InputFrame{BTN_ATTACK});
      int f = 0;
      for (; f < 60 && showing(g).empty(); ++f) {
        if (f < 5) CHECK(showing(g).empty(), "not before its show is over");
        run(g, 1);
      }
      if (does < 0x80) {
        CHECK(showing(g) == std::vector<int>{sw::DEF + does}, "drink %d, buff %d: %d words", item, does, int(showing(g).size()));
        CHECK(g.status().buffs[size_t(does)] > 0 && f >= kCueFrames - 1 && f <= kCueFrames + 2, "as its show ends (%d)", f);
      } else {
        CHECK(showing(g).empty(), "drink %d, a cure: no word", item);
      }
    }
  }
  fs::remove_all(dir);
  words_on(false);
}

// Each of the Shield Rod's blessings ends with the word of its own buff.
static void test_blessings() {
  words_on(true);
  std::vector<int> own(20, 0x82);
  for (const auto& [row, buff] : {std::pair{8, Status::MORE_DEF}, {7, Status::MORE_ATTACK}, {6, Status::MORE_INT}, {9, Status::LESS_FIRE},
                                  {10, Status::LESS_THUNDER}, {15, Status::LESS_DARK}})
    own[size_t(row)] = buff;
  cues(own);
  const Room r = hall();
  Player p;
  p.spawn(r);
  for (const auto& [which, buff] : {std::pair{int(blessing::DEFENCE), Status::MORE_DEF}, {blessing::ATTACK, Status::MORE_ATTACK},
                                    {blessing::WITS, Status::MORE_INT}, {blessing::FIRE, Status::LESS_FIRE},
                                    {blessing::THUNDER, Status::LESS_THUNDER}, {blessing::DARK, Status::LESS_DARK}}) {
    HandShots hands;
    std::vector<int> given;
    for (int f = 0; f < 40; ++f) {
      HandContext c;
      c.room = &r;
      c.player = &p;
      c.random = [] { return 0; };
      if (!f) hands.bless(which, c);
      hands.update(c);
      given.insert(given.end(), c.given.begin(), c.given.end());
    }
    CHECK(given == std::vector<int>{buff}, "blessing %d: %d given", which, int(given.size()));
    CHECK(word_for_buff(buff) == int(sw::DEF) + int(buff), "and its word");
  }
  CHECK(word_for_buff(-1) == -1 && word_for_buff(99) == -1, "no such buff");
  words_on(false);
  CHECK(word_for_buff(0) == -1, "nor without the table");
}

// The faerie gives him a resist potion once an element has struck him ten
// times over: the potion's own show, and its word.
static void test_faerie() {
  const fs::path dir = weapon_file();
  std::string err;
  words_on(true);
  constexpr int kRow = 9, kItem = hand_item::ANTIVENOM + kRow;
  std::vector<int> all(20, 0x82);
  all[kRow] = Status::LESS_FIRE;
  cues(all);
  std::vector<std::pair<size_t, long long>> poses, skills, resists;
  for (size_t k = 0; k < 324; ++k) poses.push_back({k * 2, k == 60 ? 0 : 1});
  for (size_t k = 0; k < 10; ++k) { skills.push_back({k * 7, 1}); skills.push_back({k * 7 + 5, 100}); }
  for (size_t k = 0; k < 6; ++k) { resists.push_back({k * 4, Status::LESS_FIRE}); resists.push_back({k * 4 + 1, kItem}); }
  fill("fam.faerie.poses", poses);
  fill("fam.faerie.anims", {}, kFamiliarProgram + 0x2600);  // (every animation the same one)
  fill("fam.faerie.levels", skills);
  fill("fam.faerie.resists", resists);
  Game g;
  g.set_room(hall());
  CHECK(g.load_weapons((dir / "weapons.txt").string(), err), "%s", err.c_str());
  run(g, 30);
  Status& s = g.mutable_status();
  s.hp = s.hp_max = 5000;
  s.hand_count[size_t(kItem)] = 1;
  g.mutable_relics().obtain(Relics::FIRST_CARD + Familiar::FAERIE);
  g.mutable_relics().call_familiar(Familiar::FAERIE);
  run(g, 30);
  int f = 0;
  for (; f < 2000 && showing(g).empty(); ++f)
    if (f % 90 == 0 && f <= 990) strike(g, 0x8000, 1);
    else run(g, 1);
  CHECK(f > 900 && g.status().buffs[Status::LESS_FIRE] > 0 && !s.hand_count[size_t(kItem)], "she gives it to him");
  CHECK(showing(g) == std::vector<int>{sw::FIRE}, "and its word shows (%d words after %d frames)", int(showing(g).size()), f);
  for (const char* id : {"fam.faerie.poses", "fam.faerie.anims", "fam.faerie.levels", "fam.faerie.resists"}) table(id)->set({});
  fs::remove_all(dir);
  words_on(false);
}

// ---- how a word moves ----

static void test_course() {
  words_on(true);
  for (const int margin : {0, 85})
    for (const auto& [which, aside, home] : {std::tuple{int(sw::GUARD), 0, 0x78}, {sw::POISON, 0, 0x78}, {sw::ATTACK, -6, 0x78}, {sw::ICE, 32, 0xB0}}) {
      StatusWords s;
      const fx x = FX(100), y = FX(120);
      const auto step = [&](bool ground = true) { s.update(x, y, ground, margin); };
      step(false);
      s.say(which);
      for (int k = 0; k < 30; ++k) step(false);
      CHECK(s.words.size() == 1 && !s.words[0].shown(), "it waits for the ground");
      step();
      CHECK(!s.words[0].shown(), "a frame more");
      step();
      auto w = [&]() -> const StatusWords::Word& { return s.words[0]; };
      CHECK(w().shown() && w().x == x + aside * FX(1) && w().y == FX(152) && w().half_w == kWide / 2 && !w().half_h,
            "word %d opens 32 px below him, %d aside", which, aside);
      s.update(x + FX(50), y - FX(50), false, margin);
      CHECK(w().x == x + aside * FX(1) && w().y == FX(152), "and stays there");
      int tall = w().half_h, low = 99, held = 1;
      while (w().phase == Phase::Held) { step(); ++held; tall = std::max(tall, w().half_h); low = std::min(low, w().half_h); }
      CHECK(held == 56 && tall == 6 && low == 2 && w().half_h == 4, "held %d frames, %d to %d high", held, low * 2, tall * 2);
      int away = 0, longest = 0;
      fx last = w().x;
      while (!s.words.empty() && w().phase == Phase::Leaving) {
        step();
        ++away;
        if (s.words.empty() || w().phase != Phase::Leaving) break;
        CHECK(w().x - last == (6 + away) * FX(1) && w().half_w == kWide / 2 + 5 * away, "faster and longer");
        CHECK(w().half_h == std::max(1, 4 - away) && w().specks.empty(), "and thinner");
        last = w().x;
        longest = w().half_w;
      }
      CHECK(last <= FX(384) + margin * FX(1) && longest > 60, "off to the right in %d frames", away);
      if (which == sw::GUARD) { CHECK(s.words.empty(), "GUARD is over"); continue; }
      CHECK(s.words.size() == 1 && w().y == FX(32) && w().x == FX(384) + margin * FX(1), "back along the top");
      int back = 0, clinks = 0;
      size_t most = 0;
      while (w().phase == Phase::Returning) { step(); ++back; clinks += s.clink; most = std::max(most, w().specks.size()); }
      CHECK(w().x == home * FX(1) && w().half_w == kWide / 2 && clinks == 1, "word %d stops at %d with a clink", which, home);
      CHECK(back == (384 + margin - home + 9) / 10 && most == 12, "in %d frames, twelve specks behind it", back);
      int rests = 0;
      while (w().phase == Phase::Resting) { step(); ++rests; CHECK(!s.clink, "once"); if (rests == 12) CHECK(w().specks.empty(), "they are gone"); }
      CHECK(rests == 96, "there %d frames", rests);
      while (!s.words.empty()) {
        last = w().x;
        step();
        if (!s.words.empty()) CHECK(w().x < last && w().x >= FX(-128) - margin * FX(1) && !w().specks.empty(), "off to the left");
      }
    }
  // Low on the screen it is kept in the picture; two go side by side in time.
  StatusWords s;
  s.say(sw::STONE);
  s.say(sw::CURSE);
  s.update(FX(100), FX(200), true, 0);
  s.update(FX(100), FX(200), true, 0);
  CHECK(s.words.size() == 2 && s.words[0].y == FX(0xD8) && s.words[1].shown(), "no lower than 0xD8");
  s.say(sw::COUNT);
  s.say(-1);
  CHECK(s.words.size() == 2, "no such word");
  // He was on the ground a frame ago: that will do.
  s.clear();
  s.update(0, 0, true, 0);
  s.say(sw::CURSE);
  s.update(0, 0, false, 0);
  CHECK(s.words[0].phase == Phase::Opening, "just off his feet");
  words_on(false);
}

// ---- what is drawn ----

// How far the picture's own colour reaches across row y, or none.
static std::pair<int, int> across(const Framebuffer& fb, int y, uint32_t c) {
  std::pair<int, int> r{-1, -1};
  for (int x = 0; x < fb.width(); ++x)
    if (fb.get(x, y) == c) { if (r.first < 0) r.first = x; r.second = x; }
  return r;
}

static void test_drawn() {
  words_on(true);
  // The page: 2 where a plain word is, 3 "up", 4 "resist", 0 around them.
  SpriteBank bank;
  SpriteSet::Part page;
  page.w = page.h = 256;
  page.index.assign(256 * 256, 0);
  for (int k = 0; k < sw::COUNT; ++k)
    for (int v = 0; v < 8; ++v)
      for (int u = 0; u < (k == sw::PART_UP ? kUpWide : k == sw::PART_RESIST ? kResistWide : kWide); ++u)
        page.index[size_t(v_of(k) + v) * 256 + size_t(u_of(k) + u)] = uint8_t(k == sw::PART_UP ? 3 : k == sw::PART_RESIST ? 4 : 2);
  bank.sets["fxpages"].frames = {{}, {page}};
  constexpr uint16_t kRed = 0x001F, kGreen = 0x03E0, kBlue = 0x7C00, kWrong = 0x7FFF;
  for (int layout = 1; layout <= 3; ++layout) bank.palettes.palettes[0x180 + layout] = {0, kWrong, kRed, kGreen, kBlue};
  constexpr int kOff = 85;
  for (const int which : {int(sw::CURSE), int(sw::LCK), int(sw::HOLY)}) {
    StatusWords s;
    s.say(which);
    for (int k = 0; k < 57; ++k) s.update(FX(100), FX(100), true, kOff);  // 8 px high again
    CHECK(s.words[0].half_h == 4, "at rest");
    Framebuffer fb(426, SCREEN_H);
    draw_status_words(fb, s, &bank, kOff);
    const int aside = which == sw::LCK ? -6 : which == sw::HOLY ? 32 : 0, left = 100 + aside - 10 + kOff;
    const auto word = across(fb, 132, psx_rgb(kRed)), up = across(fb, 132, psx_rgb(kGreen)), resist = across(fb, 132, psx_rgb(kBlue));
    CHECK(word == std::pair(left, left + 19), "word %d from %d to %d", which, word.first, word.second);
    CHECK(which == sw::LCK ? up == std::pair(left + 20, left + 29) : up.first < 0, "\"up\" right after it (%d to %d)", up.first, up.second);
    CHECK(which == sw::HOLY ? resist == std::pair(left - 43, left - 4) : resist.first < 0, "\"resist\" before it (%d to %d)", resist.first, resist.second);
    CHECK(across(fb, 127, psx_rgb(kRed)).first < 0 && across(fb, 128, psx_rgb(kRed)).first == left && across(fb, 135, psx_rgb(kRed)).first == left &&
              across(fb, 136, psx_rgb(kRed)).first < 0, "eight rows");
    // Stand-ins: labelled boxes in the same places.
    Framebuffer plain(426, SCREEN_H);
    draw_status_words(plain, s, nullptr, kOff);
    int from = 999, to = -1;
    for (int x = 0; x < plain.width(); ++x)
      if (plain.get(x, 128) != plain.get(0, 0)) { from = std::min(from, x); to = std::max(to, x); }
    CHECK(from == (which == sw::HOLY ? left - 43 : left) && to == (which == sw::LCK ? left + 29 : left + 19), "a box from %d to %d", from, to);
    // On its way back the specks trail behind it, falling.
    while (s.words[0].phase != Phase::Returning || s.words[0].x > FX(200)) s.update(FX(100), FX(100), true, kOff);
    Framebuffer way(426, SCREEN_H);
    draw_status_words(way, s, &bank, kOff);
    int specks = 0;
    for (int y = 33; y < 60; ++y)
      for (int x = 0; x < way.width(); ++x) specks += way.get(x, y) == rgb(128, 128, 128);
    CHECK(specks == 11, "%d specks below the line", specks);
  }
  words_on(false);
}

// In a game: drawn over the room, moving on over "LEVEL UP", heard once, kept
// through a door's way of moving rooms, gone with a new start.
static void test_in_game() {
  words_on(true);
  for (const int width : {ORIGINAL_SCREEN_W, 426}) {
    Game g;
    g.set_view_width(width);
    g.set_room(hall(60, 15, 30));
    run(g, 10);
    g.mutable_status().hp = g.mutable_status().hp_max = 200;
    Framebuffer before(width, SCREEN_H), after(width, SCREEN_H);
    strike(g, ELEMENT_POISON);
    g.take_sound_events();
    int shown_at = -1, clinks = 0, f = 0;
    for (; f < 600 && !showing(g).empty(); ++f) {
      const uint64_t hash = g.state_hash();
      if (shown_at < 0 && g.status_words().words[0].shown()) {
        shown_at = f;
        const Player& p = g.player();
        const StatusWords::Word& w = g.status_words().words[0];
        // (the view may have moved on by a pixel or two since)
        CHECK(std::abs(fx_floor(w.x) + g.scenery_offset() - (fx_floor(p.x) - g.view_x())) <= 4, "at his place in a %d px picture", width);
        run(g, 10);
        g.render(after);
        int boxed = 0;
        for (int y = 0; y < SCREEN_H; ++y)
          for (int x = 0; x < width; ++x) boxed += after.get(x, y) == rgb(200, 120, 230);
        CHECK(boxed >= 2 * kWide, "its stand-in is drawn (%d)", boxed);
        continue;
      }
      g.render(before);
      CHECK(g.state_hash() == hash, "drawing changes nothing");
      run(g, 1);
      for (int id : g.take_sound_events()) clinks += id == sfx::GUARD_TINK;
    }
    CHECK(shown_at > 0 && clinks == 1 && f < 400, "shown after %d frames, %d clinks, over after %d", shown_at, clinks, f);
    strike(g, ELEMENT_POISON);
    g.reset();
    CHECK(showing(g).empty(), "a new start clears it");
  }
  words_on(false);
}

int main() {
  test_blows();
  test_last_blows();
  test_toadstool();
  test_drinks();
  test_blessings();
  test_faerie();
  test_course();
  test_drawn();
  test_in_game();
  if (g_failures) std::printf("%d failures\n", g_failures);
  else std::printf("all word tests passed\n");
  return g_failures != 0;
}
