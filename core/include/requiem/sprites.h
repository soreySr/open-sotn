#pragma once
// Indexed sprites: animation sets read from your disc with their 4-bit
// colour indices kept (import_sprites.cpp), and the stage's whole
// colour table, so a frame can be drawn in any of the palettes the original
// switches between (colour variants, hit flashes, fades).
//
// Drawing follows the original's renderer (decomp: dra/4B758.c,
// RenderEntities, and func_800EB758 for scaling and rotation):
// - A frame is a few rectangles placed relative to the entity. Sets are
//   stored facing left (the original's default); `flip` (the original's
//   facingLeft flag) mirrors the frame about the entity's x, so a part at
//   [x, x + w) lands at [-x - w + 1, -x + 1).
// - A part's palette is its own plus the entity's palette, or the entity's
//   palette alone when that has the 0x8000 flag; a part with the flag keeps
//   its own palette whatever the entity's.
// - Colour 0x0000 is see-through. With a blend mode, pixels whose colour has
//   the blend bit (0x8000) are mixed with what is behind (half, add,
//   subtract or a quarter added); the rest are drawn solid.
// - "Opacity" (ENTITY_OPACITY) shades the texture: each channel times
//   opacity / 128.
// - Scaling (1/256 units) and rotation (4096 a turn) are about the entity's
//   position plus its rotation pivot.
#include <array>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "requiem/framebuffer.h"

namespace rq {

// For the checks (requiem_headless --play): what was asked for and isn't
// there, noted while `noting` points at one.
struct SpriteMisses {
  std::set<std::string> sets;                             // sets by name
  std::set<std::pair<const void*, int>> frames;           // a set there is, without that frame
  static inline SpriteMisses* noting = nullptr;
};

// Global palettes by number: 16 PlayStation colours each (0x0000 see-through,
// bit 15 the blend bit).
struct PaletteTable {
  std::map<int, std::array<uint16_t, 16>> palettes;
  const std::array<uint16_t, 16>* find(int n) const {
    const auto it = palettes.find(n);
    return it == palettes.end() ? nullptr : &it->second;
  }
};

struct SpriteSet {
  struct Part {
    int x = 0, y = 0, w = 0, h = 0;
    int palette = 0;               // the part's own palette, before the entity's is added
    std::vector<uint8_t> index;    // w * h colour indices, row by row
  };
  std::vector<std::vector<Part>> frames;
  // Its own number, new each time one is read: what is made from its pictures
  // is kept by this, since another set can come to stand at the same address.
  uint32_t id = next_id();
  static uint32_t next_id();
  bool has_frame(int f) const { return f > 0 && f < int(frames.size()) && !frames[size_t(f)].empty(); }
};

// Every set a content pack provides, by name ("dra2", "no3_ovl7", ...), and
// the palettes they are drawn with.
struct SpriteBank {
  // The palettes in use: the current stage's colour table with the shared
  // tables (HUD, items, weapons) over it. Each stage fills palettes 0x200
  // and up with its own colours, so the stage tables are kept apart
  // (<stage>.palettes: names of three characters with a digit, "no3",
  // "nz0") and select_stage() switches between them.
  PaletteTable palettes;
  PaletteTable shared;
  std::map<std::string, PaletteTable> stage_palettes;
  std::string stage;
  // Makes `palettes` the named stage's table plus the shared ones; a stage
  // without its own table keeps the current one.
  void select_stage(const std::string& name) {
    if (name == stage || !stage_palettes.count(name)) return;
    stage = name;
    palettes = stage_palettes[name];
    for (const auto& [n, p] : shared.palettes) palettes.palettes[n] = p;
  }
  std::map<std::string, SpriteSet> sets;
  const SpriteSet* find(const std::string& name) const {
    const auto it = sets.find(name);
    if (it == sets.end() && SpriteMisses::noting) SpriteMisses::noting->sets.insert(name);
    return it == sets.end() ? nullptr : &it->second;
  }
  bool empty() const { return sets.empty(); }
};

bool load_palette_table(const std::string& path, PaletteTable& out, std::string& error);
bool load_sprite_set(const std::string& path, SpriteSet& out, std::string& error);
// Loads every <name>.isprites and *.palettes file in a folder; returns how
// many sets it read.
int load_sprite_dir(const std::string& dir, SpriteBank& out, std::string& error);

namespace blend_mode {  // the original's blendMode values
constexpr int NONE = 0x00, HALF = 0x10, ADD = 0x30, SUB = 0x50, QUARTER = 0x70;
}

struct SpriteDraw {
  int palette = 0;          // the entity's palette (0x8000: use it alone)
  bool flip = false;        // the original's facingLeft: mirror the frame
  int blend = 0;            // blend_mode (0 solid)
  int opacity = -1;         // ENTITY_OPACITY shade 0-255 (128 = as is); -1 off
  int scale_x = 0x100, scale_y = 0x100;
  int rotate = 0;           // 0x1000 a full turn
  int pivot_x = 0, pivot_y = 0;
  bool mask_r = false, mask_g = false, mask_b = false;  // channel held at 128 while shaded
  int swap_from = -1, swap_to = -1;  // parts in the first palette take the second (a glow that runs through several)
  int only_part = -1;       // draw just this part of the frame, centred on (sx, sy); -1: the whole frame
};

// Draws `frame` of `set` with the entity at screen (sx, sy).
void draw_sprite(Framebuffer& fb, const PaletteTable& pals, const SpriteSet& set, int frame, int sx, int sy,
                 const SpriteDraw& d);

// A PlayStation colour (5:5:5) as 0xAARRGGBB, alpha 0 for 0x0000.
inline uint32_t psx_rgb(uint16_t c) {
  if (c == 0) return 0;
  const int r = c & 31, g = (c >> 5) & 31, b = (c >> 10) & 31;
  return 0xFF000000u | uint32_t(r * 255 / 31) << 16 | uint32_t(g * 255 / 31) << 8 | uint32_t(b * 255 / 31);
}

}  // namespace rq
