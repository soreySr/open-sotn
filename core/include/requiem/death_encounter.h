#pragma once
// The Castle Entrance encounter where Death takes Alucard's equipment: the
// scene's actors. Our own implementation of the rules of the original's
// EntityDeathCutsceneManager, EntityDeath, EntityDeathScythe,
// EntityDeathScytheShadow and EntityDeathStolenItem (sotn-decomp:
// src/st/no3/e_death.c, US). The conversation itself is the stage's
// cutscene script (cutscene.h), which brings the manager and Death in with
// its event timeline and trades flags with them; without the converted
// script, kBeatFrames stand-in beats set the same flags. Once only:
// afterwards the castle remembers he was robbed (IVE_BEEN_ROBBED).
//
// Flags (the original's g_CutsceneFlags): 0x100 the manager is ready, 0x80
// Alucard has walked in (Death comes), 1 Death is in place (the box opens),
// 2/4/8/0x10 set by the script as each of Death's lines starts (he gestures)
// and at its end (he takes the gear), 0x20 the gear is taken, 0x40 he's gone.
//
// The manager walks Alucard right until he is 52 px across the screen
// (input locked, no pausing), throws out the six stolen items when Death
// takes them, and after Death has gone and 16 frames brightens the
// background to a glare (an added grey tile at priority 0x50, behind the
// room's foreground, Alucard and the HUD; 8 a frame to 240). At its height
// the swirling sky goes, the room's own background layer comes back, the
// ambience is let go and "Dracula's Castle" starts; the glare fades (8 a
// frame), and a fresh lightning entity takes over the sky. The death
// ambience repeats every 512 frames until the glare.
//
// Death (animation set 8 of the stage, palette 0x2D6): appears (frames
// 45-53), swings round a full turn in 64 frames sweeping 29 px right and 40
// up from 16 px below where he appeared, leaving after-images every other
// frame; settles back and laughs; fades in through his glow (a 40x80
// picture, subtracted white then added in colour, brightening 4 a frame to
// 128, the box opening at 96); then floats, bobbing (0x200 a frame either
// way, turning after 64 frames and then every 127), gesturing on each of
// his lines; takes the gear (flag 0x20), laughs and leaves up and to the
// left (1.0 px right and 5.0 down at first, slowing 0xC00 and 0x2800 a
// frame), an after-image every 4 frames, until 32 px above the screen.
// His scythe follows him with its own animations, behind him; it shows only
// on the frames he tells it to (while he gestures and leaves): his floating
// pictures and those of the taking have it in them.
//
// The stolen items (Alucard Sword and Shield, Alucard Mail, Dragon Helm,
// Twilight Cloak, Necklace of J), each its menu icon on a 14 px quad: fly
// out of Alucard for 16 frames at their own angle and speed (4096 a turn;
// speed / 16 * cos, 1/65536 px), growing; wait (48, 56, 40, 64, 32, 72
// frames) flashing red every other 2 frames; then, with the "yoink", their
// top shoots up 32 px a frame for 8 frames and their bottom follows at 16
// for 16.
//
// TODO(verify): which way the first bob goes (up here, moveDirection 0);
// whether the stolen items stop moving after their 16 frames (they do here).
#include <array>
#include <cstdint>
#include <vector>

#include "requiem/fixed.h"

namespace rq {

struct Player;
struct Status;

struct DeathEncounter {
  static constexpr int kWalkToScreenX = 52;
  static constexpr int kBeatFrames = 150;           // stand-in beats, only without the script
  static constexpr int kDeathX = 160, kDeathY = 120;  // where the script's events bring him in (screen)
  static constexpr std::array<int, 6> kStolen = {123, 16, 184, 214, 225, 247};  // hand < 169 <= body + 169
  static constexpr int kPalette = 0x2D6;
  // Sound effects (include/sfx.h): his laugh, the gear going, the yoink.
  static constexpr int SFX_TAKES_ITEMS = 0x7A0, SFX_LAUGH = 0x7A1, SFX_YOINK = 0x7A2;

  enum : uint32_t {
    F_IN_PLACE = 1, F_LINE_1 = 2, F_LINE_2 = 4, F_LINE_3 = 8, F_TAKE = 0x10, F_TAKEN = 0x20, F_GONE = 0x40,
    F_DEATH_COMES = 0x80, F_READY = 0x100,
  };

  // An animation as the original steps it (AnimateEntity): the pair it's
  // on, frames left on it, the picture shown.
  struct Anim { int index = 0, timer = 0, frame = 0; };
  struct Shadow {
    bool alive = false;
    fx x = 0, y = 0;
    int frame = 0, rotate = 0, opacity = 0, timer = 0, fade = 1;
    bool rotating = false;
  };
  struct Item {
    bool alive = false;
    int id = 0;                  // the item (kStolen)
    fx x = 0, y = 0, vx = 0, vy = 0;
    int step = 0, timer = 0, hold = 0;
    int left = 0, right = 0, top = 0, bottom = 0;  // the quad, pixels from (x, y)
    int r = 128, g = 128, b = 128;                 // its shade (128 as is)
  };

  // The manager.
  bool active = false;
  int step = 0, timer = 0;
  uint32_t flags = 0;          // the shared flags as of the last update (for watching)
  int fade = 0;                // the glare's grey level, 0-240 (added behind priority 0x50)
  int ambience = 0;
  uint16_t pad = 0;            // the buttons it holds for the player
  bool castle_music = false;   // set as the screen is black
  bool done = false;           // over: the castle remembers the robbery
  // Death.
  bool death_here = false;
  int death_step = 0;
  fx dx = 0, dy = 0, dvx = 0, dvy = 0, base_x = 0, base_y = 0;
  Anim anim;
  int rotate = 0;
  bool rotating = false;
  int counter = 0;             // his unk7C: the glow's brightness, then a countdown
  int move_timer = 0, move_dir = 0;
  bool glow = false;           // the two glow quads show
  int glow_level = 0;          // their brightness (PCOL)
  // The scythe.
  bool scythe_here = false;
  int scythe_mode = 0;         // what Death tells it, for one frame (0 hidden, 1 and 2 its two loops, 3 with after-images)
  Anim scythe;
  std::array<Shadow, 48> shadows{};
  std::array<Item, 6> items{};
  // Without the script.
  bool scripted = true;
  int beat = 0, beat_timer = 0;
  std::vector<int> sounds;     // effects started this frame

  // The script's events bring in the manager, and Death at a room position.
  void start_manager();
  void spawn_death(int room_x, int room_y);
  // No converted script: the manager and Death at once, and stand-in beats.
  void start_unscripted(int cam_x, int cam_y);
  // One frame, after the player and the script. Takes the gear from
  // `status` when Death does; `shared` is the cutscene flags.
  void update(const Player& p, int cam_x, int cam_y, Status& status, uint32_t& shared);

 private:
  void update_death(int cam_y, uint32_t& f);
  void spawn_shadow(fx x, fx y, int frame, int params);
};

}  // namespace rq
