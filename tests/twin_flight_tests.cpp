// The laboratory's twin boss fight played through the whole game, with an
// eye on the picture: whatever the two do in the air (the flyer's own passes,
// the lift with its partner, the drop) neither may go out of sight over the
// top or the bottom (the owner, Dec 29 2026). The room is made up, as tall
// and wide as the fight's own; the bosses are the stand-ins.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "requiem/enemy.h"
#include "requiem/framebuffer.h"
#include "requiem/game.h"
#include "requiem/room.h"
#include "requiem/twin_boss.h"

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

static Room arena() {
  std::string text = "name t\n---\n";
  for (int y = 0; y < 32; ++y) {
    std::string row(64, y >= 28 ? '#' : '.');
    row[0] = row[63] = '#';
    if (y == 27) row[32] = 'P';
    text += row + "\n";
  }
  Room r;
  std::string err;
  CHECK(parse_room_text(text, r, err), "%s", err.c_str());
  r.stage = "nz0";
  r.id = "nz0_90";
  Room::Object o;
  o.name = "boss_fight_manager";
  o.x = 520;
  o.y = 400;
  r.objects.push_back(o);
  return r;
}

enum class Legs { Stand, Jump };
enum class Left { Both, GroundOnly, FlyerOnly };

struct Seen {
  int lifts = 0;
  int least_ground = 999, least_flyer = 999;  // the fewest rows of each on show in flight
  int lift_top = 999;                         // the highest screen row of the flyer while it carries
  int aim_top = 999, aim_low = -999;          // and once the climb is over
  bool side = true;                           // both within the picture's sides while carried
  bool points_down = false;                   // the weapon down before the drop
};

static Enemy* find(const Game& g, EnemyKind k) {
  for (const Enemy& e : g.enemies())
    if (!e.gone && e.kind == k) return const_cast<Enemy*>(&e);
  return nullptr;
}

static Seen fight(Aspect shape, int at, Legs legs, Left who, bool rage, int frames) {
  Game g;
  g.set_aspect(shape);
  g.set_room(arena());
  Seen s;
  bool was_carried = false;
  int struck = -200;
  for (int k = 0; k < frames; ++k) {
    Player& p = const_cast<Player&>(g.player());
    p.x = fx_from_int(at);
    g.status_mut().hp = g.status_mut().hp_max;
    Enemy* ground = find(g, EnemyKind::TwinGround);
    Enemy* flyer = find(g, EnemyKind::TwinFlyer);
    if (k == 60) {
      if (who == Left::GroundOnly && flyer) flyer->hp = 0, flyer->defeated = true;
      if (who == Left::FlyerOnly && ground) ground->hp = 0, ground->defeated = true;
      if (rage && flyer) flyer->hp = flyer->max_hp / 2 - 1;
    }
    // Struck, it is thrown up: once to start the fight, then whenever it is near enough for a blow.
    if (ground && k >= 10 && k - struck >= 150 && (struck == -200 || std::abs(fx_floor(ground->x) - at) < 90)) ground->hit_flags = 1, struck = k;
    InputFrame in;
    if (legs == Legs::Jump && k % 50 < 30) in.held = BTN_JUMP;
    g.step(in);

    ground = find(g, EnemyKind::TwinGround);
    flyer = find(g, EnemyKind::TwinFlyer);
    // A player who isn't by the bosses at the start hasn't got them in the picture yet.
    if (k < 600) continue;
    auto rows = [&](const Enemy& e) {
      const Rect b = e.body();
      const int y0 = b.y - g.camera_y(), y1 = y0 + b.h;
      return std::min(y1, PLAY_BOTTOM) - std::max(y0, PLAY_TOP);
    };
    auto inside = [&](const Enemy& e) {
      const Rect b = e.body();
      return b.x + b.w > g.view_x() && b.x < g.view_x() + g.view_width();
    };
    if (ground && !ground->defeated && fx_floor(ground->y) < TwinArena{}.floor_y) s.least_ground = std::min(s.least_ground, rows(*ground));
    if (flyer && !flyer->defeated) s.least_flyer = std::min(s.least_flyer, rows(*flyer));
    const bool carried = ground && flyer && flyer->step == 9 && flyer->step_s >= 2 && flyer->step_s <= 3;
    if (carried) {
      if (!was_carried) ++s.lifts;
      const int row = fx_floor(flyer->y) - g.camera_y();
      s.lift_top = std::min(s.lift_top, row);
      if (flyer->step_s == 3) {
        s.aim_top = std::min(s.aim_top, row), s.aim_low = std::max(s.aim_low, row);
        s.points_down |= ground->frame == twin_pose::P_PLUNGE;
      }
      s.side &= inside(*ground) && inside(*flyer);
      CHECK(fx_floor(ground->y) - fx_floor(flyer->y) == twin_tuning::CARRY_BELOW, "it hangs under the flyer (frame %d)", k);
    }
    was_carried = carried;
  }
  return s;
}

static void test_in_view() {
  int lifts = 0, fewest_ground = 999, fewest_flyer = 999;
  // The options' two shapes, a phone held sideways ("fit"), and a very wide window.
  for (const Aspect shape : {Aspect{4, 3}, Aspect{16, 9}, Aspect{2556, 1179}, Aspect{21, 9}})
    for (const int at : {100, 512, 900})
      for (const Legs legs : {Legs::Stand, Legs::Jump})
        for (const Left who : {Left::Both, Left::GroundOnly, Left::FlyerOnly})
          for (const bool rage : {false, true}) {
            if (who == Left::GroundOnly && rage) continue;
            const Seen s = fight(shape, at, legs, who, rage, 3600);
            lifts += s.lifts;
            fewest_ground = std::min(fewest_ground, s.least_ground), fewest_flyer = std::min(fewest_flyer, s.least_flyer);
            char what[96];
            std::snprintf(what, sizeof what, "shape %d:%d at %d %s left %d rage %d", shape.num, shape.den, at,
                          legs == Legs::Jump ? "jumping" : "standing", int(who), int(rage));
            if (who != Left::FlyerOnly) CHECK(s.least_ground >= 16, "%s: %d rows of the ground boss", what, s.least_ground);
            if (who != Left::GroundOnly) CHECK(s.least_flyer >= 6, "%s: %d rows of the flyer", what, s.least_flyer);
            if (who != Left::Both || !s.lifts) continue;
            CHECK(s.lift_top >= 14, "%s: carried up to row %d", what, s.lift_top);
            CHECK(s.side, "%s: carried out of the side of the picture", what);
            CHECK(s.points_down, "%s: the weapon points down before the drop", what);
            if (legs == Legs::Stand)
              CHECK(s.aim_top >= 14 && s.aim_low < 16, "%s: the original's row 16 ends the climb (%d to %d)", what, s.aim_top,
                    s.aim_low);
          }
  CHECK(lifts >= 30, "the lift was seen often enough (%d)", lifts);
  std::printf("%d lifts; at least %d rows of the ground boss and %d of the flyer on show in the air\n", lifts, fewest_ground,
              fewest_flyer);
}

int main() {
  test_in_view();
  if (!g_failures) std::printf("all twin flight tests passed\n");
  return g_failures ? 1 : 0;
}
