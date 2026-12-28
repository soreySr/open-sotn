#pragma once
// A walk over every room for the castle map's sake: in each map square of
// each room Alucard is stood wherever there is open space, a frame is played,
// and the square must be marked, on the right map, and nothing else with it.
// Then all of it is saved to a file, read back, and loaded in every room (the
// save rooms as the coffin saves them), where nothing may be missing. Used by
// the tests and by `requiem_headless --check-map`, which runs it on whatever
// rooms are loaded, the disc's included.
#include <string>
#include <vector>

namespace rq {

class Game;

struct MapCheck {
  int rooms = 0, hidden = 0;    // rooms looked at; of these, off every map
  int squares = 0;              // the castle's squares he can stand in
  int page_squares = 0;         // those on a stage's own page
  int loads = 0;                // rooms the saved map was loaded in
  std::vector<std::string> faults;  // what is wrong
  std::vector<std::string> notes;   // worth a look: squares without a drawing, or all stone
  bool ok() const { return faults.empty(); }
};

// `game` has its rooms loaded and no title screen open; its progress is lost.
// `save_dir`: a folder for the one save file.
MapCheck check_map(Game& game, const std::string& save_dir);

}  // namespace rq
