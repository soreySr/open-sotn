#include "requiem/stage_file.h"

#include <algorithm>

namespace rq {
namespace {

// Reading the program file by the addresses it uses (it loads at kBase).
struct Image {
  const std::vector<uint8_t>& b;
  bool has(uint32_t addr, size_t n) const {
    return addr >= StageFile::kBase && addr - StageFile::kBase + n <= b.size();
  }
  const uint8_t* at(uint32_t addr) const { return b.data() + (addr - StageFile::kBase); }
  uint32_t u32(uint32_t addr) const {
    const uint8_t* p = at(addr);
    return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
  }
  int u16(uint32_t addr) const { const uint8_t* p = at(addr); return p[0] | p[1] << 8; }
  int s16(uint32_t addr) const { return int16_t(uint16_t(u16(addr))); }
};

bool read_layer(const Image& img, uint32_t addr, StageFile::Layer& out) {
  if (!img.has(addr, 16)) return false;
  out.tilemap = img.u32(addr);
  out.tile_set = img.u32(addr + 4);
  const uint32_t packed = img.u32(addr + 8);
  out.left = int(packed & 0x3F);
  out.top = int(packed >> 6 & 0x3F);
  out.right = int(packed >> 12 & 0x3F);
  out.bottom = int(packed >> 18 & 0x3F);
  out.scroll_mode = int(packed >> 24 & 0xF);
  out.hide_on_map = packed >> 28 & 1;
  out.save_room = packed >> 29 & 1;
  out.loading_room = packed >> 30 & 1;
  out.unused_flag = packed >> 31 & 1;
  out.z = img.u16(addr + 12);
  out.flags = img.u16(addr + 14);
  return out.tilemap || out.tile_set || packed || out.z || out.flags;  // all zero: no layer
}

// Where the object layouts' address table is when the header doesn't say
// (word 7 is 0 in some stages, whose code finds it directly): the first run
// of 16 or more addresses that each lead to a placement list's opening
// (-2, -2) entry. The run holds the left-to-right table, then the
// top-to-bottom one; the first comes first.
uint32_t find_layout_table(const Image& img) {
  auto opens_list = [&](uint32_t a) {
    return img.has(a, 10) && img.s16(a) == -2 && img.s16(a + 2) == -2;
  };
  const uint32_t end = StageFile::kBase + uint32_t(img.b.size());
  for (uint32_t a = StageFile::kBase; a + 4 <= end; a += 4) {
    int run = 0;
    while (a + uint32_t(run + 1) * 4 <= end && opens_list(img.u32(a + uint32_t(run) * 4))) ++run;
    if (run >= 16) return a;
    if (run) a += uint32_t(run - 1) * 4;
  }
  return 0;
}

}  // namespace

bool StageFile::parse(const std::vector<uint8_t>& bin, std::string& error) {
  *this = StageFile{};
  const Image img{bin};
  if (!img.has(kBase, 64)) { error = "too short to be a stage's program"; return false; }
  const uint32_t room_table = img.u32(kBase + 16), layers_at = img.u32(kBase + 32);
  uint32_t layouts_at = img.u32(kBase + 28);
  if (!layouts_at) layouts_at = find_layout_table(img);

  // The rooms, until the end marker.
  for (uint32_t a = room_table;; a += 8) {
    if (!img.has(a, 8)) { error = "the room table runs off the file"; return false; }
    const uint8_t* r = img.at(a);
    if (r[0] == 0x40) break;
    Room room;
    room.left = r[0], room.top = r[1], room.right = r[2], room.bottom = r[3];
    room.layers = r[4], room.tile_set = r[5], room.gfx = r[6], room.layout = r[7];
    rooms.push_back(room);
    if (rooms.size() > 512) { error = "no end to the room table"; return false; }
  }

  // Layer sets: as many as the rooms use.
  int sets = 0, lists = 0;
  for (const Room& r : rooms)
    if (r.is_room()) {
      sets = std::max(sets, r.layers + 1);
      lists = std::max(lists, r.layout + 1);
    }
  for (int i = 0; i < sets; ++i) {
    const uint32_t entry = layers_at + uint32_t(i) * 8;
    if (!img.has(entry, 8)) { error = "the layer table runs off the file"; return false; }
    LayerSet set;
    const uint32_t fg = img.u32(entry), bg = img.u32(entry + 4);
    set.has_fg = fg && read_layer(img, fg, set.fg);
    set.has_bg = bg && read_layer(img, bg, set.bg);
    for (const Layer* l : {set.has_fg ? &set.fg : nullptr, set.has_bg ? &set.bg : nullptr}) {
      if (!l) continue;
      if (l->tilemap && !tilemaps.count(l->tilemap)) {
        const size_t n = size_t(l->width()) * size_t(l->height());
        if (!img.has(l->tilemap, n * 2)) { error = "a tilemap runs off the file"; return false; }
        std::vector<uint16_t> t(n);
        for (size_t k = 0; k < n; ++k) t[k] = uint16_t(img.u16(l->tilemap + uint32_t(k) * 2));
        tilemaps[l->tilemap] = std::move(t);
      }
      if (l->tile_set && !tile_sets.count(l->tile_set)) {
        if (!img.has(l->tile_set, 16)) { error = "a tile set runs off the file"; return false; }
        TileSet ts;
        std::vector<uint8_t>* parts[4] = {&ts.pictures, &ts.pages, &ts.palettes, &ts.collisions};
        const uint32_t first = img.u32(l->tile_set), second = img.u32(l->tile_set + 4);
        const uint32_t length = second > first && second - first <= 4096 ? second - first : 4096;
        for (int k = 0; k < 4; ++k) {
          const uint32_t p = img.u32(l->tile_set + uint32_t(k) * 4);
          if (!img.has(p, length)) { error = "a tile set's table runs off the file"; return false; }
          parts[k]->assign(img.at(p), img.at(p) + length);
        }
        tile_sets[l->tile_set] = ts;
      }
    }
    layer_sets.push_back(set);
  }

  // Object layouts: each list from its first entry after the (-2, -2)
  // marker to the (-1, -1) one.
  for (int i = 0; i < lists; ++i) {
    const uint32_t entry = layouts_at + uint32_t(i) * 4;
    if (!img.has(entry, 4)) { error = "the layout table runs off the file"; return false; }
    std::vector<Placement> list;
    for (uint32_t a = img.u32(entry);; a += 10) {
      if (!img.has(a, 10)) { error = "an object layout runs off the file"; return false; }
      const int x = img.s16(a), y = img.s16(a + 2);
      if (x == -2 && y == -2) continue;
      if (x == -1 && y == -1) break;
      Placement p;
      p.x = x;
      p.y = y;
      const int type = img.u16(a + 4);
      p.type = type & 0xFF;
      p.spawn_flags = type >> 8;
      p.slot = img.at(a)[6];
      p.spawn_id = img.at(a)[7];
      p.params = img.u16(a + 8);
      list.push_back(p);
      if (list.size() > 1024) { error = "no end to an object layout"; return false; }
    }
    layouts.push_back(std::move(list));
  }
  return true;
}

int StageFile::bank_with_object(int type, int asked) const {
  for (const Room& r : rooms) {
    if (!r.is_room() || r.gfx <= 0 || r.layout < 0 || size_t(r.layout) >= layouts.size()) continue;
    for (const Placement& p : layouts[size_t(r.layout)])
      if (p.type == type && (!asked || (p.params & asked))) return r.gfx - 1;
  }
  return -1;
}

}  // namespace rq
