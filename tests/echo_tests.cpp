// Checks of the sounds' echo (reverb.h) and of when the game plays it. The
// settings and sounds here are made up for the test.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "requiem/game.h"
#include "requiem/reverb.h"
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

using Frame = Reverb::Frame;
constexpr int kFilterDelay = 38;  // frames, down to half the rate and back up
constexpr int kStages = 16;       // frames, through the two all-pass stages of plain()

static uint16_t vol(double v) { return uint16_t(int16_t(std::lround(v * 32768))); }

// One wall a side and one comb looking at it: a single plain echo, `units`
// (of 4 samples at half the rate) after the sound.
static ReverbRegisters plain(int units, double gain) {
  ReverbRegisters r{};
  r[2] = 0x7FFF;
  r[3] = vol(gain);
  r[10] = uint16_t(600 + units);
  r[11] = uint16_t(200 + units);
  r[12] = 600;
  r[13] = 200;
  r[16] = 550;   // the walls give nothing back, wherever they look
  r[17] = 150;
  r[18] = 100;   // the walls across are out of the way
  r[19] = 99;
  r[24] = 98;
  r[25] = 97;
  r[0] = r[1] = 1;  // the stages only pass it on, 4 samples later each
  r[26] = 40;
  r[27] = 36;
  r[28] = 20;
  r[29] = 16;
  r[20] = r[21] = r[22] = r[23] = r[14] = r[15] = 10;
  r[30] = r[31] = 0x8000;  // minus one, as the game's own
  return r;
}

// A click soft enough to pass the filter whole: 24 frames of a raised cosine.
static double click(int i) { return i < 0 || i >= 24 ? 0 : 10000 * 0.5 * (1 - std::cos(2 * 3.14159265358979 * (i + 0.5) / 24)); }

static void test_plain_echo() {
  Reverb rv;
  rv.set(plain(100, 0.5));
  // 100 units: 400 samples at half the rate, 800 frames.
  double worst = 0, across = 0;
  for (int i = 0; i < 4000; ++i) {
    const Frame f = rv.step({float(click(i)), 0});
    worst = std::max(worst, std::abs(f.left + 0.5 * click(i - 800 - kStages - kFilterDelay)));
    across = std::max(across, std::abs(double(f.right)));
  }
  CHECK(worst < 40, "one echo, half as loud, upside down, 800 frames on (off by %.1f)", worst);
  CHECK(across == 0, "on its own side only (%.1f)", across);

  // Walls that give 0.6 back after 50 units: again and again, each 0.6 of the last.
  ReverbRegisters r = plain(100, 0.5);
  r[7] = vol(0.6);
  r[16] = uint16_t(r[10] - 50);
  r[17] = uint16_t(r[11] - 50);
  Reverb again;
  again.set(r);
  worst = 0;
  for (int i = 0; i < 4000; ++i) {
    const Frame f = again.step({0, float(click(i))});
    double want = 0;
    for (int n = 0; n < 12; ++n) want -= 0.5 * std::pow(0.6, n) * click(i - 800 - 400 * n - kStages - kFilterDelay);
    worst = std::max(worst, std::abs(f.right - want));
  }
  CHECK(worst < 60, "dying away by the same share each time (off by %.1f)", worst);

  // The walls across: in on the left, out on the right.
  r = plain(100, 0.5);
  std::swap(r[10], r[18]);
  std::swap(r[11], r[19]);
  r[10] = 101;
  Reverb cross;
  cross.set(r);
  worst = 0;
  for (int i = 0; i < 2000; ++i) {
    const Frame f = cross.step({float(click(i)), 0});
    worst = std::max(worst, std::abs(f.left + 0.5 * click(i - 800 - kStages - kFilterDelay)));
  }
  CHECK(worst < 40, "the walls across take the same way in (off by %.1f)", worst);
}

// The published formula, straight off the page: whole numbers, one memory of
// 512 KB addressed in bytes, the sides on the same step, the full filter.
struct ByTheBook {
  ReverbRegisters r;
  std::vector<int> mem = std::vector<int>(0x40000, 0);
  int base, at;
  std::vector<Frame> in, low;
  int fir[39] = {};
  ByTheBook(const ReverbRegisters& regs, int bytes) : r(regs), base(0x80000 - bytes), at(base) {
    const int half[] = {-1, 0, 2, 0, -10, 0, 35, 0, -103, 0, 266, 0, -616, 0, 1332, 0, -2960, 0, 10246, 16384};
    for (int k = 0; k < 39; ++k) fir[k] = half[k < 20 ? k : 38 - k];
  }
  int& m(int offset) {  // in bytes
    int a = at + offset;
    while (a >= 0x80000) a -= 0x80000 - base;
    while (a < base) a += 0x80000 - base;
    return mem[size_t(a / 2)];
  }
  static int sat(long long v) { return int(std::clamp(v, -32768ll, 32767ll)); }
  int v(int reg) const { return int16_t(r[size_t(reg)]); }
  int o(int reg) const { return r[size_t(reg)] * 8; }
  void wall(int to, int from, int input) {
    const long long old = m(o(to) - 2), back = (long long)m(o(from)) * v(7) >> 15;
    m(o(to)) = sat(((input + back - old) * v(2) >> 15) + old);
  }
  int side(int s) {
    long long x = 0;
    const int combs[] = {12, 14, 20, 22};
    for (int k = 0; k < 4; ++k) x += (long long)v(3 + k) * m(o(combs[k] + s)) >> 15;
    for (int k = 0; k < 2; ++k) {
      const long long d = m(o(26 + 2 * k + s) - o(k));
      x = sat(x - (v(8 + k) * d >> 15));
      m(o(26 + 2 * k + s)) = int(x);
      x = (x * v(8 + k) >> 15) + d;
    }
    return sat(x);
  }
  Frame step(Frame f) {
    in.push_back(f);
    const int n = int(in.size()) - 1;
    if (n % 2 == 0) {
      double l = 0, rr = 0;
      for (int k = 0; k < 39 && k <= n; ++k) { l += in[size_t(n - k)].left * fir[k]; rr += in[size_t(n - k)].right * fir[k]; }
      const int il = int((long long)(l / 32768) * v(30) >> 15), ir = int((long long)(rr / 32768) * v(31) >> 15);
      wall(10, 16, il);
      wall(11, 17, ir);
      wall(18, 25, il);
      wall(19, 24, ir);
      const int ol = side(0), orr = side(1);
      low.push_back({float(ol), float(orr)});
      at += 2;
      if (at >= 0x80000) at = base;
    }
    Frame out;
    for (int k = n % 2; k < 39 && k <= n; k += 2) {
      out.left += low[size_t((n - k) / 2)].left * float(fir[k]) / 16384.f;
      out.right += low[size_t((n - k) / 2)].right * float(fir[k]) / 16384.f;
    }
    return out;
  }
};

// A setting of the usual kind, made up from a seed: falling distances, walls
// and stages that give some back.
static ReverbRegisters any_room(uint32_t seed) {
  auto next = [&seed](int below) { return int((seed = seed * 1664525 + 1013904223) >> 8) % below; };
  ReverbRegisters r{};
  r[0] = uint16_t(100 + next(80));
  r[1] = uint16_t(20 + next(40));
  r[2] = vol(0.5 + next(400) / 1000.0);
  for (size_t k = 3; k < 7; ++k) r[k] = vol((next(1200) - 600) / 1000.0);
  r[7] = vol((next(1300) - 650) / 1000.0);
  r[8] = vol(next(700) / 1000.0);
  r[9] = vol(next(700) / 1000.0);
  int at = 2300;
  for (size_t k : {10, 12, 14, 16, 11, 13, 15, 17, 18, 20, 22, 25, 19, 21, 23, 24}) { r[k] = uint16_t(at); at -= 40 + next(60); }
  r[26] = 560;
  r[27] = 370;
  r[28] = 185;
  r[29] = 125;
  r[30] = r[31] = 0x8000;
  return r;
}

static void test_by_the_book() {
  for (uint32_t seed = 1; seed <= 12; ++seed) {
    const ReverbRegisters r = any_room(seed);
    CHECK(Reverb::usable(r), "a setting (%u)", seed);
    Reverb ours;
    ours.set(r);
    ByTheBook book(r, 2310 * 8);
    uint32_t noise = seed;
    double worst = 0, loud = 0;
    for (int i = 0; i < 44100; ++i) {
      Frame f;
      if (i < 9000) {
        noise = noise * 1664525 + 1013904223;
        f = {float(int(noise >> 16) % 16000 - 8000), float(9000 * std::sin(i * 0.07 * seed))};
      }
      const Frame a = ours.step(f), b = book.step(f);
      worst = std::max({worst, std::abs(double(a.left - b.left)), std::abs(double(a.right - b.right))});
      loud = std::max({loud, std::abs(double(b.left)), std::abs(double(b.right))});
    }
    CHECK(loud > 500 && worst < 25, "as the formula has it (%u: off by %.1f of %.0f)", seed, worst, loud);
  }
}

static void test_dying_away() {
  Reverb rv;
  rv.set(any_room(5));
  for (int i = 0; i < 1000; ++i) rv.step({0, 0});
  CHECK(!rv.sounding(), "asleep until something sounds");
  for (int i = 0; i < 1000; ++i) rv.step({5000, -5000});
  CHECK(rv.sounding(), "awake");
  int frames = 0;
  while (rv.sounding() && frames < 44100 * 20) { rv.step({0, 0}); ++frames; }
  CHECK(!rv.sounding(), "asleep again");
  const Frame f = rv.step({0, 0});
  CHECK(f.left == 0 && f.right == 0, "and still");
  CHECK(!Reverb::usable(ReverbRegisters{}), "no setting");
  ReverbRegisters r = any_room(5);
  r[7] = 0x8000;
  CHECK(!Reverb::usable(r), "walls that never let go");
  rv.set(r);
  CHECK(rv.step({9000, 9000}).left == 0 && !rv.sounding(), "are no echo at all");
}

static void test_depth() {
  EchoDepth d;
  CHECK(d.now() == 10, "as the console starts");
  d.fade_out(16);
  for (int i = 0; i < 15; ++i) d.tick();
  CHECK(d.now() == 10, "until the fade is over");
  d.tick();
  CHECK(d.now() == 0, "then none");
  d.song_loops();
  CHECK(d.now() == 127, "deepest while the song goes back");
  for (int i = 0; i < 60; ++i) d.tick();
  CHECK(d.now() == 0, "no tune yet: none after it");
  d.tune(64);
  CHECK(d.now() == 64, "a tune's own");
  d.fade_out(16);
  for (int i = 0; i < 60; ++i) d.tick();
  CHECK(d.now() == 0, "faded out");
  d.song_loops();
  for (int i = 0; i < 60; ++i) d.tick();
  CHECK(d.now() == 64, "the last tune's comes back once a song has gone round");
}

// Two effects alike but for the mark, and a tune on the marked instrument.
static SoundLibrary library() {
  SoundLibrary lib;
  SoundBank bank;
  SoundBank::Tone t;
  t.sample = 1;
  t.adsr1 = t.adsr2 = 0;
  bank.tones.push_back(t);
  t.program = 1;
  t.echo = true;
  bank.tones.push_back(t);
  std::vector<int16_t> pcm;
  for (int i = 0; i < 26; ++i) pcm.push_back(int16_t(click(i) * 2));
  bank.samples.push_back(pcm);
  bank.loop_start = {-1};
  lib.banks["SD_COMMON"] = bank;
  lib.effects[0x700] = {0, 0, 60, 127, 0, 0, 0};
  lib.effects[0x701] = {0, 1, 60, 127, 0, 0, 0};
  lib.echo = plain(100, 0.5);
  // A tune with nothing in it but a long wait.
  std::vector<uint8_t> quiet{'p', 'Q', 'E', 'S', 0, 0, 0, 1, 0, 60, 0x0F, 0x42, 0x40, 4, 2, 0, 0xC0, 1, 0x7F, 0xFF, 0x2F, 0};
  lib.sequences[0x204] = {quiet, "SD_COMMON", 127, 64, false};
  return lib;
}

static std::vector<int16_t> heard(Mixer& m, int frames) {
  std::vector<int16_t> out(size_t(2 * frames));
  m.mix(out.data(), frames);
  return out;
}
static int loudest(const std::vector<int16_t>& v, size_t from, size_t to) {
  int top = 0;
  for (size_t k = 2 * from; k < 2 * to && k < v.size(); ++k) top = std::max(top, std::abs(int(v[k])));
  return top;
}

static void test_mixer() {
  const SoundLibrary lib = library();
  auto echo_of = [&](Mixer& m, int effect) { m.play(lib, effect, "no3"); return loudest(heard(m, 2000), 300, 2000); };
  Mixer m;
  CHECK(echo_of(m, 0x700) == 0, "an instrument without the mark");
  const int start = echo_of(m, 0x701);
  CHECK(std::abs(start - int(10000 * 0.5 * 10 / 127)) < 12, "one with it, at the depth it starts with (%d)", start);
  m.play_sequence(lib, 0x204);
  CHECK(m.echo_depth() == 64, "the tune's depth");
  const int deep = echo_of(m, 0x701);
  CHECK(std::abs(deep - int(10000 * 0.5 * 64 / 127)) < 40, "64 of 127 (%d)", deep);
  m.sfx_gain = 0.5f;
  const int half = echo_of(m, 0x701);
  CHECK(std::abs(half - deep / 2) < 20, "as loud as the effects are set (%d)", half);
  m.sfx_gain = 1;
  m.music_paused = true;
  CHECK(echo_of(m, 0x701) == deep, "in the pause menu too");
  m.music_paused = false;
  m.play_sequence(lib, 0);
  CHECK(m.echo_depth() == 64, "the tune stops, its depth stays");
  CHECK(m.play(lib, Mixer::FADE_OUT, "no3"), "a fade of all sound");
  heard(m, 735 * 17);
  CHECK(m.echo_depth() == 0 && echo_of(m, 0x701) == 0, "no echo after it");
  // A song going round: 4410 frames at a time.
  MusicTrack song;
  song.rate = 44100;
  song.pcm.assign(2 * 4410 * 8, 0);
  m.set_music(song, {}, true);
  heard(m, 4410 * 8 - 10);
  CHECK(m.echo_depth() == 0, "not before it has gone round");
  heard(m, 100);
  CHECK(m.echo_depth() == 127, "deepest as it goes back (%d)", m.echo_depth());
  heard(m, 735 * 30);
  CHECK(m.echo_depth() == 64, "then the last tune's (%d)", m.echo_depth());
  // Going on to the part that loops is not going back.
  Mixer two;
  song.pcm.assign(2 * 1000, 0);
  two.set_music(song, song, false);
  heard(two, 1500);
  CHECK(two.echo_depth() == 10, "on into the loop (%d)", two.echo_depth());
  heard(two, 700);
  CHECK(two.echo_depth() == 127, "round the loop (%d)", two.echo_depth());
  // Without a setting everything sounds as before.
  SoundLibrary dry = library();
  dry.echo = {};
  Mixer none;
  none.play(dry, 0x701, "no3");
  CHECK(loudest(heard(none, 2000), 300, 2000) == 0, "no setting, no echo");
}

// A sound let go dies away as the chip has it: at shift 10, to a 1/1000 in
// about a third of a second, and then it is over.
static void test_let_go() {
  SoundLibrary lib;
  SoundBank bank;
  SoundBank::Tone t;
  t.sample = 1;
  t.adsr1 = 0x00FF;
  t.adsr2 = 0x1FC0 | 0x20 | 10;
  bank.tones.push_back(t);
  bank.samples.push_back(std::vector<int16_t>(4000, 16000));
  bank.loop_start = {0};
  lib.banks["SD_COMMON"] = bank;
  lib.effects[0x700] = {0, 0, 60, 127, 1, 0, 0};
  Mixer m;
  m.play(lib, 0x700, "no3");
  CHECK(loudest(heard(m, 4410), 4000, 4410) > 7500, "held");
  m.play(lib, Mixer::RELEASE_LOOP, "no3");
  const auto out = heard(m, 44100);
  const int tenth = loudest(out, 4410, 4420);
  CHECK(tenth > 600 && tenth < 1200, "down to about an eighth after a tenth of a second (%d)", tenth);
  CHECK(m.voices() == 0, "and over within a second");
}

static void test_files() {
  namespace fs = std::filesystem;
  const fs::path dir = fs::temp_directory_path() / "requiem_echo_test";
  fs::remove_all(dir);
  fs::create_directories(dir / "SD_TEST");
  std::ofstream(dir / "sfx.txt") << "# none\n";
  std::ofstream(dir / "SD_TEST" / "bank.txt")
      << "tone 1 0 1 60 0 0 127 127 64 0 0\ntone 1 1 1 60 0 0 127 127 64 0 0\n# echo program index\necho 1 1\n";
  const ReverbRegisters r = any_room(3);
  SoundLibrary lib;
  std::string err;
  const auto load = [&] { CHECK(load_sound_library(dir.string(), lib, err), "%s", err.c_str()); };
  load();
  const auto& tones = lib.banks["SD_TEST"].tones;
  CHECK(tones.size() == 2 && !tones[0].echo && tones[1].echo, "the marked instrument");
  CHECK(lib.echo == ReverbRegisters{}, "no setting given");
  std::ofstream f(dir / "echo.txt");
  f << "# registers\n";
  for (int v : r) f << v << ' ';
  f.close();
  load();
  CHECK(lib.echo == r, "read back");
  std::ofstream(dir / "echo.txt") << "1 2 3\n";
  load();
  CHECK(lib.echo == ReverbRegisters{}, "one cut short isn't used");
}

// The game says when all sound fades out.
static void test_game() {
  Game g;
  Room hall, between;
  std::string err;
  std::string text = "---\n";
  for (int y = 0; y < 16; ++y) {
    std::string row(16, y == 0 || y >= 12 ? '#' : '.');
    if (y == 11) row[3] = 'P';
    text += row + "\n";
  }
  CHECK(parse_room_text(text, hall, err) && parse_room_text(text, between, err), "%s", err.c_str());
  hall.id = "a";
  between.id = "b";
  between.loading_room = true;
  const auto fades = [&g] {
    int n = 0;
    for (int e : g.take_sound_events()) n += (e & 0xFFFF) == Mixer::FADE_OUT;
    return n;
  };
  g.set_world({hall}, 0);
  g.step(InputFrame{0});
  CHECK(fades() == 0, "not in a room of a stage");
  g.set_world({between}, 0);
  g.step(InputFrame{0});
  g.step(InputFrame{0});
  CHECK(fades() == 1, "once, on the way to another stage");
}

int main() {
  test_plain_echo();
  test_by_the_book();
  test_dying_away();
  test_depth();
  test_mixer();
  test_let_go();
  test_files();
  test_game();
  if (g_failures) { std::printf("%d check(s) failed\n", g_failures); return 1; }
  std::printf("all echo tests passed\n");
  return 0;
}
