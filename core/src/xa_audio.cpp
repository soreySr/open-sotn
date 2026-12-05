#include "requiem/xa_audio.h"

#include <algorithm>

namespace rq {
namespace {

// The prediction filters (a new sample adds (last * a + the one before * b)
// / 64); each side of a stereo stream keeps its own last two samples.
constexpr int kPredict[4][2] = {{0, 0}, {60, 0}, {115, -52}, {98, -55}};

struct Side { int last = 0, before = 0; };

void decode_group(const uint8_t* g, bool stereo, Side sides[2], std::vector<int16_t>& pcm) {
  int16_t units[8][28];
  for (int u = 0; u < 8; ++u) {
    const int param = g[4 + u];
    const int shift = (param & 15) > 12 ? 9 : (param & 15);
    const int* k = kPredict[(param >> 4) & 3];
    Side& s = sides[stereo ? (u & 1) : 0];
    for (int j = 0; j < 28; ++j) {
      const int byte = g[16 + j * 4 + u / 2];
      int n = (u & 1) ? byte >> 4 : byte & 15;
      if (n >= 8) n -= 16;
      int v = (n * 4096) >> shift;
      v += (s.last * k[0] + s.before * k[1] + 32) >> 6;
      v = std::clamp(v, -32768, 32767);
      units[u][j] = int16_t(v);
      s.before = s.last;
      s.last = v;
    }
  }
  if (stereo) {
    for (int u = 0; u < 8; u += 2)
      for (int j = 0; j < 28; ++j) { pcm.push_back(units[u][j]); pcm.push_back(units[u + 1][j]); }
  } else {
    for (int u = 0; u < 8; ++u)
      for (int j = 0; j < 28; ++j) pcm.push_back(units[u][j]);
  }
}

}  // namespace

bool decode_xa_song(const std::vector<uint8_t>& file, std::vector<int16_t>& pcm, int& rate, int& channels) {
  if (file.size() < 12 || std::string(file.begin(), file.begin() + 4) != "RQXA") return false;
  auto u32 = [&](size_t o) { return uint32_t(file[o]) | uint32_t(file[o + 1]) << 8 | uint32_t(file[o + 2]) << 16 | uint32_t(file[o + 3]) << 24; };
  if (u32(4) != 1) return false;
  const size_t sectors = u32(8);
  if (file.size() < 12 + sectors * size_t(kXaSectorBytes)) return false;
  pcm.clear();
  pcm.reserve(sectors * kXaGroups * 224);
  rate = 37800;
  channels = 2;
  Side sides[2];
  for (size_t k = 0; k < sectors; ++k) {
    const uint8_t* s = file.data() + 12 + k * size_t(kXaSectorBytes);
    const int coding = s[0];
    const bool stereo = coding & 1;
    channels = stereo ? 2 : 1;
    rate = (coding & 4) ? 18900 : 37800;
    if (coding & 0x10) continue;  // 8-bit samples: not used by the game
    for (int g = 0; g < kXaGroups; ++g) decode_group(s + 1 + g * kXaGroupBytes, stereo, sides, pcm);
  }
  return true;
}

}  // namespace rq
