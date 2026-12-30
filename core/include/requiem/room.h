#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace rq {

constexpr int TILE_SIZE = 16;

// Pictures for a stage's tiles: 16x16 ARGB each, 0 = transparent. Tile id 0
// is "nothing"; picture n (1-based) starts at pixels[(n - 1) * 256].
// Layer flags, as in the original's room data.
namespace layer {
constexpr int SEMI_TRANS = 0x80;   // pixels with the blend bit are mixed in
constexpr int BLEND_MASK = 0x60;   // which mix: 0 half, 0x20 add, 0x40 subtract, 0x60 add a quarter
constexpr int WRAP_BG = 0x1000;    // background repeats every 16 tiles
constexpr int WRAP_WHOLE = 0x10000;  // ours, for packs: the background repeats at its own size
}  // namespace layer

// Pixel alpha: 0 = see-through, 0x7F = has the PlayStation's blend bit (mixed
// when its layer is semi-transparent, solid otherwise), 0xFF = solid.
struct ScenePages;  // scenery.h

struct Tileset {
  std::vector<uint32_t> pixels;
  int count() const { return int(pixels.size() / 256); }
  const uint32_t* tile(int id) const {
    return (id <= 0 || id > count()) ? nullptr : pixels.data() + size_t(id - 1) * 256;
  }
};

// Pictures drawn again in other palette states, for the few palettes an
// object changes over time (the Castle Entrance's first hallway: dark,
// dark during a flash, then the lights coming on). By picture id; ids not
// listed look the same in every state. Where parts of a room change by
// themselves (the Castle Keep's lamps) each picture also has a group, and
// each group a state of its own.
struct ShadeTiles {
  static constexpr int GROUPS = 8;
  int states = 0;
  std::vector<int> slot;          // by picture id: -1, or where its states start
  std::vector<int> group;         // slot's group (empty: all go together)
  std::vector<uint32_t> pixels;   // slot's states, 256 pixels each
  // `by_group`: each group's state, for pictures that have groups.
  const uint32_t* tile(int id, int state, const int* by_group = nullptr) const {
    if (!group.empty() && by_group && id > 0 && id < int(slot.size()) && slot[size_t(id)] >= 0)
      state = by_group[group[size_t(slot[size_t(id)])]];
    if (state < 0 || state >= states || id <= 0 || id >= int(slot.size()) || slot[size_t(id)] < 0) return nullptr;
    return pixels.data() + (size_t(slot[size_t(id)]) * size_t(states) + size_t(state)) * 256;
  }
};

// A room is a grid of 16x16 tiles, each holding the original game's
// collision type code (see collision.h). Outside the grid is empty, as in
// the original; rooms are expected to have their own walls.
struct Room {
  std::string name;
  int width = 0;   // in tiles
  int height = 0;  // in tiles
  std::vector<uint8_t> codes;
  int spawn_tx = 1;
  int spawn_ty = 1;
  // Position on the castle map, in map squares (one square is 256x256 px,
  // i.e. 16x16 tiles). Rooms of one stage that touch on the map are joined:
  // leaving one room's edge enters whichever room lies there.
  // Rooms join only with rooms of the same stage (e.g. "no3"); the loader
  // takes it from the file name ("no3_04.room").
  std::string stage;
  std::string id;  // file name without extension, when loaded from a folder

  // Optional artwork: a foreground tile layer the size of the room, and a
  // background layer (its own size) behind it. Ids index the stage's Tileset,
  // which the Game owns; without one the room is drawn from its collision.
  std::vector<uint16_t> fg;
  std::vector<uint16_t> bg;
  int bg_width = 0, bg_height = 0;  // in tiles
  int bg_scroll_mode = 0;
  // The original's layer flags (LAYER_* below), per layer.
  int fg_flags = 0, bg_flags = 0;
  // The stage whose tile pictures fg and bg number, when it isn't the room's
  // own (a pack's room that looks like one of another stage). "": its own.
  std::string art_stage;
  const Tileset* tiles = nullptr;
  bool has_art() const { return tiles && !fg.empty(); }
  bool has_map = false;
  int map_x = 0;
  int map_y = 0;

  // Enemies placed in the room: a kind name (see enemy.h) and where its
  // feet rest, in room pixels.
  struct EnemySpawn { std::string kind; int x = 0, y = 0, params = 0; };  // params: the behaviour's own (a spout's facing and delay)
  std::vector<EnemySpawn> enemies;

  // Objects the original places in the room (candles, doors, background
  // pieces...), by the decomp's entity name, with position and parameters.
  // Kept for the systems that will bring each kind to life; unknown kinds
  // are ignored.
  // `slot` and `mode` follow the original's layout entries: objects sharing
  // a slot replace each other (mode 0xA000) or wait until it's free (mode 0);
  // mode 0x8000 never appears. Slot -1: an object of its own.
  struct Object { std::string name; int x = 0, y = 0, params = 0, slot = -1, mode = 0; };
  std::vector<Object> objects;

  // Outdoor rooms with the original's background lightning: a dark sky
  // colour behind the layers, and flashes that swap in lit tile pictures
  // (lit_tiles, same ids as tiles) when the importer wrote them.
  bool lightning = false;
  // What a room without tile pictures shows behind its tiles: "" the night
  // sky, "wall" a plain wall close behind, "arches" rows of arches far and
  // near that scroll slower than the room (stand-ins for scenery).
  std::string backdrop;
  // A save room (the original's isSaveRoom layout flag): the save coffin
  // floats in its middle (save_coffin.h).
  bool save_room = false;
  // A loading room (the layout flag the original's func_800E414C checks):
  // the corridor between two areas, where the music stops.
  bool loading_room = false;
  // Off the castle's map though it has a place there (the original's layout
  // flag that turns revealing off: the way through the trees at the start,
  // the nightmare): the place still joins rooms, but no square is marked.
  bool hide_on_map = false;
  // A room this one leads to past its right edge when no room lies there on
  // the map (the importer's hand-picked links; see import_rooms.cpp).
  std::string exit_right;
  // Tiles an object can swap in (the castle door opening and shutting): a
  // name, the tile, its collision code and its picture id.
  struct TileSwap { std::string name; int tx = 0, ty = 0; uint8_t code = 0; uint16_t picture = 0; };
  std::vector<TileSwap> swaps;
  // Write every tile of the named swap into the room (collision and picture).
  // Swaps named "bg_..." write the background layer's pictures instead.
  void apply_swap(const std::string& name) {
    const bool bg_layer = name.compare(0, 3, "bg_") == 0;
    for (const TileSwap& t : swaps) {
      if (t.name != name || t.tx < 0 || t.ty < 0) continue;
      if (bg_layer) {
        if (t.tx < bg_width && t.ty < bg_height && !bg.empty()) bg[size_t(t.ty) * bg_width + t.tx] = t.picture;
        continue;
      }
      if (t.tx >= width || t.ty >= height) continue;
      codes[size_t(t.ty) * width + t.tx] = t.code;
      if (!fg.empty()) fg[size_t(t.ty) * width + t.tx] = t.picture;
    }
  }
  // Solids objects put in the room (switches, platforms, weights: the
  // original's GetPlayerCollisionWith): boxes [x0, x1) x [y0, y1) in room
  // pixels that the collision probe answers before the tiles. Rebuilt each
  // frame by whoever owns them.
  struct Solid { int x0 = 0, y0 = 0, x1 = 0, y1 = 0; uint32_t effects = 0; };
  std::vector<Solid> solids;
  const Tileset* lit_tiles = nullptr;
  const ShadeTiles* hall_tiles = nullptr;  // the first hallway's palette states (or none)
  // The foreground layer's draw priority, when the importer wrote it
  // ("layer_z FG BG"): objects below it are drawn behind the room's tiles.
  // -1: unknown; background scenery then goes behind the tiles.
  int fg_z = -1, bg_z = -1;
  // The graphics bank the original loads with this room (its objGfxId - 1;
  // "gfx_bank N"), or -1. An enemy's pictures can sit differently in video
  // memory from one bank to the next, so the importer cuts a set again for
  // each bank that changes it (render.cpp's enemy_set).
  int gfx_bank = -1;
  // The stage's colour program that runs while he is in this room
  // (stage_colours.h; "colour_program N"), or -1.
  int colour_program = -1;
  // Texture pages the room's scenery objects draw from (background bushes
  // and trees), when the importer wrote them.
  const ScenePages* pages = nullptr;

  uint8_t code(int tx, int ty) const {
    if (tx < 0 || ty < 0 || tx >= width || ty >= height) return 0;
    return codes[size_t(ty) * width + tx];
  }
  uint8_t code_px(int px, int py) const { return code(px >> 4, py >> 4); }
  int pixel_width() const { return width * TILE_SIZE; }
  int pixel_height() const { return height * TILE_SIZE; }
};

// Two text formats.
//
// 1. Character grid, for hand-made test rooms:
//
//   # comment
//   name Test Hall
//   ---
//   ##########
//   #P.......#
//   #...---..#
//   ##########
//
//   '#' block   '.' or ' ' empty   'P' spawn   '-' drop-through ledge (top half)
//   'E' test dummy enemy   'R' walking (roaming) test enemy (standing on the tile below)
//   '=' floor that isn't a wall    '^' spikes   '%' grate (mist passes)   '~' water
//   Floor slopes, low end to high end:
//     '/' 45 rising right   '\' 45 rising left
//     'ab' 22.5 rising right   'BA' 22.5 rising left
//     'wxyz' 11.25 rising right   'ZYXW' 11.25 rising left
//   Ceiling slopes (underside rising right / left): 'k' 'K' (45), 'mn' 'NM' (22.5)
//   Blocks directly under floor slopes and over ceiling slopes are joined to
//   them automatically, as in the original's rooms.
//
// 2. Collision codes, written by the importer from real rooms:
//
//   name NO3 room 4
//   size 32 48
//   spawn 3 40
//   map 2 38          (optional: top-left map square, for joining rooms)
//   enemy walker 120 304   (optional, repeatable: kind and feet position in px)
//   object castle_door 89 672 0 104 0   (optional, repeatable: original object,
//                     x y params, then optionally its slot and spawn mode)
//   lightning         (optional: background lightning)
//   save_room         (optional: the save coffin floats here)
//   loading_room      (optional: a corridor between areas; no music there)
//   hide_on_map       (optional: joined by its map place, never marked on the map)
//   swap door_open 5 34 00 06a3   (optional, repeatable: name, tile x y, code, picture, hex)
//   layer_z 96 32     (optional: the foreground and background layers' draw priorities)
//   gfx_bank 18       (optional: the graphics bank the room loads)
//   colour_program 3  (optional: the stage's colour program the room starts)
//   ---codes
//   <height lines of width two-digit hex codes>
//   ---fg FLAGS       (optional: tile picture ids, four hex digits each)
//   <height lines of width ids>
//   ---bg W H MODE FLAGS  (optional: background layer of W x H tiles)
//   <H lines of W ids>
bool parse_room_text(std::string_view text, Room& out, std::string& error);
bool load_room_file(const std::string& path, Room& out, std::string& error);

}  // namespace rq
