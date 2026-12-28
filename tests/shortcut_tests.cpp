// Checks of the short cut between the Royal Chapel and Olrox's Quarters
// (chapel_shortcut.cpp), in a room made up for the test: the chapel's side
// on the left, a slope two tiles long going down to the right, and the lower
// floor on the side of Olrox's Quarters.
#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

#include "requiem/collision.h"
#include "requiem/framebuffer.h"
#include "requiem/game.h"
#include "requiem/save.h"
#include "requiem/sfx_ids.h"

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

using Kind = Mechanism::Kind;

constexpr int kX = 240, kY = 175;       // the block's place: its foot at the head of the slope
constexpr int kUpper = 160, kLower = 192;  // the two floors

static Room passage(const char* stage = "dai") {
  std::string text = "name t\n---\n";
  for (int y = 0; y < 15; ++y) {
    std::string row(32, '.');
    for (int x = 0; x < 32; ++x) {
      const int floor = x < 15 ? 10 : x == 15 ? 11 : 12;
      if (y < 3 || y >= floor) row[size_t(x)] = '#';
    }
    if (y == 10) row[15] = '\\';
    if (y == 11) row[16] = '\\';
    if (y == 11) row[28] = 'P';
    text += row + "\n";
  }
  Room r;
  std::string err;
  CHECK(parse_room_text(text, r, err), "%s", err.c_str());
  r.id = "dai_80";
  r.stage = stage;
  r.objects.push_back({"block", kX, kY, 0});
  return r;
}

static const Mechanism* part(const Game& g, Kind k) {
  for (const Mechanism& m : g.mechanisms().list)
    if (m.kind == k) return &m;
  return nullptr;
}
static int px(const Game& g) { return fx_floor(g.player().x); }
static bool open_flag(const Game& g) { return g.castle_flags().has(UpperFlag::ChapelShortcut); }

// Into the room from one side or the other.
static void enter(Game& g, bool from_olrox, bool wide = false) {
  Room r = passage();
  r.spawn_tx = from_olrox ? 29 : 2;
  r.spawn_ty = (from_olrox ? kLower : kUpper) / 16 - 1;
  if (!wide) g.set_view_width(ORIGINAL_SCREEN_W);
  g.set_world({r}, 0);
  for (int k = 0; k < 20; ++k) g.step(InputFrame{0});
}
// The same with a game loaded that has these flags.
static void enter_with(Game& g, const CastleFlags& f, bool from_olrox) {
  enter(g, from_olrox);
  SaveData s = g.make_save(), loaded;
  s.castle = f;
  s.room = "dai_80";
  s.x = px(g);
  s.y = fx_floor(g.player().y);
  std::string err;
  CHECK(save_from_text(save_to_text(s), loaded, err), "%s", err.c_str());
  g.apply_save(loaded);
  for (int k = 0; k < 5; ++k) g.step(InputFrame{0});
}
// His middle column, head to foot, is clear of the block and of the walls.
static bool clear(const Game& g) {
  const int x = px(g), y = fx_floor(g.player().y);
  for (int dy = -16; dy <= 20; dy += 4)
    if ((classify(g.room(), x, y + dy).effects & fx_bits::BLOCK) == fx_bits::BLOCK) return false;
  return true;
}
// Whole jumps, one after another.
static uint16_t jump(int f) { return f % 60 < 30 ? BTN_JUMP : 0; }
static uint16_t tap(int f, uint16_t b) { return f % 24 < 12 ? b : 0; }

static void break_statue(Game& g) {
  for (int f = 0; f < 600 && px(g) > 272; ++f) g.step(InputFrame{BTN_LEFT});
  for (int f = 0; f < 900 && part(g, Kind::ShStatue); ++f) g.step(InputFrame{tap(f, BTN_ATTACK)});
  CHECK(!part(g, Kind::ShStatue), "the statue breaks");
}

static void test_from_the_chapel() {
  for (const bool wide : {false, true}) {
    Game g;
    enter(g, false, wide);
    CHECK(part(g, Kind::ShBlock) && part(g, Kind::ShLedge) && part(g, Kind::ShStatue), "all three are there");
    int far = 0;
    for (int f = 0; f < 1500; ++f) {
      g.step(InputFrame{uint16_t(BTN_RIGHT | jump(f) | tap(f + 9, BTN_ATTACK))});
      far = std::max(far, px(g));
    }
    CHECK(far <= kX - 32, "the block bars the way (he got to %d)", far);
    // Whatever reaches over the block does nothing to the statue.
    const_cast<Mechanisms&>(g.mechanisms()).attack(Rect{kX, kUpper - 32, 32, 40}, 50, 16);
    for (int f = 0; f < 5; ++f) g.step(InputFrame{0});
    CHECK(part(g, Kind::ShStatue) && !open_flag(g), "nor can the statue be harmed from here (wide %d)", wide);
    for (int f = 0; f < 600 && px(g) > 60; ++f) g.step(InputFrame{BTN_LEFT});
    CHECK(px(g) <= 60, "and he can go back the way he came");
  }
}

static void test_from_olrox() {
  Game g;
  enter(g, true);
  int near = 999;
  for (int f = 0; f < 900; ++f) {
    g.step(InputFrame{uint16_t(BTN_LEFT | jump(f))});
    near = std::min(near, px(g));
  }
  CHECK(near >= kX && near < kX + 16, "barred on this side too, up against the block (%d)", near);
  CHECK(part(g, Kind::ShStatue) && !open_flag(g), "and touching the statue does nothing");
  for (int f = 0; f < 200 && px(g) < 300; ++f) g.step(InputFrame{BTN_RIGHT});
  break_statue(g);
  CHECK(!open_flag(g), "the block still stands on that frame");
  g.step(InputFrame{0});
  CHECK(open_flag(g), "and then the castle remembers");
  int frames = 0, grinds = 0, still = 0;
  bool free = true;
  for (int at = 0; frames < 400 && still < 8; ++frames) {
    g.step(InputFrame{BTN_LEFT});  // leaning on it as it comes
    const Mechanism* b = part(g, Kind::ShBlock);
    const auto& heard = g.mechanisms().sounds;
    grinds += int(std::count(heard.begin(), heard.end(), int(sfx::WALL_DEBRIS_B)));
    still = b->x == at ? still + 1 : 0;
    at = b->x;
    free &= clear(g) && px(g) >= fx_floor(b->x);
  }
  const Mechanism* b = part(g, Kind::ShBlock);
  CHECK(b && fx_floor(b->x) == kX + 32 && fx_floor(b->y) == kY + 32, "down the slope to (%d, %d)", fx_floor(b->x) - kX, fx_floor(b->y) - kY);
  CHECK(frames - still >= 127 && frames - still <= 129 && grinds == 16, "a pixel in four frames, grinding (%d frames, %d sounds)", frames - still, grinds);
  CHECK(free, "it pushes him along and never onto him");
  for (int f = 0; f < 900 && px(g) > 100; ++f) g.step(InputFrame{uint16_t(BTN_LEFT | jump(f))});
  CHECK(px(g) <= 100, "the way is open to the chapel (%d)", px(g));

  // Kept in a save; one from before this has it shut.
  SaveData back;
  std::string err;
  CHECK(save_from_text(save_to_text(g.make_save()), back, err) && back.castle.has(UpperFlag::ChapelShortcut), "kept in a save: %s", err.c_str());
  CHECK(save_from_text("requiem_save 1\nupper " + std::to_string((1ull << int(UpperFlag::ChapelShortcut)) - 1) + "\n", back, err) && !back.castle.has(UpperFlag::ChapelShortcut) &&
            back.castle.has(UpperFlag::Hippogryph) && back.castle.has(UpperFlag::MetMariaDai),
        "an older save keeps what it had, and the statue");
}

// Walking in from the rooms on either side.
static void test_ways_in() {
  for (const bool from_olrox : {true, false}) {
    Room mid = passage(), side = passage(from_olrox ? "no2" : "dai");
    side.id = "side";
    side.objects.clear();
    mid.has_map = side.has_map = true;
    mid.map_x = 10;
    side.map_x = from_olrox ? 12 : 8;
    mid.map_y = side.map_y = 5;
    // Level with the way in, and nothing in between.
    for (int y = 3; y < 15; ++y)
      for (int x = 0; x < 32; ++x) side.codes[size_t(y * 32 + x)] = y >= (from_olrox ? 12 : 10) ? col::BLOCK : col::EMPTY;
    side.spawn_tx = from_olrox ? 3 : 28;
    side.spawn_ty = from_olrox ? 11 : 9;
    Game g;
    g.set_world({mid, side}, 1);
    if (from_olrox) {  // another stage: as the original's room teleports lead
      Game::StageData no2;
      no2.teleports.push_back(StageTeleport{11, 5, 11, 5, "dai_80", 500, kLower - 24});
      g.set_stage_data("no2", no2);
      g.set_stage_data("dai", Game::StageData{});
    }
    for (int f = 0; f < 600 && g.room().id == "side"; ++f) g.step(InputFrame{uint16_t(from_olrox ? BTN_LEFT : BTN_RIGHT)});
    CHECK(g.room().id == "dai_80", "walked in (in %s at %d, %d)", g.room().id.c_str(), px(g), fx_floor(g.player().y));
    for (int f = 0; f < 60; ++f) g.step(InputFrame{0});
    const Mechanism* s = part(g, Kind::ShStatue);
    CHECK(s && (s->hit_state != 0) == from_olrox, "the statue can be broken only from Olrox's Quarters (%d)", from_olrox);
    CHECK(clear(g), "and he stands clear");
  }
}

static void test_later_visits() {
  CastleFlags f;
  f.set(UpperFlag::ChapelShortcut);
  for (const bool from_olrox : {false, true}) {
    Game g;
    enter_with(g, f, from_olrox);
    CHECK(open_flag(g), "loaded with the way open");
    const Mechanism* b = part(g, Kind::ShBlock);
    CHECK(b && !part(g, Kind::ShStatue) && fx_floor(b->x) == kX + 32 && fx_floor(b->y) == kY + 32, "it stands open, no statue");
    const uint16_t way = from_olrox ? BTN_LEFT : BTN_RIGHT;
    bool free = true;
    for (int k = 0; k < 900 && (from_olrox ? px(g) > 60 : px(g) < 440); ++k) {
      g.step(InputFrame{uint16_t(way | jump(k))});  // it is 61 px high from the left
      free &= clear(g);
    }
    CHECK(from_olrox ? px(g) <= 60 : px(g) >= 440, "through, from %s (%d)", from_olrox ? "Olrox's Quarters" : "the chapel", px(g));
    CHECK(free, "never inside it");
    const Mechanism* now = part(g, Kind::ShBlock);
    CHECK(now && fx_floor(now->x) == kX + 32 && fx_floor(now->y) == kY + 32, "and it stays");
  }
}

// Gone from the room while it still slides, and standing on it.
static void test_in_between() {
  Game g;
  enter(g, true);
  break_statue(g);
  for (int k = 0; k < 40; ++k) g.step(InputFrame{0});
  CHECK(open_flag(g) && fx_floor(part(g, Kind::ShBlock)->x) < kX + 32, "half way");
  const CastleFlags f = g.castle_flags();
  Game later;
  enter_with(later, f, true);
  CHECK(fx_floor(part(later, Kind::ShBlock)->x) == kX + 32, "open when he comes back");

  for (const int off : {-2, 14}) {  // the block's top, and its ledge
    Game s;
    enter(s, true);
    break_statue(s);
    s.step(InputFrame{0});
    const Mechanism* b = part(s, Kind::ShBlock);
    const int top = off < 0 ? -108 : -73;
    s.place_player(kX + off, kY + top - 24 - 2);
    int held = 0;
    for (int k = 0; k < 100; ++k) {
      s.step(InputFrame{0});
      b = part(s, Kind::ShBlock);
      const int gap = fx_floor(s.player().y) + 24 - (fx_floor(b->y) + top);
      held += k > 20 && std::abs(gap) <= 2;
    }
    CHECK(held > 75, "he rides down on it (%d: %d frames)", off, held);
    CHECK(clear(s), "and isn't in it");
  }
}

static void test_elsewhere() {
  Game g;
  g.set_world({passage("no0")}, 0);
  for (int k = 0; k < 10; ++k) g.step(InputFrame{0});
  CHECK(!part(g, Kind::ShBlock), "another stage's object of this name is its own");
  // Drawn without pictures it shows, and drawing changes nothing.
  Game d;
  static const Tileset kNoTiles;
  Room full = passage();
  full.tiles = &kNoTiles;
  full.fg.assign(size_t(full.width * full.height), 0);
  d.set_view_width(ORIGINAL_SCREEN_W);
  d.set_world({full}, 0);
  for (int k = 0; k < 90; ++k) d.step(InputFrame{BTN_LEFT});
  Framebuffer with(ORIGINAL_SCREEN_W, SCREEN_H);
  const uint64_t before = d.state_hash();
  d.render(with);
  CHECK(d.state_hash() == before, "drawing leaves it alone");
  Game e;
  Room bare = full;
  bare.objects.clear();
  e.set_view_width(ORIGINAL_SCREEN_W);
  e.set_world({bare}, 0);
  for (int k = 0; k < 90; ++k) e.step(InputFrame{BTN_LEFT});
  Framebuffer without(ORIGINAL_SCREEN_W, SCREEN_H);
  e.render(without);
  e.place_player(px(d), fx_floor(d.player().y));  // he may have walked on
  e.step(InputFrame{0});
  e.render(without);
  const int cx = kX - 16 - d.camera_x(), cy = kUpper - 40 - d.camera_y();
  CHECK(std::abs(d.camera_x() - e.camera_x()) <= 4 && with.get(cx, cy) != without.get(cx, cy), "a box stands for the block");
  CHECK(with.get(cx + 24, cy + 40) != without.get(cx + 24, cy + 40), "and one for the statue");
}

int main() {
  test_from_the_chapel();
  test_from_olrox();
  test_ways_in();
  test_later_visits();
  test_in_between();
  test_elsewhere();
  if (g_failures) { std::printf("%d check(s) failed\n", g_failures); return 1; }
  std::printf("all short cut tests passed\n");
  return 0;
}
