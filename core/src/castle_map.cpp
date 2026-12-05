#include "requiem/castle_map.h"

#include <algorithm>
#include <fstream>

namespace rq {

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

void CastleMap::build_picture(const CastleMapData& data, std::vector<uint8_t>& out) const {
  out.assign(256 * 256, 0);
  for (int ty = 0; ty < kSize; ++ty)
    for (int tx = 0; tx < kSize; ++tx) {
      if (explored(tx, ty)) draw_square(data, out, tx, ty, 0);
      else if (partly_seen(tx, ty)) draw_square(data, out, tx, ty, 1);
    }
}

uint32_t CastleMap::hash() const {
  uint32_t h = 2166136261u;
  for (uint8_t b : bits) h = (h ^ b) * 16777619u;
  return (h ^ uint32_t(squares)) * 16777619u;
}

int MapScreen::cursor_tick() const {
  const int t = 63 - int(timer & 63);
  return std::clamp((t * t) >> 8, 1, 15);
}

}  // namespace rq
