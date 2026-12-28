// Checks of the normal castle's last small details, with made-up rooms,
// scripts and numbers: the view and the balloons in the talk after the
// Hippogryph, the bridge in the Clock Tower, the stone he breaks out of,
// the stomps and dust of his landings, what shows on him as Death robs him and
// as the castle's door lets him in, and the faerie's song.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "requiem/cutscene.h"
#include "requiem/framebuffer.h"
#include "requiem/game.h"
#include "requiem/game_tables.h"
#include "requiem/hip_meeting.h"
#include "requiem/hippogryph.h"
#include "requiem/hero_effects.h"
#include "requiem/scenery.h"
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

static int px(const Game& g) { return fx_floor(g.player().x); }
static void run(Game& g, int frames, uint16_t held = 0) {
  for (int k = 0; k < frames; ++k) g.step(InputFrame{held});
}
static GameTableBase* table(const char* id) {
  for (GameTableBase* t : game_tables())
    if (std::string(t->id()) == id) return t;
  std::printf("no table %s\n", id);
  std::exit(1);
}
// A hall `wide` by `high` tiles with a floor and ends, him on the floor at tile `at`.
static Room hall(int wide, int high, int at) {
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

// ---- the talk after the Hippogryph ----

static void test_hip_view() {
  using M = HipMeeting;
  const CutsceneData data;
  M m;
  uint32_t flags = 0;
  m.spawn(M::kGuideId, 0, 0);
  for (int k = 0; k < 50; ++k) m.update(100, true, 0, flags, false, data);
  CHECK(!m.hold && m.lead == M::kLeadAlone, "he is left alone while the prize lies there");
  int x = 200, last = m.lead, most = 0;
  for (int k = 0; k < 200 && m.guide_step < 2; ++k, x += 2) {
    m.update(x, false, 0, flags, false, data);
    if (x <= M::kLeadFromX) CHECK(m.lead == M::kLeadAlone, "nothing yet at %d", x);
    most = std::max(most, std::abs(m.lead - last));
    last = m.lead;
  }
  CHECK(m.stop_x == M::kStopX && most == 1 && m.lead > 64, "in his place, the view a pixel a frame behind (%d)", m.lead);
  for (int k = 0; k < 64; ++k) m.update(M::kStopX, false, 0, flags, false, data);
  CHECK(m.lead == 64 && m.hold, "it goes on until he stands at 64 (%d)", m.lead);
  flags |= M::F_RELEASE;
  int back = 0;
  while (m.guide && back < 500) {
    m.update(M::kStopX, false, 0, flags, false, data);
    if (m.guide) CHECK(m.hold && !m.pad, "held while it comes back");
    ++back;
  }
  CHECK(back == 65 && m.lead == M::kLeadAlone && !m.hold, "back in 64 frames, then he is let go (%d)", back);
}

static void test_balloons() {
  using M = HipMeeting;
  using Balloon = M::Balloon;
  const CutsceneData data;
  uint32_t flags = 0;
  M m;
  m.spawn(M::kMariaId, 0, 100);
  M alone = m;
  m.spawn(M::kBalloonId + M::Trevor, 0, 0);
  CHECK(!m.balloons[M::Richter].shown() && m.balloons[M::Trevor].shown(), "the one asked for");
  int frames = 0;
  std::vector<int> opened(Balloon::kPieces, -1), gone(Balloon::kPieces, -1);
  while (m.balloons[M::Trevor].shown() && frames < 1000) {
    m.update(0, false, 0, flags, false, data);
    alone.update(0, false, 0, flags, false, data);
    CHECK(m.hash() == alone.hash(), "nothing of it in the hash");
    ++frames;
    for (int n = 0; n < Balloon::kPieces; ++n) {
      const Balloon::Size s = m.balloons[M::Trevor].piece(n);
      const int full = n < 2 ? 4 : n == 2 ? 8 : 16, high = n == 3 ? 20 : full;
      CHECK(s.w >= 0 && s.w <= full && s.h <= high, "piece %d is %d x %d", n, s.w, s.h);
      if (s.w == full && s.h == high && opened[size_t(n)] < 0) opened[size_t(n)] = frames;
      if (!s.w && opened[size_t(n)] >= 0 && gone[size_t(n)] < 0) gone[size_t(n)] = frames;
    }
  }
  CHECK(frames == Balloon::kGone, "%d frames", frames);
  for (int n = 0; n < Balloon::kPieces; ++n)
    CHECK(opened[size_t(n)] == 8 * (n + 1) && gone[size_t(n)] == 224 + 8 * (4 - n), "piece %d open at %d, gone at %d", n, opened[size_t(n)], gone[size_t(n)]);
  m.spawn(M::kBalloonId, 0, 0);
  m.update(0, false, 0, flags, true, data);
  CHECK(!m.balloons[M::Richter].shown(), "skipped, it goes");
}

// The whole scene: the prize falls, he takes it, Maria comes and goes.
static void test_hip_scene() {
  CutsceneData d;
  const uint32_t script = 0x80181D5C, events = 0x80182000;
  std::vector<uint8_t> bytes = {12, 0x82, 0, 0, 0, 16, 0};
  for (uint8_t bit = 2; bit <= 13; ++bit) { bytes.push_back(17); bytes.push_back(bit); }
  bytes.push_back(18);
  bytes.push_back(0);
  d.segments.push_back({script, bytes});
  d.segments.push_back({events, {0, 1, 0, 1, 0x2B, 0, 0, 0, 0, 0, 1, 0, 2, 0x2C, 0x10, 0, 0x0B, 0,
                                 0, 1, 0, 3, 0x2D, 0, 0, 0, 0, 0xFF, 0xFF}});
  d.scripts.push_back(script);
  d.speakers.push_back({0x258, 0x1A1, {}});
  d.sweep.assign(72, 40);
  Room r = hall(32, 16, 4);
  r.id = "bo5_00";
  r.stage = "bo5";
  r.objects.push_back({"hippogryph", 490, 200, 0});  // (the boss, too far off to stir)
  GameTableBase* const places = table("bo5.balloon_places");
  std::vector<long long> at(places->ints(), 0);
  for (size_t k = 0; k < at.size(); k += 2) { at[k] = 40 + 20 * int(k % 8) / 2; at[k + 1] = 60; }
  Game g;
  g.set_view_width(ORIGINAL_SCREEN_W);
  g.set_cutscene("bo5", d);
  g.set_world({r}, 0);
  for (int k = 0; k < 600 && px(g) < 330; ++k) g.step(InputFrame{BTN_RIGHT});  // the boss is there, and hasn't seen him
  Enemy end = make_enemy(EnemyKind::Hippogryph, 40, 60);  // another at its very last moment
  end.step = 36;
  end.step_s = 8;
  end.hitbox_state = 0;
  g.add_entity(end);
  run(g, 5);
  CHECK(g.dialogue().active, "its prize is out and the script runs");
  int f = 0, least = 1000, drawn = 0;
  bool led = false, back = false, let_go = false;
  Framebuffer with(ORIGINAL_SCREEN_W, SCREEN_H), without(ORIGINAL_SCREEN_W, SCREEN_H);
  for (; f < 3000 && !let_go; ++f) {
    const bool guided = g.hip_meeting().guide && g.hip_meeting().guide_step > 0;
    g.step(InputFrame{uint16_t(guided ? BTN_RIGHT | BTN_JUMP : px(g) > 250 ? BTN_LEFT : 0)});
    led |= guided;
    let_go = led && !g.hip_meeting().guide;
    back |= g.hip_meeting().guide_step == 3;
    if (led) least = std::min(least, px(g) - g.camera_x());
    if (f % 20) continue;
    const uint64_t before = g.state_hash();
    places->set({});
    g.render(without);
    places->set(at);
    g.render(with);
    drawn += !std::equal(with.data(), with.data() + ORIGINAL_SCREEN_W * SCREEN_H, without.data());
    CHECK(g.state_hash() == before, "drawing leaves the scene alone");
  }
  CHECK(led && let_go && back, "led in and let go in %d frames", f);
  CHECK(least == 64 && px(g) - g.camera_x() == 128, "the view takes them both in, and comes back (%d, %d)", least, px(g) - g.camera_x());
  CHECK(drawn >= 5, "a balloon seen in %d pictures", drawn);
  CHECK(!g.hip_meeting().here && g.castle_flags().has(UpperFlag::MetMariaHip), "she is gone, and remembered");
  places->set({});
}

// ---- the Clock Tower's bridge ----

// A section that falls to the bottom of the pit shows only down to the line
// across it, however deep it lies.
static void test_bridge_cut() {
  constexpr int kX = 200, kY = 0x490, kLine = 0x4CF;
  GameTableBase *const places = table("nz1.bridge_places"), *const fallen = table("nz1.bridge_fallen");
  std::vector<long long> at(places->ints(), -4000), down(fallen->ints(), 0);
  at[0] = kX;
  at[1] = kY;
  down[0] = kX;
  down[1] = 0x4C0;
  places->set(at);
  fallen->set(down);
  Room r = hall(32, 84, 4);
  r.id = "nz1_10";
  r.stage = "nz1";
  r.spawn_tx = kX / 16;
  r.spawn_ty = kY / 16 - 2;
  for (int x = 0; x < r.width; ++x) r.codes[size_t(kY / 16) * size_t(r.width) + size_t(x)] = col::BLOCK;
  Tileset plain;
  plain.pixels.assign(256, rgb(10, 10, 10) | 0xFF000000u);
  r.tiles = &plain;
  r.fg.assign(r.codes.size(), 0);
  r.objects.push_back({"bridge_trigger", kX, kY, 0});
  const uint32_t colour = rgb(0, 255, 0);
  auto sprites = std::make_unique<StageSprites>();
  StageSprites::Set s;
  s.sprites.frames.resize(2);
  ObjectSprites::Part part;
  part.x = -32; part.y = -32; part.w = 64; part.h = 64;
  part.pixels.assign(64 * 64, colour);
  s.sprites.frames[1].push_back(part);
  sprites->sets.push_back(std::move(s));
  Game g;
  g.set_view_width(ORIGINAL_SCREEN_W);
  g.set_world({r}, 0);
  g.set_stage_sprites(std::move(sprites));
  g.set_debug_overlay(false);
  run(g, 200);
  const auto section = [&]() -> const Mechanism* {
    for (const Mechanism& m : g.mechanisms().list)
      if (m.kind == Mechanism::Kind::CtBridge) return &m;
    return nullptr;
  };
  CHECK(section() && fx_floor(section()->y) == 0x4C0, "stood on, it fell (%d)", section() ? fx_floor(section()->y) : -1);
  Framebuffer fb(ORIGINAL_SCREEN_W, SCREEN_H);
  g.render(fb);
  int above = 0, below = 0;
  for (int y = 0; y < SCREEN_H; ++y)
    for (int x = 0; x < ORIGINAL_SCREEN_W; ++x) {
      const uint32_t c = fb.get(x, y);
      if (green(c) > 40 && !red(c) && !blue(c)) ++(y + g.camera_y() < kLine ? above : below);
    }
  CHECK(above > 1000 && below == 0, "%d of its pixels above the line, %d below", above, below);
  places->set({});
  fallen->set({});
}

// ---- breaking out of stone ----

constexpr int kShellRow = maker::SHELL * 6;

static void fill_effect_tables(bool on) {
  for (GameTableBase* t : game_tables()) {
    const std::string id = t->id();
    std::vector<long long> v(t->ints(), id == "hero.smoke_size" ? 0x40 : 0);
    if (id == "hero.effect_makers") { v[kShellRow] = 32; v[kShellRow + 1] = v[kShellRow + 2] = 1; v[maker::BURST * 6] = 2; v[maker::BURST * 6 + 1] = 5; v[maker::BURST * 6 + 2] = 1; }
    if (id == "hero.stone_cracks")
      for (size_t k = 0; k < v.size(); ++k) v[k] = (long long)(k * 3);
    if (id == "hero.effect_makers" || id == "hero.stone_cracks" || id.starts_with("hero.smoke_")) t->set(on ? v : std::vector<long long>{});
  }
}
static int dots(const HeroEffects::Statue& s) {
  return int(std::count_if(s.cracks.begin(), s.cracks.end(), [](uint64_t squares) { return squares != 0; }));
}
static Game stone_game(int look) {
  Game g;
  g.set_room(hall(30, 14, 8));
  run(g, 10);
  g.mutable_player().petrify(4, look, false);
  for (int k = 0; k < 200 && g.player().anim.anim == Anim::HitAir; ++k) run(g, 1);
  return g;
}

static void test_statue() {
  {  // a dot's number: its row in the square, then its column, in pairs right first
    HeroEffects::Statue s;
    CHECK(!s.cracked(20, 30), "whole");
    for (const int dot : {0x00, 0x21, 0x7E, 0xFF}) {
      s.cracks = {};
      s.cracks[size_t(dot)] = uint64_t(1) << (1 * 8 + 2);  // third square across, second down
      const int u = 32 + ((dot >> 1) & 7) * 2 + (dot & 1 ? 0 : 1), v = 16 + (dot >> 4);
      int hits = 0;
      for (int y = 0; y < 90; ++y)
        for (int x = 0; x < 140; ++x) hits += s.cracked(x, y);
      CHECK(hits == 1 && s.cracked(u - 4, v - 1), "dot %02x is one pixel, at %d, %d of the sheet", dot, u, v);
    }
  }
  for (const int roll : {1, 2, 0}) {  // the three statues
    fill_effect_tables(true);
    Game g = stone_game(roll);
    std::vector<uint64_t> hashes;
    const Player& p = g.player();
    CHECK(p.land_sound == sfx::WALL_DEBRIS_B, "down with a thud");
    const auto& all = g.hero_effects().statues;
    CHECK(all.size() == 1 && !all[0].broken && dots(all[0]) == 0 && all[0].look == p.stone_look, "a statue, whole");
    int taps = 0;
    size_t squares = 0;
    std::vector<int> sounds;
    for (; taps < 4; ++taps) {
      g.take_sound_events();
      run(g, 1, BTN_LEFT);
      hashes.push_back(g.state_hash());
      if (p.state != PlayerState::Stone) break;
      CHECK(int(dots(all[0])) <= taps * 8, "the first dot comes the frame after");
      for (int k = 0; k < 20; ++k) { run(g, 1, k == 3 ? BTN_RIGHT : 0); hashes.push_back(g.state_hash()); }
      CHECK(dots(all[0]) == 8 * (taps + 1), "%d dots after %d taps", dots(all[0]), taps + 1);
    }
    CHECK(p.state == PlayerState::Hit && taps == 3, "the fourth breaks him out (%d)", taps);
    for (const uint64_t s : all[0].cracks) squares += size_t(__builtin_popcountll(s));
    CHECK(squares > 24 * 40 / 2 && squares < 24 * 40, "in most squares, not in all (%d of 960)", int(squares));
    for (int id : g.take_sound_events()) sounds.push_back(id);
    CHECK(std::count(sounds.begin(), sounds.end(), sfx::STONE_MOVE_B) == 1 && std::count(sounds.begin(), sounds.end(), sfx::VO_ALU_PAIN_A) == 1,
          "the stone moves as he cries out");
    bool cloud = false, other = false;
    for (int k = 0; k < p.effect_cues; ++k) {
      cloud |= p.effect_cue[size_t(k)].maker == maker::CLOUD && p.effect_cue[size_t(k)].kind == 3;
      other |= p.effect_cue[size_t(k)].maker == 32;
    }
    CHECK(cloud && !other, "the same dust from every statue");
    CHECK(all.size() == 1 && all[0].broken, "in pieces");
    const fx x = all[0].x, y = all[0].y;
    Framebuffer with(10, 10), without(10, 10);
    run(g, 10);
    const uint64_t before = g.state_hash();
    g.render(with);
    CHECK(g.state_hash() == before, "drawing changes nothing");
    int frames = 11;
    for (; frames < 300 && !all.empty(); ++frames) {
      CHECK(all[0].x == x && all[0].y == y, "they fall where he stood");
      g.mutable_player().x += FX(1);  // (still reeling: moved along by hand)
      run(g, 1);
    }
    CHECK(frames >= 71 && frames <= 74 && p.x > x, "gone in %d frames, and he has gone on (%d)", frames, fx_floor(p.x - x));
    // The same without any of it: nothing else in the game knows.
    fill_effect_tables(false);
    Game bare = stone_game(roll);
    size_t at = 0;
    for (int tap = 0; tap < 4 && at < hashes.size(); ++tap) {
      run(bare, 1, BTN_LEFT);
      CHECK(bare.state_hash() == hashes[at], "the same game without the cracks (frame %d)", int(at));
      ++at;
      for (int k = 0; k < 20 && at < hashes.size(); ++k, ++at) {
        run(bare, 1, k == 3 ? BTN_RIGHT : 0);
        CHECK(bare.state_hash() == hashes[at], "the same game without the cracks (frame %d)", int(at));
      }
    }
  }
  {  // Dead inside it: it crumbles with him, and nothing is left behind.
    fill_effect_tables(true);
    Game g;
    g.set_room(hall(30, 14, 8));
    run(g, 10);
    g.mutable_status().hp = 0;
    g.mutable_player().petrify(8, 1, true);
    bool stood = false, broke = false, back = false;
    for (int f = 0; f < 900 && !back; ++f) {
      run(g, 1);
      const auto& all = g.hero_effects().statues;
      stood |= !all.empty();
      broke |= !all.empty() && all[0].broken;
      back = stood && g.player().state != PlayerState::Stone && g.player().state != PlayerState::Dying;
    }
    run(g, 1);
    CHECK(stood && back && !broke && g.hero_effects().statues.empty(), "%d %d %d", stood, back, broke);
    fill_effect_tables(false);
  }
}

// With a picture of him: the cracks in the stone's first colour, on him and on
// the pieces, which are his whole picture to begin with and then fall and thin.
static void test_statue_drawn() {
  const std::filesystem::path dir = std::filesystem::temp_directory_path() / "requiem_statue_test";
  std::filesystem::remove_all(dir);
  std::filesystem::create_directories(dir);
  {
    std::ofstream f(dir / "none.isprites", std::ios::binary);
    f.write("RQIX\1\0\0\0\0\0", 10);
    std::ofstream p(dir / "stone.palettes", std::ios::binary);
    const auto u16 = [&](int v) { p.put(char(v & 0xFF)).put(char(v >> 8 & 0xFF)); };
    p.write("RQPL", 4);
    u16(2), u16(0);
    for (const int n : {0x19E, 0x19F}) {
      u16(n);
      for (int k = 0; k < 16; ++k) u16(k == 1 ? 0x7C1F : k == 5 ? 0x03FF : 0);  // cracks violet, stone yellow
    }
  }
  PlayerAnimData data;
  data.anims.resize(0x100);
  for (const Anim a : {Anim::StoneA, Anim::StoneB, Anim::StoneCrouched}) data.anims[size_t(a)] = {{4, 1}, {0xFFFF, 0}};
  data.frames = {{0, 0, 0, 0}, {-12, -24, 24, 48}};
  data.pictures.resize(2);
  data.pictures[1] = {24, 48, std::vector<uint32_t>(24 * 48, 0xFF808080u), std::vector<uint8_t>(24 * 48, 5)};
  fill_effect_tables(true);
  Game g = stone_game(1);
  std::string err;
  CHECK(g.load_sprite_sets(dir.string(), err), "%s", err.c_str());
  g.set_view_width(ORIGINAL_SCREEN_W);
  g.set_debug_overlay(false);
  g.mutable_player().anim.data = &data;
  run(g, 40);  // the dust settles
  struct Seen { int stone = 0, crack = 0, lowest = 0; };
  const auto look = [&] {
    Framebuffer fb(ORIGINAL_SCREEN_W, SCREEN_H);
    g.render(fb);
    Seen s;
    for (int y = 0; y < fb.height(); ++y)
      for (int x = 0; x < fb.width(); ++x) {
        const uint32_t c = fb.get(x, y);
        const bool stone = red(c) > 200 && green(c) > 200 && blue(c) < 20, crack = red(c) > 200 && blue(c) > 200 && green(c) < 20;
        s.stone += stone;
        s.crack += crack;
        if (stone || crack) s.lowest = std::max(s.lowest, y);
      }
    return s;
  };
  Seen s = look();
  CHECK(s.stone == 24 * 48 && !s.crack, "whole: %d and %d", s.stone, s.crack);
  int before = 0;
  for (int tap = 0; tap < 3; ++tap) {
    run(g, 1, BTN_LEFT);
    run(g, 30);
    s = look();
    CHECK(s.crack > before && s.crack < 200 && s.crack + s.stone == 24 * 48, "tap %d: %d in the cracks", tap, s.crack);
    before = s.crack;
  }
  const int foot = s.lowest;
  run(g, 1, BTN_LEFT);
  s = look();
  CHECK(g.player().state == PlayerState::Hit && s.crack == before && s.crack + s.stone == 24 * 48, "free, the stone stands a moment more (%d, %d)", s.stone, s.crack);
  int last = s.crack + s.stone, dropped = 0;
  for (int k = 0; k < 12; ++k) {
    run(g, 6);
    s = look();
    CHECK(s.crack + s.stone <= last, "it thins (%d after %d)", s.crack + s.stone, last);
    last = s.crack + s.stone;
    dropped = std::max(dropped, s.lowest - foot);
  }
  CHECK(last == 0 && dropped > 4, "and is gone, having dropped %d px (%d left)", dropped, last);
  g.mutable_player().anim.data = nullptr;
  fill_effect_tables(false);
  std::filesystem::remove_all(dir);
}

// ---- landings, the robbery, the door ----

static int times(Game& g, int id) {
  const std::vector<int> all = g.take_sound_events();
  return int(std::count(all.begin(), all.end(), id));
}

static void test_landing_stomps() {
  Game g;
  g.set_room(hall(30, 14, 8));
  run(g, 10);
  Player& p = g.mutable_player();
  p.y -= FX(20);
  p.state = PlayerState::Hit;
  p.sub = sub::HIT_AIR;
  p.vy = 0;
  p.anim.set(Anim::HitAir);
  g.take_sound_events();
  int stomps = 0, f = 0;
  for (; f < 60 && p.state == PlayerState::Hit; ++f) { run(g, 1); stomps += times(g, sfx::STOMP_HARD_B); }
  run(g, 20);
  CHECK(p.state != PlayerState::Hit && stomps == 1 && times(g, sfx::STOMP_HARD_B) == 0, "a stomp as he comes down from a blow (%d)", stomps);
  Game s;
  s.set_room(hall(30, 14, 8));
  run(s, 10);
  s.mutable_player().petrify(4, 1, false);
  s.take_sound_events();
  run(s, 100);
  const std::vector<int> heard = s.take_sound_events();
  CHECK(std::count(heard.begin(), heard.end(), sfx::STOMP_HARD_B) == 1 && std::count(heard.begin(), heard.end(), sfx::WALL_DEBRIS_B) == 1,
        "as stone, the stomp and the stone's own");
}

static void test_robbed_dust() {
  std::vector<uint64_t> hashes[2];
  for (const bool on : {true, false}) {
    fill_effect_tables(on);
    Room r = hall(16, 11, 1);
    r.objects.push_back({"death_sky_swirl", 128, 64, 0});
    r.objects.push_back({"cutscene", 128, 64, 0});
    Game g;
    g.set_room(r);
    run(g, 1);
    CHECK(g.death_encounter().active, "Death is there");
    int first = -1, most = 0, before = 0;
    for (int f = 0; f < 4000 && g.death_encounter().active; ++f) {
      run(g, 1);
      if (f % 16 == 0) hashes[on].push_back(g.state_hash());
      if (g.player().state != PlayerState::Robbed) { if (first < 0) before += int(g.hero_effects().puffs.size()); continue; }
      if (first < 0) first = f;
      if (f < first + 30) most = std::max(most, int(g.hero_effects().puffs.size()));
    }
    CHECK(first > 0 && (on ? most >= 3 : most == 0) && !before, "dust as he reels: %d (tables %d)", most, on);
  }
  CHECK(hashes[0] == hashes[1], "only a picture");
  fill_effect_tables(false);
}

// As he reels he is red for five frames, and a light runs over him: it rises
// by 10 a frame to full, stays, and fades by 10 a frame.
static void test_robbed_flash() {
  constexpr size_t kLook = 10, kRow = (hero_light::DODGE & 0x3F) * kLook;
  constexpr int kStays = 20;
  std::vector<uint64_t> hashes[2];
  std::vector<uint32_t> pictures[2];
  for (const bool on : {true, false}) {
    std::vector<long long> v(on ? table("hero.lights")->ints() : 0);
    if (on) {
      const long long row[kLook] = {0, 2, 4, 0x15F, 2, 2, 2, kStays, 0x35, 0x100};
      std::copy(row, row + kLook, v.begin() + kRow);
    }
    table("hero.lights")->set(v);
    Room r = hall(16, 11, 1);
    r.objects.push_back({"death_sky_swirl", 128, 64, 0});
    r.objects.push_back({"cutscene", 128, 64, 0});
    Game g;
    g.set_room(r);
    run(g, 1);
    int since = -1, lit = 0, brightest = 0;
    std::string red;
    for (int f = 0; f < 4000 && g.death_encounter().active; ++f) {
      run(g, 1);
      if (f % 16 == 0) hashes[on].push_back(g.state_hash());
      const auto& lights = g.hero_lights().shimmers;
      if (since < 0 && g.player().state != PlayerState::Robbed) {
        CHECK(!g.player().tint && lights.empty(), "nothing on him before");
        continue;
      }
      if (++since < 12) red += g.player().tint == 0x166 ? 'R' : g.player().tint ? '?' : '.';
      if (!lights.empty()) {
        ++lit;
        CHECK(lights.size() == 1 && lights[0].code == hero_light::DODGE, "that light alone");
        brightest = std::max(brightest, lights[0].level);
      }
      if (since == 26) {
        Framebuffer fb(ORIGINAL_SCREEN_W, SCREEN_H);
        g.render(fb);
        for (int y = 0; y < fb.height(); ++y)
          for (int x = 0; x < fb.width(); ++x) pictures[on].push_back(fb.get(x, y));
      }
    }
    CHECK(red == ".RRRRR......", "red: %s", red.c_str());
    // 26 frames up, 20 at full, one to turn, 26 down.
    CHECK(on ? lit >= 70 && lit <= 74 && brightest == 0x100 : lit == 0, "lit for %d frames, up to %d", lit, brightest);
    CHECK(!g.player().tint && g.hero_lights().shimmers.empty(), "and gone when the scene ends");
  }
  CHECK(!pictures[0].empty() && pictures[0].size() == pictures[1].size() && pictures[0] != pictures[1], "the light is drawn");
  CHECK(hashes[0] == hashes[1], "only a picture");
  table("hero.lights")->set({});
}

static void test_door_dust() {
  std::vector<uint64_t> hashes[2];
  for (const bool on : {true, false}) {
    fill_effect_tables(on);
    if (on) table("enemy.variant_size")->set(std::vector<long long>{16, 32, 48, 64, 80, 96, 112, 0});
    Room r = hall(32, 14, 1);
    r.objects.push_back({"castle_door_transition", 128, 128, 0});
    Game g;
    g.set_view_width(ORIGINAL_SCREEN_W);
    g.set_room(r);
    int made = 0, begun = -1, last = 0, seen_rising = 0;
    for (int f = 0; f < 200; ++f) {
      const std::vector<HeroEffects::Puff> old = g.hero_effects().puffs;
      run(g, 1);
      hashes[on].push_back(g.state_hash());
      const auto& now = g.hero_effects().puffs;
      if (now.size() > 40) break;
      for (const HeroEffects::Puff& p : now) {
        if (p.look != HeroEffects::Puff::Kicked) continue;
        CHECK(p.frame >= 9 && p.frame <= 20 && p.scale >= 32 && p.scale <= 80 && p.vy < 0, "picture %d, size %d", p.frame, p.scale);
        if (p.pose || p.left_of_pose != 2) { ++seen_rising; continue; }
        ++made;
        last = f;
        if (begun < 0) begun = f;
        CHECK(px(g) > 110, "only once he is let go (%d)", px(g));
      }
    }
    CHECK(on ? made == 16 && last - begun == 15 && seen_rising > 0 : made == 0, "%d puffs in %d frames", made, last - begun + 1);
    CHECK(g.hero_effects().puffs.empty(), "and they settle");
  }
  CHECK(hashes[0] == hashes[1], "only a picture");
  table("enemy.variant_size")->set({});
  fill_effect_tables(false);
}

// ---- the faerie's song ----

static void test_song() {
  constexpr int kLength = 900;
  // Sung in a chair with the disc's table; not standing, nor without it.
  for (const int kind : {0, 1, 2}) {
    table("fam.song")->set(kind == 2 ? std::vector<long long>{} : std::vector<long long>{1, kLength, 0, 0});
    Game g;
    g.set_view_width(ORIGINAL_SCREEN_W);
    g.set_room(hall(32, 14, 6));
    run(g, 30);
    g.mutable_relics().obtain(Relics::FIRST_CARD + Familiar::FAERIE);
    g.mutable_relics().call_familiar(Familiar::FAERIE);
    if (kind != 1) g.mutable_player().sub = sub::CHAIR_SIT;
    const int own = g.music_id();
    int began = -1, ended = -1, faded = 0;
    for (int f = 0; f < 6500; ++f) {
      run(g, 1);
      const bool sung = g.music_id() == FamiliarSong::kId;
      if (sung && began < 0) began = f;
      if (!sung && began < 0 && g.music_volume() < 128) ++faded;
      if (!sung && began >= 0 && ended < 0) ended = f;
      if (sung) CHECK(ended < 0, "only once");
    }
    if (kind) { CHECK(began < 0 && !faded, "no song (%d)", kind); continue; }
    CHECK(began > 1800 + 2400 && began < 1800 + 2400 + 900, "after a long sit (%d)", began);
    CHECK(ended - began == kLength && faded == FamiliarSong::kFade - 1, "%d frames of it, %d of fade", ended - began, faded);
    CHECK(g.music_id() == own && g.music_volume() == 128, "then the area's own music");
  }
  {  // He gets up in the middle of it.
    table("fam.song")->set(std::vector<long long>{1, 5000, 0, 0});
    Game g;
    g.set_view_width(ORIGINAL_SCREEN_W);
    g.set_room(hall(32, 14, 6));
    run(g, 30);
    g.mutable_relics().obtain(Relics::FIRST_CARD + Familiar::FAERIE);
    g.mutable_relics().call_familiar(Familiar::FAERIE);
    g.mutable_player().sub = sub::CHAIR_SIT;
    for (int f = 0; f < 6000 && g.music_id() != FamiliarSong::kId; ++f) run(g, 1);
    CHECK(g.music_id() == FamiliarSong::kId && g.music_volume() == 128, "she sings");
    run(g, 100);
    int left = 0, last = 128;
    for (int f = 0; f < 60 && g.music_id() == FamiliarSong::kId; ++f, ++left) {
      run(g, 1, BTN_RIGHT);
      if (g.music_id() != FamiliarSong::kId) break;
      CHECK(g.music_volume() <= last, "it only gets softer");
      last = g.music_volume();
    }
    CHECK(left >= 15 && left <= 20 && last < 16, "faded out in %d frames, from %d", left, last);
    run(g, 200);
    CHECK(g.music_id() != FamiliarSong::kId && g.music_volume() == 128, "and gone");
  }
  table("fam.song")->set({});
}

// The Medusa Head spawners' table names a depth for one kind of row: those
// heads pass in front of him, the others behind.
static void test_medusa_depth() {
  std::vector<long long> rows;
  for (int k = 0; k < 8; ++k) for (long long v : {0ll, 0xF00ll, 0x30ll, 4ll, 0ll, k == 4 ? 0xB0ll : 0ll}) rows.push_back(v);
  table("nz1.medusa_spawners")->set(rows);
  for (const int row : {0, 4}) {
    Room r = hall(32, 16, 8);
    r.stage = "nz1";
    r.objects.push_back({"medusa_head_spawner", 128, 100, row});
    Game g;
    EnemyDefs defs = g.enemy_defs();
    EnemyDef d = defs.begin()->second;
    d.behavior = EnemyKind::MedusaHead;
    d.name = "medusa_head";
    defs["medusa_head"] = d;
    g.set_enemy_defs(defs);
    g.set_room(r);
    int depth = -1;
    for (int f = 0; f < 200 && depth < 0; ++f) {
      g.place_player(128, 100);
      run(g, 1);
      for (const Enemy& e : g.enemies()) if (e.kind == EnemyKind::MedusaHead) depth = e.z;
    }
    CHECK(depth >= 0 && (depth > 0x94) == (row == 4), "row %d flies at %d", row, depth);
  }
  table("nz1.medusa_spawners")->set({});
}

int main() {
  test_medusa_depth();
  test_song();
  test_landing_stomps();
  test_robbed_dust();
  test_robbed_flash();
  test_door_dust();
  test_bridge_cut();
  test_statue();
  test_statue_drawn();
  test_hip_view();
  test_balloons();
  test_hip_scene();
  if (g_failures) std::printf("%d failures\n", g_failures);
  else std::printf("all detail tests passed\n");
  return g_failures != 0;
}
