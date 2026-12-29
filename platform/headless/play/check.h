#pragma once
// What the test player's checks share: the findings they send out, and small
// helpers over the game.
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "requiem/game.h"

namespace rq::play {

// One line of the report. Fault: something is wrong. Look: it may be, and
// a person should see. Missed: the test player couldn't check it. Done: a
// count of what was checked and found right.
struct Finding {
  enum Kind : char { Fault = 'F', Look = 'L', Missed = 'M', Done = 'D', Story = 'S' } kind = Fault;
  std::string what;   // the check: "camera", "doors", "enemies", ...
  std::string room;   // its id; empty: all of it
  int x = 0, y = 0;   // room px (0, 0: no one place)
  int count = 1;      // Done: how many
  std::string text;   // in plain words
};
using Tell = std::function<void(const Finding&)>;

// A finding as a line (tabs between), and back.
std::string to_line(const Finding& f);
bool from_line(const std::string& line, Finding& f);

struct Speed {
  bool quick = false;  // the first pass: fewer places, one picture shape
};

// Everything the castle can remember set as if it had all been done: every
// way open, every boss beaten.
void open_everything(Game& g);
// Nothing kills him for this frame.
void keep_alive(Game& g);
// A talk, a scene, a fade or an announcement has hold of the game.
bool held(const Game& g);
// What it is, and where a talk stands, for whoever reads the report.
std::string held_by(const Game& g);
// He is alone with the game: steps until nothing holds it (at most `most`
// frames, tapping Start when a talk can be skipped). False: it never let go.
bool wait_free(Game& g, int most = 1500);
// What to hold on frame k of a wait so that a talk is skipped.
uint16_t skip_talk(const Game& g, int k);
// Remembers the game as it is now: set_down() goes back to it each time, so
// that nothing done before (a relic had, a candle broken) changes a check.
void start_fresh(Game& g);
// Into a room at a place with all he has and has done, as a loaded game.
void put_in(Game& g, int room, int x, int y);
void open_gear_door(Game& g);  // the Clock Tower's secret one, if it is in this room
bool set_down(Game& g, int room, int x, int y, bool all_open);  // puts him in a room at a place; false: he can't be there

int find_room(const Game& g, const std::string& id);
std::string area_name(const std::string& stage);
inline int px(const Game& g) { return fx_floor(g.player().x); }
inline int py(const Game& g) { return fx_floor(g.player().y); }

// The checks of one room. Each starts from a fresh game.
void check_camera(Game& g, int room, const Speed& s, const Tell& tell);
void check_doors(Game& g, int room, const Speed& s, const Tell& tell);
// From every door, wherever he can get to he must be able to get away from.
void check_traps(Game& g, int room, const Speed& s, const Tell& tell);
void check_things(Game& g, int room, const Speed& s, const Tell& tell);
// Everything the engine asks the imported content for: tables, pictures,
// sounds, songs, scripts.
void check_content(Game& g, const Tell& tell);
// And what was asked for while the other checks ran.
struct Asked {
  std::set<std::pair<std::string, int>> sounds;  // stage, effect
  std::set<std::pair<std::string, int>> music;   // stage, song
  std::set<std::string> unknown;                 // room:object, as Game::unknown_objects()
};
Asked& asked();
void note_sounds(Game& g);
void check_asked(Game& g, const Asked& a, const Tell& tell);
void check_same_twice(Game& g, int room, const Tell& tell);
// A talk or a scene that begins as he comes in must let him go again, whether
// Start is never pressed or pressed at any moment of it.
void check_talks(Game& g, int room, const Speed& s, const Tell& tell);

// Openings in a room's edge wide enough for him.
struct Opening { int dir_x = 0, dir_y = 0, from = 0, to = 0; };  // px along the edge
std::vector<Opening> openings(const Room& r);
bool leads_on(const Game& g, const Room& r, const Opening& o);   // a room or another stage lies beyond

// The parts of the castle that hang together with where a game starts (or
// with a thing to take or a candle to break), by where his body fits and what
// lies over each edge. The rest is emptiness between walls that no one can
// get into, and what its edges lead to doesn't matter. Made once, by play();
// until then everything counts.
class Reach {
 public:
  static Reach& known();
  void find(const Game& g);
  // Whether he can come by that opening; keeps only the part he can come by.
  bool trim(int room, Opening& o) const;
  bool here(int room, int x, int y) const;
  // How it is known that one can come there: from what, and through which rooms.
  std::string how(const Game& g, int room, int x, int y) const;
 private:
  static constexpr int CELL = 8;
  struct Map { int w = 0, h = 0; std::vector<uint8_t> fits, had; std::vector<int> step; };
  struct Step { int room, x, y, before; std::string why; };  // (cells)
  std::vector<Map> rooms_;
  std::vector<Step> steps_;
};

}  // namespace rq::play
