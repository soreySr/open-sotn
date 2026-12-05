#pragma once
// The castle's main door in the Castle Entrance's first room (room object
// "castle_door"), following the original (sotn-decomp: e_castle_door.h,
// EntityCastleDoor). Our own implementation of its rules:
//
// - During the opening (before the opening is over), it starts wide open:
//   the doorway's eight tiles are swapped for passable ones (the room's
//   "door_open" swap) and the door stands turned away (-0x380 of a 4096
//   turn). That also marks the opening as over. The door then swings shut by
//   0x10 a frame (57 frames, until past 0) and, once shut, puts the solid tiles back (the
//   "door_shut" swap).
// - Once the opening is over, it is simply shut.
// - It is drawn as a slab 16 px wide, 128 tall and 52 deep (front face and
//   two sides), turned about its hinge and seen in perspective (screen
//   distance 0x300, 0x334 deep), at priority 0x6A: in front of the room's
//   tiles, behind the player. Faces turned away are not drawn.
//
// ASSUMED: the original lights the faces with the PlayStation's lighting
// unit; here the front face is drawn as is and the sides a little darker.
// Not done: the slam sound.
#include "requiem/framebuffer.h"

namespace rq {

struct Room;
struct ScenePages;

struct CastleDoor {
  bool active = false;
  int x = 0, y = 0;  // room px (the hinge's foot)
  int step = 0;      // 0 starting, 1 opening, 4 swinging shut, 5 shut at once, 6 shut
  int angle = 0;     // 0 shut, -0x380 open

  // One frame. Swaps the room's doorway tiles; sets `opening_over` when the
  // door opens, as the original does.
  void update(Room& room, bool& opening_over);
};

void draw_castle_door(Framebuffer& fb, const ScenePages& pages, const CastleDoor& d, int cam_x, int cam_y);

}  // namespace rq
