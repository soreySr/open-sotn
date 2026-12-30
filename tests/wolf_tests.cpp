// Checks of the wolf's changes, with made-up rooms, pictures and numbers: his
// body stays level as he turns into the wolf, whichever way he faces, and
// stays in one piece as he slides on turning back.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "requiem/framebuffer.h"
#include "requiem/game.h"
#include "requiem/game_tables.h"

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

static const Player& him(const Game& g) { return g.player(); }
static void run(Game& g, int frames, uint16_t held = 0) {
  for (int k = 0; k < frames; ++k) g.step(InputFrame{held});
}
static Room room_of(const std::vector<std::string>& rows) {
  std::string text = "name wolf\n---\n", err;
  for (const std::string& r : rows) text += r + "\n";
  Room r;
  CHECK(parse_room_text(text, r, err), "%s", err.c_str());
  return r;
}
// The same room seen in a mirror (slopes: the signs for the two directions).
static std::vector<std::string> mirrored(std::vector<std::string> rows) {
  const std::string one = "/\\abABwxyzWXYZ", other = "\\/ABabWXYZwxyz";
  for (std::string& r : rows) {
    std::reverse(r.begin(), r.end());
    for (char& c : r)
      if (const size_t at = one.find(c); at != std::string::npos) c = other[at];
  }
  return rows;
}
static std::vector<std::string> flat(int wide, int spawn) {
  std::vector<std::string> rows(12, "#" + std::string(size_t(wide - 2), '.') + "#");
  rows.front() = rows.back() = std::string(size_t(wide), '#');
  rows[10][size_t(spawn)] = 'P';
  return rows;
}
static void face(Game& g, bool left) {
  run(g, 10);
  run(g, 3, left ? BTN_LEFT : BTN_RIGHT);
  run(g, 20);
  CHECK(him(g).facing_left == left && him(g).contact.ground, "standing, turned %s", left ? "left" : "right");
}

// From the button to the landing after the hop, then a jump: on flat ground
// the hind legs are never higher than the front ones, and in the air (he
// changes there too) the body is as level.
static void test_level() {
  for (const bool in_air : {false, true})
    for (const bool left : {false, true}) {
      const char* const name = left ? "left" : "right";
      Game g;
      g.set_relics(Relics::for_testing());
      g.set_room(room_of(flat(40, 20)));
      face(g, left);
      if (in_air) run(g, 14, BTN_JUMP);
      CHECK(him(g).contact.ground != in_air, "%s: in the air %d", name, in_air);
      run(g, 1, BTN_WOLF);
      int f = 0, hop = 0;
      for (; f < 200 && him(g).sub != sub::WOLF_IDLE; ++f, run(g, 1)) {
        const WolfBody& w = him(g).wolf_body;
        const WolfBody::Pose& hind = w.pieces[WolfBody::HindLegs];
        hop += him(g).sub == sub::WOLF_FALL;
        CHECK(him(g).state == PlayerState::Wolf && w.angle == 0x800, "%s, air %d, frame %d: tilted %x", name, in_air, f, unsigned(w.angle));
        // (A piece's feet are 23 px under it, his own 25.)
        CHECK(fx_floor(hind.y) - fx_floor(him(g).y) == 2, "%s, air %d, frame %d: hind legs %d off", name, in_air, f, fx_floor(hind.y) - fx_floor(him(g).y));
        CHECK((fx_floor(hind.x) - fx_floor(him(g).x)) * (left ? 1 : -1) == 12, "%s, air %d, frame %d: and behind him", name, in_air, f);
        CHECK(w.pieces[WolfBody::Body].turn == 0 && w.pieces[WolfBody::Hip].turn == 0, "%s, air %d, frame %d: body turned", name, in_air, f);
      }
      CHECK(f < 200 && hop > 10, "%s, air %d: changed, hopped and landed (%d, %d)", name, in_air, f, hop);
    }
}

// Whatever he does as the wolf, and wherever, his pieces lie as they would in
// a mirror when he does it the other way.
static void test_mirror() {
  std::vector<std::string> slopes = flat(48, 4);
  slopes[8] = "#........./####\\...............................#";
  slopes[9] = "#......../######\\.....ab###BA..................#";
  slopes[10] = "#.P...../########\\..ab#######BA..wxyz##ZYXW....#";
  std::vector<std::string> ledges = flat(48, 4);
  ledges[8] = "#...........................######.............#";
  ledges[9] = "#..........#####.........#########.............#";
  ledges[10] = "#..P......########.....############....##......#";
  struct Way { const char* name; const std::vector<std::string>* rows; int every; };
  const Way ways[] = {{"slopes", &slopes, 47}, {"slopes, slowly", &slopes, 400}, {"ledges", &ledges, 31}, {"ledges, slowly", &ledges, 58}};
  for (const Way& way : ways) {
    Game one, two;
    one.set_relics(Relics::for_testing());
    two.set_relics(Relics::for_testing());
    one.set_room(room_of(*way.rows));
    two.set_room(room_of(mirrored(*way.rows)));
    const int wide = one.room().pixel_width();
    face(one, false);
    face(two, true);
    // The same place in the mirror, to the pixel.
    two.mutable_player().x = fx_from_int(wide - fx_floor(one.player().x));
    one.mutable_player().x = fx_from_int(fx_floor(one.player().x));
    int air = 0, apart = 0, f = 0;
    for (; f < 900 && fx_floor(one.player().x) < wide - 60; ++f) {
      const bool jump = f > 90 && f % way.every < 2, tap = f > 90 && f % 200 > 1 && f % 200 < 4;
      const uint16_t common = uint16_t((f == 0 ? BTN_WOLF : 0) | (jump ? BTN_JUMP : 0));
      const bool walk = f > 80 && !tap;
      run(one, 1, uint16_t(common | (walk ? BTN_RIGHT : 0)));
      run(two, 1, uint16_t(common | (walk ? BTN_LEFT : 0)));
      const Player &a = him(one), &b = him(two);
      // (Tiles have a first and a last pixel, so the two can part by a little;
      // where they have, there is nothing to compare.)
      if (a.sub != b.sub || a.wolf_mode != b.wolf_mode || fx_floor(a.y) != fx_floor(b.y) || std::abs(fx_floor(a.x) + fx_floor(b.x) - wide) > 1) {
        ++apart;
        continue;
      }
      if (a.contact.ground) continue;
      ++air;
      CHECK(a.wolf_body.angle >= 0x5E0 && a.wolf_body.angle <= 0xA80, "%s, frame %d: tilt %x", way.name, f, unsigned(a.wolf_body.angle));
      CHECK(std::abs(a.wolf_body.angle - b.wolf_body.angle) <= 0x20, "%s, frame %d: tilt %x and %x", way.name, f, unsigned(a.wolf_body.angle), unsigned(b.wolf_body.angle));
    }
    std::printf("  %s: %d frames, %d in the air, %d apart\n", way.name, f, air, apart);
    CHECK(air > 20, "%s: in the air %d of %d", way.name, air, f);
  }
}

// Turning back at a dash he slides on: his front legs (red) and the rest
// (green, hind legs) keep their distance until he is himself again.
constexpr uint32_t kFront = 0xFFFF0000u, kHind = 0xFF00FF00u;
static void fill(const std::string& id, int v) {
  for (GameTableBase* t : game_tables())
    if (t->id() == id) { t->set(std::vector<long long>(t->ints(), v)); return; }
  std::printf("no table %s\n", id.c_str());
  std::exit(1);
}
static PlayerAnimData pictures() {
  PlayerAnimData d;
  d.anims.resize(0x100, {{4, 1}, {0, 0}});
  d.anims[size_t(Anim::FormChange)] = {{4, 0}, {0, 0}};
  for (int a = 0xDE; a <= 0xEF; ++a) d.anims[size_t(a)] = {{4, 3}, {0, 0}};
  d.frames = {{0, 0, 0, 0}, {-4, -8, 8, 33}};
  d.pictures.resize(2);
  d.pictures[1] = {8, 33, std::vector<uint32_t>(8 * 33, 0xFFFFFFFFu), {}};
  d.wolf_frames.resize(90);
  const auto part = [](int y, int h, uint32_t c) {
    PlayerAnimData::Part p;
    p.box = {-3, int16_t(y), 6, int16_t(h)};
    p.picture = {6, h, std::vector<uint32_t>(size_t(6 * h), c), {}};
    return p;
  };
  d.wolf_frames[2] = {part(3, 20, kHind)};    // hind legs, 2 px lower than the front
  d.wolf_frames[3] = {part(5, 20, kFront)};
  return d;
}
// How far the hind legs are behind the front ones in the picture, row by row
// (the ripple moves a whole row): the least and the most. False: none seen.
static bool distance(const Game& g, int& least, int& most, int& rows) {
  Framebuffer fb(ORIGINAL_SCREEN_W, SCREEN_H);
  g.render(fb);
  least = 9999, most = -9999, rows = 0;
  for (int y = 0; y < fb.height(); ++y) {
    int front = -1, hind = -1;
    for (int x = fb.width() - 1; x >= 0; --x) {
      if (fb.get(x, y) == kFront) front = x;
      if (fb.get(x, y) == kHind) hind = x;
    }
    if (front < 0 || hind < 0) continue;
    ++rows;
    least = std::min(least, front - hind), most = std::max(most, front - hind);
  }
  return rows > 0;
}
static void test_turning_back() {
  for (const char* t : {"wolf_body.hind_run", "wolf_body.hind_walk", "wolf_body.hind_leap", "wolf_body.hind_fall"}) fill(t, 2);
  const PlayerAnimData data = pictures();
  for (const bool power : {false, true})
    for (const bool left : {false, true})
      for (const bool leap : {false, true}) {
        char name[60];
        std::snprintf(name, sizeof name, "%s%s%s", left ? "left" : "right", power ? ", power" : "", leap ? ", leaping" : "");
        const uint16_t on = left ? BTN_LEFT : BTN_RIGHT;
        Game g;
        Relics r = Relics::for_testing();
        r.power_of_wolf = power;
        g.set_relics(r);
        g.set_view_width(ORIGINAL_SCREEN_W);
        g.set_debug_overlay(false);
        g.set_room(room_of(flat(120, left ? 100 : 20)));
        g.mutable_player().anim.data = &data;
        face(g, left);
        run(g, 1, BTN_WOLF);
        run(g, 100);
        run(g, 2, on), run(g, 2), run(g, 90, on);
        CHECK(him(g).wolf_mode == sub::WOLF_RUNNING, "%s: dashing (%d)", name, him(g).wolf_mode);
        if (leap) run(g, 1, uint16_t(on | BTN_JUMP)), run(g, 6, on);
        const int from = fx_floor(him(g).x);
        const auto gap = [&] {
          const WolfBody& w = him(g).wolf_body;
          return fx_floor(w.from_x) - fx_floor(w.pieces[WolfBody::HindLegs].x);
        };
        const int before = gap();
        run(g, 1, BTN_WOLF);
        int f = 0;
        for (; f < 120 && him(g).state == PlayerState::UnmorphWolf; ++f, run(g, 1)) {
          if (!g.transform_fx().rippling()) continue;
          int least, most, rows;
          CHECK(distance(g, least, most, rows), "%s, frame %d: the wolf is seen", name, f);
          CHECK(least == before && most == before && rows >= 15, "%s, frame %d: %d to %d apart in %d rows, %d before", name, f, least, most, rows, before);
        }
        const int slid = std::abs(fx_floor(him(g).x) - from);
        CHECK(f > 40 && f < 120 && slid > 20, "%s: himself again after %d frames, %d px on", name, f, slid);
      }
}

int main() {
  test_level();
  test_mirror();
  test_turning_back();
  if (g_failures) std::printf("%d failures\n", g_failures);
  else std::printf("all wolf tests passed\n");
  return g_failures != 0;
}
