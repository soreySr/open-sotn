// Checks of the numbers of blows and cures (hit_numbers.h): how each kind
// looks and moves, that what he loses reaches the health display just before
// the HP shown there counts down, and that his real HP waits for nothing.
// Rooms, blows and pictures are made up for the tests.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "requiem/framebuffer.h"
#include "requiem/game.h"
#include "requiem/hit_numbers.h"
#include "requiem/hud.h"
#include "requiem/import_gfx.h"
#include "requiem/room.h"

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

// --- made pictures ---------------------------------------------------------

// The page of figures: 1-9 and 0 each in a colour of its own (1 to 10), then
// CRITICAL!! (11), GUARD (12), and 13 wherever nothing should be cut from.
// Every palette's colours are told apart by their red, and all are full blue.
enum { CRITICAL = 11, GUARD = 12, WRONG = 13 };
constexpr int kGuardColours = 0, kRed = 2, kBlue = 4, kViolet = 6, kGreen = 8;  // palettes, from 0x1B0

static std::string pictures() {
  static const std::string dir = [] {
    const auto d = std::filesystem::temp_directory_path() / ("requiem_hit_numbers_" + std::to_string(std::rand()));
    std::filesystem::create_directories(d);
    std::vector<uint8_t> page(256 * 256, WRONG);
    const auto cell = [&](int u, int v, int w, int h, int ink) {
      for (int y = v; y < v + h; ++y)
        for (int x = u; x < u + w; ++x) page[size_t(y * 256 + x)] = uint8_t(ink);
    };
    for (int k = 0; k < 10; ++k) cell(32 + 8 * k, 64, 8, 9, k + 1);
    cell(32, 74, 34, 8, CRITICAL);
    cell(67, 74, 22, 8, GUARD);
    std::vector<std::pair<int, std::vector<uint16_t>>> palettes;
    for (int p = 0; p < 9; ++p) {
      std::vector<uint16_t> c(16, 0);
      for (int k = 1; k < 16; ++k) c[size_t(k)] = uint16_t(0x8000 | 31 << 10 | (2 * k) << 5 | (3 * p + 1));
      palettes.push_back({0x1B0 + p, c});
    }
    CHECK(write_index_set((d / "fxpages.isprites").string(), {{}, {IndexPart{0, 0, 256, 256, 0, page}}}) &&
              write_palettes((d / "test.palettes").string(), palettes), "written");
    return d.string();
  }();
  return dir;
}

struct Seen { int x0 = 9999, y0 = 9999, x1 = -1, y1 = -1, dots = 0; int palette = -1; bool wrong = false;
  double x() const { return (x0 + x1 + 1) / 2.0; }
  double y() const { return (y0 + y1 + 1) / 2.0; }
};
// Where one of the made palettes' colours are in a picture (`ink` 0: all).
static Seen look(const Framebuffer& fb, int palette, int ink = 0) {
  Seen s;
  for (int k = 1; k < 16; ++k) {
    if (ink && ink != k) continue;
    const uint32_t c = psx_rgb(uint16_t(31 << 10 | (2 * k) << 5 | (3 * palette + 1)));
    for (int y = 0; y < fb.height(); ++y)
      for (int x = 0; x < fb.width(); ++x) {
        if (fb.get(x, y) != c) continue;
        s.x0 = std::min(s.x0, x); s.x1 = std::max(s.x1, x);
        s.y0 = std::min(s.y0, y); s.y1 = std::max(s.y1, y);
        ++s.dots;
        s.palette = palette;
        s.wrong |= k == WRONG;
      }
  }
  return s;
}
static int count(const Framebuffer& fb, uint32_t c) {
  return int(std::count(fb.data(), fb.data() + size_t(fb.width()) * size_t(fb.height()), c));
}

// --- a hall ----------------------------------------------------------------

static Room hall(int width, const char* id = "test_00") {
  std::string text = "name t\n---\n", err;
  for (int y = 0; y < 15; ++y) {
    std::string row(size_t(width), y < 13 ? '.' : '#');
    row.front() = row.back() = '#';
    if (y == 12) row[20] = 'P';
    text += row + "\n";
  }
  Room r;
  CHECK(parse_room_text(text, r, err), "%s", err.c_str());
  r.stage = "test";
  r.id = id;
  return r;
}

struct Play {
  Game g;
  Framebuffer fb;
  explicit Play(bool art = true, int view = 426) : fb(view, SCREEN_H) {
    std::string err;
    g.set_view_width(view);
    if (art) CHECK(g.load_sprite_sets(pictures(), err), "%s", err.c_str());
    g.set_room(hall(60));
    rest(10);
    g.status_mut().hp_max = 200;
    g.status_mut().hp = 150;
    rest(200);
  }
  void rest(int n) { for (int k = 0; k < n; ++k) g.step(InputFrame{0}); }
  const Framebuffer& picture() { g.render(fb); return fb; }
  int shown() const { return g.health_display().display_hp; }
  Enemy& put(int x, int y, int half, int hp) {
    g.spawn_enemy(EnemyKind::Dummy, x, y);
    Enemy& e = const_cast<Enemy&>(g.enemies().back());
    e.x = fx_from_int(x);
    e.y = fx_from_int(y);
    e.half_w = e.half_h = half;
    e.off_y = e.off_back = 0;
    e.hitbox_state = 0;
    e.hp = e.max_hp = hp;
    return e;
  }
  // A blow on him; what it took.
  int struck(int damage) {
    const int before = g.status().hp;
    Enemy& e = put(fx_floor(g.player().x), fx_floor(g.player().y), 12, 500);
    e.hitbox_state = 1;
    e.contact_damage = damage;
    for (int k = 0; k < 5 && g.status().hp == before; ++k) rest(1);
    for (Enemy& all : const_cast<std::vector<Enemy>&>(g.enemies())) all.gone = true;
    return before - g.status().hp;
  }
};

// --- what he loses ---------------------------------------------------------

static void test_it_flies_to_the_display() {
  for (const SafeMargins m : {SafeMargins{}, SafeMargins{58, 12}}) {
    Play t;
    t.g.set_safe_margins(m);
    const Player& p = t.g.player();
    const int took = t.struck(60);
    CHECK(took > 9 && took < 100, "two figures (%d)", took);
    CHECK(t.g.status().hp == 150 - took && t.shown() == 150, "the HP is gone at once, the one shown isn't");
    const double x = fx_floor(p.x) - t.g.view_x(), y = fx_floor(p.y) - t.g.camera_y();
    const double at_x = m.left + HUD_EDGE + 11 + 8, at_y = m.top + HUD_EDGE + 51 - 16;
    Seen rests, landed;
    double before = 9999;
    int specks = 0;
    for (int f = 1; f < 64; ++f) {
      t.rest(1);
      const Seen s = look(t.picture(), kRed);
      CHECK(s.dots > 0 && !s.wrong, "it is there, in red (frame %d)", f);
      CHECK(look(t.fb, kRed + 1).dots == 0, "and steady");
      CHECK(t.shown() == 150 && t.g.status().hp == 150 - took, "nothing has counted yet (frame %d)", f);
      if (f == 8) CHECK(s.y1 - s.y0 + 1 == 20, "swollen (%d high)", s.y1 - s.y0 + 1);
      if (f == 30) rests = s;
      if (f > 20 && f <= 44) CHECK(s.x0 == rests.x0 || f < 30, "it waits, on the screen");
      if (f > 44 && f <= 60) {
        const double d = std::hypot(s.x() - at_x, s.y() - at_y);
        CHECK(d < before + 4, "nearer (%.0f, %.0f, frame %d)", d, before, f);
        before = d;
        specks += count(t.fb, rgb(255, 0x40, 0x40)) > 0;
      }
      if (f == 60) landed = s;
    }
    CHECK(std::abs(rests.x() - x) <= 6 && std::abs(rests.y() - (y - 16 - 12)) <= 6, "first over him (%.0f, %.0f; he at %.0f, %.0f)", rests.x(), rests.y(), x, y);
    CHECK(std::abs(landed.x() - at_x) <= 2 && std::abs(landed.y() - at_y) <= 1, "then at the display (%.0f, %.0f, not %.0f, %.0f)", landed.x(), landed.y(), at_x, at_y);
    CHECK(landed.x1 - landed.x0 < 8, "small (%d wide)", landed.x1 - landed.x0 + 1);
    CHECK(specks >= 15, "dropping specks (%d frames)", specks);
    t.rest(1);
    CHECK(t.shown() < 150, "and only now does the display count (%d)", t.shown());
    int more = 0;
    while (look(t.picture(), kRed).dots && more < 200) t.rest(1), ++more;
    CHECK(more + 64 == HitNumbers::TAKEN_FRAMES, "there for %d frames", more + 64);
  }
}

// It stays where it is on the screen, whatever the room does under it, and in
// an old-shaped picture too.
static void test_on_the_screen() {
  for (const int view : {ORIGINAL_SCREEN_W, 426}) {
    Play t(true, view);
    t.g.place_player(300, 180);
    t.rest(120);
    t.struck(20);
    t.rest(25);
    const Seen first = look(t.picture(), kRed);
    const int cam = t.g.view_x();
    for (int k = 0; k < 15; ++k) t.g.place_player(300 + 8 * k, 180), t.rest(1);
    const Seen later = look(t.picture(), kRed);
    CHECK(t.g.view_x() != cam, "the picture moved on");
    CHECK(first.dots > 0 && first.x0 == later.x0 && first.y0 == later.y0, "and it didn't (%d, %d)", first.x0, later.x0);
  }
}

static void test_colours() {
  {  // A cure: green.
    Play t;
    t.g.status_mut().equipment[slot::HAND_2] = hand_item::POTION;
    t.g.status_mut().hand_count[hand_item::POTION] = 1;
    for (int k = 0; k < 200 && t.g.status().hp == 150; ++k) t.g.step(InputFrame{uint16_t(k < 4 ? BTN_ATTACK2 : 0)});
    t.rest(30);
    CHECK(look(t.picture(), kGreen).dots > 0 && look(t.fb, kRed).dots == 0, "given: green");
    CHECK(t.g.status().hp > 150 && t.shown() == 150, "and his at once");
  }
  // Nothing taken: blue.
  HitNumbers n;
  n.take(0, false, {100, 100});
  for (int k = 0; k < 30; ++k) n.update({2, 2}, {0, 0}, false);
  FxList list;
  n.show_taken(list, {2, 2}, {0, 0});
  CHECK(list.prims.size() == 1 && list.prims[0].palette == 0x1B4 && list.prims[0].u[0] == 104, "a blue nought");
}

// The blow that kills him: no waiting, and he is dead as it falls.
static void test_death() {
  Play t;
  t.g.status_mut().hp = 20;
  t.rest(150);
  t.struck(300);
  CHECK(t.g.status().hp == 0 && t.g.dying(), "dead at once");
  t.rest(1);
  CHECK(t.shown() < 20, "the count doesn't wait for the number");
  t.rest(20);
  CHECK(look(t.picture(), kRed).dots > 0, "which is there all the same");
}

// Struck twice: two numbers, each on its own way. A cure on the way counts
// from the real HP.
static void test_two() {
  Play t;
  const int first = t.struck(60);
  t.rest(20);
  t.g.status_mut().hp += 30;
  CHECK(t.g.status().hp == 180 - first, "what he has is what he has");
  HitNumbers n;
  n.take(12, false, {200, 100});
  for (int k = 0; k < 50; ++k) n.update({2, 2}, {0, 0}, false);
  n.take(7, false, {220, 100});
  n.update({2, 2}, {0, 0}, false);
  CHECK(n.taken.size() == 2 && n.taken[0].age == 51 && n.taken[1].age == 1, "both go on");
  for (int k = 0; k < 20; ++k) n.take(1, false, {0, 0});
  CHECK(n.taken.size() == HitNumbers::MOST_TAKEN, "no more than there is room for");
  // The room is left: they are gone.
  Game g;
  g.set_room(hall(60));
  t.g.set_room(hall(60));
  CHECK(t.g.hit_numbers().taken.empty(), "not in another room");
}

// --- on others -------------------------------------------------------------

enum class Skin { Soft, Immune, Drinks, Kept, NoHp };

// He strikes something beside him; the frames since are the caller's.
static void strike(Play& t, Skin skin, bool lucky) {
  EnemyDefs defs = builtin_enemy_defs();
  EnemyDef& d = defs["dummy"];
  d.defense = 0;
  d.flags = skin == Skin::Kept ? eflag::KEEP_ALIVE : 0;
  if (skin == Skin::Immune) d.immune = 0xFFFF;
  if (skin == Skin::Drinks) d.absorb = 0xFFFF;
  t.g.set_enemy_defs(defs);
  if (lucky) t.g.status_mut().stats_total[stat::LCK] = 60000;
  else t.g.status_mut().stats_total[stat::LCK] = 0;
  const bool left = t.g.player().facing_left;
  Enemy& e = t.put(fx_floor(t.g.player().x) + (left ? -30 : 30), fx_floor(t.g.player().y), 16, 400);
  if (skin == Skin::NoHp) e.hp = e.max_hp = 0;  // a shield, a weapon in a hand
  e.def_name = "dummy";
  e.flags = d.flags;
  e.hitbox_state = 2;
  for (int k = 0; k < 40 && t.g.hit_numbers().dealt.empty(); ++k) {
    e.x = fx_from_int(fx_floor(t.g.player().x) + (left ? -30 : 30));
    t.g.step(InputFrame{uint16_t(k < 2 ? BTN_ATTACK : 0)});
    if (e.hp != 400 && skin != Skin::NoHp && t.g.hit_numbers().dealt.empty()) break;
  }
  for (Enemy& all : const_cast<std::vector<Enemy>&>(t.g.enemies())) all.gone = true;
}

static void test_dealt() {
  {
    Play t;
    strike(t, Skin::Soft, false);
    CHECK(t.g.hit_numbers().dealt.empty(), "without the Spirit Orb nothing shows");
  }
  {
    Play t;
    t.g.mutable_relics().spirit_orb = true;
    strike(t, Skin::Kept, false);
    CHECK(t.g.hit_numbers().dealt.empty(), "nor on what never leaves");
  }
  // Only what a blow takes shows: nothing on what can't be harmed by it.
  for (const Skin skin : {Skin::Immune, Skin::Drinks, Skin::NoHp}) {
    Play t;
    t.g.mutable_relics().spirit_orb = true;
    const int before = t.g.hits_landed();
    strike(t, skin, false);
    CHECK(t.g.hits_landed() > before && t.g.hit_numbers().dealt.empty(), "struck, not harmed: no number (skin %d)", int(skin));
  }
  const struct { Skin skin; bool lucky; int colours, ink; } kinds[] = {
      {Skin::Soft, false, kRed, 0}, {Skin::Soft, true, kViolet, CRITICAL}};
  for (const auto& kind : kinds) {
    Play t;
    t.g.mutable_relics().spirit_orb = true;
    strike(t, kind.skin, kind.lucky);
    CHECK(t.g.hit_numbers().dealt.size() == 1, "a number");
    if (t.g.hit_numbers().dealt.empty()) continue;
    const HitNumbers::Dealt n = t.g.hit_numbers().dealt[0];
    const int him = fx_floor(t.g.player().x), beyond = him + (t.g.player().facing_left ? -30 : 30);
    CHECK(n.at.x != beyond && std::min(him, beyond) <= n.at.x && n.at.x <= std::max(him, beyond), "between the two (%d, %d, %d)", him, n.at.x, beyond);
    Seen at_10;
    for (int f = 1; f < 64; ++f) {
      t.rest(1);
      const Framebuffer& fb = t.picture();
      if (f > 58) continue;  // (see-through)
      const Seen now = look(fb, kind.colours + (f & 1)), other = look(fb, kind.colours + 1 - (f & 1));
      CHECK(now.dots > 0 && !now.wrong && !other.dots, "two colours by turns (kind %d, frame %d)", kind.colours, f);
      if (kind.ink) CHECK(look(fb, kind.colours + (f & 1), kind.ink).dots > 0, "with its word");
      if (f == 1 && !kind.ink) CHECK(now.x1 - now.x0 > 24 && now.y1 - now.y0 < 3, "a flat smear at first (%d x %d)", now.x1 - now.x0 + 1, now.y1 - now.y0 + 1);
      if (f == 4 && kind.ink) CHECK(now.y1 - now.y0 + 1 >= 18, "swollen at first");
      if (f == 30) at_10 = now;
      if (f == 50) CHECK(at_10.y0 - now.y0 == 10 && at_10.x0 == now.x0, "rising half a pixel a frame (%d)", at_10.y0 - now.y0);
    }
    t.rest(1);
    CHECK(t.g.hit_numbers().dealt.empty(), "gone after 63 frames");
  }
}

// The figures themselves, cut from the right places and in the right order.
static void test_figures() {
  Play t;
  for (const int amount : {5, 40, 307, 1289}) {
    HitNumbers n;
    n.strike(HitNumbers::Blow::Plain, amount, {200, 100});
    n.take(amount, false, {100, 100});
    for (int k = 0; k < 30; ++k) n.update({2, 2}, {0, 0}, false);
    for (const bool his : {true, false}) {
      FxList list;
      if (his) n.show_taken(list, {2, 2}, {0, 0});
      else n.show_dealt(list);
      std::sort(list.prims.begin(), list.prims.end(), [](const FxPrim& a, const FxPrim& b) { return a.x[0] < b.x[0]; });
      std::string read;
      double middle = 0;
      for (const FxPrim& p : list.prims) {
        read += char('0' + ((p.u[0] - 32) / 8 + 1) % 10);
        middle += (p.x[0] + p.x[1]) / 2.0 / double(list.prims.size());
        CHECK(p.v[0] == 64 && p.v[2] == 73 && p.u[1] - p.u[0] == (his ? 8 : 6), "one figure's place on the page");
      }
      CHECK(read == std::to_string(amount), "it reads %s, not %d", read.c_str(), amount);
      CHECK(std::abs(middle - (his ? 100 : 200)) <= 5, "about its middle (%.1f)", middle);
    }
  }
}

// While "LEVEL UP" shows, his own go on and the others wait.
static void test_standing_still() {
  HitNumbers n;
  n.strike(HitNumbers::Blow::Plain, 5, {0, 0});
  n.take(5, false, {0, 0});
  for (int k = 0; k < 10; ++k) n.update({2, 2}, {0, 0}, true);
  CHECK(n.dealt[0].age == 0 && n.taken[0].age == 10, "%d, %d", n.dealt[0].age, n.taken[0].age);
}

// The box that names enemies and finds is at the top right, and under the
// display where the picture is narrow: wherever his number flies, it passes
// over the box, not under it, and the display is as it was.
static void test_over_the_name_box() {
  int crossed = 0;
  for (const int view : {ORIGINAL_SCREEN_W, 342, 426})
    for (const SafeMargins m : {SafeMargins{}, SafeMargins{36, 9, 36}})
      for (const HitNumbers::Spot from : {HitNumbers::Spot{view / 2, 180}, HitNumbers::Spot{view - 30, 90}, HitNumbers::Spot{view - 60, 50}}) {
        Play t(true, view);
        t.g.set_safe_margins(m);
        Game::Notice& named = const_cast<Game::Notice&>(t.g.notice());
        const_cast<HitNumbers&>(t.g.hit_numbers()).take(188, false, from);
        for (int f = 1; f < HitNumbers::TAKEN_FRAMES; ++f) {
          t.rest(1);
          named = {};
          const Framebuffer without = t.picture();
          named = {"Made Up Long Knight", 100, true};
          t.picture();
          const Seen a = look(without, kRed), b = look(t.fb, kRed);
          CHECK(a.dots == b.dots && a.x0 == b.x0 && a.y1 == b.y1, "%d wide, margin %d, from %d,%d, frame %d: %d dots of %d", view, m.left,
                from.x, from.y, f, b.dots, a.dots);
          Seen box;  // where the name's box changes the picture
          bool display = true;
          for (int y = 0; y < without.height(); ++y)
            for (int x = 0; x < without.width(); ++x) {
              const bool same = without.get(x, y) == t.fb.get(x, y);
              if (!same) {
                box.x0 = std::min(box.x0, x); box.x1 = std::max(box.x1, x);
                box.y0 = std::min(box.y0, y); box.y1 = std::max(box.y1, y);
              }
              display &= same || x >= m.left + HUD_EDGE + HUD_W || y >= m.top + HUD_EDGE + HUD_H;
            }
          crossed += a.x0 <= box.x1 && box.x0 <= a.x1 && a.y0 <= box.y1 && box.y0 <= a.y1;
          CHECK(display, "the display is the same (%d wide, frame %d)", view, f);
        }
      }
  CHECK(crossed > 50, "they did meet (%d frames)", crossed);
}

// Without the pictures the engine's own small figures go the same way.
static void test_standins() {
  Play t(false);
  t.struck(60);
  t.rest(30);
  const uint32_t red = rgb(255, 0x40, 0x40);
  const auto left_of = [&] {
    t.picture();
    for (int x = 0; x < t.fb.width(); ++x)
      for (int y = 0; y < t.fb.height(); ++y)
        if (t.fb.get(x, y) == red) return x;
    return -1;
  };
  const int first = left_of();
  t.rest(30);
  const int landed = left_of();
  CHECK(first > 100 && landed >= 0 && landed < 30, "from him (%d) to the display (%d)", first, landed);
}

int main() {
  test_it_flies_to_the_display();
  test_on_the_screen();
  test_colours();
  test_death();
  test_two();
  test_dealt();
  test_figures();
  test_standing_still();
  test_over_the_name_box();
  test_standins();
  if (g_failures) { std::printf("%d failure(s)\n", g_failures); return 1; }
  std::printf("hit numbers: ok\n");
  return 0;
}
