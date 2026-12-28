#pragma once
// A map page for a stage that lies off the castle's own map (a pack's stage
// with "own_map": true). Requiem's own addition: the castle map's picture is
// the disc's, 64 squares each way, and has no room for such a stage. The page
// is made from the stage's rooms, in the castle map's own manner (4 px a
// square, walls between rooms with a gap where a doorway leads through,
// colours by the same palette), with the stage set in the middle.
#include <cstdint>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "requiem/content_pack.h"
#include "requiem/room.h"

namespace rq {

// What to add to a room's map square to find its square on the page.
struct StagePage { int x = 0, y = 0; };

// The page (256 x 256 colour indices, as CastleMap::build_picture's) with the
// squares in `seen` drawn, for `stage`'s rooms in `world`; `ways_out` are the
// squares that lead to other stages.
StagePage build_stage_page(const std::vector<Room>& world, const std::string& stage,
                           const std::set<std::pair<int, int>>& seen, const std::vector<StageTeleport>& ways_out,
                           std::vector<uint8_t>& out);

}  // namespace rq
