// Loads Alucard's animation data (written by import_player.cpp).
// Kept apart from the core so builds without a file system can skip it.
// All player character sprites and animations are allowed to be imported for the
//test purpose of this project
#include <algorithm>
#include <fstream>
#include <sstream>
#include <string>

#include "requiem/game.h"

namespace rq {

bool load_player_anim_file(const std::string& path, PlayerAnimData& out, std::string& error) {
  std::ifstream f(path);
  if (!f) { error = "cannot open " + path; return false; }
  PlayerAnimData d;
  std::string line;
  int line_no = 0;
  while (std::getline(f, line)) {
    ++line_no;
    if (line.empty() || line[0] == '#') continue;
    std::istringstream in(line);
    std::string kind;
    in >> kind;
    if (kind == "anim") {
      std::string id_hex, entry;
      in >> id_hex;
      const unsigned long id = std::stoul(id_hex, nullptr, 16);
      if (id > 0xFF) { error = path + ":" + std::to_string(line_no) + ": bad animation number"; return false; }
      if (d.anims.size() <= id) d.anims.resize(id + 1);
      while (in >> entry) {
        const size_t colon = entry.find(':');
        if (colon == std::string::npos) { error = path + ":" + std::to_string(line_no) + ": bad entry"; return false; }
        d.anims[id].push_back({uint16_t(std::stoul(entry.substr(0, colon), nullptr, 16)),
                               uint16_t(std::stoul(entry.substr(colon + 1), nullptr, 16))});
      }
    } else if (kind == "wolfpart") {
      int i, x, y, w, h, raised;
      if (!(in >> i >> x >> y >> w >> h >> raised) || i < 0 || i > 4096 || w <= 0 || h <= 0) {
        error = path + ":" + std::to_string(line_no) + ": bad wolfpart";
        return false;
      }
      if (int(d.wolf_frames.size()) <= i) d.wolf_frames.resize(size_t(i) + 1);
      PlayerAnimData::Part part;
      part.box = {int16_t(x), int16_t(y), int16_t(w), int16_t(h)};
      part.raised = raised != 0;
      d.wolf_frames[size_t(i)].push_back(std::move(part));
    } else if (kind == "hitbox" || kind == "frame" || kind == "batframe") {
      int i, x, y, w, h;
      if (!(in >> i >> x >> y >> w >> h) || i < 0 || i > 4096) {
        error = path + ":" + std::to_string(line_no) + ": bad " + kind;
        return false;
      }
      auto& list = kind == "hitbox" ? d.hitboxes : (kind == "frame" ? d.frames : d.bat_frames);
      if (int(list.size()) <= i) list.resize(size_t(i) + 1, PlayerAnimData::Box{0, 0, 0, 0});
      list[size_t(i)] = {int16_t(x), int16_t(y), int16_t(w), int16_t(h)};
    } else {
      error = path + ":" + std::to_string(line_no) + ": unknown line '" + kind + "'";
      return false;
    }
  }
  out = std::move(d);
  return true;
}

namespace {

// One run of pictures: a count, then per picture u16 width, u16 height and
// that many ARGB pixels (width 0: none). `box(i)` gives the size each
// picture must have (nullptr: there's no box for it).
template <typename BoxOf>
bool read_pictures(std::ifstream& f, const std::string& path, const char* what, BoxOf box,
                   std::vector<PlayerAnimData::Picture>& out, std::string& error) {
  uint32_t count = 0;
  if (!f.read(reinterpret_cast<char*>(&count), 4) || count > 4096) {
    error = path + ": bad " + what + " count";
    return false;
  }
  out.assign(count, {});
  for (uint32_t i = 0; i < count; ++i) {
    uint16_t size[2];
    if (!f.read(reinterpret_cast<char*>(size), 4)) { error = path + ": truncated"; return false; }
    if (size[0] == 0) continue;
    const PlayerAnimData::Box* b = box(i);
    if (!b || b->w != size[0] || b->h != size[1]) {
      error = path + ": " + what + " " + std::to_string(i) + " does not match the animation data";
      return false;
    }
    auto& pic = out[i];
    pic.w = size[0];
    pic.h = size[1];
    pic.pixels.resize(size_t(pic.w) * size_t(pic.h));
    if (!f.read(reinterpret_cast<char*>(pic.pixels.data()), std::streamsize(pic.pixels.size() * 4))) {
      error = path + ": truncated";
      return false;
    }
  }
  return true;
}

}  // namespace

// Frame pictures (RQSP): Alucard's pictures by frame, then optional sections
// (a 4-letter tag and a run of pictures): "BAT " by bat frame, "WOLF" one per
// wolf part in the order the parts were listed. A picture must match its
// box's size.
bool load_player_sprite_file(const std::string& path, PlayerAnimData& d, std::string& error) {
  std::ifstream f(path, std::ios::binary);
  if (!f) { error = "cannot open " + path; return false; }
  char magic[4] = {};
  if (!f.read(magic, 4) || std::string(magic, 4) != "RQSP") {
    error = path + ": not a sprite file";
    return false;
  }
  std::vector<PlayerAnimData::Picture> pictures, bat;
  auto in = [](const std::vector<PlayerAnimData::Box>& list) {
    return [p = &list](uint32_t i) { return i < p->size() ? &(*p)[i] : nullptr; };
  };
  if (!read_pictures(f, path, "frame", in(d.frames), pictures, error)) return false;

  std::vector<PlayerAnimData::Part*> parts;  // every wolf part, in file order
  for (auto& frame : d.wolf_frames)
    for (auto& p : frame) parts.push_back(&p);
  std::vector<PlayerAnimData::Picture> wolf;
  bool have_wolf = false;
  while (f.read(magic, 4)) {
    const std::string tag(magic, 4);
    if (tag == "BAT ") {
      if (!read_pictures(f, path, "bat frame", in(d.bat_frames), bat, error)) return false;
    } else if (tag == "WOLF") {
      auto box = [&parts](uint32_t i) { return i < parts.size() ? &parts[i]->box : nullptr; };
      if (!read_pictures(f, path, "wolf part", box, wolf, error)) return false;
      have_wolf = true;
    } else {
      error = path + ": unknown section '" + tag + "'";
      return false;
    }
  }
  // His own pictures and the bat's say which palette entry each pixel is in
  // the top byte (0xF0 + the entry).
  for (auto* list : {&pictures, &bat})
    for (auto& pic : *list) {
      pic.index.reserve(pic.pixels.size());
      for (uint32_t& c : pic.pixels) {
        pic.index.push_back(c >> 24 ? uint8_t(c >> 24 & 15) : 0);
        if (c >> 24) c |= 0xFF000000u;
      }
      // Entry 15 for every pixel: a file from before that was written.
      if (std::all_of(pic.index.begin(), pic.index.end(), [](uint8_t k) { return k == 0 || k == 15; })) pic.index.clear();
    }
  d.pictures = std::move(pictures);
  d.bat_pictures = std::move(bat);
  if (have_wolf)
    for (size_t i = 0; i < parts.size() && i < wolf.size(); ++i) parts[i]->picture = std::move(wolf[i]);
  return true;
}

bool Game::load_player_anims(const std::string& path, std::string& error) {
  auto data = std::make_unique<PlayerAnimData>();
  if (!load_player_anim_file(path, *data, error)) return false;
  // Pictures are optional: without them the renderer draws a stand-in.
  const size_t dot = path.rfind('.');
  const std::string sprites = (dot == std::string::npos ? path : path.substr(0, dot)) + ".sprites";
  std::string sprite_error;
  if (!standins_ && std::ifstream(sprites).good() && !load_player_sprite_file(sprites, *data, sprite_error)) {
    data->pictures.clear();
    data->bat_pictures.clear();
    for (auto& frame : data->wolf_frames)
      for (auto& p : frame) p.picture = {};
  }
  if (data->has(Anim::LookUp) && data->anims[0].size() > 1) {
    // Chewing: his mouth open, shut, and open again for another.
    constexpr uint16_t kChews = 0x127C;
    const uint16_t open = data->anims[0][1].pose;
    data->anims.resize(size_t(Anim::Munch) + 1);
    data->anims[size_t(Anim::Munch)] = {{8, open}, {24, kChews}, {80, open}, {0xFFFF, 0}};
  }
  player_anims_ = std::move(data);
  player_.anim.data = player_anims_.get();
  return true;
}

}  // namespace rq

namespace rq {

bool Game::load_weapons(const std::string& path, std::string& error) {
  auto data = std::make_unique<WeaponData>();
  if (!load_weapon_file(path, *data, error)) return false;
  weapons_ = std::move(data);
  player_.weapons = weapons_.get();
  player_.weapon_item = status_.equipment[slot::HAND_1];
  player_.weapon_item2 = status_.equipment[slot::HAND_2];
  return true;
}

bool load_weapon_file(const std::string& path, WeaponData& out, std::string& error) {
  std::ifstream f(path, std::ios::binary);
  if (!f) { error = "cannot open " + path; return false; }
  std::stringstream ss;
  ss << f.rdbuf();
  if (!parse_weapon_text(ss.str(), out, error)) { error = path + ": " + error; return false; }
  return true;
}

}  // namespace rq
