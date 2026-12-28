#pragma once
// Reading a stage's colour programs from its program file, and writing them
// and the tiles they move for the engine (stage_colours.h).
#include <array>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "requiem/import_gfx.h"
#include "requiem/palette_anims.h"

namespace rq {

// The stage's programs by number. The header's word 6 leads to the list of
// their addresses; it has no end mark, so it is read until an entry isn't a
// program. A program: its kind (with the groups it belongs to in the high
// byte) and how many frames a step takes (16 bits each), then for a kind 5
// one runs of (first colour, count, colours) up to -1, for the others one
// first colour and count and then the address of each step's colours up to -1.
std::map<int, PaletteProgram> read_stage_programs(const Memory& ovl);

// The tile palettes (below 0x100) that programs other than the first change:
// the first only puts the stage's own colours in place.
std::set<int> moving_palettes(const std::map<int, PaletteProgram>& programs);

struct MovingTile { int id = 0, palette = 0; std::array<uint8_t, 256> index{}; };
bool write_stage_programs(const std::string& path, const std::map<int, PaletteProgram>& programs);
bool write_moving_tiles(const std::string& path, const std::vector<MovingTile>& tiles);

}  // namespace rq
