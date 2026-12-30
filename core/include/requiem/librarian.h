#pragma once
// The Master Librarian in the Long Library (room lib 4): our own
// implementation of the rules of the stage's librarian entities (sotn-decomp:
// src/st/lib/e_shop.c, US): the guide that walks Alucard up to the desk
// (func_us_801AFE0C), the librarian in his chair (EntityLibrarianChair),
// the trigger by the door (func_us_801B5F84) and the shop's first menu
// (func_us_801B15C0). The talk itself is the stage's cutscene script
// (cutscene.h); its switch reads whether he has been met (met_librarian)
// and whether Alucard has just come back from a menu screen.
//
// Flags (the script's g_CutsceneFlags, shared with Dialogue):
//   1 Alucard has reached the desk (the box opens), 2 .. 0x20 the talk's
//   steps (the librarian's next animation each), 0x40 step in to the desk,
//   0x80 a returning visit's greeting, 0x100 the shop is closed, 0x200 open
//   the menu (cleared by the menu as it settles), 0x400 a menu screen is up,
//   0x800 a nod (0x30 frames), 0x1000 sit still, 0x2000 the script lets
//   Alucard go.
//
// The trigger: past screen x 0xE0 with room y 0x60 up to 0xA0, which is his door.
// The same room goes on below him, with a door of its own; nothing starts there.
//
// The guide pins Alucard: at x 0xE8 while the box opens, at 0x74 (screen)
// in front of the desk while the shop is up; leaving, it walks him right
// for 32 frames. It puts itself away once he is past x 0xFF.
//
// The chair: standing left of x 0x38 and jumping up into it (screen y under
// 201, moving up) bounces him up with Alucard, sound and all, and counts
// the hits: the first gives a life vessel, 64 in all the Axe Lord Armor,
// 16 without touching the ground the Ring of Arcana, 24 so (once the
// inverted castle is open) the Dracula Tunic. Each prize once (the
// LIBRARIAN_DROPS castle flags). It sits back down at screen y 172.
//
// The menu: a card that spins open over 64 frames (its corners turning
// with the cosine of an angle that goes up 0x40 a frame), the entries in
// rows 16 px apart, a dark red bar on the one chosen. Up and down move,
// confirm picks, cancel (or Exit) says goodbye: 32 frames, then flag 0x100,
// and the card spins shut. Its entries come from your disc (the stage's
// menu lists and their labels).
//
// Buy item and Sell gem open the shop screens (librarian_shop.h): the card
// folds down to the chosen entry over 24 frames and moves aside as the
// screen's title (left and down for the first two rows, down for the rest,
// narrower for the first three), waits for the screen to hand it back the
// "open" flag, then unfolds again over 24 frames.
// Tactics, Enemy list and Sound test fold the card the same way and open
// their screens (librarian_lists.h). Tactics is left out of the menu for
// now (owner's decision, Dec 28 2026): there is no player for its fights.
//
// His room has its own tune, kept as notes (Game::tune_id): it starts as the
// guide comes in, with the talk or on a return visit, and the stage's song
// is silent under it. The sound test stops it and starts it over as it shuts.
// It ends as he walks out past the guide's mark.
// Three lines are spoken in the shop, over the tune: Alucard's as a screen is
// chosen (the sound test aside, which wants quiet), the librarian's thanks as
// goods change hands, and his farewell. A line cuts short the one before it.
// Nothing waits for them: the nod and the leaving keep their own times.
// The menu's letters use the menu font; the original types them with the
// BIOS font into a texture (func_us_801B0FBC).
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "requiem/fixed.h"
#include "requiem/librarian_lists.h"
#include "requiem/librarian_shop.h"

namespace rq {

struct Player;

namespace librarian {
enum : uint32_t {
  F_AT_DESK = 1, F_GREET = 2, F_TALK_A = 4, F_TALK_B = 8, F_TALK_C = 0x10, F_TALK_D = 0x20, F_STEP_IN = 0x40,
  F_WELCOME = 0x80, F_CLOSED = 0x100, F_MENU = 0x200, F_SCREEN = 0x400, F_NOD = 0x800, F_STILL = 0x1000,
  F_RELEASE = 0x2000,
};
// The script's actors (lib.h): the guide and the shop's menu.
constexpr int GUIDE_ID = 0x23, MENU_ID = 0x26;
// The chair's prizes (castle flag LIBRARIAN_DROPS bits).
enum : uint8_t { PRIZE_VESSEL = 1, PRIZE_AXE_LORD = 2, PRIZE_ARCANA = 4, PRIZE_TUNIC = 8 };
// What a menu entry opens (the label tables' order).
enum Entry { BUY, TACTICS, ENEMY_LIST, SOUND_TEST, EXIT, SELL_GEM };
// The lines spoken in the shop (music ids).
constexpr int VO_INTERESTED = 0x3A9, VO_THANKS = 0x3AD, VO_FAREWELL = 0x3B2;
}  // namespace librarian

// What is being said in the shop. Heard only: nothing in play reads it.
struct ShopVoice {
  int line = 0;            // the line's music id, 0 none
  int gap = 0, left = 0;   // frames of quiet before it (it cut another short), then of the line
  int over = 0;            // the talk's own line that it speaks over
  bool active() const { return line != 0; }
  int heard() const { return gap ? 0 : line; }
  void say(int id);
  void stop() { line = gap = left = 0; }
  void update();
  static constexpr int kGap = 4;    // the disc's drive takes as long to fall silent
  static constexpr int kTail = 20;  // and holds this long after a line's end
};

struct LibrarianScene {
  // An animation as the original steps it (frames to hold, picture).
  struct Anim { int index = 0, timer = 0, frame = 2; };

  // What the room tells the scene about Alucard each frame.
  struct View {
    int x = 0;               // screen px
    int room_y = 0;          // room px: his room has another floor below it
    fx vy = 0;
    bool ground = false;
    bool high_jump = false, high_jump_rising = false;
    bool transformed = false;
    int gold = 0;
  };
  // What the scene asks of the room this frame.
  struct Asks {
    bool start_script = false;    // the door's trigger: the talk begins
    int pin_x = -1;               // put Alucard here (screen px)
    bool bounce = false;          // send his high jump on up (FIX(-8))
    std::vector<int> drops;       // prize drops to make at the chair (make_drop items)
    std::vector<int> sounds;
    bool met = false;             // the castle remembers the meeting
    bool stop_music = false;
    std::vector<ShopDeal> deals;  // bought or sold on a shop screen
  };

  bool here = false;              // the room has the librarian
  std::vector<std::pair<int, int>> walls;  // the alcove's sides (room px centres; 8 x 0x48 half sizes)
  // The trigger by the door.
  int trigger_step = 0;
  // The guide (steers Alucard).
  bool guide = false;
  int g_step = 0, g_sub = 0;
  uint16_t pad = 0;
  int hold = 0;                   // frames the pad is held (the original's demo_timer)
  bool locked = false;            // no pausing, the enemies held
  // The chair.
  int c_step = 0, c_timer = 0;
  Anim anim;
  int x = 0, y = 0;               // room px
  fx vy = 0;
  int z = 0x80;
  bool flip = false;
  int total_hits = 0, air_hits = 0;
  // The menu.
  bool menu = false;
  int m_step = 0, m_sub = 0, m_t = 0, m_angle = 0, m_sel = 0, m_timer = 0;
  std::vector<int> entries;       // the labels shown, in order
  int rows_h = 0;                 // half the card's height (entries * 8 + 4)
  // The shop screens (librarian_shop.h), and what they need to know,
  // filled in by the room before each frame.
  LibrarianShop shop;
  ShopHoldings holdings;
  // The other screens (librarian_lists.h), what they change, and the
  // music they ask for (-1 the stage's own, 0 none, else a song's id).
  LibrarianLists lists;
  Status* lists_status = nullptr;
  int music = -1;
  bool tune = false;              // the librarian's own tune plays
  bool finished = false;          // the file is marked as finished (save.h): the menu has the sound test
  ShopVoice voice;

  void place_chair(int room_x, int room_y, bool alucard);
  void spawn(int id, bool met);  // an actor the script brings in
  // One frame. `flags` is the script's; `prizes` the castle's LIBRARIAN_DROPS.
  Asks update(const View& p, uint32_t& flags, uint8_t& prizes, bool inverted_open, bool skipped,
              bool script_done, uint16_t tapped, uint16_t repeat);
  bool steering() const { return guide && hold > 0; }
  uint32_t hash() const;

  // The card's corners this frame (screen px, quad order 0 1 / 2 3) and
  // whether its face shows (else its back: the text hidden behind it).
  bool card(int (&cx)[4], int (&cy)[4], bool& face) const;
  static constexpr int kCardX = 0xC0, kCardY = 0x60, kCardHalfW = 0x2A;
  // While a screen is up: the chosen entry alone, moved aside as the
  // screen's title (func_us_801B12D0): its corners and the part of the
  // card's face (u, v) it shows.
  bool title(int (&cx)[4], int (&cy)[4], int (&u)[4], int (&v)[4]) const;

 private:
  void update_guide(const View& p, uint32_t& flags, Asks& a);
  void update_chair(const View& p, uint32_t& flags, uint8_t& prizes, bool inverted_open, Asks& a);
  void update_menu(uint32_t& flags, uint16_t tapped, uint16_t repeat, Asks& a);
  bool play(int which);
};

}  // namespace rq
