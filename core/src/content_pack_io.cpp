// Loading content packs from folders (the file-system half of
// content_pack.cpp; see docs/CONTENT_PACKS.md).
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>

#include "requiem/content_pack.h"
#include "requiem/game_tables.h"
#include "requiem/game.h"

namespace rq {
namespace {
namespace fs = std::filesystem;

// Makes `r` look like `like`, a room of any stage and of the same size: its
// tiles, what they are to stand on, and the tiles its objects change. What the
// room is and what stands in it stay its own.
bool take_looks(Room& r, const Room& like) {
  if (r.width != like.width || r.height != like.height || &r == &like) return false;
  r.codes = like.codes;
  r.fg = like.fg;
  r.bg = like.bg;
  r.bg_width = like.bg_width;
  r.bg_height = like.bg_height;
  r.bg_scroll_mode = like.bg_scroll_mode;
  r.fg_flags = like.fg_flags;
  r.bg_flags = like.bg_flags;
  r.fg_z = like.fg_z;
  r.bg_z = like.bg_z;
  r.swaps = like.swaps;
  r.backdrop = like.backdrop;
  r.art_stage = like.art_stage.empty() ? like.stage : like.art_stage;
  return true;
}

bool read_json_file(const fs::path& path, Json& out, std::string& error) {
  std::ifstream f(path, std::ios::binary);
  if (!f) { error = "cannot open " + path.string(); return false; }
  std::stringstream ss;
  ss << f.rdbuf();
  if (!parse_json(ss.str(), out, error)) { error = path.string() + ": " + error; return false; }
  return true;
}

// A file named in a pack: a relative path that stays inside the pack.
bool pack_path(const PackInfo& p, const Json& v, const char* what, std::string& out, std::string& error) {
  if (!v.is_string() || v.s.empty()) { error = p.id + ": \"" + what + "\" must be a file name"; return false; }
  const fs::path rel = fs::path(v.s).lexically_normal();
  if (rel.is_absolute() || rel.has_root_name() || (!rel.empty() && *rel.begin() == ".."))
    { error = p.id + ": \"" + what + "\" must be a path inside the pack"; return false; }
  out = (fs::path(p.dir) / rel).string();
  return true;
}

}  // namespace

int Game::load_packs(const std::vector<std::string>& dirs, std::string& error) {
  std::vector<PackInfo> packs;
  for (size_t layer = 0; layer < dirs.size(); ++layer) {
    const std::string& dir = dirs[layer];
    std::error_code ec;
    if (!fs::is_directory(dir, ec)) continue;
    std::vector<fs::path> found;
    for (const auto& e : fs::directory_iterator(dir, ec))
      if (e.is_directory() && fs::exists(e.path() / "pack.json")) found.push_back(e.path());
    std::sort(found.begin(), found.end());
    for (const fs::path& d : found) {
      Json j;
      PackInfo p;
      if (!read_json_file(d / "pack.json", j, error)) return 0;
      if (!pack_info_from_json(j, p, error)) { error = (d / "pack.json").string() + ": " + error; return 0; }
      p.dir = d.string();
      p.layer = int(layer);
      packs.push_back(std::move(p));
    }
  }
  if (packs.empty()) { error = "no packs (folders with a pack.json) found"; return 0; }
  if (!order_packs(packs, error)) return 0;

  std::vector<Room> rooms;
  EnemyDefs defs = builtin_enemy_defs();
  std::map<std::string, StageFiles> stages;
  std::string candle_file, anim_file, start, sprite_sets, items_file, map_file;
  std::string coffin_file;  // the save rooms' coffin (import_extras.cpp)
  std::string palette_fx_file;  // the shared palette effects (import_extras.cpp)
  std::string book_file, book_pictures_file;  // the librarian's enemy list (enemy_book.h)
  std::vector<std::string> more_sprite_sets;
  std::map<int, ItemDb::Relic> relics;  // by number
  bool trapdoor_open = false, trapdoor_for_bat = false;
  PackMedia media;
  std::vector<std::string> names;
  auto find = [&](const std::string& id) {
    for (size_t i = 0; i < rooms.size(); ++i) if (rooms[i].id == id) return int(i);
    return -1;
  };
  for (const PackInfo& p : packs) {
    const Json& j = p.json;
    names.push_back(p.id);
    // Stage files: each one named replaces what earlier packs set.
    if (j.has("stages")) {
      if (!j["stages"].is_object()) { error = p.id + ": \"stages\" must be an object"; return 0; }
      for (const auto& [stage, s] : j["stages"].o) {
        if (!valid_content_id(stage) || !s.is_object()) { error = p.id + ": bad stage '" + stage + "'"; return 0; }
        StageFiles& f = stages[stage];
        if (s.has("tiles") && !pack_path(p, s["tiles"], "tiles", f.tiles, error)) return 0;
        if (s.has("lit_tiles") && !pack_path(p, s["lit_tiles"], "lit_tiles", f.lit_tiles, error)) return 0;
        if (s.has("hall_tiles") && !pack_path(p, s["hall_tiles"], "hall_tiles", f.hall_tiles, error)) return 0;
        if (s.has("pages") && !pack_path(p, s["pages"], "pages", f.pages, error)) return 0;
        if (s.has("colours") && !pack_path(p, s["colours"], "colours", f.colours, error)) return 0;
        if (s.has("moving_tiles") && !pack_path(p, s["moving_tiles"], "moving_tiles", f.moving_tiles, error)) return 0;
        if (s.has("data") && !pack_path(p, s["data"], "data", f.data, error)) return 0;
        if (s.has("music")) f.music = s["music"].as_int();
        if (s.has("own_map")) f.own_map = s["own_map"].as_bool();
        if (s.has("map_shift")) {
          const Json& by = s["map_shift"];
          if (!by.is_array() || by.a.size() != 2 || std::abs(by.a[0].as_int()) > 64 || std::abs(by.a[1].as_int()) > 64) {
            error = p.id + ": stage '" + stage + "': \"map_shift\" must be [x, y], up to 64 squares each";
            return 0;
          }
          f.joins_map = f.own_map = true;
          f.map_dx = by.a[0].as_int();
          f.map_dy = by.a[1].as_int();
        }
        if (s.has("sprites_like")) {
          f.look = s["sprites_like"].as_string();
          if (!valid_content_id(f.look)) { error = p.id + ": stage '" + stage + "': bad \"sprites_like\""; return 0; }
        }
        // "teleports" replaces the stage's ways out; "add_teleports" adds to
        // them (a new stage's way in from an old one).
        for (const char* field : {"teleports", "add_teleports"}) {
          if (!s.has(field)) continue;
          if (!s[field].is_array()) { error = p.id + ": stage '" + stage + "': \"" + field + "\" must be a list"; return 0; }
          if (std::string(field) == "teleports") f.teleports.clear();
          for (const Json& t : s[field].a) {
            StageTeleport tp;
            if (!t.is_object() || !t.has("squares") || !t["squares"].is_array() || t["squares"].a.size() != 4 ||
                !t.has("room") || !valid_content_id(t["room"].as_string())) {
              error = p.id + ": stage '" + stage + "': a teleport needs \"squares\" [l, t, r, b] and a \"room\"";
              return 0;
            }
            tp.left = t["squares"].a[0].as_int();
            tp.top = t["squares"].a[1].as_int();
            tp.right = t["squares"].a[2].as_int();
            tp.bottom = t["squares"].a[3].as_int();
            tp.room = t["room"].as_string();
            tp.x = t.has("x") ? t["x"].as_int() : 0;
            tp.y = t.has("y") ? t["y"].as_int() : 0;
            tp.boss = t.has("boss") && t["boss"].as_bool();
            tp.until = t.has("until") ? t["until"].as_int() : -1;
            f.teleports.push_back(std::move(tp));
          }
        }
        if (s.has("sprites")) {
          std::string base;
          if (!pack_path(p, s["sprites"], "sprites", base, error)) return 0;
          f.sprite_dir = fs::path(base).parent_path().string();
          f.sprite_prefix = fs::path(base).filename().string();
        }
      }
    }
    if (j.has("candle_sprites") && !pack_path(p, j["candle_sprites"], "candle_sprites", candle_file, error)) return 0;
    if (j.has("player_anims") && !pack_path(p, j["player_anims"], "player_anims", anim_file, error)) return 0;
    // Animation sets: the first pack's are the bank; later packs' are laid
    // over it (a set or palette of the same name replaces the earlier one).
    if (j.has("sprite_sets")) {
      std::string dir;
      if (!pack_path(p, j["sprite_sets"], "sprite_sets", dir, error)) return 0;
      if (sprite_sets.empty()) sprite_sets = dir;
      else more_sprite_sets.push_back(dir);
    }
    // Relics of a pack's own (or another name for one of the game's): what the
    // disc's list doesn't have.
    if (j.has("relics")) {
      if (!j["relics"].is_array()) { error = p.id + ": \"relics\" must be a list"; return 0; }
      for (const Json& r : j["relics"].a) {
        const int n = r.is_object() ? r["number"].as_int(-1) : -1;
        if (n < 0 || n >= 32 || !r["name"].is_string() || r["name"].s.empty() || (r.has("sprites") && !valid_content_id(r["sprites"].as_string()))) {
          error = p.id + ": each relic needs a \"number\" (0 to 31) and a \"name\"";
          return 0;
        }
        relics[n] = {r["name"].as_string(), r["description"].as_string(), r["frame"].as_int(1), r["palette"].as_int(0), r["sprites"].as_string()};
      }
    }
    if (j.has("items") && !pack_path(p, j["items"], "items", items_file, error)) return 0;
    if (j.has("castle_map") && !pack_path(p, j["castle_map"], "castle_map", map_file, error)) return 0;
    if (j.has("save_coffin") && !pack_path(p, j["save_coffin"], "save_coffin", coffin_file, error)) return 0;
    if (j.has("palette_anims") && !pack_path(p, j["palette_anims"], "palette_anims", palette_fx_file, error)) return 0;
    if (j.has("enemy_book") && !pack_path(p, j["enemy_book"], "enemy_book", book_file, error)) return 0;
    if (j.has("enemy_pictures") && !pack_path(p, j["enemy_pictures"], "enemy_pictures", book_pictures_file, error)) return 0;
    if (j.has("sounds") && !pack_path(p, j["sounds"], "sounds", media.sounds, error)) return 0;
    if (j.has("music")) {  // laid over the earlier packs' songs, entry by entry
      std::string dir;
      if (!pack_path(p, j["music"], "music", dir, error)) return 0;
      media.music.push_back(dir);
    }
    if (j.has("effects")) {  // sounds of its own; one that can't be read is left out
      if (!j["effects"].is_array()) { error = p.id + ": \"effects\" must be a list"; return 0; }
      for (const Json& e : j["effects"].a) {
        OwnSound s;
        s.id = e.is_object() ? e["id"].as_int(-1) : -1;
        s.volume = e.is_object() ? e["volume"].as_int(127) : 0;
        if (s.id < 0x1000 || s.id > 0x7FFF || s.volume < 0 || s.volume > 127) {
          error = p.id + ": each of \"effects\" needs an \"id\" (4096 to 32767) and a \"file\", and may have a \"volume\" (0 to 127)";
          return 0;
        }
        if (!pack_path(p, e["file"], "file", s.file, error)) return 0;
        media.effects.push_back(std::move(s));
      }
    }
    if (j.has("menu") && !pack_path(p, j["menu"], "menu", media.menu, error)) return 0;
    // The game's number tables (importer.cpp): each one named
    // replaces what earlier packs set.
    if (j.has("tables")) {
      std::string file;
      if (!pack_path(p, j["tables"], "tables", file, error) || !load_game_tables(file, error)) return 0;
    }
    // Enemy definitions: name -> behaviour and stats; later packs add to them
    // or change fields of earlier ones.
    if (j.has("enemy_defs")) {
      std::string file;
      Json ej;
      if (!pack_path(p, j["enemy_defs"], "enemy_defs", file, error) || !read_json_file(file, ej, error)) return 0;
      if (!add_enemy_defs(ej, defs, error)) { error = file + ": " + error; return 0; }
    }
    if (j.has("trapdoor_open")) {
      const Json& t = j["trapdoor_open"];
      if (t.is_string() && t.as_string() != "soul_of_bat") { error = p.id + ": \"trapdoor_open\" must be true, false or \"soul_of_bat\""; return 0; }
      trapdoor_for_bat = t.is_string();
      trapdoor_open = !trapdoor_for_bat && t.as_bool();
    }
    if (j.has("start")) {
      start = j["start"].as_string();
      if (!valid_content_id(start)) { error = p.id + ": \"start\" must be a room id"; return 0; }
    }
    // Rooms earlier packs added that this one takes out.
    if (j.has("remove")) {
      if (!j["remove"].is_array()) { error = p.id + ": \"remove\" must be a list of room ids"; return 0; }
      for (const Json& id : j["remove"].a) {
        const int k = find(id.as_string());
        if (k >= 0) rooms.erase(rooms.begin() + k);
      }
    }
    // Its own rooms: every *.json in its rooms folder, by file name.
    Json rooms_name;
    rooms_name.type = Json::Type::String;
    rooms_name.s = "rooms";
    std::string rooms_dir;
    if (!pack_path(p, j.has("rooms") ? j["rooms"] : rooms_name, "rooms", rooms_dir, error)) return 0;
    std::error_code ec;
    std::vector<fs::path> files;
    if (fs::is_directory(rooms_dir, ec))
      for (const auto& e : fs::directory_iterator(rooms_dir, ec))
        if (e.is_regular_file() && e.path().extension() == ".json") files.push_back(e.path());
    std::sort(files.begin(), files.end());
    for (const fs::path& file : files) {
      Json rj;
      Room r;
      if (!read_json_file(file, rj, error)) return 0;
      if (!room_from_json(rj, r, error)) { error = file.string() + ": " + error; return 0; }
      const int k = find(r.id);
      if (k >= 0) rooms[size_t(k)] = std::move(r);  // replaces the earlier pack's room
      else rooms.push_back(std::move(r));
    }
    // Changes to rooms already loaded (an opening cut in an old room's wall):
    // a box of tiles given one collision code and picture. A room that isn't
    // loaded is passed over, so the pack still loads without it.
    if (j.has("room_edits")) {
      if (!j["room_edits"].is_array()) { error = p.id + ": \"room_edits\" must be a list"; return 0; }
      auto number = [](const Json& v) {
        return v.is_string() ? int(std::strtol(v.s.c_str(), nullptr, 0)) : v.as_int();
      };
      for (const Json& e : j["room_edits"].a) {
        const bool tiles = e.has("x") && e.has("y");
        if (!e.is_object() || !e.has("room") || !(tiles || e.has("add_objects") || e.has("objects_from") || e.has("look_from"))) {
          error = p.id + ": a room edit needs \"room\" and either \"x\" and \"y\", \"add_objects\", \"objects_from\" or \"look_from\"";
          return 0;
        }
        const int k = find(e["room"].as_string());
        if (k < 0) continue;
        Room& r = rooms[size_t(k)];
        if (e.has("look_from")) {  // another room's tiles instead of its own, with their pictures
          if (!valid_content_id(e["look_from"].as_string())) { error = p.id + ": \"look_from\" must be a room id"; return 0; }
          if (const int from = find(e["look_from"].as_string()); from >= 0) take_looks(r, rooms[size_t(from)]);
        }
        if (e.has("objects_from")) {  // another room's objects instead of its own
          if (!valid_content_id(e["objects_from"].as_string())) { error = p.id + ": \"objects_from\" must be a room id"; return 0; }
          if (const int from = find(e["objects_from"].as_string()); from >= 0) r.objects = std::vector<Room::Object>(rooms[size_t(from)].objects);
        }
        if (e.has("add_objects")) {  // after the room's own, so their numbers don't move
          if (!e["add_objects"].is_array()) { error = p.id + ": \"add_objects\" must be a list"; return 0; }
          for (const Json& o : e["add_objects"].a) {
            if (!o.is_object() || !valid_content_id(o["name"].as_string()) || !o["x"].is_number() || !o["y"].is_number()) {
              error = p.id + ": each object needs \"name\", \"x\" and \"y\"";
              return 0;
            }
            r.objects.push_back({o["name"].as_string(), o["x"].as_int(), o["y"].as_int(), o["params"].as_int(0)});
          }
        }
        if (!tiles) continue;
        const int x0 = e["x"].as_int(), y0 = e["y"].as_int();
        const int w = e.has("w") ? e["w"].as_int() : 1, h = e.has("h") ? e["h"].as_int() : 1;
        const int code = e.has("code") ? number(e["code"]) : 0, picture = e.has("picture") ? number(e["picture"]) : 0;
        // "pictures": one string a row, four hex digits a tile, instead of one picture throughout.
        // "bg_pictures": the same for the background, where it is laid out as the room is.
        const auto picture_at = [&](const char* rows, int x, int y, int without) {
          if (!e.has(rows) || size_t(y) >= e[rows].a.size()) return without;
          const std::string row = e[rows].a[size_t(y)].as_string();
          return size_t(x) * 4 + 4 <= row.size() ? int(std::strtol(row.substr(size_t(x) * 4, 4).c_str(), nullptr, 16)) : without;
        };
        const bool bg_too = e.has("bg_pictures") && r.bg_width == r.width && r.bg_height == r.height;
        for (int y = std::max(y0, 0); y < std::min(y0 + h, r.height); ++y)
          for (int x = std::max(x0, 0); x < std::min(x0 + w, r.width); ++x) {
            const size_t i = size_t(y) * size_t(r.width) + size_t(x);
            if (i < r.codes.size()) r.codes[i] = uint8_t(code);
            if (i < r.fg.size()) r.fg[i] = uint16_t(picture_at("pictures", x - x0, y - y0, picture));
            if (bg_too && i < r.bg.size()) r.bg[i] = uint16_t(picture_at("bg_pictures", x - x0, y - y0, r.bg[i]));
          }
      }
    }
  }
  if (rooms.empty()) { error = "the packs hold no rooms"; return 0; }
  int start_index = start.empty() ? 0 : find(start);
  if (start_index < 0) { error = "start room '" + start + "' is not in any pack"; return 0; }
  more_sprite_dirs_ = more_sprite_sets;
  install_stage_files(rooms, stages, rooms[size_t(start_index)].stage, candle_file, anim_file, sprite_sets,
                      items_file);
  for (auto& [n, relic] : relics) {
    if (items_.relics.size() <= size_t(n)) items_.relics.resize(size_t(n) + 1);
    ItemDb::Relic& of = items_.relics[size_t(n)];
    if (relic.set.empty()) relic.icon = of.icon, relic.icon_palette = of.icon_palette;  // (no picture of its own)
    of = std::move(relic);
  }
  enemy_defs_ = std::move(defs);
  mechanisms_.trapdoor_open = trapdoor_open;
  mechanisms_.trapdoor_for_bat = trapdoor_for_bat;
  loaded_packs_ = std::move(names);
  pack_media_ = std::move(media);
  castle_map_data_.reset();
  if (!map_file.empty()) {
    std::string map_error;
    load_castle_map(map_file, map_error);  // optional: without it there is no map screen
  }
  coffin_data_.reset();
  palette_programs_.clear();
  palette_fx_ = PaletteEffects{};
  if (!palette_fx_file.empty()) {
    std::string fx_error;
    load_palette_effects(palette_fx_file, fx_error);  // optional: without them the colours stand still
  }
  enemy_book_ = EnemyBook{};
  {
    std::string book_error;  // optional: without them the list shows plain boxes
    if (!book_file.empty()) load_enemy_book(book_file, enemy_book_, book_error);
    if (!book_pictures_file.empty()) load_enemy_pictures(book_pictures_file, enemy_book_, book_error);
  }
  if (!coffin_file.empty()) {
    std::string coffin_error;
    load_save_coffin(coffin_file, coffin_error);  // optional: without it a plain stand-in is drawn
  }
  const int n = int(rooms.size());
  set_world(std::move(rooms), start_index);
  return n;
}

std::vector<std::string> existing_layer_dirs(const AssetLayers& layers) {
  std::vector<std::string> out;
  for (const std::string* d : {&layers.standin, &layers.disc_cache, &layers.examples, &layers.mods}) {
    std::error_code ec;
    if (!d->empty() && fs::is_directory(*d, ec)) out.push_back(*d);
  }
  return out;
}

AssetLayers make_asset_layers(const std::string& content_dir, const std::string& disc_cache_dir,
                              const std::string& mods_dir) {
  AssetLayers l;
  std::error_code ec;
  if (!content_dir.empty()) l.standin = (fs::path(content_dir) / "standin").string();
  l.disc_cache = disc_cache_packs(disc_cache_dir);
  const bool base = (!l.standin.empty() && fs::is_directory(l.standin, ec)) ||
                    (!l.disc_cache.empty() && fs::is_directory(l.disc_cache, ec));
  if (base && !content_dir.empty()) l.examples = (fs::path(content_dir) / "packs").string();
  l.mods = mods_dir;
  return l;
}

std::string disc_cache_packs(const std::string& cache_dir) {
  return cache_dir.empty() ? std::string() : (fs::path(cache_dir) / "packs").string();
}

}  // namespace rq
