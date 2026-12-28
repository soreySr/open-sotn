#pragma once
// What the files of Olrox's fight (boss/bo0) share: olrox.cpp is the host
// himself, his hall and how he changes, olrox_demon.cpp what he changes
// into, render_olrox_fight.cpp draws both. The fight's course is a LairFight
// (lair_fight.h).
#include <array>
#include <vector>

#include "requiem/enemy.h"
#include "requiem/framebuffer.h"
#include "requiem/lair_fight.h"

namespace rq::olrox {

inline constexpr int OVL = 0x8000;
inline constexpr int HALL_W = 0x200, FLOOR = 0x1D0;
inline constexpr int OLROX_SET = OVL | 6, DEMON_SET = OVL | 7, BONES_SET = OVL | 70;  // 70: set 7's skeleton look

inline bool on(const EnemyContext& c, uint32_t f) { return c.lair && c.lair->has(f); }
inline void raise(EnemyContext& c, uint32_t f) { if (c.lair) c.lair->flags |= f; }

// One of the bursts his shots leave (params: which of three, 0x10 the pale
// kind), rising as it goes out.
Enemy light_burst(int x, int y, int params, int z);

// The pillars of fire: the heights of the seven rings that climb each, a
// frame at a time.
inline constexpr int RINGS = 7;

// How he changes: sixty-six points that go from his outline to the demon's
// in 128 frames. Where one stands after `moved` of them, in the 128 px
// square both are drawn in.
inline constexpr int MORPH_POINTS = 66, MORPH_FRAMES = 0x80, MORPH_SIDE = 0x80;

// ---- The demon ----

// What the demon's body is doing, kept in the main body's Enemy::path so
// that the renderer can read it too.
struct Leg {
  int thigh = 0, shin = 0;   // angles, 0x1000 a full turn
  int foot_x = 0, foot_y = 0, knee_x = 0, knee_y = 0;
  int ahead = 0;             // how far before the hip the foot is
  int stage = 0;             // of the stride
};
struct Arm {
  int upper = 0, fore = 0;   // angles
  int upper_speed = 0, fore_speed = 0;
  int stretch = 0;
  int hand = 1;              // the hand's picture
  int gone = 0;              // the hand is cut off
  int size = 0x100;          // how big it has grown again
  int hand_x = 0, hand_y = 0;
  int palette = 0;           // while it flashes from a blow: these colours
};
inline constexpr int TAIL_JOINTS = 8;
struct Demon {
  Leg leg[2];
  Arm arm[2];                    // 0 the far one, 1 the near
  int planted = 1;               // which leg he stands on
  int lean = 0, lean_speed = 0;  // the body's angle
  int torso = 0;                 // which of the four torso pictures
  int arms = 1, arms_stage = 0;
  int tail = 5, tail_stage = 0;
  int tail_at[TAIL_JOINTS] = {}, tail_speed[TAIL_JOINTS] = {};
  int tail_size = 0;
  int head = 1, head_stage = 0, head_turn = 0, head_pose = 0, head_timer = 0, head_frame = 1, head_x = 0, head_y = 0;
  int shoulder_x = 0, shoulder_y = 0;
  int volley = 0, level = 0, fired = 0, aim = 0, wait = 0, count = 0, turned = 0, alternate = 0, swing = 0, swing_back = 0;
  int strides = 0;
  int bones = 0;                 // the skin is off: the skeleton's colours
  int skin = 0;                  // frames the skin has been burning off
  int column = 0;                // half the white pillar's width
};
inline constexpr size_t DEMON_INTS = sizeof(Demon) / sizeof(int);
Demon demon_of(const Enemy& e);
void keep(Enemy& e, const Demon& d);

Demon first_stance(Enemy& e);

// ---- His figure (olrox_figure.cpp) ----

// One flat piece of him: four corners (0 1 / 2 3) in the room, cut from the
// 256 px page his body is on.
struct Panel {
  std::array<double, 4> x{}, y{};
  std::array<int, 4> u{}, v{};
  int z = 0;              // before (+) or behind his middle
  bool far_side = false;  // the darker colours of what is behind
};
std::vector<Panel> demon_panels(const Demon& d, const Enemy& e);

// Where his neck and his arms start.
struct Torso { int head_x = 0, head_y = 0, arms_x = 0, arms_y = 0; };
Torso torso_of(const Demon& d, const Enemy& e);
void place_hands(Demon& d, const Enemy& e);
int hand_turn(const Demon& d, int which);

}  // namespace rq::olrox
