#pragma once
// The talks of Richter's fight (richter.h) and the one in the throne room
// once he is free: who holds Alucard's buttons, the white over the picture,
// and the two actors of the last. Our own implementation of the rules of
// the original's src/boss/bo6/e_cutscene_actors.c and
// src/st/top/post_richter_cutscene.c; the talks themselves are the stages'
// cutscene scripts (cutscene.h), whose timelines bring these in.
//
// Richter's room (stage bo6):
//   0x18 walks Alucard left to x 192 before the fight, still until the talk
//        is over;
//   0x1B at half Richter's strength: walks him to the far side of the room,
//        facing Richter, still until he has finished laughing;
//   0x1A Richter has fallen: the picture flickers white, the talk, a slow
//        white out. The bad ending follows (ending.h);
//   0x19 the orb is broken: he is turned to Richter; once Shaft's shade has
//        spoken the picture goes white, and he is in the throne room.
// The throne room (stage top):
//   0x24 Alucard, 0x25 Richter standing, 0x26 Maria coming in.
// Once they have talked 0x24 goes on: it walks him left, jumping from x 624,
// to the way up to the inverted castle at x 320, and holds up there, which
// sends him off (Game::check_way_up). In the Axe Lord armor, which can't look
// up, he is let go instead, as in the original, to walk there himself.
// Ours alone: any other shape is left first, and if he doesn't get there he
// is sent off from where he stands, so that the scene always ends.
#include <cstdint>
#include <vector>

#include "requiem/fixed.h"

namespace rq {

struct CutsceneData;

struct RichterScene {
  static constexpr int kWalkIn = 0x18, kFreed = 0x19, kFallen = 0x1A, kHalfway = 0x1B;
  static constexpr int kThrone = 0x24, kRichter = 0x25, kMaria = 0x26;
  static constexpr int kRichterPalette = 0x8230, kMariaPalette = 0x208;
  static constexpr int kEvent = 14;            // TIMEATTACK_EVENT_SAVE_RICHTER
  static constexpr int kThroneX = 896, kThroneY = 947;  // where he stands in top_02 afterwards
  static constexpr int kThroneMusic = 0x31B;
  static constexpr uint32_t kTalkOver = 0x60;  // the cues that send him on, given again as that talk ends
  static constexpr int kWayUpX = 320, kWalkLimit = 720, kLookLimit = 64;  // frames

  // What it sees of the fight.
  struct View {
    int x = 0;              // Alucard, room px
    bool grounded = false, faces_left = false;
    uint16_t form_button = 0;  // the button that ends the shape he is in (0: his own)
    int richter_x = 0;
    uint32_t frame = 0;
    int cam_x = 0;
    bool armored = false;      // in the Axe Lord armor
  };
  struct Actor {
    bool here = false, flip = false;
    fx x = 0;               // room px
    int y = 0, set = 0, frame = 0, palette = 0;
    int step = 0, pose = 0, pose_timer = 0;
  };

  int guide = 0, guide_step = 0;  // the entity that holds him (its id), 0 none
  int fade = 0;                   // 0x19 or 0x1A
  int fade_step = 0, wait = 0;
  int white = 0;                  // over the picture, 0-255
  bool hold = false;              // his buttons are `pad`
  uint16_t pad = 0;
  int place_x = -1;               // where to put him (room px, -1 nowhere)
  bool ended = false;             // the white out is complete
  bool stranded = false;          // he can't get to the way up: off from here
  Actor richter, maria;
  std::vector<int> sounds;

  bool active() const { return guide || fade || richter.here || maria.here; }
  void spawn(int id, int room_x, int room_y);
  void update(const View& v, uint32_t& cues, const CutsceneData* data);
  // He is on his way up: held still until the picture is white.
  void leave();
  uint32_t hash() const;

 private:
  void steer(const View& v, uint32_t cues);
  void whiten(uint32_t cues);
  void walk_maria(uint32_t cues, const CutsceneData* data, int cam_x);
  bool out_of_shape(const View& v);
};

}  // namespace rq
