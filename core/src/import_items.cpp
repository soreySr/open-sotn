// Importing the items (hand and body equipment with names, descriptions and
// stats), relics, the menu's text, the level tables, the item icons with
// their palettes, and the menu font and Alucard's portrait, into the disc
// pack's sprites/ folder: items.json, items.isprites (RQIX), items.palettes
// (RQPL) and menu.isprites (RQIX). Where things are comes from
// content/importer/items.json. Output matches tools/convert_items.py.
#include <cstdio>
#include <cstring>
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

// items.json is written the way Python's json.dump(..., indent=1) lays it
// out, so it can be compared byte for byte with the reference converter.
struct Doc {
  enum Kind { kInt, kText, kList, kRecord } kind = kInt;
  long long n = 0;
  std::string s;
  std::vector<Doc> list;
  std::vector<std::pair<std::string, Doc>> fields;

  static Doc of(long long v) { Doc d; d.n = v; return d; }
  static Doc of(const std::string& v) { Doc d; d.kind = kText; d.s = v; return d; }
  static Doc record() { Doc d; d.kind = kRecord; return d; }
  static Doc array() { Doc d; d.kind = kList; return d; }
  Doc& add(const std::string& k, Doc v) { fields.emplace_back(k, std::move(v)); return *this; }
};

void quote(std::string& out, const std::string& s) {
  out += '"';
  for (unsigned char c : s) {
    if (c == '"' || c == '\\') { out += '\\'; out += char(c); }
    else if (c < 0x20 || c > 0x7E) { char b[8]; std::snprintf(b, sizeof b, "\\u%04x", c); out += b; }
    else out += char(c);
  }
  out += '"';
}

void emit(std::string& out, const Doc& d, int depth) {
  const std::string pad(size_t(depth + 1), ' '), end(size_t(depth), ' ');
  switch (d.kind) {
    case Doc::kInt: out += std::to_string(d.n); break;
    case Doc::kText: quote(out, d.s); break;
    case Doc::kList:
      if (d.list.empty()) { out += "[]"; break; }
      out += "[\n";
      for (size_t i = 0; i < d.list.size(); ++i) {
        out += pad;
        emit(out, d.list[i], depth + 1);
        out += i + 1 < d.list.size() ? ",\n" : "\n";
      }
      out += end + "]";
      break;
    case Doc::kRecord:
      if (d.fields.empty()) { out += "{}"; break; }
      out += "{\n";
      for (size_t i = 0; i < d.fields.size(); ++i) {
        out += pad;
        quote(out, d.fields[i].first);
        out += ": ";
        emit(out, d.fields[i].second, depth + 1);
        out += i + 1 < d.fields.size() ? ",\n" : "\n";
      }
      out += end + "}";
      break;
  }
}

// Text readers. A name is in the game's own code: each character stored
// 0x20 lower, 0 for a space, 0xFF to end.
std::string coded_text(const Memory& dra, uint32_t at, size_t limit = 80) {
  std::string s;
  for (; dra.has(at) && s.size() < limit; ++at) {
    const uint8_t c = dra.u8(at);
    if (c == 0xFF) break;
    s += c == 0 ? ' ' : c + 0x20 < 0x7F ? char(c + 0x20) : '?';
  }
  return s;
}

// A description: plain ASCII with two-byte Shift-JIS punctuation, ending
// at 0. Unknown characters become spaces.
std::string described_text(const Memory& dra, uint32_t at, const std::map<int, std::string>& sjis,
                           size_t limit = 120) {
  std::string s;
  size_t chars = 0;
  while (dra.has(at) && chars < limit) {
    const uint8_t c = dra.u8(at);
    if (c == 0) break;
    if (c >= 0x81 && dra.has(at + 1)) {
      const auto it = sjis.find(c << 8 | dra.u8(at + 1));
      s += it == sjis.end() ? " " : it->second;
      at += 2;
    } else {
      s += c >= 0x20 && c < 0x7F ? char(c) : ' ';
      at += 1;
    }
    ++chars;
  }
  return s;
}

std::string trimmed(const std::string& s) {
  const size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
  return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

// The first place `needle` appears in the file, as an address (0: none).
uint32_t find_bytes(const Memory& m, const std::vector<uint8_t>& needle) {
  const auto& b = *m.bytes;
  if (needle.empty() || needle.size() > b.size()) return 0;
  for (size_t i = 0; i + needle.size() <= b.size(); ++i)
    if (std::memcmp(b.data() + i, needle.data(), needle.size()) == 0) return m.base + uint32_t(i);
  return 0;
}

std::vector<uint8_t> word_bytes(uint32_t v) { return {uint8_t(v), uint8_t(v >> 8), uint8_t(v >> 16), uint8_t(v >> 24)}; }

std::string name_from(const Json& list, int i) {
  return i >= 0 && size_t(i) < list.a.size() ? list.a[size_t(i)].as_string() : "";
}

}  // namespace

bool import_items(DiscImage& disc, const std::string& content_dir, const std::string& pack_dir, std::string& error) {
  Json cfg, rooms_cfg;
  for (auto [file, json] : {std::pair{"items.json", &cfg}, std::pair{"rooms.json", &rooms_cfg}}) {
    std::ifstream f(fs::path(content_dir) / "importer" / file, std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    if (!f || !parse_json(ss.str(), *json, error)) { error = std::string("importer/") + file + ": " + error; return false; }
  }
  std::vector<uint8_t> dra_bytes, f_game;
  if (!disc.read_file("DRA.BIN", dra_bytes, error) || !disc.read_file("BIN/F_GAME.BIN", f_game, error)) return false;
  const Memory dra{&dra_bytes, kDraBase};
  const fs::path out = fs::path(pack_dir) / "sprites";
  std::error_code ec;
  fs::create_directories(out, ec);

  std::map<int, std::string> sjis;
  for (const auto& [code, text] : cfg["sjis"].o) sjis[int(std::stoul(code, nullptr, 0))] = text.as_string();
  auto u16 = [&](uint32_t a) { return static_cast<long long>(dra.u16(a)); };
  auto s16 = [&](uint32_t a) { return static_cast<long long>(int16_t(dra.u16(a))); };
  auto u8 = [&](uint32_t a) { return static_cast<long long>(dra.u8(a)); };
  auto s8 = [&](uint32_t a) { return static_cast<long long>(int8_t(dra.u8(a))); };
  auto s32 = [&](uint32_t a) { return static_cast<long long>(int32_t(dra.u32(a))); };

  // Hand equipment: 0x34 bytes each.
  Doc hand = Doc::array();
  const uint32_t hand_at = num(cfg["hand"]), hand_size = num(cfg["hand_size"]);
  for (int i = 0; i < cfg["hand_count"].as_int(); ++i) {
    const uint32_t r = hand_at + uint32_t(i) * hand_size;
    if (!dra.has(r, 50)) { error = "items: hand table is outside DRA.BIN"; return false; }
    const int category = dra.u8(r + 14);
    Doc it = Doc::record();
    it.add("id", Doc::of(i))
        .add("name", Doc::of(coded_text(dra, dra.u32(r))))
        .add("description", Doc::of(described_text(dra, dra.u32(r + 4), sjis)))
        .add("attack", Doc::of(s16(r + 8)))
        .add("defense", Doc::of(s16(r + 10)))
        .add("element", Doc::of(u16(r + 12)))
        .add("category", Doc::of(category))
        .add("category_name", Doc::of(name_from(cfg["categories"], category)))
        .add("weapon", Doc::of(u8(r + 15)))
        .add("player_anim", Doc::of(u8(r + 18)))
        .add("lock", Doc::of(u8(r + 21)))
        .add("consumable", Doc::of(u8(r + 25)))
        .add("invincibility", Doc::of(u8(r + 26)))
        .add("mp", Doc::of(u16(r + 36)))
        .add("stun", Doc::of(u16(r + 38)))
        .add("hit_type", Doc::of(u16(r + 40)))
        .add("hit_effect", Doc::of(u16(r + 42)))
        .add("icon", Doc::of(u16(r + 44)))
        .add("icon_palette", Doc::of(u16(r + 46)))
        .add("critical", Doc::of(u16(r + 48)))
        .add("special", Doc::of(u8(r + 24)));
    hand.list.push_back(std::move(it));
  }

  // Body equipment (armour, helmets, cloaks, rings): 0x20 bytes each.
  Doc body = Doc::array();
  const uint32_t body_at = num(cfg["body"]), body_size = num(cfg["body_size"]);
  for (int i = 0; i < cfg["body_count"].as_int(); ++i) {
    const uint32_t r = body_at + uint32_t(i) * body_size;
    if (!dra.has(r, 30)) { error = "items: body table is outside DRA.BIN"; return false; }
    const int kind = dra.u16(r + 28);
    Doc stats = Doc::array();
    for (uint32_t k = 0; k < 4; ++k) stats.list.push_back(Doc::of(s8(r + 12 + k)));
    Doc it = Doc::record();
    it.add("id", Doc::of(i))
        .add("name", Doc::of(coded_text(dra, dra.u32(r))))
        .add("description", Doc::of(described_text(dra, dra.u32(r + 4), sjis)))
        .add("attack", Doc::of(s16(r + 8)))
        .add("defense", Doc::of(s16(r + 10)))
        .add("stats", std::move(stats))
        .add("weak", Doc::of(u16(r + 16)))
        .add("resist", Doc::of(u16(r + 18)))
        .add("immune", Doc::of(u16(r + 20)))
        .add("absorb", Doc::of(u16(r + 22)))
        .add("icon", Doc::of(u16(r + 24)))
        .add("icon_palette", Doc::of(u16(r + 26)))
        .add("equip_type", Doc::of(kind))
        .add("equip_type_name", Doc::of(name_from(cfg["equip_types"], kind)));
    body.list.push_back(std::move(it));
  }

  // The menu's text: a table of pointers whose first entry is the first
  // string (stored in the game's text code).
  Doc menu = Doc::array();
  {
    std::vector<uint8_t> first;
    for (char c : cfg["menu_first_string"].as_string()) first.push_back(uint8_t(c - 0x20));
    first.push_back(0xFF);
    const uint32_t s = find_bytes(dra, first);
    const uint32_t table = s ? find_bytes(dra, word_bytes(s)) : 0;
    for (int j = 0; table && j < cfg["menu_string_max"].as_int() && dra.has(table + 4 * uint32_t(j), 4); ++j) {
      const uint32_t p = dra.u32(table + 4 * uint32_t(j));
      if (!dra.has(p)) break;
      menu.list.push_back(Doc::of(coded_text(dra, p)));
    }
  }

  // Relics: name, description (plain text), icon and palette; the table is
  // found through its first name.
  Doc relics = Doc::array();
  {
    std::vector<uint8_t> first;
    for (char c : cfg["relic_first_name"].as_string()) first.push_back(uint8_t(c));
    first.push_back(0);
    const uint32_t s = find_bytes(dra, first);
    const uint32_t table = s ? find_bytes(dra, word_bytes(s)) : 0;
    const uint32_t size = num(cfg["relic_size"]);
    for (int j = 0; table && j < cfg["relic_count"].as_int(); ++j) {
      const uint32_t r = table + uint32_t(j) * size;
      if (!dra.has(r, 12) || !dra.has(dra.u32(r))) break;
      Doc it = Doc::record();
      it.add("id", Doc::of(j))
          .add("name", Doc::of(trimmed(described_text(dra, dra.u32(r), sjis))))
          .add("description", Doc::of(described_text(dra, dra.u32(r + 4), sjis)))
          .add("icon", Doc::of(u16(r + 8)))
          .add("icon_palette", Doc::of(u16(r + 10)));
      relics.list.push_back(std::move(it));
    }
  }

  // Experience needed for each level, found by its first values; the HP
  // each level adds, by tens.
  Doc exp = Doc::array(), level_hp = Doc::array();
  {
    std::vector<uint8_t> start;
    for (const Json& v : cfg["exp_start"].a)
      for (uint8_t b : word_bytes(uint32_t(v.as_int()))) start.push_back(b);
    const uint32_t at = find_bytes(dra, start);
    const int levels = cfg["exp_levels"].as_int();
    if (at && dra.has(at, size_t(levels) * 4))
      for (int k = 0; k < levels; ++k) exp.list.push_back(Doc::of(s32(at + 4 * uint32_t(k))));
    const uint32_t hp = num(cfg["level_hp"]);
    for (int k = 0; k < cfg["level_hp_count"].as_int(); ++k) level_hp.list.push_back(Doc::of(s32(hp + 4 * uint32_t(k))));
  }

  Doc all = Doc::record();
  const size_t hand_n = hand.list.size(), body_n = body.list.size(), menu_n = menu.list.size(),
               relic_n = relics.list.size(), exp_n = exp.list.size();
  all.add("hand", std::move(hand))
      .add("body", std::move(body))
      .add("menu_strings", std::move(menu))
      .add("relics", std::move(relics))
      .add("exp_next", std::move(exp))
      .add("level_hp", std::move(level_hp));
  std::string text;
  emit(text, all, 0);
  {
    std::ofstream f(out / "items.json", std::ios::binary | std::ios::trunc);
    f << text;
    if (!f) { error = "cannot write items.json"; return false; }
  }
  std::printf("items.json: %zu hand items, %zu body items, %zu menu strings, %zu relics, %zu levels\n", hand_n, body_n,
              menu_n, relic_n, exp_n);

  // Item icons: 16 x 16, 4-bit (left pixel in the low half of each byte),
  // centred; frame n is icon n. Their palettes go in as 0x1000 + n.
  const int icons = cfg["icon_count"].as_int();
  const uint32_t icon_at = num(cfg["icons"]), pal_at = num(cfg["icon_palettes"]);
  if (!dra.has(icon_at, size_t(icons) * 128) || !dra.has(pal_at, size_t(icons) * 32)) {
    error = "items: icons are outside DRA.BIN";
    return false;
  }
  std::vector<IndexFrame> frames;
  for (int n = 0; n < icons; ++n) {
    IndexPart p{-8, -8, 16, 16, 0, {}};
    for (uint32_t i = 0; i < 256; ++i) {
      const uint8_t b = dra.u8(icon_at + uint32_t(n) * 128 + i / 2);
      p.index.push_back((i & 1) ? b >> 4 : b & 15);
    }
    frames.push_back({std::move(p)});
  }
  if (!write_index_set((out / "items.isprites").string(), frames)) { error = "cannot write items.isprites"; return false; }
  {
    std::vector<uint8_t> b{'R', 'Q', 'P', 'L'};
    for (uint8_t c : word_bytes(uint32_t(icons))) b.push_back(c);
    const uint32_t base = num(cfg["icon_palette_base"]);
    for (int n = 0; n < icons; ++n) {
      const uint32_t id = base + uint32_t(n);
      b.push_back(uint8_t(id));
      b.push_back(uint8_t(id >> 8));
      for (uint32_t k = 0; k < 32; ++k) b.push_back(dra.u8(pal_at + uint32_t(n) * 32 + k));
    }
    std::ofstream f(out / "items.palettes", std::ios::binary | std::ios::trunc);
    f.write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size()));
    if (!f) { error = "cannot write items.palettes"; return false; }
  }

  // The menu font (256 characters of 8 x 8 by code minus 0x20, from the
  // font page as F_GAME.BIN leaves it in video memory), then the portrait
  // (8-bit pixels, two parts).
  Vram vram;
  place_game_graphics(vram, dra, f_game, num(rooms_cfg["dra"]["game_block_x"]));
  frames.clear();
  const int font_page = int(num(cfg["font_page"])), font_pal = int(num(cfg["font_palette"]));
  for (int ch = 0; ch < 256; ++ch) {
    IndexPart p{0, 0, 8, 8, font_pal, {}};
    for (int v = 0; v < 8; ++v)
      for (int u = 0; u < 8; ++u) p.index.push_back(uint8_t(vram.texel4(font_page, (ch & 15) * 8 + u, (ch >> 4) * 8 + v)));
    frames.push_back({std::move(p)});
  }
  const int px = cfg["portrait_x"].as_int(), py = cfg["portrait_y"].as_int(), ppal = int(num(cfg["portrait_palette"]));
  for (const Json& part : cfg["portrait_parts"].a) {
    const int v0 = part.a[0].as_int(), h = part.a[1].as_int();
    IndexPart p{0, 0, 64, h, ppal, {}};
    for (int v = 0; v < h; ++v)
      for (int u = 0; u < 64; ++u) p.index.push_back(uint8_t(vram.get(px + (u >> 1), py + v0 + v) >> ((u & 1) * 8)));
    frames.push_back({std::move(p)});
  }
  if (!write_index_set((out / "menu.isprites").string(), frames)) { error = "cannot write menu.isprites"; return false; }
  std::printf("items.isprites: %d icons; menu.isprites: font and portrait\n", icons);
  return true;
}

}  // namespace rq
