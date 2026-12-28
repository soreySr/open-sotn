#pragma once
// A made-up disc for tests of the importer.
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <string>
#include <vector>

// A made-up disc in `dir`: raw sectors with an ISO 9660 file system holding
// `files` (paths at most two folders deep), and `films` in its root, given as
// whole raw sectors. Returns its cue sheet.
inline std::string make_disc(const std::filesystem::path& dir, std::map<std::string, std::vector<uint8_t>> files,
                             const std::map<std::string, std::vector<uint8_t>>& films = {}) {
  files.insert(films.begin(), films.end());
  using Bytes = std::vector<uint8_t>;
  std::vector<Bytes> sectors(17, Bytes(2048, 0));
  const auto both = [](Bytes& b, size_t at, uint32_t v) {
    for (int k = 0; k < 4; ++k) b[at + size_t(k)] = b[at + 7 - size_t(k)] = uint8_t(v >> (8 * k));
  };
  const auto entry = [&](const std::string& name, uint32_t lba, uint32_t size, bool folder) {
    Bytes r(33 + name.size() + (name.size() % 2 ? 0 : 1), 0);
    r[0] = uint8_t(r.size());
    both(r, 2, lba);
    both(r, 10, size);
    r[25] = folder ? 2 : 0;
    r[32] = uint8_t(name.size());
    std::copy(name.begin(), name.end(), r.begin() + 33);
    return r;
  };
  // A folder and what is in it, the contents first; returns where its list is.
  const std::function<uint32_t(const std::string&)> put_folder = [&](const std::string& prefix) {
    Bytes list;
    std::string last;
    for (const auto& [path, data] : files) {
      if (path.compare(0, prefix.size(), prefix) != 0) continue;
      const std::string rest = path.substr(prefix.size());
      const size_t slash = rest.find('/');
      const std::string name = rest.substr(0, slash);
      if (name == last) continue;
      last = name;
      Bytes r;
      if (slash != std::string::npos) {
        r = entry(name, put_folder(prefix + name + "/"), 2048, true);
      } else if (films.count(path)) {
        r = entry(name + ";1", uint32_t(sectors.size()), uint32_t(data.size() / 2352 * 2048), false);
        for (size_t at = 0; at < data.size(); at += 2352) sectors.emplace_back(data.begin() + long(at), data.begin() + long(at + 2352));
      } else {
        r = entry(name + ";1", uint32_t(sectors.size()), uint32_t(data.size()), false);
        for (size_t at = 0; at < data.size(); at += 2048) {
          Bytes s(data.begin() + long(at), data.begin() + long(std::min(data.size(), at + 2048)));
          s.resize(2048);
          sectors.push_back(std::move(s));
        }
      }
      list.insert(list.end(), r.begin(), r.end());
    }
    list.resize(2048);
    sectors.push_back(list);
    return uint32_t(sectors.size() - 1);
  };
  const uint32_t root = put_folder("");
  Bytes& pvd = sectors[16];
  pvd[0] = 1;
  std::memcpy(&pvd[1], "CD001", 5);
  both(pvd, 158, root);
  both(pvd, 166, 2048);
  std::filesystem::create_directories(dir);
  std::ofstream bin(dir / "made_up.bin", std::ios::binary);
  for (const Bytes& s : sectors) {
    if (s.size() == 2352) { bin.write(reinterpret_cast<const char*>(s.data()), 2352); continue; }
    Bytes raw(2352, 0);
    std::fill(raw.begin() + 1, raw.begin() + 11, uint8_t(0xFF));
    raw[15] = 2;
    raw[18] = 8;  // data, form 1
    std::copy(s.begin(), s.end(), raw.begin() + 24);
    bin.write(reinterpret_cast<const char*>(raw.data()), 2352);
  }
  const std::string cue = (dir / "made_up.cue").string();
  std::ofstream(cue) << "FILE \"made_up.bin\" BINARY\n  TRACK 01 MODE2/2352\n    INDEX 01 00:00:00\n";
  return cue;
}
