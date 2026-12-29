// Checks of three things about Alucard himself, played with made-up rooms,
// pictures and numbers: how far his fists reach, a shield held still while he
// walks, and that he stays in view after a hit.
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <utility>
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

constexpr uint16_t kBody = 0x7C00, kShield = 0x03E0;  // blue, green
constexpr int BODY = 1, WINDING = 2, STRETCHED = 3;  // his frames
constexpr int kFist = 38, kShieldSet = 0x2400;

static int px(const Game& g) { return fx_floor(g.player().x); }
static int py(const Game& g) { return fx_floor(g.player().y); }
static void run(Game& g, int frames, int held = 0) { for (int k = 0; k < frames; ++k) g.step(InputFrame{uint16_t(held)}); }
static Player& him(Game& g) { return const_cast<Player&>(g.player()); }

// His poses: every one a plain body, but for the walk (sixteen poses that go
// round from the ninth), and the punch, whose arm is out to kFist from its
// second or third pose, as long in each stance as in the game.
static PlayerAnimData poses(int fist = kFist) {
  PlayerAnimData d;
  d.anims.resize(0x100, {{4, BODY}, {4, BODY}, {0xFFFF, 0}});
  auto& walk = d.anims[7];
  walk.assign(16, {3, BODY});
  walk.push_back({0, 8});
  const auto punch = [&](int at, std::vector<PlayerAnimData::Entry> list) { list.push_back({0xFFFF, 0}); d.anims[size_t(at)] = list; };
  const uint16_t W = WINDING, S = STRETCHED, B = BODY;
  for (int k : {0, 1}) punch(0x24 + k, {{2, B}, {2, W}, {2, S}, {2, S}, {3, S}, {2, B}, {3, B}, {4, B}, {6, B}});
  for (int k : {2, 3}) punch(0x24 + k, {{2, B}, {2, W}, {2, S}, {2, S}, {3, S}, {2, W}, {3, B}, {4, B}});
  for (int k : {4, 5}) punch(0x24 + k, {{2, W}, {2, S}, {2, S}, {3, S}, {3, W}});
  punch(0x2A, {{3, B}, {11, S}, {5, B}, {5, B}, {7, B}, {3, B}, {3, B}, {3, B}, {255, B}});
  d.frames = {{0, 0, 0, 0}, {-12, -24, 24, 48}, {-12, -24, 30, 48}, {-12, -24, int16_t(12 + fist), 48}};
  d.pictures.resize(d.frames.size());
  for (size_t f = 1; f < d.frames.size(); ++f) {
    const size_t n = size_t(d.frames[f].w * d.frames[f].h);
    d.pictures[f] = {d.frames[f].w, d.frames[f].h, std::vector<uint32_t>(n, 0xFF808080u), std::vector<uint8_t>(n, 1)};
  }
  return d;
}

// A game in a hall `tiles` wide with those poses, the hand records, and a
// shield whose steps, as a disc's do, each draw it somewhere else.
static void set_up(Game& g, const PlayerAnimData& data, int tiles = 40, std::vector<Room::Object> objects = {}) {
  const fs::path dir = fs::temp_directory_path() / "requiem_alucard_body_test";
  fs::remove_all(dir);
  fs::create_directories(dir / "sprites");
  std::vector<IndexFrame> shield(64);
  for (int f = 1; f < 64; ++f) shield[size_t(f)] = {{8 + f % 7, -14 + f % 5, 6, 20, 0, std::vector<uint8_t>(120, 1)}};
  write_index_set((dir / "sprites" / "weapon04_front.isprites").string(), shield);
  write_index_set((dir / "sprites" / "weapon04.isprites").string(), {{}, {{0, 0, 1, 1, 0, {0}}}});
  {
    std::ofstream p(dir / "sprites" / "his.palettes", std::ios::binary);
    const auto u16 = [&](int v) { p.put(char(v & 0xFF)).put(char(v >> 8 & 0xFF)); };
    p.write("RQPL", 4);
    u16(2), u16(0);
    for (const auto& [id, colour] : {std::pair{0x100, int(kBody)}, std::pair{kShieldSet, int(kShield)}}) {
      u16(id);
      for (int k = 0; k < 16; ++k) u16(k == 1 ? colour : 0);
    }
  }
  {
    std::ofstream f(dir / "weapons.txt");
    f << "equip 0 5 0 32 3 -1 0 36 5 8 4 0 Empty hand\n";
    f << "equip 170 5 0 32 3 80 0 36 5 8 4 0 A glove\n";
    f << "weapon 80 24 0 2\nwbox 80 0 0 0 0\nwbox 80 12 -11 6 6\n";
    for (int v = 0; v < 7; ++v) f << "wposes 80 " << v << " 0 1 1 1 1 0 0 0 0\n";
    for (int id : {5, int(item::IRON_SHIELD), int(item::FIRE_SHIELD), int(item::HERALD_SHIELD), int(item::ALUCARD_SHIELD)})
      f << "equip " << id << " 1 1 0 9 64 128 99 0 6 0 0 Shield " << id << "\n";
    f << "weapon 64 0 0 0\nwpal 64 0\nwbox 64 0 0 0 0\nwbox 64 14 -8 4 12\nwbox 64 14 12 4 12\nwbox 64 22 1 4 12\nwbox 64 16 -5 4 12\n";
    const auto anim = [&](int index, bool stops, int steps, int frames, int first) {
      f << "wanim 64 " << index << " " << stops;
      for (int k = 0; k < steps; ++k) f << " " << frames << " " << first + k << " " << (index == 1 ? 2 : k ? 3 + k % 2 : 1);
      f << "\n";
    };
    anim(0, false, 1, 2, 1), anim(1, false, 1, 2, 2), anim(2, false, 2, 2, 31), anim(3, false, 11, 3, 53);
    anim(4, false, 2, 4, 29), anim(5, false, 16, 2, 33), anim(6, false, 7, 1, 42), anim(7, false, 13, 1, 36);
    anim(8, false, 16, 3, 13), anim(9, false, 10, 2, 3);
    anim(10, true, 3, 2, 49), anim(11, true, 3, 2, 52), anim(12, true, 3, 2, 49), anim(13, true, 3, 2, 52);
  }
  std::string text = "name t\n---\n", err;
  for (int y = 0; y < 16; ++y) {
    std::string row(size_t(tiles), y < 13 ? '.' : '#');
    row.front() = row.back() = '#';
    if (y == 12) row[size_t(tiles / 2)] = 'P';
    text += row + "\n";
  }
  Room r;
  CHECK(parse_room_text(text, r, err), "%s", err.c_str());
  r.objects = std::move(objects);
  g.set_room(r);
  CHECK(g.load_sprite_sets((dir / "sprites").string(), err), "%s", err.c_str());
  CHECK(g.load_weapons((dir / "weapons.txt").string(), err), "%s", err.c_str());
  g.set_debug_overlay(false);
  him(g).anim.data = &data;
  g.status_mut().equipment[slot::HAND_1] = g.status_mut().equipment[slot::HAND_2] = item::EMPTY_HAND;
  run(g, 20);
}

// ---- his fists ----

enum Stance { Standing, Walking, Crouching, Rising, Falling, Plunging, STANCES };
static const char* const kStances[] = {"standing", "walking", "crouching", "rising", "falling", "falling, down held"};

// Into the stance, facing that way, and the press. Returns what is held.
static int throw_punch(Game& g, Stance s, bool left) {
  const int way = left ? BTN_LEFT : BTN_RIGHT;
  run(g, 3, way), run(g, 30);
  int held = 0;
  switch (s) {
    case Walking: run(g, 9, held = way); break;
    case Crouching: run(g, 25, held = BTN_DOWN); break;
    case Rising: run(g, 8, held = BTN_JUMP); break;
    case Falling: case Plunging:
      run(g, 12, BTN_JUMP);
      for (int k = 0; k < 90 && g.player().vy <= 0; ++k) run(g, 1, BTN_JUMP);
      if (s == Plunging) held = BTN_DOWN | way;
      break;
    default: break;
  }
  g.step(InputFrame{uint16_t(held | BTN_ATTACK)});
  CHECK(g.player().swing.active && g.player().facing_left == left, "%s: a punch", kStances[s]);
  return held;
}

// In every pose with the arm out, the box is out to the drawn fist, at its height.
static void test_reach() {
  const PlayerAnimData data = poses();
  for (int s = 0; s < STANCES; ++s)
    for (const bool left : {false, true}) {
      Game g;
      set_up(g, data);
      const int held = throw_punch(g, Stance(s), left);
      int out = 0, struck = 0;
      for (int k = 0; k < 30 && g.player().swing.active; ++k, run(g, 1, held)) {
        const Rect box = g.player().attack_box();
        const int front = box.empty() ? 0 : left ? px(g) - box.x : box.right() - px(g);
        if (g.player().anim.frame() == STRETCHED) {
          ++out;
          struck += front == kFist;
          const int level = box.y + box.h / 2 - py(g);
          CHECK(s == Crouching || s == Plunging || s == Falling ? level > 0 && level < 20 : level < 0 && level > -20, "%s: at %d", kStances[s], level);
        }
        CHECK(front <= kFist, "%s: no further (%d)", kStances[s], front);
        if (g.player().anim.frame() == BODY) CHECK(box.empty(), "%s: nothing with the arm in", kStances[s]);
      }
      CHECK(out >= 6 && struck == out, "%s, facing %s: %d of %d frames", kStances[s], left ? "left" : "right", struck, out);
    }
  // A picture much wider than an arm isn't taken for one.
  const PlayerAnimData wide = poses(90);
  Game g;
  set_up(g, wide);
  throw_punch(g, Standing, false);
  int most = 0;
  for (int k = 0; k < 20; ++k, run(g, 1)) most = std::max(most, g.player().attack_box().right() - px(g));
  CHECK(most == 44, "no longer than an arm: %d", most);
  // A glove strikes as far as it is drawn too, though its own box stops short.
  Game h;
  set_up(h, data);
  h.status_mut().equipment[slot::HAND_1] = 170;
  throw_punch(h, Standing, false);
  most = 0;
  for (int k = 0; k < 20; ++k, run(h, 1)) most = std::max(most, h.player().attack_box().right() - px(h));
  CHECK(most == kFist, "the glove: %d", most);
}

// A thing at the fist's end is struck, one just past it isn't.
static void test_strikes() {
  const PlayerAnimData data = poses();
  for (int s : {Standing, Crouching})
    for (const bool left : {false, true})
      for (const bool past : {false, true}) {
        Game g;
        set_up(g, data);
        const int held = s == Crouching ? BTN_DOWN : 0;
        run(g, 3, left ? BTN_LEFT : BTN_RIGHT), run(g, 30), run(g, 25, held);
        const int half = 5, at = kFist + half - 1 + (past ? 1 : 0);  // its near edge a pixel inside the fist, or at it
        Enemy e = make_enemy(EnemyKind::Dummy, px(g) + (left ? -at : at), py(g));
        e.half_w = half, e.half_h = 20, e.hitbox_state = 2, e.hp = e.max_hp = 500, e.contact_damage = 0;
        e.off_y = e.off_back = 0;
        g.add_entity(e);
        g.step(InputFrame{uint16_t(held | BTN_ATTACK)});
        run(g, 14, held);
        CHECK((g.enemies().back().hp < 500) == !past, "%s, facing %s, %s: %d left", kStances[s], left ? "left" : "right",
              past ? "past it" : "at it", g.enemies().back().hp);
      }
  // A candle at the arm's end.
  for (const int away : {0, 1}) {
    Room::Object o;
    o.name = "breakable";
    o.x = 20 * 16 + 8 + 60;
    o.y = 12 * 16 - 20;
    Game g;
    set_up(g, data, 40, {o});
    CHECK(g.props().size() == 1, "a candle");
    if (g.props().empty()) return;
    const Rect box = g.props()[0].hitbox();
    him(g).x = fx_from_int(box.x - kFist + (away ? 0 : 1));
    him(g).facing_left = false;
    g.step(InputFrame{BTN_ATTACK});
    run(g, 14);
    CHECK(g.props()[0].broken == !away, "a candle %d past the fist", away);
  }
}

// ---- his shield ----

// Where the shield is drawn, from his place on the screen; nothing: 999.
static std::pair<int, int> drawn_shield(Game& g, int width) {
  Framebuffer fb(width, SCREEN_H);
  g.render(fb);
  int x0 = 9999, y0 = 9999;
  for (int y = 0; y < fb.height(); ++y)
    for (int x = 0; x < fb.width(); ++x)
      if (fb.get(x, y) == psx_rgb(kShield)) x0 = std::min(x0, x), y0 = std::min(y0, y);
  return x0 == 9999 ? std::pair{999, 999} : std::pair{x0 - (px(g) - g.camera_x()), y0 - (py(g) - g.camera_y())};
}

// Out while he walks: once pulled out, one picture at one place on him, on
// and on, as he sets off, stops, taps and turns.
static void test_still() {
  const PlayerAnimData data = poses();
  for (int id : {5, int(item::IRON_SHIELD), int(item::FIRE_SHIELD), int(item::HERALD_SHIELD), int(item::ALUCARD_SHIELD)})
    for (const int width : {ORIGINAL_SCREEN_W, 320, 427})
      for (const bool walking_first : {false, true}) {
        Game g;
        set_up(g, data, 60);
        g.set_view_width(width);
        g.status_mut().equipment[slot::HAND_2] = id;
        if (walking_first) run(g, 20, BTN_RIGHT);
        run(g, 12, BTN_ATTACK2 | (walking_first ? BTN_RIGHT : 0));
        CHECK(g.shield().phase == ShieldState::Phase::Hold, "shield %d is out", id);
        std::set<std::pair<int, int>> places[2];
        std::set<int> pictures, guards[2];
        bool walked = false;
        for (int k = 0; k < 260; ++k) {
          int way = BTN_RIGHT;                       // 60 frames right, stop, 100 left,
          if (k >= 60 && k < 75) way = 0;
          if (k >= 75 && k < 175) way = BTN_LEFT;
          if (k >= 175) way = k / 5 % 2 ? BTN_LEFT : 0;  // then by little steps
          run(g, 1, BTN_ATTACK2 | way);
          walked |= g.player().state == PlayerState::Walk;
          CHECK(g.shield().phase == ShieldState::Phase::Hold, "still out");
          const bool left = g.player().facing_left;
          pictures.insert(g.shield().frame);
          guards[left].insert(g.shield().hitbox(g.player(), *g.weapons()).x - px(g));
          if (id == 5 && k % 3 == 0) places[left].insert(drawn_shield(g, width));
        }
        CHECK(walked && pictures.size() == 1, "shield %d, view %d: %zu pictures as he walks", id, width, pictures.size());
        CHECK(guards[0].size() == 1 && guards[1].size() == 1, "and one guard");
        if (id == 5)
          CHECK(places[0].size() == 1 && places[1].size() == 1 && !places[0].count({999, 999}), "view %d: drawn at %zu and %zu places",
                width, places[0].size(), places[1].size());
      }
  // In the air it goes with his pose and doesn't play by itself.
  Game g;
  set_up(g, data, 60);
  g.status_mut().equipment[slot::HAND_2] = 5;
  run(g, 20, BTN_RIGHT);
  run(g, 12, BTN_RIGHT | BTN_ATTACK2);
  int moving = 0;
  for (int k = 0; k < 30; ++k) {
    run(g, 1, BTN_RIGHT | BTN_ATTACK2 | BTN_JUMP);
    if (g.player().anim.anim != Anim::JumpMoving) continue;
    ++moving;
    CHECK(g.shield().anim == 2 && g.shield().step == std::min(g.player().anim.pose, 1), "step %d in pose %d", g.shield().step, g.player().anim.pose);
  }
  CHECK(moving > 5, "a moving jump (%d)", moving);
}

// ---- after a hit ----

// Every frame of a hit and the time after it shows him, and for as long as
// before nothing else can hurt him.
static void test_in_view() {
  const PlayerAnimData data = poses();
  for (const int held : {0, int(BTN_RIGHT), int(BTN_DOWN), int(BTN_JUMP)}) {
    Game g;
    set_up(g, data);
    g.set_view_width(ORIGINAL_SCREEN_W);
    g.status_mut().hp = g.status_mut().hp_max = 200;
    Enemy e = make_enemy(EnemyKind::Dummy, px(g) + 8, py(g));
    e.half_w = 200, e.half_h = 200, e.hitbox_state = 1, e.contact_damage = 5, e.hp = e.max_hp = 500;
    e.off_y = e.off_back = 0;
    g.add_entity(e);
    int hits = 0, hp = g.status().hp, unseen = 0, last_hurt = -1, safe = 0;
    std::vector<int> safe_times;
    for (int k = 0; k < 300; ++k) {
      run(g, 1, held);
      if (g.status().hp < hp) { ++hits; hp = g.status().hp; }
      const bool hurt = g.player().state == PlayerState::Hit;
      if (hurt) last_hurt = k, safe = 0;
      else if (last_hurt >= 0 && g.player().invincible_timer > 0) ++safe;
      else if (safe) safe_times.push_back(safe), safe = 0;
      Framebuffer fb(ORIGINAL_SCREEN_W, SCREEN_H);
      g.render(fb);
      const uint32_t c = fb.get(px(g) - g.camera_x(), py(g) - g.camera_y());
      unseen += blue(c) < 200 && red(c) < 100;  // (red as the blow lands, blue otherwise)
    }
    CHECK(!safe_times.empty() && hits >= 2, "struck again and again (%d)", hits);
    CHECK(unseen == 0, "held %x: out of view in %d frames", held, unseen);
    for (int n : safe_times) CHECK(n >= phys::INVINCIBLE_AFTER_HIT - 1, "safe for %d after it", n);
  }
}

int main() {
  test_reach();
  test_strikes();
  test_still();
  test_in_view();
  if (g_failures) { std::printf("%d failure(s)\n", g_failures); return 1; }
  std::printf("all passed\n");
  return 0;
}
