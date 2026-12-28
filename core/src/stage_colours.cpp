// A stage's own colour programs; see stage_colours.h.
#include "requiem/stage_colours.h"

#include <fstream>

#include "requiem/import_gfx.h"

namespace rq {

bool load_stage_colours(const std::string& programs_path, const std::string& tiles_path, StageColourSet& out,
                        std::string& error) {
  StageColourSet s;
  if (!load_palette_programs(programs_path, s.programs, error)) return false;
  // RQMT: a u32 count, then per picture its id and palette (u16 each) and its
  // 256 colour numbers, two to a byte.
  if (std::ifstream f(tiles_path, std::ios::binary); !tiles_path.empty() && f) {
    char magic[4] = {};
    uint8_t n[4] = {};
    f.read(magic, 4);
    f.read(reinterpret_cast<char*>(n), 4);
    const uint32_t count = uint32_t(n[0]) | uint32_t(n[1]) << 8 | uint32_t(n[2]) << 16 | uint32_t(n[3]) << 24;
    if (!f || std::string(magic, 4) != "RQMT" || count > 0xFFFF) { error = tiles_path + ": not moving tiles"; return false; }
    for (uint32_t i = 0; i < count; ++i) {
      std::array<uint8_t, 132> b{};
      if (!f.read(reinterpret_cast<char*>(b.data()), std::streamsize(b.size()))) { error = tiles_path + ": truncated"; return false; }
      const size_t id = size_t(b[0]) | size_t(b[1]) << 8;
      StageColourSet::Tile t;
      t.palette = b[2] | b[3] << 8;
      for (size_t k = 0; k < 256; ++k) t.index[k] = uint8_t(k & 1 ? b[4 + k / 2] >> 4 : b[4 + k / 2] & 15);
      if (s.slot.size() <= id) s.slot.resize(id + 1, -1);
      s.slot[id] = int(s.tiles.size());
      s.tiles.push_back(t);
    }
  }
  out = std::move(s);
  return true;
}

void StageColours::enter_stage(const StageColourSet* set) {
  const uint32_t version = version_;
  *this = StageColours{};
  version_ = version + 1;
  set_ = set;
  fx_.set_programs(set ? &set->programs : nullptr);
  fx_.keep_only_changes();
}

void StageColours::enter_room(int program) {
  fx_.stop(2);
  if (program >= 0) start(program, true);
}

bool StageColours::start(int program, bool with_room) {
  return set_ && fx_.start_program(program, kStageGroup | (with_room ? kRoomGroup : 0));
}

void StageColours::step(const PaletteTable& base) {
  if (!set_) return;
  fx_.step(base);
  if (fx_.writes() == seen_) return;
  seen_ = fx_.writes();
  for (const auto& [at, c] : fx_.colours()) {
    auto [it, fresh] = looks_.try_emplace(at >> 4);
    Look& look = it->second;
    if (fresh)
      if (const auto* p = base.find(at >> 4)) look.colours = *p;
    uint16_t& now = look.colours[size_t(at & 15)];
    if (now == c && !fresh) continue;
    now = c;
    look.version = ++version_;
  }
}

void StageColours::apply(PaletteTable& table) const {
  for (const auto& [n, look] : looks_) table.palettes[n] = look.colours;
}

const uint32_t* StageColours::tile(int id) const {
  if (!moves(id)) return nullptr;
  const int at = set_->slot[size_t(id)];
  const StageColourSet::Tile& t = set_->tiles[size_t(at)];
  const auto look = looks_.find(t.palette);
  if (look == looks_.end()) return nullptr;
  Picture& p = pictures_[at];
  if (p.version != look->second.version) {
    p.version = look->second.version;
    for (size_t k = 0; k < 256; ++k) p.pixels[k] = console_argb(look->second.colours[t.index[k]]);
  }
  return p.pixels.data();
}

}  // namespace rq
