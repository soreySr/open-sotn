#include "requiem/menu.h"

#include "requiem/hand_items.h"
#include "requiem/subweapons.h"

#include <algorithm>

#include "requiem/font.h"
#include "requiem/game_tables.h"
#include "requiem/sfx_ids.h"
#include "requiem/input.h"

namespace rq {

namespace {

// The original's windows (g_MenuInit, US): x, y, w, h.
constexpr int kWindows[PauseMenu::NUM_WINDOWS][4] = {
    {158, 100, 76, 80},  {0, 24, 360, 200},  {0, 24, 360, 97},  {0, 120, 360, 74}, {0, 193, 360, 31},
    {0, 24, 360, 170},   {0, 24, 360, 170},  {0, 24, 360, 170}, {168, 120, 144, 64}, {148, 44, 212, 128},
    {172, 44, 65, 32},   {172, 112, 57, 32}, {172, 76, 124, 40}, {12, 32, 340, 153}, {276, 32, 77, 183},
    {0, 24, 360, 200},
    {172, 144, 57, 32}};  // ours: Debug Info, beside its row
// The windows open and close by this curve over 16 frames (D_800A2D80).
const GameTable<int> kOpenCurve("menu.open_curve", 16);
// Slot -> list kind, and the "nothing" item of each body list (D_800A2DEC).
constexpr int kSlotKind[7] = {0, 0, 1, 2, 3, 4, 4};
bool has_cloak(const Status& s, int id) { return s.body_count[size_t(id)] || s.equipment[slot::CLOAK] == id; }

constexpr int kEmptyBody[5] = {0, item::EMPTY_HEAD, item::NO_ARMOR, item::NO_CAPE, item::NO_ACCESSORY};
constexpr int SFX_UI_CONFIRM = sfx::UI_CONFIRM, SFX_UI_MOVE = sfx::UI_MOVE, SFX_UI_ERROR = sfx::UI_ERROR;
constexpr int FONT_PALETTE = 0x196, FONT_GREY = 0x15E, FONT_RED = 0x15D;
// The controller's buttons in the menu font: a picture, or a letter and a number.
constexpr struct { int code; const char* plain; } kPads[ButtonSetup::PADS] = {
    {0xEA, "SQ"}, {0xE8, "CI"}, {0xE9, "X"}, {0xEB, "TR"}, {0, "R2"}, {0, "L1"}, {0, "R1"}, {0, "L2"}};
// The Relics page: 14 lines of 19 px, scrolled 120 px in all as the cursor
// goes down (the US version's; 140 over 15 in the Japanese). The Twin Emblem
// (our own) has a line under them once it is found, and not before: then the
// page is 15 lines long and scrolls as the Japanese.
constexpr int RELIC_PLACES = 28;
int relic_places(const Relics& r) { return RELIC_PLACES + r.has(Relics::TWIN_EMBLEM); }
int relic_scroll(int cursor, int places) { return places > RELIC_PLACES ? cursor / 2 * -140 / 15 : cursor / 2 * -120 / 14; }
// The button settings' rows: the seven deeds, and the swap of the sub-weapons
// once he has found the Twin Emblem.
int button_rows(const Relics& r) { return ButtonSetup::DEEDS + r.has(Relics::TWIN_EMBLEM); }
// The relic in a place: the US version skips two Japan-only cards.
constexpr int relic_at(int place) { return place >= 23 ? place + 2 : place; }
// The lamps ON and OFF in the "menu" pictures, after the portrait, and the
// colours they pulse through: up in six steps of six frames, and down again.
constexpr int LAMP_ON = 258, LAMP_OFF = 259, LAMP_PALETTE = 0x1C8, LAMP_PULSE = 72;
constexpr int lamp_glow(int frame) { return frame < LAMP_PULSE / 2 ? frame / 6 : 12 - frame / 6; }
constexpr int OFFSET_X = 12;  // the 360-wide windows centred on the 384-wide screen

bool holds_sword(const Status& s) {
  return s.equipment[slot::HAND_1] == item::SWORD_FAMILIAR || s.equipment[slot::HAND_2] == item::SWORD_FAMILIAR;
}

bool is_nothing(int kind, int id) {
  if (kind == 0) return id == item::EMPTY_HAND;
  return id == item::EMPTY_HEAD || id == item::NO_ARMOR || id == item::NO_CAPE || id == item::NO_ACCESSORY;
}

// The cursor rules (MenuHandleCursorInput): 0 up/down wrapping, 3 up/down
// clamped, 4 left/right clamped, 5 left/right wrapping, 1/2 a two-column
// grid (2 with page jumps of 12).
bool cursor_input(int& nav, int n, int type, uint16_t repeat, std::vector<int>& sounds) {
  if (n <= 0) return false;
  const int before = nav;
  switch (type) {
    case 0:
      if (repeat & BTN_UP) { if (--nav < 0) nav = n - 1; }
      if (repeat & BTN_DOWN) { if (++nav >= n) nav = 0; }
      break;
    case 3:
      if ((repeat & BTN_UP) && nav) --nav;
      if ((repeat & BTN_DOWN) && nav != n - 1) ++nav;
      break;
    case 4:
      if ((repeat & BTN_LEFT) && nav) --nav;
      if ((repeat & BTN_RIGHT) && nav != n - 1) ++nav;
      break;
    case 5:
      if (repeat & BTN_LEFT) { if (--nav < 0) nav = n - 1; }
      if (repeat & BTN_RIGHT) { if (++nav >= n) nav = 0; }
      break;
    default:
      if ((repeat & BTN_UP) && nav >= 2) nav -= 2;
      if (repeat & BTN_DOWN) {
        if (nav == n - 2 && (nav & 1)) ++nav;
        if (nav < n - 2) nav += 2;
      }
      if (repeat & (BTN_LEFT | BTN_RIGHT)) {
        nav ^= 1;
        if (nav >= n) nav ^= 1;
      }
      if (type == 2) {
        if (repeat & BTN_MIST) nav = nav >= 12 ? nav - 12 : 0;
        if (repeat & BTN_BAT) nav = nav < n - 12 ? nav + 12 : n - 1;
      }
      break;
  }
  if (before != nav) sounds.push_back(SFX_UI_MOVE);
  return before != nav;
}

}  // namespace

std::array<uint16_t, 4> MenuSettings::josephs_colours() const {
  const auto colour = [this](size_t from, int of4) {
    const auto part = [&](size_t i) { return cloak_colours[from + i] * of4 / 4; };
    return uint16_t(0x8000 | part(0) | part(1) << 5 | part(2) << 10);
  };
  return {colour(3, 3), colour(3, 4), colour(0, 3), colour(0, 4)};
}

// By the whole second, as the original keeps them; two in the same second stay
// in the events' own order.
std::vector<PauseMenu::TimeLine> PauseMenu::time_lines(const Status& s) {
  std::vector<TimeLine> lines;
  for (int n = 0; n < time_event::COUNT; ++n)
    if (s.recorded(n)) lines.push_back({n, s.time_attack[size_t(n)] / 60});
  std::stable_sort(lines.begin(), lines.end(), [](const TimeLine& a, const TimeLine& b) { return a.seconds < b.seconds; });
  lines.resize(size_t(time_event::COUNT));
  return lines;
}

int PauseMenu::game_fade() const {
  if (step_ == FADE_OUT_GAME) return std::min(255, fade_ * 16);
  if (step_ == EXIT_RETURN) return std::max(0, 255 - fade_ * 16);
  return 0;
}

void PauseMenu::init_windows() {
  for (int i = 0; i < NUM_WINDOWS; ++i) {
    win_[size_t(i)] = Win{};
    win_[size_t(i)].x = kWindows[i][0] + OFFSET_X;
    win_[size_t(i)].y = kWindows[i][1];
    win_[size_t(i)].w = kWindows[i][2];
    win_[size_t(i)].h = kWindows[i][3];
  }
  win_[RELICS].scroll = win_[RELICS].scroll_target = relic_scroll(cursor_relic, RELIC_PLACES);  // (set again as the page opens)
}

void PauseMenu::show(int w) { win_[size_t(w)].state = 3; win_[size_t(w)].t = 0; }
void PauseMenu::hide(int w) { if (win_[size_t(w)].state != 2) { win_[size_t(w)].state = 1; win_[size_t(w)].t = 0; } }

void PauseMenu::tick_windows() {
  for (Win& w : win_) {
    int d = w.scroll_target - w.scroll;
    if (d == 1) d = 2;
    if (d == -1) d = -2;
    w.scroll += d / 2;
    if (w.state == 1 && ++w.t >= 16) w.state = 2;
    if (w.state == 3 && ++w.t >= 16) w.state = 0;
  }
}

void PauseMenu::open() {
  if (step_ != CLOSED) return;
  init_windows();
  step_ = FADE_OUT_GAME;
  fade_ = 0;
  selecting_swap_ = false;
  info_.clear();
  info_icon_ = -1;
}

int PauseMenu::item_at(const Status& s, int i) const {
  if (i < 0 || i >= int(list_.size())) return -1;
  return list_kind_ == 0 ? s.hand_order[size_t(list_[size_t(i)])] : s.body_order[size_t(list_[size_t(i)])];
}

// The list a slot picks from (func_800FAF44): every hand item, or the body
// items of the slot's kind, in the inventory's order.
void PauseMenu::build_list(const Status& s, const ItemDb& db) {
  list_kind_ = kSlotKind[std::clamp(cursor_equip, 0, 6)];
  list_.clear();
  if (list_kind_ == 0) {
    for (int i = 0; i < item::NUM_HAND; ++i) list_.push_back(i);
  } else {
    for (int i = 0; i < item::NUM_BODY; ++i)
      if (db.body_item(s.body_order[size_t(i)]).equip_type == list_kind_ - 1) list_.push_back(i);
  }
  // Hide the order positions whose items aren't carried at the end: the
  // original draws them empty, so they stay; keep its layout.
}

void PauseMenu::describe_item(const Status& s, const ItemDb& db, int id) {
  (void)s;
  if (list_kind_ == 0) {
    const ItemDb::Hand& h = db.hand_item(id);
    info_ = h.description;
    info_icon_ = h.icon;
    info_icon_pal_ = h.icon_palette;
  } else {
    const ItemDb::Body& b = db.body_item(id);
    info_ = b.description;
    info_icon_ = b.icon;
    info_icon_pal_ = b.icon_palette;
  }
}

void PauseMenu::describe_slot(const Status& s, const ItemDb& db) {
  const int id = s.equipment[size_t(cursor_equip)];
  list_kind_ = kSlotKind[cursor_equip];
  describe_item(s, db, id);
}

// Sorting the hand items by the category order (checked against the original's func_800FBAC4).
void PauseMenu::sort_hand_items(Status& s, const ItemDb& db) {
  // The chosen category moves to the front of the order; the rest keep theirs.
  auto& cats = settings.equip_order;
  std::rotate(cats.begin(), cats.begin() + cursor_sort, cats.begin() + cursor_sort + 1);
  cursor_sort = 0;
  // Then the list is rebuilt: the empty hand, the items held grouped by
  // category in that order, then the ones not held. Within a group the
  // list's present order is kept.
  const auto before = s.hand_order;
  std::vector<int> list{0};
  auto add_where = [&](auto keep) {
    for (const uint8_t id : before)
      if (id != 0 && keep(id)) list.push_back(id);
  };
  for (const int cat : cats)
    add_where([&](int id) { return s.hand_count[size_t(id)] != 0 && db.hand_item(id).category == cat; });
  add_where([&](int id) { return s.hand_count[size_t(id)] == 0; });
  for (size_t k = 0; k < before.size() && k < list.size(); ++k) s.hand_order[k] = uint8_t(list[k]);
}

// Picking an item for a slot (func_800FB23C). Returns 0 to stay, 1 when the
// list is left.
int PauseMenu::pick(uint16_t pressed, uint16_t repeat, Status& s, const ItemDb& db, std::vector<int>& sounds) {
  int& nav = cursor_list[size_t(list_kind_)];
  const int before = nav;
  cursor_input(nav, list_count(), 2, repeat, sounds);
  uint8_t* count = list_kind_ == 0 ? s.hand_count.data() : s.body_count.data();
  const int hand = cursor_equip == 0 ? slot::HAND_1 : slot::HAND_2;
  int body_slot = cursor_equip;
  int& selected = s.equipment[size_t(list_kind_ == 0 ? hand : body_slot)];
  const int id = item_at(s, nav);
  // What the status would be with it equipped.
  {
    Status t = s;
    int& sel = t.equipment[size_t(list_kind_ == 0 ? hand : body_slot)];
    sel = (id >= 0 && count[id]) ? id : 0;
    if (list_kind_ == 0) {
      if (db.hand_item(s.equipment[size_t(hand)]).category == item::TWO_HANDED) t.equipment[size_t(1 - hand)] = 0;
      if (id >= 0 && count[id] && db.hand_item(id).category == item::TWO_HANDED) t.equipment[size_t(1 - hand)] = id;
    }
    t.make_all(db);
    preview_ = true;
    new_attack_ = t.attack_hands;
    new_defense_ = t.defense;
    for (int i = 0; i < 4; ++i) new_stats_[size_t(i)] = t.stats_base[size_t(i)] + t.stats_equip[size_t(i)];
  }
  auto nothing = [&](int i) { return is_nothing(list_kind_, i); };
  if (pressed & BTN_ATTACK) {  // square: mark / swap places in the list
    if (!nothing(id)) {
      if (!selecting_swap_) { swap_cursor_ = nav; selecting_swap_ = true; }
      else {
        uint8_t* order = list_kind_ == 0 ? s.hand_order.data() : s.body_order.data();
        std::swap(order[list_[size_t(swap_cursor_)]], order[list_[size_t(nav)]]);
        selecting_swap_ = false;
      }
      sounds.push_back(SFX_UI_CONFIRM);
    } else {
      sounds.push_back(SFX_UI_ERROR);
    }
  } else if (pressed & BTN_JUMP) {
    if (selecting_swap_) {
      if (!nothing(id)) {
        uint8_t* order = list_kind_ == 0 ? s.hand_order.data() : s.body_order.data();
        std::swap(order[list_[size_t(swap_cursor_)]], order[list_[size_t(nav)]]);
        selecting_swap_ = false;
        sounds.push_back(SFX_UI_CONFIRM);
      } else {
        sounds.push_back(SFX_UI_ERROR);
      }
    } else if (id >= 0 && count[id] && ((list_kind_ == 0 && (id == hand_item::LIFE_APPLE || id == hand_item::HAMMER)) ||
               (list_kind_ == 2 && id == item::AXE_LORD_ARMOR && other_shape))) {
      sounds.push_back(SFX_UI_ERROR);  // these work by themselves; and no armor on a bat
    } else if (id >= 0) {
      sounds.push_back(SFX_UI_CONFIRM);
      const int prev = selected;
      const int other = list_kind_ == 0 ? s.equipment[size_t(1 - hand)] : 0;
      bool took = false;
      bool changed = true;
      if (count[id]) {
        took = true;
        selected = id;
        if (!nothing(id)) --count[id];
      } else if (list_kind_ == 0) {
        if (selected == 0) changed = false;
        else selected = 0;
      } else {
        selected = kEmptyBody[list_kind_];
      }
      if (changed) {
        s.add_item(db, prev, list_kind_ == 0);
        if (list_kind_ == 0) {
          if (db.hand_item(prev).category == item::TWO_HANDED) s.equipment[size_t(1 - hand)] = 0;
          if (took && db.hand_item(id).category == item::TWO_HANDED) {
            if (db.hand_item(other).category != item::TWO_HANDED) s.add_item(db, other, true);
            s.equipment[size_t(1 - hand)] = id;
          }
        }
      }
      s.make_all(db);
      describe_item(s, db, selected);
    }
  }
  if (nav != before) describe_item(s, db, item_at(s, nav) >= 0 && count[item_at(s, nav)] ? item_at(s, nav) : -1);
  if (pressed & BTN_BACKDASH) {
    if (selecting_swap_) {
      selecting_swap_ = false;
    } else {
      preview_ = false;
      describe_slot(s, db);
      return 1;
    }
  }
  // Keep the cursor's row in view (func_800FA3C4): 6 rows of 12 px.
  Win& w = win_[EQUIP_SELECTOR];
  const int row = nav / 2, top = -w.scroll_target / 12;
  if (row < top) w.scroll_target = -row * 12;
  else if (row >= top + w.h / 12) w.scroll_target = -(row - w.h / 12 + 1) * 12;
  return 0;
}

// Whether the button settings can be left as they are; else says why not.
bool PauseMenu::buttons_settled(const Relics& relics, std::vector<int>& sounds) {
  const bool swap_too = relics.has(Relics::TWIN_EMBLEM);
  if (settings.buttons.complete() && (!swap_too || swap_button == settings.buttons.spare())) return true;
  info_ = "Give each one a button of its own.";
  sounds.push_back(SFX_UI_ERROR);
  return false;
}

bool PauseMenu::update(uint16_t pressed, uint16_t repeat, Status& s, const ItemDb& db, Relics& relics,
                       std::vector<int>& sounds) {
  if (step_ == CLOSED) return false;
  tick_windows();
  if (win_[RELICS].state == 0) relic_pulse_ = (relic_pulse_ + 1) % LAMP_PULSE;
  if (step_ != FADE_OUT_GAME && step_ != EXIT_FADE && step_ != EXIT_RETURN && (pressed & BTN_START)) {
    if (step_ == SYSTEM_BUTTONS && !buttons_settled(relics, sounds)) return false;
    step_ = EXIT_FADE;
    fade_ = 0;
    return false;
  }
  switch (step_) {
    case CLOSED:
      break;
    case FADE_OUT_GAME:
      if (++fade_ >= 16) {
        step_ = OPENED;
        fade_ = 0;
        s.make_all(db);
        show(MAIN);
        show(BG);
        win_[MAIN].state = win_[BG].state = 0;  // func_800FABEC: shown at once
      }
      break;
    case OPENED: {
      if (pressed & BTN_BACKDASH) { step_ = EXIT_FADE; fade_ = 0; break; }
      cursor_input(cursor_main, 5, 0, repeat, sounds);
      if (pressed & BTN_JUMP) {
        Step next = OPENED;
        switch (cursor_main) {
          case 0:
            show(EQUIP_OVERVIEW);
            show(EQUIP_SELECTOR);
            show(INFO_BAR);
            build_list(s, db);
            describe_slot(s, db);
            next = EQUIP;
            break;
          case 1:
            if (s.spell_order.empty()) break;
            show(INFO_BAR);
            show(SPELLS);
            cursor_spell = std::min(cursor_spell, int(s.spell_order.size()) - 1);
            next = SPELL;
            break;
          case 2:
            show(INFO_BAR);
            show(RELICS);
            next = RELIC;
            break;
          case 3:
            show(INFO_BAR);
            show(SETTINGS);
            next = SYSTEM;
            break;
          case 4:
            if (!relics.any_card()) break;
            show(FAMILIARS);
            next = FAMILIAR;
            break;
        }
        if (next == OPENED) sounds.push_back(SFX_UI_ERROR);
        else { hide(MAIN); hide(BG); sounds.push_back(SFX_UI_CONFIRM); step_ = next; }
        if (step_ == SPELL) {
          const size_t id = size_t(s.spell_order[size_t(cursor_spell)]);
          info_ = id < db.spells.size() ? db.spells[id].description : "";
          info_icon_ = -1;
        }
        if (step_ == RELIC) {
          const auto& r = db.relics;
          cursor_relic = std::min(cursor_relic, relic_places(relics) - 1);  // (another file may have had more)
          win_[RELICS].scroll = win_[RELICS].scroll_target = relic_scroll(cursor_relic, relic_places(relics));
          const int id = relic_at(cursor_relic);
          info_ = id < int(r.size()) && relics.has(id) ? r[size_t(id)].description : "";
        }
      }
      break;
    }
    case EQUIP: {
      const int before = cursor_equip;
      cursor_input(cursor_equip, 7, 0, repeat, sounds);
      build_list(s, db);
      if (before != cursor_equip) describe_slot(s, db);
      if ((pressed & BTN_ATTACK) && list_kind_ == 0) {
        sounds.push_back(SFX_UI_CONFIRM);
        show(EQUIP_SORT);
        cursor_sort = 0;
        step_ = EQUIP_SORT_STEP;
      } else if (pressed & BTN_BACKDASH) {
        hide(EQUIP_OVERVIEW);
        hide(EQUIP_SELECTOR);
        hide(INFO_BAR);
        show(MAIN);
        show(BG);
        step_ = OPENED;
      } else if (pressed & BTN_JUMP) {
        sounds.push_back(SFX_UI_CONFIRM);
        selecting_swap_ = false;
        win_[EQUIP_SELECTOR].scroll_target = win_[EQUIP_SELECTOR].scroll = 0;
        const int id = item_at(s, cursor_list[size_t(list_kind_)]);
        uint8_t* count = list_kind_ == 0 ? s.hand_count.data() : s.body_count.data();
        describe_item(s, db, id >= 0 && count[id] ? id : -1);
        step_ = EQUIP_PICK;
      }
      break;
    }
    case EQUIP_SORT_STEP:
      cursor_input(cursor_sort, 11, 0, repeat, sounds);
      if (pressed & BTN_JUMP) {
        sounds.push_back(SFX_UI_CONFIRM);
        sort_hand_items(s, db);
        win_[EQUIP_SELECTOR].scroll_target = 0;
        cursor_list[0] = 0;
      } else if (pressed & BTN_BACKDASH) {
        hide(EQUIP_SORT);
        step_ = EQUIP;
      }
      break;
    case EQUIP_PICK:
      if (pick(pressed, repeat, s, db, sounds)) step_ = EQUIP;
      // The sword is in his hand or at his side, not both.
      if (relics.cards[4] && holds_sword(s)) relics.call_familiar(-1);
      break;
    case SPELL: {
      cursor_input(cursor_spell, int(s.spell_order.size()), 3, repeat, sounds);
      const size_t id = size_t(s.spell_order[size_t(cursor_spell)]);
      info_ = id < db.spells.size() ? db.spells[id].description : "";
      if (pressed & BTN_BACKDASH) {
        show(MAIN);
        show(BG);
        hide(INFO_BAR);
        hide(SPELLS);
        step_ = OPENED;
      }
      break;
    }
    case RELIC: {
      const int before = cursor_relic;
      cursor_input(cursor_relic, relic_places(relics), 1, repeat, sounds);
      win_[RELICS].scroll_target = relic_scroll(cursor_relic, relic_places(relics));
      const int id = relic_at(cursor_relic);
      bool* r = relics.has(id) ? relics.by_number(id) : nullptr;
      if ((pressed & BTN_JUMP) && r) {
        // Only relics that are found can be switched.
        sounds.push_back(SFX_UI_CONFIRM);
        *r = !*r;
        if (const int card = id - Relics::FIRST_CARD; card >= 0 && card < 5 && *r) {
          relics.call_familiar(card);  // one at a time
          if (card == 4 && holds_sword(s)) {
            for (const int hand : {slot::HAND_1, slot::HAND_2}) {
              if (s.equipment[size_t(hand)] != item::SWORD_FAMILIAR) continue;
              s.equipment[size_t(hand)] = item::EMPTY_HAND;
              s.add_item(db, item::SWORD_FAMILIAR, true);
            }
            s.make_all(db);
          }
        }
      }
      if (before != cursor_relic || (pressed & BTN_JUMP)) {
        const auto& defs = db.relics;
        info_ = (id < int(defs.size()) && r) ? defs[size_t(id)].description : "";
      }
      if (pressed & BTN_BACKDASH) {
        show(MAIN);
        show(BG);
        hide(INFO_BAR);
        hide(RELICS);
        step_ = OPENED;
      }
      break;
    }
    case SYSTEM: {
      cursor_input(cursor_settings, 7, 0, repeat, sounds);
      static const char* kInfo[] = {"Button set-up", "Select front/back of reversible cloak", "Custom cloak settings",
                                    "Window color settings", "Sound settings", "Time from game start",
                                    "Show figures and hit boxes over the game"};
      const bool lining = has_cloak(s, item::REVERSE_CLOAK), colour = has_cloak(s, item::JOSEPHS_CLOAK);
      const bool locked = (cursor_settings == 1 && !lining) || (cursor_settings == 2 && !colour) || (cursor_settings == 5 && !finished);
      info_ = locked ? "?????" : kInfo[cursor_settings];
      if (pressed & BTN_BACKDASH) {
        show(MAIN);
        show(BG);
        hide(INFO_BAR);
        hide(SETTINGS);
        step_ = OPENED;
      } else if (pressed & BTN_JUMP) {
        Step next = SYSTEM;
        switch (cursor_settings) {
          case 0:
            show(CFG_BUTTONS);
            next = SYSTEM_BUTTONS;
            swap_button = settings.buttons.spare();
            cursor_buttons = std::min(cursor_buttons, button_rows(relics) - 1);  // (another file may have had more)
            break;
          case 3: show(WINDOW_COLORS); next = SYSTEM_WINDOW_COLOR; break;
          case 4: show(CFG_SOUND); next = SYSTEM_SOUND; break;
          case 1: if (lining) { show(CLOAK_LINING); next = SYSTEM_LINING; } break;
          case 2: if (colour) { win_[CLOAK_COLOR].state = 0; next = SYSTEM_CLOAK_COLOR; } break;
          case 5: if (finished) { show(TIME_ATTACK); next = SYSTEM_TIME_ATTACK; } break;
          case 6: show(CFG_DEBUG); next = SYSTEM_DEBUG; break;
        }
        sounds.push_back(next == SYSTEM ? SFX_UI_ERROR : SFX_UI_CONFIRM);
        step_ = next;
      }
      break;
    }
    case SYSTEM_BUTTONS:
      cursor_input(cursor_buttons, button_rows(relics), 0, repeat, sounds);
      cursor_input(cursor_buttons < ButtonSetup::DEEDS ? settings.buttons.button[size_t(cursor_buttons)] : swap_button, ButtonSetup::PADS, 5,
                   repeat, sounds);
      if ((pressed & (BTN_BACKDASH | BTN_JUMP)) && buttons_settled(relics, sounds)) {
        sounds.push_back(SFX_UI_CONFIRM);
        hide(CFG_BUTTONS);
        step_ = SYSTEM;
      }
      break;
    case SYSTEM_LINING: {
      int reversed = settings.cloak_lining_reversed ? 1 : 0;
      cursor_input(reversed, 2, 0, repeat, sounds);
      settings.cloak_lining_reversed = reversed != 0;
      if (pressed & (BTN_BACKDASH | BTN_JUMP)) {
        sounds.push_back(SFX_UI_CONFIRM);
        hide(CLOAK_LINING);
        step_ = SYSTEM;
      }
      break;
    }
    case SYSTEM_CLOAK_COLOR:
      cursor_input(cursor_cloak, 6, 0, repeat, sounds);
      cursor_input(settings.cloak_colours[size_t(cursor_cloak)], 32, 5, repeat, sounds);
      if (pressed & (BTN_BACKDASH | BTN_JUMP)) {
        sounds.push_back(SFX_UI_CONFIRM);
        win_[CLOAK_COLOR].state = 2;
        step_ = SYSTEM;
      }
      break;
    case SYSTEM_WINDOW_COLOR:
      cursor_input(cursor_window_color, 3, 0, repeat, sounds);
      cursor_input(settings.window_color[size_t(cursor_window_color)], 16, 5, repeat, sounds);
      if (pressed & (BTN_BACKDASH | BTN_JUMP)) {
        sounds.push_back(SFX_UI_CONFIRM);
        hide(WINDOW_COLORS);
        step_ = SYSTEM;
      }
      break;
    case SYSTEM_SOUND: {
      int mono = settings.mono ? 1 : 0;
      cursor_input(mono, 2, 0, repeat, sounds);
      settings.mono = mono != 0;
      if (pressed & (BTN_BACKDASH | BTN_JUMP)) {
        sounds.push_back(SFX_UI_CONFIRM);
        hide(CFG_SOUND);
        step_ = SYSTEM;
      }
      break;
    }
    case SYSTEM_DEBUG: {
      int off = settings.debug_info ? 0 : 1;
      cursor_input(off, 2, 0, repeat, sounds);
      settings.debug_info = off == 0;
      if (pressed & (BTN_BACKDASH | BTN_JUMP)) {
        sounds.push_back(SFX_UI_CONFIRM);
        hide(CFG_DEBUG);
        step_ = SYSTEM;
      }
      break;
    }
    case SYSTEM_TIME_ATTACK:
      cursor_input(cursor_time, time_event::COUNT - kTimeRows + 1, 3, repeat, sounds);
      if (pressed & (BTN_BACKDASH | BTN_JUMP)) {
        sounds.push_back(SFX_UI_CONFIRM);
        hide(TIME_ATTACK);
        step_ = SYSTEM;
      }
      break;
    case FAMILIAR:
      if (pressed & (BTN_JUMP | BTN_BACKDASH)) {
        show(MAIN);
        show(BG);
        hide(FAMILIARS);
        step_ = OPENED;
      }
      break;
    case EXIT_FADE:
      if (++fade_ >= 16) {
        step_ = EXIT_RETURN;
        fade_ = 0;
        s.make_all(db);
        for (Win& w : win_) w.state = 2;
      }
      break;
    case EXIT_RETURN:
      if (++fade_ >= 16) {
        step_ = CLOSED;
        return true;
      }
      break;
  }
  return false;
}

// ---------------------------------------------------------------------------
// Drawing

namespace {

struct Painter {
  Framebuffer& fb;
  const SpriteBank* bank;
  const SpriteSet* font;
  const SpriteSet* icons;
  const SpriteSet* menu;
  int clip_x0 = 0, clip_y0 = 0, clip_x1 = 0, clip_y1 = 0;

  bool clipped(int x, int y) const { return x < clip_x0 || y < clip_y0 || x >= clip_x1 || y >= clip_y1; }
  void put(int x, int y, uint32_t c) { if (!clipped(x, y)) fb.put(x, y, c); }

  // One 8x8 character of the game's text code (ASCII - 0x20).
  void chr(int ch, int x, int y, int palette = FONT_PALETTE) {
    if (font && bank && ch >= 0 && ch < int(font->frames.size()) && !font->frames[size_t(ch)].empty()) {
      const SpriteSet::Part& p = font->frames[size_t(ch)][0];
      const auto* pal = bank->palettes.find(palette);
      if (!pal) return;
      for (int yy = 0; yy < p.h; ++yy)
        for (int xx = 0; xx < p.w; ++xx) {
          const uint16_t c = (*pal)[p.index[size_t(yy * p.w + xx)] & 15];
          if (c) put(x + xx, y + yy, psx_rgb(c));
        }
      return;
    }
    // Without your disc's font: the engine's own, scaled to the 8 px grid.
    const char s[2] = {char(ch + 0x20), 0};
    Framebuffer tmp(8, 8);
    tmp.clear(0);
    draw_text(tmp, 1, 1, s, palette == FONT_GREY ? rgb(120, 120, 120) : rgb(230, 230, 230));
    for (int yy = 0; yy < 8; ++yy)
      for (int xx = 0; xx < 8; ++xx)
        if (tmp.get(xx, yy) & 0xFFFFFF) put(x + xx, y + yy, tmp.get(xx, yy));
  }
  void str(const std::string& s, int x, int y, int palette = FONT_PALETTE) {
    for (unsigned char c : s) {
      if (c >= 0x20 && c < 0x80) chr(c - 0x20, x, y, palette);
      x += 8;
    }
  }
  // One of the controller's buttons, 8 or 16 px wide; returns how many.
  int pad(int which, int x, int y) {
    const auto& p = kPads[size_t(std::clamp(which, 0, ButtonSetup::PADS - 1))];
    if (p.code && font) { chr(p.code, x, y); return 8; }
    const std::string s = p.plain;
    str(s, x, y);
    return int(s.size()) * 8;
  }
  // A relic's lamp: under the cursor (glow 0-6) in its own colours, else dimmed
  // by half.
  void lamp(bool on, int glow, int x, int y) {
    const size_t frame = on ? LAMP_ON : LAMP_OFF;
    const auto* pal = bank ? bank->palettes.find(LAMP_PALETTE + std::max(0, glow)) : nullptr;
    const auto shaded = [glow](uint32_t c) {
      return glow >= 0 ? c : rgb(uint8_t(red(c) / 2), uint8_t(green(c) / 2), uint8_t(blue(c) / 2));
    };
    if (!menu || !pal || frame >= menu->frames.size() || menu->frames[frame].empty()) {
      const int lit = on ? 0x90 + std::max(0, glow) * 12 : 0x30 + std::max(0, glow) * 6;
      rect(x, y, 47, 15, shaded(rgb(uint8_t(lit), uint8_t(lit * 3 / 4), uint8_t(on ? 0x20 : lit))));
      str(on ? "ON" : "OFF", x + (on ? 16 : 12), y + 4, on ? FONT_PALETTE : FONT_GREY);
      return;
    }
    const SpriteSet::Part& p = menu->frames[frame][0];
    for (int yy = 0; yy < p.h; ++yy)
      for (int xx = 0; xx < p.w; ++xx)
        if (const uint16_t c = (*pal)[p.index[size_t(yy * p.w + xx)] & 15]) put(x + xx, y + yy, shaded(psx_rgb(c)));
  }
  // MenuDrawInt: right-aligned, the last digit at x.
  void num(int n, int x, int y) {
    if (n < 0) n = 0;
    do { chr('0' - 0x20 + n % 10, x, y); n /= 10; x -= 8; } while (n);
  }
  void digits(int n, int x, int y, int count) {
    do { chr('0' - 0x20 + n % 10, x, y); n /= 10; x -= 8; } while (--count);
  }
  void rect(int x, int y, int w, int h, uint32_t c) {
    for (int yy = y; yy < y + h; ++yy)
      for (int xx = x; xx < x + w; ++xx) put(xx, yy, c);
  }
  void line_h(int x0, int x1, int y, uint32_t c) { for (int x = x0; x <= x1; ++x) put(x, y, c); }
  void line_v(int x, int y0, int y1, uint32_t c) { for (int y = y0; y <= y1; ++y) put(x, y, c); }
  void icon(int n, int palette, int x, int y) {
    if (!icons || !bank || n < 0 || n >= int(icons->frames.size()) || icons->frames[size_t(n)].empty()) {
      rect(x + 2, y + 2, 12, 12, rgb(90, 90, 110));
      return;
    }
    const SpriteSet::Part& p = icons->frames[size_t(n)][0];
    const auto* pal = bank->palettes.find(0x1000 + palette);
    if (!pal) return;
    for (int yy = 0; yy < p.h; ++yy)
      for (int xx = 0; xx < p.w; ++xx) {
        const uint16_t c = (*pal)[p.index[size_t(yy * p.w + xx)] & 15];
        if (c) put(x + xx, y + yy, psx_rgb(c));
      }
  }
  // A piece of an effect page (sprites/fxpages), or a plain box in its place.
  void page_piece(int page, int u, int v, int w, int h, int palette, int x, int y) {
    const SpriteSet* pages = bank ? bank->find("fxpages") : nullptr;
    const auto* pal = bank ? bank->palettes.find(palette) : nullptr;
    if (!pages || !pal || !pages->has_frame(page) || pages->frames[size_t(page)].empty()) {
      rect(x + 2, y + 2, w - 4, h - 4, rgb(90, 90, 110));
      return;
    }
    const SpriteSet::Part& sheet = pages->frames[size_t(page)][0];
    for (int r = 0; r < h; ++r)
      for (int k = 0; k < w; ++k)
        if (const uint16_t c = (*pal)[sheet.index[size_t(v + r) * size_t(sheet.w) + size_t(u + k)] & 15])
          put(x + k, y + r, psx_rgb(c));
  }
  // The portrait: 8-bit, palettes 0x150 on.
  void picture(int frame, int x, int y, bool fade) {
    if (!menu || !bank || frame >= int(menu->frames.size()) || menu->frames[size_t(frame)].empty()) return;
    const SpriteSet::Part& p = menu->frames[size_t(frame)][0];
    for (int yy = 0; yy < p.h; ++yy)
      for (int xx = 0; xx < p.w; ++xx) {
        const uint8_t ix = p.index[size_t(yy * p.w + xx)];
        const auto* pal = bank->palettes.find(p.palette + (ix >> 4));
        if (!pal) continue;
        const uint16_t c = (*pal)[ix & 15];
        if (!c) continue;
        uint32_t col = psx_rgb(c);
        if (fade) {  // the lower part darkens downwards (func_801071CC)
          const int k = 128 - yy * 4;
          auto f = [k](int v) { return uint8_t(std::max(0, v * k / 128)); };
          col = rgb(f(red(col)), f(green(col)), f(blue(col)));
        }
        put(x + xx, y + yy, col);
      }
  }
};

}  // namespace

const GameTable<int> kNames("menu.names", 7);
void PauseMenu::window_rect(const Win& w, int x, int y, int wd, int ht, int& cx, int& cy, int& cw, int& ch) const {
  cx = x; cy = y; cw = wd; ch = ht;
  if (w.state == 1) {  // closing: shrinks to its middle line
    cy += ch / 16 * w.t;
    ch -= ch / 16 * w.t;
    // A window hidden after this frame's tick is drawn once at t 0, still
    // fully open (the original counts before it draws, so never reads past
    // the curve's 16 steps).
    const int m = cw / 2 * (128 - kOpenCurve[size_t(std::min(15, 16 - w.t))]) / 128;
    cx += m;
    cw -= m * 2;
  } else if (w.state == 3) {  // opening
    const int m = cw / 2 * (128 - kOpenCurve[w.t]) / 128;
    cx += m;
    cw -= m * 2;
    ch -= ch / 16 * (16 - w.t);
  }
}

// A window: a vertical gradient in the window colours, dithered, with a
// white border.
void PauseMenu::draw_window_box(Framebuffer& fb, int cx, int cy, int cw, int ch) const {
  const auto& c = settings.window_color;
  const int r0 = std::max(0, c[0] * 8 - 0x20), g0 = std::max(0, c[1] * 8 - 0x20), b0 = std::max(0, c[2] * 8 - 0x20);
  const int r1 = std::min(255, c[0] * 8 + 0x20), g1 = std::min(255, c[1] * 8 + 0x20), b1 = std::min(255, c[2] * 8 + 0x20);
  auto put = [&](int x, int y, uint32_t v) {
    if (x >= 0 && y >= 0 && x < fb.width() && y < fb.height()) fb.put(x, y, v);
  };
  for (int y = 0; y < ch; ++y) {
    const int k = ch > 1 ? y * 256 / (ch - 1) : 0;
    for (int x = 0; x < cw; ++x) {
      const int d = ((x & 1) ^ (y & 1)) * 4 - 2;  // a 2x2 dither
      auto mix = [&](int a, int b) { return uint8_t(std::clamp(a + (b - a) * k / 256 + d, 0, 255)); };
      put(cx + x, cy + y, rgb(mix(r0, r1), mix(g0, g1), mix(b0, b1)));
    }
  }
  const uint32_t white = rgb(255, 255, 255);
  for (int x = cx; x < cx + cw; ++x) { put(x, cy, white); put(x, cy + ch - 1, white); }
  for (int y = cy; y < cy + ch; ++y) { put(cx, y, white); put(cx + cw - 1, y, white); }
}

void PauseMenu::draw_backdrop(Framebuffer& fb) const {
  fb.clear(rgb(0, 0, 0));
  const Win& w = win_[BG];
  if (showing() && w.state != 2) {
    int cx, cy, cw, ch;
    window_rect(w, 0, 0, fb.width(), fb.height(), cx, cy, cw, ch);
    if (cw > 0 && ch > 0) draw_window_box(fb, cx, cy, cw, ch);
  }
  apply_fade(fb);
}

void PauseMenu::apply_fade(Framebuffer& fb) const {
  const int fade = step_ == EXIT_FADE ? fade_ : 0;
  if (!fade) return;
  const int k = std::min(255, fade * 16);
  for (int y = 0; y < fb.height(); ++y)
    for (int x = 0; x < fb.width(); ++x) {
      const uint32_t c = fb.get(x, y);
      if (!(c >> 24)) continue;  // see-through stays so
      auto f = [k](int v) { return uint8_t(v * (255 - k) / 255); };
      fb.put(x, y, rgb(f(red(c)), f(green(c)), f(blue(c))));
    }
}

void PauseMenu::draw(Framebuffer& fb, const SpriteBank* sprites, const Status& s, const ItemDb& db,
                     const Relics& relics, uint32_t timer, bool extend) const {
  if (!showing()) return;
  fb.clear(extend ? 0u : rgb(0, 0, 0));
  Painter P{fb, sprites, sprites ? sprites->find("menu") : nullptr, sprites ? sprites->find("items") : nullptr,
            sprites ? sprites->find("menu") : nullptr};
  // The menu font's frames are the first 256 of "menu".
  // Draw order: lower otIdx first (the background 0x10, lists 0x20, dialogs 0x30+).
  static constexpr int kOrder[NUM_WINDOWS] = {BG, FAMILIARS, EQUIP_OVERVIEW, EQUIP_SELECTOR, RELICS, SPELLS, SETTINGS,
                                              CLOAK_COLOR, CFG_BUTTONS, CLOAK_LINING, CFG_SOUND, WINDOW_COLORS, CFG_DEBUG,
                                              TIME_ATTACK, MAIN, INFO_BAR, EQUIP_SORT};
  for (int i : kOrder) {
    const Win& w = win_[size_t(i)];
    if (w.state == 2) continue;
    int cx, cy, cw, ch;
    window_rect(w, w.x, w.y, w.w, w.h, cx, cy, cw, ch);
    if (cw <= 0 || ch <= 0) continue;
    P.clip_x0 = 0; P.clip_y0 = 0; P.clip_x1 = fb.width(); P.clip_y1 = fb.height();
    if (!(extend && i == BG)) draw_window_box(fb, cx, cy, cw, ch);  // (extended: draw_backdrop's)
    if (w.state != 0) continue;  // contents once it's fully open
    P.clip_x0 = cx; P.clip_y0 = cy; P.clip_x1 = cx + cw; P.clip_y1 = cy + ch;
    const int ox = OFFSET_X;  // window contents are placed as in the original, shifted with the windows
    auto pulse = [&](int base, int span) {
      return (timer & 0x20) ? base + int(timer & 0x1F) * span / 32 : base + span - 1 - int(timer & 0x1F) * span / 32;
    };
    auto stats = [&](bool full) {
      // MenuDrawStats.
      if (full) {
        P.picture(256, ox + 0x10, 0x24, false);
        P.picture(257, ox + 0x10, 0x64, true);
        P.str(s.alucart() ? db.menu(42, "ALUCART") : db.menu(0, "ALUCARD"), ox + 128, 40);
        P.str(db.menu(12, "HP"), ox + 96, 56);
        P.num(s.hp, ox + 168, 56); P.chr('/' - 0x20, ox + 176, 56); P.num(s.hp_max, ox + 208, 56);
        P.str(db.menu(13, "MP"), ox + 96, 68);
        P.num(s.mp, ox + 168, 68); P.chr('/' - 0x20, ox + 176, 68); P.num(s.mp_max, ox + 208, 68);
        P.str(db.menu(14, "HEART"), ox + 96, 80);
        P.num(s.hearts, ox + 168, 80); P.chr('/' - 0x20, ox + 176, 80); P.num(s.hearts_max, ox + 208, 80);
        P.str(db.menu(5, "EXP"), ox + 32, 176); P.num(s.exp, ox + 144, 176);
        P.str(db.menu(6, "NEXT"), ox + 32, 188); P.num(s.next_exp(db), ox + 144, 188);
        P.str(db.menu(7, "GOLD"), ox + 32, 200); P.num(s.gold, ox + 144, 200);
        P.str(db.menu(8, "LEVEL"), ox + 248, 40); P.num(s.level, ox + 304, 40);
        P.str(db.menu(15, "STATUS"), ox + 248, 56);
        P.str(s.alucart() ? db.menu(45, "ALUCART") : stone ? db.menu(39, "STONE") : s.poison ? db.menu(38, "POISON") : s.curse ? db.menu(40, "CURSE") : db.menu(37, "GOOD"), ox + 260, 68);
        P.str(db.menu(10, "ROOMS"), ox + 240, 150); P.num(s.rooms, ox + 240 + 88, 150);
        P.str(db.menu(11, "KILLS"), ox + 240, 164); P.num(s.kills, ox + 240 + 88, 164);
        P.str(db.menu(9, "TIME"), ox + 208, 192);
        P.num(s.time_hours(), ox + 208 + 56, 192);
        P.chr(':' - 0x20, ox + 208 + 64, 192);
        P.digits(s.time_minutes(), ox + 208 + 80, 192, 2);
        P.chr(':' - 0x20, ox + 208 + 88, 192);
        P.digits(s.time_seconds(), ox + 208 + 104, 192, 2);
      }
      const int x = full ? 248 : 232, y = full ? 88 : 80;
      // The original writes these two in the console's own 12x16 letters,
      // which aren't on the disc.
      P.str("ATT", ox + x, y + 2);
      for (const int hand : {ButtonSetup::RIGHT_HAND, ButtonSetup::LEFT_HAND}) {
        const int b = settings.buttons.button[size_t(hand)];
        P.pad(b, ox + x + (b >= ButtonSetup::R2 ? 40 : 44), y + hand * 10);
      }
      P.num(s.attack_hands[0], ox + x + 76, y);
      P.num(s.attack_hands[1], ox + x + 76, y + 10);
      P.str("DEF", ox + x, y + 26);
      P.num(s.defense, ox + x + 76, y + 26);
      const int sx = full ? 32 : 12, sy = full ? 120 : 70;
      if (!full) P.str(db.menu(cursor_equip + 85, "Right hand"), ox + 8, 40);
      for (int i = 0; i < 4; ++i) {
        static const char* kStat[4] = {"STR", "CON", "INT", "LCK"};
        P.str(db.menu(i + 1, kStat[i]), ox + sx, sy + i * 12);
        P.num(s.stats_base[size_t(i)], ox + sx + 44, sy + i * 12);
        const int e = s.stats_equip[size_t(i)];
        if (e) {
          P.chr((e > 0 ? '+' : '-') - 0x20, ox + sx + 52, sy + i * 12);
          P.num(e > 0 ? e : -e, ox + sx + 68, sy + i * 12);
        }
      }
    };
    switch (i) {
      case MAIN: {
        // The cursor (func_800F6568), then the entries (func_800F8754).
        const int h = w.h / 5;
        P.rect(cx, cy + cursor_main * h, cw, h, rgb(uint8_t(pulse(0x40, 0x20) * 2), 0, 0));
        P.str(db.menu(92, "Equip"), cx + 18, cy + 4);
        P.str(db.menu(93, "Spells"), cx + 14, cy + 20, s.spell_order.empty() ? FONT_GREY : FONT_PALETTE);
        P.str(db.menu(94, "Relics"), cx + 14, cy + 36);
        P.str(db.menu(95, "System"), cx + 14, cy + 52);
        P.str(db.menu(96, "Familiars"), cx + 2, cy + 68, relics.any_card() ? FONT_PALETTE : FONT_GREY);
        break;
      }
      case BG:
        stats(true);
        break;
      case EQUIP_OVERVIEW: {
        stats(false);
        const ItemDb::Hand& h0 = db.hand_item(s.equipment[0]);
        const ItemDb::Hand& h1 = db.hand_item(s.equipment[1]);
        P.str(h0.name, ox + 112, 30);
        P.str(h1.name, ox + 112, 43);
        for (int j = 0; j < 5; ++j) P.str(db.body_item(s.equipment[size_t(2 + j)]).name, ox + 112, 56 + j * 13);
        const bool two_hand = h1.category == item::TWO_HANDED;
        P.icon(h0.icon, h0.icon_palette, ox + 0x5E, two_hand ? 0x20 : 0x1A);
        if (!two_hand) P.icon(h1.icon, h1.icon_palette, ox + 0x5E, 0x1A + 13);
        for (int j = 0; j < 5; ++j) {
          const ItemDb::Body& b = db.body_item(s.equipment[size_t(2 + j)]);
          P.icon(b.icon, b.icon_palette, ox + 0x5E, 0x1A + (j + 2) * 13);
        }
        // The slot cursor (func_800F6618).
        const int r = step_ == EQUIP ? pulse(0x40, 0x20) * 2 : 0x80 * 2 - 1;
        P.rect(ox + 0x70, cursor_equip * 13 + 0x1C, 0x71, 0xB, rgb(uint8_t(std::min(255, r)), 0, 0));
        // Redraw the slot's name over the cursor.
        if (cursor_equip < 2) P.str((cursor_equip ? h1 : h0).name, ox + 112, 30 + cursor_equip * 13);
        else P.str(db.body_item(s.equipment[size_t(cursor_equip)]).name, ox + 112, 56 + (cursor_equip - 2) * 13);
        // What the highlighted item would change (MenuStatChangesDraw).
        if (step_ == EQUIP_PICK && preview_) {
          auto arrow = [](int a, int b) { return a == b ? 0xE4 : a < b ? 0xE3 : 0xE5; };
          auto arrow_chr = [&](int a, int b, int x, int y) {
            const int c = arrow(a, b);
            if (P.font && c < int(P.font->frames.size()) && !P.font->frames[size_t(c)].empty()) P.chr(c, x, y);
            else P.str(a == b ? ">" : a < b ? "^" : "v", x, y);
          };
          P.num(new_attack_[0], ox + 0x154, 0x50); arrow_chr(s.attack_hands[0], new_attack_[0], ox + 0x13C, 0x50);
          P.num(new_attack_[1], ox + 0x154, 0x5A); arrow_chr(s.attack_hands[1], new_attack_[1], ox + 0x13C, 0x5A);
          P.num(new_defense_, ox + 0x154, 0x6A); arrow_chr(s.defense, new_defense_, ox + 0x13C, 0x6A);
          for (int k = 0; k < 4; ++k) {
            static const char* kStat[4] = {"STR", "CON", "INT", "LCK"};
            const int y = 0x22 + k * 10, now = s.stats_base[size_t(k)] + s.stats_equip[size_t(k)];
            P.str(db.menu(k + 1, kStat[k]), ox + 0x108, y);
            P.num(now, ox + 0x108 + 0x2C, y);
            arrow_chr(now, new_stats_[size_t(k)], ox + 0x108 + 0x34, y);
            P.num(new_stats_[size_t(k)], ox + 0x108 + 0x4C, y);
          }
        }
        break;
      }
      case EQUIP_SELECTOR: {
        // The list (func_800F8990): two columns, 12 px rows, scrolled.
        const uint8_t* count = list_kind_ == 0 ? s.hand_count.data() : s.body_count.data();
        const int rows = w.h / 12 + 1;
        const int first = -w.scroll / 12 * 2;
        for (int k = 0; k < rows * 2; ++k) {
          const int idx = first + k;
          if (idx >= list_count()) break;
          const int x = ox + 40 + (idx & 1) * 168, y = cy + 4 + (idx / 2) * 12 + w.scroll;
          const int id = item_at(s, idx);
          if (step_ == EQUIP_PICK && idx == cursor_list[size_t(list_kind_)]) {
            // The highlight box (func_800FA3C4): white lines round the entry.
            const uint32_t c = rgb(uint8_t(0x80 + pulse(0, 32) * 4), uint8_t(0x80 + pulse(0, 32) * 4),
                                   uint8_t(0x80 + pulse(0, 32) * 4));
            P.line_h(x - 1, x - 1 + 0x70, y - 3, c);
            P.line_h(x - 1, x - 1 + 0x70, y - 3 + 0xB, c);
            P.line_v(x - 1, y - 3, y - 3 + 0xB, c);
            P.line_v(x - 1 + 0x70, y - 3, y - 3 + 0xB, c);
          }
          if (selecting_swap_ && idx == swap_cursor_) {
            const int yel = (timer & 0x10) ? 0x60 + int(timer & 0xF) * 2 : 0x7F - int(timer & 0xF);
            P.rect(x + 1, y - 2, 0x70, 0xB, rgb(uint8_t(yel * 2), uint8_t(yel * 2), 0));
          }
          if (id < 0 || !count[id]) continue;
          if (list_kind_ == 0) {
            const ItemDb::Hand& h = db.hand_item(id);
            P.icon(h.icon, h.icon_palette, x - 16, y - 4);
            P.str(h.name, x, y);
          } else {
            const ItemDb::Body& b = db.body_item(id);
            P.icon(b.icon, b.icon_palette, x - 16, y - 4);
            P.str(b.name, x, y);
          }
          if (!is_nothing(list_kind_, id)) P.num(count[id], x + 128, y);
        }
        break;
      }
      case INFO_BAR:
        if (info_icon_ >= 0 && !info_.empty()) P.icon(info_icon_, info_icon_pal_, cx + 8, cy + 8);
        P.str(info_.substr(0, 40), cx + 28, cy + 12);
        break;
      case RELICS: {
        // Each place's lamp, and the name of what is found (DrawRelicsMenu).
        for (int slot = 0; slot < relic_places(relics); ++slot) {
          const int k = relic_at(slot);
          const int x = cx + (slot & 1) * 0xB0, y = cy + (slot / 2) * 0x13 + 0x22 - 24 + w.scroll;
          const bool* r = relics.has(k) ? relics.by_number(k) : nullptr;
          if (slot == cursor_relic) P.rect(x + 8, y - 1, 0xA8, 0x12, rgb(0xC0, 0, 0));
          P.lamp(r && *r, slot == cursor_relic ? lamp_glow(relic_pulse_) : -1, x + 8, y);
          if (!r) continue;  // not found
          if (k < int(db.relics.size())) P.str(db.relics[size_t(k)].name, x + 0x38, y + 4);
        }
        break;
      }
      case FAMILIARS: {
        // Two to a row: the picture, then the name, level and experience
        // towards the next one.
        struct Card { int x, y, w, h, u, v, palette; const char* name; };
        static constexpr Card kCards[5] = {{16, 64, 24, 30, 104, 129, 0x7102, "Bat"},
                                           {176, 64, 40, 30, 32, 161, 0x7101, "Ghost"},
                                           {12, 104, 32, 30, 72, 129, 0x7104, "Faerie"},
                                           {180, 104, 32, 30, 0, 225, 0x7106, "Demon"},
                                           {12, 144, 32, 54, 0, 129, 0x7100, "Sword"}};
        P.str(db.menu(97, "Familiars"), ox + 120, 40);
        for (int k = 0; k < 5; ++k) {
          if (!relics.has(Relics::FIRST_CARD + k)) continue;
          const Card& c = kCards[k];
          const auto& grown = s.familiars[size_t(k)];
          const int x = ox + 48 + k % 2 * 172, y = 68 + k / 2 * 40;
          P.page_piece(3, c.u, c.v, c.w, c.h, c.palette, ox + c.x, c.y);
          P.str(db.menu(46 + k, c.name), x, y);
          P.str(db.menu(8, "LEVEL"), x + 56, y);
          P.num(grown.level, x + 112, y);
          P.str(db.menu(5, "EXP"), x + 56, y + 16);
          P.num(grown.exp % 100, x + 112, y + 16);
        }
        break;
      }
      case SPELLS: {
        // Each spell learnt, first learnt first: its name, what to press and
        // its MP. The bat's dive starts and ends with a held button, "?".
        P.str(db.menu(98, "Spell"), ox + 104, 40);
        const uint8_t glow = uint8_t(pulse(0x60, 0x20));
        P.rect(ox + 26, cursor_spell * 16 + 0x3B, 300, 17, rgb(glow, glow, 0));
        for (size_t k = 0; k < s.spell_order.size(); ++k) {
          const size_t id = size_t(s.spell_order[k]);
          if (id >= db.spells.size()) continue;
          const ItemDb::Spell& sp = db.spells[id];
          const int y = int(k) * 16 + 0x40;
          int x = ox + 176;
          auto put = [&](int code) { P.chr(code, x, y); x += 8; };
          P.str(sp.name, ox + 28, y);
          const bool dive = id == size_t(spell::WING_SMASH);
          if (dive) { put('?' - 0x20); put('+' - 0x20); }
          for (size_t i = 0; i < sp.input.size(); ++i) {
            const bool kept = i + 2 < sp.input.size() && sp.input[i + 1] == 0xC0 && sp.input[i + 2] == 0xD2;
            P.chr(sp.input[i], x, y, kept ? FONT_RED : FONT_PALETTE);
            x += 8;
            if (kept) i += 2;
          }
          put('+' - 0x20);
          if (dive) put('?' - 0x20);
          else {
            x += P.pad(settings.buttons.button[ButtonSetup::RIGHT_HAND], x, y);
            put('o' - 0x20);
            put('r' - 0x20);
            P.pad(settings.buttons.button[ButtonSetup::LEFT_HAND], x, y);
          }
          P.str(db.menu(13, "MP"), ox + 292, y);
          P.num(sp.mp, ox + 316, y);
        }
        break;
      }
      case SETTINGS: {
        // MenuSystemDraw.
        const int r = step_ == SYSTEM ? pulse(0x60, 0x20) * 2 : 0x100 - 1;
        P.rect(cx + 30, cy + 46 - 24 + cursor_settings * 16, 128, 12, rgb(uint8_t(std::min(255, r)), 0, 0));
        int y = cy + 0x30 - 24;
        P.str(db.menu(16, "Button settings"), cx + 0x20, y); y += 16;
        P.str(has_cloak(s, item::REVERSE_CLOAK) ? db.menu(17, "Cloak lining") : db.menu(19, "....."), cx + 0x20, y); y += 16;
        P.str(has_cloak(s, item::JOSEPHS_CLOAK) ? db.menu(18, "Cloak color") : db.menu(19, "....."), cx + 0x20, y); y += 16;
        P.str(db.menu(35, "Window color"), cx + 0x20, y); y += 16;
        P.str(db.menu(32, "Sound"), cx + 0x20, y); y += 16;
        P.str(finished ? db.menu(36, "Time attack") : db.menu(19, "....."), cx + 0x20, y); y += 16;
        P.str("Debug Info", cx + 0x20, y);
        break;
      }
      case CFG_BUTTONS: {
        static const char* kDef[7] = {"Right hand", "Left hand", "Jump", "Special", "Wolf", "Mist", "Bat"};
        // A row for each, its button in that button's own column.
        constexpr int kColumns = 116;
        P.rect(cx + 2, cy + 2 + cursor_buttons * 16, 110, 12, rgb(uint8_t(pulse(0x60, 0x20) * 2), 0, 0));
        for (int k = 0; k < ButtonSetup::DEEDS; ++k) {
          const int b = settings.buttons.button[size_t(k)];
          P.str(db.menu(kNames[k], kDef[k]), cx + 4, cy + 4 + k * 16);
          P.pad(b, cx + kColumns + b * 11, cy + 4 + k * 16);
        }
        // Ours, under them: the Twin Emblem's, and nobody knows what until it is found.
        const int y = cy + 4 + ButtonSetup::DEEDS * 16;
        if (relics.has(Relics::TWIN_EMBLEM)) {
          P.str("Swap", cx + 4, y);
          P.str("Subweapon", cx + 4 + 36, y);  // (half a space between, to fit)
          P.pad(swap_button, cx + kColumns + swap_button * 11, y);
        } else {
          P.str("???", cx + 4, y);
        }
        break;
      }
      case CLOAK_LINING:
        P.rect(cx + 2, cy + 2 + (settings.cloak_lining_reversed ? 16 : 0), 61, 12, rgb(0xC0, 0, 0));
        P.str(db.menu(30, "Normal"), cx + 4, cy + 4);
        P.str(db.menu(31, "Reverse"), cx + 4, cy + 20);
        break;
      case CLOAK_COLOR: {
        // His two pictures in it, and (over the page behind) the six numbers.
        const auto* own = P.bank ? P.bank->palettes.find(0x100) : nullptr;
        if (him && own) {
          auto colours = *own;
          const auto josephs = settings.josephs_colours();
          std::copy(josephs.begin(), josephs.end(), colours.begin() + 6);
          constexpr int kTurned = 0x79, kFacing = 0x95;
          for (int which = 0; which < 2; ++which) {
            const size_t frame = which ? kFacing : kTurned;
            if (frame >= him->pictures.size()) continue;
            const PlayerAnimData::Picture& p = him->pictures[frame];
            if (p.index.empty()) continue;
            for (int yy = 0; yy < p.h; ++yy)
              for (int xx = 0; xx < p.w; ++xx)
                if (const uint16_t c = colours[p.index[size_t(yy * p.w + xx)] & 15])
                  P.put(ox + (which ? 0x100 + xx : 0xC0 + 31 - xx), 0x80 + yy, psx_rgb(c));
          }
        }
        const Win& page = win_[SETTINGS];
        P.clip_x0 = page.x; P.clip_y0 = page.y; P.clip_x1 = page.x + page.w; P.clip_y1 = page.y + page.h;
        P.rect(ox + 0xAE, 38 + cursor_cloak * 12, 0x80, 12, rgb(0xC0, 0, 0));
        for (int k = 0; k < 6; ++k) {
          P.str(k < 3 ? db.menu(20, "Exterior") : db.menu(21, "Lining"), ox + 0xB0, 40 + k * 12);
          P.str(std::string(1, "RGB"[k % 3]), ox + 0xF8, 40 + k * 12);
          P.num(settings.cloak_colours[size_t(k)], ox + 0x120, 40 + k * 12);
        }
        break;
      }
      case WINDOW_COLORS: {
        static const char* kRGB[3] = {"R", "G", "B"};
        for (int k = 0; k < 3; ++k) {
          if (k == cursor_window_color) P.rect(cx + 4, cy + 4 + k * 11, w.w - 8, 10, rgb(0xC0, 0, 0));
          P.str(kRGB[k], cx + 8, cy + 6 + k * 11);
          P.rect(cx + 24, cy + 7 + k * 11, settings.window_color[size_t(k)] * 5 + 1, 3, rgb(230, 230, 230));
          P.num(settings.window_color[size_t(k)], cx + w.w - 14, cy + 6 + k * 11);
        }
        break;
      }
      case CFG_SOUND:
        P.rect(cx + 4, cy + 4 + (settings.mono ? 12 : 0), w.w - 8, 11, rgb(0xC0, 0, 0));
        P.str(db.menu(33, "Stereo"), cx + 8, cy + 6);
        P.str(db.menu(34, "Mono"), cx + 8, cy + 18);
        break;
      case CFG_DEBUG:
        P.rect(cx + 4, cy + 4 + (settings.debug_info ? 0 : 12), w.w - 8, 11, rgb(0xC0, 0, 0));
        P.str("On", cx + 8, cy + 6);
        P.str("Off", cx + 8, cy + 18);
        break;
      case TIME_ATTACK: {
        const std::vector<TimeLine> lines = time_lines(s);
        for (int k = 0; k < kTimeRows; ++k) {
          const int n = cursor_time + k, y = cy + 8 + k * 12;
          const TimeLine& line = lines[size_t(n)];
          P.num(n + 1, cx + 16, y);
          if (line.event < 0) { P.str(db.menu(41, "-----"), cx + 29, y); continue; }
          P.str(db.menu(53 + line.event, ("Event " + std::to_string(line.event)).c_str()), cx + 29, y);
          P.num(line.seconds / 3600, cx + 276, y);
          P.str(":", cx + 284, y);
          P.digits(line.seconds / 60 % 60, cx + 300, y, 2);
          P.str(":", cx + 308, y);
          P.digits(line.seconds % 60, cx + 324, y, 2);
        }
        break;
      }
      case EQUIP_SORT:
        for (int k = 0; k < 11; ++k)
          P.str(db.menu(settings.equip_order[size_t(k)] + 99, "?"), cx + 4, cy + 8 + k * 16);
        P.rect(cx + 2, cy + 4 + cursor_sort * 16, 72, 16, rgb(0xC0, 0, 0));
        P.str(db.menu(settings.equip_order[size_t(cursor_sort)] + 99, "?"), cx + 4, cy + 8 + cursor_sort * 16);
        break;
      default:
        break;
    }
  }
  apply_fade(fb);  // closing: fade to black
}

}  // namespace rq
