// Importing the endings after Richter's death (ending.h): the cliff's
// backdrop, water and foreground, Maria, their palettes, and the credits'
// text. Where things are comes from content/importer/ending.json; the talk
// itself is imported with the other cutscenes ("sel" in cutscene.json).
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "requiem/import_gfx.h"
#include "requiem/importer.h"
#include "requiem/json.h"

namespace rq {
namespace {
namespace fs = std::filesystem;

uint32_t num(const Json& v) {
  if (v.is_number()) return uint32_t(v.n);
  return uint32_t(std::stoul(v.as_string("0"), nullptr, 0));
}

bool read_json(const fs::path& path, Json& out, std::string& error) {
  std::ifstream f(path, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  if (f && parse_json(ss.str(), out, error)) return true;
  error = path.filename().string() + ": " + error;
  return false;
}

// The credits' script as lines of text (ending.h, parse_credits). Its first
// line has no heading.
bool credits_text(const std::vector<uint8_t>& sel, size_t at, size_t end, std::string& out, int& lines) {
  static const char* const kinds[] = {"", "line", "entry", "section"};
  out = "# The credits: how a line is set off, its column (4 px each) and its text.\nfirst 36 ";
  lines = 1;
  while (at < end && at < sel.size()) {
    const uint8_t c = sel[at++];
    if (c == 0) { out += '\n'; return true; }
    if (c <= 3) {
      if (at >= end || at >= sel.size()) return false;
      out += std::string("\n") + kinds[c] + ' ' + std::to_string(sel[at++]) + ' ';
      ++lines;
    } else if (c == '\\') {
      out += "\\\\";
    } else if (c & 0x80) {
      if (at >= end || at >= sel.size()) return false;
      char b[8];
      std::snprintf(b, sizeof b, "\\x%02X%02X", c, sel[at++]);
      out += b;
    } else {
      out += c < 0x20 ? ' ' : char(c);
    }
  }
  return false;
}

}  // namespace

bool import_ending(DiscImage& disc, const std::string& content_dir, const std::string& pack_dir, std::string& error) {
  Json cfg, rooms_cfg;
  const fs::path from = fs::path(content_dir) / "importer";
  if (!read_json(from / "ending.json", cfg, error) || !read_json(from / "rooms.json", rooms_cfg, error)) return false;
  std::vector<uint8_t> f_end, sel, dra_bytes, f_game;
  if (!disc.read_file(cfg["f_end"].as_string(), f_end, error) || !disc.read_file(cfg["sel_file"].as_string(), sel, error) ||
      !disc.read_file("DRA.BIN", dra_bytes, error) || !disc.read_file("BIN/F_GAME.BIN", f_game, error))
    return false;
  if (f_end.size() < num(cfg["f_end_size"])) { error = "F_END.BIN is too short"; return false; }
  const Memory ovl{&sel, kStageBase}, dra{&dra_bytes, kDraBase};
  const fs::path out = fs::path(pack_dir) / "sprites";
  std::error_code ec;
  fs::create_directories(out, ec);
  const auto word = [](const std::vector<uint8_t>& b, size_t o) { return o + 1 < b.size() ? uint16_t(b[o] | b[o + 1] << 8) : uint16_t(0); };
  const auto cannot = [&](const char* what) { error = std::string("cannot write ") + what; return false; };

  // The colours: three files' worth, then the program's list over them.
  std::vector<uint16_t> colours(0x3000);
  for (size_t k = 0; k < 0x1000; ++k) {
    colours[k] = word(f_end, num(cfg["backdrop_palettes"]) + 2 * k);
    colours[0x1000 + k] = word(f_game, 0x40000 + 2 * k);
    colours[0x2000 + k] = word(f_end, num(cfg["own_palettes"]) + 2 * k);
  }
  for (uint32_t e = kStageBase + num(cfg["palette_list"]) + 4; ovl.has(e, 12) && ovl.u32(e) != 0xFFFFFFFF; e += 12) {
    const uint32_t dest = ovl.u32(e), length = ovl.u32(e + 4), data = ovl.u32(e + 8);
    if (dest + length > colours.size() || !ovl.has(data, size_t(length) * 2)) {
      error = "the endings' palette list isn't where it should be in SEL.BIN";
      return false;
    }
    for (uint32_t k = 0; k < length; ++k) colours[dest + k] = ovl.u16(data + 2 * k);
  }
  std::vector<std::pair<int, std::vector<uint16_t>>> palettes;
  for (size_t n = 0; n < colours.size() / 16; ++n) {
    std::vector<uint16_t> p(colours.begin() + long(n * 16), colours.begin() + long(n * 16 + 16));
    if (std::any_of(p.begin(), p.end(), [](uint16_t c) { return c != 0; })) palettes.push_back({int(n), std::move(p)});
  }
  if (!write_palettes((out / "sel.palettes").string(), palettes)) return cannot("sel.palettes");

  // Video memory: the game's own pictures, the scene's block, Maria's bank.
  Vram vram;
  place_game_graphics(vram, dra, f_game, num(rooms_cfg["dra"]["game_block_x"]));
  const int bx = cfg["block_at"].a[0].as_int(), by = cfg["block_at"].a[1].as_int();
  for (int y = 0; y < 128; ++y)
    for (int x = 0; x < 32; ++x) vram.set(bx + x, by + y, word(f_end, num(cfg["block"]) + size_t(y * 64 + x * 2)));
  apply_stage_bank(vram, ovl, kStageBase + num(cfg["gfx_banks"]), 0);

  for (const Json& s : cfg["sets"].a) {
    const std::string name = "sel_ovl" + std::to_string(s.a[0].as_int()) + ".isprites";
    const uint32_t entry = kStageBase + num(cfg["sprite_banks"]) + 4 * num(s.a[0]);
    const uint32_t list = ovl.has(entry, 4) ? ovl.u32(entry) : 0;
    std::vector<IndexFrame> frames;
    for (uint32_t i = 0; i < 256 && ovl.has(list + 4 * i, 4); ++i) {
      const uint32_t p = ovl.u32(list + 4 * i);
      if (i > 0 && p && !ovl.has(p, 2)) break;
      frames.push_back(p && ovl.has(p, 2) ? read_index_frame(ovl, p, vram, int(num(s.a[1]))) : IndexFrame{});
    }
    while (!frames.empty() && frames.back().empty()) frames.pop_back();
    if (frames.empty()) { error = "the endings' set " + std::to_string(s.a[0].as_int()) + " isn't in SEL.BIN"; return false; }
    if (!write_index_set((out / name).string(), frames)) return cannot(name.c_str());
  }

  // The scenery cut whole: an empty frame, the backdrop, the water.
  {
    const int w = cfg["backdrop_size"].a[0].as_int(), h = cfg["backdrop_size"].a[1].as_int();
    const size_t at = num(cfg["backdrop"]);
    IndexPart backdrop{0, 0, w, h, 0, std::vector<uint8_t>(f_end.begin() + long(at), f_end.begin() + long(at + size_t(w * h)))};
    const auto& c = cfg["water"].a;
    IndexPart water{0, 0, c[3].as_int(), c[4].as_int(), int(num(c[5])), {}};
    for (int y = 0; y < water.h; ++y)
      for (int x = 0; x < water.w; ++x)
        water.index.push_back(uint8_t(vram.texel4(c[0].as_int(), int(num(c[1])) + x, int(num(c[2])) + y)));
    if (!write_index_set((out / "sel_scene.isprites").string(), {{}, {backdrop}, {water}})) return cannot("sel_scene.isprites");
  }

  std::string text;
  int lines = 0;
  if (!credits_text(sel, num(cfg["credits"].a[0]), num(cfg["credits"].a[1]), text, lines)) {
    error = "the credits' script isn't where it should be in SEL.BIN";
    return false;
  }
  std::ofstream f(out / "credits.txt", std::ios::binary | std::ios::trunc);
  if (!f || !(f << text)) return cannot("credits.txt");
  std::printf("the endings: %zu palettes, %d credits lines\n", palettes.size(), lines);
  return true;
}

}  // namespace rq
