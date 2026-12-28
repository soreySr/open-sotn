#pragma once
// What the files of the arena's fight (boss/bo2) share: arena.cpp has the
// master who gives the two their orders, and what they come through;
// minotaur.cpp and werewolf.cpp the two themselves; render_arena.cpp what
// is more than a plain picture. The fight's course is a LairFight
// (lair_fight.h), the talks about it an ArenaScene (arena_scene.h).
//
// The two work as a pair. The master gives each a distance to keep from
// Alucard and what to do from there; once both stand ready he lets them go
// together. Within a turn one often waits for the other's sign: to be
// struck by the axe, blown at, or run past.
#include "enemy_tools.h"
#include "requiem/lair_fight.h"

namespace rq::arena {

inline constexpr int MINOTAUR_SET = tools::OVL | 2, WEREWOLF_SET = tools::OVL | 3, PUFF_SET = tools::OVL | 4;
inline constexpr int PUFF_COLOURS = 0x21E, FLOOR = 0xD0;
inline constexpr int LEFT_END = 0x50, RIGHT_END = 0x1B0;

// The steps both have, and those the master orders by number.
enum : int { ARRIVE = 0, STAND = 2 };
enum : int { MINO_WALK = 7, MINO_LEAP = 8, MINO_BREATHE = 11, MINO_CHARGE = 12, MINO_GUARD = 16, MINO_LUNGE = 18, MINO_AXE = 22,
             MINO_SWING = 34, MINO_DEATH = 64 };
enum : int { WOLF_WALK = 4, WOLF_PUNCH = 6, WOLF_WAVE = 8, WOLF_SLIDE = 10, WOLF_DASH = 14, WOLF_DROP = 20, WOLF_LAUNCH = 22,
             WOLF_SPIN = 24, WOLF_DEATH = 32 };

// One of the two, under names for what it keeps in its Enemy.
struct Fighter {
  Enemy& e;
  static constexpr uint32_t SIGN = 1, READY = 2;
  bool sign() const { return e.mail & SIGN; }
  void sign(bool on) { e.mail = on ? e.mail | SIGN : e.mail & ~SIGN; }
  bool ready() const { return e.mail & READY; }
  void ready(bool on) { e.mail = on ? e.mail | READY : e.mail & ~READY; }
  int& distance() { return e.anchor; }    // to walk to (0: none asked for)
  int& planned() { return e.aux_state; }  // what the master wants done from there
  int& order() { return e.turn; }         // and the word to do it (0: none)
  int& patience() { return e.delay; }     // frames he still stands about
};

// Where one's feet and front feel for the room when the disc's own tables
// aren't there, for one who stands `feet` px over the floor.
struct Feelers {
  int16_t wall[4], ground[8];
  constexpr Feelers(int16_t feet, int16_t front) : wall{0, int16_t(feet - 4), front, 0}, ground{0, feet, 0, 4, 4, -4, -8, 0} {}
};

inline bool on(const EnemyContext& c, uint32_t f) { return c.lair && c.lair->has(f); }
inline void raise(EnemyContext& c, uint32_t f) { if (c.lair) c.lair->flags |= f; }

inline fx ahead(const Enemy& e, fx v) { return e.flip ? v : -v; }
inline void face(Enemy& e, int x) { e.flip = tools::px(e) <= x; }
inline void face_him(Enemy& e, const EnemyContext& c) { face(e, c.player_x); }
inline bool faces_him_facing(const Enemy& e, const EnemyContext& c) { return c.player_facing_left == e.flip; }
// He is coming at the fighter.
inline bool he_nears(const Enemy& e, const EnemyContext& c) { return (e.flip ? -c.player_vx : c.player_vx) > 0; }

// The other of the two, or nullptr once he is beaten.
Enemy* partner(EnemyContext& c, const Enemy& e);
void give_sign(EnemyContext& c, const Enemy& to_partner_of);

// Out of the dark: a pale shape, then himself, brightening. True while he
// may not fight yet.
bool arriving(Enemy& e, EnemyContext& c, int colours);
// Standing: true if he has gone on to something else (an order, or a walk
// to where he should be).
bool stands(Enemy& e, EnemyContext& c, int walk_step);
// Walking to his distance, facing Alucard; true once there.
bool walks(Enemy& e, EnemyContext& c, fx speed, const uint8_t* anim, const int16_t* walls);
// A picture's box, from a table of boxes and one of which box is whose.
void wear_box(Enemy& e, int picture, const int8_t* boxes, const uint8_t* index, size_t pictures);
void keep_inside(Enemy& e, int half);

void update_minotaur(Enemy& e, EnemyContext& c);
void update_minotaur_axe(Enemy& e, EnemyContext& c);
void update_minotaur_breath(Enemy& e, EnemyContext& c);
void update_werewolf(Enemy& e, EnemyContext& c);
void update_werewolf_reach(Enemy& e, EnemyContext& c);
void update_werewolf_wave(Enemy& e, EnemyContext& c);

// A mouthful of the Minotaur's breath, going out at `turn` (0x1000 a full turn).
Enemy breath(EnemyContext& c, const Enemy& from, int turn);
// A puff of what he goes up in (params: how faint it starts).
Enemy puff(const Enemy& from, int dx, int dy, int params);
const uint8_t* puff_pictures();

inline constexpr int COLUMN = 0x1E;  // half the dark column's width

}  // namespace rq::arena
