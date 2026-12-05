#pragma once
// The game's animations are lists of (duration, picture) pairs. A duration
// of 0 sends the animation back to its first pair; 0xFF holds it where it
// is. Imported from the disc as game tables (game_tables.h).
#include <cstdint>

namespace rq {

// One frame of such an animation. `next` is the pair to read next, `timer`
// the frames left of the current pair, `picture` the picture shown.
// Returns 1 while it plays (0x81 on a frame where a new pair begins), and 0
// on the frame it wraps round or once it is held. (The original's
// AnimateEntity behaves the same.)
inline int play_pairs(int& next, int& timer, int& picture, const uint8_t* pairs) {
  bool began = false;
  if (timer == 0) {
    const uint8_t duration = pairs[next * 2];
    if (duration == 0xFF) return 0;
    const bool wraps = duration == 0;
    const int pair = wraps ? 0 : next;
    timer = pairs[pair * 2];
    picture = pairs[pair * 2 + 1];
    next = pair + 1;
    if (wraps) return 0;  // the first pair shows from the next frame
    began = true;
  }
  --timer;
  picture = pairs[next * 2 - 1];
  return began ? 0x81 : 1;
}

}  // namespace rq
