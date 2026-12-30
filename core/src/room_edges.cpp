// See room_edges.h.
#include "requiem/room_edges.h"

#include <algorithm>
#include <map>

#include "requiem/collision.h"
#include "requiem/framebuffer.h"

namespace rq {

namespace {

constexpr int kCameraTop = 4, kCameraBottom = 12;  // how near the camera comes to a room's ends

// A pixel that hides what is behind it: solid, or one with the blend bit in a
// layer that doesn't blend.
bool hides(uint32_t c, int flags) { return (c >> 24) == 0xFF || ((c >> 24) && !(flags & layer::SEMI_TRANS)); }

bool layer_hides(const Room& r, const std::vector<uint16_t>& ids, int w, int h, int flags, int x, int y) {
  const int tx = x / TILE_SIZE, ty = y / TILE_SIZE;
  if (ids.empty() || tx >= w || ty >= h) return false;
  const uint32_t* t = r.tiles->tile(ids[size_t(ty) * size_t(w) + size_t(tx)]);
  return t && hides(t[(y % TILE_SIZE) * TILE_SIZE + x % TILE_SIZE], flags);
}

// Scenery that stands between the background and the room's tiles. Like the
// trees at the castle's gate it need not reach the rows never shown, whatever
// the background does there.
bool scenery_between(const Room& r) {
  for (const Room::Object& o : r.objects)
    for (const char* s : {"tree", "bush", "pine", "cloud", "sky"})
      if (o.name.find(s) != std::string::npos) return true;
  return false;
}

bool rows_filled(const Room& r, int from, int to) {
  if (!r.has_art()) {  // drawn from its collision: rock fills
    for (int ty = from / TILE_SIZE; ty <= (to - 1) / TILE_SIZE; ++ty)
      for (int tx = 0; tx < r.width; ++tx)
        if (r.code(tx, ty) != col::BLOCK) return false;
    return true;
  }
  // A background that goes along with the room is as good as its tiles.
  const bool wall = r.bg_scroll_mode == 1 && !(r.bg_flags & (layer::WRAP_BG | layer::WRAP_WHOLE)) && !scenery_between(r);
  for (int y = from; y < to; ++y)
    for (int x = 0; x < r.pixel_width(); ++x)
      if (!layer_hides(r, r.fg, r.width, r.height, r.fg_flags, x, y) &&
          !(wall && layer_hides(r, r.bg, r.bg_width, r.bg_height, r.bg_flags, x, y)))
        return false;
  return true;
}

// A flat strip at the room's very edge, a coat of one colour under the last
// real stones (the library's halls): put there to be covered, not looked at.
// It is one tile deep: what goes on into the room belongs to it. Stone that goes dark to its last tile is as flat but near black, and does no harm.
bool painted_over(const Room& r, int ty, int inward) {
  constexpr int NEAR_BLACK = 0x20, MOST = 9, OF = 10;  // (a pillar may break the strip)
  if (!r.has_art() || r.height < 2) return false;
  std::map<uint32_t, int> cells;  // by colour
  for (int tx = 0; tx < r.width; ++tx) {
    const uint16_t id = r.fg[size_t(ty) * size_t(r.width) + size_t(tx)];
    const uint32_t* t = r.tiles->tile(id);
    if (id == r.fg[size_t(ty + inward) * size_t(r.width) + size_t(tx)]) continue;
    if (t && (t[0] >> 24) && std::all_of(t, t + TILE_SIZE * TILE_SIZE, [&](uint32_t c) { return c == t[0]; })) ++cells[t[0]];
  }
  return std::any_of(cells.begin(), cells.end(), [&](const auto& c) {
    return std::max({red(c.first), green(c.first), blue(c.first)}) > NEAR_BLACK && c.second * OF >= r.width * MOST;
  });
}

}  // namespace

RoomEnds filled_ends(const Room& r) {
  const int h = r.pixel_height();
  if (h < SCREEN_H || r.width <= 0) return {};
  // Only the rows the camera can bring into the picture count.
  const bool camera_stops = h >= 256;
  return {!painted_over(r, 0, 1) && rows_filled(r, camera_stops ? kCameraTop : 0, ROOM_TOP_UNSEEN),
          !painted_over(r, r.height - 1, -1) && rows_filled(r, h - ROOM_BOTTOM_UNSEEN, camera_stops ? h - kCameraBottom : h)};
}

Bars bars_at(const Room& r, const RoomEnds& ends, int cam_y) {
  Bars b;
  if (!ends.top) b.top = std::clamp(ROOM_TOP_UNSEEN - cam_y, 0, PLAY_TOP);
  if (!ends.bottom) b.bottom = std::clamp(cam_y + SCREEN_H - (r.pixel_height() - ROOM_BOTTOM_UNSEEN), 0, SCREEN_H - PLAY_BOTTOM);
  return b;
}

std::string bars_line(const Room& r) {
  const RoomEnds e = filled_ends(r);
  const char* what = e.top && e.bottom ? "no bars" : e.top ? "a bar at the bottom" : e.bottom ? "a bar at the top" : "bars at both ends";
  return r.id + ": " + what + ", " + std::to_string(r.pixel_width()) + " x " + std::to_string(r.pixel_height()) +
         (r.pixel_height() > 256 ? " (none in between)" : "");
}

}  // namespace rq
