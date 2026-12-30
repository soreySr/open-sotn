#pragma once
// A background that scrolls at half the room's speed, made longer.
//
// Such a background is as long as the original's 256 px screen needs. A wider
// picture begins further left while the background, at half speed, stays
// where that screen would have it, so at a room's end the picture shows past
// the background's own: a bare strip of half its extra width on that side.
//
// What is put there is the background's own tiles again. A row goes on from
// another place of its own at which its tiles join the last one as they join
// their own neighbour there; where the picture repeats, as most do, that is
// just the picture going on. Rows above each other come from the same place
// wherever they can.
#include <cstdint>
#include <functional>
#include <vector>

namespace rq {

struct TileLayer {
  std::vector<uint16_t> ids;  // w x h
  int w = 0, h = 0;
};

// `extra` more columns at each side (the layer's column c is then c + extra).
// Its columns `first` to `last` are those the original shows; one beyond them
// is kept if it has a picture and joins on. `tile`: a tile's 256 px, null for none.
TileLayer longer_layer(const std::vector<uint16_t>& ids, int w, int h, int first, int last, int extra,
                       const std::function<const uint32_t*(int)>& tile);

// Such a background can also stop short within itself, where a wall in front
// keeps him, and so the original's screen, away from its end: the last tiles
// have a straight side against nothing, though their rows repeat. Those rows
// go on, by `reach` columns at most, with what follows the same tiles further
// in. What ends in an outline of its own, or only once, stays as it is.
std::vector<uint16_t> mended_rows(const std::vector<uint16_t>& ids, int w, int h, int reach,
                                  const std::function<const uint32_t*(int)>& tile);

}  // namespace rq
