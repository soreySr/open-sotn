#pragma once
// What flies off a breakable as it breaks: a candelabrum's pieces, which drop
// apart where they stood, roll away from him and burst on the floor; and an
// iron brazier's, which leap, bounce and burst once they have hardly any
// bounce left. Drawing and sound only: nothing in play reads them back, they
// roll dice of their own, and they are not hashed.
//
// Behaviour as the original's EntityBreakable and EntityBreakableDebris
// (sotn-decomp: src/st/e_breakable_with_debris.h, e_breakable_with_lighting.h;
// US), written as our own. Which kinds come apart is the stage's data
// (Game::StageData::BreakableType).
#include <cstdint>
#include <vector>

#include "requiem/enemy.h"
#include "requiem/fixed.h"

namespace rq {

class Framebuffer;
struct Room;

enum class FallsApart : uint8_t { No, TallCandelabrum, ShortCandelabrum, Brazier, TallBrazier };

struct BreakPieces {
  struct Piece {
    bool iron = false;      // a brazier's (else a candelabrum's)
    int part = 0;           // which: candelabrum 0 top, 1 neck, 2 stem; brazier 0-6
    fx x = 0, y = 0, vx = 0, vy = 0;
    int turn = 0, spin = 0;  // 0x1000 a turn, clockwise
    int burst = 0;          // its sound on the floor (0: none)
    bool waits = false;     // it hangs in the air for its first frame
    bool stands = false;    // the tall brazier's foot stays where it is
  };
  // The light a brazier goes out with: a square that grows, then dims.
  struct Flash { int x = 0, y = 0, size = 0, light = 0, wait = 2; };  // unseen while it waits

  std::vector<Piece> pieces;
  std::vector<Enemy> puffs;  // the small explosions beside and after them
  std::vector<Flash> flashes;
  std::vector<int> sounds;   // made in the last step
  uint32_t seed = 0x51C64E6D;

  bool any() const { return !pieces.empty() || !puffs.empty() || !flashes.empty(); }
  void clear() { const uint32_t keep = seed; *this = BreakPieces{}; seed = keep; }
  // The breakable at x, y (room px) comes apart; `away_right`: he stands left of it.
  void fall(FallsApart how, int x, int y, bool away_right, int burst);
  // One frame. `margin`: how much wider the picture is than the original's on
  // each side; what leaves it is dropped.
  void step(const Room& room, int cam_x, int cam_y, int margin);

 private:
  int roll();
  bool step_piece(const Room& room, Piece& p);  // true: it is gone
};

}  // namespace rq
