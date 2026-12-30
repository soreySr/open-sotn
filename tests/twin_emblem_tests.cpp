// The Twin Emblem, a relic of our own: two sub-weapons, one in his hand and one
// in reserve, changed over with L2 (or whichever button the settings leave
// for it); found at the end of the Northern Channel, listed once found, and
// switched on and off like the others. Pictures here are flat colours.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <unistd.h>
#include <vector>

#include "requiem/framebuffer.h"
#include "requiem/game.h"
#include "requiem/game_tables.h"
#include "requiem/hud.h"
#include "requiem/import_gfx.h"
#include "requiem/menu.h"
#include "requiem/save.h"
#include "requiem/sfx_ids.h"
#include "requiem/touch_controls.h"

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

constexpr int EMBLEM = Relics::TWIN_EMBLEM;
constexpr int FIRST = prize::SUBWEAPON_FIRST;  // drops FIRST, FIRST + 1 ... are the sub-weapons
static fs::path g_dir;

struct Hall {
  Game g;
  explicit Hall(bool relic) {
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
    if (relic) g.mutable_relics().obtain(EMBLEM);
    run(20);
  }
  void run(int n, uint16_t b = 0) { for (int k = 0; k < n; ++k) g.step(InputFrame{b}); }
  void tap(uint16_t b) { run(1, b); run(2); }
  int hand() const { return g.status().subweapon; }
  int second() const { return g.status().second_subweapon; }
  int lying(int item) const {
    int n = 0;
    for (const Enemy& e : g.enemies()) n += e.is_drop() && !e.gone && (e.item & 0x7FFF) == item;
    return n;
  }
  void clear() { for (Enemy& e : const_cast<std::vector<Enemy>&>(g.enemies())) if (e.is_drop()) e.gone = true; run(1); }
  // He picks one up where he stands; what is thrown back flies off behind him.
  void take(int item) {
    g.spawn_drop(item, fx_floor(g.player().x), fx_floor(g.player().y));
    run(30);
  }
  // One that has lain there since before he had its like, so that it is no heart yet.
  void take_old(int item) {
    const int hand_was = hand(), second_was = second();
    g.status_mut().subweapon = g.status_mut().second_subweapon = 0;
    g.spawn_drop(item, fx_floor(g.player().x) + 60, fx_floor(g.player().y));
    run(2);
    g.status_mut().subweapon = hand_was;
    g.status_mut().second_subweapon = second_was;
    for (const Enemy& e : g.enemies())
      if (e.is_drop() && (e.item & 0x7FFF) == item) { const_cast<Enemy&>(e).x = g.player().x; const_cast<Enemy&>(e).y = g.player().y; }
    run(20);
  }
};
// The number each drop puts in his hand.
static int number_of(int item) { Hall h(false); h.take(item); return h.hand(); }

static void test_without() {
  Hall h(false), quiet(false);
  const int a = number_of(FIRST), b = number_of(FIRST + 1);
  for (Hall* x : {&h, &quiet}) x->take(FIRST), x->take(FIRST + 1);
  CHECK(h.hand() == b && !h.second() && h.lying(FIRST) == 1, "the old one is thrown out, and there is no second");
  h.g.take_sound_events_with_levels();
  h.tap(BTN_L2);
  quiet.run(3);
  CHECK(h.hand() == b && h.g.take_sound_events_with_levels().empty() && h.g.state_hash() == quiet.g.state_hash(), "L2 does nothing at all");
  const std::string text = save_to_text(h.g.make_save());
  CHECK(text.find("second_subweapon") == std::string::npos, "and the save is as it was");
  CHECK(a != b, "(two kinds)");
}

static void test_two_at_once() {
  const int a = number_of(FIRST), b = number_of(FIRST + 1), c = number_of(FIRST + 2);
  Hall h(true);
  h.tap(BTN_L2);
  CHECK(!h.hand() && !h.second(), "nothing to swap");
  h.take(FIRST);
  CHECK(h.hand() == a && !h.second(), "the first comes to his hand");
  h.tap(BTN_L2);
  CHECK(h.hand() == a && !h.second(), "one alone stays there");
  h.take(FIRST + 1);
  CHECK(h.hand() == b && h.second() == a && !h.lying(FIRST), "the second too, and the first is kept (%d, %d)", h.hand(), h.second());
  h.g.take_sound_events();
  h.run(1, BTN_L2);
  const std::vector<int> heard = h.g.take_sound_events();
  CHECK(h.hand() == a && h.second() == b && std::count(heard.begin(), heard.end(), int(sfx::UI_MOVE)) == 1, "L2 changes them over, and is heard");
  h.run(40, BTN_L2);
  CHECK(h.hand() == a && h.second() == b, "once for each press");
  h.run(2);
  h.take(FIRST + 2);
  CHECK(h.hand() == c && h.second() == b && h.lying(FIRST) == 1, "both full: the one in his hand is thrown out as ever (%d, %d)", h.hand(), h.second());
  h.clear();
  // Either of the two again is a big heart: as it falls, or thrown back out.
  for (const int again : {FIRST + 1, FIRST + 2}) {
    const int hearts = h.g.status().hearts;
    h.take(again);
    CHECK(h.hand() == c && h.second() == b && h.g.status().hearts == std::min(hearts + 5, h.g.status().hearts_max), "one he has: hearts (%d)", h.g.status().hearts);
    h.take_old(again);
    CHECK(h.hand() == c && h.second() == b && !h.lying(again), "and so from the floor (%d, %d)", h.hand(), h.second());
    h.clear();
  }
}

// What he throws, and pays for, is what is in his hand.
static void test_throwing() {
  Hall h(true);
  SubweaponTable t;
  for (SubweaponDef& d : t.defs) { d.hearts = 3; d.chain = 4; d.anim = 1; }
  t.defs[subweapon::STOPWATCH].hearts = 20;
  t.loaded = true;
  h.g.set_subweapon_table(t);
  h.g.status_mut().hearts_max = 99;
  h.g.status_mut().hearts = 60;
  h.g.status_mut().subweapon = subweapon::DAGGER;
  h.g.status_mut().second_subweapon = subweapon::STOPWATCH;
  h.run(12, BTN_UP | BTN_ATTACK);
  CHECK(h.g.status().hearts == 57 && !h.g.subweapons().time_stop, "a dagger, for 3 (%d)", h.g.status().hearts);
  h.run(60);
  h.tap(BTN_L2);
  h.run(12, BTN_UP | BTN_ATTACK);
  CHECK(h.g.status().hearts == 37 && h.g.subweapons().time_stop > 0, "the stopwatch, for 20 (%d)", h.g.status().hearts);
  h.tap(BTN_L2);
  CHECK(h.hand() == subweapon::DAGGER, "and back meanwhile");
}

// Switched off he has only what is in his hand, and play is as without the
// relic; switched on again, the other is still there.
static void test_switched_off() {
  const int a = number_of(FIRST), b = number_of(FIRST + 1), c = number_of(FIRST + 2);
  Hall h(true);
  h.take(FIRST);
  h.take(FIRST + 1);
  h.tap(BTN_L2);
  h.g.mutable_relics().twin_emblem = false;
  CHECK(h.hand() == a && h.second() == b && !h.g.reserve(), "the one he had chosen stays");
  h.tap(BTN_L2);
  CHECK(h.hand() == a, "no swap");
  h.g.mutable_relics().twin_emblem = true;
  h.tap(BTN_L2);
  CHECK(h.hand() == b && h.second() == a, "on again: he has both");
  h.g.mutable_relics().twin_emblem = false;
  h.take(FIRST + 2);
  CHECK(h.hand() == c && h.second() == a && h.lying(FIRST + 1) == 1, "off, another takes the place of the one in his hand");
  h.clear();
  h.take(FIRST);
  CHECK(h.hand() == a && h.second() == c && !h.lying(FIRST + 2), "off, he picks up the one put by: still those two (%d, %d)", h.hand(), h.second());
  h.g.mutable_relics().twin_emblem = true;
  h.tap(BTN_L2);
  CHECK(h.hand() == c && h.second() == a, "and on again");
}

// --- the menu ---------------------------------------------------------------

struct Page {
  PauseMenu m;
  Status s;
  Relics r;
  ItemDb db = builtin_item_db();
  std::vector<int> sounds;
  void hit(uint16_t b) {
    m.update(b, b, s, db, r, sounds);
    for (int k = 0; k < 20; ++k) m.update(0, 0, s, db, r, sounds);
  }
  void open(int row) {
    m.open();
    for (int k = 0; k < 40; ++k) m.update(0, 0, s, db, r, sounds);
    m.cursor_main = row;
    hit(BTN_JUMP);
  }
  Framebuffer look() const {
    Framebuffer fb(MENU_SCREEN_W, SCREEN_H);
    m.draw(fb, nullptr, s, db, r, 0x3F);
    return fb;
  }
};
static bool same(const Framebuffer& a, const Framebuffer& b) { return std::equal(a.data(), a.data() + a.width() * a.height(), b.data()); }

static void test_relics_page() {
  Page p;
  for (int n = 0; n < 30; ++n) p.r.obtain(n);
  p.open(2);
  CHECK(p.m.step() == PauseMenu::RELIC, "the relics");
  for (int k = 0; k < 20; ++k) p.hit(BTN_DOWN);
  p.hit(BTN_RIGHT);
  CHECK(p.m.cursor_relic == 27, "not listed until he has it (%d)", p.m.cursor_relic);
  Page q;
  q.r = p.r;
  q.r.obtain(EMBLEM);
  CHECK(q.r.has(EMBLEM) && q.r.twin_emblem, "found switched on");
  q.db.relics.resize(31);
  q.db.relics[30].name = "Twin Emblem";
  q.open(2);
  for (int k = 0; k < 20; ++k) q.hit(BTN_DOWN);
  CHECK(q.m.cursor_relic == 28, "then a place of its own under the rest (%d)", q.m.cursor_relic);
  for (int k = 0; k < 40; ++k) q.m.update(0, 0, q.s, q.db, q.r, q.sounds);
  const Framebuffer lit = q.look();
  q.hit(BTN_JUMP);
  CHECK(!q.r.twin_emblem && q.r.has(EMBLEM) && q.r.merman_statue, "switched off, and only that one");
  CHECK(!same(lit, q.look()), "its lamp too");
  // Its line is whole on the page: the red bar under it is all there, over the info bar.
  int bar = 0;
  for (int y = 24; y < 194; ++y) bar += red(lit.get(180, y)) > 150 && green(lit.get(180, y)) < 60;
  CHECK(bar >= 0x11, "in view (%d rows)", bar);
  q.hit(BTN_JUMP);
  CHECK(q.r.twin_emblem, "and on");
  q.hit(BTN_BACKDASH);
  q.r = p.r;  // another file, without it
  q.hit(BTN_JUMP);
  CHECK(q.m.step() == PauseMenu::RELIC && q.m.cursor_relic == 27, "no place for it there (%d)", q.m.cursor_relic);
}

static void test_button_page() {
  using B = ButtonSetup;
  B b;
  CHECK(b.spare() == B::L2 && b.spare_held(BTN_L2) && !b.spare_held(BTN_MIST), "L2 is left over");
  std::swap(b.button[B::MIST], b.button[B::BAT]);
  b.button[B::JUMP] = B::L2;
  CHECK(b.complete() && b.spare() == B::CROSS && b.spare_held(BTN_JUMP), "or the one that was given up for it");
  const auto open = [](Page& p) { p.open(3); p.hit(BTN_JUMP); CHECK(p.m.step() == PauseMenu::SYSTEM_BUTTONS, "the button settings"); };
  const auto chosen = [](const Page& p) { return p.m.settings.buttons.button; };
  {  // Not found: seven rows as before, and L2 is there for the taking.
    Page p;
    open(p);
    p.hit(BTN_UP);
    CHECK(p.m.cursor_buttons == B::BAT, "the last row he can reach is the bat's (%d)", p.m.cursor_buttons);
    p.hit(BTN_RIGHT);
    CHECK(chosen(p)[B::BAT] == B::L2, "on L2");
    p.hit(BTN_BACKDASH);
    CHECK(p.m.step() == PauseMenu::SYSTEM, "and nothing in the way of it");
    // Found now, the swap is where the bat was.
    p.r.obtain(EMBLEM);
    p.hit(BTN_JUMP);
    CHECK(p.m.swap_button == B::R1, "the swap has the one left over (%d)", p.m.swap_button);
  }
  Page p;
  p.r.obtain(EMBLEM);
  Page before;
  open(p);
  open(before);
  // The eighth row: "???" until it is found, then its name and its button.
  const auto row = [](const Page& page, int from, int to) {
    const Framebuffer fb = page.look();
    int lit = 0;
    for (int y = 44 + 3 + 7 * 16; y < 44 + 12 + 7 * 16; ++y)
      for (int x = from; x < to; ++x) lit += green(fb.get(x, y)) > 150;
    return lit;
  };
  const int left = 148 + 12 + 4;
  CHECK(row(before, left, left + 24) > 9 && !row(before, left + 24, 368), "\"???\" alone");
  CHECK(row(p, left + 24, left + 108) > 40 && row(p, left + 112, 368) > 8, "then its name and its button");
  p.hit(BTN_UP);
  CHECK(p.m.cursor_buttons == 7 && p.m.swap_button == B::L2, "the eighth row, on L2");
  p.hit(BTN_LEFT);
  CHECK(p.m.swap_button == B::R1, "to R1, where the bat is");
  p.sounds.clear();
  p.hit(BTN_JUMP);
  CHECK(p.m.step() == PauseMenu::SYSTEM_BUTTONS && std::count(p.sounds.begin(), p.sounds.end(), int(sfx::UI_ERROR)) == 1, "two on one: not left like that");
  p.hit(BTN_START);
  CHECK(p.m.step() == PauseMenu::SYSTEM_BUTTONS, "nor the menu");
  p.hit(BTN_UP);
  p.hit(BTN_RIGHT);
  p.hit(BTN_JUMP);
  CHECK(p.m.step() == PauseMenu::SYSTEM && chosen(p)[B::BAT] == B::L2 && p.m.settings.buttons.spare() == B::R1, "the bat on L2 instead");
}

// In play: the button chosen, the touch screen's own, never through the menu.
static void test_other_buttons() {
  using B = ButtonSetup;
  Hall h(true);
  h.g.status_mut().subweapon = 1;
  h.g.status_mut().second_subweapon = 2;
  SaveData s = h.g.make_save();
  s.buttons.button[B::BAT] = B::L2;
  SaveData back;
  std::string err;
  CHECK(save_from_text(save_to_text(s), back, err) && back.buttons.spare() == B::R1, "kept in the save");
  Hall k(false);
  k.g.apply_save(back);
  k.run(5);
  CHECK(k.hand() == 1 && k.second() == 2 && k.g.relics().twin_emblem, "both, and the relic, out of a save");
  k.tap(BTN_L2);
  CHECK(k.hand() == 1, "L2 is the bat's now");
  k.tap(BTN_BAT);
  CHECK(k.hand() == 2 && k.second() == 1, "and R1 swaps");
  k.g.step(InputFrame{0, BTN_L2});
  k.run(2);
  CHECK(k.hand() == 1, "the touch screen's button does what it shows");
  k.run(1, BTN_START);
  k.run(30);
  k.tap(BTN_BAT);
  CHECK(k.g.paused() && k.hand() == 1, "not in the menu");
}

static void test_saves() {
  SaveData s, r;
  std::string err;
  s.name = "x";
  s.status.subweapon = 4;
  s.status.second_subweapon = 9;
  s.relics.obtain(EMBLEM);
  s.relics.twin_emblem = false;
  const std::string text = save_to_text(s);
  CHECK(save_from_text(text, r, err) && r.status.subweapon == 4 && r.status.second_subweapon == 9 && r.relics.has(EMBLEM) && !r.relics.twin_emblem,
        "two, with the relic switched off (%s)", err.c_str());
  const size_t at = text.find("second_subweapon 9\n");
  CHECK(at != std::string::npos, "on a line of its own");
  std::string old = text;
  old.erase(at, 19);
  CHECK(save_from_text(old, r = {}, err) && r.status.subweapon == 4 && !r.status.second_subweapon, "an older save has none");
  for (const char* bad : {"second_subweapon 77\n", "second_subweapon -1\n", "second_subweapon what\n"}) {
    std::string t = text;
    t.replace(at, 19, bad);
    CHECK(save_from_text(t, r = {}, err) && !r.status.second_subweapon, "nonsense is none: %s", bad);
  }
}

// --- the display ------------------------------------------------------------

static std::string made_pictures() {
  const fs::path d = g_dir / "pictures";
  fs::create_directories(d);
  const int x[14] = {90, 90, 90, 34, 2, 31, 3, 9, 15, 21, 59, 63, 67, 71};
  const int y[14] = {25, 25, 25, 22, 19, 26, 33, 33, 33, 33, 34, 34, 34, 34};
  const int w[14] = {16, 16, 8, 72, 32, 8, 8, 8, 8, 8, 8, 8, 8, 8}, h[14] = {16, 16, 8, 24, 32, 56, 16, 16, 16, 16, 8, 8, 8, 8};
  std::ofstream f(d / "hud.txt");
  for (int i = 0; i < 14; ++i) f << "sprite " << i << ' ' << x[i] << ' ' << y[i] << ' ' << w[i] << ' ' << h[i] << " 1 0\nsparkle " << i << " 1\n";
  for (int i = 0; i < 4; ++i) f << "text " << i << " 1 0\n";
  f << "angles";
  for (int i = 0; i < 16; ++i) f << " 0";
  f << '\n';
  const auto flat = [](int px, int py, int pw, int ph, int colour) { return IndexPart{px, py, pw, ph, 1, std::vector<uint8_t>(size_t(pw * ph), uint8_t(colour))}; };
  std::vector<IndexFrame> frames(90);
  frames[3] = {flat(x[3], y[3], w[3], h[3], 1)};
  frames[4] = {flat(x[4], y[4], w[4], h[4], 1)};
  frames[61] = {flat(0, 0, 16, 16, 2)};  // the first sub-weapon blue, the second green
  frames[62] = {flat(0, 0, 16, 16, 3)};
  std::vector<uint16_t> pal{0, 0x8421, 0xFC00, 0x83E0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
  std::string err;
  CHECK(write_index_set((d / "hud.isprites").string(), frames) && write_palettes((d / "hud.palettes").string(), {{1, pal}}), "written");
  return d.string();
}

static void test_display() {
  Hall h(true);
  std::string err;
  CHECK(h.g.load_sprite_sets(made_pictures(), err), "%s", err.c_str());
  h.g.set_debug_overlay(false);
  h.g.status_mut().subweapon = 1;
  const auto look = [&] { Framebuffer fb(h.g.view_width(), SCREEN_H); h.g.render(fb); return fb; };
  const Framebuffer one = look();
  h.g.status_mut().second_subweapon = 2;
  const Framebuffer two = look();
  int x0 = 999, y0 = 999, x1 = -1, y1 = -1;
  for (int y = 0; y < SCREEN_H; ++y)
    for (int x = 0; x < two.width(); ++x)
      if (one.get(x, y) != two.get(x, y)) x0 = std::min(x0, x), y0 = std::min(y0, y), x1 = std::max(x1, x), y1 = std::max(y1, y);
  // The box's end again, to the right of it, where the box ends at column 34 + 72 of the disc's.
  const int icon = 90 - 2 + HUD_EDGE, end = 34 + 72 - 2 + HUD_EDGE, top = 22 - 19 + HUD_EDGE, mid = 25 - 19 + HUD_EDGE + 8;
  CHECK(x0 >= end && x1 == end + HUD_RESERVE - 1 && y0 == top && y1 == top + 23, "beside the box, as high as it (%d,%d to %d,%d)", x0, y0, x1, y1);
  const uint32_t kept = two.get(icon + HUD_RESERVE + 8, mid), held = two.get(icon + 8, mid), bare = one.get(icon + HUD_RESERVE + 8, mid);
  CHECK(green(kept) > green(bare) + 40 && green(kept) < 200 && blue(kept) < green(kept), "the second in it, faded (%d %d)", green(kept), blue(kept));
  CHECK(blue(held) > 230 && green(held) < 160, "the first in the box (%d %d)", green(held), blue(held));
  h.tap(BTN_L2);
  const Framebuffer swapped = look();
  const uint32_t now = swapped.get(icon + HUD_RESERVE + 8, mid);
  CHECK(blue(now) > green(now) && green(swapped.get(icon + 8, mid)) > 230, "they change places");
  h.tap(BTN_L2);
  h.g.mutable_relics().twin_emblem = false;
  h.run(0);
  const Framebuffer off = look();
  CHECK(off.get(icon + HUD_RESERVE + 8, mid) == bare, "and with the relic off it is gone");
}

// --- the touch screen ----------------------------------------------------------

static void test_touch() {
  const struct { int w, h; float d, l, t, r, b; } screens[] = {
      {852, 393, 3, 59, 0, 59, 21}, {667, 375, 2, 0, 0, 0, 0}, {568, 320, 2, 0, 0, 0, 0}, {1180, 820, 2, 0, 24, 0, 20}, {393, 852, 3, 0, 59, 0, 34}, {320, 568, 2, 0, 20, 0, 0}};
  for (const auto& s : screens) {
    const TouchRect safe{s.l * s.d, s.t * s.d, (s.w - s.l - s.r) * s.d, (s.h - s.t - s.b) * s.d};
    TouchControls t;
    const auto lay = [&](double shape) { t.layout(int(s.w * s.d), int(s.h * s.d), s.d, safe, {}, shape); };
    lay(16.0 / 9);
    const size_t n = t.controls().size();
    const int drawn = t.generation();
    for (const TouchControls::Control& c : t.controls()) CHECK(c.button != BTN_L2, "none without the relic");
    const TouchControls::Control pad = t.controls().front();
    t.touch(1, pad.x + pad.r * 0.8f, pad.y);
    t.set_swap(true);
    lay(16.0 / 9);
    CHECK(t.controls().size() == n + 1 && t.controls().back().button == BTN_L2, "one more, after the rest");
    CHECK(t.held() == BTN_RIGHT, "he goes on running as it comes");
    CHECK(t.generation() > drawn && t.still_fits(drawn), "to be drawn again, the old picture doing meanwhile");
    const TouchControls::Control c = t.controls().back();
    for (size_t k = 0; k < n; ++k) {
      const TouchControls::Control& o = t.controls()[k];
      const float reach = o.kind == TouchControls::Control::Pill ? o.half_w : o.r;
      CHECK(std::hypot(c.x - o.x, c.y - o.y) > c.r + (o.kind == TouchControls::Control::Cross ? 0.94f * o.r : reach), "%d x %d: clear of control %zu", s.w, s.h, k);
    }
    CHECK(c.x - c.r >= safe.x && c.y - c.r >= safe.y, "%d x %d: on the screen", s.w, s.h);
    t.touch(2, c.x, c.y);
    CHECK(t.held() == (BTN_RIGHT | BTN_L2), "it is L2");
    Framebuffer up(1, 1), down(1, 1);
    t.sprite(int(n), 0, up);
    t.sprite(int(n), BTN_L2, down);
    CHECK(up.width() == down.width() && !same(up, down), "drawn, and lit as it is pressed");
    t.set_swap(false);
    lay(16.0 / 9);
    CHECK(t.controls().size() == n && t.held() == BTN_RIGHT, "gone with the relic");
    t.layout(300, 300, 1, {0, 0, 300, 300}, {}, 16.0 / 9);
    CHECK(!t.held() && !t.still_fits(drawn), "another screen is another matter");
  }
}

// --- where it lies ---------------------------------------------------------------

static void test_in_the_channel() {
  Game g;
  std::string err;
  CHECK(g.load_packs({(fs::path(REQUIEM_CONTENT_DIR) / "packs").string()}, err) > 0, "%s", err.c_str());
  CHECK(g.items().relics.size() > size_t(EMBLEM), "the pack names it");
  if (g.items().relics.size() <= size_t(EMBLEM)) return;
  const ItemDb::Relic& rl = g.items().relics[EMBLEM];
  CHECK(rl.name == "Twin Emblem" && rl.description == "Carry two sub-weapons at once." && rl.description.size() <= 40, "%s: %s", rl.name.c_str(), rl.description.c_str());
  CHECK(rl.set == "twin_emblem" && rl.icon == 1 && rl.icon_palette == 0x6007, "with its own picture");
  int orbs = 0, room = -1, west = 999;
  for (int i = 0; i < g.room_count(); ++i) {
    const Room& r = g.world_room(i);
    if (r.stage == "nch") west = std::min(west, r.map_x);
    for (const Room::Object& o : r.objects)
      if (o.name == "relic_orb" && o.params == EMBLEM) ++orbs, room = i;
  }
  CHECK(orbs == 1 && g.world_room(room).id == "nch_11" && g.world_room(room).map_x == west, "once, in the last room of all");
  // In by its door on the right, he walks into it.
  g.jump_to_room(room);
  g.place_player(480, 160);
  for (int k = 0; k < 20; ++k) g.step(InputFrame{0});
  CHECK(!g.relics().has(EMBLEM), "not his yet");
  int frames = 0;
  while (!g.relics().has(EMBLEM) && ++frames < 900) g.step(InputFrame{BTN_LEFT});
  CHECK(g.relics().has(EMBLEM) && g.relics().twin_emblem, "he walks into it (at %d after %d frames)", fx_floor(g.player().x), frames);
  CHECK(g.room().id == "nch_11", "there");
  // And past it what lay there before is still to be had.
  const SaveData s = g.make_save();
  CHECK(s.taken.count("nch_11:3") == 1, "the sword on the way");
  for (int k = 0; k < 300 && !g.make_save().taken.count("nch_11:4"); ++k) g.step(InputFrame{BTN_LEFT});
  CHECK(g.make_save().taken.count("nch_11:4") == 1, "the life vessel beyond");
  g.jump_to_room(room);
  for (int k = 0; k < 5; ++k) g.step(InputFrame{0});
  for (const Enemy& e : g.enemies()) CHECK(e.def_name != "relic_orb", "it is there once");
}

// A pack's own relic: what its picture is, and what isn't taken.
static void test_pack_relics() {
  const auto pack = [](const std::string& relics) {
    const fs::path p = g_dir / "packs" / "p";
    fs::create_directories(p / "rooms");
    fs::create_directories(p / "sprites");
    std::ofstream(p / "pack.json") << R"({"format": 1, "id": "p", "sprite_sets": "sprites", "relics": )" << relics << "}";
    std::string grid;
    for (int y = 0; y < 16; ++y) grid += std::string(y ? ", " : "") + (y == 0 || y >= 12 ? "\"################\"" : y == 11 ? "\"#.P............#\"" : "\"#..............#\"");
    std::ofstream(p / "rooms" / "p_a.json") << R"({"format": 1, "id": "p_a", "stage": "p", "name": "a", "objects": [{"name": "relic_orb", "x": 160, "y": 100, "params": 31}], "grid": [)" << grid << "]}";
    std::vector<uint16_t> pal(16, 0);
    pal[1] = 0x801F;
    std::string set = (p / "sprites" / "badge.isprites").string();
    CHECK(write_index_set(set, {{}, {IndexPart{-8, -8, 16, 16, 0, std::vector<uint8_t>(256, 1)}}}) && write_palettes((p / "sprites" / "badge.palettes").string(), {{0x6100, pal}}), "written");
  };
  std::string err;
  Game g;
  pack(R"([{"number": 31, "name": "Badge", "sprites": "badge", "palette": 24832}])");
  CHECK(g.load_packs({(g_dir / "packs").string()}, err) == 1, "%s", err.c_str());
  g.set_debug_overlay(false);
  int most = 0;
  for (int k = 0; k < 12; ++k) {
    g.step(InputFrame{0});
    Framebuffer fb(g.view_width(), SCREEN_H);
    g.render(fb);
    int n = 0;
    for (int y = 0; y < SCREEN_H; ++y) for (int x = 0; x < fb.width(); ++x) n += red(fb.get(x, y)) > 200 && !green(fb.get(x, y)) && !blue(fb.get(x, y));
    most = std::max(most, n);
  }
  CHECK(most > 150 && most <= 256, "its own picture floats there (%d px)", most);
  for (const char* bad : {R"({"number": 1})", R"([{"number": 32, "name": "x"}])", R"([{"name": "x"}])", R"([{"number": 3}])", R"([{"number": 3, "name": "x", "sprites": "../x"}])"}) {
    pack(bad);
    Game other;
    CHECK(other.load_packs({(g_dir / "packs").string()}, err) == 0 && err.find("relic") != std::string::npos, "not taken: %s", bad);
  }
}

int main() {
  g_dir = fs::temp_directory_path() / ("requiem_twin_emblem_" + std::to_string(getpid()));
  // The disc's list of which drop is which sub-weapon, made up.
  fs::create_directories(g_dir);
  std::ofstream(g_dir / "tables.json") << R"({"game.subweapons": [1, 2, 3, 4, 5, 6, 7, 8, 9]})";
  std::string err;
  CHECK(load_game_tables((g_dir / "tables.json").string(), err), "%s", err.c_str());
  test_without();
  test_two_at_once();
  test_throwing();
  test_switched_off();
  test_relics_page();
  test_button_page();
  test_other_buttons();
  test_saves();
  test_display();
  test_touch();
  test_in_the_channel();
  test_pack_relics();
  fs::remove_all(g_dir);
  if (g_failures) { std::printf("%d failure(s)\n", g_failures); return 1; }
  std::printf("twin emblem: all passed\n");
  return 0;
}
