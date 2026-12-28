// Importing the familiars' pictures: for each, a set of its poses
// (sprites/fam_<name>.isprites), its whole picture sheet for the pieces
// drawn as stretched quads (sprites/fam_<name>_page.isprites) and its
// colours (sprites/familiars.palettes). Where things are comes from
// content/importer/familiars.json; their number tables (poses, levels,
// geometry) are game tables like any other (game_tables.json).
#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "requiem/import_gfx.h"
#include "requiem/importer.h"
#include "requiem/json.h"

namespace rq {
namespace {
namespace fs = std::filesystem;

uint32_t number(const Json& v) {
  return v.is_number() ? uint32_t(v.n) : uint32_t(std::stoul(v.as_string("0"), nullptr, 0));
}

// Every pose in a pointer list: entry 0 is empty, and the list ends at the
// first entry that isn't an address inside the program. The parts start
// straight after the list, so it also ends where the first of them begins.
std::vector<IndexFrame> read_poses(const Memory& program, uint32_t list, const Vram& vram, int shift) {
  std::vector<IndexFrame> poses(1);
  uint32_t end = ~0u;
  for (uint32_t at = list + 4; at < end && program.has(at, 4); at += 4) {
    const uint32_t p = program.u32(at);
    if (p && !program.has(p, 2)) break;
    if (p > list) end = std::min(end, p);
    poses.push_back(p ? read_index_frame(program, p, vram, shift) : IndexFrame{});
  }
  return poses;
}

IndexFrame whole_page(const Vram& vram, int page) {
  IndexPart sheet{0, 0, 256, 256, 0, {}};
  sheet.index.reserve(256 * 256);
  for (int v = 0; v < 256; ++v)
    for (int u = 0; u < 256; ++u) sheet.index.push_back(uint8_t(vram.texel4(page, u, v)));
  return {sheet};
}

void put16(std::string& out, uint32_t v) {
  out += char(v & 0xFF);
  out += char((v >> 8) & 0xFF);
}

// A run of a program's colours, added to a palette file as whole palettes
// numbered from `first`. `blend` marks all but each one's first colour.
struct PaletteRuns {
  std::string bytes;
  uint32_t count = 0;
  bool add(const Memory& program, uint32_t from, int colours, uint32_t first, bool blend) {
    if (!program.has(from, size_t(colours) * 2)) return false;
    for (int i = 0; i < colours; ++i) {
      if (i % 16 == 0) {
        put16(bytes, first + uint32_t(i / 16));
        ++count;
      }
      put16(bytes, program.u16(from + 2 * uint32_t(i)) | (blend && i % 16 ? 0x8000u : 0u));
    }
    return true;
  }
};

}  // namespace

bool import_familiars(DiscImage& disc, const std::string& content_dir, const std::string& pack_dir,
                      std::string& error) {
  Json cfg;
  {
    std::ifstream f(fs::path(content_dir) / "importer" / "familiars.json", std::ios::binary);
    std::stringstream text;
    text << f.rdbuf();
    if (!f || !parse_json(text.str(), cfg, error)) { error = "importer/familiars.json: " + error; return false; }
  }
  const fs::path out = fs::path(pack_dir) / "sprites";
  std::error_code ec;
  fs::create_directories(out, ec);
  const int shift = int(number(cfg["shift"])), page = int(number(cfg["page"]));
  PaletteRuns colours;
  for (size_t n = 0; n < cfg["familiars"].a.size(); ++n) {
    const Json& fam = cfg["familiars"].a[n];
    const std::string name = "fam_" + fam["name"].as_string();
    std::vector<uint8_t> code, pictures;
    if (!disc.read_file(fam["program"].as_string(), code, error) ||
        !disc.read_file(fam["pictures"].as_string(), pictures, error))
      return false;
    const Memory program{&code, number(cfg["base"])};
    Vram vram;
    for (const Json& b : cfg["blocks"].a) {
      size_t at = number(b.a[0]);
      const int x = int(number(b.a[1])), y = int(number(b.a[2])), w = b.a[3].as_int(), h = b.a[4].as_int();
      for (int r = 0; r < h; ++r)
        for (int k = 0; k < w; ++k, at += 2)
          if (at + 1 < pictures.size()) vram.set(x + k, y + r, uint16_t(pictures[at] | pictures[at + 1] << 8));
    }
    if (fam.has("frames") &&
        !write_index_set((out / (name + ".isprites")).string(), read_poses(program, number(fam["frames"]), vram, shift))) {
      error = "cannot write " + name;
      return false;
    }
    if (!write_index_set((out / (name + "_page.isprites")).string(), {IndexFrame{}, whole_page(vram, page)})) {
      error = "cannot write " + name + "_page";
      return false;
    }
    for (const Json& run : fam["palettes"].a) {
      const uint32_t first = number(cfg["palette_base"]) + uint32_t(n) * 16 + uint32_t(run["to"].as_int());
      if (!colours.add(program, number(run["from"]), run["colours"].as_int(), first, run["blend"].as_bool())) {
        error = name + ": colours outside its program";
        return false;
      }
    }
  }
  {
    const Json& menu = cfg["menu"];
    std::vector<uint8_t> code;
    if (!disc.read_file(menu["program"].as_string(), code, error)) return false;
    if (!colours.add({&code, number(menu["base"])}, number(menu["from"]), menu["colours"].as_int(), number(menu["palette"]), false)) {
      error = "the familiars' menu colours are outside its program";
      return false;
    }
  }
  std::string head = "RQPL";
  put16(head, colours.count);
  put16(head, colours.count >> 16);
  std::ofstream f(out / "familiars.palettes", std::ios::binary | std::ios::trunc);
  if (!(f << head << colours.bytes)) { error = "cannot write familiars.palettes"; return false; }
  return true;
}

}  // namespace rq
