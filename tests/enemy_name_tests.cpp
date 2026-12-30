// Checks of the names the Faerie Scroll gives, and of the money and items he
// picks up: in the picture's top right corner at every shape of picture and
// screen, clear of a phone's buttons, its corners and camera, and the health
// display; over a bar as over a room; and gone for good with the room they
// were shown in.
// Rooms, pictures, names and screens are made up for the tests.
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

struct Box {
  int x0 = 9999, y0 = 9999, x1 = -1, y1 = -1;
  bool any() const { return x1 >= x0; }
  bool meets(const Box& o) const { return any() && o.any() && x0 <= o.x1 && o.x0 <= x1 && y0 <= o.y1 && o.y0 <= y1; }
};
template <typename Is>
static Box find(const Framebuffer& fb, Is is) {
  Box b;
  for (int y = 0; y < fb.height(); ++y)
    for (int x = 0; x < fb.width(); ++x)
      if (is(x, y)) b.x0 = std::min(b.x0, x), b.y0 = std::min(b.y0, y), b.x1 = std::max(b.x1, x), b.y1 = std::max(b.y1, y);
  return b;
}
static Box changed(const Framebuffer& a, const Framebuffer& b) {
  return find(a, [&](int x, int y) { return a.get(x, y) != b.get(x, y); });
}

// Flat pictures of the right sizes: the health display's round piece and box,
// and the frame of the box a name stands in.
static std::string made_pictures() {
  static const std::string dir = [] {
    const auto d = std::filesystem::temp_directory_path() / ("requiem_enemy_names_" + std::to_string(std::rand()));
    std::filesystem::create_directories(d);
    std::ofstream f(d / "hud.txt");
    for (int i = 0; i < 14; ++i)
      f << "sprite " << i << (i == 3 ? " 34 22 72 24" : i == 4 ? " 2 19 32 32" : " 40 30 8 8") << " 1 0\nsparkle " << i << " 1\n";
    for (int i = 0; i < 4; ++i) f << "text " << i << " 1 0\n";
    f << "angles";
    for (int i = 0; i < 16; ++i) f << " 0";
    f << '\n';
    const auto flat = [](int x, int y, int w, int h, int colour) {
      return IndexFrame{IndexPart{x, y, w, h, 1, std::vector<uint8_t>(size_t(w * h), uint8_t(colour))}};
    };
    std::vector<IndexFrame> hud(90), effects(41);
    hud[3] = flat(34, 22, 72, 24, 1);
    hud[4] = flat(2, 19, 32, 32, 1);
    effects[38] = effects[39] = flat(-8, -12, 16, 24, 2);
    effects[40] = flat(-8, -10, 16, 20, 2);
    std::vector<uint16_t> pal(16, 0);
    pal[1] = 0x001F;
    pal[2] = 0x03FF;
    std::string err;
    CHECK(write_index_set((d / "hud.isprites").string(), hud) && write_index_set((d / "effects.isprites").string(), effects) &&
              write_palettes((d / "hud.palettes").string(), {{1, pal}}), "written");
    return d.string();
  }();
  return dir;
}

static Tileset& grey_rock() {
  static Tileset t = [] {
    Tileset s;
    s.pixels.assign(256, rgb(90, 90, 90));
    for (int k = 0; k < 256; ++k) s.pixels.push_back(k % 255 ? rgb(90, 90, 90) : 0);
    return s;
  }();
  return t;
}
// `open`: gaps in its ceiling, so there is a bar over it.
static Room room(bool open) {
  Room r;
  r.stage = "test";
  r.id = "test_91";
  r.width = 64;
  r.height = 16;
  r.tiles = &grey_rock();
  r.codes.assign(size_t(r.width * r.height), 0);
  r.fg.assign(r.codes.size(), 0);
  for (int k = 0; k < 2; ++k)
    for (int x = 0; x < r.width; ++x) {
      r.fg[size_t(k * r.width + x)] = open ? 2 : 1;
      r.fg[size_t((r.height - 1 - k) * r.width + x)] = 1;
      r.codes[size_t((r.height - 1 - k) * r.width + x)] = 1;
    }
  return r;
}

// Him beside something with a name, which he strikes.
struct Fight {
  Game g;
  Fight(int view, const SafeMargins& m, const std::string& name, bool scroll, bool open = true, bool pictures = true) {
    std::string err;
    if (pictures) CHECK(g.load_sprite_sets(made_pictures(), err), "%s", err.c_str());
    g.set_view_width(view);
    g.set_debug_overlay(false);
    g.set_safe_margins(m);
    g.set_room(room(open));
    EnemyDefs defs = g.enemy_defs();
    defs["made_up"] = EnemyDef{};
    defs["made_up"].title = name;
    g.set_enemy_defs(defs);
    g.mutable_relics().faerie_scroll = scroll;
    for (int k = 0; k < 40; ++k) g.place_player(500, 180), g.step(InputFrame{0});
    g.spawn_enemy(EnemyKind::Dummy, 520, 180);
    Enemy& e = const_cast<Enemy&>(g.enemies().back());
    e.def_name = "made_up";
    e.half_w = e.half_h = 30;
    e.hitbox_state = 3;
    e.hp = e.max_hp = 0x7000;
    e.contact_damage = 0;
    for (int k = 0; k < 40; ++k) g.step(InputFrame{uint16_t(k < 2 ? BTN_ATTACK : 0)});
  }
  Framebuffer picture() const {
    Framebuffer fb(g.view_width(), SCREEN_H);
    g.render(fb);
    return fb;
  }
};

// Where the name's box shows: what the same fight without the relic hasn't.
static Box name_box(int view, const SafeMargins& m, const std::string& name, bool open = true, bool pictures = true) {
  const Fight with(view, m, name, true, open, pictures), without(view, m, name, false, open, pictures);
  CHECK(with.g.notice().enemy && with.g.notice().text == name, "struck and named (%s)", with.g.notice().text.c_str());
  CHECK(without.g.notice().text.empty(), "not without the scroll");
  return changed(with.picture(), without.picture());
}

static const char* const kShort = "Bat", * const kLong = "Made Up Long Knight";  // (longer than any of the disc's)

static void test_place() {
  for (const char* name : {kShort, kLong})
    for (const bool open : {true, false})
      for (const int w : {256, 320, 340, 384, 426, 520, 560})
        for (const SafeMargins m : {SafeMargins{0, 0, 0}, SafeMargins{36, 0, 36}, SafeMargins{12, 9, 5}}) {
          const Box b = name_box(w, m, name, open);
          const Box hud{m.left + HUD_EDGE, m.top + HUD_EDGE, m.left + HUD_EDGE + HUD_W - 1, m.top + HUD_EDGE + HUD_H - 1};
          CHECK(b.x1 == w - 1 - m.right - HUD_EDGE, "%s, %d wide, margin %d: its right end at %d", name, w, m.right, b.x1);
          CHECK(b.x0 >= 0 && b.x1 - b.x0 > 60, "%s, %d wide: whole (from %d)", name, w, b.x0);
          CHECK(!b.meets(hud), "%s, %d wide: over the health display (%d,%d to %d,%d)", name, w, b.x0, b.y0, b.x1, b.y1);
          const bool beside = b.x0 > hud.x1;
          CHECK(b.y0 == (beside ? hud.y0 : hud.y1 + 1 + HUD_EDGE), "%s, %d wide: its top at %d", name, w, b.y0);
          CHECK(b.y1 - b.y0 == 23, "all of its frame, bar or none (%d rows)", b.y1 - b.y0 + 1);
          if (w >= 426) CHECK(beside, "%s, %d wide: there is room beside the display", name, w);
        }
  // Without the disc's pictures: the box and its letters there too.
  const Box plain = name_box(426, {}, kShort, true, false);
  CHECK(plain.any() && plain.y1 < 30 && plain.x0 > 213, "plain: %d,%d to %d,%d", plain.x0, plain.y0, plain.x1, plain.y1);
}

// He picks something up. What money gives and what things are called is the
// disc's, so it is always a sword, called `name`.
static void find_something(Game& g, const std::string& name) {
  const_cast<Game::Notice&>(g.notice()).timer = 0;
  g.add_entity(make_drop(0x80 + item::SHORT_SWORD, 500, 180));
  for (int k = 0; k < 120 && !g.notice().timer; ++k) g.step(InputFrame{0});
  CHECK(g.notice().timer > 0 && !g.notice().enemy, "picked up");
  const_cast<Game::Notice&>(g.notice()).text = name;
}

// Money and items he picks up are named in the same place, in blue.
static void test_finds() {
  for (const char* what : {"$100", "Made up sword"})
    for (const bool open : {true, false})
      for (const int w : {256, 426, 560}) {
        const SafeMargins m{36, 9, 36};
        Fight f(w, m, kShort, false, open);
        find_something(f.g, what);
        const Game::Notice said = f.g.notice();
        const Framebuffer with = f.picture();
        const_cast<Game::Notice&>(f.g.notice()) = {};
        const Framebuffer without = f.picture();
        const_cast<Game::Notice&>(f.g.notice()) = said;
        const Box b = changed(with, without);
        CHECK(b.x1 == w - 1 - m.right - HUD_EDGE, "%s, %d wide: its right end at %d", said.text.c_str(), w, b.x1);
        const bool beside = b.x0 > m.left + HUD_EDGE + HUD_W;
        CHECK(b.y0 == m.top + HUD_EDGE + (beside ? 0 : HUD_H + HUD_EDGE) && b.y1 - b.y0 == 23, "%s, %d wide: rows %d to %d",
              said.text.c_str(), w, b.y0, b.y1);
      }
  // Its box is blue, an enemy's green (with no frame drawn over it).
  for (const bool enemy : {true, false}) {
    Fight f(426, {}, kShort, true, true, false);
    if (!enemy) find_something(f.g, "$100");
    const uint32_t c = f.picture().get(426 - HUD_EDGE - 6 - 4, HUD_EDGE + 5);
    CHECK(enemy ? green(c) > 0x28 && blue(c) == 0 : blue(c) > 0x50 && green(c) == 0, "%s: %06x", enemy ? "an enemy" : "a find", c & 0xFFFFFF);
  }
  // The last thing named is the one that shows.
  Fight f(426, {}, kShort, true);
  find_something(f.g, "$100");
  CHECK(!f.g.notice().enemy && !f.g.notice().text.empty(), "the money takes the name's place");
}

// While someone talks or the librarian's card is up, the picture's top is theirs.
static void test_talk() {
  Fight with(426, {}, kLong, true), without(426, {}, kLong, false);
  for (Fight* f : {&with, &without}) const_cast<Dialogue&>(f->g.dialogue()).active = true;
  CHECK(!changed(with.picture(), without.picture()).any(), "no name over the talk");
  for (Fight* f : {&with, &without}) const_cast<Dialogue&>(f->g.dialogue()).active = false;
  CHECK(changed(with.picture(), without.picture()).any(), "and back after it");
  // It waits its time out: what is given during a talk is named after it.
  const int left = with.g.notice().timer;
  const_cast<Dialogue&>(with.g.dialogue()).box = 2;
  with.g.step(InputFrame{0});
  CHECK(with.g.notice().timer == left, "it waits (%d of %d)", with.g.notice().timer, left);
  const_cast<Dialogue&>(with.g.dialogue()).box = 0;
  with.g.step(InputFrame{0});
  CHECK(with.g.notice().timer == left - 1, "and goes on (%d of %d)", with.g.notice().timer, left);
  for (Fight* f : {&with, &without}) const_cast<LibrarianScene&>(f->g.librarian()).menu = true;
  CHECK(!changed(with.picture(), without.picture()).any(), "nor over the librarian's card");
}

// Rooms about one in the middle, open to it on every side: across its edges by
// the map, into another stage, and by a hand-picked link.
enum { MIDDLE, RIGHT, LEFT, ABOVE, BELOW, ELSEWHERE, LINKED };
static std::vector<Room> rooms_about(bool linked) {
  std::vector<Room> all;
  const int at[][2] = {{1, 1}, {2, 1}, {0, 1}, {1, 0}, {1, 2}, {0, 0}, {0, 0}};
  for (int k = MIDDLE; k <= LINKED; ++k) {
    Room r = room(false);
    r.id = r.name = "test_9" + std::to_string(k);
    r.width = 16;
    r.fg.assign(size_t(r.width * r.height), 0);
    r.codes.assign(r.fg.size(), 0);
    if (k == ELSEWHERE) r.stage = "other";
    r.has_map = k < ELSEWHERE;
    r.map_x = 10 + at[k][0];
    r.map_y = 10 + at[k][1];
    all.push_back(r);
  }
  if (linked) {
    all.erase(all.begin() + RIGHT, all.begin() + ELSEWHERE);
    all[MIDDLE].exit_right = all.back().id;
  }
  return all;
}

// A name shows in the room it was given in. Once he has gone on to another it
// is gone, and doesn't come back there, nor when he returns.
static void test_other_rooms() {
  const Game::Notice kinds[] = {{kShort, 0x130, true}, {"$100", 0x130}, {"Made up sword", 0x130}, {"Magically sealed.", 0x130}};
  const struct { const char* name; int x, y; const char* to; bool linked, teleport; } ways[] = {
      {"right", 257, 120, "test_91", false, false}, {"left", -2, 120, "test_92", false, false},
      {"up", 128, 2, "test_93", false, false}, {"down", 128, 250, "test_94", false, false},
      {"another stage", 257, 120, "test_95", true, true}, {"a link", 257, 120, "test_96", true, false}};
  for (const auto& way : ways)
    for (const Game::Notice& kind : kinds) {
      Game g;
      std::string err;
      CHECK(g.load_sprite_sets(made_pictures(), err), "%s", err.c_str());
      g.set_view_width(426);
      g.set_debug_overlay(false);
      if (way.teleport) {
        Game::StageData d;
        d.teleports.push_back(StageTeleport{12, 11, 12, 11, "test_95", 128, 120});
        g.set_stage_data("test", d);
        g.set_stage_data("other", {});
      }
      g.set_world(rooms_about(way.linked), MIDDLE);
      const auto hold = [&](int frames) { for (int k = 0; k < frames; ++k) g.place_player(128, 120), g.step(InputFrame{0}); };
      hold(5);
      Game::Notice& notice = const_cast<Game::Notice&>(g.notice());
      notice = kind;
      hold(5);
      CHECK(g.notice().text == kind.text && g.notice().timer == kind.timer - 5, "%s: shown where it was given", kind.text.c_str());
      const uint32_t before = g.room_changes();
      g.place_player(way.x, way.y);
      for (int k = 0; k < 40 && g.room_changes() == before; ++k) g.step(InputFrame{0});
      CHECK(g.room_changes() == before + 1 && g.world_room(g.room_index()).id == way.to, "%s: he is in %s", way.name,
            g.world_room(g.room_index()).id.c_str());
      const auto picture = [&] { Framebuffer fb(426, SCREEN_H); g.render(fb); return fb; };
      int shown = 0, drawn = 0;
      for (int k = 0; k < 0x130 + 40; ++k) {
        shown += g.notice().timer != 0 || !g.notice().text.empty();
        if (k == 12 || k == 30) {  // (as the room fades in, and after)
          const Framebuffer with = picture();
          const Game::Notice was = g.notice();
          notice = {};
          drawn += changed(with, picture()).any();
          notice = was;
        }
        if (g.in_room_transition()) g.step(InputFrame{0});
        else hold(1);
      }
      CHECK(!shown && !drawn, "%s, %s: it came along (%d frames)", kind.text.c_str(), way.name, shown);
      // What he finds there is named there, for its whole time.
      g.add_entity(make_drop(0x80 + item::SHORT_SWORD, 128, 120));
      for (int k = 0; k < 120 && !g.notice().timer; ++k) hold(1);
      CHECK(g.notice().timer >= 0x12F, "%s: and what he finds there is named (%d)", way.name, g.notice().timer);
    }
}

// Real phones' and tablets' screens: points, and what their corners and
// camera hide (left, top, right, bottom).
static void test_screens() {
  const struct { const char* name; int w, h; float density; int l, t, r, b; } screens[] = {
      {"a phone with an island", 852, 393, 3, 59, 0, 59, 21}, {"a larger one", 956, 440, 3, 62, 0, 62, 20},
      {"a phone with a notch", 812, 375, 3, 50, 0, 50, 21}, {"a phone with a button", 667, 375, 2, 0, 0, 0, 0},
      {"a small one", 568, 320, 2, 0, 0, 0, 0}, {"a tablet", 1180, 820, 2, 0, 24, 0, 20},
      {"an open foldable", 951, 669, 3, 0, 0, 0, 20}, {"one upright", 669, 951, 3, 0, 0, 0, 20},
      {"a camera at one side", 852, 393, 3, 0, 0, 59, 21},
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
      const Box b = name_box(view, safe_margins(pic, safe), kLong);
      const float x0 = pic.x + b.x0 * scale, y0 = pic.y + b.y0 * scale, x1 = pic.x + (b.x1 + 1) * scale, y1 = pic.y + (b.y1 + 1) * scale;
      CHECK(x0 >= safe.x && y0 >= safe.y && x1 <= safe.x + safe.w && y1 <= safe.y + safe.h,
            "%s, %d wide: %.0f,%.0f to %.0f,%.0f isn't all in sight", s.name, view, x0, y0, x1, y1);
      CHECK(x1 > std::min(safe.x + safe.w, pic.x + pic.w) - 4 * scale, "%s, %d wide: no further in than that", s.name, view);
      for (const TouchControls::Control& c : touch.controls()) {
        const float hw = c.half_w > 0 ? c.half_w : c.r;
        CHECK(c.x + hw < x0 || c.x - hw > x1 || c.y + c.r < y0 || c.y - c.r > y1, "%s, %d wide: a button at %.0f,%.0f over it", s.name,
              view, c.x, c.y);
      }
    }
  const SafeMargins m = safe_margins({100, 0, 900, 240}, {100, 0, 880, 240});
  CHECK(m.right == 20 && m.left == 0 && m.top == 0, "what the right side hides (%d)", m.right);
}

int main() {
  test_place();
  test_finds();
  test_talk();
  test_other_rooms();
  test_screens();
  if (g_failures) { std::printf("%d failure(s)\n", g_failures); return 1; }
  std::printf("enemy names: ok\n");
  return 0;
}
