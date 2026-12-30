// Checks of how he and Death are drawn, with made-up rooms, pictures and
// numbers: the red rim round him, Death and his scythe as he takes the gear,
// and the fading copies behind him when he goes from one room to another.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <vector>

#include "requiem/ending.h"
#include "requiem/framebuffer.h"
#include "requiem/game.h"
#include "requiem/game_tables.h"
#include "requiem/hud.h"
#include "requiem/mist_cloud.h"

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

static int px(const Game& g) { return fx_floor(g.player().x); }
static int py(const Game& g) { return fx_floor(g.player().y); }
static void run(Game& g, int frames, uint16_t held = 0) {
  for (int k = 0; k < frames; ++k) g.step(InputFrame{held});
}
static void fill(const std::string& id, std::vector<long long> v) {
  for (GameTableBase* t : game_tables())
    if (t->id() == id) {
      if (!v.empty()) v.resize(t->ints(), v.back());
      t->set(v);
      return;
    }
  std::printf("no table %s\n", id.c_str());
  std::exit(1);
}

constexpr uint16_t kBody = 0x7C00;  // blue
constexpr int kRim = 10, kWide = 24, kTall = 48;

// One picture for every pose: a blue body with a rim, a pixel wide, in the
// colour that glows.
static PlayerAnimData him() {
  PlayerAnimData d;
  d.anims.resize(0x100, {{4, 1}, {0, 0}});
  d.frames = {{0, 0, 0, 0}, {-12, -24, kWide, kTall}};
  d.pictures.resize(2);
  std::vector<uint8_t> index(kWide * kTall, 1);
  for (int y = 0; y < kTall; ++y)
    for (int x = 0; x < kWide; ++x)
      if (!x || !y || x == kWide - 1 || y == kTall - 1) index[size_t(y * kWide + x)] = kRim;
  d.pictures[1] = {kWide, kTall, std::vector<uint32_t>(index.size(), 0xFF808080u), index};
  return d;
}

// Palettes, no sets but one empty, and the rim's glow as a disc has it: red
// from the start.
static void dress(Game& g) {
  const std::filesystem::path dir = std::filesystem::temp_directory_path() / "requiem_hero_drawing_test";
  std::filesystem::remove_all(dir);
  std::filesystem::create_directories(dir / "sprites");
  {
    std::ofstream f(dir / "sprites" / "none.isprites", std::ios::binary);
    f.write("RQIX\1\0\0\0\0\0", 10);
    std::ofstream p(dir / "sprites" / "his.palettes", std::ios::binary);
    const auto u16 = [&](int v) { p.put(char(v & 0xFF)).put(char(v >> 8 & 0xFF)); };
    p.write("RQPL", 4);
    u16(1), u16(0), u16(0x100);
    for (int k = 0; k < 16; ++k) u16(k == 1 ? kBody : k == kRim ? 0x8430 : 0);
    std::ofstream t(dir / "anims.txt");
    t << "anim 23 4 2\nset 100a 8430\nset 100a 843f\n";
  }
  std::string err;
  CHECK(g.load_sprite_sets((dir / "sprites").string(), err), "%s", err.c_str());
  CHECK(g.load_palette_effects((dir / "anims.txt").string(), err), "%s", err.c_str());
  g.set_view_width(ORIGINAL_SCREEN_W);
  g.set_debug_overlay(false);
}

struct Seen { int body = 0, red_most = 0, rim = 0; };
static Seen look(Game& g) {
  Framebuffer fb(ORIGINAL_SCREEN_W, SCREEN_H);
  g.render(fb);
  Seen s;
  const int x0 = px(g) - g.camera_x() - 12, y0 = py(g) - g.camera_y() - 24;
  for (int y = 0; y < kTall; ++y)
    for (int x = 0; x < kWide; ++x) {
      const uint32_t c = fb.get(x0 + x, y0 + y);
      const bool rim = !x || !y || x == kWide - 1 || y == kTall - 1;
      if (!rim) s.body += c == psx_rgb(kBody);
      else if (green(c) < 12 && blue(c) < 12) { ++s.rim; s.red_most = std::max<int>(s.red_most, red(c)); }
    }
  return s;
}

static Room square(const char* id, int map_x, int map_y, bool left_open, bool right_open, bool top_open, bool bottom_open) {
  std::string text = std::string("name ") + id + "\n---\n";
  for (int y = 0; y < 16; ++y) {
    std::string row(16, '.');
    if (y >= 13) row = bottom_open ? "####........####" : "################";
    if (y == 0) row = top_open ? "####........####" : "################";
    if (y > 0 && y < 13) {
      if (!left_open || y < 6) row.front() = '#';
      if (!right_open || y < 6) row.back() = '#';
    }
    if (y == 12) row[2] = 'P';
    text += row + "\n";
  }
  Room r;
  std::string err;
  CHECK(parse_room_text(text, r, err), "%s", err.c_str());
  r.id = id;
  r.stage = "t";
  r.has_map = true;
  r.map_x = map_x;
  r.map_y = map_y;
  return r;
}

// The rim is there, black to red and back, only while Dark Metamorphosis (or
// what else sets its time) lasts.
static void test_rim() {
  PlayerAnimData data = him();
  Game g;
  dress(g);
  g.set_room(square("a", 0, 0, false, false, false, false));
  g.mutable_player().anim.data = &data;
  run(g, 20);
  for (int k = 0; k < 40; ++k) {
    const Seen s = look(g);
    CHECK(s.body == (kWide - 2) * (kTall - 2), "he is drawn (%d)", s.body);
    CHECK(s.red_most == 0, "no red round him at %d: %d", k, s.red_most);
    run(g, 3);
  }
  for (int again = 0; again < 2; ++again) {
    g.mutable_status().metamorphosis = 260;
    int most = 0, dips = 0;
    bool high = false;
    run(g, 2);
    CHECK(look(g).rim == 2 * (kWide + kTall) - 4 && look(g).red_most < 40, "dark at first: %d", look(g).red_most);
    while (g.status().metamorphosis > 1) {
      run(g, 1);
      const int r = look(g).red_most;
      most = std::max(most, r);
      if (r > 240) high = true;
      if (high && r < 20) { ++dips; high = false; }
    }
    CHECK(most == 255 && dips == 2, "to full red and back, twice: up to %d, %d times", most, dips);
    run(g, 2);
    CHECK(look(g).red_most == 0, "gone with it");
    run(g, 200);
    CHECK(look(g).red_most == 0, "and stays so");
  }
}

// Death: once he has a picture he is never without one until he has gone, and
// the scythe of its own shows only as he gestures and leaves, under him.
static void test_death() {
  const std::vector<std::pair<const char*, std::vector<long long>>> anims = {
      {"gesture1", {8, 1, 8, 7, 8, 10, 255, 0}}, {"float", {6, 12, 5, 13, 0}}, {"settle", {5, 16, 5, 17, 0}},
      {"scythe1", {5, 20, 5, 21, 0}}, {"scythe2", {5, 24, 5, 25, 0}}, {"take1", {8, 2, 7, 3, 255, 0}},
      {"take2", {14, 28, 4, 30, 255, 0}}, {"after_take", {16, 30, 11, 34, 2, 1, 255, 0}},
      {"before_leaving", {9, 1, 11, 8, 255, 0}}, {"leaving", {10, 10, 11, 8, 2, 1, 255, 0}},
      {"gesture3", {5, 1, 10, 36, 255, 0}}, {"gesture2", {8, 1, 9, 39, 255, 0}}, {"appear", {2, 45, 6, 51, 255, 0}},
      {"item_hold", {40}}};
  for (const auto& [name, v] : anims) fill(std::string("death_encounter.") + name, v);
  Room r = square("a", 0, 0, false, false, false, false);
  r.objects.push_back({"death_sky_swirl", 128, 64, 0});
  r.objects.push_back({"cutscene", 128, 64, 0});
  Game g;
  dress(g);
  g.set_room(r);
  SpriteBank* bank = const_cast<SpriteBank*>(g.sprite_bank());
  const SpriteSet::Part of_him{-8, -8, 16, 16, 0, std::vector<uint8_t>(256, 1)}, of_it{-8, -8, 16, 16, 0, std::vector<uint8_t>(256, 2)};
  for (int k = 0; k < 64; ++k)
    bank->sets["t_ovl8"].frames.push_back(!k ? std::vector<SpriteSet::Part>{} : std::vector<SpriteSet::Part>{k >= 20 && k < 28 ? of_it : of_him});
  bank->palettes.palettes[DeathEncounter::kPalette] = {0, 0x03E0, 0x7C1F};
  run(g, 1);
  const DeathEncounter& d = g.death_encounter();
  CHECK(d.active, "Death's room");
  std::set<int> steps, with_scythe;
  int gaps = 0, wrong_glow = 0, on_top = 0, fresh = 0, last_picture = 0;
  for (int f = 0; f < 4000 && d.active; ++f) {
    const auto old = d.shadows;
    run(g, 1);
    if (!d.death_here) continue;
    if (d.death_step > 1) {
      steps.insert(d.death_step);
      gaps += d.anim.frame == 0;
      if (d.death_step == 4) wrong_glow += d.anim.frame != 55;
      last_picture = d.anim.frame;
    }
    if (d.scythe.frame) {
      with_scythe.insert(d.death_step);
      Framebuffer fb(ORIGINAL_SCREEN_W, SCREEN_H);
      g.render(fb);
      const int x = fx_floor(d.dx) - g.camera_x(), y = fx_floor(d.dy) - g.camera_y();
      if (x >= 0 && y >= PLAY_TOP && x < fb.width() && y < PLAY_BOTTOM) on_top += fb.get(x, y) != psx_rgb(0x03E0);
    }
    for (size_t k = 0; k < old.size(); ++k)
      if (!old[k].alive && d.shadows[k].alive) { ++fresh; CHECK(d.shadows[k].opacity == 0x40, "a new shadow at its brightest (%d)", d.shadows[k].opacity); }
  }
  CHECK(!d.active && g.robbed() && last_picture, "he has been and gone");
  CHECK(steps.size() >= 17, "through his steps (%d)", int(steps.size()));
  CHECK(gaps == 0, "%d frames without him", gaps);
  CHECK(wrong_glow == 0, "%d frames of the glow without his picture", wrong_glow);
  CHECK(on_top == 0, "%d frames with the scythe over him", on_top);
  CHECK(fresh > 32, "shadows (%d)", fresh);
  // (A step's last frame already counts as the next one.)
  for (const int s : with_scythe) CHECK(s == 7 || s == 8 || s == 9 || s == 10 || s == 11 || s == 12 || s == 13 || s == 14 || s == 16 || s == 18 || s == 19, "a scythe in step %d", s);
  for (const int s : {7, 9, 11, 13, 16, 18, 19}) CHECK(with_scythe.count(s), "none in step %d", s);
  int floating = 0;  // of his own accord he floats with the one in his pictures
  Game h;
  h.set_room(r);
  for (int f = 0, in = 0, step = 0; f < 4000 && !h.robbed(); ++f) {
    run(h, 1);
    const DeathEncounter& e = h.death_encounter();
    in = e.death_step == step ? in + 1 : 0;
    step = e.death_step;
    if ((step == 6 || step == 8 || step == 10 || step == 12 || step == 14 || step == 15) && in > 0) floating += e.scythe.frame != 0;
  }
  CHECK(floating == 0, "%d frames with two scythes", floating);
  for (const auto& [name, v] : anims) fill(std::string("death_encounter.") + name, {});
}

// From room to room the copies stay behind him; into another stage none do.
static void after_tables(bool on) {
  fill("hero.after_frames", on ? std::vector<long long>{10, 8} : std::vector<long long>{});
  fill("hero.after_dims", on ? std::vector<long long>{4, 6} : std::vector<long long>{});
  fill("hero.after_gone", on ? std::vector<long long>{8, 16} : std::vector<long long>{});
}
static void test_after_images() {
  PlayerAnimData data = him();
  struct Way { const char* name; int x, y; uint16_t held; int map_x, map_y; bool teleport; };
  const Way ways[] = {{"right", 200, 170, BTN_RIGHT, 1, 0, false}, {"left", 56, 170, BTN_LEFT, -1, 0, false}, {"down", 128, 150, 0, 0, 1, false},
                      {"far right", 200, 170, BTN_RIGHT, 1, 0, true}};
  for (const Way& w : ways) {
    std::vector<uint64_t> hashes[2];
    for (const bool on : {true, false}) {
      after_tables(on);
      const Room here = square("t_00", 4, 4, true, true, false, true);
      Room there = square("t_01", 4 + w.map_x, 4 + w.map_y, true, true, true, false);
      if (w.teleport) { there.map_x = 20; there.stage = "u"; }
      Game g;
      if (w.teleport) {
        Game::StageData d;
        StageTeleport t{};
        t.left = t.right = 5;
        t.top = t.bottom = 4;
        t.room = "t_01";
        t.x = 60;
        t.y = 170;
        d.teleports.push_back(t);
        g.set_stage_data("t", d);
      }
      g.set_view_width(ORIGINAL_SCREEN_W);
      g.set_world({here, there}, 0);
      g.mutable_player().anim.data = &data;
      g.place_player(w.x, w.y);
      WolfBody::Trail& trail = g.mutable_player().wolf_body.trails[0];
      int f = 0, out_before = 0;
      std::vector<std::pair<int, int>> behind;
      for (; f < 200 && g.room().id == "t_00"; ++f) {
        out_before = 0;
        behind.clear();
        for (const auto& im : g.after_images().images) { out_before += im.frame > 0; behind.push_back({im.x - px(g), im.y - py(g)}); }
        trail.state = 3;
        trail.x = px(g) - 20;
        trail.y = py(g) - 24;
        run(g, 1, w.held);
      }
      CHECK(g.room().id == "t_01", "%s: into the other room", w.name);
      CHECK(!on || out_before >= 3, "%s: with copies out (%d)", w.name, out_before);
      int out = 0;
      for (const auto& im : g.after_images().images) out += im.frame > 0;
      if (on) CHECK(w.teleport ? out == 0 : out == out_before, "%s: %d copies come along of %d", w.name, out, out_before);
      if (on && !w.teleport && !w.map_y)
        for (size_t k = 0; k < behind.size(); ++k) {
          const auto& im = g.after_images().images[k];
          CHECK(im.x - px(g) == behind[k].first && im.y - py(g) == behind[k].second, "%s: copy %d as far behind as it was", w.name, int(k));
        }
      if (w.teleport) CHECK(trail.state != 3, "%s: nor the wolf's", w.name);
      else CHECK(std::abs(trail.x + 20 - px(g)) <= 4, "%s: the wolf's too, %d from him", w.name, trail.x + 20 - px(g));
      for (int k = 0; k < 60; ++k) {
        for (const auto& im : g.after_images().images)
          if (im.frame > 0)
            CHECK(std::abs(im.x - px(g)) <= 48 && std::abs(im.y - py(g)) <= (w.map_y ? 136 : 24), "%s: %d frames in, a copy %d, %d from him", w.name, k, im.x - px(g), im.y - py(g));
        hashes[on].push_back(g.state_hash());
        run(g, 1, w.held);
      }
    }
    CHECK(hashes[0] == hashes[1], "%s: only pictures", w.name);
  }
  after_tables(false);
}

// The cloud he is as mist goes with him too: the same after a move as if he
// had never been moved.
static void test_mist() {
  HudLayout t;
  t.mist_size.fill(80);
  Player stays, goes;
  stays.x = goes.x = FX(250);
  stays.y = goes.y = FX(100);
  stays.vx = goes.vx = FX(1);
  MistCloud a, b;
  a.start(stays, t);
  b.start(goes, t);
  constexpr int kOver = 256, kUp = 48;
  for (uint32_t k = 0; k < 120; ++k) {
    if (k == 60) {
      goes.x -= FX(kOver);
      goes.y -= FX(kUp);
      b.shift(-FX(kOver), -FX(kUp));
    }
    const int dx = k < 60 ? 0 : FX(kOver), dy = k < 60 ? 0 : FX(kUp);
    for (Player* p : {&stays, &goes}) p->x += p->vx;
    a.update(stays, k, t);
    b.update(goes, k, t);
    bool same = a.mid_x == b.mid_x + dx && a.mid_y == b.mid_y + dy;
    for (size_t i = 0; i < a.ring.size(); ++i) same &= a.ring[i].x == b.ring[i].x + dx && a.ring[i].y == b.ring[i].y + dy;
    CHECK(same, "frame %d", int(k));
  }
}

// On the cliff of the ending he is in the colours he plays in (his cloak's),
// not those his pictures come with.
static void test_ending_colours() {
  constexpr int kHisBack = 0x8E, kFirst = 0xF0;  // (a pixel's top byte: 0xF0 + which of his colours)
  const std::filesystem::path dir = std::filesystem::temp_directory_path() / "requiem_ending_colours_test";
  std::filesystem::create_directories(dir);
  {
    std::ofstream(dir / "p.anim") << "anim 4 8:0 0:0\nframe " << kHisBack << " -12 -24 " << kWide << " " << kTall << "\n";
    std::ofstream f(dir / "p.sprites", std::ios::binary);
    const auto u32 = [&f](uint32_t v) { for (int k = 0; k < 4; ++k) f.put(char(v >> 8 * k & 0xFF)); };
    f.write("RQSP", 4);
    u32(kHisBack + 1);
    for (int k = 0; k < kHisBack; ++k) u32(0);
    u32(uint32_t(kWide) | uint32_t(kTall) << 16);
    for (int k = 0; k < kWide * kTall; ++k) u32(uint32_t(kFirst + 1) << 24 | 0x808080u);
  }
  Game g;
  std::string err;
  CHECK(g.load_player_anims((dir / "p.anim").string(), err), "%s", err.c_str());
  dress(g);
  g.start_ending(Ending::Kind::Worst);
  const auto there = [&g] { return g.ending() && g.ending()->phase == Ending::Phase::Cliff && g.ending()->dark < 5; };
  for (int k = 0; k < 1000 && !there(); ++k) g.step(InputFrame{});
  Framebuffer fb;
  g.render(fb);
  int blue_ones = 0;
  for (int y = 0; y < fb.height(); ++y)
    for (int x = 0; x < fb.width(); ++x) {
      const uint32_t c = fb.get(x, y);  // (a trace of the dark is still over it)
      blue_ones += blue(c) > 200 && !red(c) && !green(c);
    }
  CHECK(there() && blue_ones == kWide * kTall, "his cloak's blue (%d)", blue_ones);
  std::filesystem::remove_all(dir);
}

int main() {
  test_rim();
  test_death();
  test_after_images();
  test_mist();
  test_ending_colours();
  if (g_failures) std::printf("%d failures\n", g_failures);
  else std::printf("all hero drawing tests passed\n");
  return g_failures != 0;
}
