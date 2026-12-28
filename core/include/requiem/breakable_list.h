#pragma once
// Every breakable placed in the loaded rooms, by room, with what the stage's
// data makes of it: its kind, what it gives, whether its picture was imported.
// The rooms' lists are only on the disc, so this is how to find where a kind
// stands (`requiem_headless --list-breakables`).
#include <string>
#include <vector>

namespace rq {

class Game;

struct BreakableList {
  struct Spot {
    std::string room;
    int object = 0, x = 0, y = 0;
    int kind = 0;                      // its parameters' top four bits
    int holds = 0;                     // and the rest: what it lets go with the Cube of Zoe
    int prize = -1;                    // the stage's own it gives (-1: none)
    std::string what, gives, trouble;  // in words; trouble: empty when all is there
  };
  std::vector<Spot> spots;             // kinds 1 and up, and any candle table
  std::vector<std::string> plain;      // "no1: 41 of kind 0", a stage each
};

BreakableList list_breakables(const Game& game);
// The same as lines of text.
std::vector<std::string> breakable_lines(const BreakableList& list);

}  // namespace rq
