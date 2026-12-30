// Spikes strike Alucard as in the original. Each time they are heard: one of
// his two cries for a hard blow and the stab under it, and nothing between.
// They take an eighth of his most HP whatever he wears, and throw him up.
// Made-up rooms.
#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

#include "requiem/game.h"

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

// A hall, bare or with spikes over its floor right of where he starts.
static Room hall(bool spiked, const std::string& stage = "") {
  Room r;
  std::string err, text = "name t\n---\n";
  for (int y = 0; y < 12; ++y) {
    std::string row(40, y == 0 || y == 11 ? '#' : '.');
    row.front() = row.back() = '#';
    if (y == 10) {
      row[2] = 'P';
      if (spiked) std::fill(row.begin() + 8, row.end() - 1, '^');
    }
    text += row + "\n";
  }
  CHECK(parse_room_text(text, r, err), "%s", err.c_str());
  r.stage = stage;
  return r;
}

static bool struck(const Player& p) { return p.state == PlayerState::Hit || p.state == PlayerState::ArmorHit; }

// What was heard of him in a number of frames, and how often he was struck.
struct Heard {
  int high = 0, low = 0, yells = 0, deaths = 0, others = 0, stabs = 0, blows = 0, together = 0, taken = 0;
  int cries() const { return high + low; }
  int voices() const { return cries() + yells + deaths + others; }
};

// (`then`: held in turn with `held`, half a second each. He is healed as he
// goes, unless he began with little.)
static Heard listen(Game& g, int frames, uint16_t held, uint16_t then = 0) {
  Heard h;
  for (int f = 0; f < frames; ++f) {
    const bool before = g.player().hit_pending;
    const int hp = g.status().hp;
    g.step(InputFrame{then && f / 30 % 2 ? then : held});
    const bool blow = !before && g.player().hit_pending;  // (it lands in the next frame)
    h.blows += blow;
    h.taken += hp - g.status().hp;
    if (g.status().hp > g.status().hp_max / 2) g.status_mut().hp = g.status().hp_max;
    bool cried = false, stabbed = false;
    for (const int id : g.take_sound_events()) {
      if (id == sfx::VO_ALU_PAIN_C) { ++h.high; cried = true; }
      else if (id == sfx::VO_ALU_PAIN_D) { ++h.low; cried = true; }
      else if (id == sfx::VO_ALU_YELL) ++h.yells;
      else if (id == sfx::VO_ALU_DEATH) ++h.deaths;
      else if (id >= sfx::VO_ALU_PAIN_A && id <= sfx::VO_ALU_SILENCE) ++h.others;
      else if (id == sfx::WEAPON_STAB_B) { ++h.stabs; stabbed = true; }
    }
    h.together += blow && cried && stabbed;
  }
  return h;
}

static void healthy(Game& g, int hp) { g.status_mut().hp_max = 9999; g.status_mut().hp = hp; }

// Walking into them, crouching among them or leaping in, and kept at it: each blow
// has its cry and its stab in the frame it lands, and there are no more.
static void test_each_blow() {
  Heard all;
  for (const uint16_t with : {uint16_t(0), uint16_t(BTN_DOWN), uint16_t(BTN_RIGHT | BTN_JUMP)}) {
    Game g;
    g.set_room(hall(true));
    healthy(g, 9999);
    while (!g.player().hit_pending && g.player().x < fx_from_int(200)) {
      const Heard one = listen(g, 1, BTN_RIGHT);
      CHECK(one.voices() == one.blows, "silent up to the first blow, and heard with it (%d for %d)", one.voices(), one.blows);
    }
    const Heard h = listen(g, 3000, BTN_RIGHT, with);
    CHECK(h.blows > 5, "struck again and again (%d)", h.blows);
    CHECK(h.cries() == h.blows && h.stabs == h.blows && h.together == h.blows, "%d blows: %d cries, %d stabs, %d in time",
          h.blows, h.cries(), h.stabs, h.together);
    CHECK(h.voices() == h.cries(), "no other voice (%d)", h.voices() - h.cries());
    all.high += h.high;
    all.low += h.low;
  }
  CHECK(all.high > 3 && all.low > 3, "both cries come (%d and %d)", all.high, all.low);
  std::printf("  the two cries: %d and %d times\n", all.high, all.low);
}

// The blow that kills him has his death cry alone.
static void test_last_blow() {
  Game g;
  g.set_room(hall(true));
  healthy(g, 1);
  const Heard h = listen(g, 200, BTN_RIGHT);
  CHECK(g.dying() && h.deaths == 1 && h.voices() == 1, "his death cry once and nothing else (%d of %d)", h.deaths, h.voices());
}

// With the Spike Breaker on they neither hurt nor sound; a foe there does
// both, once.
static void test_spike_breaker() {
  Game g;
  g.set_room(hall(true));
  healthy(g, 9999);
  g.status_mut().equipment[slot::BODY] = item::SPIKE_BREAKER;
  Heard h = listen(g, 120, BTN_RIGHT);
  CHECK(h.blows == 0 && h.voices() == 0 && fx_floor(g.player().x) > 160, "among them unhurt and silent (%d, %d)", h.blows, h.voices());
  g.spawn_enemy(EnemyKind::Walker, fx_floor(g.player().x) + 30, 176);
  const int hp = g.status().hp;
  for (int f = 0; f < 120 && !h.blows; ++f) h = listen(g, 1, 0);
  CHECK(h.blows == 1 || struck(g.player()), "the foe strikes him");
  CHECK(h.stabs == 0 && hp - g.status().hp <= 5, "and the spikes add nothing (%d stabs, %d HP)", h.stabs, hp - g.status().hp);
}

// The first blow he takes, held one way from the start of the hall.
static void first_blow(Game& g) {
  for (int f = 0; f < 200 && !struck(g.player()); ++f) g.step(InputFrame{BTN_RIGHT});
  CHECK(struck(g.player()), "they strike him");
}

// What a blow takes doesn't go by his defence, and the throw goes by the stage.
static void test_damage_and_throw() {
  struct Stage { const char* name; int way; };
  // ("": a pack's own. He comes from the left, so away from the spike is left.)
  for (const Stage s : {Stage{"", -1}, Stage{"no2", -1}, Stage{"cat", -1}, Stage{"rdai", -1}, Stage{"dai", 1}, Stage{"nz1", 1}})
    for (const int body : {-1, int(item::ALUCARD_MAIL)}) {
      Game g;
      g.set_room(hall(true, s.name));
      g.status_mut().hp_max = g.status_mut().hp = 800;
      if (body >= 0) g.status_mut().equipment[slot::BODY] = body;
      g.status_mut().defense = body >= 0 ? 120 : 0;
      first_blow(g);
      const Player& p = g.player();
      CHECK(800 - g.status().hp == 100, "%s: an eighth, with %d defence (%d)", s.name, g.status().defense, 800 - g.status().hp);
      CHECK(p.vy < -fx_from_int(3) && p.vx * s.way > 0, "%s: thrown up and %s (%d, %d)", s.name, s.way < 0 ? "left" : "right", p.vx, p.vy);
    }
}

// Beside the spikes he is safe until his middle is over them, and mist isn't
// touched at all.
static void test_reach() {
  Game g;
  g.set_room(hall(true));
  healthy(g, 9999);
  while (!g.player().hit_pending && g.player().x < fx_from_int(200)) g.step(InputFrame{BTN_RIGHT});
  CHECK(fx_floor(g.player().x) >= 128 && fx_floor(g.player().x) < 132, "struck as his middle comes to them (%d)", fx_floor(g.player().x));
  Player p = g.player();
  Room r = hall(true);
  CHECK(p.spike_in_him(r) == 136, "by the first of them");
  p.state = PlayerState::Mist;
  CHECK(p.spike_in_him(r) < 0, "but never as mist");
}

// In the Axe Lord armor he is knocked over with the yell, and hurt as much.
static void test_armor() {
  Game g;
  g.set_room(hall(true));
  healthy(g, 9999);
  g.status_mut().equipment[slot::BODY] = item::AXE_LORD_ARMOR;
  const Heard h = listen(g, 600, BTN_RIGHT);
  CHECK(g.player().armored() && h.blows > 0, "knocked over in the armor (%d)", h.blows);
  CHECK(h.taken == h.blows * (9999 / 8), "%d blows took %d", h.blows, h.taken);
  CHECK(h.yells == h.blows && h.voices() == h.blows && h.stabs == 0, "%d blows: %d yells of %d voices, %d stabs", h.blows, h.yells, h.voices(), h.stabs);
}

int main() {
  test_each_blow();
  test_last_blow();
  test_spike_breaker();
  test_armor();
  test_damage_and_throw();
  test_reach();
  std::printf(g_failures ? "%d FAILED\n" : "all passed\n", g_failures);
  return g_failures ? 1 : 0;
}
