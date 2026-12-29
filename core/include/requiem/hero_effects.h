#pragma once
// What flies off Alucard (and the Doppelganger, who moves as he does): dust
// at his feet as he sets off or strikes a wall, chips and blood as he is
// struck, the flames, lightning, ice, dark smoke and sparkles of what struck
// him, bubbles under water, the bat's fading shapes behind a wing smash, and
// the two ghosts of himself that the Talisman throws to a blow in his place,
// and the cracks in the stone he was turned to and the pieces it breaks into.
// Drawing only: it has its own random numbers and nothing reads it back.
//
// Behaviour as the original's effect maker and the effects it makes
// (sotn-decomp: src/dra/7879C.c, 7E4BC.c; US), written as our own. A cue
// names a maker (a row of the maker table on your disc: what to make, how
// many, how often) and the kind of effect wanted from it.
#include <array>
#include <cstdint>
#include <vector>

#include "requiem/collision.h"
#include "requiem/fixed.h"

namespace rq {

struct Player;

// The makers the engine asks for, by their rows in the table.
namespace maker {
constexpr int BURST = 0, STEPS = 1, SPLASH = 4, SLIDE = 12, RUBBLE = 13, SPARKS = 10, WORD = 47, CLOUD = 16, BURNT = 17, FLAMES = 18,
              FLARE = 19, CUT = 20, CUT_DEEP = 21, LOW_CLOUD = 29, LOW_DUST = 30, WALL_DUST = 31, SHELL = 39,
              LIGHTNING = 45, ICE = 46, BLOOD = 49, PYRE = 51, SMASH_SHAPE = 65, PUFF = 69, DARK = 113, TURNED_AWAY = 115, HOLY = 119;
}

struct EffectCue {
  uint8_t maker = 0, kind = 0;
  int8_t dx = 0, dy = 0;  // from his centre
};

struct HeroEffects {
  struct Maker {
    int row = 0, kind = 0, made = 0, wait = 0;
    fx x = 0, y = 0;
    bool left = false;
  };
  // A picture that plays through once: smoke, a flame, dark smoke, kicked-up dust.
  struct Puff {
    enum Look : uint8_t { Smoke, Soot, Flame, Flare, Dark, Kicked };
    Look look = Smoke;
    int pose = 0, left_of_pose = 0, frame = 0;
    fx x = 0, y = 0, vx = 0, vy = 0;
    int scale = 0x100, opacity = -1;
    bool sheer = false, quarter = false, front = true, sparks = false;
  };
  struct Dot {
    fx x = 0, y = 0, vx = 0, vy = 0;
    int wait = 0;
    int r = 0, g = 0, b = 0;
    bool hidden = false, solid = false;
  };
  struct Dots {
    int kind = 0, life = 0, size = 0;
    std::vector<Dot> dots;
  };
  // Lightning: a ribbon through its last places.
  struct Ribbon {
    struct Edge { fx x0 = 0, y0 = 0, x1 = 0, y1 = 0; bool front = false; };
    std::array<Edge, 7> edges{};
    int nth = 0, colour = 0, angle = 0, phase = 0, speed = 0, clock = 0, ending = 0, width = 16;
    fx lift = 0;
    bool stays = false, thrown = false;
  };
  struct Ice {
    struct Shard { int r = 0, g = 0, b = 0, wait = 0, state = 0, fall = 0, left = 0, dy = 0; bool half = false; };
    std::array<Shard, 24> shards{};
    fx x = 0, y = 0;
    int turn = 0, ending = 0, clock = 0;
    bool thrown = false, stays = false;
  };
  struct Sparkle { int x = 0, y = 0, wait = 0, age = -1; bool sub = false; };
  struct Shape { fx x = 0, y = 0; int light = 0x80, scale = 0x100; bool left = false; };
  // Him, thrown up and back as if the blow had landed: one ghost of red
  // light, one in his own colours. They part as the second dims from the
  // start, the first only once they fall; then both sway apart and are gone.
  struct Ghost {
    fx x = 0, y = 0, vx = 0, vy = 0;
    int age = 0, light = 0x80, sway = 0, wave = 0;
    bool red = false, left = false, falling = false;
    // How far edge k of its eight strips (0 top .. 8 bottom) is pushed aside, px.
    int edge_shift(int k) const;
  };

  // The stone round him. Each wriggle, a line of eight dots runs on through
  // it, a dot a frame, the same in every 16 px square but for one in four left
  // out by chance: eight lines, over and over. Once he breaks out it stays
  // where he stood, in 36 pieces that come loose, drop and thin out in 48
  // beats, two in three frames.
  struct Statue {
    static constexpr int kLines = 8, kDots = 8, kBeats = 48, kAcross = 8, kDown = 5;
    std::array<uint64_t, 256> cracks{};  // by dot of a square: which squares have it
    int line = 0, dot = kDots;           // the line it is at; kDots: none running
    int look = 0;                        // which statue: 0, 1, 2 crouched (Player::stone_look)
    int tint = 0;
    fx x = 0, y = 0;
    bool left = false, broken = false, doomed = false;
    int clock = 0, beats = 0;            // since it broke
    // Whether a pixel of his picture is in a crack.
    bool cracked(int px, int py) const;
  };

  std::vector<Maker> makers;
  std::vector<Puff> puffs;
  std::vector<Dots> dots;
  std::vector<Ribbon> ribbons;
  std::vector<Ice> ices;
  std::vector<Sparkle> sparkles;
  std::vector<Shape> shapes;
  std::vector<Ghost> ghosts;
  std::vector<Statue> statues;  // one at most
  // A heart that rises from him, swaying ever slower, and flickers away
  // (the Blood Cloak's, the Alucard Shield's).
  struct Heart { fx x = 0, y = 0; int sway = 0, pace = 0x40, left = 0x80; };
  std::vector<Heart> hearts;
  // Him in white as he stood when time was stopped, wearing off.
  struct Imprint { fx x = 0, y = 0; int set = 0, frame = 0, light = 0x80; bool left = false; };
  std::vector<Imprint> imprints;
  std::vector<int> words;  // that a maker asks for this frame (status_words.h shows them)
  std::vector<int> sounds; // what is heard of it this frame: the crackle of lightning, ice
  bool his_double = false; // the Doppelganger's: ice sounds otherwise on him
  uint32_t seed = 0x2F6E2B1;
  uint32_t dark_count = 0;

  bool any() const {
    return !makers.empty() || !puffs.empty() || !dots.empty() || !ribbons.empty() || !ices.empty() || !sparkles.empty() || !shapes.empty() ||
           !ghosts.empty() || !statues.empty() || !hearts.empty() || !imprints.empty();
  }
  void clear() { const uint32_t keep = seed; const bool his = his_double; *this = HeroEffects{}; seed = keep; his_double = his; }
  // He was moved this far at once, into the next room. What clings to him or
  // was thrown off him goes along; smoke and dust, a rising heart and the
  // stone he broke out of stay behind and are gone.
  void shift(fx dx, fx dy);
  // `dying`: he has just been struck down (what then clings to him stays).
  void cue(const Player& p, int maker, int kind = 0, int dx = 0, int dy = 0);
  // A blow of this element landed on him (its lights are hero_lights.h's).
  void struck(const Player& p, int element, bool strong, bool dead);
  // Off something else of his: sparks where a thrown knife glances off.
  void at(int maker, int kind, fx x, fx y);
  // Dust kicked up at a place, off no maker of his: the castle's own, as he is
  // carried in through its door. One of four sizes, the larger the quicker.
  void kick_up(fx x, fx y);
  void raise_heart(const Player& p);
  // Time stops (nothing of a bat's or a wolf's shape is left), or runs again.
  void stop_time(const Player& p);
  void run_time() { imprints.clear(); }
  // One frame, after his own; begins with what he asked for in it.
  void update(const Player& p, bool dying = false);

 private:
  int roll(int n);
  void make(const Player& p, Maker& m, int count, bool dying);
  void make_puff(const Player& p, const Maker& m, int step);
  void make_flame(const Player& p, const Maker& m, int step);
  void make_dots(const Player& p, int kind, fx x, fx y);
  bool step_puff(const Player& p, Puff& f);
  bool step_dots(const Player& p, Dots& d);
  bool step_ribbon(const Player& p, Ribbon& r);
  bool step_ice(const Player& p, Ice& i);
  bool step_statue(const Player& p, Statue& s);
  bool step_heart(Heart& h);
  void make_ghost(const Player& p, bool red);
};

// How each kind of dot is drawn: its size (px), and blend_mode.
struct DotLook { int w = 1, h = 1, blend = 0; bool front = true; };
DotLook dot_look(int kind);
// The three corners of an ice shard, px from his centre before it is turned.
bool ice_shard(int shard, std::array<std::array<int, 2>, 3>& corners);

}  // namespace rq
