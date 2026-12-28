#include "requiem/import_gfx.h"

#include <algorithm>
#include <fstream>

namespace rq {

int Vram::texel4(int page, int u, int v) const {
  const int x = (page & 15) * 64 + (u >> 2), y = ((page >> 4) & 1) * 256 + v;
  return (get(x, y) >> ((u & 3) * 4)) & 15;
}

std::vector<uint8_t> unpack_graphics(const std::vector<uint8_t>& src, size_t start) {
  std::vector<uint8_t> out;
  if (start + 8 > src.size()) return out;
  const uint8_t* dict = src.data() + start;
  size_t pos = start + 8;
  bool low_next = false;  // each byte gives its high nibble, then its low one
  auto next = [&]() -> int {
    if (pos >= src.size()) return 15;  // ran off the data: treat as the end
    const uint8_t b = src[pos];
    if (!low_next) { low_next = true; return b >> 4; }
    low_next = false;
    ++pos;
    return b & 15;
  };
  int half = -1;  // a pixel waiting for its partner (pixels pair low nibble first)
  auto emit = [&](int px, int times) {
    for (int k = 0; k < times; ++k) {
      if (half < 0) { half = px; continue; }
      out.push_back(uint8_t(half | px << 4));
      half = -1;
    }
  };
  for (;;) {
    const int op = next();
    switch (op) {
      case 0: { const int hi = next(), lo = next(); emit(0, hi * 16 + lo + 0x13); break; }  // a long run of 0
      case 1: emit(next(), 1); break;                                                        // one pixel
      case 2: emit(next(), 2); break;                                                        // a pixel twice
      case 3: for (int k = 0; k < 2; ++k) emit(next(), 1); break;                           // two pixels
      case 4: for (int k = 0; k < 3; ++k) emit(next(), 1); break;                           // three pixels
      case 5: { const int px = next(); emit(px, next() + 3); break; }                       // a run
      case 6: emit(0, next() + 3); break;                                                    // a short run of 0
      case 15:
        if (half >= 0) out.push_back(uint8_t(half));
        return out;
      default: {  // 7-14: a dictionary entry
        const uint8_t d = dict[op - 7];
        if ((d & 0xF0) == 0x10) emit(d & 15, 1);
        else if ((d & 0xF0) == 0x20) emit(d & 15, 2);
        else if ((d & 0xF0) == 0x60) emit(0, (d & 15) + 3);
        break;
      }
    }
  }
}

void place_game_graphics(Vram& vram, const Memory& dra, const std::vector<uint8_t>& f_game, uint32_t block_x) {
  for (int i = 0; i < 32; ++i) {
    const int x = dra.u16(block_x + uint32_t(i) * 2);
    int y = 256 + ((i << 6) & 0x80), rows = 128;
    if (i == 26) { y = 0x181; rows = 0x7F; }  // this block's first row holds a palette instead
    for (int r = 0; r < rows; ++r)
      for (int k = 0; k < 32; ++k) {
        const size_t o = size_t(i) * 0x2000 + size_t(r) * 64 + size_t(k) * 2;
        if (o + 1 < f_game.size()) vram.set(x + k, y + r, uint16_t(f_game[o] | f_game[o + 1] << 8));
      }
  }
}

void apply_graphics_list(Vram& vram, const Memory& dra, uint32_t lists, int number) {
  const uint32_t list = dra.u32(lists + uint32_t(number) * 4);
  if (!dra.has(list, 4) || dra.u32(list) == 0xFFFFFFFF) return;
  const uint32_t kind = dra.u32(list);
  for (uint32_t e = list + 4; dra.has(e, 12) && dra.u32(e) != 0xFFFFFFFF; e += 12) {
    const uint32_t xy = dra.u32(e), wh = dra.u32(e + 4), data = dra.u32(e + 8);
    if (kind != 4 || !dra.has(data, 8)) continue;
    const int x = int(xy >> 16), y = int(xy & 0xFFFF), w = int(wh >> 16), h = int(wh & 0xFFFF);
    const std::vector<uint8_t> px = unpack_graphics(*dra.bytes, data - dra.base);
    const int words = w / 4;  // 4-bit pixels, four to a word
    for (int r = 0; r < h; ++r)
      for (int k = 0; k < words; ++k) {
        const size_t o = (size_t(r) * size_t(words) + size_t(k)) * 2;
        if (o + 2 <= px.size() && y + r < 512 && x + k < 1024) vram.set(x + k, y + r, uint16_t(px[o] | px[o + 1] << 8));
      }
  }
}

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

uint32_t console_argb(uint16_t c) {
  if (c == 0) return 0;
  const uint32_t r = c & 31, g = (c >> 5) & 31, b = (c >> 10) & 31;
  const uint32_t alpha = (c & 0x8000) ? 0x7F : 0xFF;
  return alpha << 24 | (r * 255 / 31) << 16 | (g * 255 / 31) << 8 | (b * 255 / 31);
}

bool StageGraphics::load(const std::vector<uint8_t>& f_stage, const std::vector<uint8_t>& program,
                         uint32_t palette_table, std::string& error) {
  file = f_stage;
  if (file.size() < 0x8000) { error = "the stage's graphics file is too short"; return false; }
  palettes.assign(0x4000, 0);
  for (int i = 0; i < 256; ++i)
    for (int k = 0; k < 16; ++k) palettes[size_t(i * 16 + k)] = vram_word(0x200 + (i % 16) * 16 + k, 0xF0 + i / 16);
  const Memory ovl{&program, kStageBase};
  // The palette list: the header's word 6 points at the stage's table of
  // lists, whose first leads to an op word (5: copy) and then the entries
  // (destination, length, source). Stages place it differently (0x8C in the
  // Castle Entrance, 0x90 in Marble Gallery); `palette_table` (where its
  // entries begin) is the fallback.
  if (ovl.has(kStageBase + 24, 4)) {
    const uint32_t cluts = ovl.u32(kStageBase + 24);
    if (ovl.has(cluts, 4)) {
      const uint32_t list = ovl.u32(cluts);
      if (ovl.has(list, 16) && ovl.u32(list) == 5) palette_table = list + 4 - kStageBase;
    }
  }
  for (uint32_t o = palette_table; o + 12 <= program.size(); o += 12) {
    const uint32_t dest = ovl.u32(kStageBase + o), length = ovl.u32(kStageBase + o + 4), from = ovl.u32(kStageBase + o + 8);
    if (!ovl.has(from, 1) || dest + length > palettes.size()) break;
    if (!ovl.has(from, size_t(length) * 2)) break;
    for (uint32_t k = 0; k < length; ++k) palettes[dest + k] = ovl.u16(from + k * 2);
  }
  return true;
}

uint16_t StageGraphics::vram_word(int x, int y) const {
  const int page = (x - 0x200) / 0x40, hx = (x - 0x200) % 0x40;
  const int block = page * 4 + (hx >= 0x20 ? 1 : 0) + (y >= 0x80 ? 2 : 0);
  const size_t o = size_t(block) * 0x2000 + size_t(y & 0x7F) * 64 + size_t(hx & 0x1F) * 2;
  return o + 1 < file.size() ? uint16_t(file[o] | file[o + 1] << 8) : 0;
}

int StageGraphics::pixel(int page, int x, int y) const {
  const int block = page * 4 + (x >= 128 ? 1 : 0) + (y >= 128 ? 2 : 0);
  const int bx = x & 127, by = y & 127;
  const size_t o = size_t(block) * 0x2000 + size_t(by) * 64 + size_t(bx / 2);
  if (o >= file.size()) return 0;
  return (bx & 1) ? file[o] >> 4 : file[o] & 15;
}

std::vector<uint32_t> StageGraphics::tile(int page, int cell, int palette, bool alt) const {
  std::vector<uint32_t> out(256);
  const size_t base = size_t((alt ? 0x100 : 0) + palette) * 16;
  for (int y = 0; y < 16; ++y)
    for (int x = 0; x < 16; ++x) {
      const size_t ix = base + size_t(pixel(page, (cell & 15) * 16 + x, (cell >> 4) * 16 + y));
      out[size_t(y * 16 + x)] = console_argb(ix < palettes.size() ? palettes[ix] : 0);
    }
  return out;
}

bool write_index_set(const std::string& path, const std::vector<IndexFrame>& frames) {
  std::ofstream f(path, std::ios::binary | std::ios::trunc);
  auto u16 = [&](int v) { const char b[2] = {char(v & 0xFF), char((v >> 8) & 0xFF)}; f.write(b, 2); };
  f.write("RQIX", 4);
  const uint32_t n = uint32_t(frames.size());
  const char c[4] = {char(n), char(n >> 8), char(n >> 16), char(n >> 24)};
  f.write(c, 4);
  for (const IndexFrame& fr : frames) {
    u16(int(fr.size()));
    for (const IndexPart& p : fr) {
      u16(p.x); u16(p.y); u16(p.w); u16(p.h); u16(p.palette);
      f.write(reinterpret_cast<const char*>(p.index.data()), std::streamsize(p.index.size()));
    }
  }
  return bool(f);
}

bool write_palettes(const std::string& path, const std::vector<std::pair<int, std::vector<uint16_t>>>& palettes) {
  std::vector<uint8_t> b{'R', 'Q', 'P', 'L'};
  const auto put = [&](size_t v) { b.push_back(uint8_t(v)); b.push_back(uint8_t(v >> 8)); };
  put(palettes.size());
  put(0);
  for (const auto& [n, colours] : palettes) {
    put(size_t(n));
    for (size_t k = 0; k < 16; ++k) put(k < colours.size() ? colours[k] : 0);
  }
  std::ofstream f(path, std::ios::binary | std::ios::trunc);
  return bool(f.write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size())));
}

// A frame of an animation set: a count, then 22-byte parts (flags, x, y,
// w, h, palette, texture area, left, top, right, bottom); the texture
// area plus `shift` picks the page and its quarter.
IndexFrame read_index_frame(const Memory& m, uint32_t ptr, const Vram& vram, int shift) {
  IndexFrame out;
  const int count = m.u16(ptr);
  if (count > 32) return out;
  for (int k = 0; k < count; ++k) {
    const uint32_t p = ptr + 2 + 22 * uint32_t(k);
    if (!m.has(p, 22)) break;
    const int flags = int16_t(m.u16(p));
    int px = int16_t(m.u16(p + 2)), py = int16_t(m.u16(p + 4)), w = int16_t(m.u16(p + 6)), h = int16_t(m.u16(p + 8));
    const int palette = m.u16(p + 10);
    const int area = (int16_t(m.u16(p + 12)) + shift) & 0xFFFF;
    int left = int16_t(m.u16(p + 14)), top = int16_t(m.u16(p + 16)), right = int16_t(m.u16(p + 18)), bottom = int16_t(m.u16(p + 20));
    const int page = area >> 2, du = (area & 1) ? 128 : 0, dv = (area & 2) ? 128 : 0;
    // Trimmed edges: flags 4/8 the right/bottom, 0x10/0x20 the left/top;
    // a trimmed side that faces the flip moves the part by a pixel.
    if (flags & 4) { --w; --right; if (flags & 2) ++px; }
    if (flags & 8) { --h; --bottom; if (flags & 1) ++py; }
    if (flags & 0x10) { --w; ++left; if (!(flags & 2)) ++px; }
    if (flags & 0x20) { --h; ++top; if (!(flags & 1)) ++py; }
    if (w <= 0 || h <= 0 || w > 256 || h > 256) continue;
    IndexPart part{px, py, w, h, palette, {}};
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

bool read_flat_picture(const std::vector<uint8_t>& file, const FlatPicture& p, std::vector<uint16_t>& colours,
                       std::vector<uint8_t>& index) {
  const size_t pixels = size_t(p.w) * size_t(p.h), per_byte = p.bits == 4 ? 2 : 1;
  if (p.pixels + pixels / per_byte > file.size() || p.colours + 2 * size_t(p.count) > file.size()) return false;
  index.resize(pixels);
  for (size_t i = 0; i < pixels; ++i) {
    const uint8_t two = file[p.pixels + i / per_byte];
    index[i] = p.bits == 8 ? two : i % 2 ? uint8_t(two >> 4) : uint8_t(two & 15);
  }
  colours.clear();
  for (size_t at = p.colours; colours.size() < size_t(p.count); at += 2) colours.push_back(uint16_t(file[at] | file[at + 1] << 8));
  return true;
}

}  // namespace rq
