#pragma once
// A stage's own colour programs: the scenery whose colours move by
// themselves (palette_anims.h tells how a program runs). The importer
// reads them from the stage's program file on the disc: the stage's list of
// programs as text (art/<stage>.colours.txt), and every tile picture one of
// them touches kept as colour numbers (art/<stage>.moving.tiles), so that it
// can be coloured again as it is drawn.
//
// Each room may name a program of its stage (Room::colour_program): it runs
// while he is there. Objects start others. What the colours were last set to
// stays when a program stops, until he leaves the stage. Pictures only:
// nothing here is part of the game's state.
//
// Behaviour from the decomp: dra/4A538.c (the programs), dra/5087C.c (a
// room's own, as it is entered). This is our own implementation of it.
#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "requiem/palette_anims.h"

namespace rq {

struct StageColourSet {
  static constexpr int kTilePalettes = 0x100;  // the first this many colour the room's tiles
  struct Tile { int palette = 0; std::array<uint8_t, 256> index{}; };
  std::map<int, PaletteProgram> programs;
  std::vector<int> slot;    // by picture id: -1, or its place in `tiles`
  std::vector<Tile> tiles;
};

// `tiles_path` may be missing: the programs then colour the objects alone.
bool load_stage_colours(const std::string& programs_path, const std::string& tiles_path, StageColourSet& out,
                        std::string& error);

class StageColours {
 public:
  // Another stage (null: one without programs): everything as imported again.
  void enter_stage(const StageColourSet* set);
  // Another room: the last room's program stops and this one's starts (-1: none).
  void enter_room(int program);
  // An object's program. `with_room`: it stops as he leaves the room.
  bool start(int program, bool with_room);
  // One frame. `base`: the stage's colours as imported.
  void step(const PaletteTable& base);
  // Puts the colours as they are now into `table`.
  void apply(PaletteTable& table) const;
  // A tile picture as it is coloured now, or null if it is as imported.
  const uint32_t* tile(int id) const;
  bool moves(int id) const { return set_ && id > 0 && id < int(set_->slot.size()) && set_->slot[size_t(id)] >= 0; }
  bool running() const { return fx_.running(); }
  uint32_t version() const { return version_; }  // goes up whenever a colour changes

 private:
  static constexpr int kStageGroup = 0x8000, kRoomGroup = 0x4000;
  struct Look { std::array<uint16_t, 16> colours{}; uint32_t version = 0; };
  struct Picture { uint32_t version = 0; std::array<uint32_t, 256> pixels{}; };
  const StageColourSet* set_ = nullptr;
  PaletteEffects fx_;
  uint32_t seen_ = 0, version_ = 0;
  std::map<int, Look> looks_;                 // the palettes changed so far
  mutable std::map<int, Picture> pictures_;   // by place in the set's tiles
};

}  // namespace rq
