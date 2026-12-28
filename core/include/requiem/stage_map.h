#pragma once
// A map page for a stage that lies off the castle's own map (a pack's stage
// with "own_map": true). Requiem's own addition: the castle map's picture is
// the disc's, 64 squares each way, and has no room for such a stage. The page
// is made from the stage's rooms, in the castle map's own manner (4 px a
// square, walls between rooms with a gap where a doorway leads through,
// colours by the same palette), with the stage set in the middle.
//
// A stage can be joined to the castle's map instead ("map_shift"): the same
// drawing, laid beside or over the castle's picture, which is made wider for
// it. Its squares stay apart in the save and in the count of rooms.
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

// The part of the map a picture shows, in squares across (all 64 down).
struct MapSpan {
  int left = 0, right = 64;
  bool wide() const { return left < 0 || right > 64; }
  int width() const { return (right - left) * 4 + (right > 64); }  // px (the last square's right wall too)
};

// Draws `stage`'s explored squares onto the castle's picture `pic`, which
// shows `span`, widening both where the stage reaches past it. (dx, dy): from
// the stage's squares to the castle's.
void join_stage(const std::vector<Room>& world, const std::string& stage, const std::set<std::pair<int, int>>& seen,
                const std::vector<StageTeleport>& ways_out, int dx, int dy, std::vector<uint8_t>& pic, MapSpan& span);

// Where the picture goes on a screen `view` px wide: its left edge. The
// castle in the middle as the original has it; a wider picture in the middle
// if it fits, else as near to that as shows his square (map square `at`).
int map_place(const MapSpan& span, int view, int at);

}  // namespace rq
