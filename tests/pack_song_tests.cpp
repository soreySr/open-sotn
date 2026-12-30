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

// The Northern Channel: its rooms ask for the song, which plays to its end and
// starts over, for as long as he is there.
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
  const std::vector<int16_t>& pcm = song.first.pcm;
  const size_t frames = pcm.size() / 2;
  CHECK(song.ok && song.loops && song.loop.pcm.empty() && song.first.rate == 37800, "it is read, and goes round");
  CHECK(frames > size_t(205 * 37800) && frames < size_t(206 * 37800), "all of it (%zu)", frames);
  if (!song.ok) return;
  // Silence at neither end: the end has faded out, the start comes at once.
  auto loud = [&](size_t from, size_t n) {
    double sum = 0;
    for (size_t i = 2 * from; i < 2 * (from + n); ++i) sum += double(pcm[i]) * pcm[i];
    return std::sqrt(sum / double(2 * n));
  };
  CHECK(loud(0, 3780) > 300 && loud(frames - 100, 100) < 40, "%f %f", loud(0, 3780), loud(frames - 100, 100));

  // Through the mixer, twice round and into the third.
  Mixer m;
  m.set_music(song.first, song.loop, song.loops);
  const size_t round = size_t(std::ceil(double(frames - 1) * 44100 / 37800));
  std::vector<int16_t> heard(2 * (2 * round + 44100));
  for (size_t at = 0; at < heard.size(); at += 1470) m.mix(heard.data() + at, int(std::min<size_t>(1470, heard.size() - at) / 2));
  for (const size_t start : {round, 2 * round}) {
    int most = 0;
    for (size_t i = 0; i < 2 * 44100; ++i) most = std::max(most, std::abs(heard[2 * start + i] - heard[i]));
    double sum = 0;
    for (size_t i = 0; i < 2 * 44100; ++i) sum += std::abs(double(heard[2 * start + i]));
    CHECK(sum > 0 && most < 2000, "round %zu starts as the first did (%d)", start / round, most);
  }
}

int main() {
  test_adpcm();
  test_layers();
  test_channel();
  if (g_failures) { std::printf("%d failures\n", g_failures); return 1; }
  std::printf("pack song tests passed\n");
  return 0;
}
