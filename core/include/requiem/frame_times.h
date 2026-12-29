#pragma once
// Where each picture's time goes, for the debug info over the game: so that a
// slow moment on somebody's own machine tells what caused it.
//
// The front end marks the end of each part of its loop. Two or three lines
// come out: how many pictures a second and what each part takes on average
// over the last second, and the last picture that came late: how long it took,
// in which room, and what took it. A picture is late when the game had to run
// two or more ticks to catch up. When the loop's own work was short all the
// same, it was the screen or the system that waited, and the line says so.
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace rq {

// How long the last Game::render took behind Alucard (the room) and on him,
// the enemies and what lies in front (the figures), in milliseconds.
struct DrawTimes {
  double room = 0, figures = 0;
};
DrawTimes& draw_times();

class FrameTimes {
 public:
  enum Part { GAME, SOUND, DRAW, TOUCH, SCREEN, WAIT, PARTS };

  // A new turn of the loop: the ticks it will run (FramePacer).
  void begin(uint64_t now_ns, int ticks);
  // The time since the last mark went into this part.
  void mark(Part part, uint64_t now_ns);
  // Where the game is, and whether it came into the room this turn.
  void at(const std::string& room, bool entered);
  // The debug info's lines (font.h's letters).
  std::vector<std::string> lines() const;

  int late() const { return late_; }
  // Whether the core was built without optimising (it then draws several
  // times slower).
  static bool slow_build();

 private:
  struct Turn {
    std::array<double, PARTS> ms{};
    DrawTimes draw;
    std::string room;
    bool entered = false;
    double work() const;
  };
  Turn now_, slow_;          // this turn, and the last late one
  double slow_ms_ = 0;
  uint64_t began_ = 0, marked_ = 0, second_ = 0;
  bool started_ = false;
  int late_ = 0;
  // The second being counted, and the last whole one.
  std::array<double, PARTS> sum_{}, mean_{};
  int turns_ = 0, drawn_ = 0, rate_ = 0;
  double worst_ = 0, worst_shown_ = 0;
};

}  // namespace rq
