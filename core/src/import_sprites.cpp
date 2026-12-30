// Importing animation sets (enemies, effects, item drops) with their
// palette indices kept, and each stage's colour table, into the disc pack's
// sprites/ folder: <stage>.palettes (RQPL), <stage>_ovl<N>.isprites and
// <stage>_<name>.isprites (RQIX), dra<N>.isprites. Which sets, and which
// graphics bank fills video memory for each, come from
// content/importer/sprites.json.
//
// A frame is a few rectangles cut from video memory. A rectangle's texture
// page is the part's own plus the entity's page shift; flags trim and flip
// its edges. Video memory is rebuilt the way the game fills it: F_GAME.BIN
// at boot, then the stage's tile pages and one of the stage program's
// graphics banks.
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <set>
#include <sstream>

#include "requiem/import_gfx.h"
#include "requiem/importer.h"
#include "requiem/json.h"
#include "requiem/stage_file.h"
#include "requiem/weapons.h"

namespace rq {
namespace {
namespace fs = std::filesystem;

uint32_t num(const Json& v) {
  if (v.is_number()) return uint32_t(v.n);
  return uint32_t(std::stoul(v.as_string("0"), nullptr, 0));
}
int16_t s16(const Memory& m, uint32_t a) { return int16_t(m.u16(a)); }

using Part = IndexPart;
using Frame = IndexFrame;
constexpr int kMaxFrames = 256;

Frame read_frame(const Memory& m, uint32_t ptr, const Vram& vram, int shift) { return read_index_frame(m, ptr, vram, shift); }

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

// A set nothing draws as it stands: its entity takes only the corners of each
// picture's first part and stretches what is between them over a shape of its
// own, off a texture page it names itself. So neither the part's page nor its
// trims and flips count: a frame is that rectangle of `page`, whole, `across`
// px further right on it (and at most to column 255, where the original stops).
std::vector<Frame> read_stretched_set(const Memory& m, uint32_t list, const Vram& vram, int page, int across) {
  std::vector<Frame> frames;
  for (int i = 0; i < kMaxFrames && m.has(list + 4 * uint32_t(i), 4); ++i) {
    const uint32_t p = m.u32(list + 4 * uint32_t(i));
    if (i > 0 && p && !m.has(p, 24)) break;
    Frame& frame = frames.emplace_back();
    if (!p || !m.has(p, 24) || m.u16(p) == 0 || m.u16(p) > 32) continue;
    const int left = s16(m, p + 16) + across, top = s16(m, p + 18);
    const int w = std::min(s16(m, p + 20) + across, 255) - left, h = s16(m, p + 22) - top;
    if (left < 0 || top < 0 || w <= 0 || h <= 0 || top + h > 256) continue;
    Part cut{0, 0, w, h, 0, {}};
    cut.index.reserve(size_t(w * h));
    for (int k = 0; k < w * h; ++k) cut.index.push_back(uint8_t(vram.texel4(page, left + k % w, top + k / w)));
    frame.push_back(std::move(cut));
  }
  while (!frames.empty() && frames.back().empty()) frames.pop_back();
  return frames;
}

// A set kept the way the player's pictures are: a list of frames, each 8
// bytes (sprite number, its top bit set; the pivot's x and y; 0) naming one sprite of
// a sheet (a list of addresses; at each the width, height and place, then
// 4-bit colours, the left pixel in the low half). Every frame is one piece,
// drawn with palette `palette`.
std::vector<Frame> read_sheet_set(const Memory& m, uint32_t list, uint32_t sheet, int palette) {
  std::vector<Frame> frames;
  for (int i = 0; i < kMaxFrames && m.has(list + 4 * uint32_t(i), 4); ++i) {
    const uint32_t f = m.u32(list + 4 * uint32_t(i));
    if (!f) { frames.push_back({}); continue; }
    if (!m.has(f, 8)) break;
    const int sprite = m.u16(f);
    if (!(sprite & 0x8000) || m.u16(f + 6) != 0) break;
    const uint32_t at = sheet + 4 * uint32_t(sprite & 0x7FFF);
    const uint32_t p = m.has(at, 4) ? m.u32(at) : 0;
    if (!m.has(p, 4)) break;
    const int w = m.u8(p), h = m.u8(p + 1);
    if (!m.has(p + 4, size_t(w * h + 1) / 2)) break;
    Part part{s16(m, f + 2) + int8_t(m.u8(p + 2)), s16(m, f + 4) + int8_t(m.u8(p + 3)), w, h, palette, {}};
    for (int k = 0; k < w * h; ++k) {
      const uint8_t b = m.u8(p + 4 + uint32_t(k / 2));
      part.index.push_back(uint8_t((k & 1) ? b >> 4 : b & 15));
    }
    frames.push_back({std::move(part)});
  }
  while (!frames.empty() && frames.back().empty()) frames.pop_back();
  return frames;
}

bool write_set(const fs::path& path, const std::vector<Frame>& frames) { return write_index_set(path.string(), frames); }
bool same_frames(const std::vector<Frame>& a, const std::vector<Frame>& b) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); ++i) {
    if (a[i].size() != b[i].size()) return false;
    for (size_t k = 0; k < a[i].size(); ++k) {
      const IndexPart &p = a[i][k], &q = b[i][k];
      if (p.x != q.x || p.y != q.y || p.w != q.w || p.h != q.h || p.palette != q.palette || p.index != q.index) return false;
    }
  }
  return true;
}

// Which 128 x 128 blocks of video memory (by their first word's x and y) a
// set's pictures are cut from, picture by picture.
using Block = std::pair<int, int>;
using Blocks = std::set<Block>;
std::vector<Blocks> blocks_read(const Memory& ovl, uint32_t list, int shift) {
  std::vector<Blocks> pictures;
  for (int i = 0; i < kMaxFrames && ovl.has(list + 4 * uint32_t(i), 4); ++i) {
    const uint32_t fp = ovl.u32(list + 4 * uint32_t(i));
    if (i > 0 && fp && !ovl.has(fp, 2)) break;
    if (!fp || !ovl.has(fp, 2)) continue;
    const int n = ovl.u16(fp);
    if (n > 32) continue;
    Blocks need;
    for (int k = 0; k < n; ++k) {
      const int area = (s16(ovl, fp + 2 + 22 * uint32_t(k) + 12) + shift) & 0xFFFF;
      const int page = area >> 2, q = area & 3;
      need.insert({(page % 16) * 64 + ((q & 1) ? 0x20 : 0), (page / 16) * 256 + ((q & 2) ? 0x80 : 0)});
    }
    pictures.push_back(std::move(need));
  }
  return pictures;
}
// The blocks graphics bank g loads.
Blocks blocks_loaded(const Memory& ovl, uint32_t banks, int g) {
  Blocks got;
  if (!ovl.has(banks + 4 * uint32_t(g), 4)) return got;
  const uint32_t b = ovl.u32(banks + 4 * uint32_t(g));
  if (!ovl.has(b, 4)) return got;
  for (uint32_t e = b + 4; ovl.has(e, 12) && ovl.u32(e) != 0xFFFFFFFF; e += 12)
    got.insert({int(ovl.u32(e) >> 16), int(ovl.u32(e) & 0xFFFF)});
  return got;
}
// Blocks no bank needs to fill: F_GAME.BIN's and the stage's own tile pages.
bool always_there(const Block& b) { return b.second >= 256 ? b.first < 0x200 : b.first >= 0x200; }

// Whether graphics bank g fills every video-memory block the set's frames
// read (those always there aside) and at least one.
bool bank_fills(const Memory& ovl, uint32_t list, int shift, uint32_t banks, int g) {
  if (!ovl.has(banks + 4 * uint32_t(g), 4) || !ovl.has(ovl.u32(banks + 4 * uint32_t(g)), 4)) return false;
  Blocks need;
  for (const Blocks& picture : blocks_read(ovl, list, shift)) need.insert(picture.begin(), picture.end());
  const Blocks got = blocks_loaded(ovl, banks, g);
  const auto filled = [&](const Block& b) { return got.count(b) != 0; };
  return std::all_of(need.begin(), need.end(), [&](const Block& b) { return filled(b) || always_there(b); }) &&
         (need.empty() || std::any_of(need.begin(), need.end(), filled));
}

// The first graphics bank that fills the set's blocks, or -1.
int find_bank(const Memory& ovl, uint32_t list, int shift, uint32_t banks) {
  for (int g = 0; g < 64 && ovl.has(banks + 4 * uint32_t(g), 4); ++g)
    if (bank_fills(ovl, list, shift, banks, g)) return g;
  return -1;
}

// A stage's own objects can share one set although no room has them all: the
// Royal Chapel's torches, its short cut's block and a few pictures nothing
// uses. Then no bank fills the set. How many of its pictures are whole in
// video memory with bank g:
int whole_pictures(const Memory& ovl, uint32_t list, int shift, uint32_t banks, int g) {
  const Blocks got = blocks_loaded(ovl, banks, g);
  int n = 0;
  for (const Blocks& need : blocks_read(ovl, list, shift))
    n += !need.empty() && std::all_of(need.begin(), need.end(), [&](const Block& b) { return got.count(b) != 0 || always_there(b); });
  return n;
}
// The rooms' bank with the most of them; -1 if none has any.
int fullest_bank(const Memory& ovl, uint32_t list, int shift, uint32_t banks, const std::set<int>& room_banks) {
  int best = -1, most = 0;
  for (int g : room_banks)
    if (const int n = whole_pictures(ovl, list, shift, banks, g); n > most) best = g, most = n;
  return best;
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
    if (!disc.read_file(stage_folder(up) + up + ".BIN", program, error) ||
        !disc.read_file(stage_folder(up) + "F_" + up + ".BIN", f_stage, error))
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
      Vram v = game_vram;
      for (int y = 0; y < 256; ++y)
        for (int x = 0x200; x < 0x400; ++x)
          if (const uint16_t w = gfx.vram_word(x, y)) v.set(x, y, w);
      // The bank replaces every word it loads, clear (0) ones too: what F_GAME
      // left under a picture's see-through texels must not show. Loaded once
      // over 0s and once over 1s, a word either changes is one it wrote.
      Vram over0, over1;
      std::fill(over1.words.begin(), over1.words.end(), uint16_t(0xFFFF));
      apply_stage_bank(over0, ovl, ovl.u32(kStageBase + gfx_banks_at), bank);
      apply_stage_bank(over1, ovl, ovl.u32(kStageBase + gfx_banks_at), bank);
      for (size_t i = 0; i < v.words.size(); ++i)
        if (over0.words[i] != 0 || over1.words[i] != 0xFFFF) v.words[i] = over0.words[i];
      return by_bank.emplace(bank, std::move(v)).first->second;
    };

    // The graphics banks the stage's rooms load (each room's objGfxId - 1,
    // from the room table the header points to; 0 loads none).
    std::set<int> room_banks;
    for (uint32_t a = ovl.u32(kStageBase + 16); ovl.has(a, 8) && ovl.u8(a) != 0x40; a += 8)
      if (ovl.u8(a + 6)) room_banks.insert(ovl.u8(a + 6) - 1);

    const uint32_t sets = ovl.u32(kStageBase + sprite_banks_at);
    std::map<std::string, int> set_banks;  // the bank each set was read from, by its number
    for (const auto& [key, s] : scfg["sets"].o) {
      // Its number, or the one it names: the same set again with another shift.
      const uint32_t number = s.a.size() > 2 ? uint32_t(s.a[2].as_int()) : uint32_t(std::stoul(key));
      const uint32_t list = ovl.has(sets + 4 * number, 4) ? ovl.u32(sets + 4 * number) : 0;
      if (!ovl.has(list, 4)) continue;
      const int shift = int(num(s.a[1]));
      int bank = s.a[0].is_number() ? s.a[0].as_int() : find_bank(ovl, list, shift, ovl.u32(kStageBase + gfx_banks_at));
      // No bank has all of it: each room's own then gives what is seen there.
      const bool shared_out = bank < 0;
      if (shared_out) {
        bank = fullest_bank(ovl, list, shift, ovl.u32(kStageBase + gfx_banks_at), room_banks);
        if (bank < 0) {
          std::printf("sprites: %s set %s left out: no room has its pictures\n", stage.c_str(), key.c_str());
          continue;
        }
        std::printf("sprites: %s set %s in parts, most of it from graphics bank %d\n", stage.c_str(), key.c_str(), bank);
      }
      set_banks[key] = bank;
      const std::vector<Frame> main = read_set(ovl, list, stage_vram(bank), shift);
      if (!write_set(out / (stage + "_ovl" + key + ".isprites"), main)) {
        error = "cannot write " + stage + "_ovl" + key + ".isprites";
        return false;
      }
      // The set as each room's own bank leaves video memory, where that bank
      // loads all of the set's pictures and they differ:
      // <stage>_ovl<n>_b<bank>, which a room with that bank uses. (A bank
      // that loads only some of them holds other things there: the set
      // isn't seen in its rooms. Unless no bank has more than some.)
      for (int b : room_banks) {
        const uint32_t banks = ovl.u32(kStageBase + gfx_banks_at);
        if (b == bank || !(shared_out ? whole_pictures(ovl, list, shift, banks, b) > 0 : bank_fills(ovl, list, shift, banks, b))) continue;
        Vram over = stage_vram(bank);
        apply_stage_bank(over, ovl, ovl.u32(kStageBase + gfx_banks_at), b);
        const std::vector<Frame> other = read_set(ovl, list, over, shift);
        if (same_frames(other, main)) continue;
        const std::string name = stage + "_ovl" + key + "_b" + std::to_string(b) + ".isprites";
        if (!write_set(out / name, other)) {
          error = "cannot write " + name;
          return false;
        }
      }
    }
    // Sets kept like the player's pictures (Richter): [sheet, palette].
    for (const auto& [key, sheet] : scfg["sheet_sets"].o) {
      const uint32_t at = sets + 4 * uint32_t(std::stoul(key));
      if (!ovl.has(at, 4) || !ovl.has(ovl.u32(at), 8)) continue;
      const std::vector<Frame> frames = read_sheet_set(ovl, ovl.u32(at), num(sheet.a[0]), int(num(sheet.a[1])));
      if (!write_set(out / (stage + "_ovl" + key + ".isprites"), frames)) {
        error = "cannot write " + stage + "_ovl" + key + ".isprites";
        return false;
      }
    }
    // The bank of the room objects of type `type` stand in, or -1 (`asked`:
    // with any of these bits in their parameter).
    auto bank_of_object = [&](int type, int asked = 0) {
      StageFile layout;
      std::string why;
      return layout.parse(program, why) ? layout.bank_with_object(type, asked) : -1;
    };
    // Sets whose pictures are only stretched over shapes: [texture page, the
    // type of the object whose room's bank has them, how far right on the page
    // the entity moves them (none: not at all)].
    for (const auto& [key, s] : scfg["stretched_sets"].o) {
      const uint32_t at = sets + 4 * uint32_t(std::stoul(key));
      const int bank = bank_of_object(s.a[1].as_int());
      std::vector<Frame> frames;
      if (bank >= 0 && ovl.has(at, 4) && ovl.has(ovl.u32(at), 4)) frames = read_stretched_set(ovl, ovl.u32(at), stage_vram(bank), s.a[0].as_int(), s.a.size() > 2 ? s.a[2].as_int() : 0);
      std::printf("sprites: %s set %s, stretched: %d pictures from graphics bank %d\n", stage.c_str(), key.c_str(), std::max(0, int(frames.size()) - 1), bank);
      if (frames.empty()) continue;
      if (!write_set(out / (stage + "_ovl" + key + ".isprites"), frames)) {
        error = "cannot write " + stage + "_ovl" + key + ".isprites";
        return false;
      }
    }
    // Pictures cut straight from the texture pages: frame 0 empty, then one
    // rectangle a frame.
    for (const auto& [name, rects] : scfg["rects"].o) {
      // A bank by number; "set N": whichever bank set N's pictures came from;
      // or "object N": the bank of the room objects of type N stand in ("object
      // N & bits": those with any of these bits in their parameter).
      const Json& which = scfg["rect_banks"][name];
      int bank = which.is_number() ? which.as_int() : 2;
      if (which.is_string() && which.s.rfind("set ", 0) == 0) {
        const auto it = set_banks.find(which.s.substr(4));
        if (it != set_banks.end()) bank = it->second;
      }
      if (which.is_string() && which.s.rfind("object ", 0) == 0) {
        const size_t mask = which.s.find('&');
        const int found = bank_of_object(std::stoi(which.s.substr(7)), mask == std::string::npos ? 0 : std::stoi(which.s.substr(mask + 1), nullptr, 0));
        if (found >= 0) bank = found;
        std::printf("sprites: %s %s from graphics bank %d%s\n", stage.c_str(), name.c_str(), bank, found >= 0 ? "" : " (a guess: no room has the object)");
      }
      const Vram& v = stage_vram(bank);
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

namespace {

// --- Weapon pictures --------------------------------------------------------

// Which value a weapon file has in a table of value -> [files].
int weapon_lookup(const Json& table, int file, int fallback) {
  for (const auto& [value, files] : table.o)
    for (const Json& f : files.a)
      if (f.as_int() == file) return int(std::stoul(value, nullptr, 0));
  return fallback;
}

// A plausible frame: 1-32 rectangles, each with sane flags, size, palette,
// texture area and a texture rectangle matching its size.
bool weapon_frame_ok(const Memory& prg, uint32_t p) {
  if (!prg.has(p, 2) || (p & 1)) return false;
  const int n = prg.u16(p);
  if (n < 1 || n > 32 || !prg.has(p + 2, size_t(22 * n))) return false;
  for (int k = 0; k < n; ++k) {
    const uint32_t q = p + 2 + 22 * uint32_t(k);
    const int flags = s16(prg, q), w = s16(prg, q + 6), h = s16(prg, q + 8), clut = s16(prg, q + 10),
              area = s16(prg, q + 12), left = s16(prg, q + 14), top = s16(prg, q + 16), right = s16(prg, q + 18),
              bottom = s16(prg, q + 20);
    if (!(flags >= 0 && flags < 0x400 && w > 0 && w <= 256 && h > 0 && h <= 256 && clut >= 0 && clut < 0x100 &&
          area >= 0 && area < 16))
      return false;
    if (!(left >= 0 && left < right && right <= 256 && top >= 0 && top < bottom && bottom <= 256)) return false;
    if (std::abs((right - left) - w) > 1 || std::abs((bottom - top) - h) > 1) return false;
  }
  return true;
}

// A file's next list of frames after `from`: found the same way (one or two
// 0 entries, then at least three plausible frames).
std::optional<std::pair<uint32_t, int>> next_weapon_set(const Memory& prg, uint32_t from) {
  for (uint32_t a = from; prg.has(a, 4); a += 4) {
    if (prg.u32(a) != 0) continue;
    int n = 1, real = 0;
    while (n < 256 && prg.has(a + 4 * uint32_t(n), 4)) {
      const uint32_t p = prg.u32(a + 4 * uint32_t(n));
      if (p != 0 && !weapon_frame_ok(prg, p)) break;
      if (p == 0 && real == 0 && n > 1) break;
      if (p == 0 && real > 0) break;
      real += p != 0;
      ++n;
    }
    if (real >= 3) {
      if (prg.u32(a + 4) == 0) { a += 4; --n; }  // the 0 before was only padding
      return std::pair{a, n};
    }
  }
  return std::nullopt;
}

// The weapon's animation set, found by its shape: a 0 (frame 0 is empty),
// then frame addresses (or 0s) of plausible frames. The first list long
// enough that has every frame the weapon's poses use; else the first long
// enough one.
std::optional<std::pair<uint32_t, int>> find_weapon_set(const Memory& prg, const std::set<int>& needed) {
  const uint32_t end = prg.base + uint32_t(prg.bytes->size());
  const int most = needed.empty() ? 0 : *needed.rbegin();
  std::optional<std::pair<uint32_t, int>> best;
  // Nearly every file starts with it, right after its sixteen functions; a
  // frame there may be there and have no parts.
  if (const uint32_t at = prg.base + 0x40; prg.has(at, 4) && prg.u32(at) == 0) {
    int n = 1, real = 0;
    while (prg.has(at + 4 * uint32_t(n), 4) && n < 512) {
      const uint32_t p = prg.u32(at + 4 * uint32_t(n));
      if (p && !weapon_frame_ok(prg, p) && !(prg.has(p, 2) && prg.u16(p) == 0)) break;
      real += p && prg.u16(p);
      ++n;
    }
    if (n > most && real) return std::pair{at, n};
  }
  for (uint32_t a = prg.base; a < end - 8; a += 4) {
    if (prg.u32(a) != 0) continue;
    int n = 1;
    while (prg.has(a + 4 * uint32_t(n), 4) && n < 512) {
      const uint32_t p = prg.u32(a + 4 * uint32_t(n));
      if (p == 0 || weapon_frame_ok(prg, p)) ++n;
      else break;
    }
    if (n <= most) continue;
    bool all = true;
    for (int f : needed)
      if (f && !prg.u32(a + 4 * uint32_t(f))) all = false;
    if (all) return std::pair{a, n};
    if (!best) best = std::pair{a, n};
  }
  return best;
}

// The weapon palette table's address, read from the palette-loading
// function's code (the program table's slot `slot`): the first word loaded
// through an address built from a lui and an added index.
std::optional<uint32_t> weapon_palette_table(const Memory& prg, uint32_t slot) {
  const uint32_t fn = prg.u32(prg.base + slot), end = prg.base + uint32_t(prg.bytes->size());
  if (!prg.has(fn, 4)) return std::nullopt;
  std::map<int, uint32_t> high;  // registers holding an address's upper half
  std::set<int> indexed;         // ... with an index added
  for (uint32_t k = 0; k < 80 && prg.has(fn + 4 * k, 4); ++k) {
    const uint32_t w = prg.u32(fn + 4 * k);
    const int op = int(w >> 26), rs = int(w >> 21 & 31), rt = int(w >> 16 & 31), rd = int(w >> 11 & 31);
    const int32_t imm = int16_t(w & 0xFFFF);
    if (op == 0x0F) {  // lui
      high[rt] = (w & 0xFFFF) << 16;
    } else if (op == 0 && (w & 0x3F) == 0x21) {  // addu
      const auto a = high.find(rs), b = high.find(rt);
      if (a != high.end() || b != high.end()) {
        high[rd] = a != high.end() ? a->second : b->second;
        indexed.insert(rd);
      } else {
        high.erase(rd);
      }
    } else if ((op == 0x23 || op == 0x09 || op == 0x25 || op == 0x21) && high.count(rs)) {  // lw, addiu, lhu, lh
      const uint32_t addr = high[rs] + uint32_t(imm);
      if (op == 0x23 && indexed.count(rs) && addr >= prg.base && addr < end) return addr;
      if (op == 0x09) high[rt] = addr & 0xFFFF0000;
    } else if (op == 0 && (w & 0x3F) == 0x08) {  // jr
      break;
    }
  }
  return std::nullopt;
}

}  // namespace

bool import_weapon_pictures(DiscImage& disc, const std::string& content_dir, const std::string& pack_dir,
                            std::string& error) {
  Json cfg;
  {
    std::ifstream f(fs::path(content_dir) / "importer" / "player.json", std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    if (!f || !parse_json(ss.str(), cfg, error)) { error = "importer/player.json: " + error; return false; }
  }
  const Json& wc = cfg["weapon_pictures"];
  std::vector<uint8_t> weapons;
  if (!disc.read_file("BIN/WEAPON0.BIN", weapons, error)) return false;
  std::vector<uint8_t> dra_bytes;
  if (!disc.read_file("DRA.BIN", dra_bytes, error)) return false;
  const Memory dra{&dra_bytes, kDraBase};
  // Which palette sets each weapon file's items load, and which frames its
  // poses use: from the weapon data imported beside the player.
  std::map<int, std::set<int>> sets;
  std::map<int, std::set<int>> needed;
  {
    std::ifstream f(fs::path(pack_dir) / "player" / "weapons.txt");
    std::map<int, int> file_of_item;
    std::string line;
    while (std::getline(f, line)) {
      std::istringstream in(line);
      std::string word;
      in >> word;
      if (word == "equip") {
        int id, attack, defense, element, category, wid;
        in >> id >> attack >> defense >> element >> category >> wid;
        if (wid >= 0) file_of_item[id] = wid / WeaponData::PER_FILE;
      } else if (word == "epal") {
        int id, pal;
        in >> id >> pal;
        if (file_of_item.count(id)) sets[file_of_item[id]].insert(pal);
      } else if (word == "wframes") {
        int wid, variant, frame;
        in >> wid >> variant;
        while (in >> frame) needed[wid / WeaponData::PER_FILE].insert(frame);
      }
    }
  }
  const uint32_t block = num(cfg["weapon_block"]), chr = num(wc["chr_size"]);
  const fs::path out = fs::path(pack_dir) / "sprites";
  std::error_code ec;
  fs::create_directories(out, ec);
  std::vector<std::pair<int, std::array<uint16_t, 16>>> palettes;
  std::ostringstream info;
  info << "# wset FILE UNK5A BLEND PALETTE_OFFSET  (palettes: 0x2000 + file * 0x100 + set * 0x20 + n)\n";
  for (const auto& [n, pal_sets] : sets) {
    if ((size_t(n) + 1) * block > weapons.size()) continue;
    const std::vector<uint8_t> program(weapons.begin() + long(size_t(n) * block + chr),
                                       weapons.begin() + long((size_t(n) + 1) * block));
    const Memory prg{&program, num(wc["program_base"])};
    // The file's pictures where both hands' copies go.
    Vram vram;
    for (int y0 : {0x100, 0x180})
      for (int r = 0; r < 128; ++r)
        for (int k = 0; k < 64; ++k) {
          const size_t o = size_t(n) * block + size_t(r) * 128 + size_t(k) * 2;
          vram.set(0x240 + k, y0 + r, uint16_t(weapons[o] | weapons[o + 1] << 8));
        }
    const int shift = weapon_lookup(wc["unk5a"], n, int(num(wc["unk5a_default"])));
    // A few files draw a list that the game itself keeps, over their own sheet.
    const int kept = weapon_lookup(wc["shared_list"], n, -1);
    const Memory& lists = kept >= 0 ? dra : prg;
    auto found = kept >= 0 ? std::optional<std::pair<uint32_t, int>>{} : find_weapon_set(prg, needed[n]);
    if (kept >= 0) {
      const uint32_t from = dra.u32(num(wc["dra_sprite_banks"]) + 4 * uint32_t(kept));
      int frames = 1;
      auto good = [&](int i) {
        if (!dra.has(from + 4 * uint32_t(i), 4)) return false;
        const uint32_t p = dra.u32(from + 4 * uint32_t(i));
        return p == 0 || weapon_frame_ok(dra, p);
      };
      while (frames < 160 && good(frames)) ++frames;
      found = {from, frames};
    }
    if (!found) continue;
    const auto [at, count] = *found;
    // Parts flagged 0x100 draw in front of Alucard, the rest just behind
    // him: two sets, frame 0 empty in both.
    std::vector<Frame> back(1), front(1);
    for (int f = 1; f < count; ++f) {
      const uint32_t p = lists.u32(at + 4 * uint32_t(f));
      Frame b, fr;
      if (p)
        for (int k = 0; k < lists.u16(p); ++k) {
          std::vector<uint8_t> one{1, 0};  // one rectangle at a time, each with its own flags
          one.insert(one.end(), lists.at(p + 2 + 22 * uint32_t(k)), lists.at(p + 2 + 22 * uint32_t(k)) + 22);
          Frame part = read_frame(Memory{&one, 0}, 0, vram, shift);
          // Past the weapon's own colours: one of the shared palettes,
          // counted from the first hand's.
          for (auto& pp : part)
            if (pp.palette >= 0x20) pp.palette = 0x8000 | (0x110 + pp.palette);
          Frame& into = (lists.u16(p + 2 + 22 * uint32_t(k)) & 0x100) ? fr : b;
          into.insert(into.end(), part.begin(), part.end());
        }
      back.push_back(std::move(b));
      front.push_back(std::move(fr));
    }
    char name[32];
    std::snprintf(name, sizeof name, "weapon%02d", n);
    if (!write_set(out / (std::string(name) + ".isprites"), back) ||
        !write_set(out / (std::string(name) + "_front.isprites"), front)) {
      error = std::string("cannot write ") + name;
      return false;
    }
    // Its second list of frames, when it has one: explosions and flames
    // that aren't held in the hand.
    if (const auto second = kept >= 0 ? std::nullopt : next_weapon_set(prg, at + 4 * uint32_t(count))) {
      const int loose_shift = weapon_lookup(wc["unk5a_second"], n, int(num(wc["unk5a_second_default"])));
      std::vector<Frame> loose(1);
      for (int f = 1; f < second->second; ++f) {
        const uint32_t p = prg.u32(second->first + 4 * uint32_t(f));
        loose.push_back(p ? read_frame(prg, p, vram, loose_shift) : Frame{});
      }
      if (!write_set(out / (std::string(name) + "_b.isprites"), loose)) {
        error = std::string("cannot write ") + name + "_b";
        return false;
      }
    }
    // The whole picture sheet, for the pieces drawn as stretched and turned
    // quads (slashes, rings, a shield's creature): frame 1, 256 x 128.
    {
      Frame sheet(1);
      auto& part = sheet[0];
      part.x = part.y = 0;
      part.w = 256;
      part.h = 128;
      part.palette = 0;
      for (int v = 0; v < 128; ++v)
        for (int u = 0; u < 256; ++u) part.index.push_back(uint8_t(vram.texel4(0x19, u, v)));
      std::vector<Frame> frames(1);
      frames.push_back(std::move(sheet));
      if (!write_set(out / (std::string(name) + "_page.isprites"), frames)) {
        error = std::string("cannot write ") + name + "_page";
        return false;
      }
    }
    // Each palette set the items load: 24 palettes from the table entry.
    const auto table = weapon_palette_table(prg, num(wc["palette_function_slot"]));
    for (int c : pal_sets) {
      const uint32_t src = table && prg.has(*table + 4 * uint32_t(c), 4) ? prg.u32(*table + 4 * uint32_t(c)) : 0;
      if (!prg.has(src, 1)) continue;
      for (int k = 0; k < wc["palettes_per_set"].as_int() && prg.has(src + 32 * uint32_t(k), 32); ++k) {
        std::array<uint16_t, 16> cols{};
        for (int i = 0; i < 16; ++i) cols[size_t(i)] = prg.u16(src + 32 * uint32_t(k) + 2 * uint32_t(i));
        palettes.push_back({int(num(wc["palette_base"])) + n * 0x100 + c * 0x20 + k, cols});
      }
    }
    info << "wset " << n << " " << shift << " " << weapon_lookup(wc["blend"], n, 0) << " "
         << weapon_lookup(wc["palette_offset"], n, 0) << "\n";
  }
  {
    std::vector<uint8_t> b{'R', 'Q', 'P', 'L'};
    for (int k = 0; k < 4; ++k) b.push_back(uint8_t(palettes.size() >> (8 * k)));
    for (const auto& [n, p] : palettes) {
      b.push_back(uint8_t(n));
      b.push_back(uint8_t(n >> 8));
      for (uint16_t c : p) { b.push_back(uint8_t(c)); b.push_back(uint8_t(c >> 8)); }
    }
    std::ofstream f(out / "weapons.palettes", std::ios::binary | std::ios::trunc);
    if (!f.write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size()))) {
      error = "cannot write weapons.palettes";
      return false;
    }
  }
  std::ofstream f(out / "weapon_sprites.txt", std::ios::binary | std::ios::trunc);
  if (!(f << info.str())) { error = "cannot write weapon_sprites.txt"; return false; }
  return true;
}

}  // namespace rq
