#pragma once
// The Royal Chapel's open sky and the Hippogryph's (decomp: st/e_clouds.h,
// e_background_sky_land.h): the far land along the bottom of the view and
// three layers of clouds that roll toward the viewer, drawn in perspective.
// Display only: nothing here touches play.
#include <cstdint>

namespace rq {

struct ChapelSky {
  bool here = false;    // the room has the sky (a "clouds" object)
  bool night = false;   // over the long staircase: its shade (e_staircase.h) sets a deep blue behind it all
  int anchor_x = 0;     // the clouds object's room x
  uint32_t ticks = 0;   // frames since the room began
};

}  // namespace rq
