// The arena of the Minotaur and the Werewolf: what is said there is heard,
// Alucard's last word too, which the silence after the fight hid; and the fire
// the two come in stands over them and evenly about each, where it was behind
// them and beside the Minotaur. The script, the pictures and the room are made up.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

#include "requiem/cutscene.h"
#include "requiem/enemy.h"
#include "requiem/framebuffer.h"
#include "requiem/game.h"
#include "requiem/game_tables.h"
#include "requiem/import_gfx.h"
#include "requiem/lair_fight.h"
#include "requiem/room.h"
#include "requiem/sprites.h"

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

static void set_table(const char* id, std::vector<long long> v) {
  for (GameTableBase* t : game_tables())
    if (std::string(t->id()) == id) {
      if (!v.empty()) v.resize(t->ints(), 0);
      CHECK(t->set(v), "%s", id);
      return;
    }
  CHECK(false, "no table %s", id);
}

static Room arena(int stands_at) {
  std::string text = "---\n";
  for (int y = 0; y < 16; ++y) {
    std::string row(32, y < 13 ? '.' : '#');
    if (y < 13) for (size_t n = 0; n < 5; ++n) row[n] = row[31 - n] = '#';
    if (y == 12) row[size_t(stands_at / 16)] = 'P';
    text += row + "\n";
  }
  Room r;
  std::string error;
  CHECK(parse_room_text(text, r, error), "%s", error.c_str());
  r.id = "bo2_00";
  r.stage = "bo2";
  r.objects.push_back({"arena_fight", 256, 128, 0});
  return r;
}

static const Enemy* find(const Game& g, EnemyKind k) {
  for (const Enemy& e : g.enemies())
    if (e.kind == k && !e.gone) return &e;
  return nullptr;
}

// ---- What is said ----

constexpr int kStageSong = 0x32E, kFirst = 0x3A1, kCall = 0x3A2, kLast = 0x3A3;  // the lines
constexpr int kFrames = 90;

// `patient`: the last script waits until the line is out; else it ends while
// he is still speaking.
static CutsceneData talks(bool patient) {
  enum : uint8_t { END = 0, SOUND = 9, SAID = 11, EVENTS = 12, AWAIT = 16, FLAG = 17 };
  constexpr uint32_t kOne = 0x80181000, kTwo = 0x80182000, kList = 0x80183000;
  const auto line = [](int id) { return std::vector<uint8_t>{SOUND, uint8_t(id >> 4), uint8_t(id & 15)}; };
  const auto join = [](std::initializer_list<std::vector<uint8_t>> parts) {
    std::vector<uint8_t> all;
    for (const auto& p : parts) all.insert(all.end(), p.begin(), p.end());
    return all;
  };
  CutsceneData d;
  // Alucard to his place and Richter; a line; he comes; he calls them with
  // another; he goes, and Alucard is let go.
  d.segments.push_back({kOne, join({{EVENTS, 0x83, 0, 0, 0, AWAIT, 0}, line(kFirst), {SAID, FLAG, 7, FLAG, 4}, line(kCall), {SAID, FLAG, 8, FLAG, 6, END}})});
  d.segments.push_back({kTwo, join({{AWAIT, 0}, line(kLast), patient ? std::vector<uint8_t>{SAID} : std::vector<uint8_t>{}, {FLAG, 12, END}})});
  d.segments.push_back({kList, {0, 1, 0, 1, 0x26, 0, 0, 0, 0, 0, 1, 0, 2, 0x27, 0x10, 0, 6, 12, 0xFF, 0xFF}});
  d.scripts = {kOne, kTwo};
  for (int id : {kFirst, kCall, kLast}) d.lines[id] = {kFrames, 127};
  return d;
}

static void test_lines(bool patient) {
  Game g;
  g.set_cutscene("bo2", talks(patient));
  Game::StageData song;
  song.music = kStageSong;
  g.set_stage_data("bo2", song);
  g.set_world({arena(0x60)}, 0);
  int heard[4] = {}, theme = 0, after = 0;
  bool beaten = false;
  const auto step = [&] {
    g.mutable_status().hp = g.status().hp_max;
    g.step(InputFrame{0});
    const int m = g.music_id();
    if (m >= kFirst && m <= kLast) ++heard[m - kFirst];
    CHECK(m < kFirst || m > kLast || g.music_volume() > 0, "%x is not mute", m);
    theme += m == LairFight::FESTIVAL;
  };
  for (int i = 0; i < 1500 && !(find(g, EnemyKind::Minotaur) && theme > 200); ++i) step();
  CHECK(heard[0] == kFrames && heard[1] == kFrames, "Richter's talk is heard (%d and %d of %d frames)", heard[0], heard[1], kFrames);
  CHECK(theme > 200, "then the fight has its music");
  for (int i = 0; i < 2500 && !beaten; ++i) {
    g.beat_everything();
    step();
    beaten = g.status().recorded(LairFight::ARENA_EVENT);
  }
  for (int i = 0; i < 300; ++i) {
    step();
    after = g.music_id();
  }
  CHECK(beaten, "the two are beaten");
  CHECK(heard[2] == kFrames, "Alucard's last word is heard (%d of %d frames; the script %s)", heard[2], kFrames, patient ? "waits" : "doesn't wait");
  CHECK(after == kStageSong, "and then the stage's music is back (%x)", after);
}

// ---- The fire ----

constexpr int kGreen = 0x200, kBlue = 0x227, kBodyW = 24, kBodyH = 56;

static SpriteSet::Part slab(int x, int y, int w, int h) {
  SpriteSet::Part p;
  p.x = x;
  p.y = y;
  p.w = w;
  p.h = h;
  p.palette = 0;
  p.index.assign(size_t(w * h), 1);
  return p;
}

static void test_fire(const fs::path& dir, int view) {
  Game g;
  g.set_view_width(view);
  g.set_debug_overlay(false);
  std::string error;
  CHECK(g.load_sprite_sets(dir.string(), error) && g.sprite_bank(), "%s", error.c_str());
  SpriteBank* bank = const_cast<SpriteBank*>(g.sprite_bank());
  SpriteSet flame, body;
  flame.frames.resize(2);
  body.frames.resize(2);
  flame.frames[1].push_back(slab(2, -24, 12, 24));  // all of it to one side of its place
  body.frames[1].push_back(slab(-kBodyW / 2, -kBodyH / 2, kBodyW, kBodyH));
  bank->sets["dra14"] = flame;
  bank->sets["bo2_ovl2"] = bank->sets["bo2_ovl3"] = body;
  for (PaletteTable* p : {&bank->palettes, &bank->shared}) {
    p->palettes[kGreen] = {0, 0x03E0};
    p->palettes[kGreen + 0x10] = {0, 0x03E0};
    p->palettes[kBlue] = {0, 0x2000};
  }
  g.set_world({arena(0x100)}, 0);

  Framebuffer fb;
  struct { double light = 0, moment = 0; int over = 0, x = 0, turned = 0, straight = 0, under = 0; } of[2];
  for (int k = 0; k < 420; ++k) {
    g.mutable_status().hp = g.status().hp_max;
    g.step(InputFrame{0});
    const Enemy* who[2] = {find(g, EnemyKind::Minotaur), find(g, EnemyKind::Werewolf)};
    for (const Enemy& e : g.enemies()) {
      if (e.kind != EnemyKind::ArenaSmoke || !who[0] || !who[1]) continue;
      auto& o = of[fx_floor(e.x) < 256];
      ++(e.flip ? o.turned : o.straight);
      const Enemy& he = *who[fx_floor(e.x) < 256];
      o.under += e.z <= he.z;
      if (o.turned + o.straight == 1) CHECK(e.anchor == fx_floor(he.x), "the fire's middle is at %d, he at %d", e.anchor, fx_floor(he.x));
    }
    if (!who[0] || !who[1] || !find(g, EnemyKind::ArenaSmoke) || who[0]->step != 0) continue;
    g.render(fb);
    for (int n = 0; n < 2; ++n) {
      const int x = fx_floor(who[n]->x), y = fx_floor(who[n]->y);
      of[n].x = x;
      for (int sy = 64; sy < fb.height(); ++sy)  // (clear of his bars)
        for (int rx = x - 48; rx <= x + 48; ++rx) {
          const int sx = rx - g.view_x(), blue_here = sx >= 0 && sx < fb.width() ? int(fb.get(sx, sy) & 0xFF) : 0;
          of[n].light += blue_here;
          of[n].moment += blue_here * (rx - x);
          const bool on_him = std::abs(rx - x) < kBodyW / 2 - 1 && std::abs(sy + g.camera_y() - y) < kBodyH / 2 - 1;
          of[n].over += on_him && blue_here && who[n]->step_s >= 2 && who[n]->blend == blend_mode::NONE;
        }
    }
  }
  for (int n = 0; n < 2; ++n) {
    const char* const name = n ? "the Werewolf" : "the Minotaur";
    const double off = of[n].light > 0 ? of[n].moment / of[n].light : 1e9;
    CHECK(of[n].light > 0 && std::fabs(off) < 3, "view %d: %s's fire is %.1f px off him (at %d)", view, name, off, of[n].x);
    CHECK(of[n].under == 0, "view %d: %d times a flame was behind %s", view, of[n].under, name);
    CHECK(of[n].over > 1000, "view %d: it burns over %s (%d px)", view, name, of[n].over);
    CHECK(of[n].turned && of[n].straight, "view %d: %s's flames lean both ways", view, name);
  }
}

int main() {
  set_table("arena.smoke", {60, 1, 0, 0});
  set_table("minotaur.stand", {8, 1, 0, 0});
  set_table("werewolf.stand", {8, 1, 0, 0});
  const fs::path dir = fs::temp_directory_path() / "requiem_arena_scene_test";
  fs::create_directories(dir);
  CHECK(write_index_set((dir / "speck.isprites").string(), {{}, {{0, 0, 1, 1, 0, {1}}}}), "a pack has pictures");
  test_lines(true);
  test_lines(false);
  for (int view : {342, 426, 512}) test_fire(dir, view);
  if (!g_failures) std::printf("arena scene: all passed\n");
  return g_failures ? 1 : 0;
}
