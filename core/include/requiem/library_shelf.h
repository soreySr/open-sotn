#pragma once
// The Long Library's turning bookcase (room 1; decomp: st/lib/
// first_c_file.c, func_us_801AE8E8). A tall box, 24 px across its ends and
// 64 deep, seen in perspective and turning about its upright. The one with
// parameter 0 can be pushed: it stands in Alucard's way like a wall while
// an end faces him, and after he has leant on it for 96 frames (once, for
// good: the castle remembers it) walking into it spins it, a kick of 0x600
// a frame that wears off; spun hard (more than a turn a frame's 0x1000) it
// spins on more freely. Edge-on it lets him through. The others stand at
// fixed turns, further back, as scenery. A shadow falls to its right, the
// darker the more squarely it faces him.
#include <array>

namespace rq::shelf {

// Its eight corners projected (px from its spot on the floor, room
// scale), and each corner's brightness (0x80 as is).
struct Corners {
  std::array<int, 8> x{}, y{}, shade{};
};
Corners place(int turn, int depth);
// The corners of its face `n` (0, 1 the ends; 2, 3 the sides), in drawing
// order: top left, top right, bottom left, bottom right.
std::array<int, 4> face(int n);
// Which end faces the viewer at this turn (-1: neither; edge-on).
int facing_end(int turn);
// Its parameter's resting turn and how much further back it stands.
int rest_turn(int params);
int set_back(int params);
// The shadow's darkness (0-0x28) at this turn.
int shadow(int turn);

}  // namespace rq::shelf
