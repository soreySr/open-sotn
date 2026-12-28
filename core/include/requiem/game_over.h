#pragma once
// The game over screen, after Alucard's death (behaviour: decomp
// HandleGameOver). The last picture of the game stands while the music dies
// away, then runs down the screen, each column at its own pace, off the
// picture behind it; the words light up and flash; the song plays; it all
// goes dark and the title screen follows. Start cuts the song short once
// the words stand still.
//
// Only a game begun at the title screen comes here. Test runs have nowhere
// to go back to: there the room starts over (Game::step).
//
// The pictures are "gameover_bg" and "gameover_words" (its four stages, one
// above the other) in menu.rqmn; without them, plain stand-ins. The length
// of the song is a game table, so the timing never hangs on the sound.
#include <array>
#include <cstdint>

#include "requiem/framebuffer.h"
#include "requiem/menu_graphics.h"

namespace rq {

class GameOver {
 public:
  enum class Phase : uint8_t { Hush, Melt, Kindle, Flash, Stand, Listen, Darken, Over };
  static constexpr int MU_LAND_OF_BENEDICTION = 0x33E;
  static constexpr int kHushFrames = 64;    // the old music (or, skipping, the song) dying away
  static constexpr int kMeltFrames = 96, kKindleFrames = 64, kStandFrames = 512, kDarkenFrames = 128;
  static constexpr int kStages = 4, kStageFrames = 4;  // the words' pictures

  // The music playing as he died and how loud (0-128), and a random seed.
  GameOver(int music, int volume, uint32_t seed);

  // One frame; true once it is over.
  bool step(bool start);

  Phase phase() const { return phase_; }
  int music() const;
  int volume(int full) const;  // `full`: the options' music volume, 0-128
  // The game's last picture is still needed under draw().
  bool shows_game() const { return phase_ <= Phase::Kindle || elapsed_ < kLongestFall; }
  // Draws over `fb`, which holds the game's last picture while shows_game().
  // `cover`: the background zoomed to fill a wide picture, as the title's.
  void draw(Framebuffer& fb, const MenuGraphics* g, bool cover) const;
  uint64_t hash() const;

  // One column of the melting picture: where its ends have got to.
  struct Drip { int wait = 0, clinging = 0, top = 0, bottom = SCREEN_H; };
  const Drip& drip(int x) const { return drips_[size_t(x)]; }

 private:
  static constexpr int kLongestFall = 400;  // by then every column is off the screen
  void enter(Phase p) { phase_ = p; left_ = frames_of(p); }
  static int frames_of(Phase p);
  void run_down();
  uint32_t rand();
  int brightness() const;
  void draw_words(Framebuffer& fb, const MenuGraphics* g, int y) const;

  Phase phase_ = Phase::Hush;
  int left_ = kHushFrames;  // frames of this phase to go
  int elapsed_ = 0;         // since the picture began to run
  int cut_ = -1;            // skipped: frames the song still has
  int old_music_, old_volume_;
  uint32_t seed_;
  std::array<Drip, size_t(MAX_VIEW_W)> drips_;
};

}  // namespace rq
