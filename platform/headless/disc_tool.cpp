// requiem_disc: looks inside a disc image with the importer's own reader.
//
//   requiem_disc identify CUE          which release it is, and whether it can be imported
//   requiem_disc import CUE CACHE      imports the disc into a disc cache, as the game does
//   requiem_disc stage CUE FILE OUT    a stage program's rooms, layers, tiles and objects as JSON
//   requiem_disc list CUE              every file: path, first sector, size, form
//   requiem_disc verify CUE DIR        compares each file with a copy in DIR
//   requiem_disc extract CUE DIR       writes every file into DIR
//
// For checking the reader against files already copied off the same disc.
// What it extracts comes from your own disc: keep it outside the repository.
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "requiem/disc_image.h"
#include "requiem/importer.h"
#include "requiem/stage_file.h"

using namespace rq;
namespace fs = std::filesystem;

int main(int argc, char** argv) {
  if (argc < 3) {
    std::fprintf(stderr, "usage: requiem_disc import|identify|list|verify|extract CUE [DIR]\n");
    return 2;
  }
  const std::string cmd = argv[1];
  DiscImage disc;
  std::string err;
  if (!disc.open(argv[2], err)) {
    std::fprintf(stderr, "error: %s\n", err.c_str());
    return 1;
  }
  if (cmd == "import") {
    if (argc < 4) {
      std::fprintf(stderr, "import needs a cache folder\n");
      return 2;
    }
    auto show = [](void*, const char* what, float done) { std::printf("[%3d%%] %s\n", int(done * 100), what); };
    if (!import_disc(argv[2], REQUIEM_CONTENT_DIR, argv[3], show, nullptr, err)) {
      std::fprintf(stderr, "error: %s\n", err.c_str());
      return 1;
    }
    return 0;
  }
  if (cmd == "stage") {
    if (argc < 5) {
      std::fprintf(stderr, "stage needs a file on the disc and an output file\n");
      return 2;
    }
    std::vector<uint8_t> bin;
    StageFile st;
    if (!disc.read_file(argv[3], bin, err) || !st.parse(bin, err)) {
      std::fprintf(stderr, "error: %s\n", err.c_str());
      return 1;
    }
    std::ofstream o(argv[4]);
    auto hex = [](const uint8_t* p, size_t n) {
      static const char* d = "0123456789abcdef";
      std::string s;
      for (size_t i = 0; i < n; ++i) { s += d[p[i] >> 4]; s += d[p[i] & 15]; }
      return s;
    };
    o << "{\"rooms\": [";
    for (size_t i = 0; i < st.rooms.size(); ++i) {
      const auto& r = st.rooms[i];
      o << (i ? "," : "") << "[" << r.left << "," << r.top << "," << r.right << "," << r.bottom << "," << r.layers << ","
        << r.tile_set << "," << r.gfx << "," << r.layout << "]";
    }
    auto layer = [&](const StageFile::Layer& l) {
      o << "{\"tilemap\": " << l.tilemap << ", \"tile_set\": " << l.tile_set << ", \"left\": " << l.left
        << ", \"top\": " << l.top << ", \"right\": " << l.right << ", \"bottom\": " << l.bottom
        << ", \"scroll\": " << l.scroll_mode << ", \"high\": "
        << (l.hide_on_map | l.save_room << 1 | l.loading_room << 2 | l.unused_flag << 3) << ", \"z\": " << l.z
        << ", \"flags\": " << l.flags << "}";
    };
    o << "],\n\"layer_sets\": [";
    for (size_t i = 0; i < st.layer_sets.size(); ++i) {
      const auto& s = st.layer_sets[i];
      o << (i ? "," : "") << "\n{\"fg\": ";
      if (s.has_fg) layer(s.fg); else o << "null";
      o << ", \"bg\": ";
      if (s.has_bg) layer(s.bg); else o << "null";
      o << "}";
    }
    o << "],\n\"tilemaps\": {";
    bool first = true;
    for (const auto& [a, t] : st.tilemaps) {
      o << (first ? "" : ",") << "\n\"" << a << "\": \""
        << hex(reinterpret_cast<const uint8_t*>(t.data()), t.size() * 2) << "\"";
      first = false;
    }
    o << "},\n\"tile_sets\": {";
    first = true;
    for (const auto& [a, t] : st.tile_sets) {
      o << (first ? "" : ",") << "\n\"" << a << "\": [\"" << hex(t.pictures.data(), t.pictures.size()) << "\", \""
        << hex(t.pages.data(), t.pages.size()) << "\", \"" << hex(t.palettes.data(), t.palettes.size()) << "\", \""
        << hex(t.collisions.data(), t.collisions.size()) << "\"]";
      first = false;
    }
    o << "},\n\"layouts\": [";
    for (size_t i = 0; i < st.layouts.size(); ++i) {
      o << (i ? "," : "") << "\n[";
      for (size_t k = 0; k < st.layouts[i].size(); ++k) {
        const auto& p = st.layouts[i][k];
        o << (k ? "," : "") << "[" << p.x << "," << p.y << "," << p.type << "," << p.spawn_flags << "," << p.slot << ","
          << p.spawn_id << "," << p.params << "]";
      }
      o << "]";
    }
    o << "]}\n";
    std::printf("%zu rooms, %zu layer sets, %zu tilemaps, %zu tile sets, %zu object layouts\n", st.rooms.size(),
                st.layer_sets.size(), st.tilemaps.size(), st.tile_sets.size(), st.layouts.size());
    return 0;
  }
  if (cmd == "identify") {
    DiscId id;
    if (!identify_disc(disc, id, err)) {
      std::fprintf(stderr, "error: %s\n", err.c_str());
      return 1;
    }
    std::printf("serial %s, fingerprint %s: %s\n", id.serial.c_str(), id.fingerprint.c_str(),
                id.supported ? "supported" : id.problem.c_str());
    return id.supported ? 0 : 1;
  }
  if (cmd == "list") {
    std::printf("volume %s, %zu tracks\n", disc.volume_id().c_str(), disc.tracks().size());
    for (const auto& t : disc.tracks())
      std::printf("  track %d: %s, %d sectors\n", t.number, t.audio ? "audio" : "data", t.sectors);
    for (const auto& [path, e] : disc.files())
      if (!e.directory)
        std::printf("%-32s %8u %10u%s\n", path.c_str(), e.lba, e.size,
                    e.cd_audio ? "  CD audio" : e.raw ? "  streamed" : "");
    return 0;
  }
  if (argc < 4) {
    std::fprintf(stderr, "%s needs a folder\n", cmd.c_str());
    return 2;
  }
  const fs::path dir = argv[3];
  int files = 0, same = 0, differ = 0, missing = 0;
  std::vector<uint8_t> data;
  for (const auto& [path, e] : disc.files()) {
    if (e.directory) continue;
    ++files;
    if (!disc.read_file(e, data, err)) {
      std::printf("UNREADABLE %s: %s\n", path.c_str(), err.c_str());
      ++differ;
      continue;
    }
    const fs::path target = dir / path;
    if (cmd == "extract") {
      fs::create_directories(target.parent_path());
      std::ofstream(target, std::ios::binary).write(reinterpret_cast<const char*>(data.data()), std::streamsize(data.size()));
      continue;
    }
    std::ifstream in(target, std::ios::binary);
    if (!in) in.open(target.string() + ".", std::ios::binary);  // some copiers keep the name's trailing dot
    if (!in) {
      std::printf("MISSING  %s\n", path.c_str());
      ++missing;
      continue;
    }
    const std::vector<uint8_t> copy((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (copy == data) {
      ++same;
    } else {
      ++differ;
      std::printf("DIFFERS  %s (disc %zu bytes%s, copy %zu)\n", path.c_str(), data.size(),
                  e.cd_audio ? ", CD audio" : e.raw ? ", streamed" : "", copy.size());
    }
  }
  if (cmd == "extract") std::printf("%d files written to %s\n", files, dir.string().c_str());
  else std::printf("%d files: %d identical, %d differ, %d not in %s\n", files, same, differ, missing, dir.string().c_str());
  return differ ? 1 : 0;
}
