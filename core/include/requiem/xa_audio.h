#pragma once
// Songs and spoken lines kept in the console's own compressed streamed
// audio (XA-ADPCM), as the importer copies them from the player's disc
// (music/xa_NNN.rqxa), decoded when a song starts to play.
//
// RQXA (little-endian): "RQXA", u32 version 1, u32 sector count, then per
// sector its coding byte (bit 0 stereo, bit 2 half rate (18900 Hz instead
// of 37800), bit 4 8-bit samples: not used) and its 18 sound groups of 128
// bytes. A group is 16 bytes of shift/filter parameters (units 0-7 at bytes
// 4-11), then 28 words of 4 bytes holding 8 units of 28 4-bit samples;
// in stereo, units alternate left and right.
#include <cstdint>
#include <string>
#include <vector>

namespace rq {

constexpr int kXaGroups = 18, kXaGroupBytes = 128, kXaSectorBytes = 1 + kXaGroups * kXaGroupBytes;

// Decodes an RQXA file's bytes into 16-bit samples (interleaved when
// stereo), with the rate and channel count its sectors give. False if it
// isn't one.
bool decode_xa_song(const std::vector<uint8_t>& file, std::vector<int16_t>& pcm, int& rate, int& channels);

}  // namespace rq
