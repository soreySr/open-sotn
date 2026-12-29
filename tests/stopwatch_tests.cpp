// Enemies beaten while the stopwatch holds time, and what they hold in their
// hands drawn as a plain block (Dec 29 2026), with made-up rooms and tables.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include "requiem/enemy.h"
#include "requiem/framebuffer.h"
#include "requiem/game.h"
#include "requiem/game_tables.h"
#include "requiem/import_gfx.h"
#include "requiem/sprites.h"
#include "requiem/status.h"
#include "requiem/stopped_time.h"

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

// The tables the enemies move by, filled so that every picture list ends and
// lasts: pairs of (frames, picture), over with 0.
static void fill_tables() {
  for (GameTableBase* t : game_tables()) {
    const std::string id = t->id();
    if (id.rfind("axe_knight_blue.", 0) != 0) continue;
    std::vector<long long> v(t->ints(), 0);
    if (id.find("box") == std::string::npos && id != "axe_knight_blue.ground" && id != "axe_knight_blue.bursts" &&
        id != "axe_knight_blue.attacks")
      for (size_t k = 0; k + 2 < v.size(); k += 2) { v[k] = 4; v[k + 1] = 1 + int(k / 2); }
    if (id == "axe_knight_blue.die") v = {4, 1, 4, 2, 4, 3, 4, 4, 255, 0};  // (stays on its last picture)
    if (id == "axe_knight_blue.boxes" || id == "axe_knight_blue.axe_boxes")
      for (size_t k = 0; k + 3 < v.size(); k += 4) { v[k + 2] = 9; v[k + 3] = 9; }
    if (id == "axe_knight_blue.ground") v = {0, 32, 0, 4, 8, -4, -16, 0};
    CHECK(t->set(v), "%s", id.c_str());
  }
}

static Room hall(const char* stage, const char* enemy = nullptr) {
  std::string text = "name t\n---\n";
  for (int y = 0; y < 16; ++y) {
    std::string row(32, y < 1 || y >= 12 ? '#' : '.');
    row.front() = row.back() = '#';
    if (y == 11) row[3] = 'P';
    text += row + "\n";
  }
  Room r;
  std::string err;
  CHECK(parse_room_text(text, r, err), "%s", err.c_str());
  r.stage = stage;
  r.id = std::string(stage) + "_90";
  if (enemy) {
    r.objects.push_back({enemy, 180, 160, 0});
    r.objects.back().slot = 0;
  }
  return r;
}

static std::vector<Enemy>& all(Game& g) { return const_cast<std::vector<Enemy>&>(g.enemies()); }
static Enemy* find(Game& g, EnemyKind k) {
  for (Enemy& e : all(g))
    if (!e.gone && e.kind == k) return &e;
  return nullptr;
}
static int count(Game& g, const std::function<bool(const Enemy&)>& f) { return int(std::count_if(g.enemies().begin(), g.enemies().end(), f)); }

// A game with an enemy in it, and the real key press that stops time.
struct Held {
  Game g;
  explicit Held(const char* name, const char* stage = "no3") {
    g.set_view_width(256);
    g.set_room(hall(stage, name));
    SubweaponTable t;
    t.defs[subweapon::STOPWATCH] = {0, 20, 0x1000, 1, 50, 4, 184, 71, 1, 0};
    t.loaded = true;
    g.set_subweapon_table(t);
    run(30);
  }
  void run(int n, uint16_t b = 0) {
    for (int k = 0; k < n; ++k) g.step(InputFrame{b});
  }
  void stop() {
    g.status_mut().hearts = 90;
    g.status_mut().hearts_max = 99;
    g.status_mut().subweapon = subweapon::STOPWATCH;
    run(1, BTN_UP | BTN_ATTACK);
    run(3);
    CHECK(g.subweapons().time_stop > 0, "time is held");
  }
  bool held() const { return g.subweapons().time_stop > 0; }
};

// Every enemy a room places: beaten with time held it dies at once, and it and
// all that its death threw out are gone about as soon as without the watch.
static void test_each_dies() {
  int tried = 0, seen = 0;
  for (const auto& [name, def] : builtin_enemy_defs()) {
    if (def.hp <= 0 || !lives_by_itself(def.behavior) || def.behavior == EnemyKind::BloodSkeleton) continue;
    if (def.behavior == EnemyKind::SkullLord) continue;  // (it needs the disc's tables to be there at all)
    int took[2] = {-1, -1}, made[2] = {0, 0};
    uint32_t kills[2] = {0, 0};
    bool there = true, stuck = false;
    for (const bool watch : {false, true}) {
      Held h(name.c_str());
      Enemy* e = find(h.g, def.behavior);
      if (!e) { there = false; break; }
      if (watch) h.stop();
      else h.run(4);
      e = find(h.g, def.behavior);
      if (!e) { there = false; break; }
      const auto here = [&] { return count(h.g, [](const Enemy& x) { return !x.gone && !x.is_drop(); }); };
      const int before = here();
      const uint32_t had = h.g.status().kills;
      h.g.beat_everything();
      kills[watch] = h.g.status().kills - had;
      for (int f = 1; f <= 420; ++f) {
        const uint32_t age = (e = find(h.g, def.behavior)) ? e->age : 0;
        const bool dying = e && e->defeated;
        h.run(1);
        e = find(h.g, def.behavior);
        if (watch && h.held() && dying && e && e->defeated && e->age != age + 1) stuck = true;
        made[watch] = std::max(made[watch], here() - before);
        if (watch && !h.held()) break;
        if (!here()) { took[watch] = f; break; }
      }
    }
    CHECK(!stuck, "%s: goes on dying with time held", name.c_str());
    seen += there;
    if (!there || took[0] < 0) continue;  // (one that needs its stage, or the disc's tables, to come or to go)
    ++tried;
    CHECK(took[1] > 0 && took[1] <= took[0] + 60, "%s: gone %d frames after, %d with time held", name.c_str(), took[0], took[1]);
    CHECK(kills[1] == kills[0], "%s: counted", name.c_str());
    CHECK((made[0] > 0) == (made[1] > 0), "%s: its death throws out as much (%d, %d)", name.c_str(), made[0], made[1]);
  }
  CHECK(tried >= 30 && seen >= 60, "most kinds were tried (%d to the end, of %d)", tried, seen);
}

// A living one stands still, its flash and stun run out, and it goes on after.
static void test_living_wait() {
  Held h("skeleton");
  Enemy* e = find(h.g, EnemyKind::Skeleton);
  CHECK(e, "a skeleton");
  if (!e) return;
  h.stop();
  e = find(h.g, EnemyKind::Skeleton);
  e->flash = 15;
  e->stun = 9;
  const fx x = e->x;
  const int pose = e->pose, timer = e->pose_timer;
  h.run(60);
  e = find(h.g, EnemyKind::Skeleton);
  CHECK(e && e->x == x && e->pose == pose && e->pose_timer == timer, "it stands still");
  CHECK(e && !e->flash && !e->stun, "its flash has worn off");
  for (int f = 0; f < 900 && h.held(); ++f) h.run(1);
  h.run(120);
  e = find(h.g, EnemyKind::Skeleton);
  CHECK(e && (e->x != x || e->pose != pose || e->pose_timer != timer), "and goes on afterwards");
}

// One dies, its neighbour doesn't stir.
static void test_neighbour_waits() {
  Held h("skeleton");
  h.g.spawn_enemy(EnemyKind::Skeleton, 220, 160);
  h.run(20);
  h.stop();
  Enemy* a = nullptr;
  Enemy* b = nullptr;
  for (Enemy& e : all(h.g))
    if (e.kind == EnemyKind::Skeleton) (a ? b : a) = &e;
  CHECK(a && b, "two of them");
  if (!a || !b) return;
  a->defeated = true;
  const fx x = b->x;
  const int timer = b->pose_timer;
  h.run(100);
  CHECK(count(h.g, [](const Enemy& e) { return e.kind == EnemyKind::Skeleton; }) == 1, "one is left");
  Enemy* left = find(h.g, EnemyKind::Skeleton);
  CHECK(left && !left->loose && left->x == x && left->pose_timer == timer, "and hasn't stirred");
}

// Two that work together: the owl's knight dies with his sword, the owl waits.
static void test_owl_waits() {
  Held h("owl");
  h.stop();
  Enemy* knight = find(h.g, EnemyKind::OwlKnight);
  Enemy* owl = find(h.g, EnemyKind::Owl);
  CHECK(knight && owl && find(h.g, EnemyKind::OwlKnightSword), "the three of them");
  if (!knight || !owl) return;
  knight->defeated = true;
  const uint32_t age = owl->age;
  h.run(40);
  owl = find(h.g, EnemyKind::Owl);
  Enemy* sword = find(h.g, EnemyKind::OwlKnightSword);
  CHECK(owl && owl->age == age && !owl->loose, "the owl stands still");
  CHECK(!sword || sword->loose, "his sword goes with him");
}

// What the disc's table says of the ones the watch doesn't hold, or slows.
static void test_flags() {
  for (const auto& [flag, pace] : {std::pair{0u, 0}, {0x200u, 15}, {0x2000u, 60}}) {
    Held h("skeleton");
    h.stop();
    Enemy* e = find(h.g, EnemyKind::Skeleton);
    if (!e) continue;
    e->flags |= flag;
    const uint32_t age = e->age;
    h.run(60);
    e = find(h.g, EnemyKind::Skeleton);
    CHECK(e && int(e->age - age) == pace, "flag %x: moved %d of 60 frames", flag, e ? int(e->age - age) : -1);
  }
}

// The Outer Wall's axe knight: it goes with its axe, and the axe in its hand,
// a reach without a picture, is never drawn.
static void test_axe_in_hand() {
  fill_tables();
  {
    Held h("axe_knight_blue", "no1");
    CHECK(find(h.g, EnemyKind::AxeKnightBlue) && find(h.g, EnemyKind::AxeKnightReach), "it and its axe");
    h.stop();
    h.g.beat_everything();
    h.run(5);
    Enemy* k = find(h.g, EnemyKind::AxeKnightBlue);
    CHECK(k && k->defeated && k->step == 8, "dying at once");
    for (int f = 0; f < 460 && find(h.g, EnemyKind::AxeKnightBlue); ++f) h.run(1);
    CHECK(h.held(), "with time still held");
    CHECK(!find(h.g, EnemyKind::AxeKnightBlue) && !find(h.g, EnemyKind::AxeKnightReach), "gone, and its axe with it");
  }
  Game g;
  g.set_view_width(256);
  g.set_room(hall("no1", "axe_knight_blue"));
  for (int k = 0; k < 40; ++k) g.step(InputFrame{0});
  const auto picture = [&](bool with) {
    std::vector<Enemy> kept = all(g);
    if (!with) all(g).clear();
    Framebuffer fb;
    g.render(fb);
    all(g) = kept;
    return fb;
  };
  const auto differ = [&] {
    const Framebuffer a = picture(true), b = picture(false);
    int n = 0;
    for (int y = 0; y < a.height(); ++y)
      for (int x = 0; x < a.width(); ++x) n += a.get(x, y) != b.get(x, y);
    return n;
  };
  Enemy* axe = find(g, EnemyKind::AxeKnightReach);
  CHECK(axe && !axe->body().empty(), "its reach is there");
  std::erase_if(all(g), [](const Enemy& e) { return e.kind != EnemyKind::AxeKnightReach; });
  CHECK(differ() > 100, "without pictures a box shows where it is");
  const fs::path dir = fs::temp_directory_path() / "requiem_stopwatch_test";
  fs::create_directories(dir);
  write_index_set((dir / "speck.isprites").string(), {{}, {{0, 0, 1, 1, 0, {1}}}});
  std::string err;
  CHECK(g.load_sprite_sets(dir.string(), err), "%s", err.c_str());
  CHECK(differ() == 0, "with them, nothing (%d)", differ());
  // Nor any other: only what is drawn by hand, not from a picture of a set,
  // and the Northern Channel's own, still shown by plain shapes.
  static constexpr EnemyKind kByHand[] = {
      EnemyKind::TwinGround, EnemyKind::TwinFlyer, EnemyKind::TwinWeapon, EnemyKind::TwinGroundShot, EnemyKind::TwinFlyerShot,
      EnemyKind::TwinFlyerBigShot, EnemyKind::TwinTrail, EnemyKind::BloodDrip, EnemyKind::AcidDrop, EnemyKind::CtulhuShockwave,
      EnemyKind::DiploDrool, EnemyKind::SluiceWraith, EnemyKind::WraithHook, EnemyKind::GargoyleSpout, EnemyKind::SpoutJet,
      EnemyKind::SiltLeech, EnemyKind::Waterfall, EnemyKind::DopKnife, EnemyKind::FishheadBubble, EnemyKind::BloodSpurt,
      EnemyKind::BonePillarFire, EnemyKind::BoneArk, EnemyKind::BoneArkPiece, EnemyKind::Discus, EnemyKind::LairGate,
      EnemyKind::OlroxDrool, EnemyKind::WaterSheet, EnemyKind::ChannelBits};
  const Enemy reach = all(g).front();
  for (int k = int(EnemyKind::Zombie); k <= int(EnemyKind::BossPrize); ++k) {
    Enemy e = reach;
    e.kind = EnemyKind(k);
    e.frame = e.anim_set = 0;
    e.step = 1;
    all(g).assign(1, e);
    if (std::find(std::begin(kByHand), std::end(kByHand), e.kind) != std::end(kByHand)) continue;
    CHECK(differ() == 0, "%s without a picture shows nothing (%d)", enemy_kind_name(e.kind), differ());
  }
}

int main() {
  test_each_dies();
  test_living_wait();
  test_neighbour_waits();
  test_owl_waits();
  test_flags();
  test_axe_in_hand();
  if (g_failures) std::printf("%d failures\n", g_failures);
  else std::printf("all stopwatch tests passed\n");
  return g_failures != 0;
}
