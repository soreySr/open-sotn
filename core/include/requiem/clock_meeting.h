#pragma once
// The first meeting with Maria, in Marble Gallery's clock room. The game
// keeps it apart from the stage: a copy of the clock room (stage mar, room 0,
// on the disc as a boss area) that Marble Gallery's boss teleport leads to
// until the meeting is on record (kEvent), after which the way leads to the
// ordinary clock room. Our own implementation of the rules of the original's
// two actors (sotn-decomp: src/boss/mar, US). The conversation is the
// stage's cutscene script (cutscene.h), which brings both in (entity 0x1F,
// the guide, and 0x20, Maria) and trades flags with them.
//
// Flags (g_CutsceneFlags): 1 Alucard is well inside; 4 to 0x1000 set by the
// script as the talk moves on, each starting Maria's next pose; 0x2000 she
// is gone; 2 the script lets Alucard go.
//
// The guide holds right until Alucard is past the middle, taps left so he
// faces her, then holds nothing until flag 2; there is no pausing meanwhile.
// As it goes, the statue at the upper left changes sides.
//
// Maria waits, talks and, her farewell said, runs right at 1.5 px a frame,
// leaps onto the ledge there and runs off the screen. Start (the script's
// skip) sends her straight to the run. Her pictures are the stage's
// animation set 2 in palette 0x210; the timings are read from the disc with
// the script (CutsceneData::anims).
#include <cstdint>
#include <vector>

#include "requiem/fixed.h"

namespace rq {

struct CutsceneData;

struct ClockMeeting {
  static constexpr int kEvent = 26;               // TIMEATTACK_EVENT_FIRST_MARIA_MEET
  static constexpr int kGuideId = 0x1F, kMariaId = 0x20;
  static constexpr int kSet = 2, kPalette = 0x210;
  static constexpr int kInsideX = 0x21, kTurnX = 0xB1;            // Alucard, screen px
  static constexpr int kLeapX = 184, kLedgeY = 0x83, kOffX = 256, kGoneX = 272;
  static constexpr fx kRunSpeed = FX_ONE * 3 / 2, kLeapSpeed = -4 * FX_ONE, kGravity = FX_ONE * 3 / 16;
  static constexpr int kStepVolume = 80;

  enum : uint32_t { F_INSIDE = 1, F_RELEASE = 2, F_FIRST_POSE = 4, F_LEAVE = 0x1000, F_GONE = 0x2000 };
  enum Step : int { Waiting = 1, LastPose = 11, Turning, Running, Leaping, RunningOff };

  bool guide = false;
  int guide_step = 0;
  uint16_t pad = 0;            // the buttons it holds for Alucard
  bool statue_due = false;     // the left statue changes sides this frame
  bool here = false;
  int step = 0;
  fx x = 0, y = 0, vx = 0, vy = 0;  // screen px, as the original keeps them
  int pose = 0, pose_timer = 0, frame = 0;
  struct Sound { int id, volume, pan; };
  std::vector<Sound> sounds;   // started this frame

  bool active() const { return guide || here; }
  void spawn(int id, int screen_x, int screen_y);
  // One frame, after the script. `player_x` is Alucard's place on the screen.
  void update(int player_x, uint32_t& flags, bool skipping, const CutsceneData& data);
  uint32_t hash() const;

 private:
  enum class Played { Ended, Holding, NewPose };
  void set_step(int s) { step = s; pose = pose_timer = 0; }
  Played animate(const CutsceneData& data, int which);
  void run(const CutsceneData& data);
};

}  // namespace rq
