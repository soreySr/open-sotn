#pragma once
// The pause menu, following the original (decomp: src/dra/menu.c MenuHandle,
// MenuDraw, MenuDrawStats, func_800FB23C ...): START opens it (the screen
// fades to black, the menu comes up at 384 x 240 and the music pauses);
// the status window shows Alucard's portrait, HP, MP, hearts, the four
// stats with the equipment's bonus, attack per hand, defence, experience,
// what the next level needs, gold, level, condition, rooms, kills and play
// time; the main list opens Equip, Spells, Relics, System and Familiars.
//
// - Equip: the seven slots with their items; choosing one lists what can go
//   there (with how many are carried), showing how attack, defence and the
//   stats would change; choosing equips it, and square (here: attack)
//   marks items to swap their places in the list. A two-handed weapon fills
//   both hands. The inventory is the original's (counts and list order).
// - Spells: the spells learnt, with their commands (none yet in the Castle
//   Entrance, so it can't be opened, as in the original).
// - Relics: every relic found, each switched on or off with confirm; every
//   place has its lamp, lit or not, and the one under the cursor pulses.
// - System: button settings (button_setup.h: left and right give the deed on
//   the row another button; the page, and the menu, can't be left while two
//   share one; under the seven a row of our own, "Swap Subweapon", which is
//   "???" and out of reach until the Twin Emblem is found), cloak lining and colour (when those cloaks are
//   owned), window colour (changes every window's colour), sound (stereo or
//   mono), time attack (once the game has been finished): the 27 bosses and
//   meetings in the order he came to them, each with the play time it was at,
//   12 shown at once; those not come to yet are last, without a name.
//   Last a row of our own, "Debug Info": on or off (MenuSettings::debug_info).
// - Familiars: each one whose card is found, with its level and experience
//   (can't be opened without a card).
//
// Buttons as the US version: confirm = jump (cross), back = backdash
// (triangle), swap/sort = attack (square), page up/down = L1/R1 (here the
// mist / bat buttons). START closes it from anywhere.
//
// Drawn with your disc's menu font (8x8), Alucard's portrait and the item
// icons (import_items.cpp); without them, the engine's own font and
// plain boxes. The original writes ATT, DEF, the descriptions and the relic
// names in the console's own 12x16 letters, which aren't on the disc; the
// 8x8 ones stand in.
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "requiem/button_setup.h"
#include "requiem/framebuffer.h"
#include "requiem/player.h"
#include "requiem/sprites.h"
#include "requiem/status.h"

namespace rq {

constexpr int MENU_SCREEN_W = 384;  // the original's DISP_MENU_W

struct MenuSettings {
  ButtonSetup buttons;
  std::array<int, 3> window_color{{0, 0, 8}};  // 0-15 each (the original's default dark blue)
  bool mono = false;
  bool debug_info = false;     // our own: the figures and hit boxes over the game (Game::debug_overlay)
  bool cloak_lining_reversed = false;
  std::array<int, 6> cloak_colours{};  // Joseph's Cloak: red, green, blue of its outside, then of its lining (0-31)
  // Its four colours in the palette: the lining dark and light, the outside
  // dark and light (dark is three quarters).
  std::array<uint16_t, 4> josephs_colours() const;
  std::array<int, 11> equip_order{{0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10}};
};

class PauseMenu {
 public:
  enum Window {
    MAIN, BG, EQUIP_OVERVIEW, EQUIP_SELECTOR, INFO_BAR, RELICS, SPELLS, SETTINGS, CLOAK_COLOR, CFG_BUTTONS,
    CLOAK_LINING, CFG_SOUND, WINDOW_COLORS, TIME_ATTACK, EQUIP_SORT, FAMILIARS, CFG_DEBUG, NUM_WINDOWS
  };
  enum Step {
    CLOSED, FADE_OUT_GAME, OPENED, EQUIP, EQUIP_SORT_STEP, EQUIP_PICK, RELIC, SPELL, SYSTEM, SYSTEM_BUTTONS,
    SYSTEM_LINING, SYSTEM_CLOAK_COLOR, SYSTEM_WINDOW_COLOR, SYSTEM_SOUND, SYSTEM_TIME_ATTACK, FAMILIAR, EXIT_FADE, EXIT_RETURN,
    SYSTEM_DEBUG
  };

  bool active() const { return step_ != CLOSED; }
  // Whether the screen shows the menu (384 wide) rather than the game.
  bool showing() const { return step_ != CLOSED && step_ != FADE_OUT_GAME && step_ != EXIT_RETURN; }
  // Black fade over the game (0 none .. 255 black) while opening or closing.
  int game_fade() const;
  Step step() const { return step_; }

  void open();
  // One frame. `pressed` and `repeat` use the engine's buttons (input.h);
  // sounds the menu makes are appended. Returns true on the frame it closes
  // (the equipment may have changed).
  bool update(uint16_t pressed, uint16_t repeat, Status& s, const ItemDb& db, Relics& relics,
              std::vector<int>& sounds);
  // `extend`: the background window is left out (see-through pixels where
  // nothing is drawn) to be drawn by draw_backdrop across a larger picture.
  void draw(Framebuffer& fb, const SpriteBank* sprites, const Status& s, const ItemDb& db, const Relics& relics,
            uint32_t timer, bool extend = false) const;
  // The background window spread over the whole of `fb` (a picture taller
  // or wider than the menu's 384 x 240), opening and closing as it does.
  void draw_backdrop(Framebuffer& fb) const;

  MenuSettings settings;
  const PlayerAnimData* him = nullptr;  // for the picture of him in Joseph's Cloak
  bool other_shape = false;             // he is a bat, a wolf or mist: no Axe Lord armor
  bool stone = false;                   // or stone, for the status word
  bool finished = false;                // the file is marked as finished (save.h): the time attack opens
  int cursor_cloak = 0;
  int cursor_main = 0, cursor_equip = 0, cursor_relic = 0, cursor_spell = 0, cursor_settings = 0, cursor_buttons = 0;
  int swap_button = 0;                  // on the button settings: the Twin Emblem's (left alone, it is the one left over)
  int cursor_window_color = 0, cursor_sort = 0;
  int cursor_time = 0;                  // the time attack's first line shown
  std::array<int, 5> cursor_list{};  // per list kind (hand, head, body, cloak, other)

  static constexpr int kTimeRows = 12;
  // One line of the time attack: the event (-1: not yet) and its play time in seconds.
  struct TimeLine { int event = -1, seconds = 0; };
  static std::vector<TimeLine> time_lines(const Status& s);

 private:
  struct Win {
    int x = 0, y = 0, w = 0, h = 0;
    int state = 2;     // 0 shown, 1 closing, 2 hidden, 3 opening (the original's unk1C)
    int t = 0;         // animation frame (unk1D)
    int scroll = 0, scroll_target = 0;  // vertical scroll (h, unk16)
  };
  std::array<Win, NUM_WINDOWS> win_{};
  // A window's place as it opens or closes (w or h 0: not drawn).
  void window_rect(const Win& w, int x, int y, int wd, int ht, int& cx, int& cy, int& cw, int& ch) const;
  void draw_window_box(Framebuffer& fb, int cx, int cy, int cw, int ch) const;
  void apply_fade(Framebuffer& fb) const;
  Step step_ = CLOSED;
  int fade_ = 0;
  bool selecting_swap_ = false;
  int swap_cursor_ = 0;
  int relic_pulse_ = 0;       // frames into the lamp's pulse on the Relics page
  std::string info_;          // the info bar's text
  int info_icon_ = -1, info_icon_pal_ = 0;
  // The list being picked from: item ids in list order, by kind.
  int list_kind_ = 0;         // 0 hand, 1 head, 2 body, 3 cloak, 4 other
  std::vector<int> list_;     // indexes into the inventory order
  // What the status shows if the highlighted item were equipped.
  bool preview_ = false;
  std::array<int, 2> new_attack_{};
  int new_defense_ = 0;
  std::array<int, 4> new_stats_{};

  void show(int w);
  void hide(int w);
  void init_windows();
  void tick_windows();
  void build_list(const Status& s, const ItemDb& db);
  int list_count() const { return int(list_.size()); }
  int item_at(const Status& s, int i) const;
  void describe_slot(const Status& s, const ItemDb& db);
  void describe_item(const Status& s, const ItemDb& db, int item);
  int pick(uint16_t pressed, uint16_t repeat, Status& s, const ItemDb& db, std::vector<int>& sounds);
  void sort_hand_items(Status& s, const ItemDb& db);
  bool buttons_settled(const Relics& relics, std::vector<int>& sounds);
};

}  // namespace rq
