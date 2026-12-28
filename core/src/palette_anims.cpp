// Palette effects; see palette_anims.h.
#include "requiem/palette_anims.h"

#include <fstream>
#include <sstream>

namespace rq {

bool load_palette_programs(const std::string& path, std::map<int, PaletteProgram>& out, std::string& error) {
  std::ifstream f(path);
  if (!f) { error = "cannot open " + path; return false; }
  std::map<int, PaletteProgram> progs;
  PaletteProgram* cur = nullptr;
  std::string line;
  while (std::getline(f, line)) {
    if (line.empty() || line[0] == '#') continue;
    std::istringstream in(line);
    std::string key;
    in >> key;
    if (key == "anim") {
      int id = -1;
      PaletteProgram p;
      if (!(in >> id >> p.kind >> p.freq) || id < 0) { error = path + ": bad anim line"; return false; }
      p.groups = p.kind & 0xFF00;
      p.kind &= 0xFF;
      cur = &(progs[id] = std::move(p));
    } else if (key == "set" && cur) {
      PaletteProgram::Frame fr;
      unsigned v = 0;
      if (!(in >> std::hex >> v)) { error = path + ": bad set line"; return false; }
      fr.offset = int(v);
      while (in >> std::hex >> v) fr.colours.push_back(uint16_t(v));
      cur->frames.push_back(std::move(fr));
    } else {
      error = path + ": unexpected '" + key + "'";
      return false;
    }
  }
  for (auto it = progs.begin(); it != progs.end();)
    it = it->second.frames.empty() ? progs.erase(it) : std::next(it);
  out = std::move(progs);
  return true;
}

bool PaletteEffects::start(int code) {
  if (code & 0x8000) return false;  // a stage's own (stage_colours.h)
  return start_program(code & 0xFF, code & 0xFF00);
}

bool PaletteEffects::start_program(int id, int groups) {
  if (!programs_) return false;
  const auto it = programs_->find(id);
  if (it == programs_->end()) return false;
  for (Slot& s : slots_) {
    if (s.prog) continue;
    s = Slot{};
    s.prog = &it->second;
    s.groups = uint16_t(groups | it->second.groups);
    s.steps_left = 0x1F;
    return true;
  }
  return false;
}

void PaletteEffects::stop(int group) {
  const uint16_t bit = group > 0 ? uint16_t(0x8000 >> (group - 1)) : 0;
  for (Slot& s : slots_)
    if (!bit || (s.groups & bit)) s = Slot{};
}

bool PaletteEffects::running() const {
  for (const Slot& s : slots_)
    if (s.prog) return true;
  return false;
}

uint16_t PaletteEffects::colour(const PaletteTable& base, int at) const {
  if (const auto it = colours_.find(at); it != colours_.end()) return it->second;
  const auto* p = base.find(at >> 4);
  return p ? (*p)[size_t(at & 15)] : 0;
}

void PaletteEffects::write(const PaletteTable& base, const PaletteProgram::Frame& f) {
  ++writes_;
  for (size_t i = 0; i < f.colours.size(); ++i) {
    const int at = f.offset + int(i);
    if (!only_changes_ || colour(base, at) != f.colours[i]) colours_[at] = f.colours[i];
  }
}

// Moves each colour one step per channel toward the frame's; true if any
// changed. The current colour's blend bit is kept.
bool PaletteEffects::approach(const PaletteTable& base, const PaletteProgram::Frame& f) {
  bool moved = false;
  ++writes_;
  for (size_t i = 0; i < f.colours.size(); ++i) {
    const int at = f.offset + int(i);
    const uint16_t now = colour(base, at), goal = f.colours[i];
    uint16_t next = now & 0x8000;
    for (int shift = 0; shift <= 10; shift += 5) {
      int ch = (now >> shift) & 31;
      const int want = (goal >> shift) & 31;
      ch += (want > ch) - (want < ch);
      next = uint16_t(next | ch << shift);
    }
    moved |= next != now;
    colours_[at] = next;
  }
  return moved;
}

void PaletteEffects::step(const PaletteTable& base) {
  for (Slot& s : slots_) {
    if (!s.prog) continue;
    if (s.wait > 0) { --s.wait; continue; }
    const PaletteProgram& p = *s.prog;
    const size_t n = p.frames.size();
    const int rest = p.freq > 0 ? p.freq - 1 : 0;
    switch (p.kind) {
      case COPY:
        write(base, p.frames.front());
        s.prog = nullptr;
        break;
      case BULK:
        for (const auto& f : p.frames) write(base, f);
        s.prog = nullptr;
        break;
      case CYCLE:
        write(base, p.frames[s.frame]);
        s.frame = (s.frame + 1) % n;
        s.wait = rest;
        break;
      case FADE:
        approach(base, p.frames[s.frame]);
        if (s.steps_left > 0) {
          --s.steps_left;
          s.wait = rest;
        } else if (++s.frame < n) {
          s.steps_left = 0x1F;
        } else {
          s.prog = nullptr;
        }
        break;
      case GLOW:
        s.wait = rest;
        if (!approach(base, p.frames[s.frame])) s.frame = (s.frame + 1) % n;
        break;
      default:  // HOLD and anything unknown: keeps its slot
        break;
    }
  }
}

void PaletteEffects::apply(PaletteTable& table) const {
  for (const auto& [at, c] : colours_) table.palettes[at >> 4][size_t(at & 15)] = c;
}

}  // namespace rq
