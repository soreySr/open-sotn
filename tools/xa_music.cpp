// Decode the PlayStation's streamed (XA-ADPCM) audio from your own disc image
// into WAV files, one per track of each interleaved channel.
//
//   c++ -std=c++17 -O2 tools/xa_music.cpp -o xa_music
//   ./xa_music "<Track 1>.bin" <first sector of the stream file> <song list> <out dir>
//
// Normally run by tools/convert_music.py, which builds the song list from
// the game's own music table. The disc image must be raw (2352-byte
// sectors, as a .bin/.cue rip is). Output: <out dir>/<name>.wav (16-bit,
// stereo or mono, 37800 or 18900 Hz as the sectors say).
//
// Format: a sector's subheader (file, channel, submode, coding) follows the
// 12-byte sync and 4-byte header; audio sectors (submode bit 2) hold 18
// groups of 128 bytes: 16 bytes of per-unit shift/filter parameters, then
// 28 words of 4 bytes, 8 units of 28 4-bit samples (units alternate left /
// right in stereo). Keep the output outside the repository: it comes from
// your copy of the game.
#include <cstdint>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

namespace {

constexpr int kSector = 2352;
constexpr int kF0[4] = {0, 60, 115, 98}, kF1[4] = {0, 0, -52, -55};

struct Channel {
  int old[2] = {0, 0}, older[2] = {0, 0};
  std::vector<int16_t> pcm;
  int rate = 37800, chans = 2, first = -1, sectors = 0, index = 0;
};

void write_wav(const std::string& path, const std::vector<int16_t>& pcm, int rate, int chans) {
  FILE* f = std::fopen(path.c_str(), "wb");
  if (!f) return;
  const uint32_t data = uint32_t(pcm.size() * 2), riff = 36 + data, fmt_len = 16, byte_rate = uint32_t(rate * chans * 2);
  const uint16_t pcm_fmt = 1, ch = uint16_t(chans), align = uint16_t(chans * 2), bits = 16;
  const uint32_t r = uint32_t(rate);
  std::fwrite("RIFF", 1, 4, f); std::fwrite(&riff, 4, 1, f); std::fwrite("WAVEfmt ", 1, 8, f);
  std::fwrite(&fmt_len, 4, 1, f); std::fwrite(&pcm_fmt, 2, 1, f); std::fwrite(&ch, 2, 1, f);
  std::fwrite(&r, 4, 1, f); std::fwrite(&byte_rate, 4, 1, f); std::fwrite(&align, 2, 1, f); std::fwrite(&bits, 2, 1, f);
  std::fwrite("data", 1, 4, f); std::fwrite(&data, 4, 1, f);
  std::fwrite(pcm.data(), 2, pcm.size(), f);
  std::fclose(f);
}

void decode_sector(const uint8_t* s, Channel& c) {
  const uint8_t coding = s[19];
  const bool stereo = coding & 1;
  c.chans = stereo ? 2 : 1;
  c.rate = (coding & 4) ? 18900 : 37800;
  if (coding & 0x10) return;  // 8-bit samples: not used here
  const uint8_t* g = s + 24;
  for (int grp = 0; grp < 18; ++grp, g += 128) {
    int16_t unit_out[8][28];
    for (int u = 0; u < 8; ++u) {
      const uint8_t p = g[4 + u];
      const int shift = p & 15, filt = (p >> 4) & 3;
      const int side = stereo ? (u & 1) : 0;
      int& o = c.old[side];
      int& oo = c.older[side];
      for (int j = 0; j < 28; ++j) {
        const uint8_t b = g[16 + j * 4 + u / 2];
        int n = (u & 1) ? (b >> 4) : (b & 15);
        if (n >= 8) n -= 16;
        int v = (n << 12) >> (shift > 12 ? 9 : shift);
        v += (o * kF0[filt] + oo * kF1[filt] + 32) >> 6;
        v = v < -32768 ? -32768 : (v > 32767 ? 32767 : v);
        unit_out[u][j] = int16_t(v);
        oo = o;
        o = v;
      }
    }
    if (stereo) {
      for (int u = 0; u < 8; u += 2)
        for (int j = 0; j < 28; ++j) { c.pcm.push_back(unit_out[u][j]); c.pcm.push_back(unit_out[u + 1][j]); }
    } else {
      for (int u = 0; u < 8; ++u)
        for (int j = 0; j < 28; ++j) c.pcm.push_back(unit_out[u][j]);
    }
  }
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 5) {
    std::fprintf(stderr, "usage: xa_music <bin> <first sector of the stream file> <song list> <out dir>\n");
    return 1;
  }
  FILE* in = std::fopen(argv[1], "rb");
  FILE* list = std::fopen(argv[3], "r");
  if (!in || !list) { std::fprintf(stderr, "cannot open the disc image or the list\n"); return 1; }
  const long base = std::atol(argv[2]);
  const std::string out = argv[4];
  // Each line: name offset channel file sectors. A song's sectors are every
  // 8th sector from its offset (the 8 channels take turns); sectors of
  // another file or channel are skipped.
  char name[128];
  long offset = 0, sectors = 0;
  int channel = 0, file = 0, written = 0, mismatched = 0;
  std::vector<uint8_t> s(kSector);
  while (std::fscanf(list, "%127s %ld %d %d %ld", name, &offset, &channel, &file, &sectors) == 5) {
    Channel c;
    for (long k = 0; k < sectors; ++k) {
      std::fseek(in, (base + offset + 8 * k) * kSector, SEEK_SET);
      if (std::fread(s.data(), 1, kSector, in) != size_t(kSector)) break;
      if (!(s[18] & 4) || s[17] != channel || s[16] != file) { ++mismatched; continue; }
      decode_sector(s.data(), c);
    }
    if (c.pcm.empty()) continue;
    write_wav(out + "/" + name + ".wav", c.pcm, c.rate, c.chans);
    ++written;
  }
  std::fclose(list);
  std::fclose(in);
  std::printf("%d songs written to %s (%d sectors skipped as another stream's)\n", written, out.c_str(), mismatched);
  return 0;
}
