#pragma once
// IMA ADPCM sound in a WAV file (format 0x11): four bits a sample, a quarter
// of 16-bit PCM. A pack's own songs can be kept this way.
#include <cstddef>
#include <cstdint>
#include <vector>

namespace rq {

constexpr int kWavImaAdpcm = 0x11;

// Decodes a data chunk of `block`-byte blocks into 16-bit samples, the
// channels interleaved. A last block cut short gives what it holds. False if
// the numbers can't be right, or there is no sound in it.
bool decode_ima_adpcm(const uint8_t* data, size_t bytes, int channels, int block, std::vector<int16_t>& out);

}  // namespace rq
