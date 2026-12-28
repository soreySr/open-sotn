#pragma once
// The Catacombs' scenery (decomp src/st/cat: e_lava.c, e_lava_glow.c,
// e_cavern_background.c, unk_3B4CC.c, e_spikes.c's darkness, unk_3ACF4.c,
// unk_3872C.c, unk_38AD0.c): the lake of lava with its embers, glow and the
// shadows it casts, the cavern behind it, and the spike room in the dark,
// where only the bat's echo shows the way until its switch lights it.
//
// It is all picture: nothing here touches the player. State is in
// catacombs_scenery.cpp, drawing in render_catacombs.cpp.
#include <array>
#include <cstdint>
#include <vector>

#include "requiem/fixed.h"
#include "requiem/room.h"
#include "requiem/sprites.h"

namespace rq {

struct CatacombsScenery {
  // The lava's surface: a crest every 32 px across the room. Each sways to
  // and fro, and every few seconds a swell runs along them.
  struct Crest {
    int sway = 0;       // -0x10..0x10, how far its near end leans (of a 4096 turn)
    bool growing = false;
    bool swelling = false;
    fx lift = 0, speed = 0;  // the swell: how far up (below 0) and how fast
  };
  static constexpr int kCrest = 32, kBefore = 8;  // so many of them left of the room
  static int crest_x(int k) { return (k - kBefore) * kCrest + 0x10; }

  struct Ember { int x = 0, y = 0, slowness = 2, fades_at = 0, heat = 0; };  // on the screen

  // An echo running out from the bat, bounced back by the first wall it
  // meets: a ribbon of light through 17 points.
  static constexpr int kPoints = 17;
  struct Echo {
    int age = 0, light = 0;
    bool left = false, fading = false;
    bool behind = false;     // each cry sends two: one before the room's tiles, one behind them
    fx stride = 0;
    int swell = 0x100;
    std::array<int, kPoints> x{}, y{}, half{};  // room px, half its height there
    std::array<int, kPoints> turn{};            // where its colours are in their round
  };

  bool lake = false;         // a lake of lava: solid, with embers, a glow and shadows
  bool pool = false;         // the Discus Lord's: see-through, a sheet before him and one behind
  bool cavern = false;       // the cavern's walls behind
  bool spikes = false;       // the spike room
  bool lit = false;          // its light is on
  int surface = 0;           // the lava's height, room px
  std::vector<Crest> crests[2];  // before, behind
  std::vector<Ember> embers;
  std::vector<Echo> echoes;
  int dark = 0x68;           // how much the dark takes away
  int glow = 0;              // the lit spike room's backdrop coming up, to 0x80
  int ticks = 0;

  bool here() const { return lake || pool || cavern || spikes; }
  bool in_the_dark() const { return spikes && !lit; }
  // The colours of the spikes' pieces in the spike room, lit or dark, put in
  // the stage's palettes.
  void colour(PaletteTable& palettes) const;
  // Which of the stage's tile states to draw (rooms.json tile_states); -1 none.
  int tile_state() const;

  void enter(const Room& room, bool lights_on);
  struct Eyes { int cam_x = 0, view_w = 0, player_x = 0, player_y = 0, tilt = 0; };  // tilt: the bat's lean
  void update(const Room& room, const Eyes& eyes, bool lights_on);
  // The bat cries out (its sonar), facing left or right.
  void cry(bool left);

 private:
  uint32_t seed_ = 0x3C6EF372u;
  int roll(int mask);
};

}  // namespace rq
