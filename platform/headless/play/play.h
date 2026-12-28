#pragma once
// The test player: `requiem_headless --play DIR` (or --play-quick DIR) with
// the usual content options. It goes through every room that is loaded, tries
// the route from a new game to the way into the reversed castle, and writes
// what it found to DIR/report.txt, in plain words, area by area, with
// pictures of the faults in DIR/pictures. DIR must lie outside the source
// folder: with a disc's content loaded the pictures show the game's art.
#include <functional>
#include <string>
#include <vector>

#include "check.h"

namespace rq::play {

struct PlayOptions {
  std::string out;           // DIR
  Speed speed;
  int workers = 0;           // 0: as many as the machine has
  bool rooms = true, route = true;
  std::string only;          // a stage or a room id: just that
};

// `load` fills a fresh game with the run's content. Returns how many faults
// it found; -1 if it couldn't run.
int play(const std::function<bool(Game&)>& load, const PlayOptions& o, std::string& error);

// The report's text from the findings (for play, and its tests).
std::string report(const std::vector<Finding>& all, const std::string& headline);

}  // namespace rq::play
