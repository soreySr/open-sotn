#pragma once
// The red doors between areas (room object "red_door"), following the
// original's EntityRedDoor (sotn-decomp: src/st/e_red_door.h). Our own
// implementation of its rules.
//
// - Parameter: bit 0x100 clear, the door opens to the left (it stands in a
//   room's left edge and leads left); set, to the right. The low byte picks
//   the row of the stage's red door tile table: four tiles for its doorway
//   shut, four open (written as room swaps by import_rooms.cpp); bit 0x10
//   aside (see `inner`).
// - The door sits 31 px below its object and 4 px in from it (away from the
//   way it opens).
//   While closed it fills the four tiles stacked from 24 px above it with
//   solid wall, so the doorway is blocked; while open they are clear.
// - Closed (step 1): when the player walks (the plain walking state) toward
//   it, facing the way it opens, within 24 px across and 32 px up or down,
//   it plays its opening sound (volume 0x60, panned 6 toward its side),
//   locks the player's input and swings open: 0x20 a frame through a quarter
//   turn (32 frames). Then (step 3) it holds the walk toward its side until the
//   player has passed through and the room changes.
// - On the far side, a door that spawns with the player already within reach
//   starts open (step 4) and walks the player away from itself until out of
//   reach, then (step 5) swings shut at the same speed with the player's
//   input still locked, plays its closing sound and waits again. The door itself never changes room or fades:
//   walking out of the room's edge does that.
//
// Pictures: the doorway's tiles as above, and the leaf as the original's
// shaded quads from texture page 0x1F, palette 0x198 (import_extras.cpp
// → red_door.isprites; drawn behind the player, render.cpp draw_red_door):
// its edge (u 177-183, 6 px wide edge-on) and, as it turns, its face
// (u 136-168), the face growing to 32 px when open. Without the picture a
// plain stand-in is drawn.
// Shut and waiting, the leaf's quads are hidden and the entity's own picture
// shows instead (DRA set 7 frame 1: the door edge-on inside a glowing red
// outline, converted as frame 2 of red_door.isprites); it goes as the door
// starts to open and comes back once it has shut, as the original's
// animCurFrame does. Angles are the original's (0x1000 a full turn): shut at
// ROT(270), open at ROT(360) or ROT(180).
#include <cstdint>

namespace rq {

struct Player;
struct Room;

struct RedDoor {
  enum Step : uint8_t { Closed = 1, Opening = 2, PassThrough = 3, PushOut = 4, Closing = 5 };
  static constexpr int kReachX = 24, kReachY = 32;  // ASSUMED the US release's 24 (later builds use 16)
  static constexpr int kTurnSpeed = 0x20;            // per frame, 0x1000 a full turn
  static constexpr int kClosedAngle = 0xC00;         // ROT(270): edge-on
  int glow = 0;         // frames, for the sealed door's glow (the red outline's colours are cycled by palette_anims.h)
  int object = -1;      // index in the room's object list
  int x = 0, y = 0;     // room px (the door's own position, after the offsets)
  bool opens_right = false;
  // The Alchemy Laboratory's sealed door (decomp: st/e_sealed_door.h): the
  // same swing, cut from texture page 0x15 with palettes 0x232/0x233, and
  // shut until the Jewel of Open is active. Without it, walking into the door
  // once shows "Magically sealed" (once per visit: the entity's flag).
  // Shut, its edge stands solid in the doorway with a blue glow added over it.
  bool sealed = false;
  // A sealed door may stand in the middle of its room: he opens it from either
  // side, is walked past it, and it shuts behind him. (Not Olrox's, which is
  // built like the red ones and asks for no jewel.)
  bool both_ways = false;
  bool to_right = false;  // the way he is let through this time
  // The Outer Wall's door to its warp room (parameter bit 0x10; decomp:
  // st/no1/e_red_door.c) stands a screen inside its room, in the tower's own
  // wall: he and the leaf pass behind the scenery, the wall's column beside
  // it opens with it, and the room ends there while he is let through.
  bool inner = false;
  int wall_x() const { return tile_x() * 16; }  // where the room ends then
  bool unlocked = true;  // set by the game each frame: the Jewel of Open is on
  bool told = false;     // the message was shown this visit
  bool notice = false;   // show the message this frame
  int step = Closed;
  int angle = kClosedAngle;
  uint16_t pad = 0;     // the buttons the door holds for the player while it controls him
  int sound = 0, pan = 0;  // a sound this frame (effect id), 0: none
  mutable bool tiles_shown_open = false, tiles_written = false;
  // Opened from the other side by a cutscene's actor (the laboratory's
  // visitor, maria_scene.h): it swings open and stays open without touching
  // the player's input, until the actor has it swing shut.
  bool by_actor = false;
  void actor_open() { if (step == Closed) { by_actor = true; step = Opening; } }
  void actor_close() { if (by_actor && step == PassThrough) step = Closing; }

  // The door for room object `object` (params from the room), opened at once
  // if the player is already within reach (arriving through it).
  static RedDoor make(int object, int obj_x, int obj_y, int params, const Player& p);
  // Input stays locked from the moment it starts opening until it has shut
  // again (the original keeps renewing its input lock, 4 frames at a time
  // while it shuts).
  bool passing_right() const { return both_ways ? to_right : opens_right; }
  bool controls_player() const { return step != Closed && !by_actor; }
  bool within_reach(const Player& p) const;
  // One frame, after the player has moved: steps the door and writes its
  // wall into the room's collision.
  void update(const Player& p, Room& room);
  void write_wall(Room& room) const;
  int tile_x() const;  // the doorway's column
  int tile_y() const;  // its top tile (24 px above the door)
  bool open() const { return step == PassThrough || step == PushOut; }
  int open_angle() const { return opens_right ? 0x800 : 0x1000; }  // ROT(180) / ROT(360)
};

}  // namespace rq
