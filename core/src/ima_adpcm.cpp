// The format is the IMA's public one, as WAV files hold it: each block opens
// with four bytes a channel (its first sample, its step's place in the list),
// then the channels take turns, four bytes (eight samples) each.
#include "ima_adpcm.h"

#include <algorithm>

namespace rq {
namespace {

constexpr int kSteps[] = {
    7,     8,     9,     10,    11,    12,    13,    14,    16,    17,    19,    21,    23,    25,    28,
    31,    34,    37,    41,    45,    50,    55,    60,    66,    73,    80,    88,    97,    107,   118,
    130,   143,   157,   173,   190,   209,   230,   253,   279,   307,   337,   371,   408,   449,   494,
    544,   598,   658,   724,   796,   876,   963,   1060,  1166,  1282,  1411,  1552,  1707,  1878,  2066,
    2272,  2499,  2749,  3024,  3327,  3660,  4026,  4428,  4871,  5358,  5894,  6484,  7132,  7845,  8630,
    9493,  10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};
constexpr int kLastStep = int(sizeof kSteps / sizeof kSteps[0]) - 1;

struct Channel {
  int sample = 0, place = 0;
  int16_t next(int code) {
    const int step = kSteps[place], size = code & 7;
    int by = step >> 3;
    for (int bit = 0; bit < 3; ++bit)
      if (size >> bit & 1) by += step >> (2 - bit);
    sample = std::clamp(code & 8 ? sample - by : sample + by, -32768, 32767);
    place = std::clamp(place + (size < 4 ? -1 : (size - 3) * 2), 0, kLastStep);
    return int16_t(sample);
  }
};

}  // namespace

bool decode_ima_adpcm(const uint8_t* data, size_t bytes, int channels, int block, std::vector<int16_t>& out) {
  out.clear();
  if (channels < 1 || channels > 2) return false;
  const size_t turn = 4 * size_t(channels);  // bytes until a channel's turn comes again
  if (block < int(turn) || size_t(block) % turn) return false;
  out.reserve(bytes * 2);
  for (size_t at = 0; at + turn <= bytes; at += size_t(block)) {
    const uint8_t* b = data + at;
    const size_t turns = std::min(size_t(block), bytes - at) / turn - 1;
    Channel ch[2];
    for (int c = 0; c < channels; ++c) {
      ch[c].sample = int16_t(uint16_t(b[4 * c] | b[4 * c + 1] << 8));
      ch[c].place = std::min(int(b[4 * c + 2]), kLastStep);
      out.push_back(int16_t(ch[c].sample));
    }
    for (size_t t = 1; t <= turns; ++t)
      for (int i = 0; i < 8; ++i)
        for (int c = 0; c < channels; ++c) {
          const int pair = b[t * turn + 4 * size_t(c) + size_t(i / 2)];
          out.push_back(ch[c].next(i % 2 ? pair >> 4 : pair & 15));
        }
  }
  return !out.empty();
}

}  // namespace rq
