#pragma once
// What follows once Richter has been killed: a film, the talk on the cliff
// across the lake from the castle, the credits, and back to the title screen;
// and the film that plays once he is free, before the throne room. Our
// own implementation of the rules of the original's src/st/sel/ending.c,
// cutscene.c and credits.c (sotn-decomp, US); the talk, the credits' lines,
// the poses and the pictures come from your disc (import_ending.cpp and the
// "sel" entry of cutscene.json).
//
// Which one: Worst if Alucard never met Maria in the Center (he has no Holy
// Glasses and is alone on the cliff), Bad if he did (she is there too). Freed
// is only the white and its film; the game goes on after it.
//
// In order:
//   Whiteout  the white that ended the fight sinks to black, 4 a frame
//   Film      320 px wide (movie.h; END_WS, or TYK_WS for Freed), if the disc
//             gave one. Start, Cross or Circle ends it at once.
//   Cliff     256 px wide. The picture comes out of the dark, 2 a frame,
//             while the foreground slides right into place from 64 px left of
//             it (1/8 px a frame alone, 1/4 with Maria). Once it is light the
//             script may start talking (cue 0) and Alucard runs on (cue 2);
//             cue 3 sends him off again, 4 to 6 move Maria. The script's cue 1
//             ends it: 1 a frame back to dark.
//   Credits   384 px wide: a line every 19 px, rising 1 px every 4 frames.
//             Letters are set down one a frame below the picture's foot, which
//             is never seen, but reading a line's heading holds the roll still
//             for that frame. At the end it stands still for 1024 frames.
//   Fade      2 a frame to black, then it is over.
// As in the original, no button cuts anything but the film short. (Those
// buttons are the PSP version's; the PlayStation's own player isn't
// decompiled.)
#include <cstdint>
#include <string>
#include <vector>

#include "requiem/cutscene.h"
#include "requiem/fixed.h"
#include "requiem/movie.h"

namespace rq {

// The credits' lines, from sprites/credits.txt.
struct CreditsText {
  struct Line {
    int gap = 0;                // px of extra room above it
    int column = 0;             // where it starts, in 4 px steps
    std::vector<int> letters;   // Shift-JIS codes; 0x8140 a space
  };
  std::vector<Line> lines;
};
// One line each: how it is set off (first, line, entry, section), its column
// and its text. \\ is a backslash and \xHHHH a letter by its Shift-JIS code.
bool parse_credits(const std::string& text, CreditsText& out, std::string& error);
bool load_credits(const std::string& path, CreditsText& out, std::string& error);

// The credits rising up the screen.
struct CreditsRoll {
  static constexpr int kWidth = 384, kLeft = 24, kLineStep = 19, kFramesPerPx = 4, kLastHold = 1024;

  void start(const CreditsText* text);
  bool step();  // one frame; false once they are over
  int risen() const { return risen_; }
  // Where a line's top is on the screen now.
  int line_y(size_t line) const;
  const CreditsText* text() const { return text_; }
  uint32_t hash() const;

 private:
  void rise();
  const CreditsText* text_ = nullptr;
  std::vector<int> tops_;          // each line's place before the roll starts
  size_t line_ = 0, letter_ = 0;   // the next letter to set down
  bool setting_ = false;           // the line is being set (else it waits for room)
  int room_in_ = 0;                // frames until there is room for the next line
  int tick_ = 0, risen_ = 0, hold_ = 0;
};

struct Ending {
  enum class Kind : uint8_t { Worst, Bad, Freed };
  // Whether the game is over after it, and the file marked as finished
  // (save.h). The owner's rule until there is an inverted castle: Richter's
  // death counts, and so does freeing him, once Alucard is on his way up to
  // that castle (Game::check_way_up). In the original neither does: only the
  // two endings after Dracula (HandleEnding, dra/game_handlers.c, marks it
  // for ENDING_GOOD and ENDING_BEST alone).
  static constexpr bool finishes(Kind k) { return k != Kind::Freed; }
  enum class Phase : uint8_t { Off, Whiteout, Film, Cliff, Credits, Fade, Over };
  static constexpr int kFilmSound = 0x600, kFreedFilmSound = 0x601;  // music IDs (ending.json, "films")
  static constexpr int kRockSet = 1, kMariaSet = 3, kMariaWalkSet = 4;
  static constexpr int kRockPalette = 0x200, kMariaPalette = 0x258;
  static constexpr int kRockX = 92, kRockY = 208;

  struct Actor {
    bool here = false, flip = false;
    fx x = 0;                    // on the foreground, which slides
    int y = 0, set = 0, frame = 0;
    int step = 0, pose = 0, pose_timer = 0;
  };

  Kind kind = Kind::Worst;
  Phase phase = Phase::Off;
  int white = 0;                 // Whiteout: 255 to 0
  int dark = 0;                  // over the cliff and the credits, 0-255
  int slide = 0;                 // the foreground's place, in 1/65536 px
  int ripple = 0;                // the water's phase, 4096 a turn
  uint32_t cues = 0;
  Actor alucard, maria;
  Dialogue talk;
  CreditsRoll roll;
  int stream = 0;                // the song or line on now, for Game::music_id
  std::vector<int> sounds;       // effects started this frame

  // `data` is the "sel" cutscenes, null without a disc: then a plain
  // timetable gives the cues. `text` may be empty (a stand-in roll then).
  void start(Kind which, const CutsceneData* data, const CreditsText* text, const Dialogue::Glyphs* letters);
  // The film for this ending; without one it goes straight on.
  void show(Movie which) { film_ = std::move(which); }
  void step(bool skip = false);  // skip: a button that ends the film was pressed
  bool active() const { return phase != Phase::Off && phase != Phase::Over; }
  bool over() const { return phase == Phase::Over; }
  int canvas_width() const {
    if (phase == Phase::Film) return kFilmWidth;
    return phase == Phase::Credits || phase == Phase::Fade ? CreditsRoll::kWidth : 256;
  }
  static constexpr int kFilmWidth = 320;
  const Movie& film() const { return film_; }
  int film_picture() const { return film_.picture_at(age_); }
  const CutsceneData* data() const { return data_; }
  int slide_px() const { return slide / 65536; }
  uint32_t hash() const;

 private:
  enum Beat : uint8_t { Dawn, Talking, Dusk };
  void begin_cliff();
  void step_cliff();
  void move_alucard();
  void move_maria();
  void timetable();
  bool play(Actor& a, int which);  // one of the disc's animations; false once it has ended
  const CutsceneData* data_ = nullptr;
  const CreditsText* text_ = nullptr;
  CreditsText own_text_;
  Movie film_;
  Beat beat_ = Dawn;
  int age_ = 0;                  // frames of this phase
  bool scripted_ = false;
};

}  // namespace rq
