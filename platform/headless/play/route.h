#pragma once
// The route: from a new game, with nothing but what a new game has, to the
// way into the reversed castle. Nobody tells the test player the way. From
// each doorway it reaches it works out (planner.h) where he can get to with
// the relics he has, takes what lies there, tries every switch, wall and
// other thing in reach, fights what it meets, and goes out by every way it
// finds, until he looks up at the way there and is taken off. All of it is
// played with real buttons in the real game. What it can't do by itself it is
// helped with, and every help is told: health that never runs out, a
// killing blow to a boss it couldn't beat in a minute, gold at the
// librarian's, and, when it is stuck, being set down on the far side.
#include <string>

#include "check.h"

namespace rq::play {

struct RouteResult {
  bool finished = false;     // he has been taken up to the reversed castle
  int rooms = 0, helps = 0, blows = 0, relics = 0;
  int cleared = 0;           // rooms where the enemies had to be beaten for him to keep to his way
  uint32_t frames = 0;       // played
};
// `notes`: a file to keep a running account in ("" none).
RouteResult play_route(Game& g, const Speed& s, const std::string& notes, const Tell& tell, int from_room = -1);

}  // namespace rq::play
