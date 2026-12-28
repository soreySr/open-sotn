#pragma once
// Maria after the Hippogryph, in its gallery (boss/bo5): the scene's two
// actors. Our own implementation of the rules of the original's
// EntityCutsceneStage and EntityActorMaria (sotn-decomp:
// src/boss/bo5/e_cutscene_actors.c, US). The conversation is the stage's
// cutscene script (cutscene.h), started as the Hippogryph's Life Max Up
// appears, unless the castle remembers it (MET_MARIA_AFTER_HIPPOGRYPH);
// its event timeline brings both actors in (entity 0x2B, the guide, and
// 0x2C, Maria) and trades flags with them.
//
// Flags (g_CutsceneFlags): 0x8000 the Life Max Up has been taken (the
// gates open); 1 Alucard is well inside; 4 to 0x2000 set by the script as
// the talk moves on, each starting Maria's next pose; 2 she has walked off
// (the script then lets him go).
//
// The guide waits for the Life Max Up to be taken, then walks Alucard right
// to room x 320 (raising flag 1 past 288) and holds nothing until flag 2;
// there is no pausing meanwhile.
//
// Maria stands at room x 448 and goes through her poses (frames 1 and 2,
// then the disc's twelve animations), then walks right at 0.75 px a frame,
// gone 272 px across the screen. Start (the script's skip) sends her
// straight to the walk. Her pictures are the stage's animation set 4 in
// palette 0x220.
//
// The view leads him in: from room x 256 on it goes that much ahead of him,
// a pixel a frame at most, until he stands at 64 px across the original's
// screen rather than 128, with Maria in the picture. Once she is gone it
// comes back, and only then is he let go.
//
// The script also brings in the Belmonts' balloons (0x2D Richter's, 0x2E
// Trevor's), fixed to the screen: two dots, a puff and the picture open one
// after another, stay, and close the other way round. Skipping the talk takes
// them away. They are pictures only, left out of the hash.
#include <array>
#include <cstdint>

#include "requiem/fixed.h"

namespace rq {

struct CutsceneData;

struct HipMeeting {
  static constexpr int kGuideId = 0x2B, kMariaId = 0x2C, kBalloonId = 0x2D;
  static constexpr int kSet = 4, kPalette = 0x220;
  static constexpr int kStartX = 448;                  // room px
  static constexpr int kInsideX = 288, kStopX = 320;   // Alucard, room px
  static constexpr int kGoneX = 272;                   // Maria, screen px
  static constexpr int kLeadAlone = 128, kLeadFromX = 256;  // his place across the screen; where the view starts to lead
  static constexpr fx kWalkSpeed = FX_ONE * 3 / 4;

  enum : uint32_t { F_INSIDE = 1, F_RELEASE = 2, F_FIRST_POSE = 4, F_PRIZE_TAKEN = 0x8000 };
  enum Step : int { Waiting = 1, Holding, FirstAnim, LastAnim = 12, Turning, Walking };

  bool guide = false;
  int guide_step = 0;
  uint16_t pad = 0;   // the buttons it holds for Alucard
  bool hold = false;  // whether it holds them this frame
  int stop_x = -1;    // where to put Alucard this frame (room px; -1 nowhere)
  int lead = kLeadAlone;  // his place across the screen, for the camera
  bool here = false;
  int step = 0;
  fx x = 0;           // room px
  int y = 0;          // room px
  int pose = 0, pose_timer = 0, frame = 0;

  // A thought balloon's four pieces: dot, dot, puff, picture.
  struct Balloon {
    static constexpr int kPieces = 4, kStep = 8, kStay = 192, kGone = 2 * kPieces * kStep + kStay;
    int age = -1;  // frames since it was made; -1 there is none
    bool shown() const { return age >= 0; }
    struct Size { int w = 0, h = 0; };  // from its middle to its edges
    Size piece(int n) const;
  };
  enum Belmont : int { Richter, Trevor };
  std::array<Balloon, 2> balloons;
  // Where the middle of a piece is on the original's screen; false without the disc's table.
  static bool balloon_place(int whose, int piece, int& sx, int& sy);

  bool active() const { return guide || here; }
  bool visible() const { return here || balloons[0].shown() || balloons[1].shown(); }
  void spawn(int id, int room_x, int room_y);
  // One frame, after the script: Alucard's room x, whether the Life Max Up
  // is still lying there, the camera's x.
  void update(int player_x, bool prize_lying, int cam_x, uint32_t& flags, bool skipping, const CutsceneData& data);
  uint32_t hash() const;

 private:
  void lead_to(int player_x);
  void set_step(int s) { step = s; pose = pose_timer = 0; }
  bool animate(const CutsceneData& data, int which);  // false once it has ended
};

}  // namespace rq
