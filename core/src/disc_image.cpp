#include "requiem/disc_image.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <sstream>

namespace rq {
namespace {
namespace fs = std::filesystem;

uint32_t le32(const uint8_t* p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; }

std::string upper(std::string s) {
  for (char& c : s) c = char(std::toupper(static_cast<unsigned char>(c)));
  return s;
}

// The rest of a cue line after its keyword: a quoted name, or the next word.
std::string cue_name(std::istringstream& in) {
  std::string rest;
  std::getline(in, rest);
  const size_t a = rest.find_first_not_of(" \t");
  if (a == std::string::npos) return {};
  if (rest[a] == '"') {
    const size_t b = rest.find('"', a + 1);
    return rest.substr(a + 1, b == std::string::npos ? std::string::npos : b - a - 1);
  }
  const size_t b = rest.find_first_of(" \t", a);
  return rest.substr(a, b == std::string::npos ? std::string::npos : b - a);
}

// mm:ss:ff, 75 frames (sectors) a second.
bool msf(const std::string& t, int& sectors) {
  int m = 0, s = 0, f = 0;
  char c1 = 0, c2 = 0;
  std::istringstream in(t);
  if (!(in >> m >> c1 >> s >> c2 >> f) || c1 != ':' || c2 != ':') return false;
  sectors = (m * 60 + s) * 75 + f;
  return true;
}

constexpr uint8_t kSync[12] = {0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00};

}  // namespace

bool parse_cue(const std::string& text, const std::string& dir, std::vector<DiscImage::Track>& out,
               std::string& error) {
  out.clear();
  std::istringstream lines(text);
  std::string line, file;
  while (std::getline(lines, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    std::istringstream in(line);
    std::string word;
    if (!(in >> word)) continue;
    word = upper(word);
    if (word == "FILE") {
      std::string name = cue_name(in);
      // The type (BINARY) follows the name; only binary images are read.
      file = (fs::path(dir) / name).string();
    } else if (word == "TRACK") {
      DiscImage::Track t;
      std::string mode;
      if (!(in >> t.number >> mode)) { error = "bad TRACK line: " + line; return false; }
      mode = upper(mode);
      if (mode == "AUDIO") t.audio = true;
      else if (mode != "MODE2/2352") { error = "track " + std::to_string(t.number) + " is " + mode +
                                               ": only raw MODE2/2352 and AUDIO tracks are read"; return false; }
      if (file.empty()) { error = "TRACK before any FILE"; return false; }
      t.file = file;
      out.push_back(t);
    } else if (word == "INDEX") {
      int n = 0;
      std::string at;
      if (!(in >> n >> at) || out.empty()) { error = "bad INDEX line: " + line; return false; }
      int sectors = 0;
      if (!msf(at, sectors)) { error = "bad time in: " + line; return false; }
      if (n == 1) out.back().file_offset = int64_t(sectors) * DiscImage::kRawSector;
    }
  }
  if (out.empty()) { error = "no tracks in the cue sheet"; return false; }
  return true;
}

bool DiscImage::open(const std::string& cue_path, std::string& error) {
  tracks_.clear();
  files_.clear();
  streams_.clear();
  spans_.clear();
  std::ifstream f(cue_path, std::ios::binary);
  if (!f) { error = "cannot open " + cue_path; return false; }
  std::stringstream ss;
  ss << f.rdbuf();
  if (!parse_cue(ss.str(), fs::path(cue_path).parent_path().string(), tracks_, error)) return false;
  // Each track runs to the next one in the same file, or to the file's end.
  for (size_t i = 0; i < tracks_.size(); ++i) {
    Track& t = tracks_[i];
    std::error_code ec;
    const auto size = fs::file_size(t.file, ec);
    if (ec) { error = "cannot find " + t.file + " (named in the cue sheet)"; return false; }
    int64_t end = int64_t(size);
    if (i + 1 < tracks_.size() && tracks_[i + 1].file == t.file) end = tracks_[i + 1].file_offset;
    t.sectors = int((end - t.file_offset) / kRawSector);
    if (!streams_.count(t.file)) {
      auto s = std::make_unique<std::ifstream>(t.file, std::ios::binary);
      if (!*s) { error = "cannot open " + t.file; return false; }
      streams_[t.file] = std::move(s);
      const uint32_t first = spans_.empty() ? 0 : spans_.back().first + spans_.back().sectors;
      spans_.push_back({t.file, first, uint32_t(size / kRawSector)});
    }
  }
  if (tracks_.front().audio) { error = "the first track is audio: not a data disc"; return false; }

  // The primary volume descriptor, at sector 16.
  uint8_t raw[kRawSector];
  if (!read_raw(16, raw)) { error = "the data track is too short"; return false; }
  const uint8_t* pvd = raw + 24;
  if (pvd[0] != 1 || std::string(reinterpret_cast<const char*>(pvd + 1), 5) != "CD001") {
    error = "no ISO 9660 file system on the data track";
    return false;
  }
  volume_id_ = std::string(reinterpret_cast<const char*>(pvd + 40), 32);
  volume_id_.erase(volume_id_.find_last_not_of(' ') + 1);
  const uint8_t* root = pvd + 156;
  return read_dir(le32(root + 2), le32(root + 10), "", 0, error);
}

bool DiscImage::read_raw(uint32_t lba, uint8_t* out) {
  for (const Span& sp : spans_) {
    if (lba < sp.first || lba >= sp.first + sp.sectors) continue;
    std::ifstream& s = *streams_[sp.file];
    s.clear();
    s.seekg(int64_t(lba - sp.first) * kRawSector);
    return bool(s.read(reinterpret_cast<char*>(out), kRawSector));
  }
  return false;
}

bool DiscImage::read_dir(uint32_t lba, uint32_t size, const std::string& prefix, int depth, std::string& error) {
  if (depth > 16) { error = "folders nested too deep"; return false; }
  uint8_t raw[kRawSector];
  for (uint32_t done = 0; done < size; done += kDataSize, ++lba) {
    if (!read_raw(lba, raw)) { error = "a folder runs off the disc"; return false; }
    const uint8_t* d = raw + 24;
    for (int at = 0; at < kDataSize;) {
      const int len = d[at];
      if (len == 0) break;  // the rest of this sector is unused
      if (at + len > kDataSize || len < 34) { error = "a damaged folder entry"; return false; }
      const uint8_t* r = d + at;
      const int name_len = r[32];
      std::string name(reinterpret_cast<const char*>(r + 33), size_t(name_len));
      at += len;
      if (name_len == 1 && (r[33] == 0 || r[33] == 1)) continue;  // "." and ".."
      if (const size_t semi = name.find(';'); semi != std::string::npos) name.resize(semi);
      if (!name.empty() && name.back() == '.') name.pop_back();
      Entry e;
      e.path = prefix.empty() ? upper(name) : prefix + "/" + upper(name);
      e.lba = le32(r + 2);
      e.size = le32(r + 10);
      e.directory = (r[25] & 2) != 0;
      if (e.directory) {
        files_[e.path] = e;
        if (!read_dir(e.lba, e.size, e.path, depth + 1, error)) return false;
        continue;
      }
      // How the file is stored: the XA extension after the name gives its
      // attributes (form 2 0x1000, interleaved 0x2000, CD audio 0x4000);
      // without one, the first sector's subheader (form 2, real-time, audio
      // or video).
      const int xa = 33 + name_len + ((name_len & 1) ? 0 : 1);
      if (xa + 14 <= len && r[xa + 6] == 'X' && r[xa + 7] == 'A') {
        const int attr = r[xa + 4] << 8 | r[xa + 5];
        e.cd_audio = (attr & 0x4000) != 0;
        e.raw = (attr & 0x7000) != 0;
      } else {
        uint8_t first[kRawSector];
        if (e.size && read_raw(e.lba, first) && std::equal(kSync, kSync + 12, first))
          e.raw = (first[18] & 0x66) != 0;
      }
      files_[e.path] = e;
    }
  }
  return true;
}

const DiscImage::Entry* DiscImage::find(const std::string& path) const {
  const auto it = files_.find(upper(path));
  return it == files_.end() ? nullptr : &it->second;
}

bool DiscImage::read_file(const Entry& e, std::vector<uint8_t>& out, std::string& error) {
  out.clear();
  if (e.directory) { error = e.path + " is a folder"; return false; }
  const uint32_t sectors = (e.size + kDataSize - 1) / kDataSize;
  uint8_t raw[kRawSector];
  if (e.raw) {
    out.reserve(size_t(sectors) * kRawSector);
    for (uint32_t i = 0; i < sectors; ++i) {
      if (!read_raw(e.lba + i, raw)) { error = e.path + " runs off the disc"; return false; }
      out.insert(out.end(), raw, raw + kRawSector);
    }
    return true;
  }
  out.reserve(e.size);
  for (uint32_t i = 0; i < sectors; ++i) {
    if (!read_raw(e.lba + i, raw)) { error = e.path + " runs off the disc"; return false; }
    const uint32_t n = std::min<uint32_t>(kDataSize, e.size - i * kDataSize);
    out.insert(out.end(), raw + 24, raw + 24 + n);
  }
  return true;
}

bool DiscImage::read_file(const std::string& path, std::vector<uint8_t>& out, std::string& error) {
  const Entry* e = find(path);
  if (!e) { error = path + " is not on the disc"; return false; }
  return read_file(*e, out, error);
}

}  // namespace rq
