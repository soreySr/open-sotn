// Up and an attack without the hearts for the sub-weapon he carries: nothing
// comes of it (the owner's wish, Dec 29 2026). With made-up weapons and numbers.
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "requiem/game.h"
#include "requiem/subweapons.h"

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

constexpr int COST = 5, SHIELD = item::IRON_SHIELD;

// He stands in a hall with every sub-weapon costing five hearts; `armed` with
// a sword that has a sound of its own and a shield, else with the stand-in sword.
struct Hall {
  Game g;
  bool armed;
  explicit Hall(bool with_weapons) : armed(with_weapons) {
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
    SubweaponTable t;
    for (SubweaponDef& d : t.defs) { d.hearts = COST; d.chain = 4; d.anim = 1; }
    t.loaded = true;
    g.set_subweapon_table(t);
    if (armed) {
      const auto file = (std::filesystem::temp_directory_path() / "requiem_no_hearts_test.txt").string();
      {
        std::ofstream f(file);
        f << "equip " << item::ALUCARD_SWORD << " 10 0 0 0 0 0 64 5 0 6 0 0 Test sword\n"
          << "equip " << SHIELD << " 1 1 0 9 64 128 99 0 6 0 0 Test shield\n"
          << "weapon 0 40 641 0\nwbox 0 0 0 0 0\nwbox 0 20 0 10 10\nweapon 64 0 0 0\nwbox 64 0 0 0 0\nwbox 64 14 -8 4 12\n";
        for (int v = 0; v < 7; ++v) f << "wposes 0 " << v << " 1 1 1 1 1 1 1\nwframes 0 " << v << " 0 0 0 0 0 0 0\n";
        for (int i = 0; i < 10; ++i) f << "wanim 64 " << i << " 0 4 1 1\n";
      }
      CHECK(g.load_weapons(file, err), "%s", err.c_str());
    }
    g.status_mut().hearts_max = 99;
    g.status_mut().equipment[slot::HAND_1] = item::ALUCARD_SWORD;
    g.status_mut().equipment[slot::HAND_2] = armed ? SHIELD : int(item::EMPTY_HAND);
    run(20);
    g.take_sound_events_with_levels();
  }
  void run(int n, uint16_t b = 0) { for (int k = 0; k < n; ++k) g.step(InputFrame{b}); }
  size_t sounds() { return g.take_sound_events_with_levels().size(); }
  bool any_out() const { return !g.subweapons().shots.empty() || !g.hand_shots().shots.empty(); }
};

static void test_too_few() {
  for (const bool armed : {false, true})
    for (int sub = 1; sub <= subweapon::AGUNEA; ++sub)
      for (const uint16_t button : {BTN_ATTACK, BTN_ATTACK2}) {
        Hall h(armed);
        h.g.status_mut().subweapon = sub;
        for (const int hearts : {0, COST - 1})
          for (int k = 0; k < 12; ++k) {  // (a cry comes only half the time)
            h.g.status_mut().hearts = hearts;
            const uint32_t swings = h.g.player().swing_count;
            h.run(1, BTN_UP | button);
            CHECK(!h.g.player().swing.active && h.g.player().swing_count == swings, "sub-weapon %d, %d hearts: he keeps still", sub, hearts);
            h.run(3, BTN_UP | button);
            h.run(2, BTN_UP);
            CHECK(!h.any_out() && h.g.status().hearts == hearts, "sub-weapon %d, %d hearts: nothing thrown or paid", sub, hearts);
            const size_t heard = h.sounds();
            // (The shield's own sound as it comes up is no attack.)
            CHECK(heard == 0 || (armed && button == BTN_ATTACK2), "sub-weapon %d, %d hearts: %zu sounds", sub, hearts, heard);
          }
      }
}

// In the air and walking he goes on as if the button hadn't been pressed.
static void test_moving() {
  for (const bool armed : {false, true})
    for (const uint16_t way : {BTN_RIGHT, BTN_JUMP}) {
      Hall a(armed), b(armed);
      for (Hall* h : {&a, &b}) {
        h->g.status_mut().subweapon = subweapon::DAGGER;
        h->g.status_mut().hearts = COST - 1;
        h->run(8, way);
        h->sounds();
      }
      a.run(1, uint16_t(way | BTN_UP | BTN_ATTACK));
      b.run(1, uint16_t(way | BTN_UP));
      for (int k = 0; k < 40; ++k) {
        const Player &p = a.g.player(), &q = b.g.player();
        CHECK(p.x == q.x && p.y == q.y && p.state == q.state && p.anim.anim == q.anim.anim && !p.swing.active, "frame %d as without the press", k);
        a.run(1, way);
        b.run(1, way);
      }
      CHECK(a.sounds() == b.sounds(), "and sounds the same");
    }
}

static void test_still_works() {
  for (const bool armed : {false, true}) {
    Hall h(armed);
    h.g.status_mut().subweapon = subweapon::DAGGER;
    // Just enough: it is thrown and paid for; the next press does nothing.
    h.g.status_mut().hearts = COST;
    h.run(1, BTN_UP | BTN_ATTACK);
    CHECK(h.any_out() && h.g.status().hearts == 0 && h.sounds() > 0, "thrown with just enough");
    h.run(90);
    h.sounds();
    h.run(1, BTN_UP | BTN_ATTACK);
    h.run(5);
    CHECK(!h.any_out() && h.sounds() == 0, "the next one isn't");
    // Without Up the sword swings as ever, and with Up too when he carries none.
    uint32_t swings = h.g.player().swing_count;
    h.run(1, BTN_ATTACK);
    h.run(60);
    CHECK(h.g.player().swing_count == swings + 1 && h.sounds() > 0, "the sword, without Up");
    h.g.status_mut().subweapon = 0;
    swings = h.g.player().swing_count;
    h.run(1, BTN_UP | BTN_ATTACK);
    h.run(60);
    CHECK(h.g.player().swing_count == swings + 1 && h.sounds() > 0, "the sword, with no sub-weapon");
  }
  // His shield's button still raises the shield.
  Hall h(true);
  h.g.status_mut().subweapon = subweapon::DAGGER;
  h.g.status_mut().hearts = 0;
  h.run(4, BTN_UP | BTN_ATTACK2);
  CHECK(h.g.player().guarding, "the shield comes up");
  h.run(4, BTN_UP | BTN_ATTACK | BTN_ATTACK2);
  CHECK(h.g.player().guarding && !h.g.player().swing.active, "and stays up through a throw that can't be");
}

int main() {
  test_too_few();
  test_moving();
  test_still_works();
  if (g_failures) std::printf("%d failures\n", g_failures);
  else std::printf("all no-hearts tests passed\n");
  return g_failures != 0;
}
