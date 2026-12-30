// Checks of what is seen of a punch with a glove on (the Jewel Knuckles and
// the other three): the streak of light at the fist, and the burst where a
// blow lands. Rooms, pictures and numbers are made up for the tests.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "requiem/framebuffer.h"
#include "requiem/game.h"
#include "requiem/import_gfx.h"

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

constexpr int GLOVE = 97, HEAVY_GLOVE = 98, PLAIN_GLOVE = 99;  // (what they are doesn't matter here)
constexpr int kStreakColours = 0x150, kBurstColours = 0x199;
enum Art { NoLights, Lights, NoPictures };

// Texture page 0x1A with only the streak's strips and the burst's three
// pictures on it (or neither), and their colours.
static std::string pictures(Art art) {
  const fs::path d = fs::temp_directory_path() / ("requiem_gloves_" + std::to_string(art));
  fs::remove_all(d);
  fs::create_directories(d);
  std::vector<uint8_t> page(256 * 256, 0);
  if (art == Lights) {
    for (int y = 0x80; y < 0x90; ++y)
      for (int x = 0x80; x < 0xA0; ++x) page[size_t(y * 256 + x)] = 1;
    for (int y = 0x60; y < 0x80; ++y)
      for (int x = 0x80; x < 0xE0; ++x) page[size_t(y * 256 + x)] = uint8_t(1 + (x - 0x80) / 32);
  }
  const auto colours = [](std::vector<uint16_t> c) { c.resize(16, 0); return c; };
  CHECK(write_index_set((d / "fxpages.isprites").string(), {{}, {IndexPart{0, 0, 256, 256, 0, page}}}) &&
            write_palettes((d / "test.palettes").string(), {{kStreakColours, colours({0, 0xFFFF})},
                                                             {kBurstColours, colours({0, 0x001F, 0x03E0, 0x7C1F})}}),
        "written");
  return d.string();
}

static PlayerAnimData poses() {
  PlayerAnimData d;
  d.anims.resize(0x100, {{4, 1}, {4, 1}, {0xFFFF, 0}});
  for (int k = 0; k < 7; ++k) {
    d.anims[size_t(0x24 + k)].assign(8, {3, 1});
    d.anims[size_t(0x24 + k)].push_back({0xFFFF, 0});
  }
  d.frames = {{0, 0, 0, 0}, {-12, -24, 24, 48}};
  d.pictures.resize(2);
  d.pictures[1] = {24, 48, std::vector<uint32_t>(24 * 48, 0xFF101010u), std::vector<uint8_t>(24 * 48, 1)};
  return d;
}

struct Play {
  Game g;
  Framebuffer fb{426, SCREEN_H};
  Play(const PlayerAnimData& data, Art art, int item) {
    std::string text = "name t\n---\n", err;
    for (int y = 0; y < 16; ++y) {
      std::string row(40, y < 13 ? '.' : '#');
      row.front() = row.back() = '#';
      if (y == 12) row[20] = 'P';
      text += row + "\n";
    }
    Room r;
    CHECK(parse_room_text(text, r, err), "%s", err.c_str());
    const std::string file = (fs::temp_directory_path() / "requiem_gloves.txt").string();
    {
      std::ofstream f(file);
      f << "equip 0 5 0 32 3 -1 0 36 5 8 4 0 Empty hand\n";
      for (int k = 0; k < 3; ++k) {
        const int id = GLOVE + k, record = 16 + 2 - k;  // the third is its file's first, a shorter light
        f << "equip " << id << " 5 0 32 3 " << record << " 0 36 5 8 4 0 A glove\n"
          << "euse " << id << " 43 " << 2 - k << " 128 0 0 0 2 0 0 0\n"
          << "weapon " << record << " 24 0 2\nwpal " << record << " " << kStreakColours << "\n"
          << "wbox " << record << " 0 0 0 0\nwbox " << record << " 20 -11 16 6\n";
        for (int v = 0; v < 7; ++v) f << "wposes " << record << " " << v << " 0 1 1 1 1 0 0 0\n";
      }
    }
    g.set_view_width(426);
    g.set_room(r);
    if (art != NoPictures) CHECK(g.load_sprite_sets(pictures(art), err), "%s", err.c_str());
    CHECK(g.load_weapons(file, err), "%s", err.c_str());
    g.set_debug_overlay(false);
    const_cast<Player&>(g.player()).anim.data = &data;
    g.status_mut().equipment[slot::HAND_1] = item;
    g.status_mut().equipment[slot::HAND_2] = item::EMPTY_HAND;
    run(20);
  }
  void run(int n, int held = 0) { for (int k = 0; k < n; ++k) g.step(InputFrame{uint16_t(held)}); }
  void put_before_him(int hp) {
    g.spawn_enemy(EnemyKind::Dummy, x() + 34, y() - 8);
    Enemy& e = const_cast<Enemy&>(g.enemies().back());
    e.x = fx_from_int(x() + 34), e.y = fx_from_int(y() - 8);
    e.half_w = e.half_h = 8, e.off_y = e.off_back = 0;
    e.hp = e.max_hp = hp;
  }
  const Framebuffer& picture() { g.render(fb); return fb; }
  int x() const { return fx_floor(g.player().x); }
  int y() const { return fx_floor(g.player().y); }
};

struct Lit { int dots = 0, x0 = 9999, x1 = -9999, y0 = 9999, y1 = -9999; };
// Where two pictures differ, in px from him (positive: before him).
static Lit differ(Play& a, Play& b) {
  const Framebuffer &p = a.picture(), &q = b.picture();
  Lit l;
  for (int y = 0; y < p.height(); ++y)
    for (int x = 0; x < p.width(); ++x) {
      if (p.get(x, y) == q.get(x, y)) continue;
      const int rx = (x + a.g.view_x() - a.x()) * (a.g.player().facing_left ? -1 : 1), ry = y + a.g.camera_y() - a.y();
      ++l.dots;
      l.x0 = std::min(l.x0, rx), l.x1 = std::max(l.x1, rx);
      l.y0 = std::min(l.y0, ry), l.y1 = std::max(l.y1, ry);
    }
  return l;
}

// The same punch with the lights' pictures and with blank ones: what differs
// is the streak. It is there while the arm is out, each way he can face.
static void test_streak() {
  const PlayerAnimData data = poses();
  for (const int item : {GLOVE, HEAVY_GLOVE, PLAIN_GLOVE})
    for (const bool left : {false, true}) {
      Play a(data, Lights, item), b(data, NoLights, item);
      const int way = left ? BTN_LEFT : BTN_RIGHT;
      for (Play* p : {&a, &b}) p->run(3, way), p->run(30), p->run(1, BTN_ATTACK);
      CHECK(a.g.player().swing.active && a.g.player().facing_left == left, "a punch");
      const int last = item == PLAIN_GLOVE ? 3 : 4;
      int shown = 0, widths = 0, before = 0;
      for (int k = 0; k < 40 && a.g.player().swing.active; ++k) {
        const int pose = a.g.player().anim.pose;
        const Lit l = differ(a, b);
        const bool out = pose >= 2 && pose <= last;
        CHECK((l.dots > 0) == out, "item %d, pose %d: %d dots", item, pose, l.dots);
        if (l.dots) {
          ++shown;
          CHECK(l.x1 > 24 && l.x1 <= 36 && l.x0 >= -16 && l.x0 < 8, "before him, trailing back (%d to %d)", l.x0, l.x1);
          CHECK(l.y1 - l.y0 <= 16 && l.y1 < 0 && l.y0 >= -24, "at the fist's height (%d to %d)", l.y0, l.y1);
          widths += before && before != l.x0;
          before = l.x0;
        }
        a.run(1), b.run(1);
      }
      CHECK(shown >= 6 && widths >= 2, "it flickers (%d frames, %d changes)", shown, widths);
      CHECK(a.g.state_hash() == b.g.state_hash(), "pictures change nothing in play");
      a.run(30), b.run(30);
      CHECK(!differ(a, b).dots, "and nothing is left of it");
    }
}

static void test_bare_hand() {
  const PlayerAnimData data = poses();
  Play a(data, Lights, item::EMPTY_HAND), b(data, NoLights, item::EMPTY_HAND);
  a.run(1, BTN_ATTACK), b.run(1, BTN_ATTACK);
  for (int k = 0; k < 30; ++k, a.run(1), b.run(1)) CHECK(!differ(a, b).dots, "the bare fist has no light");
}

static int count(const Framebuffer& fb, uint16_t colour) {
  return int(std::count(fb.data(), fb.data() + size_t(fb.width()) * size_t(fb.height()), psx_rgb(colour)));
}

// A blow that lands: three pictures, two frames each, about the spot; none
// for a miss. And all of it about where the two boxes met.
static void test_burst() {
  const PlayerAnimData data = poses();
  constexpr uint16_t kCells[3] = {0x001F, 0x03E0, 0x7C1F};
  for (const int hp : {0, 500, 0x7FFF}) {
    Play t(data, Lights, GLOVE);
    if (hp) t.put_before_him(hp);
    const int hits = t.g.hits_landed();
    t.run(1, BTN_ATTACK);
    std::vector<int> seen;
    for (int k = 0; k < 30; ++k, t.run(1)) {
      const Framebuffer& fb = t.picture();
      for (int c = 0; c < 3; ++c)
        if (const int n = count(fb, kCells[c])) {
          seen.push_back(c);
          CHECK(n == 32 * 32, "the whole picture (%d dots)", n);
          const HitNumbers::Spot at = t.g.hit_numbers().bursts.front().corner;
          const int dx = at.x - (t.x() + 27 - 16), dy = at.y - (t.y() - 10 - 13);  // 27: between 20 and 34
          CHECK(dx >= 0 && dx < 8 && dy >= -1 && dy < 9, "where it landed (%d, %d off)", dx, dy);
        }
    }
    if (hp) CHECK(t.g.hits_landed() == hits + 1, "one blow");
    CHECK(seen == (hp ? std::vector<int>{0, 0, 1, 1, 2, 2} : std::vector<int>{}), "hp %d: %zu frames of it", hp, seen.size());
  }
  // Without the pictures: something small, for as long.
  Play t(data, NoPictures, GLOVE);
  t.put_before_him(500);
  t.run(1, BTN_ATTACK);
  int frames = 0;
  for (int k = 0; k < 30; ++k, t.run(1)) {
    t.picture();
    frames += !t.g.hit_numbers().bursts.empty();
  }
  CHECK(frames == HitNumbers::BURST_FRAMES, "%d frames", frames);
}

int main() {
  test_streak();
  test_bare_hand();
  test_burst();
  std::printf(g_failures ? "%d failures\n" : "glove tests passed\n", g_failures);
  return g_failures ? 1 : 0;
}
