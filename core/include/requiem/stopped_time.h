// The stopwatch and the enemies (behaviour as the original's; decomp:
// src/st/st_update.h). Time held, an enemy stands still, but one that is
// beaten dies at once and as always: it, whatever was part of it (its weapon,
// its limbs) and all that its death throws out go on to their end. Its flash
// and its stun run out as well. A few the stopwatch doesn't hold, or only slows
// to a quarter of their pace: the disc's enemy table tells which.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "requiem/enemy.h"

namespace rq {

// It has a life of its own: not a part, a weapon, a shot or a piece of another.
bool lives_by_itself(EnemyKind k);

class StoppedTime {
 public:
  // Once a frame, before any of them moves: sets loose what belongs to the
  // beaten, and notes which of the living move this frame (`clock`: the
  // game's frame count).
  void look(std::vector<Enemy>& all, uint32_t clock);
  // Whether this one moves this frame.
  bool moves(const Enemy& e, const std::vector<Enemy>& all) const;
  // What a dying one threw out as it moved (`made` from `from` on).
  static void made_by(const Enemy& maker, std::vector<Enemy>& made, size_t from);

 private:
  bool moves_alive(const Enemy& e) const;
  bool beat_ = false;
  std::vector<size_t> movers_;
};

}  // namespace rq
