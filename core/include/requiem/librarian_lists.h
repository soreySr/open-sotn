#pragma once
// The Master Librarian's other screens (librarian.h): Tactics, the Enemy
// list with each enemy's page, and the Sound test. Our own implementation
// of the rules of the original's (sotn-decomp: src/st/lib/e_shop.c, US:
// func_us_801B6324 tactics, func_us_801B6F30 the enemy list,
// func_us_801B8234 an enemy's page, func_us_801B8A00 the sound test).
//
// Each screen opens over 16 frames (its window spreading with the sine of
// an angle that rises 0x40 a frame) as the menu's card folds away, takes
// up, down and confirm, and on cancel waits for the card to be free, hands
// it the "come back" flag and shuts over 16 frames.
//
// Tactics: one line for each boss, in the order of the tactics table (your
// disc), shown down to the last boss met (7 rows, scrolling). A boss not
// yet met shows dashes; one met shows its name and the price (red when the
// gold is short; 0 once bought). Confirm buys (or replays) the tactics.
// TODO(verify): the tactics play a recorded fight (the original starts its
// demo player, D_80097C98); there is no demo player yet, so a choice only
// buys. The menu leaves Tactics out until there is one (librarian.cpp).
//
// The Enemy list: the bestiary's 146 entries in two columns, 7 rows shown
// (73 rows), each name once the enemy has been struck (dashes until then).
// Up and down move (scroll at the edges), left and right change column,
// R1/R2 jump 7 rows down and L1/L2 up. Confirm on a known entry closes the
// list (the music stops) and opens its page: the picture (MONSTER.BIN), the
// notes, its level (?? for the first), HP (???? past 9999), experience,
// strengths, immunities, weaknesses, absorptions and drops (the rare one
// hidden until it has dropped). Left and right on the page turn to the
// previous or next known enemy; cancel goes back to the list.
//
// The Sound test (a cleared game's menu): the songs by name; confirm plays
// one, cancel leaves.
#include <cstdint>
#include <string>
#include <vector>

namespace rq {

struct Status;

namespace lists {
constexpr int kRows = 7;
constexpr int kOpenFrames = 16;
constexpr int kBookEntries = 146;
}  // namespace lists

class LibrarianLists {
 public:
  enum Screen { NONE, TACTICS, ENEMIES, PAGE, SOUNDS };
  enum Step { S_WAIT, S_OPEN, S_CHOOSE, S_LEAVE, S_CLOSE, S_TO_PAGE, S_PAGE_LOAD, S_PAGE_OPEN, S_PAGE, S_TURN,
              S_PAGE_LEAVE, S_PAGE_CLOSE };

  bool active() const { return screen_ != NONE; }
  Screen screen() const { return screen_; }
  Step step() const { return step_; }
  void open(Screen s);
  // What the screens read and change: the gold, the bosses met (bit per
  // tactics item), the tactics bought, the enemies struck and their rare
  // drops seen. Sounds and a song to play come back.
  struct Io {
    Status* status = nullptr;
    std::vector<int> sounds;
    bool stop_music = false;
    int play_song = -1;  // a sound test song's music id
    bool sound_test = false, sound_test_over = false;  // it opens; it shuts
  };
  void update(uint32_t& flags, uint16_t tapped, uint16_t repeat, Io& io);
  uint32_t hash() const;

  // What the windows show.
  int t() const { return t_; }
  int angle() const { return angle_; }
  int row() const { return row_; }
  int column() const { return column_; }
  int scroll() const { return scroll_; }
  int max_scroll() const { return max_scroll_; }
  int rows() const { return rows_; }
  int page() const { return page_; }  // the enemy whose page is up

  // The tables' text (your disc), in plain letters.
  static int tactics_count();
  static int tactics_item(int i);   // a tactics line's boss (its bit)
  static int tactics_price(int i);
  static std::string boss_name(int item);
  static int book_enemy(int entry);  // the enemy table id of a bestiary entry (-1 none)
  static std::string book_word(int i);  // 0 LV, 1 HP, 3 Exp, 4 Drop Items, 5 No., 7-10 Strong/Immune/Weak/Absorb
  static std::string drop_name(int prize);  // a prize drop's name (under 0x80)
  static std::string enemy_notes(int entry);  // the page's notes; '\n' between lines
  static int element_count();
  static int element_bit(int i);
  static std::string element_name(int i);   // HOL, DRK, ... as the page lists them
  static std::string unknown_mark(int i);   // 0 "????????" (a rare drop not seen), 1 "????" (HP past 9999)
  static int song_count();
  static std::string song_name(int i);
  static int song_id(int i);
  // The entry an enemy table id counts for when struck (-1 none).
  static int book_entry_of(int table_id);

  // The enemies struck (bit per entry) and their rare drops seen.
  static bool known(const Status& s, int entry);
  static bool rare_known(const Status& s, int entry);

 private:
  void step_open(bool opening);
  void choose_tactics(uint16_t tapped, uint16_t repeat, Io& io);
  void choose_enemy(uint16_t tapped, uint16_t repeat, Io& io);
  void choose_song(uint16_t tapped, uint16_t repeat, Io& io);
  void move_rows(uint16_t repeat, bool paging, Io& io);

  Screen screen_ = NONE;
  Step step_ = S_WAIT;
  int t_ = 0, angle_ = 0;
  int row_ = 0, column_ = 0, scroll_ = 0, max_scroll_ = 0, rows_ = 0;
  int page_ = 0, wait_ = 0;
};

}  // namespace rq
