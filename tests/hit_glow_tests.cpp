// Checks of what is heard and seen on Alucard as he is struck and as he does
// something of his own, with made-up tables: the sounds of fire, lightning,
// ice and blades, his MP coming back full, the backdash, the bat's sonar, the
// lights of his moves and spells, the rising heart, his white shape as time
// stops; his double struck, turned to stone and beaten; and none of it left on
// him in the ending.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "requiem/doppelganger.h"
#include "requiem/ending.h"
#include "requiem/enemy.h"
#include "requiem/framebuffer.h"
#include "requiem/game.h"
#include "requiem/game_tables.h"
#include "requiem/hand_shots.h"
#include "requiem/hero_effects.h"
#include "requiem/hero_lights.h"
#include "requiem/sfx_ids.h"
#include "requiem/status.h"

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

static GameTableBase* table(const char* id) {
  for (GameTableBase* t : game_tables())
    if (std::string(t->id()) == id) return t;
  std::printf("no table %s\n", id);
  std::exit(1);
}

// Lights that last as the real ones do, and makers for lightning (two
// strokes, 3 frames apart) and ice.
static void tables(bool on) {
  const auto set = [on](const char* id, const std::vector<long long>& v) { CHECK(table(id)->set(on ? v : std::vector<long long>{}), "%s", id); };
  constexpr size_t kLook = 10, kStays = 7;
  std::vector<long long> lights(table("hero.lights")->ints());
  for (size_t row = 0; row < lights.size() / kLook; ++row) {
    const long long look[kLook] = {0, 2, 4, 0x15F, 2, 2, 2, 16, 0x35, 0x100};
    std::copy(look, look + kLook, lights.begin() + long(row * kLook));
  }
  const auto stays = [&](int code, long long how) { lights[size_t(code & 0x3F) * kLook + kStays] = how; };
  stays(hero_light::FROM_MIST, 0x7008);
  stays(hero_light::DROWNING, 0x7004);
  stays(hero_light::AGUNEA, 0x7003);
  stays(hero_light::SMASHING, 0x7009);
  stays(hero_light::CURSE, 0x7000);
  set("hero.lights", lights);
  set("hero.outlines", std::vector<long long>(table("hero.outlines")->ints(), 100));
  std::vector<long long> makers(table("hero.effect_makers")->ints());
  const auto maker_row = [&](int row, std::vector<long long> v) { std::copy(v.begin(), v.end(), makers.begin() + row * 6); };
  maker_row(maker::LIGHTNING, {30, 2, 1, 3, 0x10, 0});
  maker_row(maker::ICE, {33, 1, 1, 0, 0x10, 0});
  set("hero.effect_makers", makers);
  set("hero.smoke_size", std::vector<long long>(table("hero.smoke_size")->ints(), 0x40));
}

static Room hall(int wide = 30, int high = 14, int at = 8) {
  std::string text = "name t\n---\n";
  for (int y = 0; y < high; ++y) {
    std::string row(size_t(wide), y < high - 2 ? '.' : '#');
    row.front() = row.back() = '#';
    if (y == high - 3) row[size_t(at)] = 'P';
    text += row + "\n";
  }
  Room r;
  std::string err;
  CHECK(parse_room_text(text, r, err), "%s", err.c_str());
  return r;
}

// A game with everything that sounded in it, in order.
struct Play {
  Game g;
  std::vector<int> heard;
  std::vector<uint64_t> hashes;
  Play() {
    g.set_room(hall());
    run(10);
    Status& s = g.mutable_status();
    s.hp = s.hp_max = 500;
    heard.clear();
    hashes.clear();
  }
  void run(int frames, uint16_t held = 0) {
    for (int k = 0; k < frames; ++k) {
      g.step(InputFrame{held});
      for (int id : g.take_sound_events()) heard.push_back(id);
      hashes.push_back(g.state_hash());
    }
  }
  // Something of this element touches him.
  void strike(int element, int damage = 20) {
    const Player& p = g.player();
    g.spawn_enemy(EnemyKind::Dummy, fx_floor(p.x) + 4, fx_floor(p.y) + 20);
    Enemy& e = const_cast<Enemy&>(g.enemies().back());
    e.contact_damage = damage;
    e.element = element;
    e.hitbox_state = 1;
    run(1);
    g.clear_enemies();
  }
  int times(int id) const { return int(std::count(heard.begin(), heard.end(), id)); }
  bool lit(int code) const {
    const auto& all = g.hero_lights().shimmers;
    return std::any_of(all.begin(), all.end(), [&](const HeroLights::Shimmer& s) { return s.code == code; });
  }
  int level(int code) const {
    for (const HeroLights::Shimmer& s : g.hero_lights().shimmers)
      if (s.code == code) return s.level;
    return 0;
  }
  int ringed(int look) const {
    const auto& all = g.hero_lights().outlines;
    return int(std::count_if(all.begin(), all.end(), [&](const HeroLights::Outline& o) { return o.look == look; }));
  }
};

// Plays the same twice, with the tables and without: nothing in play may differ.
static void both(const char* what, const std::function<void(Play&, bool on)>& play) {
  std::vector<uint64_t> hashes[2];
  for (const bool on : {true, false}) {
    tables(on);
    Play p;
    play(p, on);
    hashes[on] = p.hashes;
  }
  CHECK(!hashes[0].empty() && hashes[0] == hashes[1], "%s: only pictures and sounds", what);
  tables(false);
}

// ---- struck ----

static void test_blows() {
  struct Case { const char* what; int element, fire, crackle, ice, breaks, stab; };
  for (const Case& c : {Case{"a plain blow", 0, 0, 0, 0, 0, 0},
                        Case{"fire", ELEMENT_FIRE, 1, 0, 0, 0, 0},
                        Case{"lightning", ELEMENT_THUNDER, 0, 2, 0, 0, 0},
                        Case{"ice", ELEMENT_ICE, 0, 0, 1, 1, 0},
                        Case{"a blade", ELEMENT_CUT, 0, 0, 0, 0, 1},
                        Case{"a blade on fire: the fire", ELEMENT_CUT | ELEMENT_FIRE, 1, 0, 0, 0, 0},
                        Case{"a holy blade", ELEMENT_CUT | ELEMENT_HOLY, 0, 0, 0, 0, 1},
                        Case{"a cursed blade", ELEMENT_CUT | ELEMENT_CURSE, 0, 0, 0, 0, 0}})
    both(c.what, [&c](Play& p, bool on) {
      p.strike(c.element);
      p.run(120);
      CHECK(p.times(sfx::FM_EXPLODE_SWISHES) == c.fire, "%s: fire %d", c.what, p.times(sfx::FM_EXPLODE_SWISHES));
      CHECK(p.times(sfx::WEAPON_STAB_B) == c.stab, "%s: stab %d", c.what, p.times(sfx::WEAPON_STAB_B));
      if (!on) return;  // (the lightning and the ice come with their pictures)
      CHECK(p.times(sfx::THUNDER_B) == c.crackle, "%s: thunder %d", c.what, p.times(sfx::THUNDER_B));
      CHECK(p.times(sfx::MAGIC_SWITCH) == c.crackle + c.ice, "%s: crackle %d", c.what, p.times(sfx::MAGIC_SWITCH));
      CHECK(p.times(sfx::GLASS_BREAK_B) == c.breaks, "%s: ice breaks %d", c.what, p.times(sfx::GLASS_BREAK_B));
      if (c.breaks) {
        const auto at = [&p](int id) { return std::find(p.heard.begin(), p.heard.end(), id) - p.heard.begin(); };
        CHECK(at(sfx::MAGIC_SWITCH) < at(sfx::GLASS_BREAK_B), "it closes on him, then breaks");
      }
    });
  // Killed by fire: no burst of its own. In the armor: his yell alone.
  both("killed", [](Play& p, bool) {
    p.g.mutable_status().hp = 1;
    p.strike(ELEMENT_FIRE, 100);
    p.run(30);
    CHECK(p.times(sfx::VO_ALU_DEATH) == 1 && !p.times(sfx::FM_EXPLODE_SWISHES), "his cry alone");
  });
  both("armored", [](Play& p, bool) {
    p.g.mutable_status().equipment[slot::BODY] = item::AXE_LORD_ARMOR;
    p.run(2);
    p.strike(ELEMENT_THUNDER);
    p.run(60);
    CHECK(p.g.player().armored() && p.times(sfx::VO_ALU_YELL) == 1, "knocked over");
    CHECK(!p.times(sfx::THUNDER_B) && !p.times(sfx::MAGIC_SWITCH), "no lightning on the armor");
  });
}

// ---- his own signals ----

static void test_magic() {
  both("MP", [](Play& p, bool on) {
    Status& s = p.g.mutable_status();
    s.mp = s.mp_max = 20;
    p.run(5);
    CHECK(!p.times(sfx::UI_MP_FULL), "full from the start: nothing");
    s.mp = 19;
    p.run(64);
    CHECK(s.mp == 20 && p.times(sfx::UI_MP_FULL) <= 1, "it comes back");
    p.run(1);
    CHECK(p.times(sfx::UI_MP_FULL) == 1 && p.ringed(hero_outline::MAGIC_FULL) == on, "a ring and a chime");
    p.run(80);
    CHECK(p.times(sfx::UI_MP_FULL) == 1 && !p.ringed(hero_outline::MAGIC_FULL), "once");
    // Not while he is struck: as soon as he is himself.
    s.mp = 5;
    p.run(1);
    p.strike(0);
    p.run(1);
    s.mp = 20;
    p.run(2);
    CHECK(p.g.player().state == PlayerState::Hit && p.times(sfx::UI_MP_FULL) == 1, "it waits");
    p.run(90);
    CHECK(p.times(sfx::UI_MP_FULL) == 2, "and comes");
  });
}

static void test_backdash() {
  both("backdash", [](Play& p, bool) {
    p.run(1, BTN_BACKDASH);
    CHECK(p.g.player().sub == sub::BACKDASH && p.times(sfx::SCRAPE_C) == 1, "it scrapes");
    p.run(20);
    CHECK(p.times(sfx::SCRAPE_C) == 1, "once");
  });
}

static const uint16_t kSmash[] = {BTN_UP, BTN_LEFT | BTN_UP, BTN_LEFT, BTN_LEFT | BTN_DOWN, BTN_DOWN, BTN_DOWN | BTN_RIGHT, BTN_RIGHT};

static void become_bat(Play& p) {
  Relics& r = p.g.mutable_relics();
  r.soul_of_bat = r.echo_of_bat = r.fire_of_bat = r.wing_smash = true;
  Status& s = p.g.mutable_status();
  s.mp = s.mp_max = 900;
  p.run(1, BTN_RIGHT);
  p.run(1, BTN_BAT);
  p.run(60);
  CHECK(p.g.player().state == PlayerState::Bat && p.g.player().sub == sub::BAT_HOVER, "a bat");
}
static void smash(Play& p) {
  for (uint16_t dir : kSmash) p.run(1, uint16_t(dir | BTN_JUMP));
  p.run(1);
  CHECK(p.g.player().sub == sub::BAT_SMASH, "a wing smash (%d)", p.g.player().sub);
}

static void test_bat() {
  both("bat", [](Play& p, bool on) {
    become_bat(p);
    p.run(1, BTN_BACKDASH);
    CHECK(p.times(sfx::BAT_ECHO_B) == 1, "the sonar is heard");
    p.run(80);
    CHECK(p.times(sfx::BAT_ECHO_B) == 1, "once");
    p.run(1, BTN_ATTACK);
    CHECK(p.lit(hero_light::BAT_FIRE) == on, "lit as he spits fire");
    p.run(120);
    CHECK(!p.lit(hero_light::BAT_FIRE), "and over");
    smash(p);
    CHECK(p.lit(hero_light::SMASHING) == on, "lit as he charges");
    int most = 0;
    for (int k = 0; k < 30; ++k) { p.run(1); most = std::max(most, p.level(hero_light::SMASHING)); }
    CHECK(p.g.player().sub == sub::BAT_SMASH && most == (on ? 0x100 : 0), "to its brightest (%d)", most);
    p.run(80);
    CHECK(!p.lit(hero_light::SMASHING), "and over");
  });
  both("back from a smash", [](Play& p, bool on) {
    become_bat(p);
    smash(p);
    p.run(20);
    CHECK(p.lit(hero_light::SMASHING) == on, "lit");
    p.run(1, BTN_BAT);
    for (int k = 0; k < 60 && p.g.player().state == PlayerState::Bat; ++k) p.run(1, k % 2 ? BTN_BAT : 0);
    CHECK(p.g.player().state == PlayerState::UnmorphBat, "turning back");
    p.run(1);
    CHECK(!p.lit(hero_light::SMASHING), "and its light is gone");
  });
}

static void test_mist() {
  both("mist", [](Play& p, bool on) {
    p.g.mutable_relics().form_of_mist = true;
    Status& s = p.g.mutable_status();
    s.mp = s.mp_max = 900;
    p.run(1, BTN_MIST);
    int at = -1, brightest = 0, lit = 0;
    for (int k = 0; k < 500 && (at < 0 || k < at + 60); ++k) {
      const PlayerState was = p.g.player().state;
      p.run(1);
      const PlayerState now = p.g.player().state;
      if (was == PlayerState::UnmorphMist && now != was) at = k;
      CHECK(at >= 0 || !p.lit(hero_light::FROM_MIST), "not yet");
      brightest = std::max(brightest, p.level(hero_light::FROM_MIST));
      lit += p.lit(hero_light::FROM_MIST);
    }
    CHECK(at > 0, "himself again");
    // Up in four frames, down in 26.
    if (on) CHECK(brightest == 0x100 && lit >= 28 && lit <= 32, "a quick light (%d, %d frames)", brightest, lit);
  });
}

// ---- lights by themselves: what the disc's weapons and water would bring ----

static void test_causes() {
  tables(true);
  Player p;
  p.state = PlayerState::Stand;
  HeroLights l;
  const auto frames = [&](int n, const HeroLights::Causes& why) { for (int k = 0; k < n; ++k) l.update(p, why); };
  HeroLights::Causes none, thrown, wet;
  thrown.agunea = wet.in_water = true;
  for (const auto& [code, why] : {std::pair{hero_light::AGUNEA, thrown}, {hero_light::DROWNING, wet}}) {
    l.clear();
    l.shimmer(code);
    frames(300, why);
    CHECK(l.shimmers.size() == 1 && l.shimmers[0].level == 0x100, "as long as its cause (%x)", code);
    frames(10, none);
    CHECK(l.shimmers.size() == 1 && l.shimmers[0].level < 0x100, "then it fades");
    frames(30, none);
    CHECK(l.shimmers.empty(), "and is gone");
  }
  // A sword's dash: one ring that grows as he goes, one that closes as he is back.
  p.state = PlayerState::SwordWarp;
  frames(1, none);
  CHECK(l.outlines.size() == 1 && l.outlines[0].look == hero_outline::DASH_OUT && l.outlines[0].scale == 0x100, "off");
  frames(60, none);
  p.sub = 1;
  frames(1, none);
  CHECK(l.outlines.size() == 1 && l.outlines[0].look == hero_outline::DASH_BACK && l.outlines[0].scale == 0x160, "back");
  p.sub = 2;
  frames(1, none);
  CHECK(l.outlines.size() == 1, "once");
  // And it is drawn, though he isn't.
  {
    Game g;
    g.set_room(hall());
    g.mutable_status().mp = g.mutable_status().mp_max;
    for (int k = 0; k < 10; ++k) g.step(InputFrame{});
    std::vector<uint32_t> pictures[2];
    for (const bool on : {true, false}) {
      tables(on);
      Game h;
      h.set_room(hall());
      for (int k = 0; k < 10; ++k) h.step(InputFrame{});
      h.mutable_player().state = PlayerState::SwordWarp;
      h.mutable_player().sub = 0;
      h.step(InputFrame{});
      Framebuffer fb(ORIGINAL_SCREEN_W, SCREEN_H);
      h.render(fb);
      for (int y = 0; y < fb.height(); ++y)
        for (int x = 0; x < fb.width(); ++x) pictures[on].push_back(fb.get(x, y));
    }
    CHECK(pictures[0] != pictures[1], "the ring is drawn round nobody");
  }
  tables(false);
}

static void test_spells() {
  tables(true);
  SubweaponTable t;
  t.loaded = t.spells_loaded = true;
  Room room = hall();
  Player p;
  p.x = fx_from_int(128);
  p.y = fx_from_int(150);
  HandShots shots;
  HandContext c;
  int summoned = -1;
  const auto fresh = [&] {
    c = HandContext{};
    c.room = &room;
    c.player = &p;
    c.random = [] { return 7; };
    c.item_stats = [](int, int) { return HitStats{}; };
    c.sub_stats = c.spell_stats = [](int) { return HitStats{}; };
    c.pay_hearts = [](int) { return true; };
  };
  fresh();
  shots.cast(spell::SUMMON_SPIRIT, c);
  for (int k = 0; k < 40 && summoned < 0; ++k) {
    fresh();
    shots.update(c);
    if (c.shimmers == std::vector<int>{hero_light::SPIRIT}) summoned = k;
    CHECK(c.shimmers.empty() || summoned >= 0, "that light");
  }
  CHECK(summoned >= 19 && summoned <= 23, "lit as the spirit comes out (%d)", summoned);
  // The Agunea: a light as it is thrown, a ring with every stroke.
  shots.clear();
  fresh();
  CHECK(shots.throw_sub(subweapon::AGUNEA, c) && c.shimmers == std::vector<int>{hero_light::AGUNEA}, "lit as he throws it");
  int rings = 0, strokes = 0;
  for (int k = 0; k < 50; ++k) {
    fresh();
    c.held = BTN_UP | BTN_ATTACK;
    c.targets.push_back({3, 180, 150});
    for (HandShot& s : shots.shots)
      if (s.kind == ShotKind::Agunea && s.step == 0) { s.hit = 1; s.target = 3; }
    shots.update(c);
    rings += int(std::count(c.outlines.begin(), c.outlines.end(), int(hero_outline::AGUNEA_STRIKES)));
    for (const HandSound& s : c.sounds) strokes += s.id == sfx::THUNDER_B;
  }
  CHECK(rings == strokes && rings >= 4, "%d rings, %d strokes", rings, strokes);
  tables(false);
}

static void test_level_up() {
  both("level", [](Play& p, bool on) {
    ++p.g.mutable_status().pending_hp_up;
    p.run(1);
    CHECK(p.times(sfx::LEVEL_UP) == 1, "the fanfare");
    p.run(30);
    CHECK(p.lit(hero_light::LEVEL_UP) == on, "and the light");
    p.run(150);
    CHECK(!p.lit(hero_light::LEVEL_UP), "which ends");
  });
  // With the text on show the game waits, and the light doesn't.
  Announcement a;
  a.start(Announcement::LEVEL_UP, 100, 100, HudLayout{});
  int opened = 0, at = 0;
  for (int k = 1; k < 400 && !a.done; ++k) {
    a.update();
    if (a.opens) { ++opened; at = k; }
  }
  CHECK(opened == 1 && at == 33 + 32, "it opens once, at %d", at);
}

// ---- a heart rises, time stops ----

static void test_heart() {
  both("heart", [](Play& p, bool) {
    Status& s = p.g.mutable_status();
    s.equipment[slot::CLOAK] = item::BLOOD_CLOAK;
    s.hearts = 0;
    s.hearts_max = 50;
    p.strike(0, 10);
    CHECK(s.hearts > 0 && p.g.hero_effects().hearts.size() == 1 && p.times(sfx::HEART_PICKUP) == 1, "%d hearts from the cloak", s.hearts);
    const fx x = p.g.hero_effects().hearts[0].x, y = p.g.hero_effects().hearts[0].y;
    p.run(60);
    CHECK(p.g.hero_effects().hearts.size() == 1, "on its way");
    const HeroEffects::Heart h = p.g.hero_effects().hearts[0];
    CHECK(y - h.y == FX(30) && std::abs(h.x - x) < FX(16) && h.x != x, "up half a pixel a frame, swaying (%d, %d)", fx_floor(y - h.y), fx_floor(h.x - x));
    p.run(80);
    CHECK(p.g.hero_effects().hearts.empty(), "and gone");
    s.hearts = s.hearts_max;
    p.strike(0, 10);
    p.run(1);
    CHECK(p.g.hero_effects().hearts.empty() && p.times(sfx::HEART_PICKUP) == 1, "none when he has all he can carry");
  });
}

static void test_time() {
  tables(false);
  std::vector<uint32_t> pictures[2];
  SubweaponTable t;
  t.defs[subweapon::STOPWATCH] = {0, 20, 0x1000, 1, 50, 4, 184, 71, 1, 0};
  t.loaded = true;
  Play p;
  p.g.set_subweapon_table(t);
  p.g.mutable_status().hearts = 30;
  p.g.mutable_status().hearts_max = 50;
  p.g.mutable_status().subweapon = subweapon::STOPWATCH;
  p.run(1, BTN_UP | BTN_ATTACK);
  p.run(1);
  const auto& prints = p.g.hero_effects().imprints;
  CHECK(p.g.subweapons().time_stop > 0 && prints.size() == 1, "a white shape of him");
  if (prints.empty()) return;
  const fx x = prints[0].x;
  CHECK(x == p.g.player().x, "where he stands");
  p.run(40);
  p.run(40, BTN_RIGHT);
  CHECK(prints.size() == 1 && prints[0].x == x && p.g.player().x > x + FX(20), "left behind");
  CHECK(prints[0].light < 0x80 - 70, "wearing off (%d)", prints[0].light);
  p.run(60);
  CHECK(prints.empty() && p.g.subweapons().time_stop > 0, "gone before time runs again");
  // It is drawn, behind him.
  Room r = hall();
  for (const bool on : {true, false}) {
    HeroEffects fx;
    Player who;
    who.x = fx_from_int(100);
    who.y = fx_from_int(100);
    if (on) fx.stop_time(who);
    CHECK(fx.any() == on, "there");
    if (on) { fx.run_time(); CHECK(!fx.any(), "gone as time runs again"); }
    who.anim.set(Anim::BatFly);
    fx.stop_time(who);
    CHECK(!fx.any(), "none of a bat");
  }
}

// ---- his double ----

struct Fight {
  Room room = hall(32, 14, 8);
  DopFight f;
  Enemy e;
  std::vector<Enemy> spawned;
  std::vector<int> heard, now;
  bool shake = false, shook = false;
  uint32_t clock = 0;
  Fight() {
    f.start(256, 100, 512);
    f.body.x = fx_from_int(256);
    f.body.y = fx_from_int(100);
    e.kind = EnemyKind::Doppelganger;
    e.hp = e.max_hp = 150;
    run(100);
    CHECK(f.body.contact.ground, "he stands");
    heard.clear();
  }
  void run(int frames) {
    for (int k = 0; k < frames; ++k) {
      EnemyContext c;
      c.room = &room;
      c.player_x = 60;
      c.player_y = fx_floor(f.body.y);
      c.timer = clock++;
      c.random = [] { return 0; };
      c.spawned = &spawned;
      now.clear();
      c.sounds = &now;
      c.dop = &f;
      shake = false;
      c.shake = &shake;
      update_dop_entity(e, c);
      e.hit_flags = 0;
      shook |= shake;
      heard.insert(heard.end(), now.begin(), now.end());
    }
  }
  void strike(int element, int damage) {
    e.hp = std::max(0, e.hp - damage);
    e.struck_element = element;
    e.hit_flags = 1;
    e.defeated = e.hp == 0;
    run(1);
  }
  int times(int id) const { return int(std::count(heard.begin(), heard.end(), id)); }
};

static void test_double_struck() {
  tables(true);
  struct Case { const char* what; int element, tint, fire, thunder, crackle; };
  for (const Case& c : {Case{"a plain blow", 0x20, 0x166, 0, 0, 0}, Case{"a blade", ELEMENT_CUT, 0x166, 0, 0, 0},
                        Case{"fire", ELEMENT_FIRE, 0x160, 1, 0, 0}, Case{"lightning", ELEMENT_THUNDER, 0x202, 0, 2, 2},
                        Case{"ice", ELEMENT_ICE, 0x169, 0, 0, 1}, Case{"holy", ELEMENT_HOLY, 0x164, 0, 0, 0},
                        Case{"a curse", ELEMENT_CURSE, 0x165, 0, 0, 0}}) {
    Fight d;
    d.strike(c.element, 12);
    CHECK(d.f.body.state == PlayerState::Hit && d.times(sfx::VO_DOP_PAIN_D) == 1, "%s: he cries out", c.what);
    CHECK(d.f.tint == c.tint, "%s: colours %x", c.what, d.f.tint);
    CHECK(d.times(sfx::FM_EXPLODE_SWISHES) == c.fire, "%s: fire", c.what);
    d.run(60);
    CHECK(d.times(sfx::THUNDER_B) == c.thunder && d.times(sfx::MAGIC_SWITCH) == c.crackle, "%s: %d and %d", c.what, d.times(sfx::THUNDER_B), d.times(sfx::MAGIC_SWITCH));
    CHECK(!d.times(sfx::GLASS_BREAK_B) && !d.times(sfx::WEAPON_STAB_B), "%s: these are Alucard's", c.what);
    CHECK((d.f.cursed > 0) == (c.element == ELEMENT_CURSE), "%s: the curse's light", c.what);
  }
  tables(false);
}

static void test_double_stone() {
  tables(true);
  Fight d;
  d.strike(ELEMENT_STONE, 5);
  CHECK(d.f.body.state == PlayerState::Stone && d.times(sfx::VO_DOP_PAIN_F) == 1, "he turns to stone with a cry of his own");
  CHECK(d.f.body.vx > 0, "thrown back");
  int landed = 0;
  while (d.f.body.anim.anim != Anim::StoneA && ++landed < 200) d.run(1);
  CHECK(landed < 100 && d.shook && d.times(sfx::WALL_DEBRIS_B) == 1, "down as a statue (%d)", landed);
  // He taps every sixteenth frame, and rocks for as long.
  int frames = 0;
  while (d.f.body.state == PlayerState::Stone && ++frames < 1000) d.run(1);
  CHECK(d.f.body.state == PlayerState::Hit && d.times(sfx::STONE_MOVE_B) == 8, "free after eight taps (%d)", d.times(sfx::STONE_MOVE_B));
  CHECK(d.times(sfx::VO_DOP_YELL) == 1 && !d.times(sfx::VO_ALU_PAIN_A), "with a yell in his own voice");
  CHECK(frames >= 100 && frames < 400, "in %d frames", frames);
  // (How long he then stands shaking it off is in the disc's animation 59.)
  CHECK(d.f.body.anim.anim == Anim::StoneBreak && !d.f.body.tint && !d.f.crumbling, "whole again");

  // Struck while he is one: a tap, no knock.
  Fight s;
  s.strike(ELEMENT_STONE, 5);
  while (s.f.body.anim.anim != Anim::StoneA) s.run(1);
  while (s.f.body.stone_shake >= 0 || s.f.body.sub != 2) s.run(1);
  const int left = s.f.body.stone_wriggles;
  s.strike(0x20, 12);
  CHECK(s.f.body.state == PlayerState::Stone && s.f.body.stone_wriggles == left - 1 && !s.times(sfx::VO_DOP_PAIN_D), "it only loosens him");

  // Beaten as one: he rocks and falls to pieces.
  s.strike(0x20, 999);
  CHECK(s.f.crumbling && s.f.beaten && s.times(sfx::VO_DOP_DEATH) == 1, "his last cry");
  const int moved = s.times(sfx::STONE_MOVE_B);
  int until = 0;
  while (!s.f.dissolved && ++until < 1000) s.run(1);
  CHECK(until > 80 && until < 400 && s.times(sfx::STONE_MOVE_B) - moved == 5, "in pieces after %d, %d moves", until, s.times(sfx::STONE_MOVE_B) - moved);
  CHECK(s.times(sfx::VO_DOP_DEATH) == 1 && !s.times(sfx::VO_DOP_YELL), "nothing more from him");
  tables(false);
}

// ---- none of it on the cliff ----

// He stands on the cliff of the ending as he is, whatever was on him in the
// last picture of the play: a light, the ripple of a change, or a spell that
// hides him. Nor does what was on him in a game closed since show there.
static void test_ending() {
  tables(true);
  const auto cliff = [](Game& g) {
    g.start_ending(Ending::Kind::Worst);
    const auto there = [&g] { return g.ending() && g.ending()->phase == Ending::Phase::Cliff && g.ending()->dark < 5; };
    for (int k = 0; k < 1000 && !there(); ++k) g.step(InputFrame{});
    CHECK(there(), "the cliff comes out of the dark");
    Framebuffer fb;
    g.render(fb);
    return std::vector<uint32_t>(fb.data(), fb.data() + fb.width() * fb.height());
  };
  std::vector<uint32_t> alone;
  {
    Play p;  // (never drawn before the ending)
    alone = cliff(p.g);
  }
  struct Case { const char* what; void (*comes)(Play&); bool (*on_him)(const Play&); };
  static const Case kCases[] = {
      {"a light", [](Play& p) { p.strike(ELEMENT_CURSE); p.run(5); }, [](const Play& p) { return p.lit(hero_light::CURSE); }},
      {"a ripple", [](Play& p) { p.g.set_relics(Relics::for_testing()); p.run(1, BTN_BAT); p.run(8); },
       [](const Play& p) { return p.g.transform_fx().rippling(); }},
      {"a spell that hides him", [](Play& p) { p.g.mutable_player().vanished = true; }, [](const Play& p) { return p.g.player().vanished; }}};
  Framebuffer fb;
  for (const Case& c : kCases) {
    Play p, other;
    c.comes(p);
    CHECK(c.on_him(p), "%s is on him", c.what);
    p.g.render(fb);
    CHECK(cliff(other.g) == alone, "%s stays out of another game's ending", c.what);
    p.g.render(fb);
    CHECK(cliff(p.g) == alone, "%s stays out of its own", c.what);
  }
  if (!g_failures)  // (else what follows may read what is gone, and never end)
    for (const Case& c : kCases) {
      auto closed = std::make_unique<Play>();
      c.comes(*closed);
      closed->g.render(fb);
      closed.reset();
      Play p;
      CHECK(cliff(p.g) == alone, "%s goes with the game it was in", c.what);
    }
  tables(false);
}

int main() {
  test_ending();  // (first: before anything has been drawn)
  test_blows();
  test_magic();
  test_backdash();
  test_bat();
  test_mist();
  test_causes();
  test_spells();
  test_level_up();
  test_heart();
  test_time();
  test_double_struck();
  test_double_stone();
  if (g_failures) std::printf("%d failures\n", g_failures);
  else std::printf("all hit and glow tests passed\n");
  return g_failures != 0;
}
