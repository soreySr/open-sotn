#pragma once
// The castle map: which squares Alucard has explored, the map picture built
// from them, and the map screen (Select). Our own implementation of the
// original's rules (DRA: the exploration check, the per-square redraw, the
// map's fade and its cursor; sotn-decomp src/dra/5087C.c, 624DC.c).
//
// - The castle is 64 x 64 map squares, one 256 x 256 px screen each. Every
//   frame the square under Alucard (the room's map position plus his
//   position / 256) is marked explored; the map keeps 2 bits a square, 4
//   squares a byte, 16 bytes a row (the low bit explored, the high bit
//   partly seen).
// - The map picture is 256 x 256 colour indices, 4 px a square, kept empty
//   (0) except where squares were drawn into it. Drawing a square copies its
//   5 x 5 area from the blueprint (F_MAP.BIN), recoloured. Explored: only
//   pixels still 0, 3 or 13 change; the blueprint's 0 becomes 14, its 2
//   becomes 1, other values stay. Partly seen: only pixels still 0 change;
//   the blueprint's 0 becomes 13, anything else 3.
// - The castle's 15 hidden ways (the disc's table `map.passages`): once one is
//   open and the square it is listed under explored, the middle of that wall
//   is drawn over with what lies just inside it, leaving a gap.
//   Opened from its far side first, the gap shows from that side.
// - The librarian's castle map partly shows a list of squares (the disc's
//   table `map.bought`).
// - Six squares of the Underground Caverns are drawn in the blueprint for the
//   inverted castle only; for this one the original blanks them.
// - Select (when the game could pause) opens the map screen; Start or
//   Select closes it. Opening, the world darkens and the map fades in, 8 a
//   frame to 0x40 (8 frames); closing reverses it. The map is drawn 1:1 one
//   pixel down from the top of the original's screen with palette 0x1C0
//   (colour 0 see-through); the cursor, a soft disc pulsing between 30 and
//   2 px every 64 frames, sits over Alucard's square, added on top.
//
// TODO(verify): whether the original's entities keep moving while the map
// is open (frozen here); the darkening's blend (subtracted here) and the
// half-faded map's (mixed by its opacity here); the cursor's blend (added,
// shaded by its pulse).
#include <array>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace rq {

struct CastleFlags;

struct CastleMapData {
  std::vector<uint8_t> blueprint;   // 0x8000 bytes, two 4-bit pixels a byte, low first, 128 a row
  std::array<uint16_t, 16> palette{};
  std::array<uint8_t, 32 * 32> cursor{};
  std::array<uint16_t, 16> cursor_palette{};
  int pixel(int x, int y) const {
    if (x < 0 || y < 0 || x >= 256 || y >= 256 || blueprint.size() < 0x8000) return 0;
    const uint8_t b = blueprint[size_t(y) * 128 + size_t(x) / 2];
    return (x & 1) ? b >> 4 : b & 15;
  }
  void set_pixel(int x, int y, int colour) {
    uint8_t& b = blueprint[size_t(y) * 128 + size_t(x) / 2];
    b = uint8_t((x & 1) ? (b & 0x0F) | colour << 4 : (b & 0xF0) | colour);
  }
};
bool load_castle_map(const std::string& path, CastleMapData& out, std::string& error);

// A hidden way that is open: the map square it is listed under and the wall
// of that square it goes through (dx, dy: which way out).
struct MapPassage { int tx = 0, ty = 0, dx = 0, dy = 0; };
// Those the castle's flags say are open (none without the disc's table).
std::vector<MapPassage> open_passages(const CastleFlags& flags);

struct CastleMap {
  static constexpr int kSize = 64;
  std::array<uint8_t, 0x400> bits{};  // the original's g_CastleMap (the normal castle's half)
  int squares = 0;                    // squares explored (the original's g_RoomCount)
  // The squares explored in stages with a map page of their own (stage_map.h).
  std::map<std::string, std::set<std::pair<int, int>>> pages;

  // Marks a square explored; true if it is new.
  bool explore(int tx, int ty);
  bool explored(int tx, int ty) const { return in(tx, ty) && (bits[index(tx, ty)] & (1 << shift(tx))); }
  bool partly_seen(int tx, int ty) const { return in(tx, ty) && (bits[index(tx, ty)] & (2 << shift(tx))); }
  void set_partly_seen(int tx, int ty) { if (in(tx, ty)) bits[index(tx, ty)] |= uint8_t(2 << shift(tx)); }
  // The squares the librarian's castle map shows, partly seen from now on
  // (none without the disc's table). Harmless when done again.
  void show_bought();
  // Counts `squares` afresh from the bits.
  void recount();
  // The map picture (256 x 256 indices) for what has been explored, with the
  // hidden ways that are open.
  void build_picture(const CastleMapData& data, std::vector<uint8_t>& out,
                     const std::vector<MapPassage>& passages = {}) const;
  // One square into the picture (mode 0 explored, 1 partly seen).
  static void draw_square(const CastleMapData& data, std::vector<uint8_t>& pic, int tx, int ty, int mode);
  // The gap a hidden way leaves in its square's wall.
  static void draw_passage(std::vector<uint8_t>& pic, const MapPassage& p);
  uint32_t hash() const;

 private:
  static bool in(int tx, int ty) { return tx >= 0 && ty >= 0 && tx < kSize && ty < kSize; }
  static size_t index(int tx, int ty) { return size_t(ty) * 16 + size_t(tx) / 4; }
  static int shift(int tx) { return (tx & 3) * 2; }
};

struct MapScreen {
  enum Step : uint8_t { Hidden, Opening, Shown, Closing };
  static constexpr int kFull = 0x40, kStep = 8;
  int step = Hidden;
  int opacity = 0;     // 0-0x40: the map's, and how much the world is darkened
  uint32_t timer = 0;  // the cursor's pulse
  bool active() const { return step != Hidden; }
  // The cursor's size this frame: 32 - 2 * tick, tick 1-15 from the pulse.
  int cursor_tick() const;
};

}  // namespace rq
