#pragma once
#include <string>

#include "requiem/room.h"

namespace rq {

// The black bars above and below the picture.
//
// The original draws rows 20 to 226 of its 240 while playing (framebuffer.h).
// Its camera stops 4 px short of a room's top and 12 short of its bottom, so
// of a room's own rows it never shows the first 24 and the last 25, and what
// lies there may be a gap or anything at all. Every other row it does show, a
// little further up or down: those are as good at the picture's edge as in its
// middle. So a bar covers the rows never shown and nothing else. It belongs to
// the room and moves with it, as the black beyond a room's sides does: in a
// high room it slides in as the view nears the end.
//
// And where the room's own tiles fill those rows from wall to wall (a ceiling
// of rock that goes on), there is no bar at that end at all. Unless what fills
// them is a coat of one flat colour, there only to be hidden.
constexpr int ROOM_TOP_UNSEEN = 24, ROOM_BOTTOM_UNSEEN = 25;

// Which of a room's two ends its tiles fill.
struct RoomEnds {
  bool top = false, bottom = false;
};
RoomEnds filled_ends(const Room& room);

struct Bars {
  int top = 0, bottom = 0;  // rows of the picture
};
Bars bars_at(const Room& room, const RoomEnds& ends, int cam_y);

// For people: "no3_04: bars top and bottom, 256 high".
std::string bars_line(const Room& room);

}  // namespace rq
