#pragma once
#include "requiem/room.h"

namespace rq {

// Beside the Royal Chapel's tall tower the original's room holds a strip of
// stonework, two tiles wide and some eighteen high, that stands in the open
// sky and belongs to nothing. Its own picture reaches the strip's first few
// columns at most; a wider one shows the whole of it.
//
// Takes the pictures of such a strip out of a tower's room (one with tower
// exits and the chapel's clouds): tiles that touch no others, at most two
// across and at least eight high. What he stands on and runs into is left as
// it is. Returns how many tiles went.
int clear_loose_stones(Room& room);

}  // namespace rq
