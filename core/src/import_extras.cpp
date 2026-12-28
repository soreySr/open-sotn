// Importing smaller pieces: the save coffin's shapes and texture
// (objects/save_coffin.txt), the red doors' pictures (sprites/red_door.isprites)
// and the sub-weapons' and spells' stats and pictures (sprites/subweapons.txt,
// subweapons.isprites). Where things are comes from
// content/importer/extras.json.
#include <cstdio>
#include <tuple>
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

bool load_config(const std::string& content_dir, const char* file, Json& out, std::string& error) {
  std::ifstream f(fs::path(content_dir) / "importer" / file, std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  if (!f || !parse_json(ss.str(), out, error)) { error = std::string("importer/") + file + ": " + error; return false; }
  return true;
}

int s16(const Memory& m, uint32_t a) { return int16_t(m.u16(a)); }

// Which corner (8 bytes each from `base`) a pointer names, rounding down.
long long corner_of(uint32_t p, uint32_t base) {
  const long long d = (long long)p - (long long)base;
  return d >= 0 ? d / 8 : -((-d + 7) / 8);
}

// Rows of three corner pointers, as corner numbers; false if one points
// anywhere but a corner.
bool corner_rows(const Memory& dra, uint32_t table, int rows, uint32_t base, int count, std::string& out,
                 std::string& error) {
  for (int r = 0; r < rows; ++r)
    for (int k = 0; k < 3; ++k) {
      const uint32_t at = table + 12 * uint32_t(r) + 4 * uint32_t(k);
      const uint32_t p = dra.has(at, 4) ? dra.u32(at) : 0;
      const long long i = corner_of(p, base);
      if (i < 0 || i >= count || (p - base) % 8) {
        char b[96];
        std::snprintf(b, sizeof b, "unexpected corner pointer %#x in table %#x", p, table);
        error = b;
        return false;
      }
      out += ' ' + std::to_string(i);
    }
  return true;
}

}  // namespace

bool import_extras(DiscImage& disc, const std::string& content_dir, const std::string& pack_dir, std::string& error) {
  Json cfg, rooms_cfg, sprites_cfg;
  if (!load_config(content_dir, "extras.json", cfg, error) || !load_config(content_dir, "rooms.json", rooms_cfg, error) ||
      !load_config(content_dir, "sprites.json", sprites_cfg, error))
    return false;
  std::vector<uint8_t> dra_bytes, f_game;
  if (!disc.read_file("DRA.BIN", dra_bytes, error) || !disc.read_file("BIN/F_GAME.BIN", f_game, error)) return false;
  const Memory dra{&dra_bytes, kDraBase};
  Vram vram;
  place_game_graphics(vram, dra, f_game, num(rooms_cfg["dra"]["game_block_x"]));
  const fs::path sprites = fs::path(pack_dir) / "sprites", objects = fs::path(pack_dir) / "objects";
  std::error_code ec;
  fs::create_directories(sprites, ec);
  fs::create_directories(objects, ec);
  const size_t palettes = num(cfg["f_game_palettes"]);
  auto game_colour = [&](uint32_t n, int i) {
    const size_t o = palettes + size_t(n - 0x100) * 32 + size_t(i) * 2;
    return o + 1 < f_game.size() ? uint16_t(f_game[o] | f_game[o + 1] << 8) : uint16_t(0);
  };

  // --- The save coffin: a gem that morphs into a coffin.
  {
    const Json& c = cfg["save_coffin"];
    const uint32_t gem = num(c["gem"]), coffin = num(c["coffin"]);
    const int gem_n = c["gem_corners"].as_int(), coffin_n = c["coffin_corners"].as_int();
    if (!dra.has(gem, size_t(gem_n) * 8) || !dra.has(coffin, size_t(coffin_n) * 8)) {
      error = "save coffin: corners are outside DRA.BIN";
      return false;
    }
    auto corners = [&](uint32_t base, int n) {
      std::string s;
      for (int i = 0; i < n; ++i)
        for (uint32_t k = 0; k < 3; ++k) s += ' ' + std::to_string(s16(dra, base + 8 * uint32_t(i) + 2 * k));
      return s;
    };
    std::string text = "# The save coffin (import_extras.cpp)\n";
    text += "gem" + corners(gem, gem_n) + "\n";
    text += "coffin" + corners(coffin, coffin_n) + "\n";
    std::string rows;
    if (!corner_rows(dra, num(c["gem_tris"]), c["gem_tri_count"].as_int(), gem, gem_n, rows, error)) return false;
    text += "gem_tris" + rows + "\n";
    rows.clear();
    if (!corner_rows(dra, num(c["coffin_tris"]), c["coffin_tri_count"].as_int(), coffin, coffin_n, rows, error)) return false;
    text += "coffin_tris" + rows + "\n";
    rows.clear();
    if (!corner_rows(dra, num(c["edges"]), c["edge_count"].as_int(), coffin, coffin_n, rows, error)) return false;
    text += "edges" + rows + "\n";
    for (auto [key, name, base] : {std::tuple{"morph_from", "morph_from", gem}, std::tuple{"morph_to", "morph_to", coffin}}) {
      text += name;
      for (int k = 0; k < c["morph_count"].as_int(); ++k) {
        const uint32_t at = num(c[key]) + 4 * uint32_t(k);
        text += ' ' + std::to_string(corner_of(dra.has(at, 4) ? dra.u32(at) : 0, base));
      }
      text += "\n";
    }
    text += "uv";
    for (int k = 0; k < c["uv_count"].as_int(); ++k) {
      const uint32_t at = num(c["uv"]) + uint32_t(k);
      text += ' ' + std::to_string((dra.has(at) ? dra.u8(at) : 0) + 0x80);
    }
    text += "\npalette";
    for (int i = 0; i < 16; ++i) {
      char b[8];
      std::snprintf(b, sizeof b, " %04x", game_colour(num(c["palette"]), i));
      text += b;
    }
    const int tp = int(num(c["texture_page"])), tu = c["texture_u"].as_int(), tv = c["texture_v"].as_int(),
              ts = c["texture_size"].as_int();
    text += "\ntexture " + std::to_string(ts) + " " + std::to_string(ts) + "\n";
    static const char hex[] = "0123456789abcdef";
    for (int v = 0; v < ts; ++v) {
      for (int u = 0; u < ts; ++u) text += hex[vram.texel4(tp, tu + u, tv + v) & 15];
      text += "\n";
    }
    std::ofstream f(objects / "save_coffin.txt", std::ios::binary | std::ios::trunc);
    f << text;
    if (!f) { error = "cannot write save_coffin.txt"; return false; }
  }

  // --- The red door: frame 1 the swinging leaf, frame 2 the shut door.
  {
    const Json& c = cfg["red_door"];
    const int page = int(num(c["page"])), u0 = c["u"].as_int(), v0 = c["v"].as_int(), size = c["size"].as_int();
    IndexPart leaf{0, 0, size, size, 0, {}};
    bool lit = false;
    for (int v = 0; v < size; ++v)
      for (int u = 0; u < size; ++u) {
        leaf.index.push_back(uint8_t(vram.texel4(page, u0 + u, v0 + v)));
        lit |= leaf.index.back() != 0;
      }
    if (!lit) { error = "the red door's leaf is empty: is this the US release's F_GAME.BIN?"; return false; }
    const uint32_t banks = num(sprites_cfg["dra_sprite_banks"]);
    const uint32_t bank = dra.u32(banks + 4 * num(c["shut_set"]));
    const uint32_t frame_at = dra.has(bank + 4 * num(c["shut_frame"]), 4) ? dra.u32(bank + 4 * num(c["shut_frame"])) : 0;
    IndexFrame shut = dra.has(frame_at, 2) ? read_index_frame(dra, frame_at, vram, 0) : IndexFrame{};
    if (shut.empty()) { error = "the shut red door's frame is empty"; return false; }
    if (!write_index_set((sprites / "red_door.isprites").string(), {{}, {std::move(leaf)}, std::move(shut)})) {
      error = "cannot write red_door.isprites";
      return false;
    }
  }

  // --- Shared effect pictures: rectangles of the texture pages, centred.
  {
    std::vector<IndexFrame> frames(1);
    for (const Json& r : cfg["effects"]["rects"].a) {
      const int page = int(num(r.a[0])), u0 = r.a[1].as_int(), v0 = r.a[2].as_int(), w = r.a[3].as_int(), h = r.a[4].as_int();
      IndexPart p{-w / 2, -h / 2, w, h, int(num(r.a[5])), {}};
      for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) p.index.push_back(uint8_t(vram.texel4(page, u0 + x, v0 + y)));
      frames.push_back({std::move(p)});
    }
    if (!write_index_set((sprites / "effects.isprites").string(), frames)) {
      error = "cannot write effects.isprites";
      return false;
    }
  }

  // --- The effect texture pages whole, a frame each (256 x 256), for the
  // effects drawn as stretched and turned quads (fx_draw.h).
  {
    std::vector<IndexFrame> frames(1);
    for (const Json& c : cfg["effect_pages"]["pages"].a) {
      const int page = int(num(c));
      IndexPart p{0, 0, 256, 256, 0, {}};
      p.index.reserve(256 * 256);
      for (int v = 0; v < 256; ++v)
        for (int u = 0; u < 256; ++u) p.index.push_back(uint8_t(vram.texel4(page, u, v)));
      frames.push_back({std::move(p)});
    }
    if (!write_index_set((sprites / "fxpages.isprites").string(), frames)) {
      error = "cannot write fxpages.isprites";
      return false;
    }
  }

  // --- Sub-weapons and spells: stats, then pictures.
  {
    const Json& c = cfg["subweapons"];
    std::ostringstream t;
    char b[160];
    t << "# sub N ATTACK HEARTS ELEMENT CHAIN INVINCIBLE STUN ANIM BLUEPRINT HITEFFECT CRASH (g_SubwpnDefs)\n";
    for (int n = 0; n < c["count"].as_int(); ++n) {
      const uint32_t r = num(c["table"]) + uint32_t(n) * num(c["size"]);
      if (!dra.has(r, 20)) { error = "sub-weapon table is outside DRA.BIN"; return false; }
      std::snprintf(b, sizeof b, "sub %d %d %d 0x%x %d %d %d %d %d %d %d\n", n, s16(dra, r), s16(dra, r + 2), dra.u16(r + 4),
                    dra.u8(r + 6), dra.u8(r + 7), dra.u16(r + 8), dra.u8(r + 10), dra.u8(r + 11), dra.u16(r + 14),
                    dra.u8(r + 16));
      t << b;
    }
    t << "# spell N ATTACK MP ELEMENT INVINCIBLE STUN HITBOXSTATE HITEFFECT (g_SpellDefs)\n";
    for (int n = 0; n < c["spell_count"].as_int(); ++n) {
      const uint32_t r = num(c["spells"]) + uint32_t(n) * num(c["spell_size"]) + 12;
      if (!dra.has(r, 14)) { error = "spell table is outside DRA.BIN"; return false; }
      std::snprintf(b, sizeof b, "spell %d %d %d 0x%x %d %d %d %d\n", n, s16(dra, r + 12), dra.u8(r), dra.u16(r + 10),
                    dra.u8(r + 1), dra.u16(r + 2), dra.u16(r + 4), dra.u16(r + 6));
      t << b;
    }
    std::ofstream f(sprites / "subweapons.txt", std::ios::binary | std::ios::trunc);
    f << t.str();
    if (!f) { error = "cannot write subweapons.txt"; return false; }

    std::vector<IndexFrame> frames(1);
    auto part = [](int x, int y, int w, int h, int pal) { return IndexPart{x, y, w, h, pal, {}}; };
    {  // the dagger, as drawn facing right: x along v (reversed), y along u
      const Json& d = c["dagger"];
      const int w = d["w"].as_int(), h = d["h"].as_int(), page = int(num(d["page"]));
      IndexPart p = part(-w / 2, -h / 2, w, h, int(num(d["palette"])));
      for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) p.index.push_back(uint8_t(vram.texel4(page, int(num(d["u"])) + y, int(num(d["v"])) - x)));
      frames.push_back({std::move(p)});
    }
    {  // the holy water's flames: turned the other way
      const Json& d = c["flames"];
      const int w = d["w"].as_int(), h = d["h"].as_int(), page = int(num(d["page"])), off = int(num(d["offset"]));
      for (const Json& cell : d["cells"].a) {
        const int bu = cell.a[0].as_int() + off, bv = cell.a[1].as_int() + off;
        IndexPart p = part(-w / 2, -h, w, h, int(num(d["palette"])));
        for (int y = 0; y < h; ++y)
          for (int x = 0; x < w; ++x) p.index.push_back(uint8_t(vram.texel4(page, bu - 1 - y, bv + x)));
        frames.push_back({std::move(p)});
      }
    }
    {  // the stopwatch
      const Json& d = c["stopwatch"];
      const int w = d["w"].as_int(), h = d["h"].as_int(), page = int(num(d["page"]));
      IndexPart p = part(-w / 2, -h / 2, w, h, int(num(d["palette"])));
      for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) p.index.push_back(uint8_t(vram.texel4(page, int(num(d["u"])) + x, int(num(d["v"])) + y)));
      frames.push_back({std::move(p)});
    }
    {  // the stopwatch's digits
      const Json& d = c["digits"];
      const int w = d["w"].as_int(), h = d["h"].as_int(), page = int(num(d["page"]));
      for (int k = 0; k < d["count"].as_int(); ++k) {
        IndexPart p = part(0, 0, w, h, int(num(d["palette"])));
        for (int y = 0; y < h; ++y)
          for (int x = 0; x < w; ++x)
            p.index.push_back(uint8_t(vram.texel4(page, int(num(d["u"])) + k * d["step"].as_int() + x, int(num(d["v"])) + y)));
        frames.push_back({std::move(p)});
      }
    }
    if (!write_index_set((sprites / "subweapons.isprites").string(), frames)) {
      error = "cannot write subweapons.isprites";
      return false;
    }
  }
  // --- The shared palette effects: DRA.BIN's list of colour programs
  // (colour cycles, glows, fades and copies into the palettes), written as
  // text: "anim ID KIND FREQ" then one "set OFFSET COLOURS..." line per
  // frame. A program that reads colours from somewhere other than DRA.BIN
  // (palettes the game copied aside at run time) is left out.
  {
    const Json& c = cfg["palette_anims"];
    const uint32_t list = num(c["list"]);
    const int count = c["count"].as_int(), bulk = c["bulk_kind"].as_int();
    constexpr uint32_t kEnd = 0xFFFFFFFFu;
    std::string text = "# DRA.BIN's palette programs (import_extras.cpp)\n";
    auto colours = [&](uint32_t offset, uint32_t n, uint32_t from, std::string& out) {
      if (n == 0 || n > 0x400 || !dra.has(from, size_t(n) * 2)) return false;
      char b[16];
      std::snprintf(b, sizeof b, "set %x", offset);
      out += b;
      for (uint32_t i = 0; i < n; ++i) {
        std::snprintf(b, sizeof b, " %04x", dra.u16(from + 2 * i));
        out += b;
      }
      out += '\n';
      return true;
    };
    for (int id = 0; id < count; ++id) {
      const uint32_t at = dra.has(list + 4 * uint32_t(id), 4) ? dra.u32(list + 4 * uint32_t(id)) : 0;
      if (!dra.has(at, 12)) continue;
      const uint32_t head = dra.u32(at);
      const int kind = int(head & 0xFFFF), freq = int(head >> 16);
      std::string frames;
      bool ok = true;
      if (kind == bulk) {
        // Runs of (offset, count, colours), until an offset of -1.
        for (uint32_t p = at + 4; ok && dra.has(p, 12) && dra.u32(p) != kEnd; p += 12)
          ok = colours(dra.u32(p), dra.u32(p + 4), dra.u32(p + 8), frames);
      } else {
        // One offset and count, then the frames' colours, until -1 (a
        // single copy may have no end mark).
        const uint32_t offset = dra.u32(at + 4), n = dra.u32(at + 8);
        for (uint32_t p = at + 12; ok && dra.has(p, 4) && dra.u32(p) != kEnd; p += 4) {
          ok = colours(offset, n, dra.u32(p), frames);
          if (kind == 1) break;
        }
      }
      if (!ok || frames.empty()) continue;
      text += "anim " + std::to_string(id) + " " + std::to_string(kind) + " " + std::to_string(freq) + "\n" + frames;
    }
    std::ofstream f(objects / "palette_anims.txt", std::ios::binary | std::ios::trunc);
    f << text;
    if (!f) { error = "cannot write palette_anims.txt"; return false; }
  }
  std::printf("save_coffin.txt, palette_anims.txt, red_door.isprites, effects.isprites, subweapons.txt, subweapons.isprites\n");
  return true;
}

}  // namespace rq
