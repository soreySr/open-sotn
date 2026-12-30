// A pack's own songs beside the disc's, and the Northern Channel's (Dec 30 2026).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "../core/src/ima_adpcm.h"
#include "requiem/game.h"
#include "requiem/song_feed.h"
#include "requiem/sound.h"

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

static void test_adpcm() {
  std::vector<int16_t> out;
  // One channel: starts at 100 with step 7; codes 7, 15, 0 and so on by hand.
  const uint8_t one[] = {100, 0, 0, 0, 0xF7, 0, 0, 0};
  CHECK(decode_ima_adpcm(one, sizeof one, 1, 8, out) && out.size() == 9 && out[0] == 100 && out[1] == 111 && out[2] == 81,
        "a block by hand (%zu: %d %d)", out.size(), out.size() > 1 ? out[1] : 0, out.size() > 2 ? out[2] : 0);
  // Two channels keep apart; a place past the list's end is held to it.
  const uint8_t two[] = {1, 0, 0, 0, 0xFF, 0xFF, 255, 0, 0, 0, 0, 0, 0x77, 0x77, 0x77, 0x77};
  CHECK(decode_ima_adpcm(two, sizeof two, 2, 16, out) && out.size() == 18 && out[0] == 1 && out[1] == -1 && out[2] == 1 && out[3] == 32767,
        "two channels");
  CHECK(decode_ima_adpcm(two, 11, 2, 16, out) && out.size() == 2, "cut short: what it holds");
  CHECK(!decode_ima_adpcm(two, 16, 2, 0, out) && !decode_ima_adpcm(two, 16, 3, 24, out) && !decode_ima_adpcm(two, 16, 2, 12, out) &&
            !decode_ima_adpcm(two, 0, 2, 16, out), "nonsense is refused");
}

static void test_layers() {
  const fs::path dir = fs::temp_directory_path() / "requiem_pack_songs_test";
  fs::remove_all(dir);
  fs::create_directories(dir / "disc");
  fs::create_directories(dir / "mod");
  std::ofstream(dir / "disc" / "music.txt") << "1 a.wav 100 0\n2 b.wav 90 2\n";
  std::ofstream(dir / "mod" / "music.txt") << "2 c.wav 80 0\n1024 d.wav 70 0\n";
  MusicLibrary lib;
  std::string err;
  const std::vector<std::string> dirs = {(dir / "disc").string(), (dir / "none").string(), (dir / "mod").string()};
  CHECK(load_music_library(dirs, lib, err) && lib.entries.size() == 3, "both folders' songs (%zu)", lib.entries.size());
  CHECK(lib.entries[1].file == (dir / "disc" / "a.wav").string() && lib.entries[2].file == (dir / "mod" / "c.wav").string() &&
            lib.entries[2].volume == 80 && lib.entries[1024].file == (dir / "mod" / "d.wav").string(),
        "the later one's over the earlier's, each from its own folder");
  CHECK(!load_music_library(std::vector<std::string>{}, lib, err) && lib.entries.size() == 3, "no folder: no songs");
  fs::remove_all(dir);
}

// A song with a loop's two ends: a ramp, so that each frame tells its place.
static void test_loop_ends() {
  const fs::path dir = fs::temp_directory_path() / "requiem_song_loop_test";
  fs::remove_all(dir);
  fs::create_directories(dir);
  constexpr uint32_t kRate = 44100, kFrames = 30000;
  {
    std::ofstream f(dir / "ramp.wav", std::ios::binary);
    auto put = [&](uint32_t v, int n) { for (int i = 0; i < n; ++i) f.put(char(v >> (8 * i))); };
    f << "RIFF"; put(36 + kFrames * 4, 4); f << "WAVEfmt "; put(16, 4); put(1, 2); put(2, 2); put(kRate, 4); put(kRate * 4, 4); put(4, 2); put(16, 2);
    f << "data"; put(kFrames * 4, 4);
    for (uint32_t i = 0; i < kFrames; ++i) { put(i, 2); put(i, 2); }
  }
  std::ofstream(dir / "music.txt") << "1 ramp.wav 127 0 0.2 0.5\n2 ramp.wav 127 0\n3 ramp.wav 127 0 0.5 0.2\n4 ramp.wav 127 0 0.2 9\n5 ramp.wav 127 2 0.2 0.5\n6 ramp.wav 127 0 0 0.5\n";
  MusicLibrary lib;
  std::string err;
  CHECK(load_music_library(dir.string(), lib, err), "%s", err.c_str());
  const auto read = song_reader(lib);
  const SongFeed::Song s = read(0x301);
  const size_t from = 8820, until = 22050, blend = 1984;
  CHECK(s.ok && s.loops && s.first.back_to == from && s.first.pcm.size() == 2 * until, "its two ends");
  CHECK(s.first.pcm[2 * (until - blend - 1)] == int(until - blend - 1) && std::abs(s.first.pcm[2 * (until - 1)] - int(from)) < 40,
        "its last moments fade into those before the place it goes back to (%d)", s.first.pcm[2 * (until - 1)]);
  Mixer m;
  m.set_music(s.first, s.loop, s.loops);
  std::vector<int16_t> heard(2 * 60000);
  m.mix(heard.data(), 60000);
  // (as loud as 127 is: 0.8)
  auto at = [&](size_t i) { return int(std::lround(heard[2 * i] / 0.8)); };
  CHECK(std::abs(at(100) - 100) < 3 && std::abs(at(until + 100) - int(from + 100)) < 4 &&
            std::abs(at(until + (until - from) + 100) - int(from + 100)) < 5,
        "the opening once, then round between them (%d, %d, %d)", at(100), at(until + 100), at(until + (until - from) + 100));
  for (const int id : {0x302, 0x303, 0x304, 0x305}) {
    const SongFeed::Song whole = read(id);
    CHECK(whole.ok && whole.first.back_to == 0 && whole.first.pcm.size() == 2 * kFrames, "0x%X is whole", id);
  }
  const SongFeed::Song short_end = read(0x306);
  CHECK(short_end.first.back_to == 0 && short_end.first.pcm.size() == 2 * until, "round from its very start");
  fs::remove_all(dir);
}

// The Northern Channel: its rooms ask for the song, whose opening is heard
// once, and which then goes round for as long as he is there.
static void test_channel() {
  Game g;
  std::string err;
  const std::string packs = std::string(REQUIEM_CONTENT_DIR) + "/packs";
  CHECK(g.load_packs({packs}, err) > 0, "%s", err.c_str());
  int room = -1;
  for (int i = 0; i < g.room_count(); ++i)
    if (g.world_room(i).id == "nch_01") room = i;
  CHECK(room >= 0, "its room is there");
  if (room < 0) return;
  g.enter_room(room);
  for (int i = 0; i < 90; ++i) g.step({});
  CHECK(g.music_id() == 0x700, "it asks for its own song (0x%X)", g.music_id());

  MusicLibrary lib;
  CHECK(load_music_library(g.pack_media().music, lib, err), "%s", err.c_str());
  const SongFeed::Song song = song_reader(lib)(0x700);
  const size_t frames = song.first.pcm.size() / 2, back = song.first.back_to;
  CHECK(song.ok && song.loops && song.loop.pcm.empty() && song.first.rate == 37800, "it is read, and goes round");
  CHECK(back == size_t(std::lround(58.91 * 37800)) && frames == size_t(std::lround(183.405 * 37800)), "where the owner chose (%zu, %zu)", back, frames);
  if (!song.ok || !back) return;

  // Through the mixer: twice round after the opening.
  Mixer m;
  m.set_music(song.first, song.loop, song.loops);
  const double step = 44100 / 37800.0;
  const size_t start = size_t(double(back) * step), turn = size_t(double(frames) * step), round = turn - start;
  std::vector<int16_t> heard(2 * (turn + round + 2 * 44100));
  for (size_t at = 0; at < heard.size(); at += 1470) m.mix(heard.data() + at, int(std::min<size_t>(1470, heard.size() - at) / 2));
  if (const char* to = std::getenv("REQUIEM_HEARD"))  // to listen to it: 44100 Hz, 16-bit, stereo
    std::ofstream(to, std::ios::binary).write(reinterpret_cast<const char*>(heard.data()), std::streamsize(heard.size() * 2));
  for (const size_t again : {turn, turn + round}) {
    // The same music, to within a few frames.
    double best = 0;
    for (int by = -6; by <= 6; ++by) {
      double both = 0, a = 0, b = 0;
      for (size_t i = 100; i < 44100; ++i) {
        const double x = heard[2 * (start + i)], y = heard[2 * (again + i + size_t(by + 6)) - 12];
        both += x * y; a += x * x; b += y * y;
      }
      if (a > 0 && b > 0) best = std::max(best, both / std::sqrt(a * b));
    }
    CHECK(best > 0.95, "it goes back to its place (%f)", best);
  }
}

int main() {
  test_adpcm();
  test_layers();
  test_loop_ends();
  test_channel();
  if (g_failures) { std::printf("%d failures\n", g_failures); return 1; }
  std::printf("pack song tests passed\n");
  return 0;
}
