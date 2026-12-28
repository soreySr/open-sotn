// Importing the endings' two films and the logo's (movie.h): their pictures as they are on
// the disc, still compressed, and their sound as two more songs. Which films,
// and where they end, comes from content/importer/ending.json ("films").
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "requiem/importer.h"
#include "requiem/json.h"
#include "requiem/movie.h"

namespace rq {

bool import_movies(DiscImage& disc, const std::string& content_dir, const std::string& pack_dir, std::string& error) {
  namespace fs = std::filesystem;
  Json cfg;
  {
    std::ifstream f(fs::path(content_dir) / "importer" / "ending.json", std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    if (!f || !parse_json(ss.str(), cfg, error)) { error = "importer/ending.json: " + error; return false; }
  }
  const fs::path pictures = fs::path(pack_dir) / "sprites", songs = fs::path(pack_dir) / "music";
  std::error_code ec;
  fs::create_directories(pictures, ec);
  fs::create_directories(songs, ec);
  const auto save = [&](const fs::path& to, const std::vector<uint8_t>& b) {
    std::ofstream f(to, std::ios::binary | std::ios::trunc);
    f.write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size()));
    f.close();
    if (!f) error = "cannot write " + to.filename().string();
    return bool(f);
  };
  std::string list;
  for (const Json& film : cfg["films"].a) {
    const std::string file = film.a[0].as_string(), name = film.a[2].as_string();
    // Nothing of an earlier import stays behind for a film that isn't there.
    fs::remove(pictures / (name + ".rqmv"), ec);
    fs::remove(songs / ("movie_" + name + ".rqxa"), ec);
    const DiscImage::Entry* e = disc.find(file);
    MovieCutter cut(film.a[1].as_int());
    std::vector<uint8_t> raw(DiscImage::kRawSector);
    for (uint32_t n = 0; e && n < (e->size + DiscImage::kDataSize - 1) / DiscImage::kDataSize; ++n)
      if (!disc.read_raw(e->lba + n, raw.data()) || !cut.add(raw.data())) break;
    if (!cut.pictures()) {
      std::printf("film %s: %s, so the game goes on without it\n", file.c_str(), e ? "no pictures found" : "not on the disc");
      continue;
    }
    if (!save(pictures / (name + ".rqmv"), cut.film())) return false;
    if (cut.has_sound()) {
      if (!save(songs / ("movie_" + name + ".rqxa"), cut.sound())) return false;
      list += std::to_string(film.a[3].as_int()) + " movie_" + name + ".rqxa 127 2\n";
    }
    std::printf("film %s: %d pictures%s\n", file.c_str(), cut.pictures(), cut.has_sound() ? " and their sound" : ", no sound");
  }
  if (list.empty()) return true;
  std::ofstream f(songs / "music.txt", std::ios::binary | std::ios::app);
  f << list;
  f.close();
  if (!f) { error = "cannot write music.txt"; return false; }
  return true;
}

}  // namespace rq
