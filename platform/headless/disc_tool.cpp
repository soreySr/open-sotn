// requiem_disc: looks inside a disc image with the importer's own reader.
//
//   requiem_disc identify CUE          which release it is, and whether it can be imported
//   requiem_disc import CUE CACHE      imports the disc into a disc cache, as the game does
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
