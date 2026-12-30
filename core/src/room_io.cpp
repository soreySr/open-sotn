// File-system helpers, kept separate from the parsing code so the core can be
// built without a C++ standard library runtime (e.g. the browser build).
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>

#include "requiem/game_tables.h"
#include "requiem/game.h"
#include "requiem/json.h"
#include "requiem/room.h"
#include "requiem/scenery.h"

namespace rq {

bool load_room_file(const std::string& path, Room& out, std::string& error) {
  std::ifstream f(path, std::ios::binary);
  if (!f) { error = "cannot open " + path; return false; }
  std::stringstream ss;
  ss << f.rdbuf();
  std::string text = ss.str();
  if (!parse_room_text(text, out, error)) { error = path + ": " + error; return false; }
  return true;
}

bool load_object_sprites(const std::string& path, ObjectSprites& out, std::string& error) {
  std::ifstream f(path, std::ios::binary);
  if (!f) { error = "cannot open " + path; return false; }
  char magic[4] = {};
  uint32_t count = 0;
  if (!f.read(magic, 4) || std::string(magic, 4) != "RQOB" || !f.read(reinterpret_cast<char*>(&count), 4) ||
      count > 1024) {
    error = path + ": not an object sprite file";
    return false;
  }
  ObjectSprites s;
  s.frames.resize(count);
  for (auto& frame : s.frames) {
    uint16_t parts = 0;
    if (!f.read(reinterpret_cast<char*>(&parts), 2) || parts > 64) { error = path + ": truncated"; return false; }
    frame.resize(parts);
    for (auto& part : frame) {
      int16_t xy[2];
      uint16_t wh[2];
      if (!f.read(reinterpret_cast<char*>(xy), 4) || !f.read(reinterpret_cast<char*>(wh), 4) || wh[0] > 256 ||
          wh[1] > 256) {
        error = path + ": truncated";
        return false;
      }
      part.x = xy[0]; part.y = xy[1]; part.w = wh[0]; part.h = wh[1];
      part.pixels.resize(size_t(part.w) * part.h);
      if (!f.read(reinterpret_cast<char*>(part.pixels.data()), std::streamsize(part.pixels.size() * 4))) {
        error = path + ": truncated";
        return false;
      }
    }
  }
  out = std::move(s);
  return true;
}

bool load_scene_pages(const std::string& path, ScenePages& out, std::string& error) {
  std::ifstream f(path, std::ios::binary);
  if (!f) { error = "cannot open " + path; return false; }
  char magic[4] = {};
  uint32_t count = 0;
  if (!f.read(magic, 4) || std::string(magic, 4) != "RQPG" || !f.read(reinterpret_cast<char*>(&count), 4) ||
      count > 256) {
    error = path + ": not a texture page file";
    return false;
  }
  ScenePages s;
  s.pages.resize(count);
  for (auto& p : s.pages) {
    uint16_t page = 0, clut = 0;
    uint8_t lit = 0;
    p.pixels.resize(256 * 256);
    if (!f.read(reinterpret_cast<char*>(&page), 2) || !f.read(reinterpret_cast<char*>(&clut), 2) ||
        !f.read(reinterpret_cast<char*>(&lit), 1) ||
        !f.read(reinterpret_cast<char*>(p.pixels.data()), std::streamsize(p.pixels.size() * 4))) {
      error = path + ": truncated";
      return false;
    }
    p.page = page; p.clut = clut; p.lit = lit != 0;
  }
  out = std::move(s);
  return true;
}

bool Game::load_room(const std::string& path, std::string& error) {
  Room r;
  if (!load_room_file(path, r, error)) return false;
  set_room(r);
  return true;
}

int Game::load_world_dir(const std::string& dir, std::string& error) {
  namespace fs = std::filesystem;
  std::vector<std::string> paths;
  std::error_code ec;
  for (const auto& e : fs::directory_iterator(dir, ec))
    if (e.is_regular_file() && e.path().extension() == ".room") paths.push_back(e.path().string());
  if (ec) { error = "cannot read " + dir + ": " + ec.message(); return 0; }
  std::sort(paths.begin(), paths.end());
  std::vector<Room> rooms;
  for (const auto& p : paths) {
    Room r;
    if (!load_room_file(p, r, error)) return 0;
    const std::string stem = fs::path(p).stem().string();
    r.stage = stem.substr(0, stem.find('_'));
    r.id = stem;
    rooms.push_back(std::move(r));
  }
  if (rooms.empty()) { error = "no .room files in " + dir; return 0; }

  // Beside the rooms: <stage>.tiles (tile pictures), <stage>.lit.tiles (the
  // same during a lightning flash) and <stage>.pages; in ../objects the
  // candles (dra3.sprites) and the stage's animation set; in ../player
  // Alucard's animation data.
  const fs::path parent = fs::path(dir).parent_path();
  // The game's number tables, beside the rooms folder (importer.cpp).
  if (std::error_code tec; fs::exists(parent / "tables.json", tec)) {
    std::string terr;
    if (!load_game_tables((parent / "tables.json").string(), terr)) { error = terr; return 0; }
  }
  std::map<std::string, StageFiles> stages;
  for (const Room& r : rooms) {
    if (r.stage.empty() || stages.count(r.stage)) continue;
    StageFiles& f = stages[r.stage];
    f.tiles = (fs::path(dir) / (r.stage + ".tiles")).string();
    f.lit_tiles = (fs::path(dir) / (r.stage + ".lit.tiles")).string();
    f.hall_tiles = (fs::path(dir) / (r.stage + ".hall.tiles")).string();
    f.pages = (fs::path(dir) / (r.stage + ".pages")).string();
    f.colours = (fs::path(dir) / (r.stage + ".colours.txt")).string();
    f.moving_tiles = (fs::path(dir) / (r.stage + ".moving.tiles")).string();
    f.sprite_dir = (parent / "objects").string();
    f.sprite_prefix = r.stage + "_ovl1";
    f.data = (fs::path(dir) / (r.stage + ".stage.json")).string();
  }
  install_stage_files(rooms, stages, rooms.front().stage, (parent / "objects" / "dra3.sprites").string(),
                      (parent / "player" / "alucard.anim").string(), (parent / "sprites").string(),
                      (parent / "sprites" / "items.json").string());
  const int n = int(rooms.size());
  set_world(std::move(rooms), 0);
  return n;
}

void Game::install_stage_files(std::vector<Room>& rooms, const std::map<std::string, StageFiles>& stages_given,
                               const std::string& sprite_stage, const std::string& candle_file_given,
                               const std::string& anim_file, const std::string& sprite_sets,
                               const std::string& items_file) {
  namespace fs = std::filesystem;
  // Stand-ins only (set_standins): the stages' tables, but none of their pictures.
  std::map<std::string, StageFiles> stages = stages_given;
  const std::string candle_file = standins_ ? std::string() : candle_file_given;
  if (standins_)
    for (auto& [stage, f] : stages) {
      f.tiles.clear();
      f.lit_tiles.clear();
      f.hall_tiles.clear();
      f.pages.clear();
      f.colours.clear();
      f.moving_tiles.clear();
      f.sprite_dir.clear();
    }
  // Indexed animation sets and item data (each optional).
  {
    std::error_code ec;
    std::string e;
    if (!sprite_sets.empty() && fs::is_directory(sprite_sets, ec)) load_sprite_sets(sprite_sets, e);
    for (const std::string& more : more_sprite_dirs_)
      if (fs::is_directory(more, ec)) add_sprite_sets(more, e);
    more_sprite_dirs_.clear();
    // Stand-ins only: keep the tables that came with the sets but draw none
    // of their pictures. The sets stay loaded out of the renderer's reach
    // because the dialogue's letters keep pointing into them: each letter's
    // inked width moves the pen, which sets where lines wrap and so the
    // cutscenes' timing.
    if (standins_) glyph_bank_ = std::move(sprites_);
    if (!items_file.empty() && fs::exists(items_file, ec)) load_items(items_file, e);
  }
  stage_look_.clear();
  for (const auto& [stage, f] : stages)
    if (!f.look.empty()) stage_look_[stage] = f.look;
  // Each stage's tables, music and ways to other stages.
  for (const auto& [stage, f] : stages) {
    std::error_code ec;
    StageData links;
    links.music = f.music;
    links.teleports = f.teleports;
    links.own_map = f.own_map;
    links.joins_map = f.joins_map;
    links.map_dx = f.map_dx;
    links.map_dy = f.map_dy;
    if (f.data.empty() || !fs::exists(f.data, ec)) {
      set_stage_data(stage, std::move(links));
      continue;
    }
    std::ifstream in(f.data, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    Json j;
    std::string e;
    StageData d = links;
    if (!parse_json(ss.str(), j, e) || !j.is_object()) {
      set_stage_data(stage, std::move(d));
      continue;
    }
    if (j.has("water") && j["water"].is_array())
      for (const Json& w : j["water"].a) {
        if (!w.is_array() || w.a.size() < 8) continue;
        std::array<int, 8> v{};
        for (size_t k = 0; k < 8; ++k) v[k] = w.a[k].as_int();
        d.water.push_back(v);
      }
    if (j.has("einit") && j["einit"].is_array())
      for (const Json& v : j["einit"].a) {
        if (!v.is_array() || v.a.size() < 5) continue;
        std::array<int, 5> e{};
        for (size_t k = 0; k < 5; ++k) e[k] = v.a[k].as_int();
        d.einit.push_back(e);
      }
    if (j.has("breakables") && j["breakables"].is_array())
      for (const Json& b : j["breakables"].a) {
        if (!b.is_object()) continue;
        StageData::BreakableType t;
        if (b.has("anim") && b["anim"].is_array())
          for (const Json& a : b["anim"].a)
            if (a.is_array() && a.a.size() == 2) t.anim.push_back({a.a[0].as_int(), a.a[1].as_int()});
        if (b.has("hitbox_h")) t.hitbox_h = b["hitbox_h"].as_int();
        if (b.has("explosion")) t.explosion = b["explosion"].as_int();
        if (b.has("set")) t.set = b["set"].as_int();
        if (b.has("blend")) t.blend = b["blend"].as_int();
        if (b.has("palette")) t.palette = b["palette"].as_int();
        if (b.has("hitbox_y")) t.hitbox_y = b["hitbox_y"].as_int();
        if (b.has("remains")) t.remains = b["remains"].as_int();
        if (b.has("drop")) t.drop = b["drop"].as_int();
        if (b.has("sound")) t.sound = b["sound"].as_int();
        if (b.has("sound_placed")) t.sound_placed = b["sound_placed"].as_bool() || b["sound_placed"].as_int();
        if (b.has("smoky")) t.smoky = b["smoky"].as_bool() || b["smoky"].as_int();
        if (b.has("burst")) t.burst = b["burst"].as_int();
        if (b.has("name")) t.name = b["name"].as_string();
        if (b.has("falls")) {
          const std::string how = b["falls"].as_string();
          t.falls = how == "tall_candelabrum"    ? FallsApart::TallCandelabrum
                    : how == "short_candelabrum" ? FallsApart::ShortCandelabrum
                    : how == "brazier"           ? FallsApart::Brazier
                    : how == "tall_brazier"      ? FallsApart::TallBrazier
                                                 : FallsApart::No;
        }
        if (b.has("lamp") && b["lamp"].is_object()) {
          const Json& l = b["lamp"];
          if (l.has("anim") && l["anim"].is_array())
            for (const Json& a : l["anim"].a)
              if (a.is_array() && a.a.size() == 2) t.lamp_anim.push_back({a.a[0].as_int(), a.a[1].as_int()});
          if (l.has("set")) t.lamp_set = l["set"].as_int();
          if (l.has("blend")) t.lamp_blend = l["blend"].as_int();
          if (l.has("remains")) t.lamp_remains = l["remains"].as_int();
        }
        d.breakables.push_back(std::move(t));
      }
    if (j.has("part_layouts") && j["part_layouts"].is_object())
      for (const auto& [set, frames] : j["part_layouts"].o) {
        auto& out = d.part_layouts[0x8000 | std::atoi(set.c_str())];
        for (const Json& f : frames.a) {
          std::vector<std::array<int, 4>> parts;
          for (const Json& p : f.a)
            if (p.is_array() && p.a.size() == 4)
              parts.push_back({p.a[0].as_int(), p.a[1].as_int(), p.a[2].as_int(), p.a[3].as_int()});
          out.push_back(std::move(parts));
        }
      }
    if (j.has("prize_drops") && j["prize_drops"].is_array())
      for (const Json& v : j["prize_drops"].a) d.prize_drops.push_back(v.as_int());
    set_stage_data(stage, std::move(d));
  }
  tilesets_.clear();
  scene_pages_.clear();
  auto load_tiles = [&](const std::string& path) -> const Tileset* {
    if (path.empty()) return nullptr;
    std::ifstream f(path, std::ios::binary);
    char magic[4] = {};
    uint32_t count = 0;
    if (f && f.read(magic, 4) && std::string(magic, 4) == "RQTS" &&
        f.read(reinterpret_cast<char*>(&count), 4) && count < 65535) {
      auto ts = std::make_unique<Tileset>();
      ts->pixels.resize(size_t(count) * 256);
      if (f.read(reinterpret_cast<char*>(ts->pixels.data()), std::streamsize(ts->pixels.size() * 4))) {
        tilesets_.push_back(std::move(ts));
        return tilesets_.back().get();
      }
    }
    return nullptr;
  };
  // The first hallway's palette states (RQHT: u32 states, u32 count, then
  // per picture a u32 id and its pixels in every state; RQHG: the same with
  // the picture's group, a u32, after its id).
  auto load_shade = [&](const std::string& path, int max_id) -> const ShadeTiles* {
    std::ifstream f(path, std::ios::binary);
    char magic[4];
    uint32_t states = 0, count = 0;
    if (!f || !f.read(magic, 4)) return nullptr;
    const bool grouped = std::string(magic, 4) == "RQHG";
    if ((!grouped && std::string(magic, 4) != "RQHT") || !f.read(reinterpret_cast<char*>(&states), 4) ||
        !f.read(reinterpret_cast<char*>(&count), 4) || states == 0 || states > 64 || count > uint32_t(max_id))
      return nullptr;
    auto st = std::make_unique<ShadeTiles>();
    st->states = int(states);
    st->slot.assign(size_t(max_id) + 1, -1);
    st->pixels.resize(size_t(count) * states * 256);
    for (uint32_t i = 0; i < count; ++i) {
      uint32_t id = 0;
      if (!f.read(reinterpret_cast<char*>(&id), 4) || id == 0 || id > uint32_t(max_id)) return nullptr;
      st->slot[id] = int(i);
      if (grouped) {
        uint32_t group = 0;
        if (!f.read(reinterpret_cast<char*>(&group), 4) || group >= ShadeTiles::GROUPS) return nullptr;
        st->group.push_back(int(group));
      }
      if (!f.read(reinterpret_cast<char*>(st->pixels.data() + size_t(i) * states * 256), std::streamsize(states * 256 * 4)))
        return nullptr;
    }
    shade_tiles_.push_back(std::move(st));
    return shade_tiles_.back().get();
  };
  struct Art {
    const Tileset* tiles = nullptr;
    const Tileset* lit = nullptr;
    const ShadeTiles* hall = nullptr;
    const ScenePages* pages = nullptr;
  };
  std::map<std::string, Art> art;
  stage_colour_sets_.clear();
  stage_colours_ = StageColours{};
  colours_stage_.clear();
  for (const auto& [stage, f] : stages) {
    std::string colour_error;  // optional: without them the scenery's colours stand still
    if (std::error_code cec; !f.colours.empty() && fs::exists(f.colours, cec))
      load_stage_colours(f.colours, f.moving_tiles, stage_colour_sets_[stage], colour_error);
    Art& a = art[stage];
    a.tiles = load_tiles(f.tiles);
    a.lit = a.tiles ? load_tiles(f.lit_tiles) : nullptr;
    if (a.lit && a.lit->count() != a.tiles->count()) a.lit = nullptr;
    if (a.tiles && !f.hall_tiles.empty()) a.hall = load_shade(f.hall_tiles, a.tiles->count());
    std::error_code ec;
    std::string page_error;
    auto sp = std::make_unique<ScenePages>();
    if (a.tiles && !f.pages.empty() && fs::exists(f.pages, ec) && load_scene_pages(f.pages, *sp, page_error)) {
      a.pages = sp.get();
      scene_pages_.push_back(std::move(sp));
    }
  }
  for (Room& r : rooms) {
    const auto it = art.find(r.art_stage.empty() ? r.stage : r.art_stage);
    if (it == art.end()) continue;
    r.tiles = it->second.tiles;
    r.lit_tiles = it->second.lit;
    r.hall_tiles = it->second.hall;
    r.pages = it->second.pages;
  }
  // Pictures for scenery objects (candles).
  {
    std::error_code ec;
    std::string sprite_error;
    auto s = std::make_unique<ObjectSprites>();
    if (!candle_file.empty() && fs::exists(candle_file, ec) && load_object_sprites(candle_file, *s, sprite_error))
      candle_sprites_ = std::move(s);
    // Beside them, the shared sets the room foregrounds draw from.
    shared_sets_.clear();
    if (!candle_file.empty())
      for (const int n : {6, 12}) {
        const fs::path f = fs::path(candle_file).parent_path() / ("dra" + std::to_string(n) + ".sprites");
        ObjectSprites set;
        std::string e;
        if (fs::exists(f, ec) && load_object_sprites(f.string(), set, e)) shared_sets_[n] = std::move(set);
      }
  }
  // Each stage's own animation set, for background blocks and the like:
  // <prefix>.sprites and its variants <prefix>[_pXX][_tN].sprites (see
  // scenery.h). The start room's stage's is also the fallback.
  stage_sprites_.reset();
  stage_sprite_sets_.clear();
  for (const auto& [stage, files] : stages) {
    if (files.sprite_dir.empty()) continue;
    auto set = std::make_unique<StageSprites>();
    std::error_code ec;
    if (fs::is_directory(files.sprite_dir, ec)) {
      std::vector<fs::path> found;
      for (const auto& entry : fs::directory_iterator(files.sprite_dir, ec)) found.push_back(entry.path());
      std::sort(found.begin(), found.end());
      for (const fs::path& file : found) {
        int palette = 0, shift = 0;
        if (!parse_stage_sprite_name(file.filename().string(), files.sprite_prefix, palette, shift)) continue;
        StageSprites::Set one;
        one.palette = palette;
        one.shift = shift;
        std::string sprite_error;
        if (load_object_sprites(file.string(), one.sprites, sprite_error)) set->sets.push_back(std::move(one));
      }
    }
    if (set->sets.empty()) continue;
    if (stage == sprite_stage) stage_sprites_ = std::make_unique<StageSprites>(*set);
    stage_sprite_sets_[stage] = std::move(set);
  }

  // Alucard's animation data, if the importer wrote it; without it the
  // built-in timing is used.
  if (!player_anims_ && !anim_file.empty()) {
    std::error_code ec;
    std::string anim_error;
    if (fs::exists(anim_file, ec)) load_player_anims(anim_file, anim_error);
  }
  // Weapon data, beside the animation data.
  if (!weapons_ && !anim_file.empty()) {
    std::error_code ec;
    std::string weapon_error;
    const fs::path weapon_file = fs::path(anim_file).parent_path() / "weapons.txt";
    if (fs::exists(weapon_file, ec)) load_weapons(weapon_file.string(), weapon_error);
  }
}

}  // namespace rq
