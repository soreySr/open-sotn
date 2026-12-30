// Checks of the Royal Chapel's halls of stained glass and of its
// confessional's bells and the librarian's tune (sequenced music). Every number, picture and tune here
// is made up for the test.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "requiem/game.h"
#include "requiem/game_tables.h"
#include "requiem/sequence.h"
#include "requiem/sound.h"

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

// A room of the chapel, one screen high, `wide` tiles across, open where asked.
static Room chapel_room(const char* id, int wide, int map_x, bool left, bool right) {
  std::string text = "---\n";
  for (int y = 0; y < 16; ++y) {
    std::string row(size_t(wide), y == 0 || y >= 12 ? '#' : '.');
    if (y > 0 && y < 12) {
      if (!(left && y >= 8)) row.front() = '#';
      if (!(right && y >= 8)) row.back() = '#';
    }
    if (y == 11) row[3] = 'P';
    text += row + "\n";
  }
  Room r;
  std::string err;
  CHECK(parse_room_text(text, r, err), "%s", err.c_str());
  r.id = id;
  r.stage = "dai";
  r.has_map = true;
  r.map_x = map_x;
  r.map_y = 5;
  return r;
}

static void set_table(const char* id, const std::vector<long long>& v) {
  for (GameTableBase* t : game_tables())
    if (std::string(t->id()) == id) {
      CHECK(t->set(v), "%s holds %zu", id, t->ints());
      return;
    }
  CHECK(false, "no table %s", id);
}

static std::vector<long long> square(int half_w, int half_h) {
  return {-half_w, -half_h, 0, 0, half_w, -half_h, 0, 0, -half_w, half_h, 0, 0, half_w, half_h, 0, 0};
}

// A hall of our own: rows 200 either side, the first window 1024 past the
// screen, each a further 1024, so the first is seen at half size.
static void set_hall() {
  set_table("dai.glass_pane", square(256, 160));
  set_table("dai.glass_pool", square(256, 64));
  std::vector<long long> places, turns, tints, arches{0, 0, 7168, 0};
  for (int k = 0; k < 12; ++k) {
    places.insert(places.end(), {k < 6 ? 200 : -200, 0, 1024 * (k % 6 + 1), k % 6 == 0 ? 2 : 0});
    turns.push_back(k < 6 ? 1024 : -1024);
    tints.insert(tints.end(), {128, 128, 128, 40});
  }
  for (int k = 1; k < 9; ++k) arches.insert(arches.end(), {0, -200, 1024 * k, 0});
  set_table("dai.glass_places", places);
  set_table("dai.glass_turns", turns);
  set_table("dai.glass_tints", tints);
  set_table("dai.glass_arch", square(160, 40));
  set_table("dai.glass_arch_places", arches);
}

static void write_set(const std::filesystem::path& p, int w, int h, int colour) {
  std::ofstream f(p, std::ios::binary);
  auto u16 = [&](int v) { f.put(char(v & 0xFF)).put(char(v >> 8 & 0xFF)); };
  f.write("RQIX", 4);
  u16(2), u16(0);  // two frames, the first empty
  u16(0), u16(1);
  for (int v : {0, 0, w, h, 0}) u16(v);
  for (int k = 0; k < w * h; ++k) f.put(char(colour));
}

static void test_halls() {
  static const Tileset kNoTiles;
  Room r = chapel_room("dai_90", 16, 5, false, false);
  r.tiles = &kNoTiles;
  r.fg.assign(size_t(r.width * r.height), 0);
  const Room bare = r;
  r.objects.push_back({"stained_glass", 128, 128, 0});
  r.objects.push_back({"stained_glass_background", 128, 128, 0});
  auto draw = [](Game& g, Framebuffer& fb) {
    g.set_view_width(ORIGINAL_SCREEN_W);
    g.step(InputFrame{0});
    g.render(fb);
  };
  Framebuffer fb(256, 240);
  // Where the first window's middle is: half of 200 either side of the
  // screen's middle, its height that of the pinhole's 160 less half of 32.
  constexpr int kLeft = 128 - 100, kRight = 128 + 100, kMid = 144;

  clear_game_tables();
  Game plain, empty;
  empty.set_room(bare);
  draw(empty, fb);
  const uint32_t nothing = fb.get(kLeft, kMid);
  plain.set_room(r);
  draw(plain, fb);
  CHECK(fb.get(60, 100) == rgb(24, 24, 24) && nothing == rgb(0, 0, 0), "a grey room behind a hall, a black one without");

  set_hall();
  Game g;
  g.set_room(r);
  draw(g, fb);
  const uint32_t left = fb.get(kLeft, kMid), right = fb.get(kRight, kMid);
  CHECK(left == rgb(120, 80, 170), "without pictures: the left row plain (%08x)", left);
  CHECK(red(right) > red(left) && green(right) > green(left), "the right row lit from behind (%08x)", right);
  CHECK(fb.get(128, 150) != rgb(24, 24, 24), "the end wall in the middle");
  Game twin;
  twin.set_room(bare);
  for (int k = 0; k < 30; ++k) g.step(InputFrame{0}), twin.step(InputFrame{0});
  CHECK(g.player().x == twin.player().x && g.enemies().size() == twin.enemies().size(), "nothing of it touches play");

  // With pictures: a texel whose top bit is set lets the sheet behind it
  // through on the lit side only; without the bit it never does.
  const std::filesystem::path dir = std::filesystem::temp_directory_path() / "requiem_glass_test";
  uint32_t seen[2][2];
  for (int clear = 0; clear < 2; ++clear) {
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    write_set(dir / "dai_glass.isprites", 25, 174, 1);
    write_set(dir / "dai_ovl1.isprites", 1, 1, 0);
    std::ofstream f(dir / "dai.palettes", std::ios::binary);
    f.write("RQPL", 4);
    const int texel = 10 | (clear ? 0x8000 : 0);  // a dark red
    for (int v : {1, 0, 0xE, 0, texel}) f.put(char(v & 0xFF)).put(char(v >> 8 & 0xFF));
    for (int k = 0; k < 28; ++k) f.put(0);
    f.close();
    Game p;
    std::string err;
    CHECK(p.load_sprite_sets(dir.string(), err), "%s", err.c_str());
    p.set_room(r);
    draw(p, fb);
    seen[clear][0] = fb.get(kLeft, kMid);
    seen[clear][1] = fb.get(kRight, kMid);
  }
  const uint32_t dark = rgb(uint8_t(10 * 255 / 31), 0, 0);
  CHECK(seen[0][0] == dark && seen[1][0] == dark, "the plain row shows its own colours (%08x %08x)", seen[0][0], seen[1][0]);
  // (The haze lies over both.)
  CHECK(green(seen[1][1]) > green(seen[0][1]) + 30 && red(seen[1][1]) > red(seen[0][1]) + 30,
        "a solid texel hides the light, a clear one adds to it (%08x %08x)", seen[0][1], seen[1][1]);
  clear_game_tables();
}

// ---------------------------------------------------------------------------

// A sequence of these events, 60 ticks a quarter note at 60 beats a minute:
// a tick a frame.
static std::vector<uint8_t> tune(std::vector<uint8_t> events, int quarter = 60, int beat = 1'000'000) {
  std::vector<uint8_t> b{'p', 'Q', 'E', 'S', 0, 0, 0, 1, uint8_t(quarter >> 8), uint8_t(quarter),
                         uint8_t(beat >> 16), uint8_t(beat >> 8), uint8_t(beat), 4, 2};
  b.insert(b.end(), events.begin(), events.end());
  return b;
}

using Kind = SequenceReader::Kind;

// The frames (from 1) at which notes are struck in the first `frames`.
static std::vector<int> struck(const std::vector<uint8_t>& bytes, int frames, bool once = false) {
  SequenceReader r;
  std::vector<int> at;
  if (!r.open(bytes, once)) return {-1};
  for (int f = 1; f <= frames; ++f) {
    std::vector<SequenceReader::Event> ev;
    r.frame(ev);
    for (const auto& e : ev)
      if (e.kind == Kind::NoteOn) at.push_back(f);
  }
  return at;
}

static void test_reader() {
  using V = std::vector<int>;
  // Struck at tick 3, let go 4 later (running status), a chord at 10, end.
  const auto simple = tune({3, 0x90, 60, 100, 4, 60, 0, 3, 64, 90, 0, 67, 90, 5, 0xFF, 0x2F, 0});
  CHECK(struck(simple, 14, true) == (V{3, 10, 10}), "notes on their frames");
  CHECK(struck(simple, 30) == (V{3, 10, 10, 15, 22, 22, 27}), "round again from the first event, without the wait before it");
  SequenceReader r;
  CHECK(r.open(simple, true), "opens");
  std::vector<SequenceReader::Event> ev;
  for (int f = 0; f < 40; ++f) r.frame(ev);
  CHECK(!r.playing() && ev.size() == 4 && ev[1].kind == Kind::NoteOff && ev[1].a == 60, "once: over at its end (%zu)", ev.size());
  // Two-byte waits: 0x81 0x00 is 128 ticks.
  CHECK(struck(tune({0x81, 0x00, 0x90, 60, 100, 0x7F, 0xFF, 0x2F, 0}), 140, true) == V{128}, "a long wait");
  // Twice the pace, then a tempo change back to one tick a frame.
  CHECK(struck(tune({4, 0x90, 60, 9, 4, 60, 9, 0, 0xFF, 0x51, 0x0F, 0x42, 0x40, 5, 0x90, 60, 9, 50, 0xFF, 0x2F, 0}, 60, 500'000), 12, true) ==
            (V{2, 4, 10}), "tempo");
  // A passage played three times, then on.
  CHECK(struck(tune({1, 0xB0, 99, 20, 0, 6, 3, 0, 0x90, 60, 9, 2, 0xB0, 99, 30, 0, 0x90, 72, 9, 9, 0xFF, 0x2F, 0}), 12, true) ==
            (V{1, 3, 5, 7}), "a passage repeated");
  CHECK(struck(tune({1, 0xB0, 99, 20, 0, 6, 127, 0, 0x90, 60, 9, 2, 0xB0, 99, 30, 0, 0xFF, 0x2F, 0}), 9, true) ==
            (V{1, 3, 5, 7, 9}), "or for ever");
  // An instrument's settings (98 and 6 after another 99) inside a passage, and
  // a 98 after its mark, leave its count alone.
  CHECK(struck(tune({1, 0xB0, 99, 20, 0, 98, 1, 0, 6, 3, 0, 0x90, 60, 9, 1, 0xB0, 99, 1, 0, 98, 5, 0, 6, 127, 1, 99, 30, 0, 0x90, 72, 9, 9, 0xFF, 0x2F, 0}), 12, true) ==
            (V{1, 3, 5, 7}), "a passage's count is its own");
  // Two passages, each with its own count; round again, both once more.
  CHECK(struck(tune({1, 0xB0, 99, 20, 0, 6, 2, 0, 0x90, 60, 9, 2, 0xB0, 99, 30, 0, 99, 20, 0, 6, 3, 0, 0x90, 72, 9, 1, 0xB0, 99, 30, 0, 0xFF, 0x2F, 0}), 12) ==
            (V{1, 3, 5, 6, 7, 8, 10, 12}), "one after the other");
  // The instrument a channel has; a reset gives it its own back.
  ev.clear();
  const auto programs = tune({0, 0xC2, 9, 0, 0x92, 60, 9, 0, 0xB2, 121, 0, 0, 0x92, 60, 9, 1, 0xFF, 0x2F, 0});
  CHECK(r.open(programs, true), "opens");
  r.frame(ev);
  CHECK(ev.size() == 3 && ev[0].program == 9 && ev[1].kind == Kind::Reset && ev[2].program == 2, "programs");
  // Files that make no sense end quietly.
  CHECK(!r.open({}) && !r.open(std::vector<uint8_t>(64, 0)) && !r.playing(), "not a sequence");
  for (const std::vector<uint8_t>& bad : {std::vector<uint8_t>{0, 0x90}, {0, 0x80, 1, 2, 3}, {0, 60, 60}, {0xFF, 0xFF, 0xFF},
                                          {0, 0xFF, 0x2F, 0}, {0, 0xB0, 99, 20, 0, 6, 127, 0, 99, 30, 0}}) {
    ev.clear();
    const auto bytes = tune(bad);
    if (r.open(bytes))
      for (int f = 0; f < 2000 && r.playing(); ++f) r.frame(ev);
    CHECK(!r.playing(), "ends (%zu bytes)", bad.size());
  }
  // Noise, too: never past the end of the file, never stuck.
  uint32_t seed = 7;
  for (int n = 0; n < 400; ++n) {
    std::vector<uint8_t> noise;
    for (int k = 0; k < 60; ++k) noise.push_back(uint8_t((seed = seed * 1664525 + 1013904223) >> 24));
    const auto bytes = tune(noise);
    ev.clear();
    if (r.open(bytes))
      for (int f = 0; f < 200; ++f) r.frame(ev);
  }
}

static SoundLibrary bells() {
  SoundLibrary lib;
  SoundBank bank;
  SoundBank::Tone t;
  t.program = 1; t.sample = 1; t.centre = 60; t.key_min = 40; t.key_max = 80;
  t.adsr1 = 0x00FF; t.adsr2 = 0x1FC0 & ~0x1F;  // at once to full, held, and gone at once when let go
  t.bend_up = t.bend_down = 12;
  bank.tones.push_back(t);
  t.index = 1; t.key_min = 70; t.key_max = 127;
  bank.tones.push_back(t);
  bank.samples.push_back(std::vector<int16_t>(4000, 16000));
  bank.loop_start = {0};
  lib.banks["SD_TEST"] = bank;
  lib.sequences[0x204] = {tune({0, 0xC0, 1, 0, 0x90, 60, 127, 20, 60, 0, 40, 0xFF, 0x2F, 0}), "SD_TEST", 127, 0, false};
  return lib;
}

static int loudest(Mixer& m, int frames, int side = 0) {
  std::vector<int16_t> out(size_t(2 * 735 * frames));
  m.mix(out.data(), 735 * frames);
  int top = 0;
  for (size_t k = size_t(side); k < out.size(); k += 2) top = std::max(top, std::abs(int(out[k])));
  return top;
}

// How many times a note is struck in `seconds` of the librarian's tune, which
// the original's list has end: a voice sounds for a third of each second.
static int notes_heard(const std::vector<uint8_t>& notes, int seconds) {
  SoundLibrary lib = bells();
  lib.sequences[0x202] = {notes, "SD_TEST", 98, 48, true};
  Mixer m;
  int heard = 0;
  bool on = false;
  for (int f = 0; f < 60 * seconds; ++f) {
    m.play_sequence(lib, 0x202);  // (asked for every frame, as the game does)
    loudest(m, 1);
    const bool now = m.voices() > 0;
    heard += now && !on;
    on = now;
  }
  return heard;
}

static void test_librarian() {
  // A note in, then two that repeat for ever, a second each, then the end.
  const int marked = notes_heard(tune({0, 0xC0, 1, 0, 0x90, 60, 127, 20, 60, 0, 40, 0xB0, 99, 20, 0, 6, 127, 0, 0x90, 62, 127, 20, 62, 0, 40,
                                       64, 127, 20, 64, 0, 40, 0xB0, 99, 30, 0, 0xFF, 0x2F, 0}), 120);
  CHECK(marked >= 119 && marked <= 121, "his tune goes back to its repeat (%d notes in 120 s)", marked);
  // The same without the marks: round from its top.
  const int plain = notes_heard(tune({0, 0xC0, 1, 0, 0x90, 60, 127, 20, 60, 0, 40, 62, 127, 20, 62, 0, 40, 0xFF, 0x2F, 0}), 120);
  CHECK(plain >= 119 && plain <= 121, "or to its top (%d notes in 120 s)", plain);
}

static void test_playing() {
  SoundLibrary lib = bells();
  Mixer m;
  CHECK(!m.play_sequence(lib, 0) && !m.play_sequence(lib, 0x202), "no tune, or one it doesn't have");
  CHECK(m.play_sequence(lib, 0x204) && m.play_sequence(lib, 0x204), "plays, and goes on when asked again");
  const int full = loudest(m, 10);
  CHECK(full > 7500 && full <= 8000, "a voice at its loudest is half its sample's level (%d)", full);
  loudest(m, 14);
  CHECK(loudest(m, 10) == 0 && m.voices() == 0, "let go");
  loudest(m, 30);
  CHECK(m.voices() == 1, "and round again");
  m.music_paused = true;
  CHECK(loudest(m, 60) == 0 && m.voices() == 1, "the pause menu holds it");
  m.music_paused = false;
  m.music_gain = 0.5f;
  m.sfx_gain = 0;
  const int half = loudest(m, 2);
  CHECK(half > full * 4 / 10 && half <= full * 6 / 10, "as loud as the music is set (%d of %d)", half, full);
  m.music_gain = 1;
  m.play_sequence(lib, 0);
  loudest(m, 30);
  CHECK(m.voices() == 0 && loudest(m, 60) == 0, "stopped: its last note dies away, and no more come");

  // Half the volume is a quarter as loud; a pan only quietens the far side;
  // two tones answer where their keys overlap.
  auto one = [&](std::vector<uint8_t> before, int note, int side, int* voices = nullptr) {
    std::vector<uint8_t> e{0, 0xC0, 1, 0};
    e.insert(e.end(), before.begin(), before.end());
    e.insert(e.end(), {0x90, uint8_t(note), 127, 0x7F, 0xFF, 0x2F, 0});
    lib.sequences[0x204].bytes = tune(e);
    Mixer x;
    x.play_sequence(lib, 0x204);
    const int l = loudest(x, 3, side);
    if (voices) *voices = x.voices();
    return l;
  };
  const int quarter = one({0xB0, 7, 64, 0}, 60, 0), left = one({0xB0, 10, 0, 0}, 60, 0), right = one({0xB0, 10, 0, 0}, 60, 1);
  CHECK(std::abs(quarter - full / 4) < full / 40, "volume (%d of %d)", quarter, full);
  CHECK(std::abs(left - full) < 100 && right == 0, "pan (%d, %d)", left, right);
  int voices = 0;
  one({}, 75, 0, &voices);
  CHECK(voices == 2, "both tones that take the key (%d)", voices);
  one({}, 90, 0, &voices);
  CHECK(voices == 1, "one (%d)", voices);
  one({}, 20, 0, &voices);
  CHECK(voices == 0, "none (%d)", voices);
  // Many notes at once: never more voices than a tune may have.
  std::vector<uint8_t> chord{0, 0xC0, 1, 0};
  for (int k = 0; k < 20; ++k) chord.insert(chord.end(), {0x90, uint8_t(45 + k), 127, uint8_t(k == 19 ? 0x7F : 0)});
  chord.insert(chord.end(), {0xFF, 0x2F, 0});
  lib.sequences[0x204].bytes = tune(chord);
  Mixer many;
  many.play_sequence(lib, 0x204);
  loudest(many, 3);
  CHECK(many.voices() == 16, "sixteen voices (%d)", many.voices());
}

static void test_files() {
  namespace fs = std::filesystem;
  const fs::path dir = fs::temp_directory_path() / "requiem_tune_test";
  fs::remove_all(dir);
  fs::create_directories(dir / "SD_TEST");
  std::ofstream(dir / "sfx.txt") << "# none\n";
  std::ofstream(dir / "SD_TEST" / "bank.txt") << "bank 100 64\ntone 1 0 1 60 0 0 127 127 64 0 0\nprogram 1 90 20\nbend 1 0 2 7\n";
  std::ofstream(dir / "sequences.txt") << "# id file bank volume echo once\n516 seq_204.seq SD_TEST 112 64 0\n517 gone.seq SD_TEST 1 1 1\n";
  const auto bytes = tune({0, 0xFF, 0x2F, 0});
  std::ofstream(dir / "seq_204.seq", std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
  SoundLibrary lib;
  std::string err;
  CHECK(load_sound_library(dir.string(), lib, err), "%s", err.c_str());
  CHECK(lib.sequences.size() == 1 && lib.sequences.count(0x204), "the tune whose file is there");
  const SoundLibrary::Sequence& s = lib.sequences[0x204];
  CHECK(s.bytes == bytes && s.bank == "SD_TEST" && s.volume == 112 && s.reverb == 64 && !s.once, "as listed");
  const SoundBank& b = lib.banks["SD_TEST"];
  CHECK(b.program_pan.at(1) == 20 && b.tones[0].bend_down == 2 && b.tones[0].bend_up == 7, "pans and bends");
}

// The confessional's bells: from the room of the two chairs, through the one
// beside it, until the next one stops them.
static void test_confession() {
  Room seats = chapel_room("dai_91", 16, 5, false, true), beside = chapel_room("dai_92", 16, 6, true, true),
       after = chapel_room("dai_93", 16, 7, true, false);
  seats.objects.push_back({"chair", 200, 176, 0x200});
  after.objects.push_back({"end_confessional_chime", 128, 128, 0});
  Room before = seats;
  before.objects[0].params = 0x100;
  Game g;
  g.set_world({before, beside, after}, 0);
  g.step(InputFrame{0});
  CHECK(g.tune_id() == 0, "not for the priest's chair alone");
  g.set_world({seats, beside, after}, 0);
  g.step(InputFrame{0});
  CHECK(g.tune_id() == Game::MU_CONFESSIONAL_BELLS && g.music_id() == 0, "the bells in place of the music (%x)", g.tune_id());
  auto walk_to = [&](const char* id) {
    for (int f = 0; f < 600 && g.room().id != id; ++f) g.step(InputFrame{BTN_RIGHT});
    CHECK(g.room().id == id, "walked into %s from %s at %d", id, g.room().id.c_str(), fx_floor(g.player().x));
    g.step(InputFrame{0});
  };
  walk_to("dai_92");
  CHECK(g.tune_id() == Game::MU_CONFESSIONAL_BELLS, "still heard next door");
  walk_to("dai_93");
  CHECK(g.tune_id() == 0, "stopped in the room after");
  g.set_world({seats, beside}, 0);
  g.step(InputFrame{0});
  CHECK(g.tune_id() != 0, "again");
  g.set_world({beside}, 0);
  g.step(InputFrame{0});
  CHECK(g.tune_id() == 0, "a fresh start is without them");
}

int main() {
  test_halls();
  test_reader();
  test_playing();
  test_librarian();
  test_files();
  test_confession();
  if (g_failures) { std::printf("%d check(s) failed\n", g_failures); return 1; }
  std::printf("all chapel tests passed\n");
  return 0;
}
