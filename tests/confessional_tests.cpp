// The Royal Chapel's confessional: a ghost that Alucard gets up from fades
// out and stays away, whenever he gets up, and the blades and splinters a
// wicked one sends through the screen pass behind its curtain. The places,
// animations and pictures here are made up for the test.
#include <cstdio>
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

enum Who { PRIEST, PENITENT };
constexpr int kChairX[2] = {96, 160};
constexpr uint32_t kCurtain = rgb(120, 40, 50), kFoe = rgb(140, 150, 170);  // the stand-ins' colours
constexpr int kLeft[2] = {150, 60}, kGathered = 14, kDrawn = 44, kTop = 122;  // the curtains

static void set_table(const char* id, const std::vector<long long>& v) {
  for (GameTableBase* t : game_tables())
    if (std::string(t->id()) == id) {
      CHECK(t->set(v), "%s holds %zu", id, t->ints());
      return;
    }
  CHECK(false, "no table %s", id);
}

static void set_tables() {
  // Walking and praying go round; leaving is held; sitting down to do harm ends.
  std::vector<long long> anims{8, 1, 8, 2, 0, 0, 16, 3, 0, 0, 16, 4, 255, 0, 16, 5, 255, 0};
  anims.resize(148);
  set_table("dai.confess_anims", anims);
  set_table("dai.confess_anim_of", {1000, 1006, 1010, 1014, 1000, 1006, 1010, 1014});
  set_table("dai.confess_feet", {0, 16, 0, 4});
  set_table("dai.confess_seat", {0, 16, 0, 0, 4, 0, -8, 0});
  set_table("dai.confess_blade_at", {180, 140, 156, 180, 150, 156, 180, 160, 156, 180, 170, 156, 70, 150, 96});
  std::vector<long long> ghosts;
  for (int who : {PRIEST, PENITENT})
    for (long long v : {kLeft[who], kLeft[who] + kGathered, kLeft[who] + kDrawn, who ? 0x4000 : -0x4000, who ? 100 : 140, 2, 0, 0}) ghosts.push_back(v);
  set_table("dai.confess_ghosts", ghosts);
}

// A visit to the room of the two chairs, whose ghosts are kind or wicked as asked.
struct Visit {
  Game g;
  Who who;

  static Room room(int other_draws, int chair_y) {
    std::string text = "---\n";
    for (int y = 0; y < 16; ++y) {
      std::string row(16, y == 0 || y >= 12 ? '#' : '.');
      row.front() = row.back() = '#';
      if (y == 11) row[8] = 'P';
      text += row + "\n";
    }
    Room r;
    std::string err;
    CHECK(parse_room_text(text, r, err), "%s", err.c_str());
    r.id = "dai_91";
    r.stage = "dai";
    // Chairs out of his reach, each taking one of the draws that make a ghost kind or wicked.
    for (int k = 0; k < other_draws; ++k) r.objects.push_back({"chair", 20 + k, 40, 0x101});
    r.objects.push_back({"chair", kChairX[PRIEST], chair_y, 0x101});
    r.objects.push_back({"chair", kChairX[PENITENT], chair_y, 0x202});
    return r;
  }
  const Enemy* ghost() const {
    for (const Enemy& e : g.enemies())
      if (e.kind == EnemyKind::ConfessionalGhost && e.turn == kChairX[who]) return &e;
    return nullptr;
  }
  int count(EnemyKind k) const {
    int n = 0;
    for (const Enemy& e : g.enemies()) n += e.kind == k && !e.gone;
    return n;
  }
  bool sitting() const { return g.player().state == PlayerState::Stand && g.player().sub == sub::CHAIR_SIT; }
  // Its picture is on the screen (a shade below 0 is drawn unshaded).
  bool seen() const { return ghost() && ghost()->frame > 0 && ghost()->opacity != 0; }

  Visit(Who w, bool wicked) : who(w) {
    int y = 0;
    {
      Game probe;
      probe.set_world({room(0, 0)}, 0);
      for (int k = 0; k < 5; ++k) probe.step(InputFrame{0});
      y = fx_floor(probe.player().y);
    }
    bool found = false;
    for (int n = 0; n < 12 && !found; ++n) {
      g.set_world({room(n, y)}, 0);
      g.set_view_width(ORIGINAL_SCREEN_W);
      g.step(InputFrame{0});
      found = ghost() && bool(ghost()->params & 0x100) == wicked;
    }
    CHECK(found, "a ghost of the kind asked for");
  }
  void sit() {
    // The disc's way: he has sat down once the animation of it has ended.
    static const PlayerAnimData kSits = [] {
      PlayerAnimData d;
      d.anims.resize(0x100);
      for (const Anim a : {Anim::ChairLean, Anim::ChairUpright}) d.anims[size_t(a)] = {{12, 0}, {0xFFFF, 0}};
      return d;
    }();
    const_cast<Player&>(g.player()).anim.data = &kSits;
    for (int f = 0; f < 200 && std::abs(fx_floor(g.player().x) - kChairX[who]) > 2; ++f)
      g.step(InputFrame{uint16_t(fx_floor(g.player().x) < kChairX[who] ? BTN_RIGHT : BTN_LEFT)});
    g.step(InputFrame{0});
    g.step(InputFrame{0});
    for (int f = 0; f < 60 && !sitting(); ++f) g.step(InputFrame{uint16_t(f ? 0 : BTN_UP)});
    CHECK(sitting(), "he sits (who %d)", who);
    CHECK(g.player().anim.anim == Anim::ChairLean && g.player().facing_left == (who == PENITENT),
          "who %d: leaning back, toward the other seat", who);
  }
  void stand() {
    for (int f = 0; f < 30 && sitting(); ++f) g.step(InputFrame{uint16_t(who ? BTN_RIGHT : BTN_LEFT)});
    CHECK(!sitting(), "he is up (who %d)", who);
  }
};

// Up from the chair `after` frames into its coming: it only ever fades from
// then on, is gone, and stays away, also when he sits down once more.
static void test_getting_up(Who who, bool wicked, int after) {
  Visit v(who, wicked);
  v.sit();
  for (int f = 0; f < 600 && !v.seen(); ++f) v.g.step(InputFrame{0});
  CHECK(v.seen(), "who %d: it comes", who);
  for (int f = 0; f < after; ++f) v.g.step(InputFrame{0});
  v.stand();
  int shade = 256, brighter = 0, frames = 0;
  bool was_gone = false, back = false;
  for (int f = 0; f < 1200; ++f) {
    v.g.step(InputFrame{0});
    const Enemy* e = v.ghost();
    if (!e) break;
    const int now = !v.seen() ? 0 : e->opacity < 0 ? 128 : e->opacity;
    if (!wicked && now > shade) ++brighter;
    back |= was_gone && now;
    if (!now && !was_gone) {
      was_gone = true;
      frames = f;
    }
    shade = now;
  }
  CHECK(was_gone, "who %d, wicked %d, up after %d: it never went", who, wicked, after);
  CHECK(!back, "who %d, wicked %d, up after %d: it came back after %d frames", who, wicked, after, frames);
  CHECK(!brighter, "who %d, up after %d: brighter again in %d frames", who, after, brighter);
  CHECK(!v.seen(), "who %d, wicked %d, up after %d: still there", who, wicked, after);
  v.sit();
  bool again = false;
  for (int f = 0; f < 400; ++f) {
    v.g.step(InputFrame{0});
    again |= v.seen();
  }
  CHECK(!again, "who %d, wicked %d, up after %d: there when he sits down again", who, wicked, after);
  // Out of the room and in again, there is a new one.
  v.g.jump_to_room(0);
  v.g.step(InputFrame{0});
  v.sit();
  for (int f = 0; f < 300 && !again; ++f) {
    v.g.step(InputFrame{0});
    again |= v.seen();
  }
  CHECK(again, "who %d, wicked %d: it comes on the next visit", who, wicked);
}

// He stays: the blades and the splinters pass behind the drawn curtain, and
// show where they are clear of it; then the ghost is gone for good.
static void test_blades(Who who) {
  Visit v(who, true);
  v.sit();
  Framebuffer fb(ORIGINAL_SCREEN_W, 240);
  int crossed = 0, over = 0, clear = 0, lost = 0, chips = 0, drawn_curtain = 0;
  bool was_seen = false, gone = false, back = false;
  for (int f = 0; f < 1600; ++f) {
    v.g.step(InputFrame{0});
    const Enemy* e = v.ghost();
    if (!e) break;
    if (was_seen && !v.seen()) gone = true;
    back |= gone && v.seen();
    was_seen |= v.seen();
    if (!v.count(EnemyKind::ConfessionalBlade)) continue;
    v.g.render(fb);
    // Where room (0, 0) is in the picture: found by the curtain's own corner.
    const int ox = (fb.width() - ORIGINAL_SCREEN_W) / 2;
    static int oy = 1000;
    for (int y = 0; oy == 1000 && y < fb.height(); ++y)
      if ((fb.get(kLeft[who] + ox + 1, y) | 0xFF000000u) == (kCurtain | 0xFF000000u)) oy = y - kTop;
    if (oy == 1000) { CHECK(false, "no curtain in the picture"); return; }
    const int right = e->aux_state;
    drawn_curtain = std::max(drawn_curtain, right - kLeft[who]);
    for (const Enemy& b : v.g.enemies()) {
      const bool chip = b.kind == EnemyKind::ConfessionalChip;
      if (b.gone || b.age == 0 || (!chip && b.kind != EnemyKind::ConfessionalBlade)) continue;
      const int x = fx_floor(b.x), y = fx_floor(b.y);
      if (y < kTop + 6 || y >= kTop + 58) continue;
      if (x > kLeft[who] + 2 && x < right - 2) {
        ++crossed;
        chips += chip;
        over += (fb.get(x + ox, y + oy) | 0xFF000000u) != (kCurtain | 0xFF000000u);
      } else if (!chip && b.step > 0) {
        const int tip = who ? x + 12 : x - 12;
        if (tip > kLeft[who] - 2 && tip < right + 2) continue;
        ++clear;
        lost += (fb.get(tip + ox, y + oy) | 0xFF000000u) == (kCurtain | 0xFF000000u);
      }
    }
  }
  CHECK(drawn_curtain == kDrawn, "who %d: the curtain is drawn (%d)", who, drawn_curtain);
  CHECK(crossed > 20 && chips > 0, "who %d: they cross it (%d, %d splinters)", who, crossed, chips);
  CHECK(!over, "who %d: in front of the curtain %d times of %d", who, over, crossed);
  CHECK(!lost, "who %d: the curtain where it isn't, %d of %d", who, lost, clear);
  CHECK(gone && !back && !v.seen(), "who %d: gone for good after its blades (%d %d)", who, gone, back);
  CHECK(!v.count(EnemyKind::ConfessionalBlade), "who %d: the blades are gone", who);
}

int main() {
  set_tables();
  for (const Who who : {PRIEST, PENITENT})
    for (const bool wicked : {false, true})
      for (const int after : {0, 7, 40, 90, 160, 300}) test_getting_up(who, wicked, after);
  test_blades(PRIEST);
  test_blades(PENITENT);
  if (g_failures) { std::printf("%d check(s) failed\n", g_failures); return 1; }
  std::printf("all confessional tests passed\n");
  return 0;
}
