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
// TODO(verify): the original also pans the camera toward him as he walks
// (CutsceneCameraPan) and shows the Belmonts' speech icons (entities 0x2D
// and 0x2E); neither is drawn here yet.
#include <cstdint>

#include "requiem/fixed.h"

namespace rq {

struct CutsceneData;

struct HipMeeting {
  static constexpr int kGuideId = 0x2B, kMariaId = 0x2C;
  static constexpr int kSet = 4, kPalette = 0x220;
  static constexpr int kStartX = 448;                  // room px
  static constexpr int kInsideX = 288, kStopX = 320;   // Alucard, room px
  static constexpr int kGoneX = 272;                   // Maria, screen px
  static constexpr fx kWalkSpeed = FX_ONE * 3 / 4;

  enum : uint32_t { F_INSIDE = 1, F_RELEASE = 2, F_FIRST_POSE = 4, F_PRIZE_TAKEN = 0x8000 };
  enum Step : int { Waiting = 1, Holding, FirstAnim, LastAnim = 12, Turning, Walking };

  bool guide = false;
  int guide_step = 0;
  uint16_t pad = 0;   // the buttons it holds for Alucard
  bool hold = false;  // whether it holds them this frame
  int stop_x = -1;    // where to put Alucard this frame (room px; -1 nowhere)
  bool here = false;
  int step = 0;
  fx x = 0;           // room px
  int y = 0;          // room px
  int pose = 0, pose_timer = 0, frame = 0;

  bool active() const { return guide || here; }
  void spawn(int id, int room_x, int room_y);
  // One frame, after the script: Alucard's room x, whether the Life Max Up
  // is still lying there, the camera's x.
  void update(int player_x, bool prize_lying, int cam_x, uint32_t& flags, bool skipping, const CutsceneData& data);
  uint32_t hash() const;

 private:
  void set_step(int s) { step = s; pose = pose_timer = 0; }
  bool animate(const CutsceneData& data, int which);  // false once it has ended
};

}  // namespace rq
