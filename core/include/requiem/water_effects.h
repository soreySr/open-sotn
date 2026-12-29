#pragma once
// Alucard in the stage's water, following the original's water effect
// (decomp src/st/water_effects.h, entity_splash_water.h,
// entity_water_drop.h). A stage lists its water as areas; the room says
// which of them it has. Each frame: where he stands in them, the push of a
// running one, and what he throws up:
// - a splash as he falls in or jumps out: a sheet of water (28 px wide, cut
//   short against a wall at the area's edge) that shoots up and thins out,
//   with 32 drops;
// - on a slope or where water pours over an edge, eight puffs of spray
//   thrown along it instead;
// - a ripple around him every 8 frames as he wades, or stands in a current,
//   carried along by it.
// The pictures are display only. What they look like comes from the shared
// effect pictures (extras.json) and the water.* game tables.
#include <array>
#include <cstdint>
#include <vector>

#include "requiem/fixed.h"

namespace rq {

// Left, width, slope (an index of water.slopes: 1 px up every so many
// across), top, bottom, the kind of the left and right edges (7 a wall, 1-6
// water pouring down that slope), and the current's push (0x1000 a 16th px).
using WaterArea = std::array<int, 8>;

struct WaterReading {
  bool in = false;
  int depth = 0;               // px under the surface
  int to_left = 0, to_right = 0;  // px to the area's edges
  WaterArea area{};
};

// Something else meeting the water: a boat, a falling rock. A splash of the
// given strength (0 the highest, to 3), or with `wave` a bow wave.
struct WaterMark {
  int x = 0, surface = 0;  // room px
  int strength = 0;
  bool wave = false;
};

class WaterEffects {
 public:
  struct Wader {
    int x = 0, y = 0;     // room px; y the point his depth is taken from
    fx vx = 0, vy = 0;
    int full = 40;        // the depth he is covered at
    bool mist = false, bat = false;
    bool wall_left = false, wall_right = false;
  };
  struct Heard { int id, x; };

  // Which of `count` areas from `first` holds the point.
  static WaterReading read(const std::vector<WaterArea>& areas, int first, int count, int x, int y);

  // How far a strong current carries him in a frame.
  static fx pull(const WaterReading& now, const Wader& w);
  // One frame. Returns how far the current carries him.
  fx update(const WaterReading& now, const Wader& w);
  // Something else's splash or bow wave (the game plays the splash's sound).
  void mark(const WaterMark& m);
  void clear();
  // The surface has moved: what stands on it goes with it.
  void shift(int down);

  std::vector<Heard> sounds;  // this frame's

  struct Sheet {  // a splash or a ripple: columns of water standing on the surface
    bool ripple = false;
    int left = 0, right = 0;        // room px across
    int cut_left = 0;               // columns of the picture lost to the edge
    int lean = 0;                   // a ripple's left foot lower, right foot higher, px
    fx x = 0, base = 0, rise = 0;   // centre, foot, height
    fx vx = 0, vy = 0, slow = 0;
    int area_left = 0, area_right = 0;
    int age = 0, top = 0xFF, foot = 0x80, glow = 0x60;
  };
  struct Puff { fx x = 0, y = 0, vx = 0, vy = 0; int age = 0; };
  struct Drop { fx x = 0, y = 0, vy = 0; int life = 0, light = 0xFF, age = 0; };
  std::vector<Sheet> sheets;
  std::vector<Puff> puffs;
  std::vector<Drop> drops;

 private:
  void throw_up(Sheet sheet, int x, int surface, int strength);
  void break_surface(const WaterReading& at, int x, int surface, bool slower);
  void ripple(const WaterReading& at, const Wader& w, int size);
  void step_pieces();
  int roll(int mask);

  WaterReading last_;
  int last_x_ = 0, last_y_ = 0;
  bool seen_ = false;
  int wait_ = 0;
  uint32_t seed_ = 0x9E3779B9u;
};

}  // namespace rq
