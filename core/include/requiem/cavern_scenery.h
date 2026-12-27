#pragma once
// The Underground Caverns' water scenery (decomp src/st/cavern_bg_effects.h,
// the stage's object types 0x1C-0x2C and 0x50): the tint and shimmering
// surface of its pools, waterfalls near and far, the spray and bubbles where
// they land, the distant columns and the light behind the cave's gaps, the
// passage hidden in the dark at the foot of the great fall, and the roar.
//
// A room's objects only say which of these it has; where they lie is in the
// cavern.* game tables. Nothing here touches the player: it is picture and
// sound. State is in cavern_scenery.cpp, drawing in render_caverns.cpp.
#include <cstdint>
#include <vector>

#include "requiem/room.h"

namespace rq {

struct CavernScenery {
  enum Kind : uint8_t {
    Surface, Tint, Window, Columns, Threads, NearFall, GreatFall, Mist, PoolBubbles, PoolSpray, Lip, Foam,
    Pouring, PourBubbles, PourSpray, FrontFalls, DarkPassage, Roar,
    None
  };
  static Kind kind_of(const std::string& object_name);

  struct Piece { Kind kind = None; int x = 0, y = 0, params = 0; };
  struct Speck {  // a square of grey: a bubble, a drop, foam
    int z = 0, size = 2, shade = 0x80, fade = 0, life = 0;
    double x = 0, y = 0, vx = 0, vy = 0, ax = 0, ay = 0;
  };
  struct Puff { int x = 0, foot = 0, top = 0, lit_top = 0xFF, lit_foot = 0x80; };

  std::vector<Piece> pieces;
  std::vector<Speck> specks;
  std::vector<Puff> puffs;
  int ticks = 0;      // frames in this room
  int flutter = 0;    // where two surfaces meet at a fall, this frame's shift of the edge
  int alcove = 0;     // how far room 22's alcove has flooded (Mechanisms::alcove_water)
  bool has(Kind k) const;

  // Into a room: takes its objects.
  void enter(const Room& room);
  void update();
  // The leak by room 22's water box, on or stopped, and the alcove's water.
  void set_alcove(bool leaking, int height);

  // How loud the great fall is where the player stands (0-127) and from
  // which side (-8 left .. 8 right); false in a room that says nothing.
  bool roar(int player_x, int cam_y, int& volume, int& pan) const;

 private:
  uint32_t seed_ = 0x51F15EEDu;
  int roll(int below);
  void bubbles(int count, int x, int width, int step, int y);
  void spray(int x, int y);
};

// The foreground colour the caverns' solid rock is drawn in.
constexpr int kCavernRock[3] = {0x10, 0x10, 0};

}  // namespace rq
