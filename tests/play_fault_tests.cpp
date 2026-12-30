// Faults the owner met while playing (Dec 29 2026), with made-up rooms and
// pictures: the Spittle Bone's drops that hung in the air, the blue sealed
// doors one could see through, the missing lights before a boss's Life Max Up
// (and how long they take), the cannon's lever that slid off its base, flames
// in another stage's colours, and the green light of poison.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

#include "requiem/boss_prize.h"
#include "requiem/enemy.h"
#include "requiem/framebuffer.h"
#include "requiem/game.h"
#include "requiem/game_tables.h"
#include "requiem/import_gfx.h"
#include "requiem/hero_lights.h"
#include "requiem/lair_fight.h"
#include "requiem/red_door.h"
#include "requiem/room.h"
#include "requiem/sfx_ids.h"
#include "requiem/sprites.h"
#include "requiem/status.h"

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

// A room of 16 x 16 tiles: rock above row `top` and from row 12 on; he starts
// at tile `at`.
static Room hall(const char* stage, int top = 1, int at = 12) {
  std::string text = "name t\n---\n";
  for (int y = 0; y < 16; ++y) {
    std::string row(16, y < top || y >= 12 ? '#' : '.');
    if (y == 11) row[size_t(at)] = 'P';
    text += row + "\n";
  }
  Room r;
  std::string err;
  CHECK(parse_room_text(text, r, err), "%s", err.c_str());
  r.stage = stage;
  r.id = std::string(stage) + "_90";
  return r;
}

// A bank of made-up pictures for a game, with a set for each effect page.
static SpriteBank& pictures(Game& g) {
  const fs::path dir = fs::temp_directory_path() / "requiem_play_fault_test";
  fs::create_directories(dir);
  write_index_set((dir / "speck.isprites").string(), {{}, {{0, 0, 1, 1, 0, {1}}}});
  std::string err;
  CHECK(g.load_sprite_sets(dir.string(), err) && g.sprite_bank(), "%s", err.c_str());
  return *const_cast<SpriteBank*>(g.sprite_bank());
}
static SpriteSet::Part plain(int w, int h, int palette) { return {0, 0, w, h, palette, std::vector<uint8_t>(size_t(w * h), 1)}; }

// ---- the Spittle Bone's drop ----

static void test_drop_falls_at_once() {
  const Room r = hall("nz0");
  std::vector<Enemy> made;
  EnemyContext c;
  c.room = &r;
  c.spawned = &made;
  c.random = [] { return 0; };  // it spits whenever it may
  for (const bool flip : {false, true}) {
    // Crawling along the ceiling, quite upside down.
    Enemy bone = make_enemy(EnemyKind::Spittlebone, 128, 16);
    bone.step = 2;
    bone.crawl = 1;
    bone.rotate = 0x800;
    bone.flip = flip;
    made.clear();
    int from_x = 0, from_y = 0;
    for (int k = 0; k < 200 && made.empty(); ++k) {
      from_x = fx_floor(bone.x);
      from_y = fx_floor(bone.y);
      bone.crawl = 1;
      bone.rotate = 0x800;
      bone.x = fx_from_int(128);
      bone.y = fx_from_int(16);
      bone.vx = bone.vy = 0;
      bone.update(c);
    }
    const auto spit = std::find_if(made.begin(), made.end(), [](const Enemy& e) { return e.kind == EnemyKind::Spit; });
    CHECK(spit != made.end(), "it spits");
    if (spit == made.end()) continue;
    Enemy drop = *spit;
    CHECK(std::abs(fx_floor(drop.x) - fx_floor(bone.x)) == 3 && fx_floor(drop.y) - fx_floor(bone.y) == 27,
          "from its mouth (%d, %d of %d, %d)", fx_floor(drop.x), fx_floor(drop.y), from_x, from_y);
    // Every frame a sixteenth of a pixel a frame faster, from the first on.
    const fx top = drop.y;
    bool falls = true;
    for (int n = 1; n <= 30; ++n) {
      drop.update(c);
      falls &= drop.y - top == FX(1.0 / 16) * (n * (n - 1) / 2);
      if (n == 2) CHECK(drop.y > top, "falling by its second frame");
      if (n == 8) CHECK(drop.scale_x == 0x100 && drop.scale_y == 0x140, "whole after 8 frames (%x, %x)", drop.scale_x, drop.scale_y);
    }
    CHECK(falls, "never waiting on the way (%d px in 30 frames)", fx_floor(drop.y) - fx_floor(top));
    int frames = 0;
    for (; frames < 200 && drop.step != 3; ++frames) drop.update(c);
    CHECK(drop.step == 3 && fx_floor(drop.y) >= 12 * 16, "and splashes on the floor");
  }
}

// ---- the blue sealed doors ----

static void test_sealed_door_is_solid() {
  constexpr uint16_t kLeaf = 0x0010, kGlow = 0x8000 | 8 << 10, kRim = 0x03E0;
  for (const char* stage : {"nz0", "no0", "dai", "no2"})
    for (const int params : {0, 0x100}) {
      Room r = hall(stage, 6);
      r.objects.push_back({"sealed_door", 136, 97, params});
      Game g;
      g.set_view_width(256);
      g.set_room(r);
      SpriteBank& b = pictures(g);
      auto& set = b.sets[std::string(stage) + "_sealed_door"];
      const bool glows = std::string(stage) != "no2";
      set.frames = {{}, {plain(80, 72, 0x232)}};
      if (glows) {
        // Its glow: see-through but for a line down its middle, solid at the rim.
        SpriteSet::Part strip = plain(16, 72, 0x233);
        for (int y = 0; y < 72; ++y) for (int x = 0; x < 16; ++x) strip.index[size_t(y * 16 + x)] = x == 0 ? 2 : x == 8 || x == 1 ? 1 : 0;
        set.frames.push_back({strip});
      }
      b.palettes.palettes[0x232] = {0, kLeaf};
      for (int k = 0; k < 4; ++k) b.palettes.palettes[0x233 + k] = {0, kGlow, kRim};
      for (int k = 0; k < 5; ++k) g.step(InputFrame{0});
      CHECK(g.red_doors().size() == 1 && g.red_doors()[0].step == RedDoor::Closed, "%s: shut", stage);
      const RedDoor& d = g.red_doors()[0];
      Framebuffer with, without;
      g.render(with);
      const auto kept = set.frames;
      set.frames = {{}};
      g.render(without);
      set.frames = kept;
      // Its edge fills the six columns about it, top to bottom, unmixed.
      const uint32_t leaf = psx_rgb(kLeaf);
      const int dx = d.x - g.camera_x(), dy = d.y - g.camera_y();
      int solid = 0, lit = 0;
      for (int y = dy - 31; y < dy + 31; ++y)
        for (int x = dx - 3; x < dx + 3; ++x) {
          const uint32_t c = with.get(x, y);
          solid += std::abs(red(c) - red(leaf)) <= 2 && green(c) == 0 && blue(c) == 0;
          lit += std::abs(red(c) - red(leaf)) <= 2 && blue(c) == blue(psx_rgb(kGlow));
        }
      CHECK(solid + lit == 6 * 62, "%s %x: a solid door (%d of %d px)", stage, params, solid + lit, 6 * 62);
      CHECK(lit == (glows ? 62 : 0), "%s %x: its glow added over it (%d)", stage, params, lit);
      if (glows) {
        const uint32_t back = without.get(dx - 7, dy), over = with.get(dx - 7, dy);
        CHECK(blue(over) == std::min(255, blue(back) + blue(psx_rgb(kGlow))) && red(over) == red(back), "%s: and beside it, whole", stage);
        CHECK(with.get(dx - 8, dy) == psx_rgb(kRim), "%s: what isn't see-through in it is solid", stage);
      }
      // Opening, only the leaf is left.
      const_cast<RedDoor&>(d).actor_open();
      for (int k = 0; k < 34; ++k) g.step(InputFrame{0});
      g.render(with);
      CHECK(d.step == RedDoor::PassThrough && with.get(dx - 8, dy) != psx_rgb(kRim), "%s: open, no glow", stage);
    }
}

// ---- before the Life Max Up ----

static void test_boss_prize() {
  using namespace boss_prize;
  // The original's rule, worked through by hand: a ring's px from the centre.
  // Drifting, it stands three frames, then comes in a px a frame.
  const int path[] = {123, 118, 113, 108, 104, 100, 96, 92, 88, 84, 81, 78, 76, 73, 70, 68, 66, 64, 63, 62,
                      60,  59,  58,  58,  57,  56,  55, 54, 54, 54, 53, 52, 51, 51, 51, 50, 49, 48, 47, 47};
  int off = 0;
  for (int age = 0; age < 40; ++age) off += fx_floor(ring_radius(age)) != path[age];
  CHECK(off == 0, "a ring comes in fast, then by little steps (%d of 40 frames off)", off);
  CHECK(RING_LASTS == 96 && fx_floor(ring_radius(95)) == 8 && fx_floor(ring_radius(96)) == 7, "and goes out under 8 px (%d frames)", RING_LASTS);
  CHECK(glow_size(96) == 0 && glow_size(97) == 8 && glow_size(99) == 28 && glow_size(109) == 248 && glow_size(110) == 216 && glow_size(116) == 24 &&
            glow_size(117) == 8 && glow_size(118) == 16 && glow_size(119) == 0,
        "the glow grows as they go, then closes (%d %d %d)", glow_size(97), glow_size(109), glow_size(110));
  const auto shown = [](int frame) {
    FxList l;
    show(l, 128, 128, frame, true);
    return l.prims;
  };
  const auto lights = [&](int frame) { return int(shown(frame).size()); };
  CHECK(lights(0) == 0 && lights(1) == 48 && lights(3) == 72 && lights(13) == 192 && lights(96) == 192, "eight rings of 24 (%d %d %d)", lights(1), lights(3), lights(13));
  CHECK(lights(97) == 144 && lights(108) == 24 && lights(109) == 0, "then the glow alone (%d)", lights(108));
  // Their size: 16 px, and still over half of that as they go out.
  const auto width = [&](int frame) {
    int widest = 0;
    for (const FxPrim& p : shown(frame)) widest = std::max(widest, p.x[1] - p.x[0]);
    return widest;
  };
  CHECK(width(1) >= 16 && width(108) >= 10 && width(108) <= 12, "the lights shrink, not to nothing (%d, %d px)", width(1), width(108));

  // In a game: its sound once, then the prize, 4 px higher; taken, it counts.
  Game g;
  g.set_view_width(256);
  Room r = hall("bo2");
  g.set_room(r);
  for (int k = 0; k < 5; ++k) g.step(InputFrame{0});
  g.take_sound_events();
  g.add_entity(make_boss_prize(64, 100));
  const auto find = [&](EnemyKind kind) -> const Enemy* {
    for (const Enemy& e : g.enemies()) if (e.kind == kind && !e.gone) return &e;
    return nullptr;
  };
  int heard = 0, frames = 0, seen = 0;
  Framebuffer fb, bare;
  g.render(bare);
  while (frames < 1000 && !find(EnemyKind::PrizeDrop)) {
    g.step(InputFrame{0});
    ++frames;
    for (int id : g.take_sound_events()) heard += (id & 0xFFFF) == sfx::BOSS_DEFEATED;
    if (frames % 20) continue;
    const uint64_t before = g.state_hash();
    g.render(fb);
    CHECK(g.state_hash() == before, "drawing leaves the game alone");
    int differ = 0;
    for (int y = 20; y < 200; ++y) for (int x = 0; x < 160; ++x) differ += fb.get(x, y) != bare.get(x, y);
    seen += differ > 50;
  }
  CHECK(heard == 1, "its sound, once (%d)", heard);
  CHECK(LENGTH == 119 && frames == LENGTH + 1, "%d frames later, none of them hurried", frames);
  CHECK(seen >= 5, "the lights are seen (%d of %d pictures)", seen, frames / 20);
  const Enemy* p = find(EnemyKind::PrizeDrop);
  CHECK(p && !find(EnemyKind::BossPrize) && (p->item & 0x7FFF) == prize::LIFE_VESSEL && fx_floor(p->x) == 64 && fx_floor(p->y) == 96,
        "the Life Max Up in its place");
  const int most = g.status().hp_max;
  for (int k = 0; k < 400 && g.status().hp_max == most; ++k) g.step(InputFrame{BTN_LEFT});
  CHECK(g.status().hp_max == most + 5, "and it can be taken (%d, %d)", most, g.status().hp_max);
}

// ---- flames ----

static GameTableBase* game_table(const char* id) {
  for (GameTableBase* t : game_tables()) if (std::string(t->id()) == id) return t;
  std::printf("no table %s\n", id);
  std::exit(1);
}

// The flames that take their colours and their way from the stage they burn in.
static void test_flames_of_each_stage() {
  constexpr int GREEN = 0x83E0, RED = 0x801F;
  // Their pictures one after another, 3 frames each, then the end.
  for (const char* id : {"enemy.puff_one", "enemy.puff_two"}) {
    std::vector<long long> pairs(game_table(id)->ints(), 0);
    for (size_t i = 0; i + 2 < pairs.size(); i += 2) pairs[i] = 3, pairs[i + 1] = (long long)(i / 2 + 1);
    CHECK(game_table(id)->set(pairs), "%s", id);
  }
  struct Case { const char* stage; int kind, colours; bool bursts, added; int rises; };  // rises: 1 up, -1 down, 0 any way
  for (const Case& k : {Case{"no3", 0, 0xD0, false, true, -1}, {"np3", 0, 0xD0, false, true, -1}, {"nz0", 0, 0x2E0, false, true, 1},
                        {"nz1", 0, 0x2E0, false, true, 1}, {"no3", 2, 0xD3, true, false, 0}, {"np3", 2, 0xD3, true, false, 0},
                        {"nz0", 2, 0x2E3, true, true, 0}, {"no3", 3, 0xD4, false, true, 1}, {"np3", 3, 0xD0, false, true, 1},
                        {"nz1", 3, 0x2E4, false, true, 1}}) {
    Game g;
    g.set_view_width(256);
    g.set_room(hall(k.stage));
    for (int i = 0; i < 5; ++i) g.step(InputFrame{0});
    SpriteBank& bank = pictures(g);
    // Its own colours red, any other of a flame's green; its own set filled.
    for (int id = 0; id < 5; ++id) bank.palettes.palettes[0xD0 + id].fill(GREEN), bank.palettes.palettes[0x2E0 + id].fill(GREEN);
    bank.palettes.palettes[k.colours].fill(RED);
    bank.shared = bank.palettes;
    for (const char* name : {"dra14", "no3_ovl9", "np3_ovl9", "nz0_ovl9"}) {
      SpriteSet s;
      s.frames.assign(20, {plain(16, 16, 0)});
      if (std::string(name) != (k.bursts ? "no3_ovl9" : "dra14")) for (auto& f : s.frames) f.clear();
      bank.sets[name] = s;
    }
    Framebuffer bare, fb;
    g.render(bare);
    Enemy flame;
    flame.kind = EnemyKind::PuffOpaque;
    flame.params = k.kind;
    flame.cycle = 3;
    flame.x = fx_from_int(100);
    flame.y = fx_from_int(100);
    flame.half_w = flame.half_h = flame.hitbox_state = 0;
    g.add_entity(flame);
    int red_seen = 0, green_seen = 0;
    fx y = 0;
    for (int i = 0; i < 12; ++i) {
      g.step(InputFrame{0});
      g.render(fb);
      for (const Enemy& e : g.enemies()) if (e.kind == EnemyKind::PuffOpaque) {
        y = e.y;
        CHECK((e.blend == blend_mode::ADD) == k.added, "%s %d: added in (%d)", k.stage, k.kind, e.blend);
      }
      for (int py = 0; py < fb.height(); ++py)
        for (int px = 0; px < fb.width(); ++px) {
          const uint32_t c = fb.get(px, py);
          if (c == bare.get(px, py)) continue;
          red_seen += red(c) > red(bare.get(px, py));
          green_seen += green(c) > green(bare.get(px, py));
        }
    }
    CHECK(red_seen > 200 && green_seen == 0, "%s, kind %d, burns in its own colours (%d, %d)", k.stage, k.kind, red_seen, green_seen);
    const fx up = fx_from_int(100) - y;
    CHECK(k.rises == 0 || (k.rises > 0 ? up > FX(5) : up < -FX(5)), "%s, kind %d, goes the right way (%.1f)", k.stage, k.kind, up / 65536.0);
  }
  for (const char* id : {"enemy.puff_one", "enemy.puff_two"}) game_table(id)->set({});
}

// An axe knight beaten: six flames burst out from him in the Laboratory, none in Marble Gallery.
static void test_axe_knight_bursts() {
  for (const auto& [stage, flames] : {std::pair{"nz0", 6}, std::pair{"no0", 0}}) {
    const Room r = hall(stage);
    std::vector<Enemy> made;
    EnemyContext c;
    c.room = &r;
    c.spawned = &made;
    c.random = [] { return 4; };
    Enemy e;
    e.kind = EnemyKind::AxeKnight;
    e.x = e.y = fx_from_int(100);
    e.step = 1;
    e.defeated = true;
    e.update(c);
    CHECK(std::count_if(made.begin(), made.end(), [](const Enemy& m) { return m.kind == EnemyKind::PuffOpaque && m.params == 2; }) == flames,
          "%s: %d flames (%d things)", stage, flames, int(made.size()));
    CHECK(std::none_of(made.begin(), made.end(), [](const Enemy& m) { return m.kind == EnemyKind::PuffOpaque && m.params != 2; }), "and no other");
  }
}

// ---- the light on him ----

// Poison's green light is taken away from his picture, so he turns purple; a
// curse's and a dark blow's too, while every other light is added.
static void test_poison_is_purple() {
  constexpr int GREEN_LIGHT = 0x168, OTHER_LIGHT = 0x165;
  GameTableBase* lights = game_table("hero.lights");
  std::vector<long long> rows(lights->ints());
  const auto row = [&](int code, std::vector<long long> v) { std::copy(v.begin(), v.end(), rows.begin() + (code & 0x3F) * 10); };
  // Flat light (it doesn't run), as strong all over; mixed in as the disc's rows say.
  const auto light = [&](int palette, int mix, int stays) { return std::vector<long long>{0, 0, 0, palette, 1, 1, 1, stays, mix, 0}; };
  for (size_t k = 0; k < rows.size() / 10; ++k) row(int(k), light(0x15F, 0x31, 16));
  row(hero_light::POISON, light(GREEN_LIGHT, 0x51, 0x7002));
  row(hero_light::CURSE, light(OTHER_LIGHT, 0x51, 0x7000));
  row(hero_light::DARKENED, light(OTHER_LIGHT, 0x51, 0x7001));
  CHECK(lights->set(rows), "hero.lights");
  HeroLights::Shimmer s;
  HeroLightLook look;
  for (const auto& [code, mix] : {std::pair{hero_light::POISON, 0x40}, {hero_light::CURSE, 0x40}, {hero_light::DARKENED, 0x40},
                                  {hero_light::BURNING, 0x20}, {hero_light::HEAL_A, 0x20}, {hero_light::LEVEL_UP, 0x20}}) {
    s.code = code;
    CHECK(hero_light_look(s, look) && look.blend == mix, "light %x is mixed in as %x (%x)", code, mix, look.blend);
  }

  Game g;
  g.set_view_width(256);
  g.set_room(hall("no3"));
  for (int i = 0; i < 20; ++i) g.step(InputFrame{0});
  SpriteBank& bank = pictures(g);
  bank.palettes.palettes[GREEN_LIGHT].fill(0x83E0);
  bank.shared = bank.palettes;
  Framebuffer before, after;
  g.render(before);
  g.mutable_status().poison = 0xFFF;
  for (int i = 0; i < 40; ++i) g.step(InputFrame{0});
  g.render(after);
  const int x = fx_floor(g.player().x), y = fx_floor(g.player().y) - g.camera_y();
  int less_green = 0, more = 0, others = 0;
  for (int py = y - 20; py < y + 20; ++py)
    for (int px = x - 5; px <= x + 5; ++px) {
      const uint32_t a = before.get(px, py), b = after.get(px, py);
      less_green += green(b) + 20 < green(a);
      more += green(b) > green(a);
      others += red(a) != red(b) || blue(a) != blue(b);
    }
  CHECK(less_green > 200 && more == 0 && others == 0, "green is taken from him, red and blue stay (%d %d %d)", less_green, more, others);
  lights->set({});
}

// ---- the cannon's lever ----

static void test_lever_pivots() {
  static const Tileset kNoTiles;
  Room r = hall("nz0", 0, 14);
  r.fg.assign(256, 0);  // (its works are drawn among a room's pictures)
  r.tiles = &kNoTiles;
  r.objects.push_back({"cannon_wall", 128, 128, 0});
  r.objects.push_back({"cannon", 152, 120, 0});
  r.objects.push_back({"cannon_lever", 202, 136, 0});
  for (int k = 0; k < 3; ++k) r.objects[size_t(k)].slot = k;
  Game g;
  g.set_view_width(256);
  g.set_room(r);
  SpriteBank& b = pictures(g);
  auto& lab = b.sets["nz0_lab"].frames;
  lab.resize(9);
  lab[6] = {plain(8, 40, 0x232)};
  b.palettes.palettes[0x232] = {0, 0x03FF};
  const uint32_t ink = psx_rgb(0x03FF);
  for (int k = 0; k < 5; ++k) g.step(InputFrame{0});
  // The middle of what is drawn on a row (0 to 39 down the upright lever).
  Framebuffer fb;
  const auto middle = [&](int row) {
    int sum = 0, n = 0;
    for (int x = 0; x < fb.width(); ++x)
      if (fb.get(x, 116 + row - g.camera_y()) == ink) { sum += x + g.camera_x(); ++n; }
    return n ? sum / n : -1;
  };
  g.render(fb);
  CHECK(std::abs(middle(1) - 202) <= 1 && std::abs(middle(36) - 202) <= 1, "it stands upright (%d, %d)", middle(1), middle(36));
  Mechanisms& ms = const_cast<Mechanisms&>(g.mechanisms());
  ms.attack(Rect{196, 120, 12, 30}, 10, 16);
  int last = 1000;
  bool one_way = true, foot = true;
  for (int k = 0; k < 40; ++k) {
    g.step(InputFrame{0});
    g.render(fb);
    foot &= std::abs(middle(36) - 202) <= 2;  // (the shot shakes the picture)
    one_way &= middle(4) <= last + 2;
    last = middle(4);
  }
  CHECK(foot, "struck, its foot stays where it was (%d)", middle(36));
  CHECK(one_way && last <= 196 && last >= 186, "and its top goes over a little to the left (%d)", last);
  bool wall = true;
  for (int k = 0; k < 60 && wall; ++k) {
    g.step(InputFrame{0});
    wall = !g.castle_flags().lab_cannon;
  }
  CHECK(!wall, "the cannon still opens the wall");
}

int main() {
  test_drop_falls_at_once();
  test_sealed_door_is_solid();
  test_boss_prize();
  test_flames_of_each_stage();
  test_axe_knight_bursts();
  test_poison_is_purple();
  test_lever_pivots();
  if (g_failures) std::printf("%d failure(s)\n", g_failures);
  else std::printf("play fault tests passed\n");
  return g_failures ? 1 : 0;
}
