#pragma once
// The small words that pop up by Alucard: GUARD when a blow can't hurt him,
// POISON, CURSE and STONE as one takes hold, and what a potion, the faerie or
// a Shield Rod's blessing has just given him ("STR up", "resist fire").
// Drawing only: nothing in play reads them back, and they are not hashed.
//
// Behaviour as the original's EntityGuardText (sotn-decomp: src/dra/7879C.c;
// US), written as our own. The words' places on the texture page, their
// colours and their layouts are a table on your disc.
//
// A word waits until his feet are on something, then opens 32 px below his
// middle, where he is at that moment (it doesn't go along with him). It
// swells and shrinks once while it is held 56 frames, then is drawn out into
// a line that shoots off to the right. GUARD is over then. The others come
// back along the top from the right, dropping specks, stop with a clink near
// the middle of the screen, are held 96 frames, and shoot off to the left.
#include <cstdint>
#include <vector>

#include "requiem/fixed.h"
#include "requiem/fx_draw.h"

namespace rq {

class Framebuffer;
struct SpriteBank;

// The words, by their rows in the table. The two PARTs only show beside
// another word; NONE_A and NONE_B are never asked for.
namespace status_word {
enum { GUARD, POISON, CURSE, STONE, NONE_A, PART_UP, PART_RESIST, NONE_B,
       DEF, ATTACK, LCK, INT, STR,
       FIRE, ICE, THUNDER, LESS_CURSE, HOLY, LESS_STONE, DARK, COUNT = 21 };
}

struct StatusWords {
  enum class Phase : uint8_t { Waiting, Opening, Held, Leaving, Returning, Resting, Going };
  struct Speck { int x = 0, y = 0, left = 0; };
  struct Word {
    int which = 0;
    Phase phase = Phase::Waiting;
    fx x = 0, y = 0, vx = 0;        // its middle, px of the original's screen
    fx home = 0;                    // where it rests on its way back
    int timer = 0, swell = 0;
    int half_w = 0, half_h = 0;     // as it is drawn
    int natural = 0;                // half its picture's width
    std::vector<Speck> specks;
    bool shown() const { return phase > Phase::Opening; }
  };
  std::vector<Word> words;
  bool clink = false;               // one has just stopped at the top
  bool stood = false;               // he was on the ground last frame

  void clear() { *this = StatusWords{}; }
  void say(int which);
  // One frame, after his own. His place is in px of the original's screen;
  // `margin` is how much wider the picture is on each side.
  void update(fx his_x, fx his_y, bool on_ground, int margin);
  // The words' pieces, in the original's screen px (FxPrim::screen).
  void show(FxList& out) const;
};

// Which word a drink's or a blessing's effect ends with (Status::Buff); -1: none.
int word_for_buff(int buff);
// The engine's own name for a word, for its stand-in.
const char* status_word_name(int which);

// Draws them, the original's screen `screen_x` px into the picture. Without
// the pictures: labelled boxes of their size.
void draw_status_words(Framebuffer& fb, const StatusWords& words, const SpriteBank* bank, int screen_x);

}  // namespace rq
