// The librarian's Tactics, Enemy list, enemy pages and Sound test
// (librarian_lists.h).
#include "requiem/librarian_lists.h"

#include <algorithm>

#include "requiem/cutscene.h"
#include "requiem/game_tables.h"
#include "requiem/input.h"
#include "requiem/librarian.h"
#include "requiem/sfx_ids.h"
#include "requiem/status.h"

namespace rq {

namespace {

// LIB.BIN tables (game_tables.json).
const GameTable<uint8_t> kTactics("librarian.tactics", 184);        // 23 x (category u16, boss u16, price u32)
const GameTable<uint32_t> kBossNames("librarian.boss_names", 29);   // by boss
const GameTable<uint32_t> kDropNames("librarian.drop_names", 24);   // the prizes' names
const GameTable<uint32_t> kBookWords("librarian.book_words", 11);
const GameTable<uint32_t> kSongNames("librarian.song_names", 33);
const GameTable<uint32_t> kElementNames("librarian.element_names", 11);
const GameTable<uint16_t> kElementBits("librarian.element_bits", 11);
const GameTable<uint32_t> kUnknownMarks("librarian.unknown_marks", 2);  // "????????", "????"
const GameTable<uint16_t> kSongs("librarian.songs", 33);
const GameTable<uint8_t> kListText("librarian.list_text", 1518);
const GameTable<uint16_t> kBook("librarian.book", 146);             // entry -> enemy table id
const GameTable<uint32_t> kNotes("librarian.enemy_notes", 146);
const GameTable<uint8_t> kNoteText("librarian.note_text", 5170);
const GameTable<uint16_t> kStruckCounts("enemy.book_lookup", 400);  // enemy table id -> entry + 1

int u16_at(const GameTable<uint8_t>& t, size_t at) { return int(t[at]) | int(t[at + 1]) << 8; }

template <typename T>
uint32_t lowest(const GameTable<T>& t) {
  uint32_t lo = 0xFFFFFFFFu;
  if (t.loaded())
    for (auto p : t) lo = std::min(lo, uint32_t(p));
  return lo;
}

// The block every list name lives in starts at the lowest pointer into it.
uint32_t list_base() {
  return std::min({lowest(kBossNames), lowest(kDropNames), lowest(kBookWords), lowest(kSongNames), lowest(kElementNames),
                   lowest(kUnknownMarks)});
}

// A name in the menu font's code (a letter is its code + 0x20, 0 a space;
// 0xFF then 0 ends it).
std::string menu_letters(uint32_t ptr) {
  if (!kListText.loaded() || ptr < list_base()) return {};
  std::string s;
  for (size_t at = ptr - list_base(); at < kListText.size();) {
    const uint8_t c = kListText[at++];
    if (c == 0xFF) {
      if (at >= kListText.size() || kListText[at] == 0) break;
      continue;
    }
    if (c >= 0x60) continue;  // a Japanese name's bytes: not in the menu font
    s.push_back(char(c + 0x20));
  }
  return s;
}

bool bit(const std::array<uint8_t, 19>& bits, int i) {
  return i >= 0 && i < 19 * 8 && (bits[size_t(i >> 3)] >> (i & 7) & 1);
}

}  // namespace

int LibrarianLists::tactics_count() { return kTactics.loaded() ? int(kTactics.size() / 8) : 0; }
int LibrarianLists::tactics_item(int i) {
  return i >= 0 && i < tactics_count() ? u16_at(kTactics, size_t(i) * 8 + 2) : 0;
}
int LibrarianLists::tactics_price(int i) {
  return i >= 0 && i < tactics_count() ? u16_at(kTactics, size_t(i) * 8 + 4) | u16_at(kTactics, size_t(i) * 8 + 6) << 16
                                       : 0;
}
std::string LibrarianLists::boss_name(int item) {
  return kBossNames.loaded() && item >= 0 && item < int(kBossNames.size()) ? menu_letters(kBossNames[size_t(item)]) : "";
}
int LibrarianLists::book_enemy(int entry) {
  if (!kBook.loaded() || entry < 0 || entry >= int(kBook.size())) return -1;
  return kBook[size_t(entry)] == 0xFFFF ? -1 : kBook[size_t(entry)];
}
std::string LibrarianLists::book_word(int i) {
  return kBookWords.loaded() && i >= 0 && i < int(kBookWords.size()) ? menu_letters(kBookWords[size_t(i)]) : "";
}
std::string LibrarianLists::drop_name(int prize) {
  return kDropNames.loaded() && prize >= 0 && prize < int(kDropNames.size()) ? menu_letters(kDropNames[size_t(prize)])
                                                                              : "";
}
std::string LibrarianLists::enemy_notes(int entry) {
  if (!kNotes.loaded() || !kNoteText.loaded() || entry < 0 || entry >= int(kNotes.size())) return {};
  const uint32_t base = lowest(kNotes);
  std::string s;
  for (size_t at = kNotes[size_t(entry)] - base; at < kNoteText.size();) {
    const int c = kNoteText[at++];
    if (c == 0) break;
    if (c == '@') { s.push_back('\n'); continue; }  // the original's line break
    if (c >= 0x80 && at < kNoteText.size()) {        // a two-byte (Shift-JIS) character
      const int a = sjis_to_ascii(c << 8 | kNoteText[at++]);
      if (a > 0) s.push_back(char(a));
      continue;
    }
    s.push_back(char(c));
  }
  return s;
}
int LibrarianLists::element_count() { return kElementBits.loaded() ? int(kElementBits.size()) : 0; }
int LibrarianLists::element_bit(int i) { return i >= 0 && i < element_count() ? kElementBits[size_t(i)] : 0; }
std::string LibrarianLists::element_name(int i) {
  return kElementNames.loaded() && i >= 0 && i < int(kElementNames.size()) ? menu_letters(kElementNames[size_t(i)]) : "";
}
std::string LibrarianLists::unknown_mark(int i) {
  return kUnknownMarks.loaded() && i >= 0 && i < 2 ? menu_letters(kUnknownMarks[size_t(i)]) : std::string(i ? 4 : 8, '?');
}
int LibrarianLists::song_count() { return kSongs.loaded() ? int(kSongs.size()) : 0; }
std::string LibrarianLists::song_name(int i) {
  return kSongNames.loaded() && i >= 0 && i < int(kSongNames.size()) ? menu_letters(kSongNames[size_t(i)]) : "";
}
int LibrarianLists::song_id(int i) { return i >= 0 && i < song_count() ? kSongs[size_t(i)] : -1; }
int LibrarianLists::book_entry_of(int table_id) {
  if (!kStruckCounts.loaded() || table_id < 0 || table_id >= int(kStruckCounts.size())) return -1;
  return int(kStruckCounts[size_t(table_id)]) - 1;
}
bool LibrarianLists::known(const Status& s, int entry) { return bit(s.enemies_struck, entry); }
bool LibrarianLists::rare_known(const Status& s, int entry) { return bit(s.rare_drops_seen, entry); }

void LibrarianLists::open(Screen s) {
  *this = LibrarianLists{};
  screen_ = s;
  step_ = S_WAIT;
}

void LibrarianLists::step_open(bool opening) {
  t_ = std::clamp(t_ + (opening ? 1 : -1), 0, lists::kOpenFrames);
  angle_ = t_ * 0x40;
}

// Up and down through the rows, scrolling at the edges; R1/R2 and L1/L2
// jump a page (to the last or first row first).
void LibrarianLists::move_rows(uint16_t repeat, bool paging, Io& io) {
  const int last = std::max(0, std::min(lists::kRows, rows_) - 1);
  auto moved = [&] { io.sounds.push_back(sfx::UI_MOVE); };
  if (repeat & BTN_DOWN) {
    if (row_ < last) { ++row_; moved(); }
    else if (scroll_ < max_scroll_) { ++scroll_; moved(); }
  } else if (repeat & BTN_UP) {
    if (row_ > 0) { --row_; moved(); }
    else if (scroll_ > 0) { --scroll_; moved(); }
  }
  if (!paging) return;
  if (repeat & (BTN_BAT | BTN_WOLF)) {
    if (row_ < last) { row_ = last; moved(); }
    else if (scroll_ < max_scroll_) { scroll_ = std::min(max_scroll_, scroll_ + lists::kRows); moved(); }
  } else if (repeat & BTN_MIST) {
    if (row_ > 0) { row_ = 0; moved(); }
    else if (scroll_ > 0) { scroll_ = std::max(0, scroll_ - lists::kRows); moved(); }
  }
}

void LibrarianLists::update(uint32_t& flags, uint16_t tapped, uint16_t repeat, Io& io) {
  if (screen_ == NONE || !io.status) return;
  Status& st = *io.status;
  switch (step_) {
    case S_WAIT:
      if (!(flags & librarian::F_SCREEN)) break;
      step_ = S_OPEN;
      row_ = column_ = scroll_ = 0;
      if (screen_ == TACTICS) {
        // Down to the last boss met.
        int last = -1;
        for (int i = 0; i < tactics_count(); ++i)
          if (st.bosses_met >> tactics_item(i) & 1) last = i;
        rows_ = last + 1;
      } else if (screen_ == ENEMIES) {
        rows_ = (lists::kBookEntries + 1) / 2;
      } else {
        rows_ = song_count();
      }
      max_scroll_ = std::max(0, rows_ - lists::kRows);
      if (screen_ == TACTICS) rows_ = std::min(rows_, lists::kRows);
      break;
    case S_OPEN:
      step_open(true);
      if (t_ == lists::kOpenFrames) {
        step_ = S_CHOOSE;
        if (screen_ == SOUNDS) io.stop_music = io.sound_test = true;  // the sound test starts in silence
      }
      break;
    case S_CHOOSE:
      if (screen_ == TACTICS) choose_tactics(tapped, repeat, io);
      else if (screen_ == ENEMIES) choose_enemy(tapped, repeat, io);
      else choose_song(tapped, repeat, io);
      break;
    case S_LEAVE:  // once the card is free, it is told to come back
      if (!(flags & librarian::F_MENU)) {
        flags |= librarian::F_MENU;
        step_ = S_CLOSE;
        io.sound_test_over = screen_ == SOUNDS;
      }
      break;
    case S_CLOSE:
      step_open(false);
      if (t_ == 0) {
        flags &= ~librarian::F_SCREEN;
        screen_ = NONE;
      }
      break;
    case S_TO_PAGE:  // the list shuts (half speed) and the page opens
      step_open(false);
      if (t_ == 0) {
        screen_ = PAGE;
        step_ = S_PAGE_LOAD;
        wait_ = 2;  // TODO(verify): the original waits for the CD to load the picture
      }
      break;
    case S_PAGE_LOAD:
      if (--wait_ <= 0) step_ = S_PAGE_OPEN;
      break;
    case S_PAGE_OPEN:
      step_open(true);
      if (t_ == lists::kOpenFrames) step_ = S_PAGE;
      break;
    case S_PAGE: {
      // Left and right: the previous or next enemy struck.
      int to = -1;
      if (repeat & BTN_RIGHT) {
        for (int i = page_ + 1; i < lists::kBookEntries && to < 0; ++i)
          if (known(st, i) && book_enemy(i) >= 0) to = i;
      } else if (repeat & BTN_LEFT) {
        for (int i = page_ - 1; i >= 0 && to < 0; --i)
          if (known(st, i) && book_enemy(i) >= 0) to = i;
      }
      if (to >= 0) {
        page_ = to;
        step_ = S_TURN;
      }
      if (tapped & BTN_BACKDASH) step_ = S_PAGE_LEAVE;
      break;
    }
    case S_TURN:  // the page shuts and opens again on the new enemy
      step_open(false);
      if (t_ == 0) {
        step_ = S_PAGE_LOAD;
        wait_ = 2;
      }
      break;
    case S_PAGE_LEAVE:
      if (!(flags & librarian::F_MENU)) step_ = S_PAGE_CLOSE;
      break;
    case S_PAGE_CLOSE:  // back to the list
      step_open(false);
      if (t_ == 0) {
        screen_ = ENEMIES;
        step_ = S_OPEN;
      }
      break;
  }
}

void LibrarianLists::choose_tactics(uint16_t tapped, uint16_t repeat, Io& io) {
  move_rows(repeat, false, io);
  Status& st = *io.status;
  if (tapped & BTN_JUMP) {
    const int i = scroll_ + row_;
    const int boss = tactics_item(i);
    const bool met = st.bosses_met >> boss & 1, bought = st.tactics_bought >> boss & 1;
    if (!met || (!bought && st.gold < tactics_price(i))) {
      io.sounds.push_back(sfx::UI_ERROR);
    } else {
      if (!bought) {
        st.gold -= tactics_price(i);
        st.tactics_bought |= 1u << boss;
      }
      io.sounds.push_back(sfx::UI_CONFIRM);
      // TODO(verify): the original now plays the boss's recorded fight.
    }
  } else if (tapped & BTN_BACKDASH) {
    step_ = S_LEAVE;
  }
}

void LibrarianLists::choose_enemy(uint16_t tapped, uint16_t repeat, Io& io) {
  move_rows(repeat, true, io);
  if (repeat & (BTN_LEFT | BTN_RIGHT)) {
    column_ ^= 1;
    io.sounds.push_back(sfx::UI_MOVE);
  }
  if (tapped & BTN_JUMP) {
    const int entry = (scroll_ + row_) * 2 + column_;
    if (known(*io.status, entry)) {
      io.sounds.push_back(sfx::UI_CONFIRM);
      io.stop_music = true;
      page_ = entry;
      step_ = S_TO_PAGE;
    } else {
      io.sounds.push_back(sfx::UI_ERROR);
    }
  } else if (tapped & BTN_BACKDASH) {
    step_ = S_LEAVE;
  }
}

void LibrarianLists::choose_song(uint16_t tapped, uint16_t repeat, Io& io) {
  move_rows(repeat, true, io);
  if (tapped & BTN_JUMP) {
    io.sounds.push_back(sfx::UI_CONFIRM);
    io.play_song = song_id(scroll_ + row_);
  } else if (tapped & BTN_BACKDASH) {
    io.stop_music = true;
    step_ = S_LEAVE;
  }
}

uint32_t LibrarianLists::hash() const {
  uint32_t h = uint32_t(screen_) | uint32_t(step_) << 3 | uint32_t(t_) << 8 | uint32_t(row_) << 13 |
               uint32_t(column_) << 16;
  return h * 31 + uint32_t(scroll_) * 7 + uint32_t(page_) * 131;
}

}  // namespace rq
