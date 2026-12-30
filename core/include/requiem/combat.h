#pragma once
// Hit detection shared by the player, enemies and effects.
//
// Everything that can hit or be hit is reduced to axis-aligned rectangles in
// room pixels: a hurtbox (where a thing can be hit) and, while it is
// attacking, an attack box (what it hits). A hit happens when an attack box
// overlaps a hurtbox. Each player swing carries an id, so one swing hits a
// given enemy once, however many frames the boxes overlap.
//
// Health and damage: the player has HP, MP and hearts (PlayerStats); hits
// take HP off the player and off enemies, and floating numbers show it.
#include <string_view>
#include <cstdint>

namespace rq {

struct Rect {
  int x = 0, y = 0, w = 0, h = 0;  // left, top, size; w or h <= 0: nothing
  bool empty() const { return w <= 0 || h <= 0; }
  int right() const { return x + w; }
  int bottom() const { return y + h; }
};

inline bool overlaps(const Rect& a, const Rect& b) {
  return !a.empty() && !b.empty() && a.x < b.right() && b.x < a.right() && a.y < b.bottom() && b.y < a.bottom();
}

// A rectangle given relative to a body centre facing right, placed in the
// room for a body at (cx, cy) facing either way.
inline Rect place(const Rect& rel, int cx, int cy, bool facing_left) {
  Rect r = rel;
  r.x = facing_left ? cx - rel.x - rel.w : cx + rel.x;
  r.y = cy + rel.y;
  return r;
}

// One attack's timing and reach. Frames count from the button press:
// `startup` frames of wind-up, then `active` frames when the box can hit,
// then `recovery` frames before the next attack (or, on the ground, any
// movement) is allowed.
struct AttackSpec {
  int startup, active, recovery;
  Rect box;            // relative to the body centre, facing right
  Rect crouch_box;     // the same swing from a crouch
  int total() const { return startup + active + recovery; }
};

// The player's stats. STAND-IN: these starting values are placeholders
// close to the original's new game, not read from it; the real ones (and
// level-ups, equipment) come from the disc with the inventory.
struct PlayerStats {
  int hp = 70, max_hp = 70;
  int mp = 20, max_mp = 20;
  int hearts = 50, max_hearts = 50;
  int gold = 0;
};

// STAND-IN damage values until weapons, spells and enemies come from the disc.
namespace damage {
constexpr int SWORD = 10;     // the basic sword's hit
constexpr int FIREBALL = 8;   // the bat's fireball
// Spikes cut (e_spikes.h). By the kind of their blow it takes an eighth of his
// most HP, whatever he wears, and throws him up: 16 away from the spike, 17
// always to the right, 18 to the left. Which one goes by the stage.
constexpr int SPIKES = 15;
constexpr int spikes_kind(std::string_view stage) {
  if (stage == "nz1" || stage == "dai" || stage == "rnz1" || stage == "rcat") return 17;
  return stage == "cat" || stage == "rdai" ? 18 : 16;
}
}  // namespace damage

// At 0 HP he dies his death (Player::die), then comes the game over screen
// (game_over.h). In a test run with no title screen the picture fades out for
// DEATH_FADE frames instead and the room starts over. DEATH_LIMIT: the longest any of it may take.
constexpr int DEATH_FADE = 60, DEATH_LIMIT = 600;

namespace attacks {
// Alucard's basic sword, before the inventory exists.
// STAND-IN: these numbers are placeholders chosen to feel right, NOT the
// original's. The real timing and reach of each weapon come from that
// weapon's data on the disc (its animation and hitbox), which the importer
// doesn't read yet. Replace this once it does.
constexpr AttackSpec BASIC_SWORD = {
    4, 6, 10,
    {6, -16, 36, 14},  // in front of the chest
    {6, 0, 36, 12},    // low, from a crouch
};
}  // namespace attacks

}  // namespace rq
