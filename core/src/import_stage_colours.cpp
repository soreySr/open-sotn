// A stage's colour programs from the disc; see import_stage_colours.h.
#include "requiem/import_stage_colours.h"

#include <cstdio>
#include <fstream>

namespace rq {
namespace {

constexpr uint32_t kListWord = kStageBase + 24;
constexpr uint32_t kEnd = 0xFFFFFFFFu;
constexpr uint32_t kColours = 0x300 * 16;  // the whole table: 0x300 palettes
constexpr int kMostPrograms = 0x100;

// `n` colours for the table from place `first` on; false if either runs over.
bool read_run(const Memory& ovl, uint32_t first, uint32_t n, uint32_t from, PaletteProgram& out) {
  if (!n || n > kColours || first > kColours - n || (from & 1) || !ovl.has(from, size_t(n) * 2)) return false;
  PaletteProgram::Frame f;
  f.offset = int(first);
  for (uint32_t k = 0; k < n; ++k) f.colours.push_back(ovl.u16(from + k * 2));
  out.frames.push_back(std::move(f));
  return true;
}

// The program at `at`. One with nothing to do reads as no steps.
bool read_program(const Memory& ovl, uint32_t at, PaletteProgram& out) {
  if ((at & 3) || !ovl.has(at, 4)) return false;
  const uint32_t head = ovl.u32(at);
  if (head == 0 || head == kEnd) return true;
  out.kind = int(head & 0xFF);
  out.groups = int(head & 0xFF00);
  out.freq = int(head >> 16);
  if (out.freq > 0x0FFF) return false;
  uint32_t p = at + 4;
  const auto ended = [&] { return ovl.has(p, 4) && ovl.u32(p) == kEnd; };
  switch (out.kind) {
    case PaletteEffects::BULK:
      for (; !ended(); p += 12)
        if (!ovl.has(p, 12) || !read_run(ovl, ovl.u32(p), ovl.u32(p + 4), ovl.u32(p + 8), out)) return false;
      return true;
    case PaletteEffects::COPY: case PaletteEffects::FADE: case PaletteEffects::CYCLE: case PaletteEffects::GLOW: {
      if (!ovl.has(p, 12)) return false;
      const uint32_t first = ovl.u32(p), n = ovl.u32(p + 4);
      for (p += 8; !ended(); p += 4) {
        if (!ovl.has(p, 4) || !read_run(ovl, first, n, ovl.u32(p), out)) return false;
        if (out.kind == PaletteEffects::COPY) break;
      }
      return true;
    }
    default: return false;
  }
}

}  // namespace

std::map<int, PaletteProgram> read_stage_programs(const Memory& ovl) {
  std::map<int, PaletteProgram> out;
  if (!ovl.has(kListWord, 4)) return out;
  const uint32_t list = ovl.u32(kListWord);
  for (int id = 0; id < kMostPrograms && ovl.has(list + 4 * uint32_t(id), 4); ++id) {
    PaletteProgram p;
    if (!read_program(ovl, ovl.u32(list + 4 * uint32_t(id)), p)) break;
    if (!p.frames.empty()) out[id] = std::move(p);
  }
  return out;
}

std::set<int> moving_palettes(const std::map<int, PaletteProgram>& programs) {
  std::set<int> out;
  for (const auto& [id, p] : programs) {
    if (!id) continue;
    for (const PaletteProgram::Frame& f : p.frames)
      for (int pal = f.offset >> 4; pal <= (f.offset + int(f.colours.size()) - 1) >> 4 && pal < 0x100; ++pal) out.insert(pal);
  }
  return out;
}

bool write_stage_programs(const std::string& path, const std::map<int, PaletteProgram>& programs) {
  std::string text = "# The stage's colour programs (import_stage_colours.cpp)\n";
  char b[32];
  for (const auto& [id, p] : programs) {
    text += "anim " + std::to_string(id) + " " + std::to_string(p.kind | p.groups) + " " + std::to_string(p.freq) + "\n";
    for (const PaletteProgram::Frame& f : p.frames) {
      std::snprintf(b, sizeof b, "set %x", unsigned(f.offset));
      text += b;
      for (uint16_t c : f.colours) {
        std::snprintf(b, sizeof b, " %04x", unsigned(c));
        text += b;
      }
      text += '\n';
    }
  }
  std::ofstream f(path, std::ios::binary | std::ios::trunc);
  f << text;
  return bool(f);
}

bool write_moving_tiles(const std::string& path, const std::vector<MovingTile>& tiles) {
  std::string b = "RQMT";
  for (int k = 0; k < 4; ++k) b += char(uint32_t(tiles.size()) >> (8 * k));
  for (const MovingTile& t : tiles) {
    for (int v : {t.id, t.palette}) { b += char(v); b += char(v >> 8); }
    for (size_t k = 0; k < 256; k += 2) b += char((t.index[k] & 15) | (t.index[k + 1] & 15) << 4);
  }
  std::ofstream f(path, std::ios::binary | std::ios::trunc);
  f.write(b.data(), std::streamsize(b.size()));
  return bool(f);
}

}  // namespace rq
