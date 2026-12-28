#pragma once
// The bosses of the deep: Cerberus in the Abandoned Mine (boss/bo7) and
// Granfaloon in the Catacombs (boss/bo1). Both fights go the same way:
//   - Alucard walks in from either end; once he is clear of the doorways the
//     gates shut behind him, and further in the boss wakes and its music
//     starts ("Festival of Servants"; Granfaloon's is "Death Ballad", and its
//     gates shut as it comes up through the floor).
//   - Beaten, the boss comes apart with the music silent. Once it is done a
//     Life Max Up appears in the middle, the gates open, the stage's music is
//     back and the castle remembers (the time attack's event, which also has
//     the map lead to the plain room from then on).
// The bosses, their attacks and gates are enemies of their own kinds that
// share the fight's flags through EnemyContext::lair.
#include <cstdint>

namespace rq {

struct LairFight {
  enum Flag : uint32_t {
    SHUT = 1,      // he is in: the gates come down
    AWAKE = 2,     // the boss is up
    DYING = 4,     // beaten: its attacks vanish
    DOWN = 8,      // nothing is left of it
    PRIZE = 0x10,  // the Life Max Up is out: the gates open
    THUD = 0x20,   // the first of Granfaloon's gates has struck the floor
  };
  static constexpr int FESTIVAL = 0x31D, DEATH_BALLAD = 0x334;  // "Festival of Servants", "Death Ballad"
  static constexpr int CERBERUS_EVENT = 13, GRANFALOON_EVENT = 3;  // the time attack's
  bool active = false;
  uint32_t flags = 0;
  int event = 0, theme = FESTIVAL;
  int music = -1;                  // -1 the stage's own; 0 quiet; else this track
  int prize_x = 0, prize_y = 0;    // room px
  void start(int ev, int song, int px, int py) { *this = LairFight{}; active = true; event = ev; theme = song; prize_x = px; prize_y = py; }
  bool has(uint32_t f) const { return (flags & f) != 0; }
  uint32_t hash() const { return uint32_t(active) | flags << 1 | uint32_t(event) << 8 | uint32_t(music + 1) << 13; }
};

struct Enemy;
struct EnemyContext;
// One frame of Cerberus's fight's entities (EnemyKind::Cerberus .. LairGate).
void update_cerberus_entity(Enemy& e, EnemyContext& c);
// And of Granfaloon's (EnemyKind::Granfaloon .. CryptDust; granfaloon.cpp).
void update_granfaloon_entity(Enemy& e, EnemyContext& c);

}  // namespace rq
