// Importing the title screen and the file menus' pictures (menu/menu.rqmn)
// and the castle map's blueprint, colours and cursor (map/castle.rqmap).
// Where things are comes from content/importer/menu.json and map.json.
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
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

bool load_config(const std::string& content_dir, const char* file, Json& out, std::string& error) {
  std::ifstream f(fs::path(content_dir) / "importer" / file, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  if (!f || !parse_json(ss.str(), out, error)) { error = std::string("importer/") + file + ": " + error; return false; }
  return true;
}

bool save(const fs::path& path, const std::vector<uint8_t>& b, std::string& error) {
  std::ofstream f(path, std::ios::binary | std::ios::trunc);
  f.write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size()));
  if (!f) { error = "cannot write " + path.string(); return false; }
  return true;
}

void put16(std::vector<uint8_t>& b, uint32_t v) { b.push_back(uint8_t(v)); b.push_back(uint8_t(v >> 8)); }
void put32(std::vector<uint8_t>& b, uint32_t v) { put16(b, v & 0xFFFF); put16(b, v >> 16); }
void put_name(std::vector<uint8_t>& b, const std::string& s) { b.push_back(uint8_t(s.size())); b.insert(b.end(), s.begin(), s.end()); }

// A file laid out as 128 x 128 4-bit blocks (0x2000 bytes each), four to a
// texture page: top-left, top-right, bottom-left, bottom-right; pages run
// right from (x0, y0).
void load_blocks(Vram& vram, const std::vector<uint8_t>& data, int x0, int y0) {
  for (size_t blk = 0; blk < data.size() / 0x2000; ++blk) {
    const int page = int(blk / 4), quarter = int(blk % 4);
    const int bx = x0 + page * 0x40 + ((quarter & 1) ? 0x20 : 0), by = y0 + ((quarter & 2) ? 0x80 : 0);
    for (int r = 0; r < 128; ++r)
      for (int c = 0; c < 32; ++c) {
        const size_t o = blk * 0x2000 + size_t(r) * 64 + size_t(c) * 2;
        vram.set(bx + c, by + r, uint16_t(data[o] | data[o + 1] << 8));
      }
  }
}

int texel(const Vram& vram, int tpage, int u, int v, int bits) {
  const int x = (tpage & 15) * 64, y = ((tpage >> 4) & 1) * 256 + v;
  if (bits == 8) return (vram.get(x + u / 2, y) >> ((u & 1) * 8)) & 0xFF;
  return (vram.get(x + u / 4, y) >> ((u & 3) * 4)) & 15;
}

}  // namespace

bool import_menus(DiscImage& disc, const std::string& content_dir, const std::string& pack_dir, std::string& error) {
  Json cfg, map_cfg, rooms_cfg;
  if (!load_config(content_dir, "menu.json", cfg, error) || !load_config(content_dir, "map.json", map_cfg, error) ||
      !load_config(content_dir, "rooms.json", rooms_cfg, error))
    return false;
  std::error_code ec;

  // --- The title screen and the file menus.
  std::map<std::string, Vram> vrams;
  for (const auto& [name, files] : cfg["vram"].o) {
    Vram& v = vrams[name];
    for (const Json& f : files.a) {
      std::vector<uint8_t> data;
      if (!disc.read_file(f.a[0].as_string(), data, error)) return false;
      load_blocks(v, data, f.a[1].as_int(), f.a[2].as_int());
    }
  }
  std::vector<uint8_t> sel;
  if (!disc.read_file(cfg["sel_file"].as_string(), sel, error)) return false;
  auto sel_colours = [&](uint32_t at, int count) {
    std::vector<uint16_t> c;
    for (int i = 0; i < count; ++i) {
      const size_t o = at + 2 * size_t(i);
      c.push_back(o + 1 < sel.size() ? uint16_t(sel[o] | sel[o + 1] << 8) : 0);
    }
    return c;
  };

  std::vector<uint8_t> b{'R', 'Q', 'M', 'N'};
  put32(b, 1);
  const auto& pictures = cfg["pictures"].a;
  const Json& icons = cfg["icons"];
  const auto& flat = cfg["flat_pictures"].a;
  put32(b, uint32_t(pictures.size() + flat.size()) + num(icons["count"]));
  auto put_picture = [&](const std::string& name, int w, int h, const std::vector<uint16_t>& colours,
                         const std::vector<uint8_t>& index) {
    put_name(b, name);
    put16(b, uint32_t(w));
    put16(b, uint32_t(h));
    put16(b, uint32_t(colours.size()));
    for (uint16_t c : colours) put16(b, c);
    b.insert(b.end(), index.begin(), index.end());
  };
  for (const Json& p : pictures) {
    const Vram& vram = vrams[p.a[1].as_string()];
    const int tpage = int(num(p.a[2])), u = int(num(p.a[3])), v = int(num(p.a[4])), w = int(num(p.a[5])),
              h = int(num(p.a[6])), bits = int(num(p.a[7]));
    const Json& pal = p.a[8];
    std::vector<uint16_t> colours;
    const uint32_t n = num(pal.a[1]);
    const int count = pal.a[2].as_int();
    if (pal.a[0].as_string() == "sel") {
      colours = sel_colours(n, count);
    } else {
      for (int i = 0; i < count; ++i) colours.push_back(vram.get(0x200 + int(n % 16) * 16 + i, 0xF0 + int(n / 16)));
    }
    // Wider than one page carries on into the next.
    const int per = bits == 8 ? 128 : 256;
    std::vector<uint8_t> index;
    for (int y = 0; y < h; ++y)
      for (int x = 0; x < w; ++x) index.push_back(uint8_t(texel(vram, tpage + (u + x) / per, (u + x) % per, v + y, bits)));
    put_picture(p.a[0].as_string(), w, h, colours, index);
  }
  // The save icons: 4-bit pixels, low half first, each with its palette.
  const int iw = icons["w"].as_int(), ih = icons["h"].as_int();
  for (uint32_t i = 0; i < num(icons["count"]); ++i) {
    const size_t at = num(icons["pixels"]) + i * num(icons["pixels_step"]);
    std::vector<uint8_t> index;
    for (size_t k = 0; k < size_t(iw * ih / 2); ++k) {
      const uint8_t px = at + k < sel.size() ? sel[at + k] : 0;
      index.push_back(px & 15);
      index.push_back(px >> 4);
    }
    put_picture("icon" + std::to_string(i), iw, ih, sel_colours(num(icons["palettes"]) + i * num(icons["palettes_step"]), 16),
                index);
  }
  // Pictures kept as plain rows, with their colours further on in the file.
  for (const Json& p : flat) {
    std::vector<uint8_t> data;
    if (!disc.read_file(p["file"].as_string(), data, error)) return false;
    const FlatPicture at{num(p["pixels"]), p["w"].as_int(), p["h"].as_int(), p["bits"].as_int(), num(p["colours"]), p["count"].as_int()};
    std::vector<uint16_t> colours;
    std::vector<uint8_t> index;
    if (!read_flat_picture(data, at, colours, index)) {
      error = p["file"].as_string() + " is too short for " + p["name"].as_string();
      return false;
    }
    put_picture(p["name"].as_string(), at.w, at.h, colours, index);
  }
  put32(b, uint32_t(cfg["palettes"].a.size()));
  for (const Json& p : cfg["palettes"].a) {
    put_name(b, p.a[0].as_string());
    put16(b, 16);
    for (uint16_t c : sel_colours(num(p.a[1]), 16)) put16(b, c);
  }
  fs::create_directories(fs::path(pack_dir) / "menu", ec);
  if (!save(fs::path(pack_dir) / "menu" / "menu.rqmn", b, error)) return false;

  // --- The castle map.
  std::vector<uint8_t> blueprint, dra_bytes, f_game;
  if (!disc.read_file(map_cfg["blueprint"].as_string(), blueprint, error) || !disc.read_file("DRA.BIN", dra_bytes, error) ||
      !disc.read_file("BIN/F_GAME.BIN", f_game, error))
    return false;
  if (blueprint.size() != num(map_cfg["blueprint_size"])) {
    error = "F_MAP.BIN is " + std::to_string(blueprint.size()) + " bytes, not the US release's";
    return false;
  }
  const Memory dra{&dra_bytes, kDraBase};
  Vram game;
  place_game_graphics(game, dra, f_game, num(rooms_cfg["dra"]["game_block_x"]));
  auto game_palette = [&](std::vector<uint8_t>& out, uint32_t n) {
    const size_t o = num(map_cfg["f_game_palettes"]) + size_t(n - 0x100) * 32;
    for (size_t k = 0; k < 32; ++k) out.push_back(o + k < f_game.size() ? f_game[o + k] : 0);
  };
  std::vector<uint8_t> m{'R', 'Q', 'M', 'P'};
  put32(m, 1);
  m.insert(m.end(), blueprint.begin(), blueprint.end());
  game_palette(m, num(map_cfg["map_palette"]));
  const int cs = map_cfg["cursor_size"].as_int(), cpage = int(num(map_cfg["cursor_page"]));
  for (int v = 0; v < cs; ++v)
    for (int u = 0; u < cs; ++u) m.push_back(uint8_t(game.texel4(cpage, u, v)));
  game_palette(m, num(map_cfg["cursor_palette"]));
  fs::create_directories(fs::path(pack_dir) / "map", ec);
  if (!save(fs::path(pack_dir) / "map" / "castle.rqmap", m, error)) return false;
  std::printf("menu.rqmn: %zu pictures; castle.rqmap\n", pictures.size() + flat.size() + num(icons["count"]));
  return true;
}

}  // namespace rq
