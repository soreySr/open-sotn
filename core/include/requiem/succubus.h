#pragma once
// The Succubus, in the nightmare the caverns' far save room drops Alucard
// into (decomp: src/st/dre/e_succubus.c the boss and her attacks,
// e_cutscene_actors.c the scene around the fight).
//
// The flow:
//   - Alucard walks in and finds his mother. When he sees through her, the
//     Succubus takes her place, laughs and rises: the fight. Once her end has
//     been seen, a later visit skips the talk and she waits for him to come near.
//   - She hovers and drifts at arm's length, then throws a cloud of petals
//     that curse him, spreads eight spikes from her wings, or splits into
//     seven, six of them false and throwing pink orbs. A freshly cursed
//     Alucard she swoops on, holds and bites. Struck, she tumbles away and
//     answers with spikes or a split.
//   - Beaten, she falls; they talk, the dream whites out, and he wakes in
//     the save room, where the Gold Ring now lies.
//
// succubus.cpp holds the entities (EnemyKind::Succubus ..
// SuccubusSpikeTip), dream_scene.cpp the walks and fades of the two talks.
#include <cstdint>
#include <vector>

#include "requiem/fixed.h"

namespace rq {

namespace dream {
constexpr int DEFEAT_EVENT = 9;     // the time attack's event (TIMEATTACK_EVENT_SUCCUBUS_DEFEAT)
constexpr int BOSS_MUSIC = 0x330;   // "Enchanted Banquet"
constexpr int WAKE_X = 128, WAKE_Y = 164;  // where he wakes in the save room (room px)
constexpr const char* STAGE = "dre";
constexpr const char* BEDROOM = "no4_37";  // the save room the nightmare starts in
// The scene's cues (g_CutsceneFlags) that the scripts, the actors and she
// pass between them; the two talks give the same bits different meanings.
namespace before {
constexpr uint32_t NEAR = 1, WALK_ON = 2, SHE_TURNS = 4, HE_REELS = 8, WHITE_OUT = 0x10, UNMASKED = 0x20,
                   LOOKS_UP = 0x40, UNFOLDS = 0x80, LAUGHS = 0x100, FIGHT = 0x200, PLEADS = 0x400,
                   LOOKS_DOWN = 0x800, STARTS = 0x1000, SETTLES = 0x2000;
}
namespace after {
constexpr uint32_t HE_STANDS = 1, SHE_LANDED = 2, WHITE_OUT = 0x10, RELEASE = 0x20, BLACK = 0x40;
}
}  // namespace dream

// The dream as a whole (one per visit): what she, her attacks and the scene
// share, and what the game has to see to.
struct DreamFight {
  bool active = false;
  bool talked = false;      // the talk has been had before (the castle flag SUCCUBUS_CS)
  int music = -1;           // -1 the stage's own (silence); else this track
  bool over = false;        // she is beaten: whatever she threw goes
  int clones = 0;           // false Succubi left; at 0 they all fade
  bool stung = false;       // a petal or a spike has touched him this attack
  bool met_due = false;     // the game marks her as met
  bool won_due = false;     // the game records the win and starts the last talk

  // Where she is, for the scene (room px), and how she lies once fallen.
  int boss_x = 0;
  bool boss_faces_right = false;
  bool fell_facing_right = false;

  // What the game tells her every frame.
  uint32_t* cues = nullptr;  // the cutscene's flags
  bool skipping = false;     // the talk is being skipped
  bool cursed = false;       // Alucard is cursed
  bool catchable = false;    // on his feet or in the air, unprotected: she can take hold of him

  // Her hold on him (g_Player.grabState), read by the game after her update.
  enum class Hold : uint8_t { None, Caught, Bitten, Free } hold = Hold::None;
  int bite_damage = 0;

  uint32_t cue() const { return cues ? *cues : 0; }
  void raise(uint32_t bits) { if (cues) *cues |= bits; }
  uint32_t hash() const;
};

// The talks' staging: the pad held for Alucard, the camera's lead, and the
// white and black over the picture.
struct DreamScene {
  // Entity IDs in the scripts' event lists.
  static constexpr int kWalkIn = 0x21, kWhiteOut = 0x22, kWalkToHer = 0x23, kWakeUp = 0x24;
  static constexpr int kLead = 0x80;  // Alucard's usual place across the screen

  int walk = 0;              // which walk is on (its ID), 0 none
  int walk_step = 0, wait = 0;
  uint16_t pad = 0;          // the buttons held for him
  int lead = kLead;
  int reel_picture = 0;      // his picture as he recoils (0: his own)
  int reel_next = 0, reel_timer = 0;
  int place_x = -1;          // set him down here this frame (room px; -1: leave him be)
  bool leave = false;        // the dream lets him go this frame

  int fade = 0;              // which fade is on (its ID), 0 none
  int fade_step = 0, ring = 0;
  int white = 0, black = 0;  // added to and taken from the picture, 0-255
  bool solid = false;        // the white covers it all
  bool quiet = false;        // no last talk: the white comes once she has fallen

  struct Alucard {
    int x = 0;               // room px
    bool grounded = false;
    uint16_t form_button = 0;  // turned into something: the button that turns him back
    uint32_t frame = 0;
  };
  std::vector<int> sounds;   // started this frame

  bool holding() const { return walk != 0; }
  // The end without its talk: straight to the white.
  void leave_quietly();
  void spawn(int id);
  void update(const Alucard& a, const DreamFight& f, uint32_t& cues, bool skipping);
  uint32_t hash() const;

 private:
  void walk_in(const Alucard& a, uint32_t& cues, bool skipping);
  void walk_to_her(const Alucard& a, const DreamFight& f, uint32_t& cues);
  void white_out(uint32_t& cues);
  void wake_up(uint32_t& cues);
  bool turn_back(const Alucard& a);
  void pan(int to);
};

struct Enemy;
struct EnemyContext;
// One frame of the fight's entities.
void update_succubus_entity(Enemy& e, EnemyContext& c);

}  // namespace rq
