// Importing the stages' rooms and tile pictures from the player's disc into
// the disc pack: rooms as pack room JSON, tile pictures (RQTS), their
// lightning and hallway variants (RQTS, RQHT), the scenery texture pages
// (RQPG), and each stage's music and ways to other stages. Where things are
// on the disc, and the importer's per-stage choices, come from
// content/importer/rooms.json.
#include <algorithm>
#include <array>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <memory>
#include <sstream>

#include "requiem/import_gfx.h"
#include "requiem/import_stage_colours.h"
#include "requiem/importer.h"
#include "requiem/json.h"
#include "requiem/stage_file.h"

namespace rq {
namespace {
namespace fs = std::filesystem;

uint32_t num(const Json& v) {  // "0x1234" or 1234
  if (v.is_number()) return uint32_t(v.n);
  return uint32_t(std::stoul(v.as_string("0"), nullptr, 0));
}

std::string hex(int v, int digits) {
  char b[16];
  std::snprintf(b, sizeof b, "%0*x", digits, v);
  return b;
}

// --- Tile pictures ---------------------------------------------------------

// The save and loading rooms' tiles come from the game's shared graphics:
// their pages run past the stage's eight into the area F_GAME.BIN fills
// (page p is the game's texture page 8 + p), and they use palettes
// 0x100 + n from F_GAME.BIN. DRA.BIN's graphics list 3 (save rooms) or 4
// (loading rooms) puts the rest of what they show in video memory.
struct SharedTiles {
  const StageGraphics* stage = nullptr;
  const std::vector<uint8_t>* f_game = nullptr;
  Memory dra;
  uint32_t gfx_lists = 0;
  Vram base;
  std::map<int, std::unique_ptr<Vram>> by_list;

  const Vram& vram(int list) {
    if (!list) return base;
    auto& v = by_list[list];
    if (!v) {
      v = std::make_unique<Vram>(base);
      apply_graphics_list(*v, dra, gfx_lists, list);
    }
    return *v;
  }
  uint16_t colour(int palette, bool alt, int ix) const {
    if (alt) {
      const int n = 0x100 + palette;
      const size_t o = 0x40000 + size_t(n - 0x100) * 32 + size_t(ix) * 2;
      return n < 0x200 && o + 1 < f_game->size() ? uint16_t((*f_game)[o] | (*f_game)[o + 1] << 8) : 0;
    }
    const size_t k = size_t(palette) * 16 + size_t(ix);
    return k < stage->palettes.size() ? stage->palettes[k] : 0;
  }
  std::vector<uint32_t> tile(int page, int cell, int palette, bool alt, int list) {
    const Vram& v = vram(list);
    std::vector<uint32_t> out(256);
    for (int y = 0; y < 16; ++y)
      for (int x = 0; x < 16; ++x)
        out[size_t(y * 16 + x)] =
            console_argb(colour(palette, alt, v.texel4(8 + page, (cell & 15) * 16 + x, (cell >> 4) * 16 + y)));
    return out;
  }
};

// The distinct tile pictures a stage's rooms use, numbered from 1 in the
// order they are first met (0: nothing to draw).
struct TileBank {
  struct Key {
    int page, cell, palette;
    bool alt;
    int list;  // -1: the stage's own graphics; else shared, with this graphics list
    bool operator<(const Key& o) const {
      return std::tie(page, cell, palette, alt, list) < std::tie(o.page, o.cell, o.palette, o.alt, o.list);
    }
  };
  const StageGraphics* gfx = nullptr;
  SharedTiles* shared = nullptr;
  std::map<Key, int> ids;
  std::vector<Key> keys;
  std::vector<std::vector<uint32_t>> pixels;

  int id_of(const Key& k) {
    const auto it = ids.find(k);
    if (it != ids.end()) return it->second;
    std::vector<uint32_t> px = k.list >= 0 ? shared->tile(k.page, k.cell, k.palette, k.alt, k.list)
                                           : gfx->tile(k.page, k.cell, k.palette, k.alt);
    int id = 0;
    if (std::any_of(px.begin(), px.end(), [](uint32_t c) { return c != 0; })) {
      pixels.push_back(std::move(px));
      keys.push_back(k);
      id = int(pixels.size());
    }
    ids[k] = id;
    return id;
  }

  // The colour numbers of the picture `k` was made from.
  std::array<uint8_t, 256> index_of(const Key& k) const {
    std::array<uint8_t, 256> out{};
    for (int y = 0; y < 16; ++y)
      for (int x = 0; x < 16; ++x) {
        const int u = (k.cell & 15) * 16 + x, v = (k.cell >> 4) * 16 + y;
        out[size_t(y * 16 + x)] = uint8_t(k.list < 0 ? gfx->pixel(k.page, u, v) : shared->vram(k.list).texel4(8 + k.page, u, v));
      }
    return out;
  }

  // A layer's picture numbers, row by row.
  std::vector<int> layer(const StageFile::Layer& l, const StageFile::TileSet& ts, const std::vector<uint16_t>& map) {
    const bool alt = (l.flags & 0x200) != 0;
    bool use_shared = alt;
    for (uint16_t t : map)
      if (t < ts.pictures.size() && ts.pictures[t] >= gfx->pages()) use_shared = true;
    const int list = !use_shared ? -1 : l.save_room ? 3 : l.loading_room ? 4 : 0;
    std::vector<int> out;
    out.reserve(map.size());
    for (uint16_t t : map) {
      if (t >= ts.pictures.size()) { out.push_back(0); continue; }
      out.push_back(id_of({ts.pictures[t], ts.pages[t], ts.palettes[t], alt, list}));
    }
    return out;
  }
  // One tile number of a tile set: its collision code and picture number.
  std::pair<int, int> tile(const StageFile::TileSet& ts, int t) {
    if (t < 0 || size_t(t) >= ts.pictures.size()) return {0, 0};
    return {ts.collisions[size_t(t)], id_of({ts.pictures[size_t(t)], ts.pages[size_t(t)], ts.palettes[size_t(t)], false, -1})};
  }
};

bool write_u32s(std::ofstream& f, const std::vector<uint32_t>& v) {
  std::vector<uint8_t> b(v.size() * 4);
  for (size_t i = 0; i < v.size(); ++i)
    for (int k = 0; k < 4; ++k) b[i * 4 + size_t(k)] = uint8_t(v[i] >> (8 * k));
  return bool(f.write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size())));
}
void put_u32(std::ofstream& f, uint32_t v) { write_u32s(f, {v}); }

bool write_tiles(const fs::path& path, const std::vector<std::vector<uint32_t>>& pics) {
  std::ofstream f(path, std::ios::binary | std::ios::trunc);
  f.write("RQTS", 4);
  put_u32(f, uint32_t(pics.size()));
  for (const auto& p : pics) write_u32s(f, p);
  return bool(f);
}

// --- Per-stage tables read from the stage program ---------------------------

// Background lightning: rows of (palette, normal, lit, spare) until 0xFF;
// palette n shows as 0x200 + lit during a flash.
std::map<int, int> lightning_palettes(const Memory& ovl, uint32_t at) {
  std::map<int, int> out;
  for (uint32_t a = at; ovl.has(a, 4) && ovl.u8(a) != 0xFF && out.size() < 64; a += 4)
    out[ovl.u8(a)] = 0x200 + ovl.u8(a + 2);
  return out;
}

// The first hallway: twelve palettes, each with sixteen states (dark, dark
// during a flash, then fade steps 1-14), from the lightning table's first
// rows and the fade table (palette, then the palette for steps 1-15).
bool hall_palettes(const Memory& ovl, uint32_t light, uint32_t fade, std::map<int, std::vector<int>>& out,
                   std::string& error) {
  for (uint32_t i = 0; i < 12; ++i) {
    if (!ovl.has(light + i * 4, 4) || !ovl.has(fade + i * 16, 16)) { error = "hallway tables off the file"; return false; }
    const int dest = ovl.u8(light + i * 4), dark = ovl.u8(light + i * 4 + 1), flash = ovl.u8(light + i * 4 + 2),
              lit = ovl.u8(light + i * 4 + 3);
    if (ovl.u8(fade + i * 16) != dest || ovl.u8(fade + i * 16 + 15) != lit) {
      error = "the hallway's palette tables don't line up";
      return false;
    }
    std::vector<int> states{0x200 + dark, 0x200 + flash};
    for (uint32_t s = 1; s < 15; ++s) states.push_back(0x200 + ovl.u8(fade + i * 16 + s));
    out[dest] = states;
  }
  return true;
}

// DRA.BIN's stage table: 0x2C bytes a stage, the music id at 0x18, the
// address of the program's name at 0x20.
std::string stage_name(const Memory& dra, uint32_t table, int id) {
  const uint32_t e = table + uint32_t(id) * 0x2C;
  if (!dra.has(e, 0x2C)) return {};
  const uint32_t p = dra.u32(e + 0x20);
  std::string s;
  for (uint32_t a = p; dra.has(a) && dra.u8(a); ++a) s += char(std::tolower(dra.u8(a)));
  return s;
}
int stage_music(const Memory& dra, uint32_t table, const std::string& stage) {
  for (int id = 0; id < 0x80 && dra.has(table + uint32_t(id) * 0x2C, 0x2C); ++id)
    if (stage_name(dra, table, id) == stage) return int(dra.u32(table + uint32_t(id) * 0x2C + 0x18));
  return 0;
}

// --- Rooms -------------------------------------------------------------------

// A standing spot near the left: an open 3-tile-tall gap above a floor.
std::pair<int, int> pick_spawn(int w, int h, const std::vector<int>& codes) {
  auto plain_block = [](int c) { return c < 0x80 && (c & 1); };
  for (int tx = 1; tx < w - 1; ++tx)
    for (int ty = h - 2; ty > 2; --ty) {
      if (!plain_block(codes[size_t((ty + 1) * w + tx)])) continue;
      if (codes[size_t(ty * w + tx)] == 0 && codes[size_t((ty - 1) * w + tx)] == 0 && codes[size_t((ty - 2) * w + tx)] == 0)
        return {tx, ty};
    }
  return {w / 2, h / 2};
}

struct Swap { std::string name; int x, y, code, picture; };

std::string quote(const std::string& s) {
  std::string o = "\"";
  for (char c : s) {
    if (c == '"' || c == '\\') o += '\\';
    o += c;
  }
  return o + "\"";
}

struct RoomOut {
  std::string id, stage, name;
  int w = 0, h = 0, spawn_x = 0, spawn_y = 0, map_x = 0, map_y = 0, fg_z = 0, bg_z = 0;
  int gfx_bank = -1;
  int colour_program = -1;
  bool save_room = false, loading_room = false, hide_on_map = false, lightning = false;
  std::string exit_right;
  std::vector<Swap> swaps;
  struct Obj { std::string name; int x, y, params, slot, mode; };
  std::vector<Obj> objects;
  std::vector<int> codes;
  bool has_fg = false, has_bg = false;
  int fg_flags = 0, bg_w = 0, bg_h = 0, bg_scroll = 0, bg_flags = 0;
  std::vector<int> fg, bg;
  // for the tile sets and doors added after every room
  const StageFile::TileSet* fg_set = nullptr;
  const StageFile::TileSet* bg_set = nullptr;
  int index = 0;

  std::string json() const {
    std::ostringstream o;
    o << "{\n  \"id\": " << quote(id) << ",\n  \"stage\": " << quote(stage) << ",\n  \"name\": " << quote(name)
      << ",\n  \"size\": [" << w << ", " << h << "],\n  \"spawn\": [" << spawn_x << ", " << spawn_y
      << "],\n  \"map\": [" << map_x << ", " << map_y << "],\n  \"layer_z\": [" << fg_z << ", " << bg_z << "]";
    if (gfx_bank >= 0) o << ",\n  \"gfx_bank\": " << gfx_bank;
    if (colour_program >= 0) o << ",\n  \"colour_program\": " << colour_program;
    if (save_room) o << ",\n  \"save_room\": true";
    if (loading_room) o << ",\n  \"loading_room\": true";
    if (hide_on_map) o << ",\n  \"hide_on_map\": true";
    if (!swaps.empty()) {
      o << ",\n  \"swaps\": [";
      for (size_t i = 0; i < swaps.size(); ++i)
        o << (i ? "," : "") << "\n    {\"name\": " << quote(swaps[i].name) << ", \"x\": " << swaps[i].x << ", \"y\": "
          << swaps[i].y << ", \"code\": " << swaps[i].code << ", \"picture\": " << swaps[i].picture << "}";
      o << "\n  ]";
    }
    if (!exit_right.empty()) o << ",\n  \"exit_right\": " << quote(exit_right);
    if (lightning) o << ",\n  \"lightning\": true";
    if (!objects.empty()) {
      o << ",\n  \"objects\": [";
      for (size_t i = 0; i < objects.size(); ++i)
        o << (i ? "," : "") << "\n    {\"name\": " << quote(objects[i].name) << ", \"x\": " << objects[i].x
          << ", \"y\": " << objects[i].y << ", \"params\": " << objects[i].params << ", \"slot\": " << objects[i].slot
          << ", \"mode\": " << objects[i].mode << "}";
      o << "\n  ]";
    }
    auto rows = [&](const std::vector<int>& v, int width, int digits) {
      std::string s;
      for (size_t r = 0; r * size_t(width) < v.size(); ++r) {
        s += (r ? ",\n      \"" : "\n      \"");
        for (int x = 0; x < width; ++x) s += hex(v[r * size_t(width) + size_t(x)], digits);
        s += "\"";
      }
      return s;
    };
    o << ",\n  \"codes\": [" << rows(codes, w, 2) << "\n  ]";
    if (has_fg) o << ",\n  \"fg\": {\n    \"flags\": " << fg_flags << ",\n    \"rows\": [" << rows(fg, w, 4) << "\n    ]\n  }";
    if (has_bg)
      o << ",\n  \"bg\": {\n    \"width\": " << bg_w << ",\n    \"height\": " << bg_h << ",\n    \"scroll\": " << bg_scroll
        << ",\n    \"flags\": " << bg_flags << ",\n    \"rows\": [" << rows(bg, bg_w, 4) << "\n    ]\n  }";
    o << "\n}\n";
    return o.str();
  }
};

}  // namespace

bool import_rooms(DiscImage& disc, const std::string& content_dir, const std::string& pack_dir, std::string& stages_json,
                  std::string& start, std::string& error) {
  Json settings, types, sprite_cfg;
  for (auto [file, out] : {std::pair{"rooms.json", &settings}, std::pair{"object_types.json", &types},
                           std::pair{"sprites.json", &sprite_cfg}}) {
    std::ifstream f(fs::path(content_dir) / "importer" / file, std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    if (!f || !parse_json(ss.str(), *out, error)) { error = std::string("importer/") + file + ": " + error; return false; }
  }
  start = settings["start"].as_string();
  std::vector<uint8_t> dra_bytes, f_game;
  if (!disc.read_file("DRA.BIN", dra_bytes, error) || !disc.read_file("BIN/F_GAME.BIN", f_game, error)) return false;
  const Memory dra{&dra_bytes, kDraBase};
  const Json& dra_at = settings["dra"];
  const fs::path art = fs::path(pack_dir) / "art", rooms_dir = fs::path(pack_dir) / "rooms";
  std::error_code ec;
  fs::create_directories(art, ec);
  fs::create_directories(rooms_dir, ec);

  std::ostringstream stages;
  bool first_stage = true;
  for (const Json& sv : settings["stages"].a) {
    const std::string stage = sv.as_string();
    std::string up = stage;
    for (char& c : up) c = char(std::toupper(static_cast<unsigned char>(c)));
    std::vector<uint8_t> program, f_stage;
    if (!disc.read_file(stage_folder(up) + up + ".BIN", program, error) ||
        !disc.read_file(stage_folder(up) + "F_" + up + ".BIN", f_stage, error))
      return false;
    StageFile st;
    if (!st.parse(program, error)) { error = stage + ": " + error; return false; }
    const Memory ovl{&program, kStageBase};
    StageGraphics gfx;
    if (!gfx.load(f_stage, program, num(settings["palette_table"]), error)) return false;
    SharedTiles shared;
    shared.stage = &gfx;
    shared.f_game = &f_game;
    shared.dra = dra;
    shared.gfx_lists = num(dra_at["gfx_lists"]);
    place_game_graphics(shared.base, dra, f_game, num(dra_at["game_block_x"]));
    for (int y = 0; y < 256; ++y)
      for (int x = 0x200; x < 0x400; ++x) shared.base.set(x, y, gfx.vram_word(x, y));
    TileBank bank;
    bank.gfx = &gfx;
    bank.shared = &shared;

    const Json& cfg = settings["per_stage"][stage];
    const Json& names = types["stages"][stage];
    std::vector<RoomOut> rooms;
    bool warned_objects = false;
    for (size_t i = 0; i < st.rooms.size(); ++i) {
      const StageFile::Room& r = st.rooms[i];
      if (!r.is_room() || size_t(r.layers) >= st.layer_sets.size()) continue;
      const StageFile::LayerSet& set = st.layer_sets[size_t(r.layers)];
      if (!set.has_fg || !set.fg.tilemap || set.fg.right < set.fg.left) continue;
      const StageFile::Layer& fg = set.fg;
      const StageFile::TileSet& ts = st.tile_sets.at(fg.tile_set);
      const std::vector<uint16_t>& map = st.tilemaps.at(fg.tilemap);
      RoomOut ro;
      ro.index = int(i);
      ro.id = stage + "_" + (i < 10 ? "0" : "") + std::to_string(i);
      ro.stage = stage;
      ro.w = fg.width();
      ro.h = fg.height();
      for (int k = 0; k < ro.w * ro.h; ++k) {
        const uint16_t t = map[size_t(k)];
        ro.codes.push_back(t < ts.collisions.size() ? ts.collisions[t] : 0);
      }
      const std::string key = std::to_string(i);
      if (cfg["spawn"].has(key)) {
        ro.spawn_x = cfg["spawn"][key].a[0].as_int();
        ro.spawn_y = cfg["spawn"][key].a[1].as_int();
      } else {
        std::tie(ro.spawn_x, ro.spawn_y) = pick_spawn(ro.w, ro.h, ro.codes);
      }
      std::string flags;
      if (fg.loading_room) flags = "loading room";
      if (fg.save_room) flags += std::string(flags.empty() ? "" : ", ") + "save room";
      ro.name = up + " room " + std::to_string(i) + (flags.empty() ? "" : " (" + flags + ")");
      ro.map_x = r.left;
      ro.map_y = r.top;
      ro.gfx_bank = r.gfx - 1;  // objGfxId 0: none
      ro.colour_program = r.tile_set - 1;  // (the room's fifth number: 0 none)
      ro.fg_z = fg.z;
      ro.bg_z = set.has_bg ? set.bg.z : 0;
      ro.save_room = fg.save_room;
      ro.loading_room = fg.loading_room;
      ro.hide_on_map = fg.hide_on_map;
      if (!ro.hide_on_map && (fg.left != r.left || fg.top != r.top))  // (the original marks the map by the layer's place)
        std::fprintf(stderr, "note: %s stands at %d,%d in the room table but %d,%d in its layer\n", ro.id.c_str(),
                     r.left, r.top, fg.left, fg.top);
      ro.fg_set = &ts;
      ro.bg_set = set.has_bg && set.bg.tile_set ? &st.tile_sets.at(set.bg.tile_set) : nullptr;
      // The room's tile swaps: eight tile numbers down a column.
      if (cfg["swaps"].has(key))
        for (const Json& s : cfg["swaps"][key].a)
          for (int k = 0; k < 8; ++k) {
            const auto [code, pic] = bank.tile(ts, ovl.u16(num(s.a[3]) + uint32_t(k) * 2));
            ro.swaps.push_back({s.a[0].as_string(), s.a[1].as_int(), s.a[2].as_int() + k, code, pic});
          }
      if (cfg["exit_right"].has(key)) ro.exit_right = cfg["exit_right"][key].as_string();
      const bool place_objects = !cfg.has("objects") || cfg["objects"].type != Json::Type::Bool || cfg["objects"].b;
      if (!place_objects && !warned_objects && (warned_objects = true))
        std::fprintf(stderr, "note: %s's placed objects are not imported yet (docs/IMPORTER.md, open items)\n",
                     stage.c_str());
      if (place_objects && size_t(r.layout) < st.layouts.size())
        for (const StageFile::Placement& p : st.layouts[size_t(r.layout)]) {
          const std::string tk = std::to_string(p.type);
          const std::string name = names.has(tk) ? names[tk].as_string() : "type_" + tk;
          if (name == "none" || p.x < 0) continue;
          ro.objects.push_back({name, p.x, p.y, p.params, p.slot & 0xFF, (p.spawn_flags << 8) & 0xE000});
          if (name == "bg_lightning") ro.lightning = true;
        }
      ro.has_fg = true;
      ro.fg_flags = fg.flags;
      ro.fg = bank.layer(fg, ts, map);
      if (set.has_bg && set.bg.tilemap && set.bg.right >= set.bg.left && st.tile_sets.count(set.bg.tile_set)) {
        ro.has_bg = true;
        ro.bg_w = set.bg.width();
        ro.bg_h = set.bg.height();
        ro.bg_scroll = set.bg.scroll_mode;
        ro.bg_flags = set.bg.flags;
        ro.bg = bank.layer(set.bg, st.tile_sets.at(set.bg.tile_set), st.tilemaps.at(set.bg.tilemap));
      }
      rooms.push_back(std::move(ro));
    }
    // The objects' tile sets and the doors' tiles last, so their pictures
    // are numbered after every room's own.
    for (RoomOut& ro : rooms) {
      std::vector<Swap> extra;
      const std::string key = std::to_string(ro.index);
      if (cfg["tile_sets"].has(key))
        for (const Json& e : cfg["tile_sets"][key].a) {
          const std::string name = e["name"].as_string();
          const StageFile::TileSet& ts = (name.rfind("bg_", 0) == 0 && ro.bg_set) ? *ro.bg_set : *ro.fg_set;
          for (size_t k = 0; k < e["cells"].a.size(); ++k) {
            const int t = e.has("at") ? ovl.u16(num(e["at"]) + uint32_t(e["index"].a[k].as_int()) * 2)
                                      : int(num(e["tiles"].a[k]));
            const auto [code, pic] = bank.tile(ts, t);
            extra.push_back({name, e["cells"].a[k].a[0].as_int(), e["cells"].a[k].a[1].as_int(), code, pic});
          }
        }
      // Red doors: four tiles down from 24 px above the door, which stands
      // 31 px below its object and 4 px in from it.
      for (const auto& o : ro.objects) {
        if (!cfg["door_tiles"].has(o.name)) continue;
        const uint32_t row = num(cfg["door_tiles"][o.name]) + 16 * uint32_t(o.params & 0xEF);  // (0x10: it stands behind the scenery)
        const int dx = (o.params & 0x100) ? o.x - 4 : o.x + 4;
        const int tx = dx / 16, ty = (o.y + 31 - 24) / 16;
        for (int half = 0; half < 2; ++half)
          for (int k = 0; k < 4; ++k) {
            const auto [code, pic] = bank.tile(*ro.fg_set, ovl.u16(row + uint32_t(half * 4 + k) * 2));
            extra.push_back({std::string(half ? "red_open_" : "red_shut_") + std::to_string(tx) + "_" + std::to_string(ty),
                             tx, ty + k, code, pic});
          }
      }
      ro.swaps.insert(ro.swaps.end(), extra.begin(), extra.end());
      std::ofstream f(rooms_dir / (ro.id + ".json"), std::ios::binary | std::ios::trunc);
      if (!(f << ro.json())) { error = "cannot write " + (rooms_dir / (ro.id + ".json")).string(); return false; }
    }

    // The stage's pictures, and their variants.
    if (!write_tiles(art / (stage + ".tiles"), bank.pixels)) { error = "cannot write " + stage + ".tiles"; return false; }
    // The stage's colour programs, and the pictures they change
    // (stage_colours.h). The shared tiles in the shared colours aren't theirs.
    const std::map<int, PaletteProgram> programs = read_stage_programs(ovl);
    const std::set<int> moved = moving_palettes(programs);
    std::vector<MovingTile> moving;
    for (size_t k = 0; k < bank.keys.size(); ++k)
      if (!bank.keys[k].alt && moved.count(bank.keys[k].palette))
        moving.push_back({int(k + 1), bank.keys[k].palette, bank.index_of(bank.keys[k])});
    if (!programs.empty() && (!write_stage_programs((art / (stage + ".colours.txt")).string(), programs) ||
                              !write_moving_tiles((art / (stage + ".moving.tiles")).string(), moving))) {
      error = "cannot write " + stage + "'s colour programs";
      return false;
    }
    std::map<int, int> remap;
    if (cfg.has("lightning")) remap = lightning_palettes(ovl, num(cfg["lightning"]));
    const bool lit = !remap.empty();
    if (lit) {
      std::vector<std::vector<uint32_t>> lit_pics;
      for (size_t k = 0; k < bank.keys.size(); ++k) {
        const auto& key = bank.keys[k];
        const auto m = remap.find(key.palette);
        lit_pics.push_back(key.list < 0 && !key.alt && m != remap.end() ? gfx.tile(key.page, key.cell, m->second, false)
                                                                        : bank.pixels[k]);
      }
      if (!write_tiles(art / (stage + ".lit.tiles"), lit_pics)) { error = "cannot write " + stage + ".lit.tiles"; return false; }
    }
    bool hall = false;
    if (cfg.has("hall")) {
      std::map<int, std::vector<int>> states;
      if (!hall_palettes(ovl, num(cfg["hall"].a[0]), num(cfg["hall"].a[1]), states, error)) return false;
      std::ofstream f(art / (stage + ".hall.tiles"), std::ios::binary | std::ios::trunc);
      std::vector<std::pair<int, const std::vector<int>*>> entries;
      for (size_t k = 0; k < bank.keys.size(); ++k) {
        const auto& key = bank.keys[k];
        const auto s = states.find(key.palette);
        if (key.list >= 0 || key.alt || s == states.end()) continue;
        entries.push_back({int(k + 1), &s->second});
      }
      f.write("RQHT", 4);
      put_u32(f, 16);
      put_u32(f, uint32_t(entries.size()));
      for (const auto& [tid, pals] : entries) {
        const auto& key = bank.keys[size_t(tid - 1)];
        put_u32(f, uint32_t(tid));
        for (int pal : *pals) write_u32s(f, gfx.tile(key.page, key.cell, pal, false));
      }
      hall = true;
    }
    // The same for a stage whose palette programs recolour some of its tiles
    // ("tile_states": per state, the palettes changed and where their colours
    // lie in the stage's file); the rest keep their own.
    if (cfg.has("tile_states")) {
      std::vector<StageGraphics> looks;
      std::set<int> changed;
      for (const Json& state : cfg["tile_states"].a) {
        StageGraphics look = gfx;
        for (const Json& run : state.a) {
          const int first = int(num(run.a[0])), count = int(num(run.a[2]));
          const uint32_t from = num(run.a[1]);
          if (!ovl.has(from, uint32_t(count) * 32) || size_t(first + count) * 16 > look.palettes.size()) {
            error = "tile state colours off the file";
            return false;
          }
          for (int k = 0; k < count * 16; ++k) look.palettes[size_t(first * 16 + k)] = uint16_t(ovl.u16(from + uint32_t(k) * 2));
          for (int k = 0; k < count; ++k) changed.insert(first + k);
        }
        looks.push_back(std::move(look));
      }
      std::vector<size_t> tiles;
      for (size_t k = 0; k < bank.keys.size(); ++k)
        if (bank.keys[k].list < 0 && !bank.keys[k].alt && changed.count(bank.keys[k].palette)) tiles.push_back(k);
      std::ofstream f(art / (stage + ".hall.tiles"), std::ios::binary | std::ios::trunc);
      f.write("RQHT", 4);
      put_u32(f, uint32_t(looks.size()));
      put_u32(f, uint32_t(tiles.size()));
      for (size_t k : tiles) {
        put_u32(f, uint32_t(k + 1));
        for (const StageGraphics& look : looks) write_u32s(f, look.tile(bank.keys[k].page, bank.keys[k].cell, bank.keys[k].palette, false));
      }
      hall = true;
    }
    // And for a stage that swaps some of its tiles' palettes for others of
    // its own, each group of tiles by itself ("tile_palettes": the palette,
    // its group, and the palette it takes in each state).
    if (cfg.has("tile_palettes")) {
      const auto& swaps = cfg["tile_palettes"].a;
      const size_t states = swaps.empty() ? 0 : swaps[0]["looks"].a.size();
      std::vector<std::pair<size_t, const Json*>> tiles;
      for (size_t k = 0; k < bank.keys.size(); ++k)
        for (const Json& s : swaps)
          if (bank.keys[k].list < 0 && !bank.keys[k].alt && bank.keys[k].palette == int(num(s["palette"]))) tiles.push_back({k, &s});
      std::ofstream f(art / (stage + ".hall.tiles"), std::ios::binary | std::ios::trunc);
      f.write("RQHG", 4);
      put_u32(f, uint32_t(states));
      put_u32(f, uint32_t(tiles.size()));
      for (const auto& [k, s] : tiles) {
        if ((*s)["looks"].a.size() != states) { error = "tile_palettes: every palette needs as many looks"; return false; }
        put_u32(f, uint32_t(k + 1));
        put_u32(f, uint32_t((*s)["group"].as_int()));
        for (const Json& look : (*s)["looks"].a) write_u32s(f, gfx.tile(bank.keys[k].page, bank.keys[k].cell, int(num(look)), false));
      }
      hall = true;
    }
    bool pages = false;
    if (cfg.has("scenery_pages")) {
      struct Pic { int page, palette; bool lit; };
      std::vector<Pic> pics;
      for (const Json& pg : cfg["scenery_pages"].a) {
        const int page = pg.a[0].as_int();
        if (page >= gfx.pages()) continue;
        for (const Json& c : pg.a[1].a)
          for (int l = 0; l < 2; ++l) {
            const int pal = int(num(c));
            if (l && !remap.count(pal)) continue;
            pics.push_back({page, pal, l == 1});
          }
      }
      std::ofstream f(art / (stage + ".pages"), std::ios::binary | std::ios::trunc);
      f.write("RQPG", 4);
      put_u32(f, uint32_t(pics.size()));
      for (const Pic& p : pics) {
        const uint8_t head[5] = {uint8_t(p.page), uint8_t(p.page >> 8), uint8_t(p.palette), uint8_t(p.palette >> 8),
                                 uint8_t(p.lit ? 1 : 0)};
        f.write(reinterpret_cast<const char*>(head), 5);
        const size_t base = size_t(p.lit ? remap[p.palette] : p.palette) * 16;
        std::vector<uint32_t> px(65536);
        for (int y = 0; y < 256; ++y)
          for (int x = 0; x < 256; ++x) {
            const size_t ix = base + size_t(gfx.pixel(p.page, x, y));
            px[size_t(y * 256 + x)] = console_argb(ix < gfx.palettes.size() ? gfx.palettes[ix] : 0);
          }
        write_u32s(f, px);
      }
      pages = true;
    }

    // Music and the ways to other stages (DRA.BIN's stage and room-teleport
    // tables: 10 bytes a teleport: x, y, the destination room's offset in
    // its stage's room table, the stage left, the destination stage).
    const uint32_t stage_table = num(dra_at["stage_table"]), teleports = num(dra_at["room_teleports"]);
    std::ostringstream tp;
    bool first_tp = true;
    for (const StageFile::Room& r : st.rooms) {
      if (r.is_room()) continue;
      const uint32_t e = teleports + uint32_t(r.layers) * 10;
      if (!dra.has(e, 10)) continue;
      const std::string dest = stage_name(dra, stage_table, dra.u16(e + 8));
      if (dest.empty()) continue;
      const int off = dra.u16(e + 4) / 8;
      tp << (first_tp ? "" : ",") << "\n        {\"squares\": [" << r.left << ", " << r.top << ", " << r.right << ", "
         << r.bottom << "], \"room\": " << quote(dest + "_" + (off < 10 ? "0" : "") + std::to_string(off))
         << ", \"x\": " << dra.u16(e) << ", \"y\": " << dra.u16(e + 2) << "}";
      first_tp = false;
    }
    // The boss rooms (DRA.BIN's boss-teleport table, 20 bytes an entry: map
    // square x, y, the stage, the time-attack event that, once recorded,
    // stops it, and which room teleport it takes). Taken before the stage's
    // own rooms, until the boss is beaten.
    if (dra_at.has("boss_teleports")) {
      for (uint32_t b = num(dra_at["boss_teleports"]); dra.has(b, 20) && dra.u32(b) != 0x80; b += 20) {
        if (stage_name(dra, stage_table, int(dra.u32(b + 8))) != stage) continue;
        const uint32_t e = teleports + dra.u32(b + 16) * 10;
        if (!dra.has(e, 10)) continue;
        const std::string dest = stage_name(dra, stage_table, dra.u16(e + 8));
        if (dest.empty()) continue;
        const int off = dra.u16(e + 4) / 8;
        const uint32_t event = dra.u32(b + 12);
        tp << (first_tp ? "" : ",") << "\n        {\"squares\": [" << dra.u32(b) << ", " << dra.u32(b + 4) << ", "
           << dra.u32(b) << ", " << dra.u32(b + 4) << "], \"room\": "
           << quote(dest + "_" + (off < 10 ? "0" : "") + std::to_string(off)) << ", \"x\": " << dra.u16(e)
           << ", \"y\": " << dra.u16(e + 2) << ", \"boss\": true";
        if (event != 0xFF) tp << ", \"until\": " << event;
        tp << "}";
        first_tp = false;
      }
    }
    stages << (first_stage ? "" : ",") << "\n    " << quote(stage) << ": {\n      \"tiles\": \"art/" << stage << ".tiles\"";
    if (lit) stages << ",\n      \"lit_tiles\": \"art/" << stage << ".lit.tiles\"";
    if (hall) stages << ",\n      \"hall_tiles\": \"art/" << stage << ".hall.tiles\"";
    if (!programs.empty())
      stages << ",\n      \"colours\": \"art/" << stage << ".colours.txt\",\n      \"moving_tiles\": \"art/" << stage << ".moving.tiles\"";
    if (pages) stages << ",\n      \"pages\": \"art/" << stage << ".pages\"";
    // The stage's objects in colour (import_sprite_sets) and its data tables
    // (import_stage_data), written later in the import.
    if (sprite_cfg["object_sets"]["stages"].has(stage)) stages << ",\n      \"sprites\": \"objects/" << stage << "_ovl1\"";
    stages << ",\n      \"data\": \"art/" << stage << ".stage.json\"";
    stages << ",\n      \"music\": " << stage_music(dra, stage_table, stage);
    if (!first_tp) stages << ",\n      \"teleports\": [" << tp.str() << "\n      ]";
    stages << "\n    }";
    first_stage = false;
  }
  stages_json = "{" + stages.str() + "\n  }";
  return true;
}

}  // namespace rq
