// Checks of the health display (hud.h): its place in the picture's top left
// corner at every shape of picture and screen, over a bar and over a room; and
// how the HP it shows follows the real HP, which waits a moment after a blow.
// Rooms, pictures and screens are made up for the tests.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "requiem/framebuffer.h"
#include "requiem/game.h"
#include "requiem/hud.h"
#include "requiem/import_gfx.h"
#include "requiem/room_edges.h"
#include "requiem/touch_controls.h"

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

// --- the number ------------------------------------------------------------

// A hall with him standing in it, and his HP on show.
struct Hall {
  Game g;
  Hall() {
    std::string text = "name t\n---\n", err;
    for (int y = 0; y < 14; ++y) {
      std::string row(32, y < 12 ? '.' : '#');
      row.front() = row.back() = '#';
      if (y == 11) row[8] = 'P';
      text += row + "\n";
    }
    Room r;
    CHECK(parse_room_text(text, r, err), "%s", err.c_str());
    g.set_room(r);
    rest(10);
    g.status_mut().hp_max = 200;
    set_hp(150);
  }
  void rest(int frames) { for (int k = 0; k < frames; ++k) g.step(InputFrame{0}); }
  void set_hp(int hp) {
    g.status_mut().hp = hp;
    rest(200);
    CHECK(shown() == hp, "at rest it shows the real HP (%d, %d)", shown(), hp);
  }
  int hp() const { return g.status().hp; }
  int shown() const { return g.health_display().display_hp; }
  // A blow from something on him; what it took.
  int struck(int damage) {
    const int before = hp();
    g.spawn_enemy(EnemyKind::Dummy, fx_floor(g.player().x), fx_floor(g.player().y));
    Enemy& e = const_cast<Enemy&>(g.enemies().back());
    e.half_w = e.half_h = 12;
    e.hitbox_state = 1;
    e.hp = e.max_hp = 500;
    e.contact_damage = damage;
    e.x = g.player().x;
    e.y = g.player().y;
    e.off_y = e.off_back = 0;
    for (int k = 0; k < 30 && hp() == before; ++k) {
      e.x = g.player().x;
      e.y = g.player().y;
      g.step(InputFrame{0});
    }
    for (Enemy& all : const_cast<std::vector<Enemy>&>(g.enemies())) all.gone = true;
    return before - hp();
  }
  // Frames until the number moves (at most `most`), and until it is done.
  int stands(int most = 300) {
    const int was = shown();
    int k = 0;
    while (k < most && shown() == was) rest(1), ++k;
    return k;
  }
  int runs() {
    int k = 0;
    while (k < 300 && shown() != hp()) rest(1), ++k;
    return k;
  }
};

static void test_a_blow() {
  Hall t;
  const int took = t.struck(60);
  CHECK(took > 40, "a big blow (%d)", took);
  CHECK(t.hp() == 150 - took && t.shown() == 150, "the HP is gone at once, the number stands (%d, %d)", t.hp(), t.shown());
  CHECK(t.stands() == HudState::WAIT, "for 64 frames");
  // Then a tenth of what is left a frame, at least one.
  CHECK(t.shown() == 150 - took / 10, "off it goes, by tenths (%d)", t.shown());
  const int first = t.shown();
  t.rest(1);
  CHECK(first - t.shown() == (first - t.hp()) / 10, "and again");
  const int more = t.runs();
  CHECK(more > 10 && more < 40, "quickly (%d frames)", more);
  t.rest(50);
  CHECK(t.shown() == t.hp(), "and stays there");
}

static void test_more_blows() {
  // Struck again while it stands: it waits no longer, and counts both.
  HudState d;
  Status s;
  s.hp = s.hp_max = 100;
  d.update(s, false);
  s.hp = 80;
  d.hold();
  for (int k = 0; k < 40; ++k) d.update(s, false);
  s.hp = 60;
  d.hold();
  for (int k = 0; k < 23; ++k) d.update(s, false);
  CHECK(d.display_hp == 100, "still the first blow's wait (%d)", d.display_hp);
  d.update(s, false);
  CHECK(d.display_hp == 96, "then a tenth of both (%d)", d.display_hp);
  // Struck while it runs: it stands where it is, and waits anew.
  for (int k = 0; k < 3; ++k) d.update(s, false);
  const int at = d.display_hp;
  s.hp = 50;
  d.hold();
  for (int k = 0; k < 63; ++k) d.update(s, false);
  CHECK(at > 60 && d.display_hp == at, "stopped at %d (%d)", at, d.display_hp);
  d.update(s, false);
  CHECK(d.display_hp < at, "and on");
}

static void test_other_causes() {
  {  // Cured: the same wait, then up.
    Hall t;
    t.g.status_mut().equipment[slot::HAND_2] = hand_item::POTION;
    t.g.status_mut().hand_count[hand_item::POTION] = 1;
    for (int k = 0; k < 200 && t.hp() == 150; ++k) t.g.step(InputFrame{uint16_t(k < 4 ? BTN_ATTACK2 : 0)});
    if (t.hp() > 150) {
      CHECK(t.shown() == 150, "a potion: the number stands (%d)", t.shown());
      CHECK(t.stands() == HudState::WAIT && t.shown() > 150, "64 frames, then up");
    } else {
      CHECK(false, "the potion was drunk");
    }
  }
  {  // More HP with no blow and no cure (a level, a vessel; and water, one by one): at once.
    Hall t;
    t.g.status_mut().hp += 5;
    CHECK(t.stands() == 1 && t.shown() == 151, "up at once (%d)", t.shown());
    t.set_hp(100);
    t.g.status_mut().hp -= 1;
    t.rest(1);
    CHECK(t.shown() == 99, "and down");
  }
  {  // The blow that kills him isn't waited for.
    Hall t;
    t.set_hp(20);
    t.struck(300);
    CHECK(t.hp() == 0 && t.g.dying() && t.shown() >= 18, "dead, the number only starting (%d)", t.shown());
    CHECK(t.stands() == 1, "it runs out at once");
    CHECK(t.runs() < 40, "to nothing");
  }
  {  // The save room: 16 frames.
    HudState d;
    Status s;
    s.hp = 50;
    s.hp_max = 100;
    d.update(s, false);
    s.hp = 100;
    d.hold_saving();
    for (int k = 0; k < HudState::WAIT_SAVING - 1; ++k) d.update(s, false);
    CHECK(d.display_hp == 50, "stands (%d)", d.display_hp);
    d.update(s, false);
    CHECK(d.display_hp == 55, "then up (%d)", d.display_hp);
  }
  {  // A game begun again shows its HP at once.
    Hall t;
    t.struck(60);
    t.g.restart_room();
    t.g.set_room(Room(t.g.room()));
    t.rest(1);
    CHECK(t.shown() == t.hp(), "no counting over from the game before (%d, %d)", t.shown(), t.hp());
  }
}

// The colour goes by what is shown, as in the original; what play goes by is
// the real HP.
static void test_colour() {
  HudState d;
  Status s;
  s.hp = s.hp_max = 100;
  d.update(s, false);
  s.hp = 10;
  d.hold();
  d.update(s, false);
  CHECK(d.hp_colours(s) == 2, "still as when full");
  for (int k = 0; k < 200; ++k) d.update(s, false);
  CHECK(d.hp_colours(s) == 3, "then as when low");
}

// --- its place -------------------------------------------------------------

static const uint32_t kBlack = rgb(0, 0, 0);

// The disc's fourteen places, and flat pictures of their sizes for them.
static std::string made_pictures() {
  static const std::string dir = [] {
    const auto d = std::filesystem::temp_directory_path() / ("requiem_health_display_" + std::to_string(std::rand()));
    std::filesystem::create_directories(d);
    const int x[14] = {90, 90, 90, 34, 2, 31, 3, 9, 15, 21, 59, 63, 67, 71};
    const int y[14] = {25, 25, 25, 22, 19, 26, 33, 33, 33, 33, 34, 34, 34, 34};
    const int w[14] = {16, 16, 8, 72, 32, 8, 8, 8, 8, 8, 8, 8, 8, 8}, h[14] = {16, 16, 8, 24, 32, 56, 16, 16, 16, 16, 8, 8, 8, 8};
    std::ofstream f(d / "hud.txt");
    for (int i = 0; i < 14; ++i) f << "sprite " << i << ' ' << x[i] << ' ' << y[i] << ' ' << w[i] << ' ' << h[i] << " 1 0\nsparkle " << i << " 1\n";
    for (int i = 0; i < 4; ++i) f << "text " << i << " 1 0\n";
    f << "angles";
    for (int i = 0; i < 16; ++i) f << " 0";
    f << '\n';
    const auto flat = [](int px, int py, int pw, int ph, int colour) {
      return IndexPart{px, py, pw, ph, 1, std::vector<uint8_t>(size_t(pw * ph), uint8_t(colour))};
    };
    std::vector<IndexFrame> frames(90);
    for (int i = 0; i < 14; ++i) frames[size_t(i)] = {flat(x[i], y[i], w[i], h[i], 1)};
    frames[5] = {flat(x[5], y[5], 8, 56, 2)};
    for (int k = 0; k < 10; ++k) frames[size_t(20 + k)] = {flat(0, 0, 8, 16, 3)}, frames[size_t(30 + k)] = {flat(0, 0, 8, 8, 3)};
    std::string err;
    std::vector<uint16_t> pal(16, 0);
    pal[1] = 0x001F;
    pal[2] = 0x7C00;
    pal[3] = 0x03E0;
    CHECK(write_index_set((d / "hud.isprites").string(), frames) && write_palettes((d / "hud.palettes").string(), {{1, pal}}), "written");
    return d.string();
  }();
  return dir;
}

static const uint32_t kOrb = rgb(255, 0, 0), kGauge = rgb(0, 0, 255), kDigits = rgb(0, 255, 0);

static Tileset& grey_rock() {
  static Tileset t = [] {
    Tileset s;
    s.pixels.assign(256, rgb(90, 90, 90));
    for (int k = 0; k < 256; ++k) s.pixels.push_back(k % 255 ? rgb(90, 90, 90) : 0);
    return s;
  }();
  return t;
}
// `open`: a gap in its ceiling, so there is a bar.
static Room room(bool open, int h) {
  Room r;
  r.stage = "test";
  r.id = "test_90";
  r.width = 64;
  r.height = h * 16;
  r.tiles = &grey_rock();
  r.codes.assign(size_t(r.width * r.height), 0);
  r.fg.assign(r.codes.size(), 0);
  for (int k = 0; k < 2; ++k)
    for (int x = 0; x < r.width; ++x) {
      r.fg[size_t(k * r.width + x)] = open ? 2 : 1;
      r.fg[size_t((r.height - 1 - k) * r.width + x)] = 1;
    }
  return r;
}

struct Box { int x0 = 9999, y0 = 9999, x1 = -1, y1 = -1; };
static Box find(const Framebuffer& fb, uint32_t c) {
  Box b;
  for (int y = 0; y < fb.height(); ++y)
    for (int x = 0; x < fb.width(); ++x)
      if (fb.get(x, y) == c) b.x0 = std::min(b.x0, x), b.y0 = std::min(b.y0, y), b.x1 = std::max(b.x1, x), b.y1 = std::max(b.y1, y);
  return b;
}

static void test_place() {
  for (const bool pictures : {true, false})
    for (const bool open : {true, false})
      for (const int w : {256, 320, 384, 426, 520, 560})
        for (const SafeMargins m : {SafeMargins{0, 0}, SafeMargins{36, 0}, SafeMargins{12, 9}}) {
          Game g;
          std::string err;
          if (pictures) CHECK(g.load_sprite_sets(made_pictures(), err), "%s", err.c_str());
          g.set_view_width(w);
          g.set_debug_overlay(false);
          g.set_safe_margins(m);
          g.set_room(room(open, 1));
          for (int k = 0; k < 40; ++k) g.place_player(500, 120), g.step(InputFrame{0});
          Framebuffer fb(w, SCREEN_H);
          g.render(fb);
          const int left = m.left + HUD_EDGE, top = m.top + HUD_EDGE;
          if (pictures) {
            const Box orb = find(fb, kOrb), gauge = find(fb, kGauge), digits = find(fb, kDigits);
            CHECK(orb.x0 == left && orb.y0 == top && orb.x1 == left + HUD_W - 1 && orb.y1 == top + HUD_H - 1,
                  "%d wide, margins %d %d, %s: at %d,%d to %d,%d", w, m.left, m.top, open ? "bar" : "rock", orb.x0, orb.y0, orb.x1, orb.y1);
            // The rest goes along: as far from the orb's corner as on the disc's screen.
            CHECK(gauge.x0 == left + 29 && gauge.y0 == top + 7, "the gauge (%d,%d)", gauge.x0, gauge.y0);
            CHECK(digits.y0 == top + 14, "the digits (%d)", digits.y0);
          } else {
            CHECK(fb.get(left, top) == rgb(20, 20, 28) && fb.get(left + 1, top + 1) == rgb(200, 40, 50), "the plain bars there too");
          }
          // Beside it the bar is black, and the room is there without one.
          bool black = true, rock = true;
          for (int y = 0; y < 20; ++y)
            for (int x = left + HUD_W + 40; x < w; ++x) black &= fb.get(x, y) == kBlack, rock &= fb.get(x, y) == rgb(90, 90, 90);
          CHECK(open ? black : rock, "%d wide: %s beside it", w, open ? "black" : "rock");
        }
}

// A bar that slides in behind it changes nothing of it.
static void test_bar_behind() {
  Game g;
  std::string err;
  CHECK(g.load_sprite_sets(made_pictures(), err), "%s", err.c_str());
  g.set_debug_overlay(false);
  g.set_room(room(true, 3));
  Framebuffer fb(g.view_width(), SCREEN_H);
  int heights = 0, last = -1;
  for (int y = 300; y > 60; --y) {
    g.place_player(500, y);
    g.step(InputFrame{0});
    g.render(fb);
    int bar = 0;
    while (bar < 40 && fb.get(300, bar) == kBlack && fb.get(420, bar) == kBlack) ++bar;
    if (bar != last) ++heights, last = bar;
    const Box orb = find(fb, kOrb);
    CHECK(orb.x0 == HUD_EDGE && orb.y0 == HUD_EDGE && orb.y1 == HUD_EDGE + HUD_H - 1, "bar %d: %d,%d", bar, orb.x0, orb.y0);
  }
  CHECK(heights > 5, "a bar came in (%d heights)", heights);
}

// Real phones' and tablets' screens: points, and what their corners and
// camera hide (left, top, right, bottom).
static void test_screens() {
  const struct { const char* name; int w, h; float density; int l, t, r, b; } screens[] = {
      {"a phone with an island", 852, 393, 3, 59, 0, 59, 21}, {"a larger one", 956, 440, 3, 62, 0, 62, 20},
      {"a phone with a notch", 812, 375, 3, 50, 0, 50, 21}, {"a phone with a button", 667, 375, 2, 0, 0, 0, 0},
      {"a small one", 568, 320, 2, 0, 0, 0, 0}, {"a tablet", 1180, 820, 2, 0, 24, 0, 20},
      {"upright", 393, 852, 3, 0, 59, 0, 34}, {"a tablet upright", 820, 1180, 2, 0, 24, 0, 20}};
  for (const auto& s : screens)
    for (const int fixed : {0, 426, 320}) {  // fit to the screen, 16:9, 4:3
      const float d = s.density, sw = s.w * d, sh = s.h * d;
      const TouchRect safe{s.l * d, s.t * d, (s.w - s.l - s.r) * d, (s.h - s.t - s.b) * d};
      TouchControls touch;
      touch.layout(int(sw), int(sh), d, safe, {}, 16.0 / 9);
      const int view = fixed ? fixed : std::clamp(int(SCREEN_H * touch.area_shape()), MIN_VIEW_W, MAX_VIEW_W) & ~1;
      touch.layout(int(sw), int(sh), d, safe, {}, double(view) / SCREEN_H);
      TouchRect area = touch.picture();
      if (!fixed && touch.mode() == TouchControls::Mode::Wide) area = {0, 0, sw, sh};
      const float scale = std::min(area.w / view, area.h / SCREEN_H);
      const TouchRect pic{area.x + (area.w - view * scale) / 2, area.y + (area.h - SCREEN_H * scale) / 2, view * scale, SCREEN_H * scale};
      Game g;
      g.set_view_width(view);
      const SafeMargins m = safe_margins(pic, safe);
      const TouchRect hud{pic.x + (m.left + HUD_EDGE) * scale, pic.y + (m.top + HUD_EDGE) * scale, HUD_W * scale, HUD_H * scale};
      CHECK(hud.x >= safe.x && hud.y >= safe.y, "%s, %d wide: at %.0f,%.0f, safe from %.0f,%.0f", s.name, view, hud.x, hud.y, safe.x, safe.y);
      CHECK(hud.x < std::max(safe.x, pic.x) + 4 * scale && hud.y < std::max(safe.y, pic.y) + 4 * scale, "%s: no further in than that", s.name);
      CHECK(m.left <= view / 4 && m.top <= SCREEN_H / 4, "%s: within what the game takes (%d, %d)", s.name, m.left, m.top);
      for (const TouchControls::Control& c : touch.controls()) {
        const float hw = c.half_w > 0 ? c.half_w : c.r;
        CHECK(c.x - hw > hud.x + hud.w || c.y - c.r > hud.y + hud.h, "%s, %d wide: a button at %.0f,%.0f over it", s.name, view, c.x, c.y);
      }
    }
  CHECK((safe_margins({0, 0, 2556, 1179}, {0, 0, 2556, 1179}) == SafeMargins{}), "a screen that is all there");
  CHECK((safe_margins({0, 0, 0, 0}, {5, 5, 9, 9}) == SafeMargins{}), "no picture");
}

// Debug Info's lines stand under it.
static void test_figures() {
  Game g;
  std::string err;
  CHECK(g.load_sprite_sets(made_pictures(), err), "%s", err.c_str());
  g.set_room(room(true, 1));
  Framebuffer with(g.view_width(), SCREEN_H), without = with;
  g.set_frame_report({"60 FPS  WORST 1 MS", "LATE"});
  for (int k = 0; k < 40; ++k) g.place_player(500, 120), g.step(InputFrame{0});
  g.set_debug_overlay(false);
  g.render(without);
  g.set_debug_overlay(true);
  g.render(with);
  int first = SCREEN_H;
  for (int y = 0; y < 80; ++y)
    for (int x = 0; x < 100; ++x)
      if (with.get(x, y) != without.get(x, y)) first = std::min(first, y);
  CHECK(first >= HUD_EDGE + HUD_H && first < 60, "from row %d", first);
}

int main() {
  test_a_blow();
  test_more_blows();
  test_other_causes();
  test_colour();
  test_place();
  test_bar_behind();
  test_screens();
  test_figures();
  if (g_failures) { std::printf("%d failure(s)\n", g_failures); return 1; }
  std::printf("health display: ok\n");
  return 0;
}
