// After a blow Alucard is down for a moment and then stands up, whatever the
// buttons do meanwhile: attacking held or tapped as he lands, thrown weapons,
// moving, jumping, and a foe that goes on touching him. Down is never held
// here, since that keeps him down by choice. Made-up weapons and rooms.
#include <algorithm>
#include <cstdio>
#include <random>
#include <string>

#include "requiem/player.h"
#include "requiem/room.h"
#include "requiem/weapons.h"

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

constexpr int SWORD = 10, SHIELD = 11, SWING = 0x41, LOCK = 5, THROW = 0x80;
// The landing, a swing begun in its last frame until it lets him go, the rise.
constexpr int LONGEST = 31 + 17 + 12;

static Room hall() {
  Room r;
  std::string err, text = "name t\n---\n" + std::string(80, '#') + "\n";
  for (int y = 0; y < 12; ++y) text += "#" + std::string(39, '.') + (y == 11 ? "P" : ".") + std::string(38, '.') + "#\n";
  CHECK(parse_room_text(text + std::string(80, '#') + "\n", r, err), "%s", err.c_str());
  return r;
}

// Only the swing's and the throw's animations: the rest keep the built-in timing.
static PlayerAnimData poses() {
  PlayerAnimData d;
  d.anims.resize(0x100);
  for (int k = 0; k < 7; ++k) d.anims[size_t(SWING + k)] = {{2, 1}, {2, 1}, {2, 1}, {2, 1}, {3, 1}, {2, 1}, {3, 1}, {4, 1}, {6, 1}, {0xFFFF, 0}};
  for (int k = 0; k < 3; ++k) d.anims[size_t(THROW + k)] = d.anims[size_t(0x63 + k)] = {{3, 1}, {3, 1}, {3, 1}, {0xFFFF, 0}};
  return d;
}

static WeaponData arms() {
  WeaponData w;
  w.equips.resize(20);
  w.equips[SWORD].name = "a sword";
  w.equips[SWORD].weapon = 0;
  w.equips[SWORD].player_anim = SWING;
  w.equips[SWORD].lock = LOCK;
  w.equips[SHIELD].name = "a shield";
  w.equips[SHIELD].kind = 128;
  w.weapons.resize(1);
  w.weapons[0].present = true;
  w.weapons[0].first_anim = SWING;
  w.weapons[0].boxes = {{0, 0, 0, 0}};
  for (auto& p : w.weapons[0].poses) p.assign(9, 0);
  for (auto& p : w.weapons[0].frames) p.assign(9, 0);
  return w;
}

static bool is_down(const Player& p) {
  return p.state == PlayerState::Crouch || (p.state == PlayerState::Hit && p.sub == sub::HIT_CROUCH);
}

struct Fight {
  Room room = hall();
  PlayerAnimData data = poses();
  WeaponData weapons = arms();
  Player p;
  int prev = 0, down = 0, longest = 0;
  explicit Fight(bool armed) {
    p.spawn(room);
    if (armed) p.anim.data = &data, p.weapons = &weapons, p.weapon_item = SWORD;
    for (int k = 0; k < 20; ++k) step(0);
  }
  void step(int held) {
    p.update(uint16_t(held), uint16_t(held & ~prev), room, Relics{});
    prev = held;
    down = is_down(p) ? down + 1 : 0;
    longest = std::max(longest, down);
  }
};

// Thrown back by a blow, attack held or tapped at every rhythm all the way.
static void test_attacking() {
  for (const bool armed : {false, true})
    for (const bool touching : {false, true})
      for (const int on : {1, 2, 3, 4, 5, 6, 8, 10, 12, 400})
        for (int off = 1; off <= 12; ++off) {
          Fight f(armed);
          f.p.hit(true, 3);
          bool landed = false, up = false;
          for (int k = 0; k < 400 && !up; ++k) {
            if (touching && landed) f.p.hit(true, 3);
            f.step(k % (on + off) >= off ? BTN_ATTACK : 0);
            landed = landed || f.p.state == PlayerState::Crouch;
            up = landed && !is_down(f.p);
          }
          CHECK(landed && up && f.longest <= LONGEST, "armed %d, touched %d, held %d let go %d: down for %d frames", armed, touching, on, off, f.longest);
        }
}

// Down and attack as he lands, then only the attack held on.
static void test_ducking_swing() {
  for (int at = 0; at < 30; ++at)
    for (int down = 1; down < 40; ++down) {
      Fight f(true);
      f.p.hit(true, 3);
      while (f.p.state != PlayerState::Crouch) f.step(0);
      for (int k = 0; k < at; ++k) f.step(0);
      for (int k = 0; k < down; ++k) f.step(BTN_DOWN | BTN_ATTACK);
      f.down = 0;
      int k = 0;
      for (; k < 300 && is_down(f.p); ++k) f.step(BTN_ATTACK);
      CHECK(k <= LONGEST, "attack %d frames in, Down let go %d later: down for %d more", at, down, k);
    }
}

// The shield raised again and again, and held, with a foe upon him.
static void test_guarding() {
  for (const bool touching : {false, true})
    for (int on = 1; on <= 14; ++on)
      for (int off = 1; off <= 14; ++off) {
        Fight f(true);
        f.p.weapon_item2 = SHIELD;
        f.p.hit(true, 3);
        bool landed = false, up = false;
        for (int k = 0; k < 400 && !up; ++k) {
          if (touching && landed) f.p.hit(true, 3);
          f.step(k % (on + off) >= off ? BTN_ATTACK2 : 0);
          landed = landed || f.p.state == PlayerState::Crouch;
          up = landed && !is_down(f.p);
        }
        CHECK(landed && up && f.longest <= LONGEST, "touched %d, shield up %d, down %d: crouched for %d frames", touching, on, off, f.longest);
      }
}

// Weapons thrown one after another as he lands, with a foe upon him.
static void test_throwing() {
  for (int every = 1; every <= 16; ++every) {
    Fight f(true);
    f.p.hit(true, 3);
    bool landed = false, up = false;
    for (int k = 0; k < 400 && !up; ++k) {
      if (landed) f.p.hit(true, 3);
      if (k % every == 0) {
        f.p.order = Player::Order{};
        f.p.order.kind = Player::Order::Pose;
        f.p.order.anim = THROW;
        f.p.order.crouch_pose = true;
        f.p.ordered = true;
      }
      f.step(0);
      f.p.ordered = false;
      landed = landed || f.p.state == PlayerState::Crouch;
      up = landed && !is_down(f.p);
    }
    CHECK(landed && up && f.longest <= LONGEST, "a throw every %d frames: down for %d", every, f.longest);
  }
}

// Left alone he gets up as before: 30 frames of landing, then the rise.
static void test_left_alone() {
  Fight f(true);
  f.p.hit(true, 3);
  for (int k = 0; k < 200; ++k) f.step(0);
  CHECK(f.p.state == PlayerState::Stand && f.longest > 38 && f.longest < 46, "down for %d frames", f.longest);
}

// Struck while he ducks, then let up with the foe still upon him.
static void test_struck_crouching() {
  for (const bool armed : {false, true})
    for (int tap = 2; tap < 14; ++tap) {
      Fight f(armed);
      for (int k = 0; k < 60; ++k) f.step(BTN_DOWN);
      f.p.hit(true, 3);
      f.step(BTN_DOWN);
      CHECK(f.p.sub == sub::HIT_CROUCH, "a crouching stagger");
      f.longest = f.down = 0;
      bool up = false;
      for (int k = 0; k < 300 && !up; ++k) {
        f.p.hit(true, 3);
        f.step(k % tap ? 0 : BTN_ATTACK);
        up = !is_down(f.p);
      }
      CHECK(up && f.longest <= LONGEST, "armed %d, a tap every %d: down for %d frames", armed, tap, f.longest);
    }
}

// Down held is his own choice, and no shelter.
static void test_no_shelter() {
  Fight f(true);
  f.p.hit(true, 3);
  int blows = 0;
  bool was = true;
  for (int k = 0; k < 300; ++k) {
    f.p.hit(true, 3);
    f.step(BTN_DOWN);
    const bool hurt = f.p.state == PlayerState::Hit;
    blows += hurt && !was;
    was = hurt;
  }
  CHECK(blows >= 3, "struck again as he stays down (%d)", blows);
}

int main() {
  test_attacking();
  test_ducking_swing();
  test_guarding();
  test_throwing();
  test_left_alone();
  test_struck_crouching();
  test_no_shelter();
  if (g_failures) { std::printf("%d failure(s)\n", g_failures); return 1; }
  std::printf("all passed\n");
  return 0;
}
