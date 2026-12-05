// Importing animation sets (enemies, effects, item drops) with their
// palette indices kept, and each stage's colour table, into the disc pack's
// sprites/ folder: <stage>.palettes (RQPL), <stage>_ovl<N>.isprites and
// <stage>_<name>.isprites (RQIX), dra<N>.isprites. Which sets, and which
// graphics bank fills video memory for each, come from
// content/importer/sprites.json. Output matches tools/convert_sprite_sets.py.
//
// A frame is a few rectangles cut from video memory. A rectangle's texture
// page is the part's own plus the entity's page shift; flags trim and flip
// its edges. Video memory is rebuilt the way the game fills it: F_GAME.BIN
// at boot, then the stage's tile pages and one of the stage program's
// graphics banks.
#include <algorithm>
#include <array>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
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
int16_t s16(const Memory& m, uint32_t a) { return int16_t(m.u16(a)); }

struct Part { int x, y, w, h, palette; std::vector<uint8_t> index; };
using Frame = std::vector<Part>;
constexpr int kMaxFrames = 256;

Frame read_frame(const Memory& m, uint32_t ptr, const Vram& vram, int shift) {
  Frame out;
  const int count = m.u16(ptr);
  if (count > 32) return out;
  for (int k = 0; k < count; ++k) {
    const uint32_t p = ptr + 2 + 22 * uint32_t(k);
    if (!m.has(p, 22)) break;
    const int flags = s16(m, p);
    int px = s16(m, p + 2), py = s16(m, p + 4), w = s16(m, p + 6), h = s16(m, p + 8);
    const int palette = m.u16(p + 10);
    const int area = (s16(m, p + 12) + shift) & 0xFFFF;
    int left = s16(m, p + 14), top = s16(m, p + 16), right = s16(m, p + 18), bottom = s16(m, p + 20);
    const int page = area >> 2, du = (area & 1) ? 128 : 0, dv = (area & 2) ? 128 : 0;
    // Trimmed edges: flags 4/8 the right/bottom, 0x10/0x20 the left/top;
    // a trimmed side that faces the flip moves the part by a pixel.
    if (flags & 4) { --w; --right; if (flags & 2) ++px; }
    if (flags & 8) { --h; --bottom; if (flags & 1) ++py; }
    if (flags & 0x10) { --w; ++left; if (!(flags & 2)) ++px; }
    if (flags & 0x20) { --h; ++top; if (!(flags & 1)) ++py; }
    if (w <= 0 || h <= 0 || w > 256 || h > 256) continue;
    Part part{px, py, w, h, palette, {}};
    part.index.reserve(size_t(w * h));
    for (int yy = 0; yy < h; ++yy)
      for (int xx = 0; xx < w; ++xx) {
        const int u = (flags & 2) ? right - 1 - xx : left + xx;  // flag 2: mirrored across, 1: up and down
        const int v = (flags & 1) ? bottom - 1 - yy : top + yy;
        part.index.push_back(uint8_t(vram.texel4(page, (u + du) & 0xFF, (v + dv) & 0xFF)));
      }
    out.push_back(std::move(part));
  }
  return out;
}

// A set: up to 256 frame addresses; a 0 is an empty frame, and the list
// ends where an address leads outside the file.
std::vector<Frame> read_set(const Memory& m, uint32_t list, const Vram& vram, int shift) {
  std::vector<Frame> frames;
  for (int i = 0; i < kMaxFrames && m.has(list + 4 * uint32_t(i), 4); ++i) {
    const uint32_t p = m.u32(list + 4 * uint32_t(i));
    if (i > 0 && p && !m.has(p, 2)) break;
    frames.push_back(p && m.has(p, 2) ? read_frame(m, p, vram, shift) : Frame{});
  }
  while (!frames.empty() && frames.back().empty()) frames.pop_back();
  return frames;
}

bool write_set(const fs::path& path, const std::vector<Frame>& frames) {
  std::ofstream f(path, std::ios::binary | std::ios::trunc);
  auto u16 = [&](int v) { const char b[2] = {char(v & 0xFF), char((v >> 8) & 0xFF)}; f.write(b, 2); };
  f.write("RQIX", 4);
  const uint32_t n = uint32_t(frames.size());
  const char c[4] = {char(n), char(n >> 8), char(n >> 16), char(n >> 24)};
  f.write(c, 4);
  for (const Frame& fr : frames) {
    u16(int(fr.size()));
    for (const Part& p : fr) {
      u16(p.x); u16(p.y); u16(p.w); u16(p.h); u16(p.palette);
      f.write(reinterpret_cast<const char*>(p.index.data()), std::streamsize(p.index.size()));
    }
  }
  return bool(f);
}

// One of the stage program's graphics banks drawn into video memory: a kind
// word (4: compressed; 1, 2, 3: raw 4, 8 or 16 bits a pixel), then entries
// of (x << 16 | y, width << 16 | height, data) until 0xFFFFFFFF.
void apply_stage_bank(Vram& vram, const Memory& ovl, uint32_t banks, int index) {
  if (!ovl.has(banks, 4 * size_t(index + 1))) return;
  const uint32_t bank = ovl.u32(banks + 4 * uint32_t(index));
  const int kind = ovl.has(bank, 4) ? int(ovl.u32(bank)) : -1;
  for (uint32_t e = bank + 4; ovl.has(e, 12) && ovl.u32(e) != 0xFFFFFFFF; e += 12) {
    const uint32_t xy = ovl.u32(e), wh = ovl.u32(e + 4), data = ovl.u32(e + 8);
    int x = int(xy >> 16), y = int(xy & 0xFFFF), w = int(wh >> 16), h = int(wh & 0xFFFF);
    if (x >= 1024 || y >= 512) { x = int(xy & 0xFFFF); y = int(xy >> 16); w = int(wh & 0xFFFF); h = int(wh >> 16); }
    std::vector<uint8_t> px;
    int words = 0;
    if (kind == 4) {
      px = unpack_graphics(*ovl.bytes, data - ovl.base);
      words = w / 4;
    } else {
      const int bits = kind == 2 ? 8 : kind == 3 ? 16 : 4;
      words = w * bits / 16;
      const size_t from = data - ovl.base, want = size_t(words) * size_t(h) * 2;
      if (from < ovl.bytes->size())
        px.assign(ovl.bytes->begin() + long(from), ovl.bytes->begin() + long(std::min(ovl.bytes->size(), from + want)));
    }
    for (int r = 0; r < h; ++r)
      for (int k = 0; k < words; ++k) {
        const size_t o = (size_t(r) * size_t(words) + size_t(k)) * 2;
        if (o + 2 <= px.size() && y + r < 512 && x + k < 1024) vram.set(x + k, y + r, uint16_t(px[o] | px[o + 1] << 8));
      }
  }
}

// The first graphics bank (0-63) that writes every 128 x 128 block of
// video memory the set's frames read (blocks F_GAME.BIN or the stage's tile
// pages fill need none); -1 if none does.
int find_bank(const Memory& ovl, uint32_t list, int shift, uint32_t banks) {
  std::set<std::pair<int, int>> need;
  for (int i = 0; i < kMaxFrames && ovl.has(list + 4 * uint32_t(i), 4); ++i) {
    const uint32_t fp = ovl.u32(list + 4 * uint32_t(i));
    if (i > 0 && fp && !ovl.has(fp, 2)) break;
    if (!fp || !ovl.has(fp, 2)) continue;
    const int n = ovl.u16(fp);
    if (n > 32) continue;
    for (int k = 0; k < n; ++k) {
      const int area = (s16(ovl, fp + 2 + 22 * uint32_t(k) + 12) + shift) & 0xFFFF;
      const int page = area >> 2, q = area & 3;
      need.insert({(page % 16) * 64 + ((q & 1) ? 0x20 : 0), (page / 16) * 256 + ((q & 2) ? 0x80 : 0)});
    }
  }
  for (int g = 0; g < 64 && ovl.has(banks + 4 * uint32_t(g), 4); ++g) {
    const uint32_t b = ovl.u32(banks + 4 * uint32_t(g));
    if (!ovl.has(b, 4)) continue;
    std::set<std::pair<int, int>> got;
    for (uint32_t e = b + 4; ovl.has(e, 12) && ovl.u32(e) != 0xFFFFFFFF; e += 12)
      got.insert({int(ovl.u32(e) >> 16), int(ovl.u32(e) & 0xFFFF)});
    bool all = true, any = need.empty();
    for (const auto& [x, y] : need) {
      const bool filled = got.count({x, y}) != 0;
      any = any || filled;
      if (!filled && !(y >= 256 && x < 0x200) && !(y < 256 && x >= 0x200)) all = false;
    }
    if (all && any) return g;
  }
  return -1;
}

// Pictures as finished colours (RQOB): per frame a u16 part count; per part
// i16 x, i16 y, u16 width, u16 height, then width x height ARGB pixels.
struct ColourPart { int x, y, w, h; std::vector<uint32_t> px; };
using ColourFrame = std::vector<ColourPart>;

bool write_colour_set(const fs::path& path, const std::vector<ColourFrame>& frames) {
  std::vector<uint8_t> b{'R', 'Q', 'O', 'B'};
  auto u16 = [&](int v) { b.push_back(uint8_t(v)); b.push_back(uint8_t(v >> 8)); };
  auto u32 = [&](uint32_t v) { for (int k = 0; k < 4; ++k) b.push_back(uint8_t(v >> (8 * k))); };
  u32(uint32_t(frames.size()));
  for (const ColourFrame& f : frames) {
    u16(int(f.size()));
    for (const ColourPart& p : f) {
      u16(p.x); u16(p.y); u16(p.w); u16(p.h);
      for (uint32_t c : p.px) u32(c);
    }
  }
  std::ofstream f(path, std::ios::binary | std::ios::trunc);
  return bool(f.write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size())));
}

// A frame's parts in colour. `palette_of` gives a part's 16 colours (empty:
// the part is left out); `override` (non-0) replaces every part's palette;
// `shift` moves the texture page on. Same rectangle layout and trimming as
// read_frame, without its size limit.
template <class PaletteOf>
ColourFrame colour_frame(const Memory& m, uint32_t ptr, const Vram& vram, int override, int shift, PaletteOf palette_of) {
  ColourFrame out;
  const int count = m.u16(ptr);
  if (count > 32) return out;
  for (int k = 0; k < count; ++k) {
    const uint32_t p = ptr + 2 + 22 * uint32_t(k);
    if (!m.has(p, 22)) break;
    const int flags = s16(m, p);
    int px = s16(m, p + 2), py = s16(m, p + 4), w = s16(m, p + 6), h = s16(m, p + 8);
    const int palette = override ? override : s16(m, p + 10);
    const int area = s16(m, p + 12) + shift;
    int left = s16(m, p + 14), top = s16(m, p + 16), right = s16(m, p + 18), bottom = s16(m, p + 20);
    const int page = area >> 2, du = (area & 1) ? 128 : 0, dv = (area & 2) ? 128 : 0;
    if (flags & 4) { --w; --right; if (flags & 2) ++px; }
    if (flags & 8) { --h; --bottom; if (flags & 1) ++py; }
    if (flags & 0x10) { --w; ++left; if (!(flags & 2)) ++px; }
    if (flags & 0x20) { --h; ++top; if (!(flags & 1)) ++py; }
    std::vector<uint16_t> pal = palette_of(palette);
    if (w <= 0 || h <= 0 || pal.empty()) continue;
    // A shifted texture area (the Castle Entrance's upper castle wall) takes
    // in a few texels of a neighbouring tree and bush, which this palette
    // leaves as the placeholder green 0x03E0: those are see-through.
    if (shift)
      for (uint16_t& c : pal)
        if (c == 0x03E0) c = 0;
    ColourPart part{px, py, w, h, {}};
    part.px.reserve(size_t(w * h));
    for (int yy = 0; yy < h; ++yy)
      for (int xx = 0; xx < w; ++xx) {
        const int u = (flags & 2) ? right - 1 - xx : left + xx;
        const int v = (flags & 1) ? bottom - 1 - yy : top + yy;
        part.px.push_back(console_argb(pal[size_t(vram.texel4(page, (u + du) & 0xFF, (v + dv) & 0xFF))]));
      }
    out.push_back(std::move(part));
  }
  return out;
}

}  // namespace

bool import_sprite_sets(DiscImage& disc, const std::string& content_dir, const std::string& pack_dir,
                        std::string& error) {
  Json cfg, rooms_cfg;
  for (auto [file, json] : {std::pair{"sprites.json", &cfg}, std::pair{"rooms.json", &rooms_cfg}}) {
    std::ifstream f(fs::path(content_dir) / "importer" / file, std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    if (!f || !parse_json(ss.str(), *json, error)) { error = std::string("importer/") + file + ": " + error; return false; }
  }
  std::vector<uint8_t> dra_bytes, f_game;
  if (!disc.read_file("DRA.BIN", dra_bytes, error) || !disc.read_file("BIN/F_GAME.BIN", f_game, error)) return false;
  const Memory dra{&dra_bytes, kDraBase};
  Vram game_vram;
  place_game_graphics(game_vram, dra, f_game, num(rooms_cfg["dra"]["game_block_x"]));
  const fs::path out = fs::path(pack_dir) / "sprites";
  std::error_code ec;
  fs::create_directories(out, ec);
  const uint32_t sprite_banks_at = num(cfg["header"]["sprite_banks"]), gfx_banks_at = num(cfg["header"]["gfx_banks"]);
  // The shared palettes 0x100-0x1FF, from F_GAME.BIN.
  auto game_palette = [&](int n) {
    std::vector<uint16_t> p;
    if (n < 0x100 || n >= 0x200) return p;
    for (int k = 0; k < 16; ++k) {
      const size_t o = 0x40000 + size_t(n - 0x100) * 32 + size_t(k) * 2;
      p.push_back(uint16_t(f_game[o] | f_game[o + 1] << 8));
    }
    return p;
  };
  const fs::path objects = fs::path(pack_dir) / "objects";
  fs::create_directories(objects, ec);
  // DRA.BIN's shared sets in colour, over F_GAME.BIN's video memory (with a
  // DRA graphics list for some). A set's frame list ends at the first
  // address that leads nowhere.
  {
    const Json& oc = cfg["object_sets"];
    for (const auto& [key, list] : oc["dra"].o) {
      Vram v = game_vram;
      if (list.is_number()) apply_graphics_list(v, dra, num(rooms_cfg["dra"]["gfx_lists"]), list.as_int());
      const uint32_t frames_at = dra.u32(num(cfg["dra_sprite_banks"]) + 4 * uint32_t(std::stoul(key)));
      std::vector<ColourFrame> frames;
      for (int i = 0; i < oc["dra_max_frames"].as_int() && dra.has(frames_at + 4 * uint32_t(i), 4); ++i) {
        const uint32_t p = dra.u32(frames_at + 4 * uint32_t(i));
        if (i > 0 && !dra.has(p, 2)) break;
        frames.push_back(dra.has(p, 2) ? colour_frame(dra, p, v, 0, 0, game_palette) : ColourFrame{});
      }
      if (!write_colour_set(objects / ("dra" + key + ".sprites"), frames)) {
        error = "cannot write dra" + key + ".sprites";
        return false;
      }
    }
  }

  for (const auto& [stage, scfg] : cfg["stages"].o) {
    std::string up = stage;
    for (char& c : up) c = char(std::toupper(static_cast<unsigned char>(c)));
    std::vector<uint8_t> program, f_stage;
    if (!disc.read_file("ST/" + up + "/" + up + ".BIN", program, error) ||
        !disc.read_file("ST/" + up + "/F_" + up + ".BIN", f_stage, error))
      return false;
    StageGraphics gfx;
    if (!gfx.load(f_stage, program, num(rooms_cfg["palette_table"]), error)) return false;
    const Memory ovl{&program, kStageBase};

    // The stage's colour table: every palette in use, the shared ones
    // (0x100-0x1FF) from F_GAME.BIN where the stage doesn't set them.
    {
      std::vector<std::pair<int, std::array<uint16_t, 16>>> pals;
      for (int n = 0; n < 0x400; ++n) {
        std::array<uint16_t, 16> p{};
        bool any = false;
        for (int k = 0; k < 16; ++k) any |= (p[size_t(k)] = gfx.palettes[size_t(n * 16 + k)]) != 0;
        if (!any && n >= 0x100 && n < 0x200)
          for (int k = 0; k < 16; ++k) {
            const size_t o = 0x40000 + size_t(n - 0x100) * 32 + size_t(k) * 2;
            any |= (p[size_t(k)] = uint16_t(f_game[o] | f_game[o + 1] << 8)) != 0;
          }
        if (any) pals.push_back({n, p});
      }
      std::ofstream f(out / (stage + ".palettes"), std::ios::binary | std::ios::trunc);
      std::vector<uint8_t> b{'R', 'Q', 'P', 'L', uint8_t(pals.size()), uint8_t(pals.size() >> 8), 0, 0};
      for (const auto& [n, p] : pals) {
        b.push_back(uint8_t(n));
        b.push_back(uint8_t(n >> 8));
        for (uint16_t c : p) { b.push_back(uint8_t(c)); b.push_back(uint8_t(c >> 8)); }
      }
      f.write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size()));
    }

    // Video memory as the stage leaves it with a given graphics bank:
    // F_GAME.BIN's blocks, with the stage's tile pages and the bank drawn
    // over wherever they put something.
    std::map<int, Vram> by_bank;
    auto stage_vram = [&](int bank) -> const Vram& {
      auto it = by_bank.find(bank);
      if (it != by_bank.end()) return it->second;
      Vram staged;
      for (int y = 0; y < 256; ++y)
        for (int x = 0x200; x < 0x400; ++x) staged.set(x, y, gfx.vram_word(x, y));
      apply_stage_bank(staged, ovl, ovl.u32(kStageBase + gfx_banks_at), bank);
      Vram v = game_vram;
      for (size_t i = 0; i < v.words.size(); ++i)
        if (staged.words[i]) v.words[i] = staged.words[i];
      return by_bank.emplace(bank, std::move(v)).first->second;
    };

    const uint32_t sets = ovl.u32(kStageBase + sprite_banks_at);
    for (const auto& [key, s] : scfg["sets"].o) {
      const uint32_t number = uint32_t(std::stoul(key));
      const uint32_t list = ovl.has(sets + 4 * number, 4) ? ovl.u32(sets + 4 * number) : 0;
      if (!ovl.has(list, 4)) continue;
      const int shift = int(num(s.a[1]));
      int bank = s.a[0].is_number() ? s.a[0].as_int() : find_bank(ovl, list, shift, ovl.u32(kStageBase + gfx_banks_at));
      if (bank < 0) continue;
      if (!write_set(out / (stage + "_ovl" + key + ".isprites"), read_set(ovl, list, stage_vram(bank), shift))) {
        error = "cannot write " + stage + "_ovl" + key + ".isprites";
        return false;
      }
    }
    // Pictures cut straight from the texture pages: frame 0 empty, then one
    // rectangle a frame.
    for (const auto& [name, rects] : scfg["rects"].o) {
      const Vram& v = stage_vram(scfg["rect_banks"][name].as_int(2));
      std::vector<Frame> frames(1);
      for (const Json& r : rects.a) {
        const int page = r.a[0].as_int(), u0 = r.a[1].as_int(), v0 = r.a[2].as_int(), w = r.a[3].as_int(),
                  h = r.a[4].as_int(), pal = int(num(r.a[5]));
        Part p{0, 0, w, h, pal, {}};
        for (int y = 0; y < h; ++y)
          for (int u = 0; u < w; ++u) p.index.push_back(uint8_t(v.texel4(page, (u0 + u) & 0xFF, (v0 + y) & 0xFF)));
        frames.push_back({p});
      }
      if (!write_set(out / (stage + "_" + name + ".isprites"), frames)) {
        error = "cannot write " + stage + "_" + name + ".isprites";
        return false;
      }
    }
    // The stage's animation set 1 in colour (background objects), over the
    // stage's tile pages and graphics bank 1 alone, in each variant.
    if (cfg["object_sets"]["stages"].has(stage)) {
      Vram v;
      for (int y = 0; y < 256; ++y)
        for (int x = 0x200; x < 0x400; ++x) v.set(x, y, gfx.vram_word(x, y));
      apply_stage_bank(v, ovl, ovl.u32(kStageBase + gfx_banks_at), 1);
      auto stage_palette = [&](int n) {
        std::vector<uint16_t> p;
        if (n >= 0 && size_t(n) * 16 + 16 <= gfx.palettes.size()) {
          p.assign(gfx.palettes.begin() + n * 16, gfx.palettes.begin() + n * 16 + 16);
          if (std::any_of(p.begin(), p.end(), [](uint16_t c) { return c != 0; })) return p;
        }
        return game_palette(n);
      };
      const uint32_t set1 = ovl.has(sets + 4, 4) ? ovl.u32(sets + 4) : 0;
      std::vector<uint32_t> pointers;
      for (int i = 0; i < cfg["object_sets"]["stage_max_frames"].as_int() && ovl.has(set1 + 4 * uint32_t(i), 4); ++i) {
        const uint32_t p = ovl.u32(set1 + 4 * uint32_t(i));
        if (p && !ovl.has(p, 2)) break;
        pointers.push_back(p);
      }
      for (const Json& var : cfg["object_sets"]["stages"][stage].a) {
        const int override = int(num(var.a[0])), shift = var.a[1].as_int();
        std::vector<ColourFrame> frames;
        for (uint32_t p : pointers) frames.push_back(p ? colour_frame(ovl, p, v, override, shift, stage_palette) : ColourFrame{});
        char suffix[16] = "";
        if (override) std::snprintf(suffix, sizeof suffix, "_p%02x", override);
        std::string name = stage + "_ovl1" + suffix + (shift ? "_t" + std::to_string(shift) : "");
        if (!write_colour_set(objects / (name + ".sprites"), frames)) { error = "cannot write " + name + ".sprites"; return false; }
      }
    }
    // DRA.BIN's shared sets, drawn over this stage's video memory with the
    // given bank (the Castle Entrance's first enemy rooms).
    if (stage == cfg["dra_sets_with"].as_string()) {
      const Vram& shared = stage_vram(cfg["dra_sets_bank"].as_int());
      for (const auto& [key, shift] : cfg["dra_sets"].o) {
        const uint32_t list = dra.u32(num(cfg["dra_sprite_banks"]) + 4 * uint32_t(std::stoul(key)));
        if (!dra.has(list, 4)) continue;
        if (!write_set(out / ("dra" + key + ".isprites"), read_set(dra, list, shared, int(num(shift))))) {
          error = "cannot write dra" + key + ".isprites";
          return false;
        }
      }
    }
  }
  return true;
}

}  // namespace rq
