#pragma once
// The Alchemy Laboratory's meeting in its first room past the entrance
// (room nz0 1, object "unk4b", the stage's E_UNK4B = EntityCutscene): the
// scene's two actors. Our own implementation of the rules of the original's
// func_801B8E0C (the walker that steers Alucard) and EntityMariaNZ0
// (sotn-decomp: src/st/nz0/maria.c, US). The conversation itself is the
// stage's cutscene script (cutscene.h, tools/convert_cutscene.py nz0),
// whose event timeline brings both actors in (entity 0x4D, the walker, and
// 0x4C, the visitor, at screen y 0x83) and trades flags with them. Once only:
// afterwards the castle remembers it (MET_MARIA_IN_NZ0), and the scene is
// never started for anyone but Alucard.
//
// Everything the visitor shows comes from your disc: the pictures are the
// stage's animation set 15 (tools/convert_sprite_sets.py nz0), drawn with
// palette 0x237; the eleven animations (frames to hold, picture) are read
// from the stage's overlay with the script (CutsceneData::anims).
//
// Flags (g_CutsceneFlags): 4 the script asks for the door; 2 the visitor is
// past the doorway (the door shuts); 1 she has stopped (the box opens);
// 8, 0x10 ... 0x800 set by the script as the talk moves on, each starting
// her next animation; 0x1000 she has walked off to the right; 0x2000 the
// script lets Alucard go.
//
// The walker: holds left on the pad until Alucard is less than 0xB0 px
// across the screen, then nothing, until flag 0x2000 (no pausing meanwhile).
// TODO(verify): in wolf form the original taps the wolf's run button every
// other frame instead; the engine has no wolf here yet, so he walks.
//
// The visitor: starts 16 px left of the screen. On flag 4 the room's left
// red door swings open with its opening sound (volume 0x60, panned 6 left);
// once it is open she walks right at 0.75 px a frame (animation 0); 24 px in
// she sets flag 2 and the door swings shut; at 0x50 she stops and sets flag
// 1. Then animations 1 to 9, each from its flag; at 0x800 she walks off
// right (animation 10), setting 0x1000 at 0xE0 and going at 0x110.
// Start (the script's skip) sends her straight to animation 8, setting 1.
#include <cstdint>
#include <vector>

#include "requiem/fixed.h"

namespace rq {

class Player;
struct CutsceneData;

struct MariaScene {
  static constexpr int kWalkToScreenX = 0xB0;
  static constexpr int kSet = 15;                 // the stage's animation set
  static constexpr int kPalette = 0x237;
  static constexpr int kStartX = -0x10;           // screen px
  static constexpr fx kWalkSpeed = FX_ONE * 3 / 4;
  static constexpr int kPastDoorX = 0x18, kStopX = 0x50, kOffX = 0xE0, kGoneX = 0x110;
  static constexpr int kDoorSfxVolume = 0x60, kDoorSfxPan = -6;

  enum : uint32_t {
    F_IN_PLACE = 1, F_PAST_DOOR = 2, F_OPEN_DOOR = 4, F_LEAVE = 0x800, F_OFF = 0x1000, F_RELEASE = 0x2000,
  };
  // What the scene asks of the room's left red door this frame.
  enum DoorAsk : uint8_t { DoorNone, DoorOpen, DoorClose };

  // An animation as the original steps it (AnimateEntity).
  struct Anim { int index = 0, timer = 0, frame = 0; };

  // The walker.
  bool walker = false;
  int walker_step = 0;
  uint16_t pad = 0;            // the buttons it holds for Alucard
  // The visitor.
  bool here = false;
  int step = 0;
  fx x = 0;                    // screen px (the original's entities keep screen positions)
  int y = 0;
  fx vx = 0;
  Anim anim;
  DoorAsk door = DoorNone;
  std::vector<int> sounds;     // effects started this frame

  bool active() const { return walker || here; }
  void spawn_walker();
  void spawn_visitor(int screen_x, int screen_y);
  // One frame, after the script. `door_step` is the left red door's step
  // (RedDoor::Step; 0 if the room has none); `skipping` is the script's
  // skip. Picture numbers come from `data.anims`.
  void update(const Player& p, int cam_x, uint32_t& flags, bool skipping, int door_step, const CutsceneData& data);
  uint32_t hash() const;

 private:
  // SetStep: the animation starts over; the picture shown stays until it does.
  void set_step(int s) { step = s; anim.index = anim.timer = 0; }
  void animate(const CutsceneData& data, int which);
};

}  // namespace rq
