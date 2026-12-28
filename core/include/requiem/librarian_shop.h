#pragma once
// The Master Librarian's shop screens (librarian.h): buying items and
// selling gems. Our own implementation of the rules of the shop's list,
// panel and description windows (sotn-decomp: src/st/lib/e_shop.c, US:
// func_us_801B2BE4, func_us_801B4830, func_us_801B5068, func_us_801B56E4).
//
// The stock (LIB.BIN, read from your disc): a list of (category, unlock
// level, item, price) for buying and (category, item, price) gems for
// selling. An item is offered once the castle's "unlock level" reaches its
// own: one step for each milestone passed (meeting Maria after the
// Hippogryph, Richter's scene after the Minotaur and Werewolf, the Soul of
// Bat, meeting Maria in the Center, the inverted castle, Death's scene, the
// Galamoth record; a cleared game: all). Special levels: 0xFF the Jewel of
// Open (only until it is found), 0x80 the castle map (only until bought),
// 0x81-0x85 the five magic scrolls (only while their spell is unknown, and
// at the level the scroll table gives).
//
// How many of each can still be bought: 99 less those carried and worn
// (hands count both hands; an accessory both rings); a relic or document
// one, or none once had. Gems: how many are carried.
//
// The list window opens over 16 frames (its halves spreading with the sine
// of an angle that rises 0x40 a frame), shows 7 rows 12 px apart and
// scrolls past them. Up and down move (by 7 with R1/R2, L1/L2), left and
// right choose how many (1 up to the stock), confirm buys (or sells) if
// the gold is there, then the librarian nods; cancel waits for the menu's
// card to be free, gives it the "come back" flag and shuts over 16 frames.
// The description window opens 24 frames after the list starts and the
// panel (gold, how many carried, what the item would do to ATT and DEF and
// the stats) 16 frames after; both shut when the list does.
//
// The librarian's thanks are spoken as he nods (librarian.h). The original
// holds both back while a line before them dies away; here he nods at once.
//
// TODO(verify): the panel's stat comparison for accessories puts the
// ring in whichever slot loses less (as the original); spells are only
// remembered (no spell system yet).
#include <cstdint>
#include <string>
#include <vector>

namespace rq {

struct Status;
struct Relics;
struct ItemDb;

namespace shop {
enum Category { HAND, HEAD, BODY, CAPE, ACCESSORY, RELIC, DOCUMENT };
constexpr int kRows = 7;          // rows shown at once
constexpr int kOpenFrames = 16;   // a window spreading open (or shut)
constexpr int kDescDelay = 0x18;  // the description waits this long, then opens
constexpr int kPanelDelay = 0x10;
}  // namespace shop

struct ShopLine {
  int category = 0;
  int id = 0;
  int price = 0;
};

// What the shop needs to know of Alucard and the castle.
struct ShopHoldings {
  const Status* status = nullptr;
  const Relics* relics = nullptr;
  uint32_t spells = 0;      // the spells learnt (bit n: spell n)
  bool map_bought = false;
  int unlock_level = 0;
};

// How much of his stock he offers: one more for each milestone behind Alucard
// (Maria after the Hippogryph, his last word in the Colosseum, the Soul of Bat,
// Maria in the Center, the inverted castle), and everything with a finished
// file. The original's other two, Death's scene and Galamoth, belong to the
// inverted castle.
struct CastleFlags;
int stock_level(const CastleFlags& castle, bool soul_of_bat, bool finished);

// A purchase or sale for the game to carry out.
struct ShopDeal {
  ShopLine line;
  int count = 0;
  bool sale = false;
};

class LibrarianShop {
 public:
  enum Step { S_NONE, S_WAIT, S_OPEN, S_CHOOSE, S_THANKS, S_LEAVE, S_CLOSE };
  // A window's spread: t counts the frames (0-16), angle its sine's angle.
  struct Window { int t = 0, angle = 0; bool shown = false; };

  // Up, or its side windows still shutting.
  bool active() const { return step_ != S_NONE || panel_.shown || desc_.shown || panel_wait_ || desc_wait_; }
  bool selling() const { return selling_; }
  // Opens the list: the stock from the tables and what Alucard has.
  void open(bool selling, const ShopHoldings& h);
  // One frame. `flags` are the scene's (librarian.h); `gold` Alucard's.
  // A deal made this frame comes back in `deal`; sounds in `sounds`.
  void update(uint32_t& flags, uint16_t tapped, uint16_t repeat, int gold, std::vector<ShopDeal>& deals,
              std::vector<int>& sounds);
  uint32_t hash() const;

  // What the windows show.
  const std::vector<ShopLine>& lines() const { return lines_; }
  int stock(int i) const { return i >= 0 && i < int(stock_.size()) ? stock_[size_t(i)] : 0; }
  int quantity(int i) const { return i >= 0 && i < int(qty_.size()) ? qty_[size_t(i)] : 0; }
  int row() const { return row_; }
  int scroll() const { return scroll_; }
  int max_scroll() const { return max_scroll_; }
  int chosen() const { return row_ + scroll_; }
  int shown_item() const { return desc_item_; }  // the line the description shows
  Step step() const { return step_; }
  const Window& list() const { return list_; }
  const Window& panel() const { return panel_; }
  const Window& desc() const { return desc_; }

  // The tables' text: a name for a relic or document line, its description,
  // the "SOLD OUT" mark and the panel's words (0 "Number", 1 "Equipped",
  // 2 "Not equipped"; 4 "ATT", 5 "DEF"), in the menu font's letters.
  static std::string line_name(const ShopLine& l);
  static std::string line_description(const ShopLine& l);
  static std::string sold_out();
  static std::string word(int i);
  // How many of an item Alucard carries and wears (the stock's rule).
  static int owned(const ShopLine& l, const Status& s, bool selling);
  // A relic line's relic number, a magic scroll's spell (scroll 1-5); -1 none.
  static int relic_of(int id);
  static int scroll_spell(int scroll);

 private:
  void step_window(Window& w, bool opening);
  void choose(uint16_t tapped, uint16_t repeat, int gold, std::vector<ShopDeal>& deals, std::vector<int>& sounds);

  Step step_ = S_NONE;
  bool selling_ = false;
  std::vector<ShopLine> lines_;
  std::vector<int> stock_, qty_;
  int row_ = 0, scroll_ = 0, max_scroll_ = 0;
  Window list_, panel_, desc_;
  int panel_wait_ = 0, desc_wait_ = 0, desc_item_ = 0;
  bool closing_ = false;
};

}  // namespace rq
