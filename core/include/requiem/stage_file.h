#pragma once
// Reading a stage's layout from its program file on the disc (ST/<STAGE>/
// <STAGE>.BIN, and the bosses' BOSS/<B>/<B>.BIN), for the importer. The file
// is loaded at 0x80180000 and starts with a table of addresses; the ones read
// here lead to:
//
//   word 4: the rooms, 8 bytes each (left, top, right, bottom on the castle
//           map, layer set, tile set, graphics set, object layout), ending
//           with a left of 0x40. Entries with tile set 0xFF are not rooms but
//           the squares that lead to another stage.
//   word 7: per object layout, the address of its placements: 10 bytes each
//           (x, y, object type | spawn flags << 8, slot, spawn id, params),
//           between a (-2, -2) and a (-1, -1) entry. Some stages leave this
//           word 0; the table is then found by its shape.
//   word 8: per layer set, the addresses of its foreground and background
//           layers: 16 bytes each (tilemap, tile set, packed edges and scroll
//           mode, priority, flags).
//
// A layer's packed word: left, top, right, bottom (6 bits each), the scroll
// mode (4 bits), then hide on map, save room, loading room and an unused
// flag (a bit each). An all-zero layer means none.
//
// A tile set is four tables of equal length, one byte per tile number (tile
// picture, texture page, palette, collision code): 4096 entries for a
// stage's main set, fewer for small ones (the loading rooms' have 256; the
// length is the spacing between the tables). A tilemap is one 16-bit tile
// number per 16 px cell.
#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace rq {

struct StageFile {
  static constexpr uint32_t kBase = 0x80180000;

  struct Room {
    int left = 0, top = 0, right = 0, bottom = 0;  // castle map squares
    int layers = 0, tile_set = 0, gfx = 0, layout = 0;
    bool is_room() const { return tile_set != 0xFF; }
  };
  struct Layer {
    uint32_t tilemap = 0, tile_set = 0;  // addresses (0: none)
    int left = 0, top = 0, right = 0, bottom = 0, scroll_mode = 0;
    bool hide_on_map = false, save_room = false, loading_room = false, unused_flag = false;
    int z = 0, flags = 0;
    int width() const { return (right - left + 1) * 16; }   // in tiles
    int height() const { return (bottom - top + 1) * 16; }
  };
  struct LayerSet { Layer fg, bg; bool has_fg = false, has_bg = false; };
  struct TileSet { std::vector<uint8_t> pictures, pages, palettes, collisions; };
  struct Placement { int x = 0, y = 0, type = 0, spawn_flags = 0, slot = 0, spawn_id = 0, params = 0; };

  std::vector<Room> rooms;
  std::vector<LayerSet> layer_sets;                    // by Room::layers
  std::map<uint32_t, TileSet> tile_sets;               // by address
  std::map<uint32_t, std::vector<uint16_t>> tilemaps;  // by address
  std::vector<std::vector<Placement>> layouts;         // by Room::layout

  // Reads it all from the program file's bytes. False (with the reason) if
  // the file doesn't hold what a stage's should.
  bool parse(const std::vector<uint8_t>& bin, std::string& error);

  // The graphics bank loaded in the first room where an object of this type
  // stands (rooms that load none aside), or -1. With `asked`: only objects whose
  // parameter has any of those bits.
  int bank_with_object(int type, int asked = 0) const;
};

}  // namespace rq
