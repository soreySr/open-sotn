// Checks of what four of the shields do beyond guarding, with made-up rooms,
// shields and numbers: the Iron Shield's lightning and moment of safety, the
// Herald Shield's hearts, the Fire Shield's colours and copies, and the light
// on him as the Alucard Shield strikes.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "requiem/framebuffer.h"
#include "requiem/game.h"
#include "requiem/game_tables.h"
#include "requiem/sfx_ids.h"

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

using Phase = ShieldState::Phase;
constexpr int LIGHT = 0x15;

static void set_table(const char* id, const std::vector<long long>& v) {
  for (GameTableBase* t : game_tables())
    if (std::string(t->id()) == id) {
      std::vector<long long> all = v;
      if (!v.empty()) all.resize(t->ints(), 0);
      CHECK(t->set(all), "%s", id);
      return;
    }
  CHECK(false, "no table %s", id);
}
// One light: white, eight frames at full.
static void light_table() {
  std::vector<long long> v(42 * 10, 0);
  const long long row[10] = {0, 0, 0, 0x15F, 256, 256, 256, 8, 49, 512};
  std::copy(row, row + 10, v.begin() + LIGHT * 10);
  set_table("hero.lights", v);
}

// He stands in a hall holding `item` up, a made-up shield of weapon file 4.
struct Guarding {
  Game g;
  Rect guard;
  explicit Guarding(int item) {
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "requiem_shields_test";
    std::filesystem::create_directories(dir);
    const std::string file = (dir / ("weapons" + std::to_string(item) + ".txt")).string();
    {
      std::ofstream f(file);
      f << "equip " << item << " 1 1 0 9 64 128 99 0 6 0 0 Test shield\nequip 214 9 0 0 9 64 128 99 0 6 0 0 Its power\n";
      f << "weapon 64 0 0 0\nwpal 64 0\nwbox 64 0 0 0 0\nwbox 64 14 -8 4 12\nwbox 64 14 12 4 12\n";
      for (int i = 0; i < 10; ++i) f << "wanim 64 " << i << " 0 4 1 " << (i == 1 ? 2 : 1) << "\n";
      f << "wanim 64 10 1 2 3 1 2 4 1\nwanim 64 11 1 2 5 2 2 6 2\nwanim 64 12 1 2 4 1 2 3 1\nwanim 64 13 1 2 6 2 2 5 2\n";
    }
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
    CHECK(g.load_weapons(file, err), "%s", err.c_str());
    for (int k = 0; k < 10; ++k) g.step(InputFrame{0});
    g.step(InputFrame{BTN_RIGHT});
    g.status_mut().equipment[slot::HAND_2] = item;
    g.status_mut().hearts = 5;
    hold(10);
    guard = g.shield().hitbox(g.player(), *g.weapons());
    CHECK(g.shield().phase == Phase::Hold && !guard.empty(), "held up");
    g.take_sound_events_with_levels();
  }
  void hold(int frames) { for (int k = 0; k < frames; ++k) g.step(InputFrame{BTN_ATTACK2}); }
  void rest(int frames) { for (int k = 0; k < frames; ++k) g.step(InputFrame{0}); }
  // Something on the shield for one frame. `box`: 1 hurts, 2 can be hit, 4 a shield stops it, 8 it breaks.
  void meet(int box, EnemyKind kind = EnemyKind::Dummy) {
    guard = g.shield().hitbox(g.player(), *g.weapons());  // (a stopped blow pushes him back)
    g.spawn_enemy(EnemyKind::Dummy, guard.x, guard.y);
    Enemy& e = const_cast<Enemy&>(g.enemies().back());
    e.kind = kind;
    e.half_w = 3; e.half_h = 6; e.hitbox_state = box; e.hp = e.max_hp = 500; e.contact_damage = box & 1 ? 8 : 0;
    e.x = fx_from_int(guard.x + guard.w / 2);
    e.y = fx_from_int(guard.y + guard.h / 2);
    e.off_y = e.off_back = 0;
    hold(1);
    for (Enemy& all : const_cast<std::vector<Enemy>&>(g.enemies())) all.gone = true;
  }
  bool heard(int id) {
    const std::vector<int> all = g.take_sound_events_with_levels();
    return std::any_of(all.begin(), all.end(), [id](int s) { return (s & 0xFFFF) == id; });
  }
  bool lit() const {
    const auto& all = g.hero_lights().shimmers;
    return std::any_of(all.begin(), all.end(), [](const auto& s) { return s.code == LIGHT; });
  }
};

static void test_iron() {
  light_table();
  set_table("weapon.iron_shield_thunder", {2, 0x23F, 3, 0x240, 2, 0x41, 0xFFFF, 0});
  // What it answers: whatever a shield stops, not a thing it only bumps into
  // (and one that only feels for the shield speaks for itself: the musket's shot).
  for (const auto& [box, answers] : {std::pair{1, true}, {3, true}, {4, false}, {6, true}, {9, true}, {2, false}}) {
    Guarding t(item::IRON_SHIELD);
    t.meet(box);
    CHECK(t.g.shield_fx().bolts.empty() && !t.g.player().invincible_timer, "nothing in the same frame (%d)", box);
    t.hold(1);
    CHECK((t.g.shield_fx().bolts.size() == 1) == answers, "box %d: %zu bolts", box, t.g.shield_fx().bolts.size());
    CHECK((t.g.player().invincible_timer == 110) == answers, "box %d: safe for %d", box, t.g.player().invincible_timer);
    CHECK(t.heard(sfx::THUNDER_A) == answers && t.lit() == answers, "box %d: thunder and light", box);
  }
  {  // How long, and what it looks like.
    Guarding t(item::IRON_SHIELD);
    t.meet(1);
    const int hearts = t.g.status().hearts, hp = t.g.status().hp;
    std::vector<int> seen;
    int safe = 0;
    for (int k = 0; k < 20; ++k) {
      t.hold(1);
      ++safe;
      FxList fx;
      t.g.shield_fx().draw(fx, "weapon04", 0x2400, t.g.player(), 0);
      if (fx.prims.empty()) break;
      CHECK(fx.prims.size() == 1 && fx.prims[0].x[0] == fx_floor(t.g.player().x) && fx.prims[0].draw.palette == 0x8194, "one, on him");
      seen.push_back(fx.prims[0].frame);
    }
    CHECK((seen == std::vector<int>{0x3F, 0x3F, 0x40, 0x40, 0x40, 0x41, 0x41}), "its poses in turn (%zu)", seen.size());
    // He can't be hurt until the time is over, and doesn't flicker meanwhile.
    for (t.hold(1); t.g.player().invincible_timer > 0 && safe < 300; t.hold(1)) {
      CHECK(t.g.player().unblinking >= t.g.player().invincible_timer, "he stays in view");
      ++safe;
    }
    CHECK(safe == 110, "safe for %d frames", safe);
    CHECK(t.g.status().hearts == hearts && t.g.status().hp == hp, "no hearts, no hurt");
  }
  {  // The bolt goes with the shield.
    Guarding t(item::IRON_SHIELD);
    t.meet(1);
    t.hold(1);
    CHECK(!t.g.shield_fx().bolts.empty(), "a bolt");
    t.rest(5);
    CHECK(t.g.shield().phase == Phase::Off && t.g.shield_fx().bolts.empty(), "put away, it is gone");
  }
  // A musket's shot finds the shield for itself: turned away, not broken.
  set_table("bone_musket.flash", {8, 1, 8, 2, 8, 3, 0, 0, 0, 0});
  for (const int item : {item::IRON_SHIELD, item::HERALD_SHIELD}) {
    Guarding t(item);
    const int hp = t.g.status().hp;
    t.g.spawn_enemy(EnemyKind::MusketShot, t.guard.x + 90, t.guard.y + t.guard.h / 2 + 8);
    Enemy& e = const_cast<Enemy&>(t.g.enemies().back());
    e.kind = EnemyKind::MusketShot;
    e.y = fx_from_int(t.guard.y + t.guard.h / 2 + 8);
    e.flip = false;
    e.contact_damage = 8;
    e.step = 0;
    t.hold(4);
    CHECK(t.g.status().hp == hp && t.g.status().hearts == 5, "it does not reach him");
    CHECK((t.g.player().invincible_timer > 0) == (item == item::IRON_SHIELD), "the lightning answers it (%d)", item);
  }
  set_table("bone_musket.flash", {});
  {  // Drawn, also with no pictures at all.
    Guarding t(item::IRON_SHIELD);
    t.meet(1);
    t.hold(1);
    auto bright = [&] {
      Framebuffer fb(256, 240);
      t.g.render(fb);
      int n = 0;
      for (int y = 0; y < 240; ++y)
        for (int x = 0; x < 256; ++x) n += (fb.get(x, y) & 0xFFFFFF) == 0xC8C8C8;
      return n;
    };
    const int with = bright();
    t.hold(12);
    const int without = bright();
    CHECK(with >= without + 24 * 48 / 2, "a plain shape on him (%d, then %d)", with, without);
  }
  {  // Another shield does none of it.
    Guarding t(5);
    t.meet(1);
    t.hold(1);
    CHECK(t.g.blocks() == 1 && t.g.shield_fx().bolts.empty() && !t.g.player().invincible_timer && !t.lit(), "an ordinary shield");
  }
  set_table("weapon.iron_shield_thunder", {});
}

static void test_herald() {
  for (const auto& [box, gives] : {std::pair{1, false}, {3, false}, {7, false}, {9, true}, {0xF, true}}) {
    Guarding t(item::HERALD_SHIELD);
    t.meet(box);
    t.hold(1);
    CHECK((t.g.status().hearts == 6) == gives, "box %d: %d hearts", box, t.g.status().hearts);
    CHECK(!t.g.player().invincible_timer && t.g.shield_fx().bolts.empty(), "nothing else");
  }
  {
    Guarding t(item::HERALD_SHIELD);
    t.meet(3, EnemyKind::Fireball);
    t.hold(1);
    CHECK(t.g.status().hearts == 6, "a fireball too");
  }
  {  // One at a time: the second waits until 32 frames after the first.
    Guarding t(item::HERALD_SHIELD);
    t.meet(9);
    t.hold(1);
    CHECK(t.g.status().hearts == 6, "the first");
    t.hold(3);
    t.meet(9);
    int waited = 4;
    while (t.g.status().hearts == 6 && waited < 100) { t.hold(1); ++waited; }
    CHECK(t.g.status().hearts == 7 && waited == 32, "the next %d frames on", waited);
    t.hold(100);
    CHECK(t.g.status().hearts == 7, "and no more");
  }
  {  // Put away and raised again, it starts afresh.
    Guarding t(item::HERALD_SHIELD);
    t.meet(9);
    t.hold(1);
    t.meet(9);
    t.rest(8);
    t.hold(10);
    CHECK(t.g.status().hearts == 6 && !t.g.shield().heart_wait, "what was owed is forgotten");
    t.meet(9);
    t.hold(1);
    CHECK(t.g.status().hearts == 7, "and it gives at once");
  }
  {  // Never past his most.
    Guarding t(item::HERALD_SHIELD);
    t.g.status_mut().hearts = t.g.status().hearts_max;
    t.meet(9);
    t.hold(1);
    CHECK(t.g.status().hearts == t.g.status().hearts_max, "full stays full");
  }
}

static void test_fire() {
  set_table("weapon.dragon_shield", {1, 2, 3, 4, 5});
  set_table("weapon.dragon_glow", {6, 7, 8, 9, 10});
  for (uint32_t k = 0; k < 40; ++k)
    CHECK(fire_shield_colour(k) == int(k / 2 % 5) + 1, "colour at %u: %d", k, fire_shield_colour(k));
  CHECK(ShieldFx::copy_light(0) == 128 && ShieldFx::copy_light(1) == 121 && ShieldFx::copy_light(19) == 2, "a copy dims");
  Guarding t(item::FIRE_SHIELD);
  const int start = fx_floor(t.g.player().x);
  t.hold(20);
  const auto& copies = t.g.shield_fx().copies;
  CHECK(copies.size() == 4, "four at a time (%zu)", copies.size());
  std::vector<int> ages;
  for (const auto& c : copies) {
    ages.push_back(c.age);
    CHECK(c.x == start && c.frame == t.g.shield().frame && !c.left, "where the shield was");
  }
  std::sort(ages.begin(), ages.end());
  for (size_t i = 1; i < ages.size(); ++i) CHECK(ages[i] == ages[i - 1] + 5, "five frames apart");
  FxList fx;
  t.g.shield_fx().draw(fx, "weapon04", 0x2400, t.g.player(), 4);
  CHECK(fx.prims.size() == 4 && fx.prims[0].draw.palette == 0x2400 + 8 && fx.prims[0].draw.mask_r && !fx.prims[0].draw.mask_g,
        "the copies' own colours, the red kept");
  // They stay where they were left as he walks.
  for (int k = 0; k < 10; ++k) t.g.step(InputFrame{uint16_t(BTN_ATTACK2 | BTN_RIGHT)});
  const int now = fx_floor(t.g.player().x);
  CHECK(now > start && copies.front().x < now, "left behind (%d, he is at %d)", copies.front().x, now);
  t.rest(8);
  CHECK(copies.empty(), "gone with the shield");
  Guarding plain(5);
  plain.hold(20);
  CHECK(plain.g.shield_fx().copies.empty(), "an ordinary shield leaves none");
  // Knocked away it leaves no more.
  Guarding hit(item::FIRE_SHIELD);
  hit.hold(20);
  hit.g.spawn_enemy(EnemyKind::Dummy, fx_floor(hit.g.player().x), hit.guard.y);
  Enemy& e = const_cast<Enemy&>(hit.g.enemies().back());
  e.half_w = e.half_h = 24; e.hitbox_state = 1; e.contact_damage = 8;
  e.x = hit.g.player().x;
  e.y = hit.g.player().y;
  hit.hold(1);
  e.gone = true;
  CHECK(hit.g.shield().flying(), "knocked away");
  hit.hold(21);
  CHECK(hit.g.shield().flying() && hit.g.shield_fx().copies.empty(), "no copies of it in the air");
  set_table("weapon.dragon_shield", {});
  set_table("weapon.dragon_glow", {});
}

static void test_alucard() {
  light_table();
  for (const bool power : {false, true}) {
    Guarding t(item::ALUCARD_SHIELD);
    t.g.status_mut().hp = 20;
    t.g.status_mut().mp = 50;
    t.g.status_mut().shield_power = power ? 500 : 0;
    t.meet(2);
    CHECK(t.lit() == power, "the light only with its power on");
    CHECK((t.g.status().hp == 28) == power && (t.g.status().hearts == 6) == power, "as it was: health and a heart");
    CHECK((t.g.player().invincible_timer > 90) == power && t.g.player().unblinking >= t.g.player().invincible_timer, "safe, in view");
  }
}

// An enemy met with a shield is not hurt by it and doesn't act so: its touch is
// stopped with the clang, and nothing else happens to it, whatever the shield.
static void test_enemies_unhurt() {
  struct Case { EnemyKind kind; int box, damage; bool clangs; };
  for (const int item : {5, item::IRON_SHIELD, item::HERALD_SHIELD, item::FIRE_SHIELD, item::ALUCARD_SHIELD})
    for (const Case& k : {Case{EnemyKind::Dummy, 3, 8, true}, {EnemyKind::Dummy, 7, 8, true}, {EnemyKind::Dummy, 19, 8, true},
                          {EnemyKind::Dummy, 2, 0, false}, {EnemyKind::Walker, 3, 8, true}, {EnemyKind::Walker, 3, 0, false}}) {
      Guarding t(item);
      t.g.spawn_enemy(k.kind, t.guard.x, t.guard.y);
      const size_t who = t.g.enemies().size() - 1;
      const int hp = t.g.status().hp;
      const uint32_t before = t.g.hits_landed();
      bool clang = false, cry = false;
      for (int f = 0; f < 60; ++f) {
        t.guard = t.g.shield().hitbox(t.g.player(), *t.g.weapons());
        Enemy& e = const_cast<Enemy&>(t.g.enemies()[who]);
        if (!f) { e.hp = e.max_hp = 1; e.flags |= eflag::BLOOD; }
        e.half_w = 3; e.half_h = 6; e.off_y = e.off_back = 0;
        e.hitbox_state = k.box; e.contact_damage = k.damage;
        e.x = fx_from_int(t.guard.x + t.guard.w - 1);
        e.y = fx_from_int(t.guard.y + t.guard.h / 2);
        t.hold(1);
        const Enemy& now = t.g.enemies()[who];
        CHECK(now.hp == 1 && !now.defeated && !now.gone, "it lives (shield %d, box %d, frame %d)", item, k.box, f);
        CHECK(!now.flash && !now.stun && !now.stagger && !now.hits && !(now.hit_flags & 0x1F), "it doesn't act hurt (shield %d, box %d, frame %d)", item, k.box, f);
        for (int s : t.g.take_sound_events_with_levels()) {
          clang |= (s & 0xFFFF) == sfx::METAL_CLANG_E;
          cry |= (s & 0xFFFF) == sfx::WEAPON_HIT_A || (s & 0xFFFF) == sfx::WEAPON_STAB_B;
        }
        if (now.defeated || now.gone) break;
      }
      CHECK(t.g.hits_landed() == before && !cry, "no hit counted or heard (shield %d, box %d)", item, k.box);
      CHECK(clang == k.clangs && (t.g.blocks() > 0) == k.clangs, "the clang alone, when it meant to touch him (shield %d, box %d)", item, k.box);
      CHECK(t.g.status().hp == hp, "and he isn't hurt");
    }
  // What it lets fly still goes to pieces on the shield.
  for (EnemyKind shot : {EnemyKind::Fireball, EnemyKind::SkeletonBone, EnemyKind::KnightAxe, EnemyKind::HarpyFlame}) {
    Guarding t(5);
    t.g.spawn_enemy(EnemyKind::Dummy, t.guard.x, t.guard.y);
    Enemy& e = const_cast<Enemy&>(t.g.enemies().back());
    e.kind = shot;
    e.half_w = 3; e.half_h = 6; e.hitbox_state = 3; e.hp = e.max_hp = 1; e.contact_damage = 8; e.stun = 2;
    e.step = 1;
    e.x = fx_from_int(t.guard.x + t.guard.w / 2);
    e.y = fx_from_int(t.guard.y + t.guard.h / 2);
    t.hold(1);
    CHECK(t.g.enemies().empty() || t.g.enemies()[0].defeated || t.g.enemies()[0].gone, "a shot is broken (%s)", enemy_kind_name(shot));
  }
  for (EnemyKind k : {EnemyKind::AxeKnight, EnemyKind::Ghost, EnemyKind::GiantPart, EnemyKind::Richter, EnemyKind::Hippogryph,
                      EnemyKind::ScyllaWolf, EnemyKind::Container, EnemyKind::Doppelganger})
    CHECK(!breaks_on_shield(k), "%s is no shot", enemy_kind_name(k));
}

// None of the pictures is in the state: the same with the disc's numbers and without.
static void test_pictures_apart() {
  for (int item : {item::IRON_SHIELD, item::HERALD_SHIELD, item::FIRE_SHIELD}) {
    std::vector<uint64_t> first;
    for (const bool disc : {false, true}) {
      if (disc) {
        light_table();
        set_table("weapon.iron_shield_thunder", {9, 0x3F, 0xFFFF, 0});
        set_table("weapon.dragon_shield", {1, 2, 3, 4, 5});
      } else {
        for (const char* id : {"hero.lights", "weapon.iron_shield_thunder", "weapon.dragon_shield", "weapon.dragon_glow"}) set_table(id, {});
      }
      Guarding t(item);
      std::vector<uint64_t> seen;
      for (int k = 0; k < 60; ++k) {
        if (k % 20 == 3) t.meet(9);
        else t.hold(1);
        Framebuffer fb(256, 240);
        if (disc) t.g.render(fb);
        seen.push_back(t.g.state_hash());
      }
      if (disc) CHECK(seen == first, "item %d: the state differs", item);
      else first = seen;
    }
  }
}

int main() {
  test_iron();
  test_herald();
  test_fire();
  test_alucard();
  test_enemies_unhurt();
  test_pictures_apart();
  if (g_failures) std::printf("%d failures\n", g_failures);
  else std::printf("all shield tests passed\n");
  return g_failures != 0;
}
