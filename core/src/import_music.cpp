// Importing the songs and spoken lines: each distinct song in the game's
// music table is copied out of the streamed audio file, still compressed,
// into the disc pack's music/xa_NNN.rqxa (decoded when it plays; see
// core/include/requiem/xa_audio.h), and music.txt lists the table's
// entries. Where things are comes from content/importer/music.json. Songs
// are named and cut as tools/convert_music.py does, so each decodes to the
// same sound as its xa_NNN.wav.
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <tuple>

#include "requiem/import_gfx.h"
#include "requiem/importer.h"
#include "requiem/json.h"
#include "requiem/xa_audio.h"

namespace rq {
namespace {
namespace fs = std::filesystem;

uint32_t num(const Json& v) {
  if (v.is_number()) return uint32_t(v.n);
  return uint32_t(std::stoul(v.as_string("0"), nullptr, 0));
}

struct Row { uint32_t group; int32_t length; int file, channel, volume; uint32_t then; };
using SongKey = std::tuple<uint32_t, int, int, int32_t>;  // group, channel, file, length

}  // namespace

bool import_music(DiscImage& disc, const std::string& content_dir, const std::string& pack_dir,
                  ImportProgress progress, void* user, float from, float to, std::string& error) {
  Json cfg;
  {
    std::ifstream f(fs::path(content_dir) / "importer" / "music.json", std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    if (!f || !parse_json(ss.str(), cfg, error)) { error = "importer/music.json: " + error; return false; }
  }
  std::vector<uint8_t> dra_bytes;
  if (!disc.read_file("DRA.BIN", dra_bytes, error)) return false;
  const Memory dra{&dra_bytes, kDraBase};
  const DiscImage::Entry* stream = disc.find(cfg["stream"].as_string());
  if (!stream) { error = cfg["stream"].as_string() + " is not on the disc"; return false; }

  const uint32_t table = num(cfg["table"]), end = num(cfg["table_end"]);
  if (!dra.has(table, end - table)) { error = "the music table is outside DRA.BIN"; return false; }
  std::vector<Row> rows;
  for (uint32_t e = table; e + 16 <= end; e += 16)
    rows.push_back({dra.u32(e), int32_t(dra.u32(e + 4)), dra.u8(e + 8), dra.u8(e + 9), dra.u8(e + 10), dra.u32(e + 12)});

  // Songs are numbered in the order they first appear, those starting at
  // the very beginning of the stream file after the rest.
  std::map<SongKey, int> songs;
  std::vector<SongKey> order;
  for (bool late : {false, true})
    for (const Row& r : rows) {
      if (r.length <= 0 || (r.group == 0) != late) continue;
      const SongKey key{r.group, r.channel, r.file, r.length};
      if (songs.emplace(key, int(order.size())).second) order.push_back(key);
    }
  auto name_of = [](int n) { char b[16]; std::snprintf(b, sizeof b, "xa_%03d", n); return std::string(b); };

  const fs::path out = fs::path(pack_dir) / "music";
  std::error_code ec;
  fs::create_directories(out, ec);
  const int channels = cfg["channels"].as_int();
  const double per_frame = cfg["sectors_per_frame"].n;
  std::vector<uint8_t> raw(DiscImage::kRawSector);
  for (size_t n = 0; n < order.size(); ++n) {
    const auto& [group, channel, file_no, length] = order[n];
    // The song's own sectors: every 8th from its group plus its channel,
    // skipping any that belong to another file or channel.
    const long count = long(std::nearbyint(double(length) * per_frame));
    std::vector<uint8_t> b{'R', 'Q', 'X', 'A', 1, 0, 0, 0, 0, 0, 0, 0};
    uint32_t kept = 0;
    for (long k = 0; k < count; ++k) {
      const uint32_t lba = stream->lba + group + uint32_t(channel) + uint32_t(channels) * uint32_t(k);
      if (!disc.read_raw(lba, raw.data())) break;
      if (!(raw[18] & 4) || raw[17] != channel || raw[16] != file_no) continue;  // not an audio sector of this song
      b.push_back(raw[19]);
      b.insert(b.end(), raw.begin() + 24, raw.begin() + 24 + kXaGroups * kXaGroupBytes);
      ++kept;
    }
    if (!kept) continue;
    for (int i = 0; i < 4; ++i) b[8 + size_t(i)] = uint8_t(kept >> (8 * i));
    std::ofstream f(out / (name_of(int(n)) + ".rqxa"), std::ios::binary | std::ios::trunc);
    f.write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size()));
    if (!f) { error = "cannot write " + name_of(int(n)) + ".rqxa"; return false; }
    if (progress && n % 16 == 0) progress(user, "Music", from + (to - from) * float(n) / float(order.size()));
  }

  std::ostringstream t;
  t << "# entry file volume then  (music ID = entry + 0x300; then: 1 next entry loops, 0 loops, 2 once)\n";
  for (size_t i = 0; i < rows.size(); ++i) {
    const Row& r = rows[i];
    if (r.length <= 0) continue;
    t << i << ' ' << name_of(songs[{r.group, r.channel, r.file, r.length}]) << ".rqxa " << r.volume << ' ' << r.then << '\n';
  }
  std::ofstream f(out / "music.txt", std::ios::binary | std::ios::trunc);
  f << t.str();
  if (!f) { error = "cannot write music.txt"; return false; }
  std::printf("music: %zu songs and spoken lines\n", order.size());
  return true;
}

}  // namespace rq
