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

// The original's other form (its UpdateAnim, dra/alu_anim.c): 16-bit
// (duration, picture) pairs. A pair's duration is loaded on the frame it
// starts and counted down from the next; duration 0 jumps back to the pair
// its picture names; 0xFFFF holds the last picture and leaves `timer` at -1.
inline void play_frames16(int& pose, int& timer, int& picture, const uint16_t* pairs) {
  if (timer == 0) {
    timer = pairs[pose * 2];
  } else if (timer > 0 && --timer == 0) {
    const int at = pose + 1;
    const uint16_t duration = pairs[at * 2];
    if (duration == 0xFFFF) {
      timer = -1;
    } else {
      pose = duration == 0 ? pairs[at * 2 + 1] : at;
      timer = pairs[pose * 2];
    }
  }
  picture = pairs[pose * 2 + 1] & 0x1FF;
}

}  // namespace rq
