#pragma once
// Graphics helpers for the importer: the console's video memory as the game
// fills it, its 4-bit graphics compression, palettes and colours. They
// decode what the player's disc holds into ordinary pictures.
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace rq {

// A program file as the game loads it at `base`, read by address.
struct Memory {
  const std::vector<uint8_t>* bytes = nullptr;
  uint32_t base = 0;
  bool has(uint32_t addr, size_t n = 1) const {
    return bytes && addr >= base && addr - base + n <= bytes->size();
  }
  const uint8_t* at(uint32_t addr) const { return bytes->data() + (addr - base); }
  uint8_t u8(uint32_t addr) const { return *at(addr); }
  uint16_t u16(uint32_t addr) const { const uint8_t* p = at(addr); return uint16_t(p[0] | p[1] << 8); }
  uint32_t u32(uint32_t addr) const {
    const uint8_t* p = at(addr);
    return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
  }
};

constexpr uint32_t kDraBase = 0x800A0000;    // where DRA.BIN loads
constexpr uint32_t kStageBase = 0x80180000;  // where a stage's program loads

// Video memory: 1024 x 512 16-bit words.
struct Vram {
  std::vector<uint16_t> words = std::vector<uint16_t>(1024 * 512, 0);
  uint16_t get(int x, int y) const { return x >= 0 && x < 1024 && y >= 0 && y < 512 ? words[size_t(y) * 1024 + size_t(x)] : 0; }
  void set(int x, int y, uint16_t v) { if (x >= 0 && x < 1024 && y >= 0 && y < 512) words[size_t(y) * 1024 + size_t(x)] = v; }
  // A 4-bit texel: texture page `page` (64 words wide, 256 rows), texel (u, v).
  int texel4(int page, int u, int v) const;
};

// Unpacks the game's compressed graphics starting at `start`: an 8-byte
// dictionary, then 4-bit commands that write 4-bit pixels.
std::vector<uint8_t> unpack_graphics(const std::vector<uint8_t>& src, size_t start);

// F_GAME.BIN's 32 blocks placed in video memory where the game puts them
// (each block's x from DRA.BIN's table at `block_x`).
void place_game_graphics(Vram& vram, const Memory& dra, const std::vector<uint8_t>& f_game, uint32_t block_x);

// One of DRA.BIN's graphics lists (`lists` is the list table, `number`
// picks one) unpacked into video memory.
void apply_graphics_list(Vram& vram, const Memory& dra, uint32_t lists, int number);

// One of a stage program's graphics banks (`banks` is their table) drawn into
// video memory: a kind word (4: compressed; 1, 2, 3: raw 4, 8 or 16 bits a
// pixel), then entries of (x << 16 | y, width << 16 | height, data) until
// 0xFFFFFFFF.
void apply_stage_bank(Vram& vram, const Memory& ovl, uint32_t banks, int index);

// A picture kept as palette indices (RQIX): each frame is a few
// rectangles, each with its palette number and one index byte a pixel.
struct IndexPart { int x, y, w, h, palette; std::vector<uint8_t> index; };
using IndexFrame = std::vector<IndexPart>;
bool write_index_set(const std::string& path, const std::vector<IndexFrame>& frames);
// Colour tables by number, 16 colours each (RQPL).
bool write_palettes(const std::string& path, const std::vector<std::pair<int, std::vector<uint16_t>>>& palettes);
// One animation frame's parts cut from video memory, flips and trims applied.
IndexFrame read_index_frame(const Memory& m, uint32_t ptr, const Vram& vram, int shift);

// A picture kept as plain rows of 4- or 8-bit pixels (4-bit: low half
// first) at `pixels` in a file, and its `count` colours at `colours`.
struct FlatPicture { uint32_t pixels; int w, h, bits; uint32_t colours; int count; };
// False if the file ends before it does.
bool read_flat_picture(const std::vector<uint8_t>& file, const FlatPicture& p, std::vector<uint16_t>& colours,
                       std::vector<uint8_t>& index);

// A console colour as ARGB: 0 stays 0 (see-through); otherwise alpha 0x7F
// if its blend bit is set, 0xFF if not.
uint32_t console_argb(uint16_t c);

// A stage's own graphics: F_<STAGE>.BIN as 32 blocks of 128 x 128 4-bit
// pixels, four per texture page at x 0x200-0x3FF of video memory, and the
// palettes the game uses for it: the first 256 from the strip at x
// 0x200-0x2FF, y 0xF0-0xFF of that area, then the stage program's palette
// table (destination, length, address triples at `palette_table`) on top.
struct StageGraphics {
  std::vector<uint8_t> file;              // F_<STAGE>.BIN
  std::vector<uint16_t> palettes = std::vector<uint16_t>(0x4000, 0);  // 16 colours each
  int pages() const { return int(file.size() / 0x8000); }

  bool load(const std::vector<uint8_t>& f_stage, const std::vector<uint8_t>& program, uint32_t palette_table,
            std::string& error);
  uint16_t vram_word(int x, int y) const;      // x 0x200-0x3FF, y 0-0xFF
  int pixel(int page, int x, int y) const;     // 4-bit index on a page
  // A 16 x 16 tile picture: cell (0-255) of `page`, palette n (or 0x100 + n).
  std::vector<uint32_t> tile(int page, int cell, int palette, bool alt) const;
};

}  // namespace rq
