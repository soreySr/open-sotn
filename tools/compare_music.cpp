// Checks the importer's compressed songs against WAVs decoded by
// tools/convert_music.py: each <dir>/xa_NNN.rqxa must decode to the same
// samples, rate and channel count as <wav dir>/xa_NNN.wav, and music.txt
// must list the same entries.
//
//   c++ -std=c++20 -O2 -Icore/include tools/compare_music.cpp core/src/xa_audio.cpp -o compare_music
//   ./compare_music <imported music dir> <converted music dir>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "requiem/xa_audio.h"

namespace fs = std::filesystem;

static std::vector<uint8_t> slurp(const fs::path& p) {
  std::ifstream f(p, std::ios::binary);
  return std::vector<uint8_t>(std::istreambuf_iterator<char>(f), {});
}

static std::string text_with(const fs::path& p, const std::string& from, const std::string& to) {
  std::ifstream f(p);
  std::string s((std::istreambuf_iterator<char>(f)), {});
  for (size_t at = 0; (at = s.find(from, at)) != std::string::npos; at += to.size()) s.replace(at, from.size(), to);
  return s;
}

int main(int argc, char** argv) {
  if (argc != 3) { std::fprintf(stderr, "usage: compare_music <imported dir> <wav dir>\n"); return 2; }
  const fs::path game = argv[1], wavs = argv[2];
  int songs = 0, bad = 0;
  if (text_with(game / "music.txt", ".rqxa", ".wav") != text_with(wavs / "music.txt", ".rqxa", ".wav")) {
    std::printf("music.txt lists different entries\n");
    ++bad;
  }
  for (const auto& e : fs::directory_iterator(game)) {
    if (e.path().extension() != ".rqxa") continue;
    ++songs;
    std::vector<int16_t> pcm;
    int rate = 0, channels = 0;
    const fs::path wav = wavs / (e.path().stem().string() + ".wav");
    const std::vector<uint8_t> w = slurp(wav);
    if (!rq::decode_xa_song(slurp(e.path()), pcm, rate, channels) || w.size() < 44) {
      std::printf("%s: cannot compare\n", e.path().filename().string().c_str());
      ++bad;
      continue;
    }
    const int w_rate = w[24] | w[25] << 8 | w[26] << 16, w_channels = w[22];
    const bool same = w_rate == rate && w_channels == channels && w.size() - 44 == pcm.size() * 2 &&
                      std::equal(pcm.begin(), pcm.end(), reinterpret_cast<const int16_t*>(w.data() + 44));
    if (!same) { std::printf("%s differs\n", e.path().filename().string().c_str()); ++bad; }
  }
  std::printf("%d songs compared: %s\n", songs, bad ? "differences" : "identical");
  return bad ? 1 : 0;
}
