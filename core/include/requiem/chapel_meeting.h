#pragma once
// Maria in the Royal Chapel, in the Silver Ring's room: the scene's two
// actors. Our own implementation of the rules of the original's
// EntityCutsceneStage and EntityCutsceneMaria (sotn-decomp:
// src/st/dai/e_cutscene_actors.c, US). The conversation is the stage's
// cutscene script (cutscene.h, cutscene.json "dai"), started as its object
// (type 69) comes into the original's window round its screen, unless the
// castle remembers it (UpperFlag::MetMariaDai): a wider picture doesn't bring
// it on any sooner, as he may be among the spikes or in the grille's mist. Its event timeline brings both actors in (entity
// 70, the guide, and 71, Maria) and trades flags with them.
//
// The guide turns Alucard back into himself (tapping his form's button),
// walks him left to room x 368, raises F_IN_PLACE and keeps him still. The
// view meanwhile slides over, 1 px a frame, until he stands at 176 px across
// the original's screen rather than 128, so that both are in the picture. At
// F_LEAVING it slides back, and once it has and Maria is past him (F_PAST) he
// is let go. Until then there is no pausing, and enemies hold still.
//
// Maria waits until the talk is over (F_TALKED), turns, runs right at 1.5 px
// a frame, leaps up the step at Alucard and another further on, and is gone
// past room x 544: she goes on running after he is let go. Her pictures are
// the stage's animation set 15 in palette 0x251, her three animations are
// read from the disc with the script (CutsceneData::anims).
//
// Start skips the talk, not her run: the script hands out its flags at once
// and both actors finish their parts. As in the original it can be skipped
// from the moment the first box opens.
#include <cstdint>
#include <vector>

#include "requiem/fixed.h"

namespace rq {

struct CutsceneData;

struct ChapelMeeting {
  static constexpr int kGuideId = 70, kMariaId = 71;
  static constexpr int kSet = 15, kPalette = 0x251;
  static constexpr int kPlaceX = 368;                          // Alucard, room px
  static constexpr int kLeadAlone = 128, kLeadTogether = 176;  // Alucard's place across the screen
  static constexpr int kPastX = 448, kGoneX = 544;             // Maria, room px
  static constexpr int kStepVolume = 80;
  static constexpr int kGiveUp = 300;                          // frames without a step to his place

  enum : uint32_t { F_IN_PLACE = 1, F_LEAVING = 2, F_TALKED = 4, F_PAST = 8 };
  enum class Guide : uint8_t { None, Leading, Showing, Returning };
  enum class Act : uint8_t { Away, Waiting, Turning, Running, Leaping };

  // What the actors go by this frame.
  struct View {
    int player_x = 0;          // Alucard, room px
    uint16_t form_button = 0;  // the button of the form he is in; 0 himself
    int cam_x = 0;
    uint32_t clock = 0;
  };
  struct Sound { int id, volume, pan; };

  bool due = false;            // its object is here, not yet in the original's window
  int due_x = 0, due_y = 0;    // room px

  Guide guide = Guide::None;
  uint16_t pad = 0;            // the buttons it holds for Alucard
  int still = 0, last_x = 0;   // frames he has stood in one spot on the way there
  int place_x = -1;            // where to put him this frame (room px; -1 nowhere)
  int lead = kLeadAlone;       // his place across the screen, for the camera
  bool may_skip = false;       // a box has opened
  bool passed = false;         // she is past him (F_PAST, which a script may take back)

  Act act = Act::Away;
  int leg = 0;                 // which stretch of her run: 0 to Alucard, 1 past him, 2 out
  fx x = 0, y = 0, vy = 0;     // room px
  int pose = 0, pose_timer = 0, frame = 0;
  std::vector<Sound> sounds;   // started this frame

  bool holding() const { return guide != Guide::None; }
  bool here() const { return act != Act::Away; }
  bool active() const { return holding() || here(); }
  void spawn(int id, int room_x, int room_y);
  // One frame, after the script.
  void update(const View& v, uint32_t& flags, const CutsceneData& data);
  uint32_t hash() const;

 private:
  void steer(const View& v, uint32_t& flags);
  void perform(const View& v, uint32_t& flags, const CutsceneData& data);
  void begin(Act a) { act = a; pose = pose_timer = 0; }
  int play(const CutsceneData& data, int which);  // as play_pairs (anim_pairs.h)
};

}  // namespace rq
