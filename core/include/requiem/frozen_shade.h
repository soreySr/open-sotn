// The Frozen Shade (the Underground Caverns' ice ghost) and its pieces:
// the turning ice crystal it becomes before it blows its icy wind, the wind's
// flakes, the icicles it calls up, and its body melting away when beaten.
// The original draws all of these as shaded polygons rather than pictures, so
// the shapes are worked out here, from the game's own tables, for both the
// behaviour (where the wind's flakes hurt) and the renderer.
#pragma once

#include <cstdint>
#include <vector>

namespace rq {

struct Enemy;
struct EnemyContext;

void update_frozen_shade_entity(Enemy& e, EnemyContext& c);

// One flat-coloured four-cornered polygon (corners 0 1 / 2 3, as the
// PlayStation's quads), in room pixels, added in over what is behind.
struct ShadePolygon {
  int x[4] = {}, y[4] = {};
  uint8_t r = 0, g = 0, b = 0;
};

// What the shade or one of its icicles shows besides its picture.
void frozen_shade_polygons(const Enemy& e, std::vector<ShadePolygon>& out);

// The two slices of its body while it melts (step 4): the upper one is the
// body's picture cut off at `cut`; the lower one is the picture's rows from
// `cut` down to `bottom_v`, stretched between its top edge (top_l..top_r at
// `cut`) and bottom edge (bottom_l..bottom_r at `bottom`), dimming to
// `bottom_shade` (of 0x80) at the bottom. Room pixels; the picture's rows are
// counted from the body's top (`top`).
struct ShadeMelt {
  bool shown = false, upper_shown = false;
  int left = 0, top = 0, cut = 0, bottom = 0;
  int top_l = 0, top_r = 0, bottom_l = 0, bottom_r = 0;
  int cut_v = 0, bottom_v = 0;
  int bottom_shade = 0x80;
};
ShadeMelt frozen_shade_melt(const Enemy& e);

}  // namespace rq
