// The Master Librarian's shop screens; see librarian_shop.h.
#include "requiem/librarian_shop.h"

#include <algorithm>

#include "requiem/castle_mechanisms.h"
#include "requiem/game_tables.h"
#include "requiem/input.h"
#include "requiem/librarian.h"
#include "requiem/player.h"
#include "requiem/sfx_ids.h"
#include "requiem/status.h"

namespace rq {

int stock_level(const CastleFlags& castle, bool soul_of_bat, bool finished) {
  if (finished) return 8;
  return int(castle.has(UpperFlag::MetMariaHip)) + int(castle.has(UpperFlag::ArenaLastWord)) + int(soul_of_bat) + int(castle.met_maria_cen) +
         int(castle.inverted_open);
}

namespace {

// LIB.BIN's shop tables.
const GameTable<uint8_t> kStockList("librarian.shop_items", 392);   // 49 x (category, level, item u16, price u32)
const GameTable<uint8_t> kGemList("librarian.gems", 56);            // 7 x (category u16, item u16, price u32)
const GameTable<uint16_t> kRelicOf("librarian.shop_relics", 2);     // a relic line's item -> relic number
const GameTable<uint16_t> kScrollSpell("librarian.scroll_spells", 5);
const GameTable<uint16_t> kScrollLevel("librarian.scroll_levels", 5);
// Text: pointers into one block of LIB.BIN (its first is the lowest
// address), each string in the menu font's letters ending 0xFF 0x00, or
// (the descriptions) plain text ending 0.
const GameTable<uint32_t> kNamePtrs("librarian.shop_names", 7);      // the Jewel of Open, then the documents
const GameTable<uint32_t> kDescPtrs("librarian.shop_descs", 6);      // the documents' descriptions
const GameTable<uint32_t> kWordPtrs("librarian.shop_words", 4);      // Number, Equipped, Not equipped, (unused)
const GameTable<uint32_t> kStatPtrs("librarian.stat_words", 2);      // ATT, DEF (plain text)
const GameTable<uint8_t> kSoldOut("librarian.sold_out", 8);
const GameTable<uint8_t> kShopText("librarian.shop_text", 0x1E0);

int u16le(const GameTable<uint8_t>& t, size_t at) { return int(t[at]) | int(t[at + 1]) << 8; }
int u32le(const GameTable<uint8_t>& t, size_t at) { return u16le(t, at) | u16le(t, at + 2) << 16; }

// The block's address: the lowest of every pointer into it.
uint32_t text_base() {
  uint32_t base = 0xFFFFFFFFu;
  for (const GameTable<uint32_t>* t : {&kNamePtrs, &kDescPtrs, &kWordPtrs, &kStatPtrs})
    if (t->loaded())
      for (uint32_t p : *t) base = std::min(base, p);
  return base;
}

// A string of the block; `menu`: menu-font letters (code + 0x20, 0 a space).
std::string text_at(uint32_t ptr, bool menu) {
  if (!kShopText.loaded() || ptr == 0) return {};
  size_t at = size_t(ptr - text_base());
  std::string s;
  while (at < kShopText.size()) {
    const uint8_t c = kShopText[at++];
    if (menu) {
      if (c == 0xFF) {
        if (at >= kShopText.size() || kShopText[at] == 0) break;
        continue;
      }
      s.push_back(char(c + 0x20));
    } else {
      if (c == 0) break;
      s.push_back(char(c));
    }
  }
  return s;
}

// The shop's unlock rule for one stock line; -1 hides it.
int line_level(int level, const ShopHoldings& h) {
  if (level == 0xFF) return (h.relics && h.relics->jewel_of_open) ? 0xFF : 0;
  if (level == 0x80) return h.map_bought ? 0x80 : 0;
  if (level >= 0x81 && level <= 0x85) {
    const size_t k = size_t(level - 0x81);
    if (!kScrollSpell.loaded() || !kScrollLevel.loaded()) return 0xFF;
    return (h.spells >> kScrollSpell[k] & 1) ? 0xFF : kScrollLevel[k];
  }
  return level;
}

}  // namespace

int LibrarianShop::owned(const ShopLine& l, const Status& s, bool selling) {
  const auto& eq = s.equipment;
  auto body = [&](int id) { return id >= 0 && id < int(s.body_count.size()) ? int(s.body_count[size_t(id)]) : 0; };
  switch (l.category) {
    case shop::HAND: {
      int n = l.id >= 0 && l.id < int(s.hand_count.size()) ? s.hand_count[size_t(l.id)] : 0;
      return n + (eq[slot::HAND_1] == l.id) + (eq[slot::HAND_2] == l.id);
    }
    case shop::HEAD: return body(l.id) + (eq[slot::HEAD] == l.id);
    case shop::BODY: return body(l.id) + (eq[slot::BODY] == l.id);
    case shop::CAPE: return body(l.id) + (eq[slot::CLOAK] == l.id);
    case shop::ACCESSORY:
      // Selling, only the gems carried count (a worn one stays on).
      return body(l.id) + (selling ? 0 : (eq[slot::OTHER_1] == l.id) + (eq[slot::OTHER_2] == l.id));
    default: return 0;
  }
}

int LibrarianShop::relic_of(int id) {
  return kRelicOf.loaded() && id >= 0 && id < int(kRelicOf.size()) ? kRelicOf[size_t(id)] : -1;
}

int LibrarianShop::scroll_spell(int scroll) {
  return kScrollSpell.loaded() && scroll >= 1 && scroll <= int(kScrollSpell.size()) ? kScrollSpell[size_t(scroll - 1)] : -1;
}

std::string LibrarianShop::line_name(const ShopLine& l) {
  if (!kNamePtrs.loaded()) return {};
  if (l.category == shop::RELIC) return text_at(kNamePtrs[0], true);
  if (l.category == shop::DOCUMENT && l.id >= 0 && l.id < 6) return text_at(kNamePtrs[size_t(1 + l.id)], true);
  return {};
}

std::string LibrarianShop::line_description(const ShopLine& l) {
  if (l.category != shop::DOCUMENT || !kDescPtrs.loaded() || l.id < 0 || l.id >= 6) return {};
  return text_at(kDescPtrs[size_t(l.id)], false);
}

std::string LibrarianShop::sold_out() {
  std::string s;
  if (kSoldOut.loaded())
    for (uint8_t c : kSoldOut) s.push_back(char(c + 0x20));
  return s;
}

std::string LibrarianShop::word(int i) {
  if (i >= 4 && i < 6 && kStatPtrs.loaded()) return text_at(kStatPtrs[size_t(i - 4)], false);
  if (!kWordPtrs.loaded() || i < 0 || i >= int(kWordPtrs.size())) return {};
  return text_at(kWordPtrs[size_t(i)], true);
}

void LibrarianShop::open(bool selling, const ShopHoldings& h) {
  *this = LibrarianShop{};
  selling_ = selling;
  if (selling) {
    for (size_t i = 0; kGemList.loaded() && i + 8 <= kGemList.size(); i += 8)
      lines_.push_back({u16le(kGemList, i), u16le(kGemList, i + 2), u32le(kGemList, i + 4)});
  } else if (kStockList.loaded()) {
    // The last line is a placeholder the shop never offers.
    for (size_t i = 0; i + 16 <= kStockList.size(); i += 8)
      if (line_level(kStockList[i + 1], h) <= h.unlock_level)
        lines_.push_back({kStockList[i], u16le(kStockList, i + 2), u32le(kStockList, i + 4)});
  }
  max_scroll_ = selling ? 0 : std::max(0, int(lines_.size()) - shop::kRows);
  for (const ShopLine& l : lines_) {
    int n = 1;
    if (l.category <= shop::ACCESSORY && h.status) {
      const int have = owned(l, *h.status, selling);
      n = selling ? have : 99 - have;
    } else if (l.category == shop::RELIC) {
      n = (h.relics && h.relics->has(relic_of(l.id))) ? 0 : 1;
    }
    stock_.push_back(std::max(0, n));
    qty_.push_back(n > 0 ? 1 : 0);
  }
  step_ = S_WAIT;
}

void LibrarianShop::step_window(Window& w, bool opening) {
  if (opening) {
    w.shown = true;
    w.t = std::min(shop::kOpenFrames, w.t + 1);
    w.angle = std::min(0x400, w.angle + 0x40);
  } else {
    w.t = std::max(0, w.t - 1);
    w.angle = std::max(0, w.angle - 0x40);
    if (w.t == 0) w.shown = false;
  }
}

void LibrarianShop::update(uint32_t& flags, uint16_t tapped, uint16_t repeat, int gold,
                           std::vector<ShopDeal>& deals, std::vector<int>& sounds) {
  const bool screen = flags & librarian::F_SCREEN;
  // The list.
  switch (step_) {
    case S_NONE:
      break;
    case S_WAIT:  // opens as the menu's card folds away
      if (screen) {
        step_ = S_OPEN;
        panel_wait_ = shop::kPanelDelay;
        desc_wait_ = shop::kDescDelay;
      }
      break;
    case S_OPEN:
      step_window(list_, true);
      if (list_.t == shop::kOpenFrames) step_ = S_CHOOSE;
      break;
    case S_CHOOSE:
      choose(tapped, repeat, gold, deals, sounds);
      break;
    case S_THANKS:  // (librarian.cpp has him say so)
      flags |= librarian::F_NOD;
      step_ = S_CHOOSE;
      break;
    case S_LEAVE:
      // Once the card is free, it is told to come back, and the list shuts.
      if (!(flags & librarian::F_MENU)) {
        flags |= librarian::F_MENU;
        step_ = S_CLOSE;
      }
      break;
    case S_CLOSE:
      step_window(list_, false);
      if (list_.t == 1) flags &= ~librarian::F_SCREEN;
      if (list_.t == 0) step_ = S_NONE;
      break;
  }
  // The panel and the description: each waits, opens, and shuts with the screen.
  struct Side { Window& w; int& wait; };
  for (Side s : {Side{panel_, panel_wait_}, Side{desc_, desc_wait_}}) {
    if (s.wait > 0) {
      if (--s.wait == 0) s.w.shown = true;
      continue;
    }
    if (!s.w.shown) continue;
    step_window(s.w, screen);
  }
  desc_item_ = chosen();
}

void LibrarianShop::choose(uint16_t tapped, uint16_t repeat, int gold, std::vector<ShopDeal>& deals,
                           std::vector<int>& sounds) {
  const int last_row = std::max(0, std::min(shop::kRows, int(lines_.size())) - 1);
  auto move = [&](bool ok, auto&& act) {
    if (!ok) return;
    act();
    sounds.push_back(sfx::UI_MOVE);
  };
  if (repeat & BTN_DOWN) {
    if (row_ < last_row) move(true, [&] { ++row_; });
    else move(scroll_ < max_scroll_, [&] { ++scroll_; });
  } else if (repeat & BTN_UP) {
    if (row_ > 0) move(true, [&] { --row_; });
    else move(scroll_ > 0, [&] { --scroll_; });
  } else if (!selling_ && (repeat & (BTN_BAT | BTN_WOLF))) {  // a page down
    if (row_ < last_row) move(true, [&] { row_ = last_row; });
    else move(scroll_ < max_scroll_, [&] { scroll_ = std::min(max_scroll_, scroll_ + shop::kRows); });
  } else if (!selling_ && (repeat & BTN_MIST)) {  // a page up
    if (row_ > 0) move(true, [&] { row_ = 0; });
    else move(scroll_ > 0, [&] { scroll_ = std::max(0, scroll_ - shop::kRows); });
  }
  const int i = chosen();
  if (i >= int(lines_.size())) return;
  int& q = qty_[size_t(i)];
  int& left = stock_[size_t(i)];
  if (repeat & BTN_RIGHT) move(q < left, [&] { ++q; });
  else if (repeat & BTN_LEFT) move(q > 1, [&] { --q; });

  if (tapped & BTN_JUMP) {
    const ShopLine& l = lines_[size_t(i)];
    const bool short_of_gold = !selling_ && gold < q * l.price;
    if (q == 0 || short_of_gold) {
      sounds.push_back(sfx::UI_ERROR);
      return;
    }
    deals.push_back({l, q, selling_});
    left -= q;
    q = (!selling_ && left) ? 1 : 0;
    sounds.push_back(sfx::UI_CONFIRM);
    step_ = S_THANKS;
  } else if (tapped & BTN_BACKDASH) {
    step_ = S_LEAVE;
  }
}

uint32_t LibrarianShop::hash() const {
  uint32_t h = uint32_t(step_) | uint32_t(row_) << 4 | uint32_t(scroll_) << 8 | uint32_t(list_.t) << 16 |
               uint32_t(selling_) << 24;
  for (size_t i = 0; i < stock_.size(); ++i) h = h * 33 + uint32_t(stock_[i]) * 7 + uint32_t(qty_[i]);
  return h;
}

}  // namespace rq
