#pragma once
// Palette effects: small colour programs that rewrite parts of the palette
// table while the game runs (the original's palette operations; decomp:
// dra/4A538.c and the program list in dra/d_37d8.c). The importer reads
// the programs from your disc into objects/palette_anims.txt; nothing here
// changes gameplay, only the colours sprites are drawn with.
//
// A program is started by a code: its number in the low byte, and in the
// high byte the groups it belongs to (bit 0x8000 group 1, 0x4000 group 2,
// ... 0x100 group 8), so a group can be stopped at once. Kinds:
// - copy (1): writes its colours once and ends.
// - fade (2): every FREQ frames moves each colour one step (per 5-bit
//   channel) toward the target; after 32 steps the next target, and it ends
//   after the last.
// - cycle (3): shows each frame for FREQ frames in turn, round and round.
// - glow (4): steps toward each target every FREQ frames; once there, the
//   next, round and round.
// - bulk (5): writes several runs of colours once and ends.
// - hold (16): runs, does nothing.
#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "requiem/sprites.h"

namespace rq {

struct PaletteProgram {
  int kind = 0;
  int freq = 0;
  int groups = 0;  // groups it belongs to by itself (the kind's high byte), whatever starts it
  struct Frame {
    int offset = 0;                 // the first colour: palette * 16 + colour
    std::vector<uint16_t> colours;
  };
  std::vector<Frame> frames;
};

bool load_palette_programs(const std::string& path, std::map<int, PaletteProgram>& out, std::string& error);

class PaletteEffects {
 public:
  static constexpr int kSlots = 32;
  enum Kind : int { COPY = 1, FADE = 2, CYCLE = 3, GLOW = 4, BULK = 5, HOLD = 16 };

  void set_programs(const std::map<int, PaletteProgram>* programs) { programs_ = programs; }
  // Starts a program; false when it doesn't exist or every slot is busy.
  bool start(int code);
  // The same for a stage's own program (stage_colours.h), by number and groups.
  bool start_program(int id, int groups);
  // Stops every program in group `group` (1-8), or all of them (0).
  void stop(int group);
  // One frame; colours not yet touched are read from `base`.
  void step(const PaletteTable& base);
  // Writes every colour the programs have set into `table`.
  void apply(PaletteTable& table) const;
  // Sets one colour (palette * 16 + colour) by hand.
  void set(int at, uint16_t colour) { colours_[at] = colour; ++writes_; }
  // Forgets the colours set so far (a new colour table was loaded).
  void forget_colours() { colours_.clear(); }
  bool running() const;
  const std::map<int, uint16_t>& colours() const { return colours_; }
  uint32_t writes() const { return writes_; }  // goes up whenever colours are set
  // Keeps only the colours that differ from `base`, for a base that never changes.
  void keep_only_changes() { only_changes_ = true; }

 private:
  struct Slot {
    const PaletteProgram* prog = nullptr;
    uint16_t groups = 0;
    size_t frame = 0;
    int wait = 0;
    int steps_left = 0;
  };
  uint16_t colour(const PaletteTable& base, int at) const;
  void write(const PaletteTable& base, const PaletteProgram::Frame& f);
  bool approach(const PaletteTable& base, const PaletteProgram::Frame& f);

  const std::map<int, PaletteProgram>* programs_ = nullptr;
  std::array<Slot, kSlots> slots_{};
  std::map<int, uint16_t> colours_;  // palette * 16 + colour -> colour
  uint32_t writes_ = 0;
  bool only_changes_ = false;
};

}  // namespace rq
