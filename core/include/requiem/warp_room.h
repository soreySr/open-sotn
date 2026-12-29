#pragma once
// The warp rooms (stage "wrp", room object "warp"), whose dais carries
// Alucard from one to the next. Behaviour as the original's
// EntityWarpRoom and EntityWarpSmallRocks (decomp: src/st/wrp/warp.c).
//
// - Five rooms, in the order of the disc's table: Castle Entrance, Abandoned
//   Mine, Outer Wall, Castle Keep, Olrox's Quarters. The object's parameter
//   says which this is. Coming in opens it for good, and the Entrance's with
//   it (CastleFlags::warps, a bit each).
// - Standing on the middle of the dais and pressing up: his buttons and the
//   pause are held, he sinks behind the scenery and a light over the glow
//   whitens him, 2 a frame. Past 96 the rocks fly, the bang sounds and the
//   whole picture whitens too; once it is full he goes to the next open room
//   in order, round to the first, at the same place in it.
// - Arriving on the dais (x 96 to 160, however he came): the picture starts
//   white and clears 4 a frame, his buttons held until it has.
// - The glow: sixteen wedges round the middle, their colours running round
//   and the whole of it swelling and dimming.
// - 32 small rocks lie on the dais. As he leaves each waits up to 63 frames,
//   shoots up and is drawn into the middle; as he arrives they hang in the
//   air, then fall back with a rattle.
// - The original is silent here. Ours goes on with the area's song at a save
//   room's half volume (the owner's wish; Game::warp_area).
#include <array>
#include <cstdint>
#include <vector>

#include "requiem/combat.h"
#include "requiem/fixed.h"
#include "requiem/room.h"

namespace rq {

struct WarpRoom {
  static constexpr int kRooms = 5;
  static constexpr int kGlowZ = 0x40;   // behind the room's tiles (0x60), before its background
  static constexpr int kWedges = 16, kRadius = 0x40;

  enum class Phase : uint8_t { Idle, Lighting, Whitening, Leaving, Arriving };
  struct Rock {
    enum State : uint8_t { Lying, Waiting, Rising, Pulled, Hanging, Falling, Gone };
    State state = Lying;
    fx x = 0, y = 0, vx = 0, vy = 0;
    int turn = 0, size = 0x100, frame = 1, wait = 0;
  };
  // What the game has to do about it this frame.
  struct Events {
    bool go = false;          // on to the next room
    bool bang = false;        // the warp's sound
    std::vector<std::array<int, 2>> rattles;  // rocks landing: where, room px
  };

  bool active = false;
  Phase phase = Phase::Idle;
  int number = 0;            // which of the five
  int x = 0, y = 0;          // the glow's middle
  int light = 0;             // the light over the glow
  int veil = 0;              // and over the whole picture, 0-0xF8
  int pulse = 0;             // the glow's swell, 0x1000 a round
  int turning = 0;           // how far its colours have run
  std::vector<Rock> rocks;

  bool holds_player() const { return active && phase != Phase::Idle; }
  bool player_behind() const { return active && phase != Phase::Idle && phase != Phase::Arriving; }

  // Into a room: finds its object, if it has one.
  void enter(const Room& room, int player_x);
  // The bits it opens.
  uint8_t opens() const { return active ? uint8_t(1u | 1u << number) : 0; }
  // One frame. `body`: the player's hurtbox; `calls`: he is standing ready
  // and has just pressed up; `cam_y`: the picture's top.
  Events update(const Rect& body, bool calls, int cam_y);
  // The stage each of the five belongs to, by its number.
  static const char* area(int number);
  // The next open room after this one, going round.
  int next(uint8_t open) const;
  // Its square on the castle map, from the disc's table; false without it.
  static bool square(int which, int& map_x, int& map_y);
  uint64_t hash() const;

 private:
  bool stirred_ = false;     // the rocks are off the ground
  uint32_t seed_ = 0x2545F491u;
  int roll();
  void update_rock(Rock& r, int cam_y, Events& out);
};

}  // namespace rq
