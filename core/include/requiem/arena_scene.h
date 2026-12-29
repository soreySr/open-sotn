#pragma once
// The talks about the arena's fight (boss/bo2): Richter sends the Minotaur
// and the Werewolf, and what Alucard says once they are beaten. Our own
// implementation of the rules of the original's scene there (US). The words
// are the stage's cutscene scripts (cutscene.h), each heard once; the script
// and the scene's two actors trade flags:
//   1 Alucard is in his place (the box opens); 0x80 Richter comes out of the
//   dark, and Alucard walks to the middle and looks up at him; 4, 8, 0x20
//   Richter's poses; 0x10 he calls his servants; 0x100 he goes; 0x40 Alucard
//   looks down again and the fight may begin; 0x1000 the last words are said.
//
// The way in puts Alucard at the left end and holds him. TODO(verify): the
// original sets him there from either way in; here, if he came from the
// right, he walks over.
#include <cstdint>
#include <vector>

#include "requiem/fixed.h"

namespace rq {

struct CutsceneData;

struct ArenaScene {
  static constexpr int kGuideId = 0x26, kRichterId = 0x27;
  static constexpr int kSet = 5, kPalette = 0x22A, kWhite = 0x815F;
  static constexpr int kPlaceX = 0x60, kMiddleX = 0xE8, kRightWayIn = 0x100;  // Alucard, room px
  static constexpr int kInsideRight = 0x1A0;  // clear of the right gate's column (0x1B0)
  enum : uint32_t { IN_PLACE = 1, POSE_FRONT = 4, POSE_CALL = 8, CALL = 0x10, POSE_LAST = 0x20, LOOK_DOWN = 0x40, BEGIN = 0x80, LEAVE = 0x100,
                    SAID = 0x1000 };
  enum Guide : int { None, WalkIn, Placed, ToMiddle, LookUp, LookDown, LastWord, LastWait };

  int guide = None;
  bool hold = false;     // his buttons are the scene's this frame
  uint16_t pad = 0;
  int place_x = -1;      // where to put Alucard this frame (-1 nowhere)
  int picture = 0;       // Alucard's while he looks up (0: his own)
  bool shut = false;     // he is in: the gates come down
  bool let_go = false;   // the first talk is over for him (once)
  bool said = false;     // and the second

  bool here = false;     // Richter
  int step = 0, x = 0, y = 0, frame = 0;
  int light = 0;         // his colours' brightness, 0x80 as they are; the white shape's strength
  int pose = 0, pose_timer = 0;

  bool active() const { return guide != None || here; }
  void spawn(int id, int room_x, int room_y);
  void start_last_word() { guide = LastWord; }
  // One frame, after the script. `form_button`: the button that ends the
  // shape he is in (0: his own).
  void update(int player_x, bool grounded, uint16_t form_button, uint32_t frame_count, uint32_t& flags, bool skipping, const CutsceneData& data);
  uint32_t hash() const;

 private:
  int look_pose_ = 0, look_timer_ = 0;
  void steer(int player_x, bool grounded, uint16_t form_button, uint32_t frame_count, uint32_t& flags, bool skipping, const CutsceneData& data);
  void act(uint32_t flags, bool skipping, const CutsceneData& data);
};

}  // namespace rq
