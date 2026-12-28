#include "requiem/castle_map.h"

#include <algorithm>
#include <fstream>

#include "requiem/castle_mechanisms.h"
#include "requiem/game_tables.h"

namespace rq {

namespace {

// The hidden ways: square x, y, wall (1 up, 2 left, 3 down, 4 right), the
// original's flag for it in the normal castle and in the inverted one.
const GameTable<std::array<uint8_t, 5>> kPassages("map.passages", 15);

// The castle's flags by the numbers that table uses.
bool way_open(const CastleFlags& f, int number) {
  switch (number) {
    case 0x00: return f.cen_open;
    case 0x20: return f.has(UpperFlag::OlroxWall);
    case 0x21: return f.has(UpperFlag::OlroxCeiling);
    case 0x3A: return f.jewel_open;
    case 0x50: return f.has(UpperFlag::MineSwitch);
    case 0x51: return f.has(UpperFlag::MineWall);
    case 0x81: return f.lab_wall;
    case 0x82: return f.lab_floor;
    case 0x94: return f.has(UpperFlag::KeepStairs);
    case 0xA1: return f.nz1_lower_wall;
    case 0xA2: return f.nz1_upper_wall;
    case 0xB2: return f.has(UpperFlag::ColosseumLift);
    case 0xB3: return f.has(UpperFlag::ColosseumCeiling);
    case 0xC4: return f.no4_floor;
    case 0xC6: return f.no4_wall;
    default: return false;
  }
}

}  // namespace

std::vector<MapPassage> open_passages(const CastleFlags& flags) {
  static constexpr int kOut[5][2] = {{0, 0}, {0, -1}, {-1, 0}, {0, 1}, {1, 0}};
  std::vector<MapPassage> open;
  if (!kPassages.loaded()) return open;
  for (const auto& [tx, ty, wall, normal, inverted] : kPassages)
    if (wall < std::size(kOut) && way_open(flags, normal)) open.push_back({tx, ty, kOut[wall][0], kOut[wall][1]});
  return open;
}

bool load_castle_map(const std::string& path, CastleMapData& out, std::string& error) {
  std::ifstream f(path, std::ios::binary);
  if (!f) { error = "can't open " + path; return false; }
  char magic[4];
  uint32_t version = 0;
  if (!f.read(magic, 4) || std::string(magic, 4) != "RQMP" || !f.read(reinterpret_cast<char*>(&version), 4) ||
      version != 1) {
    error = path + ": not a castle map (RQMP 1)";
    return false;
  }
  CastleMapData d;
  d.blueprint.resize(0x8000);
  if (!f.read(reinterpret_cast<char*>(d.blueprint.data()), 0x8000) ||
      !f.read(reinterpret_cast<char*>(d.palette.data()), 32) ||
      !f.read(reinterpret_cast<char*>(d.cursor.data()), std::streamsize(d.cursor.size())) ||
      !f.read(reinterpret_cast<char*>(d.cursor_palette.data()), 32)) {
    error = path + ": cut short";
    return false;
  }
  out = std::move(d);
  return true;
}

bool CastleMap::explore(int tx, int ty) {
  if (!in(tx, ty) || explored(tx, ty)) return false;
  bits[index(tx, ty)] |= uint8_t(1 << shift(tx));
  ++squares;
  return true;
}

void CastleMap::draw_square(const CastleMapData& data, std::vector<uint8_t>& pic, int tx, int ty, int mode) {
  if (pic.size() < 256 * 256) pic.assign(256 * 256, 0);
  for (int dy = 0; dy < 5; ++dy)
    for (int dx = 0; dx < 5; ++dx) {
      const int x = tx * 4 + dx, y = ty * 4 + dy;
      if (x >= 256 || y >= 256) continue;
      uint8_t& p = pic[size_t(y) * 256 + size_t(x)];
      const int bp = data.pixel(x, y);
      if (mode == 0) {
        if (p != 0 && p != 3 && p != 13) continue;
        p = uint8_t(bp == 0 ? 14 : bp == 2 ? 1 : bp);
      } else {
        if (p != 0) continue;
        p = uint8_t(bp == 0 ? 13 : 3);
      }
    }
}

void CastleMap::draw_passage(std::vector<uint8_t>& pic, const MapPassage& p) {
  if (!in(p.tx, p.ty) || pic.size() < 256 * 256) return;
  const int mx = p.tx * 4 + 2, my = p.ty * 4 + 2;  // the square's middle, two pixels from each wall
  const int wx = mx + p.dx * 2, wy = my + p.dy * 2;
  if (wx < 256 && wy < 256) pic[size_t(wy) * 256 + size_t(wx)] = pic[size_t(my + p.dy) * 256 + size_t(mx + p.dx)];
}

void CastleMap::build_picture(const CastleMapData& data, std::vector<uint8_t>& out,
                              const std::vector<MapPassage>& passages) const {
  out.assign(256 * 256, 0);
  for (int ty = 0; ty < kSize; ++ty)
    for (int tx = 0; tx < kSize; ++tx) {
      if (explored(tx, ty)) draw_square(data, out, tx, ty, 0);
      else if (partly_seen(tx, ty)) draw_square(data, out, tx, ty, 1);
    }
  for (const MapPassage& p : passages)
    if (explored(p.tx, p.ty)) draw_passage(out, p);
}

uint32_t CastleMap::hash() const {
  uint32_t h = 2166136261u;
  for (uint8_t b : bits) h = (h ^ b) * 16777619u;
  for (const auto& [stage, seen] : pages)
    for (const auto& [x, y] : seen) h = (h ^ uint32_t(x * 64 + y)) * 16777619u;
  return (h ^ uint32_t(squares)) * 16777619u;
}

int MapScreen::cursor_tick() const {
  const int t = 63 - int(timer & 63);
  return std::clamp((t * t) >> 8, 1, 15);
}

}  // namespace rq
