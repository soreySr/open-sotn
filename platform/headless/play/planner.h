#pragma once
// Where can he get to from here, and which buttons take him there? The
// answer comes from the player's own rules (Player::update) played ahead in
// the room as it stands, a few frames at a time, with every useful press
// tried from every new place: walking, short and full jumps, the second jump,
// dropping through ledges, the high jump, the bat and the mist, as far as his
// relics allow. Nothing here moves the game; the test player (route.h) plays
// the buttons in the real one.
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "requiem/game.h"
#include "requiem/player.h"
#include "requiem/room.h"

namespace rq::play {

struct Exit {
  int dir_x = 0, dir_y = 0;  // the edge he leaves by
  int x = 0, y = 0;          // where he does
  int end = -1;              // for Search::pads
};

struct SearchOptions {
  int step = 8;              // frames between choices
  int most = 40000;          // places looked at, at most
  bool fine = false;         // tell places in the air apart more closely: slower, for tight jumps
  bool tight = false;        // flown a few px at a time: for gaps no higher than the bat
  bool through_spikes = false;
  const Game* in = nullptr;  // whose water holds and carries him
  bool moving = false;       // and whose lifts, gears and gates are played ahead with him: slow
};

class Search {
 public:
  // Cells of 8 px over the room.
  static constexpr int CELL = 8;
  // `goal`, if given, ends the search at the first place it accepts.
  using Goal = std::function<bool(const Player&)>;
  Search(const Room& room, const Relics& relics, const Player& from, const SearchOptions& o = {}, const Goal& goal = {});

  bool reached(int x, int y) const;                 // his middle came through this cell
  // The first place found within `rx`, `ry` px of (x, y); -1: none.
  // `standing`: only where he stands still on the ground.
  int near(int x, int y, int rx, int ry, bool standing = false) const;
  int goal() const { return goal_; }                // where the goal was met; -1
  const std::vector<Exit>& exits() const { return exits_; }
  // The buttons that take him to a place found, a frame each.
  std::vector<uint16_t> pads(int end) const;
  // His middle, by frame, along the same way (to see that he keeps to it).
  std::vector<std::pair<int, int>> path(int end) const;
  // Where on that way he is moved further in one frame than he can go (pushed
  // out of a wall, say), and in what shape.
  std::string leaps(int end) const;
  int places() const { return int(nodes_.size()); }
  const Player& place(int k) const { return nodes_[size_t(k)].p; }
  // By place: whether some way on from it leads out of the room.
  std::vector<uint8_t> leads_out() const;
  bool cut_short() const { return cut_; }

 private:
  struct Node {
    Player p;
    int parent = -1;
    uint8_t act = 0;
    uint8_t frames = 0;
    uint32_t cost = 0;
  };
  bool play(int from, int act, Player& out, int& frames, std::vector<std::pair<int, int>>* path,
            std::vector<uint16_t>* pads);
  uint64_t key(const Player& p) const;
  std::vector<Game::Works> works_;  // by place, if they are played ahead
  Game::Works now_;                 // as the last act left them
  std::vector<uint8_t> tiles_;
  std::vector<Room::Solid> before_; // the frame before, for which way they go

  Room room_;
  Relics relics_;
  SearchOptions opt_;
  std::vector<Node> nodes_;
  std::vector<std::pair<int, int>> joins_;  // steps to a place known already: from, to
  std::vector<uint8_t> cells_;
  std::vector<Exit> exits_;
  int cw_ = 0, ch_ = 0, goal_ = -1;
  bool cut_ = false;
};

// Whether his body fits with his middle at x, y (`grates`: as mist).
bool body_fits(const Room& r, int x, int y, bool grates = false);

// Where he gets to by himself in a room, in by each of its doors with every
// relic and everything opened: looked into only when a check has something to
// tell, to know it from what lies in the emptiness behind the walls.
class Walks {
 public:
  Walks(Game& g, int room);
  enum Answer { No, Yes, Unsure };  // unsure: no door to start from, or more places than were looked at
  Answer near(int x, int y, int rx, int ry) const;
  Answer leaves(int dir_x, int dir_y, int from, int to) const;  // over that edge
  std::vector<std::pair<int, int>> places(int x, int y, int rx, int ry, size_t most) const;
 private:
  std::vector<Search> from_;
  bool cut_ = false;
};

}  // namespace rq::play
