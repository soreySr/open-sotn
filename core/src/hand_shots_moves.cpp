// Placeholder until the move pieces are written (hand_shots.h).
#include "hand_shots_internal.h"

namespace rq::shots {

bool step_move(HandShot&, HandShots&, HandContext&) { return false; }
bool start_move(int, int, HandShots&, HandContext&) { return false; }
void swing_effects(const SwingFrame&, HandShots&, HandContext&) {}

}  // namespace rq::shots
