// Importing the HUD: its pictures placed where they show on screen, the HP
// and heart digits, the sub-weapon box's sparkle, the sub-weapon icons, the
// MP gauge, the announcement text strips (Level up and so on), the mist
// form's cloud, and the layout and tables that go with them, into the disc
// pack's sprites/ folder: hud.isprites (RQIX), hud.palettes (RQPL) and
// hud.txt. Where things are comes from content/importer/hud.json. Output
// matches tools/convert_hud.py.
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

// A rectangle of 4-bit texels from a texture page (wrapping inside it).
std::vector<uint8_t> page_rect(const Vram& vram, int page, int u, int v, int w, int h) {
  std::vector<uint8_t> out;
  out.reserve(size_t(w * h));
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x) out.push_back(uint8_t(vram.texel4(page, (u + x) & 0xFF, (v + y) & 0xFF)));
  return out;
}

// One of DRA.BIN's small stored pictures: u8 width, u8 height, a u16, then
// 4-bit pixels (left pixel in the low half of each byte).
IndexPart stored_picture(const Memory& dra, uint32_t table, int n, int palette) {
  IndexPart p{0, 0, 0, 0, palette, {}};
  const uint32_t at = dra.has(table + 4 * uint32_t(n), 4) ? dra.u32(table + 4 * uint32_t(n)) : 0;
  if (!dra.has(at, 4)) return p;
  p.w = dra.u8(at);
  p.h = dra.u8(at + 1);
  for (int i = 0; i < p.w * p.h; ++i) {
    const uint32_t b = at + 4 + uint32_t(i / 2);
    const uint8_t v = dra.has(b) ? dra.u8(b) : 0;
    p.index.push_back((i & 1) ? v >> 4 : v & 15);
  }
  return p;
}

void line(std::ostream& o, const char* name, const std::vector<long long>& vals) {
  o << name;
  for (long long v : vals) o << ' ' << v;
  o << '\n';
}

}  // namespace

bool import_hud(DiscImage& disc, const std::string& content_dir, const std::string& pack_dir, std::string& error) {
  Json cfg, rooms_cfg;
  for (auto [file, json] : {std::pair{"hud.json", &cfg}, std::pair{"rooms.json", &rooms_cfg}}) {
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

  // The HUD tables: six byte tables (16 apart), three u16 tables (28
  // apart), two more byte tables.
  const int count = cfg["count"].as_int();
  uint32_t a = num(cfg["tables"]);
  if (!dra.has(a, 6 * 16 + 3 * 28 + 2 * 16)) { error = "hud: tables are outside DRA.BIN"; return false; }
  auto bytes = [&](uint32_t at) { std::vector<int> v; for (int i = 0; i < count; ++i) v.push_back(dra.u8(at + uint32_t(i))); return v; };
  auto halves = [&](uint32_t at) { std::vector<int> v; for (int i = 0; i < count; ++i) v.push_back(dra.u16(at + 2 * uint32_t(i))); return v; };
  std::vector<int> x = bytes(a), y = bytes(a + 16), u = bytes(a + 32), v = bytes(a + 48), w = bytes(a + 64), h = bytes(a + 80);
  a += 96;
  std::vector<int> pal = halves(a), blend = halves(a + 28), sub_pal = halves(a + 56);
  a += 84;
  std::vector<int> sub_u = bytes(a), sub_v = bytes(a + 16);
  for (int i = 0; i < count; ++i)
    if (size_t(i) >= cfg["expect_x"].a.size() || x[size_t(i)] != cfg["expect_x"].a[size_t(i)].as_int()) {
      error = "the HUD tables are not where expected: is this the US disc?";
      return false;
    }

  Vram vram;
  place_game_graphics(vram, dra, f_game, num(rooms_cfg["dra"]["game_block_x"]));
  const Json& fr = cfg["frames"];
  std::vector<IndexFrame> frames(size_t(fr["count"].as_int()));
  const int page = int(num(cfg["page"]));
  const uint32_t patterns = num(cfg["pix_patterns"]);
  for (int i = 0; i < count; ++i) {
    IndexPart p;
    if (i == cfg["mp_gauge_picture"].as_int()) {  // the MP gauge: its own stored strip, not the page
      p = stored_picture(dra, patterns, cfg["mp_gauge_pattern"].as_int(), pal[size_t(i)]);
      p.x = x[size_t(i)];
      p.y = y[size_t(i)];
    } else {
      p = {x[size_t(i)], y[size_t(i)], w[size_t(i)], h[size_t(i)], pal[size_t(i)],
           page_rect(vram, page, u[size_t(i)], v[size_t(i)], w[size_t(i)], h[size_t(i)])};
    }
    frames[size_t(fr["hud"].as_int() + i)] = {std::move(p)};
  }
  for (auto [key, slot] : {std::pair{"hp_digits", "hp_digits"}, std::pair{"heart_digits", "heart_digits"}}) {
    const Json& d = cfg[key];
    const int du = int(num(d["u"])), dv = int(num(d["v"])), dw = d["w"].as_int(), dh = d["h"].as_int();
    for (int k = 0; k < 10; ++k)
      frames[size_t(fr[slot].as_int() + k)] = {{0, 0, dw, dh, int(num(d["palette"])), page_rect(vram, page, du + dw * k, dv, dw, dh)}};
  }
  for (int k = 0; k < count; ++k)
    frames[size_t(fr["sparkle"].as_int() + k)] = {
        {0, 0, 16, 16, sub_pal[size_t(k)], page_rect(vram, page, sub_u[size_t(k)], sub_v[size_t(k)], 16, 16)}};
  for (int n = 0; n < cfg["icon_count"].as_int(); ++n)
    frames[size_t(fr["icons"].as_int() + n)] = {stored_picture(dra, patterns, n, int(num(cfg["icon_palette"])))};

  // The announcement text: a compressed bank unpacked to 128 texels a row;
  // each strip's palette and first row come from the game's table.
  const uint32_t bank = num(cfg["text_bank"]);
  if (!dra.has(bank, 16) || dra.u32(bank) != 4 || dra.u32(bank + 4) != num(cfg["text_bank_xy"]) ||
      !dra.has(dra.u32(bank + 12))) {
    error = "the HUD's text bank is not where expected: is this the US disc?";
    return false;
  }
  const std::vector<uint8_t> text_px = unpack_graphics(dra_bytes, dra.u32(bank + 12) - kDraBase);
  const int tw = cfg["text_width"].as_int(), sw = cfg["text_w"].as_int(), sh = cfg["text_h"].as_int();
  auto text_texel = [&](int tu, int tv) -> uint8_t {
    const size_t o = size_t(tv * (tw / 2) + tu / 2);
    if (o >= text_px.size()) return 0;
    return (tu & 1) ? text_px[o] >> 4 : text_px[o] & 15;
  };
  const uint32_t text_table = num(cfg["text_table"]);
  std::vector<std::pair<int, int>> texts;
  for (int k = 0; k < cfg["text_count"].as_int(); ++k) {
    const int tp = dra.u16(text_table + 4 * uint32_t(k)), tv = dra.u8(text_table + 4 * uint32_t(k) + 2);
    texts.push_back({tp, tv});
    IndexPart p{0, 0, sw, sh, tp, {}};
    for (int yy = 0; yy < sh; ++yy)
      for (int xx = 0; xx < sw; ++xx) p.index.push_back(text_texel(xx, tv + yy));
    frames[size_t(fr["text"].as_int() + k)] = {std::move(p)};
  }
  std::vector<long long> angles;
  for (int i = 0; i < cfg["angle_count"].as_int(); ++i) angles.push_back(dra.u16(num(cfg["text_angles"]) + 2 * uint32_t(i)));

  // The mist form's cloud texture, centred.
  const Json& mt = cfg["mist_texture"];
  const int ms = mt["size"].as_int();
  frames[size_t(fr["mist"].as_int())] = {{-ms / 2, -ms / 2, ms, ms, int(num(mt["palette"])),
                                          page_rect(vram, int(num(mt["page"])), int(num(mt["u"])), int(num(mt["v"])), ms, ms)}};
  auto words = [&](const char* key, int n) {
    std::vector<long long> out;
    for (int i = 0; i < n; ++i) out.push_back(int32_t(dra.u32(num(cfg[key]) + 4 * uint32_t(i))));
    return out;
  };
  auto shorts = [&](const char* key, int n) {
    std::vector<long long> out;
    for (int i = 0; i < n; ++i) out.push_back(int16_t(dra.u16(num(cfg[key]) + 2 * uint32_t(i))));
    return out;
  };
  const std::vector<std::pair<const char*, std::vector<long long>>> mist = {
      {"mist_order_left", words("mist_order_left", 8)},
      {"mist_order_right", words("mist_order_right", 8)},
      {"mist_size", shorts("mist_size", 32)},
      {"mist_follow", shorts("mist_follow", 32)},
  };
  for (int k = 0; k < 2; ++k) {  // each corner order is 0-7 in some order
    std::vector<long long> s = mist[size_t(k)].second;
    std::sort(s.begin(), s.end());
    for (int i = 0; i < 8; ++i)
      if (s[size_t(i)] != i) { error = "the mist tables are not where expected: is this the US disc?"; return false; }
  }

  if (!write_index_set((out / "hud.isprites").string(), frames)) { error = "cannot write hud.isprites"; return false; }
  {
    const auto& list = cfg["palettes"].a;
    std::vector<uint8_t> b{'R', 'Q', 'P', 'L', uint8_t(list.size()), uint8_t(list.size() >> 8), 0, 0};
    const size_t base = num(cfg["f_game_palettes"]);
    for (const Json& j : list) {
      const uint32_t n = num(j);
      b.push_back(uint8_t(n));
      b.push_back(uint8_t(n >> 8));
      const size_t o = base + size_t(n - 0x100) * 32;
      for (size_t k = 0; k < 32; ++k) b.push_back(o + k < f_game.size() ? f_game[o + k] : 0);
    }
    std::ofstream f(out / "hud.palettes", std::ios::binary | std::ios::trunc);
    f.write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size()));
    if (!f) { error = "cannot write hud.palettes"; return false; }
  }
  std::ofstream t(out / "hud.txt", std::ios::binary | std::ios::trunc);
  t << "# Written by tools/convert_hud.py from your disc. Do not commit.\n"
    << "# sprite <i> <x> <y> <w> <h> <palette> <draw mode>\n";
  for (size_t i = 0; i < size_t(count); ++i)
    t << "sprite " << i << ' ' << x[i] << ' ' << y[i] << ' ' << w[i] << ' ' << h[i] << ' ' << pal[i] << ' ' << blend[i] << '\n';
  t << "# sparkle <k> <palette>\n";
  for (size_t k = 0; k < size_t(count); ++k) t << "sparkle " << k << ' ' << sub_pal[k] << '\n';
  t << "# text <k> <palette> <v>   (k: the table's order)\n";
  for (size_t k = 0; k < texts.size(); ++k) t << "text " << k << ' ' << texts[k].first << ' ' << texts[k].second << '\n';
  line(t, "angles", angles);
  for (const auto& [name, vals] : mist) line(t, name, vals);
  for (const Json& m : cfg["mist_palettes"].a) {
    const uint32_t n = num(m.a[1]);
    std::vector<long long> cols;
    for (uint32_t i = 0; i < 16; ++i) cols.push_back(dra.u16(num(cfg["game_palettes"]) + (n - 0x100) * 32 + 2 * i));
    line(t, ("mist_palette " + m.a[0].as_string()).c_str(), cols);
  }
  if (!t) { error = "cannot write hud.txt"; return false; }
  std::printf("hud.isprites, hud.palettes, hud.txt\n");
  return true;
}

}  // namespace rq
